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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c302jkvduvb_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c69snm9duhi_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c7ao5v6vdtt_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; } gm_c9kbl60m0p1_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_caaestmq2sn_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; } gm_cfa8lmn3344_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cgsmfcq937e_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cl1ove1i7cb_t;
typedef struct gm_cs9ufftihtbpo2 { uint32_t f0; uint32_t f1; } gm_cs9ufftihtbpo2;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k62l5unvg3b_t;
typedef struct { int32_t f0; } gm_t19enj90vg8bd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; uint8_t f4; uint8_t f5; } gm_t4q2b5ibsrdik;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint32_t a[1]; } gm_tdvq40fmif5j0;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { double f0; uint8_t f1; uint8_t pe[7]; } gm_th2bqc58ss467;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { int64_t f0; } gm_tm98ap4112hee;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
typedef struct { uint8_t a[4096]; } gm_tpbv7nqggnvqr;
typedef struct __attribute__((aligned(16))) { union { uint8_t a[16]; uint8_t v __attribute__((vector_size(16))); }; } gm_tpcgijhca5mmu;
typedef struct { uint8_t a[4]; } gm_tpvg3mjn3dp06;
typedef int8_t gm_v16i8 __attribute__((vector_size(16)));
typedef uint8_t gm_v16u8 __attribute__((vector_size(16)));
_Static_assert(sizeof(gm_cs9ufftihtbpo2) == 8 && _Alignof(gm_cs9ufftihtbpo2) == 4 && offsetof(gm_cs9ufftihtbpo2, f0) == 0 && offsetof(gm_cs9ufftihtbpo2, f1) == 4, "layout of `LineCol`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
_Static_assert(sizeof(gm_t19enj90vg8bd) == 4 && _Alignof(gm_t19enj90vg8bd) == 4 && offsetof(gm_t19enj90vg8bd, f0) == 0, "layout of `(i32,)`");
typedef struct { gm_t3mf58gv9kf3n f0; } gm_t2cmv53p8kr8d;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
_Static_assert(sizeof(gm_t4q2b5ibsrdik) == 6 && _Alignof(gm_t4q2b5ibsrdik) == 1 && offsetof(gm_t4q2b5ibsrdik, f0) == 0 && offsetof(gm_t4q2b5ibsrdik, f1) == 1 && offsetof(gm_t4q2b5ibsrdik, f2) == 2 && offsetof(gm_t4q2b5ibsrdik, f3) == 3 && offsetof(gm_t4q2b5ibsrdik, f4) == 4 && offsetof(gm_t4q2b5ibsrdik, f5) == 5, "layout of `OpenOptions`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; } gm_t5hdnnftkup6m;
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; int64_t f2; uint32_t f3; uint8_t pe[4]; } gm_t5j14m8ru132p;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_b16_8 v1; } f1; } gm_t5uv522f0p612;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_tm98ap4112hee v1; } f1; } gm_t62ebbi2i5rkd;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint64_t f0; uint8_t f1; uint8_t p2[7]; uint64_t f2; gm_b16_8 f3; gm_b16_8 f4; uint8_t f5; uint8_t pe[7]; } gm_ta606rss5bi4r;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_b16_8 a[4]; } gm_tdmi4fk9nhqa7;
_Static_assert(sizeof(gm_tdvq40fmif5j0) == 4 && _Alignof(gm_tdvq40fmif5j0) == 4 && offsetof(gm_tdvq40fmif5j0, a) == 0, "layout of `[1]u32`");
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
_Static_assert(sizeof(gm_th2bqc58ss467) == 16 && _Alignof(gm_th2bqc58ss467) == 8 && offsetof(gm_th2bqc58ss467, f0) == 0 && offsetof(gm_th2bqc58ss467, f1) == 8, "layout of `?f64`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; uint64_t v1; } f1; } gm_thf5kr0is9u9i;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { gm_b16_8 a[5]; } gm_tjgkb0mi112kg;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; gm_b16_8 f6; gm_b16_8 f7; gm_b16_8 f8; gm_b16_8 f9; gm_b16_8 f10; } gm_tk5njge13tk1d;
typedef struct { gm_t9805qtonbsag f0; gm_t9805qtonbsag f1; gm_t9805qtonbsag f2; gm_t9805qtonbsag f3; } gm_tk8ebsa8coi4p;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t f3; uint8_t p4[4]; gm_b16_8 f4; } gm_tl3h15bqrjfga;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; } f1; } gm_tl572d7579hns;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tm98ap4112hee) == 8 && _Alignof(gm_tm98ap4112hee) == 8 && offsetof(gm_tm98ap4112hee, f0) == 0, "layout of `File`");
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
_Static_assert(sizeof(gm_tpbv7nqggnvqr) == 4096 && _Alignof(gm_tpbv7nqggnvqr) == 1 && offsetof(gm_tpbv7nqggnvqr, a) == 0, "layout of `[4096]u8`");
_Static_assert(sizeof(gm_tpcgijhca5mmu) == 16 && _Alignof(gm_tpcgijhca5mmu) == 16 && offsetof(gm_tpcgijhca5mmu, a) == 0, "layout of `#simd [16]u8`");
_Static_assert(sizeof(gm_tpvg3mjn3dp06) == 4 && _Alignof(gm_tpvg3mjn3dp06) == 1 && offsetof(gm_tpvg3mjn3dp06, a) == 0, "layout of `[4]u8`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_b16_8 f2; } gm_tq3m5qgvkpje8;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; uint8_t f3; uint8_t pe[7]; } gm_ts1lka1v5g5ua;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t4ce0jd3tdro4 v0; } f1; } gm_ttiiv5vhiuvvr;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; } f1; } gm_ttln0d0hd70en;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
_Static_assert(sizeof(gm_t2cmv53p8kr8d) == 16 && _Alignof(gm_t2cmv53p8kr8d) == 8 && offsetof(gm_t2cmv53p8kr8d, f0) == 0, "layout of `Trapping`");
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t5hdnnftkup6m) == 24 && _Alignof(gm_t5hdnnftkup6m) == 8 && offsetof(gm_t5hdnnftkup6m, f0) == 0 && offsetof(gm_t5hdnnftkup6m, f1) == 16 && offsetof(gm_t5hdnnftkup6m, f2) == 20, "layout of `(string, u32, u32)`");
_Static_assert(sizeof(gm_t5j14m8ru132p) == 32 && _Alignof(gm_t5j14m8ru132p) == 8 && offsetof(gm_t5j14m8ru132p, f0) == 0 && offsetof(gm_t5j14m8ru132p, f1) == 8 && offsetof(gm_t5j14m8ru132p, f2) == 16 && offsetof(gm_t5j14m8ru132p, f3) == 24, "layout of `FileInfo`");
_Static_assert(sizeof(gm_t5uv522f0p612) == 24 && _Alignof(gm_t5uv522f0p612) == 8 && offsetof(gm_t5uv522f0p612, f0) == 0 && offsetof(gm_t5uv522f0p612, f1) == 8, "layout of `IoError![]u8`");
_Static_assert(sizeof(gm_t62ebbi2i5rkd) == 16 && _Alignof(gm_t62ebbi2i5rkd) == 8 && offsetof(gm_t62ebbi2i5rkd, f0) == 0 && offsetof(gm_t62ebbi2i5rkd, f1) == 8, "layout of `IoError!File`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_ta606rss5bi4r) == 64 && _Alignof(gm_ta606rss5bi4r) == 8 && offsetof(gm_ta606rss5bi4r, f0) == 0 && offsetof(gm_ta606rss5bi4r, f1) == 8 && offsetof(gm_ta606rss5bi4r, f2) == 16 && offsetof(gm_ta606rss5bi4r, f3) == 24 && offsetof(gm_ta606rss5bi4r, f4) == 40 && offsetof(gm_ta606rss5bi4r, f5) == 56, "layout of `Target`");
typedef struct { void * f0; gm_trqfvmjtt4sij f1; gm_tk8ebsa8coi4p f2; gm_ta606rss5bi4r f3; } gm_taes8ijeapj5t;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tdmi4fk9nhqa7) == 64 && _Alignof(gm_tdmi4fk9nhqa7) == 8 && offsetof(gm_tdmi4fk9nhqa7, a) == 0, "layout of `[4]string`");
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thf5kr0is9u9i) == 16 && _Alignof(gm_thf5kr0is9u9i) == 8 && offsetof(gm_thf5kr0is9u9i, f0) == 0 && offsetof(gm_thf5kr0is9u9i, f1) == 8, "layout of `IoError!usize`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_t5j14m8ru132p v1; } f1; } gm_tih6h4avv5nrb;
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tjgkb0mi112kg) == 80 && _Alignof(gm_tjgkb0mi112kg) == 8 && offsetof(gm_tjgkb0mi112kg, a) == 0, "layout of `[5]string`");
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_b16_8 f2; gm_b16_8 f3; } gm_tk2lc304hfpci;
_Static_assert(sizeof(gm_tk5njge13tk1d) == 176 && _Alignof(gm_tk5njge13tk1d) == 8 && offsetof(gm_tk5njge13tk1d, f0) == 0 && offsetof(gm_tk5njge13tk1d, f1) == 16 && offsetof(gm_tk5njge13tk1d, f2) == 32 && offsetof(gm_tk5njge13tk1d, f3) == 48 && offsetof(gm_tk5njge13tk1d, f4) == 64 && offsetof(gm_tk5njge13tk1d, f5) == 80 && offsetof(gm_tk5njge13tk1d, f6) == 96 && offsetof(gm_tk5njge13tk1d, f7) == 112 && offsetof(gm_tk5njge13tk1d, f8) == 128 && offsetof(gm_tk5njge13tk1d, f9) == 144 && offsetof(gm_tk5njge13tk1d, f10) == 160, "layout of `Parts`");
_Static_assert(sizeof(gm_tk8ebsa8coi4p) == 32 && _Alignof(gm_tk8ebsa8coi4p) == 4 && offsetof(gm_tk8ebsa8coi4p, f0) == 0 && offsetof(gm_tk8ebsa8coi4p, f1) == 8 && offsetof(gm_tk8ebsa8coi4p, f2) == 16 && offsetof(gm_tk8ebsa8coi4p, f3) == 24, "layout of `Ambient`");
_Static_assert(sizeof(gm_tl3h15bqrjfga) == 24 && _Alignof(gm_tl3h15bqrjfga) == 8 && offsetof(gm_tl3h15bqrjfga, f0) == 0 && offsetof(gm_tl3h15bqrjfga, f1) == 1 && offsetof(gm_tl3h15bqrjfga, f2) == 2 && offsetof(gm_tl3h15bqrjfga, f3) == 3 && offsetof(gm_tl3h15bqrjfga, f4) == 8, "layout of `Options`");
_Static_assert(sizeof(gm_tl572d7579hns) == 24 && _Alignof(gm_tl572d7579hns) == 8 && offsetof(gm_tl572d7579hns, f0) == 0 && offsetof(gm_tl572d7579hns, f1) == 8, "layout of `string!()`");
typedef struct { gm_b16_8 f0; gm_tk5njge13tk1d f1; gm_b16_8 f2; uint8_t f3; uint8_t f4; uint8_t p5[6]; uint64_t f5; } gm_tn6d9a50e0n3p;
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tq3m5qgvkpje8) == 40 && _Alignof(gm_tq3m5qgvkpje8) == 8 && offsetof(gm_tq3m5qgvkpje8, f0) == 0 && offsetof(gm_tq3m5qgvkpje8, f1) == 16 && offsetof(gm_tq3m5qgvkpje8, f2) == 24, "layout of `(string, usize, string)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; } f1; } gm_tqgtd5gtgj65s;
typedef struct { gm_trqfvmjtt4sij f0; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; } gm_tr8dvlu9ik4gj;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts1lka1v5g5ua) == 56 && _Alignof(gm_ts1lka1v5g5ua) == 8 && offsetof(gm_ts1lka1v5g5ua, f0) == 0 && offsetof(gm_ts1lka1v5g5ua, f1) == 16 && offsetof(gm_ts1lka1v5g5ua, f2) == 32 && offsetof(gm_ts1lka1v5g5ua, f3) == 48, "layout of `Toolchain`");
typedef struct { gm_ts1lka1v5g5ua f0; uint8_t f1; uint8_t pe[7]; } gm_ttfsv7cb524b2;
_Static_assert(sizeof(gm_ttiiv5vhiuvvr) == 16 && _Alignof(gm_ttiiv5vhiuvvr) == 8 && offsetof(gm_ttiiv5vhiuvvr, f0) == 0 && offsetof(gm_ttiiv5vhiuvvr, f1) == 8, "layout of `ParseError`");
_Static_assert(sizeof(gm_ttln0d0hd70en) == 12 && _Alignof(gm_ttln0d0hd70en) == 4 && offsetof(gm_ttln0d0hd70en, f0) == 0 && offsetof(gm_ttln0d0hd70en, f1) == 4, "layout of `IoError!()`");
typedef struct { gm_t6j6smj7qoctu f0; uint8_t f1; uint8_t pe[7]; } gm_ttu09lij36f8c;
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttiiv5vhiuvvr v0; uint64_t v1; } f1; } gm_tutnubt6u4hoq;
typedef struct { gm_tn6d9a50e0n3p f0; gm_th2lqbo77pvsc f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_t398cm1e0nfsj;
_Static_assert(sizeof(gm_taes8ijeapj5t) == 144 && _Alignof(gm_taes8ijeapj5t) == 8 && offsetof(gm_taes8ijeapj5t, f0) == 0 && offsetof(gm_taes8ijeapj5t, f1) == 8 && offsetof(gm_taes8ijeapj5t, f2) == 48 && offsetof(gm_taes8ijeapj5t, f3) == 80, "layout of `Prog`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
typedef struct { gm_tr8dvlu9ik4gj f0; uint8_t f1; uint8_t pe[7]; } gm_tctputthhrk9k;
_Static_assert(sizeof(gm_tih6h4avv5nrb) == 40 && _Alignof(gm_tih6h4avv5nrb) == 8 && offsetof(gm_tih6h4avv5nrb, f0) == 0 && offsetof(gm_tih6h4avv5nrb, f1) == 8, "layout of `IoError!FileInfo`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; gm_tn6d9a50e0n3p v1; } f1; } gm_tijcoq1e20edi;
_Static_assert(sizeof(gm_tk2lc304hfpci) == 112 && _Alignof(gm_tk2lc304hfpci) == 8 && offsetof(gm_tk2lc304hfpci, f0) == 0 && offsetof(gm_tk2lc304hfpci, f1) == 40 && offsetof(gm_tk2lc304hfpci, f2) == 80 && offsetof(gm_tk2lc304hfpci, f3) == 96, "layout of `Link`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_b16_8 v0; gm_tk2lc304hfpci v1; } f1; } gm_tllkbcpqeka9b;
_Static_assert(sizeof(gm_tn6d9a50e0n3p) == 224 && _Alignof(gm_tn6d9a50e0n3p) == 8 && offsetof(gm_tn6d9a50e0n3p, f0) == 0 && offsetof(gm_tn6d9a50e0n3p, f1) == 16 && offsetof(gm_tn6d9a50e0n3p, f2) == 192 && offsetof(gm_tn6d9a50e0n3p, f3) == 208 && offsetof(gm_tn6d9a50e0n3p, f4) == 209 && offsetof(gm_tn6d9a50e0n3p, f5) == 216, "layout of `Generated`");
_Static_assert(sizeof(gm_tqgtd5gtgj65s) == 40 && _Alignof(gm_tqgtd5gtgj65s) == 8 && offsetof(gm_tqgtd5gtgj65s, f0) == 0 && offsetof(gm_tqgtd5gtgj65s, f1) == 8, "layout of `Unsup!()`");
_Static_assert(sizeof(gm_tr8dvlu9ik4gj) == 120 && _Alignof(gm_tr8dvlu9ik4gj) == 8 && offsetof(gm_tr8dvlu9ik4gj, f0) == 0 && offsetof(gm_tr8dvlu9ik4gj, f1) == 40 && offsetof(gm_tr8dvlu9ik4gj, f2) == 80, "layout of `Extras`");
_Static_assert(sizeof(gm_ttfsv7cb524b2) == 64 && _Alignof(gm_ttfsv7cb524b2) == 8 && offsetof(gm_ttfsv7cb524b2, f0) == 0 && offsetof(gm_ttfsv7cb524b2, f1) == 56, "layout of `?Toolchain`");
_Static_assert(sizeof(gm_ttu09lij36f8c) == 40 && _Alignof(gm_ttu09lij36f8c) == 8 && offsetof(gm_ttu09lij36f8c, f0) == 0 && offsetof(gm_ttu09lij36f8c, f1) == 32, "layout of `?Split`");
_Static_assert(sizeof(gm_tutnubt6u4hoq) == 24 && _Alignof(gm_tutnubt6u4hoq) == 8 && offsetof(gm_tutnubt6u4hoq, f0) == 0 && offsetof(gm_tutnubt6u4hoq, f1) == 8, "layout of `ParseError!usize`");
_Static_assert(sizeof(gm_t398cm1e0nfsj) == 296 && _Alignof(gm_t398cm1e0nfsj) == 8 && offsetof(gm_t398cm1e0nfsj, f0) == 0 && offsetof(gm_t398cm1e0nfsj, f1) == 224 && offsetof(gm_t398cm1e0nfsj, f2) == 248 && offsetof(gm_t398cm1e0nfsj, f3) == 264 && offsetof(gm_t398cm1e0nfsj, f4) == 280, "layout of `Built`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; uint8_t f2; uint8_t f3; gm_t9qkh0rsooc8d f4; uint8_t p5[3]; gm_th2lqbo77pvsc f5; uint8_t f6; uint8_t f7; uint8_t f8; uint8_t p9[5]; gm_b16_8 f9; uint8_t f10; uint8_t f11; uint8_t f12; uint8_t p13[5]; gm_tf5srh4mp4b3i f13; gm_th2lqbo77pvsc f14; uint8_t f15; uint8_t f16; uint8_t p17[6]; uint64_t f17; gm_th2bqc58ss467 f18; uint8_t f19; uint8_t f20; uint8_t p21[6]; gm_th2lqbo77pvsc f21; gm_th2lqbo77pvsc f22; uint8_t f23; uint8_t f24; uint8_t p25[6]; gm_th2lqbo77pvsc f25; uint8_t f26; uint8_t p27[7]; gm_tf5srh4mp4b3i f27; uint8_t f28; uint8_t p29[7]; gm_b16_8 f29; gm_b16_8 f30; gm_tctputthhrk9k f31; gm_th2lqbo77pvsc f32; gm_ta606rss5bi4r f33; gm_ttfsv7cb524b2 f34; gm_th2lqbo77pvsc f35; } gm_t4f862nh4dv5t;
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tctputthhrk9k) == 128 && _Alignof(gm_tctputthhrk9k) == 8 && offsetof(gm_tctputthhrk9k, f0) == 0 && offsetof(gm_tctputthhrk9k, f1) == 120, "layout of `?Extras`");
typedef struct { gm_t398cm1e0nfsj f0; uint8_t f1; uint8_t pe[7]; } gm_th6ndr6oc82uc;
_Static_assert(sizeof(gm_tijcoq1e20edi) == 232 && _Alignof(gm_tijcoq1e20edi) == 8 && offsetof(gm_tijcoq1e20edi, f0) == 0 && offsetof(gm_tijcoq1e20edi, f1) == 8, "layout of `Unsup!Generated`");
_Static_assert(sizeof(gm_tllkbcpqeka9b) == 120 && _Alignof(gm_tllkbcpqeka9b) == 8 && offsetof(gm_tllkbcpqeka9b, f0) == 0 && offsetof(gm_tllkbcpqeka9b, f1) == 8, "layout of `string!Link`");
_Static_assert(sizeof(gm_t4f862nh4dv5t) == 592 && _Alignof(gm_t4f862nh4dv5t) == 8 && offsetof(gm_t4f862nh4dv5t, f0) == 0 && offsetof(gm_t4f862nh4dv5t, f1) == 1 && offsetof(gm_t4f862nh4dv5t, f2) == 2 && offsetof(gm_t4f862nh4dv5t, f3) == 3 && offsetof(gm_t4f862nh4dv5t, f4) == 4 && offsetof(gm_t4f862nh4dv5t, f5) == 8 && offsetof(gm_t4f862nh4dv5t, f6) == 32 && offsetof(gm_t4f862nh4dv5t, f7) == 33 && offsetof(gm_t4f862nh4dv5t, f8) == 34 && offsetof(gm_t4f862nh4dv5t, f9) == 40 && offsetof(gm_t4f862nh4dv5t, f10) == 56 && offsetof(gm_t4f862nh4dv5t, f11) == 57 && offsetof(gm_t4f862nh4dv5t, f12) == 58 && offsetof(gm_t4f862nh4dv5t, f13) == 64 && offsetof(gm_t4f862nh4dv5t, f14) == 80 && offsetof(gm_t4f862nh4dv5t, f15) == 104 && offsetof(gm_t4f862nh4dv5t, f16) == 105 && offsetof(gm_t4f862nh4dv5t, f17) == 112 && offsetof(gm_t4f862nh4dv5t, f18) == 120 && offsetof(gm_t4f862nh4dv5t, f19) == 136 && offsetof(gm_t4f862nh4dv5t, f20) == 137 && offsetof(gm_t4f862nh4dv5t, f21) == 144 && offsetof(gm_t4f862nh4dv5t, f22) == 168 && offsetof(gm_t4f862nh4dv5t, f23) == 192 && offsetof(gm_t4f862nh4dv5t, f24) == 193 && offsetof(gm_t4f862nh4dv5t, f25) == 200 && offsetof(gm_t4f862nh4dv5t, f26) == 224 && offsetof(gm_t4f862nh4dv5t, f27) == 232 && offsetof(gm_t4f862nh4dv5t, f28) == 248 && offsetof(gm_t4f862nh4dv5t, f29) == 256 && offsetof(gm_t4f862nh4dv5t, f30) == 272 && offsetof(gm_t4f862nh4dv5t, f31) == 288 && offsetof(gm_t4f862nh4dv5t, f32) == 416 && offsetof(gm_t4f862nh4dv5t, f33) == 440 && offsetof(gm_t4f862nh4dv5t, f34) == 504 && offsetof(gm_t4f862nh4dv5t, f35) == 568, "layout of `Options`");
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
_Static_assert(sizeof(gm_th6ndr6oc82uc) == 304 && _Alignof(gm_th6ndr6oc82uc) == 8 && offsetof(gm_th6ndr6oc82uc, f0) == 0 && offsetof(gm_th6ndr6oc82uc, f1) == 296, "layout of `?Built`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; gm_t5sshbe29di0m v1; uint8_t v2; } f1; } gm_thpk8dcp27dtj;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; uint32_t v3; gm_tiilmfd16v3fc v4; gm_tnpifv20irnph v5; uint32_t v6; gm_tcc1rq4n1avb2 v7; gm_t88rcucg1b7uk v8; gm_thpk8dcp27dtj v9; uint64_t v10; gm_t88rcucg1b7uk v11; } f1; } gm_t6c63nqn0p47o;
_Static_assert(sizeof(gm_thpk8dcp27dtj) == 104 && _Alignof(gm_thpk8dcp27dtj) == 8 && offsetof(gm_thpk8dcp27dtj, f0) == 0 && offsetof(gm_thpk8dcp27dtj, f1) == 8, "layout of `Untyped`");
_Static_assert(sizeof(gm_t6c63nqn0p47o) == 112 && _Alignof(gm_t6c63nqn0p47o) == 8 && offsetof(gm_t6c63nqn0p47o, f0) == 0 && offsetof(gm_t6c63nqn0p47o, f1) == 8, "layout of `DeclValue`");
struct gm_fr_base_cflags_irg71ui {
    gm_frame h;
    gm_ta606rss5bi4r l0; /* target */
    gm_trqfvmjtt4sij l1; /* flags */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_build_flags_sn2j41p {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* flags */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_build_object_r4906f3 {
    gm_frame h;
    gm_t4f862nh4dv5t l2; /* opts */
    gm_ts1lka1v5g5ua l4; /* tc */
    gm_trqfvmjtt4sij l5; /* roots */
    gm_t398cm1e0nfsj l6; /* b */
    uint8_t ret;
};
struct gm_fr_build_vkmrjt3 {
    gm_frame h;
    gm_t4f862nh4dv5t l3; /* opts */
    uint8_t ret;
};
struct gm_fr_cleanup_alloc_6ctj98l {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_clear_dvdem7p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_compile_built_8o9nmfu {
    gm_frame h;
    gm_t4f862nh4dv5t l2; /* opts */
    gm_ts1lka1v5g5ua l10; /* tc */
    gm_tr8dvlu9ik4gj l11; /* extras */
    gm_tk2lc304hfpci l12; /* link */
    uint8_t ret;
    gm_b0_1 w0;
};
struct gm_fr_compile_c_bkb1gkm {
    gm_frame h;
    gm_t4f862nh4dv5t l4; /* opts */
    gm_trqfvmjtt4sij l17; /* flags */
    gm_trqfvmjtt4sij l18; /* sources */
    gm_trqfvmjtt4sij l21; /* uflags */
    gm_trqfvmjtt4sij l29; /* c_files */
    gm_trqfvmjtt4sij l36; /* flags */
    gm_trqfvmjtt4sij l38; /* inputs */
    gm_trqfvmjtt4sij l39; /* objects */
    gm_trqfvmjtt4sij l43; /* unit_flags */
    gm_trqfvmjtt4sij l48; /* link_flags */
    gm_trqfvmjtt4sij l52; /* tail */
    gm_trqfvmjtt4sij l55; /* argv */
    uint8_t ret;
};
struct gm_fr_compile_cdm3hj7 {
    gm_frame h;
    gm_t4f862nh4dv5t l3; /* opts */
    uint8_t ret;
};
struct gm_fr_compile_entries_l9qlniu {
    gm_frame h;
    gm_t4f862nh4dv5t l4; /* opts */
    gm_t398cm1e0nfsj l5; /* b */
    uint8_t ret;
};
struct gm_fr_compile_object_k7kbtpr {
    gm_frame h;
    gm_t4f862nh4dv5t l3; /* opts */
    gm_trqfvmjtt4sij l8; /* flags */
    gm_tdmi4fk9nhqa7 l9; /* tail */
    gm_trqfvmjtt4sij l10; /* argv */
    uint8_t ret;
};
struct gm_fr_contains_gkki4kq {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_cpu_count_0o5882g {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_current_pi1jlgk {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_emitted_units_7f3nie0 {
    gm_frame h;
    gm_ttu09lij36f8c ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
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
struct gm_fr_extend_0cs85gs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_7hs67uj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_vogsd72 {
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
struct gm_fr_find_hashed_teeh1mt {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_find_ovslcai {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_format_46627ts {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_4hckftk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5029eea {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_79n8l9f {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_7os4s22 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_c9f2e50 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_cncadt9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_cv7qh05 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_f2pdud5 {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_hcgsrs3 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_kdp6nh1 {
    gm_frame h;
    gm_tq3m5qgvkpje8 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_m4l4oc4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_o7ei948 {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_obks939 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_padvetv {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_pf7dqps {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_v0ke17e {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_gcc_flags_2b8pv2r {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* flags */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_generate_6no5tn1 {
    gm_frame h;
    gm_tijcoq1e20edi ret;
};
struct gm_fr_generate_object_rgfvem4 {
    gm_frame h;
    gm_tijcoq1e20edi ret;
};
struct gm_fr_generate_program_9mr9pv8 {
    gm_frame h;
    gm_t4f862nh4dv5t l4; /* opts */
    gm_trqfvmjtt4sij l5; /* roots */
    gm_t398cm1e0nfsj l9; /* b */
    gm_taes8ijeapj5t l10; /* p */
    gm_tijcoq1e20edi l13; /* result */
    gm_tn6d9a50e0n3p l18; /* generated */
    gm_th6ndr6oc82uc ret;
};
struct gm_fr_generate_tests_462i0us {
    gm_frame h;
    gm_tijcoq1e20edi ret;
};
struct gm_fr_get_espvf96 {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_group_i7j2ifo {
    gm_frame h;
    gm_tpcgijhca5mmu ret;
};
struct gm_fr_has_extension_sdfv93u {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_hex_euih242 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_is_clang_7du2shk {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_dir_6sd3mnh {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_empty_8l7niee {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_gcc_epb17a6 {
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
struct gm_fr_list_7h11c55 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_lookup_59juqoo {
    gm_frame h;
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_lto_link_flags_0rmh9d3 {
    gm_frame h;
    gm_trqfvmjtt4sij l0; /* flags */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_make_2ip78bj {
    gm_frame h;
    gm_tb40qn7hk0tl9 l1; /* site */
    gm_b16_8 ret;
};
struct gm_fr_no_link_sn7h3c0 {
    gm_frame h;
    gm_tk2lc304hfpci ret;
};
struct gm_fr_opt_level_gnm5dcm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_optimized_unit_count_5mur81l {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_pid_token_c444nkv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_program_on_path_fm43kjf {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_push_3ef746b {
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
struct gm_fr_read_runtime_c_859ndrj {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_regrow_0jmnnpk {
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
struct gm_fr_report_unsupported_9rg6nq1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reserve_d1qo8mf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rt_flags_oeql34c {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* flags */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_runtime_source_skilk06 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_runtime_text_37culso {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_safe_prelude_1sfobp7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_stem_of_t9qmlhi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_tag_qu2qu29 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_thin_lto_klroq4v {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_unit_count_dk0d2e4 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_unit_path_3tdv4sg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_unit_sources_329det7 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* sources */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_wasi_link_flags_6mu198c {
    gm_frame h;
    gm_trqfvmjtt4sij l0; /* flags */
    gm_b16_8 ret;
};
struct gm_fr_wasi_target_lp6g335 {
    gm_frame h;
    gm_ta606rss5bi4r l0; /* target */
    uint8_t ret;
};
struct gm_fr_windows_libs_hmrgs9s {
    gm_frame h;
    gm_ta606rss5bi4r l0; /* target */
    gm_trqfvmjtt4sij l1; /* libs */
    gm_tud7oovfvnf43 l2; /* <tmp> */
    gm_tjgkb0mi112kg l3; /* <tmp> */
    gm_b16_8 ret;
};
struct gm_fr_write_generated_c_kb09043 {
    gm_frame h;
    gm_tpbv7nqggnvqr l3; /* buf */
    uint8_t ret;
};
struct gm_fr_write_units_hc5dqp8 {
    gm_frame h;
    uint8_t ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) gm_b16_8 gm_f_absolute_6pqhsaj(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_absolute_6pqhsaj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_alloc_slice_o3rkdn6(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_alloc_slice_o3rkdn6_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint64_t a1, const void * a2);
__attribute__((aligned(4))) void gm_f_asyncify_bs28ebq(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_asyncify_bs28ebq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_base_cflags_irg71ui(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_base_cflags_irg71ui_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_build_flags_sn2j41p(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_build_flags_sn2j41p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_build_object_r4906f3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_build_object_r4906f3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_build_vkmrjt3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, const void * a3);
__attribute__((aligned(4))) uint8_t gm_f_build_vkmrjt3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, const void * a3);
__attribute__((aligned(4))) void gm_f_cache_dir_81h90qu(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_cache_dir_81h90qu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_check_export_names_mirc4me(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_check_export_names_mirc4me_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l_sso7d0d(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_clear_dvdem7p(void * a0);
__attribute__((aligned(4))) void gm_f_command_i0kdobf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_command_i0kdobf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_compile_built_8o9nmfu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_compile_built_8o9nmfu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_compile_c_bkb1gkm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, const void * a4);
__attribute__((aligned(4))) uint8_t gm_f_compile_c_bkb1gkm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, const void * a4);
__attribute__((aligned(4))) uint8_t gm_f_compile_cdm3hj7(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, const void * a3);
__attribute__((aligned(4))) uint8_t gm_f_compile_cdm3hj7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, const void * a3);
__attribute__((aligned(4))) uint8_t gm_f_compile_entries_l9qlniu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, gm_b16_8 a3, const void * a4);
__attribute__((aligned(4))) uint8_t gm_f_compile_entries_l9qlniu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, gm_b16_8 a3, const void * a4);
__attribute__((aligned(4))) uint8_t gm_f_compile_object_k7kbtpr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, const void * a3);
__attribute__((aligned(4))) uint8_t gm_f_compile_object_k7kbtpr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, const void * a3);
__attribute__((aligned(4))) uint8_t gm_f_compile_objects_mu5secm(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, uint64_t a4);
__attribute__((aligned(4))) uint8_t gm_f_compile_objects_mu5secm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, uint64_t a4);
__attribute__((aligned(4))) void gm_f_compiler_version_hj63jgf(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_compiler_version_hj63jgf_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_gkki4kq(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint32_t gm_f_cpu_count_0o5882g(void);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pi1jlgk(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_default_exe_194tkju(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_emitted_units_7f3nie0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_emitted_units_7f3nie0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fklmfmo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) gm_b16_8 gm_f_encode_5vdm6fh(gm_b16_8 a0, gm_b16_8 a1, uint8_t a2);
__attribute__((aligned(4))) uint8_t gm_f_ends_with_biriu5l(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint32_t gm_f_entry_point_n2gu79u(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) uint32_t gm_f_entry_point_n2gu79u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_extras_joquqpb(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_extras_joquqpb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_file_name_em7v8lv(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_file_name_em7v8lv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tf5srh4mp4b3i gm_f_find_hashed_teeh1mt(void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_find_on_path_of7fh3l(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_find_on_path_of7fh3l_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_ovslcai(void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_2kt92vg_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46627ts(void *env, gm_node *cx, gm_node *inst, gm_t19enj90vg8bd a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46627ts_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t19enj90vg8bd a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4hckftk(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4hckftk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5029eea(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5029eea_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_74pd3in(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_74pd3in_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_79n8l9f(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_79n8l9f_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7os4s22(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7os4s22_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_b73b468(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_b73b468_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c9f2e50(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c9f2e50_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cncadt9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cncadt9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cv7qh05(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cv7qh05_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f2pdud5(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f2pdud5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_g6autgh(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_g6autgh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hcgsrs3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hcgsrs3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kdp6nh1(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kdp6nh1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m4l4oc4(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m4l4oc4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o7ei948(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o7ei948_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_obks939(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_obks939_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_padvetv(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_padvetv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pf7dqps(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pf7dqps_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_s2bvqvf(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_s2bvqvf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_sc59up9(void *env, gm_node *cx, gm_node *inst, gm_t19enj90vg8bd a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_sc59up9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t19enj90vg8bd a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_t0aelrs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_t0aelrs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v0ke17e(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v0ke17e_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_gcc_flags_2b8pv2r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_gcc_flags_2b8pv2r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_gcc_major_34i0icj(const void * a0);
inline __attribute__((aligned(4))) void gm_f_generate_6no5tn1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
inline __attribute__((aligned(4))) void gm_f_generate_6no5tn1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2);
__attribute__((aligned(4))) void gm_f_generate_entries_br1bd7f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, const void * a3);
__attribute__((aligned(4))) void gm_f_generate_entries_br1bd7f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, const void * a3);
__attribute__((aligned(4))) void gm_f_generate_native_j6fs29m(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, const void * a3);
__attribute__((aligned(4))) void gm_f_generate_native_j6fs29m_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, const void * a3);
inline __attribute__((aligned(4))) void gm_f_generate_object_rgfvem4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_generate_object_rgfvem4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_generate_program_9mr9pv8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint8_t a3, const void * a4);
__attribute__((aligned(4))) void gm_f_generate_program_9mr9pv8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint8_t a3, const void * a4);
inline __attribute__((aligned(4))) void gm_f_generate_tests_462i0us(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
inline __attribute__((aligned(4))) void gm_f_generate_tests_462i0us_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_get_espvf96(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_tpcgijhca5mmu gm_f_group_i7j2ifo(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_extension_sdfv93u(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) uint8_t gm_f_has_extension_sdfv93u_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hex_euih242(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hex_euih242_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_clang_7du2shk(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_is_default_24c3cui(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_dir_6sd3mnh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_empty_8l7niee(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_gcc_epb17a6(const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_qveh5b2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_key_eq_7nhp7gb(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_key_hash_odgtuo9(void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_library_args_tffsh8e(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_library_args_tffsh8e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2);
__attribute__((aligned(4))) gm_cs9ufftihtbpo2 gm_f_line_col_9vn24mu(void * a0, uint32_t a1);
__attribute__((aligned(4))) uint8_t gm_f_link_native_4kmnfh7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, const void * a3);
__attribute__((aligned(4))) uint8_t gm_f_link_native_4kmnfh7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, const void * a3);
inline __attribute__((aligned(4))) void gm_f_list_7h11c55(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7h11c55_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lookup_59juqoo(void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_lto_link_flags_0rmh9d3(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_lto_link_flags_0rmh9d3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_native_exe_name_rqchv3n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_native_exe_name_rqchv3n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_no_link_sn7h3c0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_no_link_sn7h3c0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_opt_level_gnm5dcm(void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_optimized_unit_count_5mur81l(void * a0, uint64_t a1, gm_tf5srh4mp4b3i a2);
__attribute__((aligned(4))) void gm_f_package_link_q0071pm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, uint8_t a3, uint8_t a4, const void * a5);
__attribute__((aligned(4))) void gm_f_package_link_q0071pm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, uint8_t a3, uint8_t a4, const void * a5);
__attribute__((aligned(4))) void gm_f_parse_int_3ce02np(void *gm_out, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_pid_token_c444nkv(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_pid_token_c444nkv_sso7d0d(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_prefers_native_9jfqaf6(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_prepare_codegen_4hnlio1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_prepare_codegen_4hnlio1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_prog_dsf83jn(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_prog_dsf83jn_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_program_on_path_fm43kjf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_program_on_path_fm43kjf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_read_all_r9rh9qd(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_read_all_r9rh9qd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_read_runtime_c_859ndrj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_read_runtime_c_859ndrj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_all_h0k1qkh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_remove_all_h0k1qkh_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_remove_objects_aoo0ki7_sb9n84p(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_unsupported_9rg6nq1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_report_unsupported_9rg6nq1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_resolve_decl_pus042v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_resolve_lines_h4bf30f(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_resolve_lines_h4bf30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_rfind_ai5s2js(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_rt_flags_oeql34c(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_rt_flags_oeql34c_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) uint8_t gm_f_run_compiler_ulaqcb1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_run_compiler_ulaqcb1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_runtime_dir_mkno2mn(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_runtime_dir_mkno2mn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_runtime_object_oihv3ss(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, const void * a4);
__attribute__((aligned(4))) void gm_f_runtime_object_oihv3ss_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, gm_b16_8 a3, const void * a4);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_runtime_source_skilk06(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_runtime_source_skilk06_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) void gm_f_runtime_text_37culso(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_runtime_text_37culso_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_prelude_1sfobp7(uint8_t a0);
__attribute__((aligned(4))) void gm_f_split_by_file_hgjqgsp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_split_by_file_hgjqgsp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_split_jendjdm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_split_jendjdm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_std_root_rbsgjs4(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_std_root_rbsgjs4_sso7d0d(void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_stem_of_t9qmlhi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_stem_of_t9qmlhi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_tag_qu2qu29(uint64_t a0);
__attribute__((aligned(4))) uint8_t gm_f_thin_lto_klroq4v(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) uint8_t gm_f_thin_lto_klroq4v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_6sjv6rg(gm_b16_8 a0);
inline __attribute__((aligned(4))) uint64_t gm_f_unit_count_dk0d2e4(void * a0, uint64_t a1, gm_tf5srh4mp4b3i a2);
__attribute__((aligned(4))) void gm_f_unit_objects_3f31tcd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, const void * a3, uint64_t a4, uint8_t a5);
__attribute__((aligned(4))) void gm_f_unit_objects_3f31tcd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, const void * a3, uint64_t a4, uint8_t a5);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_path_3tdv4sg(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_path_3tdv4sg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_unit_sources_329det7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_unit_sources_329det7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_wasi_link_flags_6mu198c(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_wasi_link_flags_6mu198c_sso7d0d(void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) uint8_t gm_f_wasi_target_lp6g335(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_wasi_target_lp6g335_c(gm_ta606rss5bi4r a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_windows_libs_hmrgs9s(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_windows_libs_hmrgs9s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_ttln0d0hd70en gm_f_write_all_o8ucaji(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_write_generated_c_kb09043(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_write_generated_c_kb09043_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_write_lldb_formatters_m0rjk7q(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_write_lldb_formatters_m0rjk7q_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_write_units_hc5dqp8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, uint8_t a3);
__attribute__((aligned(4))) uint8_t gm_f_write_units_hc5dqp8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, uint8_t a3);
inline uint64_t gm_hash0iqiubfm7e(const uint8_t *v, uint64_t h);
GM_NOINLINE bool gm_pf454qfrpt6r(gm_node *cx, const void *d, uintptr_t n, const char *file, uint32_t line, uint32_t col);
extern const gm_c302jkvduvb_t gm_c302jkvduvb[1] __attribute__((aligned(8)));
extern const gm_c69snm9duhi_t gm_c69snm9duhi[1] __attribute__((aligned(8)));
extern const gm_c7ao5v6vdtt_t gm_c7ao5v6vdtt[1] __attribute__((aligned(8)));
extern const gm_c9kbl60m0p1_t gm_c9kbl60m0p1[1] __attribute__((aligned(8)));
extern const gm_caaestmq2sn_t gm_caaestmq2sn[1] __attribute__((aligned(8)));
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const gm_cfa8lmn3344_t gm_cfa8lmn3344[1] __attribute__((aligned(8)));
extern const gm_cgsmfcq937e_t gm_cgsmfcq937e[1] __attribute__((aligned(8)));
extern const gm_cl1ove1i7cb_t gm_cl1ove1i7cb[1] __attribute__((aligned(8)));
extern void *const gm_hdc8vom6of5j[];
extern const gm_k62l5unvg3b_t gm_k62l5unvg3b[1] __attribute__((aligned(8)));
extern const uint8_t gm_s048hmhpmbi7c[8];
extern const uint8_t gm_s06m3met1mb9v[3];
extern const uint8_t gm_s20hc0vhilitd[19];
extern const uint8_t gm_s26hm2kccv4ft[30];
extern const uint8_t gm_s2bp4nvcgkqlc[13];
extern const uint8_t gm_s2cgbvfh1b7rp[6];
extern const uint8_t gm_s3hhdo4dfru76[7];
extern const uint8_t gm_s3vboaodpmi9a[4];
extern const uint8_t gm_s463po27vtmnn[15];
extern const uint8_t gm_s4vd6e3mkiiso[3];
extern const uint8_t gm_s55g9qp4arkn7[8];
extern const uint8_t gm_s5g0cpgo64peg[104];
extern const uint8_t gm_s5hode9408atm[9];
extern const uint8_t gm_s5lecs8v1je8f[18];
extern const uint8_t gm_s5lqhiu2bn6of[8];
extern const uint8_t gm_s6077qnlc299h[4];
extern const uint8_t gm_s65ftmvtj458k[11];
extern const uint8_t gm_s65qt8qo64cje[3];
extern const uint8_t gm_s7lhmo4917v63[31];
extern const uint8_t gm_s7qmtc95nc11i[24];
extern const uint8_t gm_sad95m298up5o[44];
extern const uint8_t gm_sagpv7fgcnm3e[64];
extern const uint8_t gm_sb54ui2amic32[2];
extern const uint8_t gm_sb7kik80lfbge[11];
extern const uint8_t gm_sck9nihohhsb7[15];
extern const uint8_t gm_scq91tgm9lph4[6];
extern const uint8_t gm_sdahvc1997d01[14];
extern const uint8_t gm_sdbvbbg6vc50j[27];
extern const uint8_t gm_sdtdaesvk7dfl[8];
extern const uint8_t gm_setv7ejg35cg9[43];
extern const uint8_t gm_sfa3rhi9o7p3f[21];
extern const uint8_t gm_sfeuhas7a05k6[6];
extern const uint8_t gm_sfjuf1jo6fusr[8];
extern const uint8_t gm_sfss9c30cdmun[8];
extern const uint8_t gm_sftkp1r7uetfv[10];
extern const uint8_t gm_sfv61btcutqd4[21];
extern const uint8_t gm_sg21seebcl9q4[8];
extern const uint8_t gm_sg4ma9dac967c[10];
extern const uint8_t gm_sg5khilhaakst[16];
extern const uint8_t gm_sg87p4r5apham[36];
extern const uint8_t gm_sguhoqhco0rfk[9];
extern const uint8_t gm_shgi3g6gdv99o[4];
extern const uint8_t gm_sir0litoa3fk0[18];
extern const uint8_t gm_sjlm3iqiuuhuo[7];
extern const uint8_t gm_skbmmrtbskpao[8];
extern const uint8_t gm_skm48m2qkkghv[116];
extern const uint8_t gm_skp6qpvju2t5u[19];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl5h9isb3bijl[5];
extern const uint8_t gm_sm8m7jldttgpj[38];
extern const uint8_t gm_smaqn3dnro8sl[14];
extern const uint8_t gm_smi2s23d2qqne[6];
extern const uint8_t gm_sn0peadng5i31[3];
extern const uint8_t gm_sn3ltks10rrv7[8];
extern const uint8_t gm_snekrjln06tfl[14];
extern const uint8_t gm_sngj7pcs9ksq7[8];
extern const uint8_t gm_snkd6gvgqkc4j[36];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so99jjk23jgg8[5];
extern const uint8_t gm_soe86rcb2s0ic[14];
extern const uint8_t gm_sog4rksrmsqd2[5];
extern const uint8_t gm_soo4rtckloi4d[13];
extern const uint8_t gm_sqd102436v4lo[9];
extern const uint8_t gm_sr2df1mc0vbea[4];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr98hl2rjopi2[8];
extern const char gm_src3d0v42kavhv7[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcc2qutubarto1[];
extern const char gm_srccfhjr4r9mdef[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcfjrpo4i6b0at[];
extern const char gm_srchhdunc42909u[];
extern const char gm_srcqr4ch56kv6bv[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_ssgi5pf7b3d3h[33];
extern const uint8_t gm_ssm3bl5los9iv[5];
extern const uint8_t gm_ssmr7jgj9e42t[25];
extern const uint8_t gm_sv6aum92v93la[4];
extern const uint8_t gm_svl13be5ca8rt[5];
extern const gm_tmpl gm_tpl0eumfheo3vtt;
extern const gm_tmpl gm_tpl233lm3m83499;
extern const gm_tmpl gm_tplacjkb64s2e83;
extern const gm_tmpl gm_tplbpcqejou2sao;
extern const gm_tmpl gm_tpld6a9rk5r1ghn;
extern const gm_tmpl gm_tplei8v65ors6jc;
extern const gm_tmpl gm_tplepdvp8ofjal7;
extern const gm_tmpl gm_tplf5ru0la4s49h;
extern const gm_tmpl gm_tplgp3qh1m090bm;
extern const gm_tmpl gm_tplhcdgfv6kmmph;
extern const gm_tmpl gm_tplhksbien67lqe;
extern const gm_tmpl gm_tplmf3sceb1v6sh;
extern const gm_tmpl gm_tplmjp2t6uo60tb;
extern const gm_tmpl gm_tplncscrjg4euhr;
extern const gm_tmpl gm_tplrspdrqd1dpc8;
extern const gm_tmpl gm_tplvkvnlb2orh55;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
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
inline __attribute__((aligned(4))) gm_t2cmv53p8kr8d gm_f_cleanup_alloc_6ctj98l_sso7d0d(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_cleanup_alloc_6ctj98l F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t3mf58gv9kf3n t2 = gm_f_current_pi1jlgk(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    gm_t2cmv53p8kr8d t3;
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t3 + 0), t2);
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_clear_dvdem7p(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_dvdem7p F;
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
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_0cs85gs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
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
        gm_b0_1 t16 = gm_f_regrow_3cp9o8d_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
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
        gm_b0_1 t16 = gm_f_regrow_2onqfca((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_7hs67uj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_7hs67uj F;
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
        gm_b0_1 t16 = gm_f_regrow_2onqfca_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_vogsd72 F;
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
        gm_b0_1 t16 = gm_f_regrow_0jmnnpk((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 16);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_vogsd72_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_vogsd72 F;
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
        gm_b0_1 t16 = gm_f_regrow_0jmnnpk_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 16);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 16)));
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
inline __attribute__((aligned(4))) void gm_f_extras_joquqpb(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_extras_joquqpb F;
    GM_STACK_CHECK(&F, 120u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_7h11c55((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t3;
    gm_f_list_epvducg((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t4;
    gm_f_list_epvducg((void *)&t4, (void *)NULL, cx, NULL);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46627ts(void *env, gm_node *cx, gm_node *inst, gm_t19enj90vg8bd a0) {
    struct gm_fr_format_46627ts F;
    gm_t19enj90vg8bd gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t19enj90vg8bd t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfv61btcutqd4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_sc59up9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgp3qh1m090bm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_46627ts_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t19enj90vg8bd a0) {
    struct gm_fr_format_46627ts F;
    gm_t19enj90vg8bd gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t19enj90vg8bd t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfv61btcutqd4));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_sc59up9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgp3qh1m090bm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4hckftk(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4hckftk F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdtdaesvk7dfl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_2kt92vg((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplncscrjg4euhr), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_4hckftk_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_4hckftk F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sdtdaesvk7dfl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_2kt92vg_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplncscrjg4euhr), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5029eea(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5029eea F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(4));
    gm_b16_8 t3 = gm_f_format_74pd3in((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplei8v65ors6jc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5029eea_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_5029eea F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sl5h9isb3bijl));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(4));
    gm_b16_8 t3 = gm_f_format_74pd3in_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplei8v65ors6jc), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_79n8l9f(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_79n8l9f F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s65ftmvtj458k));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpld6a9rk5r1ghn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_79n8l9f_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_79n8l9f F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s65ftmvtj458k));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpld6a9rk5r1ghn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7os4s22(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7os4s22 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfjuf1jo6fusr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl233lm3m83499), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7os4s22_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_7os4s22 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sfjuf1jo6fusr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(7));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl233lm3m83499), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c9f2e50(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c9f2e50 F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s26hm2kccv4ft));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_t0aelrs((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplhcdgfv6kmmph), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_c9f2e50_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_c9f2e50 F;
    gm_t3877pk7lv748 gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s26hm2kccv4ft));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(29));
    gm_b16_8 t3 = gm_f_format_t0aelrs_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t3877pk7lv748 *)((uint8_t *)a0)), ((void *)&gm_tplhcdgfv6kmmph), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cncadt9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_cncadt9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssm3bl5los9iv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplepdvp8ofjal7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cncadt9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_cncadt9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_ssm3bl5los9iv));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplepdvp8ofjal7), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cv7qh05(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_cv7qh05 F;
    gm_t5hdnnftkup6m gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb7kik80lfbge));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_s2bvqvf((void *)NULL, cx, NULL, &(*(gm_t5hdnnftkup6m *)((uint8_t *)a0)), ((void *)&gm_tplvkvnlb2orh55), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_cv7qh05_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_cv7qh05 F;
    gm_t5hdnnftkup6m gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sb7kik80lfbge));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_s2bvqvf_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5hdnnftkup6m *)((uint8_t *)a0)), ((void *)&gm_tplvkvnlb2orh55), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f2pdud5(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f2pdud5 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s65ftmvtj458k));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_g6autgh((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpld6a9rk5r1ghn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f2pdud5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f2pdud5 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s65ftmvtj458k));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(10));
    gm_b16_8 t3 = gm_f_format_g6autgh_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tpld6a9rk5r1ghn), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hcgsrs3(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hcgsrs3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdbvbbg6vc50j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(26));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhksbien67lqe), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hcgsrs3_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_hcgsrs3 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdbvbbg6vc50j));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(26));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplhksbien67lqe), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kdp6nh1(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kdp6nh1 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sck9nihohhsb7));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_b73b468((void *)NULL, cx, NULL, &(*(gm_tq3m5qgvkpje8 *)((uint8_t *)a0)), ((void *)&gm_tplacjkb64s2e83), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_kdp6nh1_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_kdp6nh1 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sck9nihohhsb7));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(14));
    gm_b16_8 t3 = gm_f_format_b73b468_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tq3m5qgvkpje8 *)((uint8_t *)a0)), ((void *)&gm_tplacjkb64s2e83), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m4l4oc4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_m4l4oc4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sfeuhas7a05k6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_74pd3in((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplrspdrqd1dpc8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_m4l4oc4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_m4l4oc4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sfeuhas7a05k6));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_74pd3in_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplrspdrqd1dpc8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o7ei948(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_o7ei948 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg4ma9dac967c));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplf5ru0la4s49h), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o7ei948_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_o7ei948 F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg4ma9dac967c));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(9));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplf5ru0la4s49h), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_obks939(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_obks939 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7lhmo4917v63));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplmjp2t6uo60tb), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_obks939_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_obks939 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7lhmo4917v63));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplmjp2t6uo60tb), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_padvetv(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_padvetv F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg21seebcl9q4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplmf3sceb1v6sh), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_padvetv_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_padvetv F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sg21seebcl9q4));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplmf3sceb1v6sh), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pf7dqps(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pf7dqps F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so99jjk23jgg8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0eumfheo3vtt), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_pf7dqps_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_pf7dqps F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_so99jjk23jgg8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl0eumfheo3vtt), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v0ke17e(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_v0ke17e F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ssgi5pf7b3d3h));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplbpcqejou2sao), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_v0ke17e_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_v0ke17e F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ssgi5pf7b3d3h));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplbpcqejou2sao), t2);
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
inline __attribute__((aligned(4))) void gm_f_generate_6no5tn1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_generate_6no5tn1 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* entry */
    gm_tl3h15bqrjfga gm_l2; /* opts */
    gm_tdvq40fmif5j0 gm_l3; /* entries */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    uint32_t t2 = gm_l1;
    gm_tdvq40fmif5j0 t3;
    GM_ST(uint32_t, ((uint8_t *)&t3 + 0), t2);
    gm_l3 = t3;
    {
        void * t4 = gm_l0;
        void * t5 = (void *)((uint8_t *)&gm_l3);
        uint64_t t6 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        gm_tl3h15bqrjfga t9 = GM_LD(gm_tl3h15bqrjfga, ((uint8_t *)&gm_l2));
        gm_f_generate_entries_br1bd7f((void *)&(*(gm_tijcoq1e20edi *)gm_out), (void *)NULL, cx, NULL, t4, t8, ((uint8_t)0), &t9);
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
inline __attribute__((aligned(4))) void gm_f_generate_6no5tn1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2) {
    struct gm_fr_generate_6no5tn1 F;
    void * gm_l0; /* p */
    uint32_t gm_l1; /* entry */
    gm_tl3h15bqrjfga gm_l2; /* opts */
    gm_tdvq40fmif5j0 gm_l3; /* entries */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    uint32_t t2 = gm_l1;
    gm_tdvq40fmif5j0 t3;
    GM_ST(uint32_t, ((uint8_t *)&t3 + 0), t2);
    gm_l3 = t3;
    {
        void * t4 = gm_l0;
        void * t5 = (void *)((uint8_t *)&gm_l3);
        uint64_t t6 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        gm_tl3h15bqrjfga t9 = GM_LD(gm_tl3h15bqrjfga, ((uint8_t *)&gm_l2));
        gm_f_generate_entries_br1bd7f_sso7d0d((void *)&(*(gm_tijcoq1e20edi *)gm_out), (void *)NULL, cx, NULL, t4, t8, ((uint8_t)0), &t9);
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
inline __attribute__((aligned(4))) void gm_f_generate_object_rgfvem4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_generate_object_rgfvem4 F;
    void * gm_l0; /* p */
    gm_tl3h15bqrjfga gm_l1; /* opts */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    gm_tl3h15bqrjfga t5 = GM_LD(gm_tl3h15bqrjfga, ((uint8_t *)&gm_l1));
    gm_f_generate_entries_br1bd7f((void *)&(*(gm_tijcoq1e20edi *)gm_out), (void *)NULL, cx, NULL, t2, t4, ((uint8_t)0), &t5);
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
inline __attribute__((aligned(4))) void gm_f_generate_object_rgfvem4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_generate_object_rgfvem4 F;
    void * gm_l0; /* p */
    gm_tl3h15bqrjfga gm_l1; /* opts */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_f_empty_slice_d914i5u();
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    gm_tl3h15bqrjfga t5 = GM_LD(gm_tl3h15bqrjfga, ((uint8_t *)&gm_l1));
    gm_f_generate_entries_br1bd7f_sso7d0d((void *)&(*(gm_tijcoq1e20edi *)gm_out), (void *)NULL, cx, NULL, t2, t4, ((uint8_t)0), &t5);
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
inline __attribute__((aligned(4))) void gm_f_generate_tests_462i0us(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_generate_tests_462i0us F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* entries */
    gm_tl3h15bqrjfga gm_l2; /* opts */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_tl3h15bqrjfga t4 = GM_LD(gm_tl3h15bqrjfga, ((uint8_t *)&gm_l2));
    gm_f_generate_entries_br1bd7f((void *)&(*(gm_tijcoq1e20edi *)gm_out), (void *)NULL, cx, NULL, t2, t3, ((uint8_t)1), &t4);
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
inline __attribute__((aligned(4))) void gm_f_generate_tests_462i0us_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_generate_tests_462i0us F;
    void * gm_l0; /* p */
    gm_b16_8 gm_l1; /* entries */
    gm_tl3h15bqrjfga gm_l2; /* opts */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l2, a2, sizeof gm_l2);
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    gm_tl3h15bqrjfga t4 = GM_LD(gm_tl3h15bqrjfga, ((uint8_t *)&gm_l2));
    gm_f_generate_entries_br1bd7f_sso7d0d((void *)&(*(gm_tijcoq1e20edi *)gm_out), (void *)NULL, cx, NULL, t2, t3, ((uint8_t)1), &t4);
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_extension_sdfv93u(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_has_extension_sdfv93u F;
    gm_b16_8 gm_l0; /* p */
    gm_b16_8 gm_l1; /* name */
    uint64_t gm_l2; /* dot */
    GM_STACK_CHECK(&F, 181u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l3;
    gm_tf5srh4mp4b3i gm_l4;
    gm_b16_8 t2 = gm_l0;
    gm_f_file_name_em7v8lv((void *)&gm_l3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        gm_l1 = t4;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t5 = gm_l1;
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(gm_sl3q52ep6aa53));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(1));
    gm_tf5srh4mp4b3i t7 = gm_f_rfind_ai5s2js(t5, t6);
    gm_l4 = t7;
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
    if (t8) {
        uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
        gm_l2 = t9;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint64_t t10 = gm_l2;
    uint8_t t11 = (t10 > ((uint64_t)0ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hex_euih242(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_hex_euih242 F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r4; bool o5 = __builtin_mul_overflow(t3, ((uint64_t)2ULL), &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_srcfjrpo4i6b0at, 23, 90);
    uint64_t t6 = r4;
    gm_b16_8 t7 = gm_f_make_2ip78bj((void *)NULL, cx, NULL, t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k62l5unvg3b)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = gm_f_encode_5vdm6fh(t2, t7, ((uint8_t)0));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_hex_euih242_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_hex_euih242 F;
    gm_b16_8 gm_l0; /* bytes */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t r4; bool o5 = __builtin_mul_overflow(t3, ((uint64_t)2ULL), &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_srcfjrpo4i6b0at, 23, 90);
    uint64_t t6 = r4;
    gm_b16_8 t7 = gm_f_make_2ip78bj_sso7d0d((void *)NULL, cx, NULL, t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k62l5unvg3b)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t8 = gm_f_encode_5vdm6fh(t2, t7, ((uint8_t)0));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_clang_7du2shk(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_clang_7du2shk F;
    gm_th2lqbo77pvsc gm_l0; /* version */
    gm_b16_8 gm_l1; /* v */
    GM_STACK_CHECK(&F, 92u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = (uint8_t)((((uint8_t *)a0))[16] != 0);
    if (t2) {
        gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)a0));
        gm_l1 = t3;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t4 = gm_l1;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_smaqn3dnro8sl));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(13));
    uint8_t t6 = gm_f_contains_gkki4kq(t4, t5);
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_dir_6sd3mnh(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_is_dir_6sd3mnh F;
    gm_b16_8 gm_l0; /* p */
    gm_t5j14m8ru132p gm_l1; /* info */
    GM_STACK_CHECK(&F, 151u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tih6h4avv5nrb gm_l2;
    gm_b16_8 t2 = gm_l0;
    gm_node *pn3 = gm_find(cx, 2126215853);
    if (!pn3) gm_trap("no handler installed for effect `Fs`", gm_srcc2qutubarto1, 237, 13);
    gm_tih6h4avv5nrb t4;
    ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn3->clauses[5])((void *)&t4, pn3->env, pn3->hctx, pn3, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t4;
    uint8_t t5 = (uint8_t)!((((uint8_t *)&gm_l2))[0] != 0);
    if (t5) {
        memmove(((uint8_t *)&gm_l1), (((uint8_t *)&gm_l2) + 8), 32);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 8));
    uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
    uint8_t t8 = (uint8_t)((t7 == ((uint8_t)1ULL)));
    gm_t9qkh0rsooc8d t9;
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)1ULL));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_gcc_epb17a6(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_gcc_epb17a6 F;
    gm_th2lqbo77pvsc gm_l0; /* version */
    gm_b16_8 gm_l1; /* v */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l2;
    uint8_t t2 = (uint8_t)((((uint8_t *)a0))[16] != 0);
    if (t2) {
        gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)a0));
        gm_l1 = t3;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t4 = gm_l1;
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_ssmr7jgj9e42t));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(24));
    uint8_t t6 = gm_f_contains_gkki4kq(t4, t5);
    if (t6) {
        gm_b16_8 t7 = gm_l1;
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_s2cgbvfh1b7rp));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(5));
        uint8_t t9 = gm_f_contains_gkki4kq(t7, t8);
        uint8_t t10 = (uint8_t)!t9;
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
inline __attribute__((aligned(4))) void gm_f_list_7h11c55(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7h11c55 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fklmfmo();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1) {
    struct gm_fr_make_2ip78bj F;
    uint64_t gm_l0; /* n */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_b16_8 t3 = gm_f_alloc_slice_o3rkdn6((void *)NULL, cx, NULL, t2, ((uint64_t)1ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_make_2ip78bj_sso7d0d(void *env, gm_node *cx, gm_node *inst, uint64_t a0, const void * a1) {
    struct gm_fr_make_2ip78bj F;
    uint64_t gm_l0; /* n */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_b16_8 t3 = gm_f_alloc_slice_o3rkdn6_sso7d0d((void *)NULL, cx, NULL, t2, ((uint64_t)1ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) void gm_f_no_link_sn7h3c0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_no_link_sn7h3c0 F;
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_epvducg((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t3;
    gm_f_list_epvducg((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t4 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b16_8 t6 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tk2lc304hfpci *)gm_out) + 0), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tk2lc304hfpci *)gm_out) + 40), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tk2lc304hfpci *)gm_out) + 80), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tk2lc304hfpci *)gm_out) + 96), t7);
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
inline __attribute__((aligned(4))) void gm_f_no_link_sn7h3c0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_no_link_sn7h3c0 F;
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_epvducg_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_trqfvmjtt4sij t3;
    gm_f_list_epvducg_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t4 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
    gm_b16_8 t6 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tk2lc304hfpci *)gm_out) + 0), t2);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tk2lc304hfpci *)gm_out) + 40), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tk2lc304hfpci *)gm_out) + 80), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tk2lc304hfpci *)gm_out) + 96), t7);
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
inline __attribute__((aligned(4))) uint64_t gm_f_optimized_unit_count_5mur81l(void * a0, uint64_t a1, gm_tf5srh4mp4b3i a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_optimized_unit_count_5mur81l F;
    void * gm_l0; /* parts */
    uint64_t gm_l1; /* cpus */
    gm_tf5srh4mp4b3i gm_l2; /* forced */
    uint64_t gm_l3; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l2))[8] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
            gm_l3 = t5;
            uint64_t t6 = gm_l3;
            uint64_t t7 = (t6 < ((uint64_t)1ULL) ? ((uint64_t)1ULL) : (t6 > ((uint64_t)8ULL) ? ((uint64_t)8ULL) : t6));
            F.ret = t7;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 64) + 8));
    if (((uint64_t)4194304ULL) == 0) gm_trap("division by zero", gm_srccfhjr4r9mdef, 74, 6);
    uint64_t t10 = (uint64_t)(t9 / ((uint64_t)4194304ULL));
    uint64_t t11 = gm_l1;
    uint64_t t12 = (t11 < ((uint64_t)1ULL) ? ((uint64_t)1ULL) : (t11 > ((uint64_t)8ULL) ? ((uint64_t)8ULL) : t11));
    uint64_t t13 = (t10 < ((uint64_t)1ULL) ? ((uint64_t)1ULL) : (t10 > t12 ? t12 : t10));
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_program_on_path_fm43kjf(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_program_on_path_fm43kjf F;
    gm_b16_8 gm_l0; /* prog */
    GM_STACK_CHECK(&F, 61u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    gm_th2lqbo77pvsc gm_l2;
    gm_b16_8 t5 = gm_l0;
    gm_f_find_on_path_of7fh3l((void *)&gm_l2, (void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
            if (t6) {
                goto gm_lb2;
            }
            gm_l1 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l1 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srchhdunc42909u, 125, 75);
    }
gm_lb1:;
    uint8_t t7 = gm_l1;
    F.ret = t7;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_program_on_path_fm43kjf_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_program_on_path_fm43kjf F;
    gm_b16_8 gm_l0; /* prog */
    GM_STACK_CHECK(&F, 61u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    gm_th2lqbo77pvsc gm_l2;
    gm_b16_8 t5 = gm_l0;
    gm_f_find_on_path_of7fh3l_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            uint8_t t6 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
            if (t6) {
                goto gm_lb2;
            }
            gm_l1 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l1 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srchhdunc42909u, 125, 75);
    }
gm_lb1:;
    uint8_t t7 = gm_l1;
    F.ret = t7;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_runtime_source_skilk06(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_runtime_source_skilk06 F;
    void * gm_l0; /* b */
    uint8_t gm_l1; /* safe */
    GM_STACK_CHECK(&F, 186u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t t2 = gm_l1;
    gm_b16_8 t3 = gm_f_safe_prelude_1sfobp7(t2);
    void * t4 = gm_l0;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)t4) + 264));
    void * t6 = gm_l0;
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)t6) + 280));
    gm_tfeab279c16rr t8;
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 32), t7);
    gm_b16_8 t9 = gm_f_format_v0ke17e((void *)NULL, cx, NULL, &t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_runtime_source_skilk06_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_runtime_source_skilk06 F;
    void * gm_l0; /* b */
    uint8_t gm_l1; /* safe */
    GM_STACK_CHECK(&F, 186u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t t2 = gm_l1;
    gm_b16_8 t3 = gm_f_safe_prelude_1sfobp7(t2);
    void * t4 = gm_l0;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)t4) + 264));
    void * t6 = gm_l0;
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)t6) + 280));
    gm_tfeab279c16rr t8;
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t3);
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 16), t5);
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 32), t7);
    gm_b16_8 t9 = gm_f_format_v0ke17e_sso7d0d((void *)NULL, cx, NULL, &t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_safe_prelude_1sfobp7(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_safe_prelude_1sfobp7 F;
    uint8_t gm_l0; /* safe */
    GM_STACK_CHECK_SHALLOW(&F, 98u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    uint8_t t2 = gm_l0;
    if (t2) {
        gm_b16_8 t3;
        GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s20hc0vhilitd));
        GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(18));
        gm_l1 = t3;
    } else {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(0));
        gm_l1 = t4;
    }
    gm_b16_8 t5 = gm_l1;
    F.ret = t5;
    goto gm_fret;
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
inline __attribute__((aligned(4))) uint64_t gm_f_unit_count_dk0d2e4(void * a0, uint64_t a1, gm_tf5srh4mp4b3i a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unit_count_dk0d2e4 F;
    void * gm_l0; /* parts */
    uint64_t gm_l1; /* cpus */
    gm_tf5srh4mp4b3i gm_l2; /* forced */
    uint64_t gm_l3; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        {
            uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l2))[8] != 0);
            if (!t4) {
                goto gm_lb2;
            }
            uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
            gm_l3 = t5;
            uint64_t t6 = gm_l3;
            uint64_t t7 = (t6 < ((uint64_t)1ULL) ? ((uint64_t)1ULL) : (t6 > ((uint64_t)8ULL) ? ((uint64_t)8ULL) : t6));
            F.ret = t7;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t8 = gm_l0;
    uint64_t t9 = GM_LD(uint64_t, ((((uint8_t *)t8) + 64) + 8));
    if (((uint64_t)98304ULL) == 0) gm_trap("division by zero", gm_srccfhjr4r9mdef, 82, 6);
    uint64_t t10 = (uint64_t)(t9 / ((uint64_t)98304ULL));
    uint64_t t11 = gm_l1;
    uint64_t t12 = (t11 < ((uint64_t)1ULL) ? ((uint64_t)1ULL) : (t11 > ((uint64_t)8ULL) ? ((uint64_t)8ULL) : t11));
    uint64_t t13 = (t10 < ((uint64_t)1ULL) ? ((uint64_t)1ULL) : (t10 > t12 ? t12 : t10));
    F.ret = t13;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_path_3tdv4sg(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_unit_path_3tdv4sg F;
    gm_b16_8 gm_l0; /* exe */
    uint64_t gm_l1; /* i */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l2;
    uint64_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        gm_b16_8 t4 = gm_l0;
        gm_tnpifv20irnph t5;
        GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
        gm_b16_8 t6 = gm_f_format_cncadt9((void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
        gm_l2 = t7;
    } else {
        gm_b16_8 t8 = gm_l0;
        uint64_t t9 = gm_l1;
        gm_t3877pk7lv748 t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(uint64_t, ((uint8_t *)&t10 + 16), t9);
        gm_b16_8 t11 = gm_f_format_4hckftk((void *)NULL, cx, NULL, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&t11));
        gm_l2 = t12;
    }
    gm_b16_8 t13 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_unit_path_3tdv4sg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_unit_path_3tdv4sg F;
    gm_b16_8 gm_l0; /* exe */
    uint64_t gm_l1; /* i */
    GM_STACK_CHECK(&F, 241u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l2;
    uint64_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        gm_b16_8 t4 = gm_l0;
        gm_tnpifv20irnph t5;
        GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t4);
        gm_b16_8 t6 = gm_f_format_cncadt9_sso7d0d((void *)NULL, cx, NULL, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t7 = GM_LD(gm_b16_8, ((uint8_t *)&t6));
        gm_l2 = t7;
    } else {
        gm_b16_8 t8 = gm_l0;
        uint64_t t9 = gm_l1;
        gm_t3877pk7lv748 t10;
        GM_ST(gm_b16_8, ((uint8_t *)&t10 + 0), t8);
        GM_ST(uint64_t, ((uint8_t *)&t10 + 16), t9);
        gm_b16_8 t11 = gm_f_format_4hckftk_sso7d0d((void *)NULL, cx, NULL, &t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&t11));
        gm_l2 = t12;
    }
    gm_b16_8 t13 = gm_l2;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_wasi_link_flags_6mu198c(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_wasi_link_flags_6mu198c F;
    GM_STACK_CHECK(&F, 172u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_epvducg((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l0 = t2;
    void * t3 = (void *)((uint8_t *)&F.l0);
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s5lecs8v1je8f));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(17));
    gm_b0_1 t5 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l0);
    gm_t19enj90vg8bd t7;
    GM_ST(int32_t, ((uint8_t *)&t7 + 0), ((int32_t)67108864LL));
    gm_b16_8 t8 = gm_f_format_46627ts((void *)NULL, cx, NULL, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    gm_b0_1 t10 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t6, t9);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_wasi_link_flags_6mu198c_sso7d0d(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_wasi_link_flags_6mu198c F;
    GM_STACK_CHECK(&F, 172u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_trqfvmjtt4sij t2;
    gm_f_list_epvducg_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l0 = t2;
    void * t3 = (void *)((uint8_t *)&F.l0);
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(gm_s5lecs8v1je8f));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(17));
    gm_b0_1 t5 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l0);
    gm_t19enj90vg8bd t7;
    GM_ST(int32_t, ((uint8_t *)&t7 + 0), ((int32_t)67108864LL));
    gm_b16_8 t8 = gm_f_format_46627ts_sso7d0d((void *)NULL, cx, NULL, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
    gm_b0_1 t10 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t6, t9);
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
inline __attribute__((aligned(4))) uint8_t gm_f_wasi_target_lp6g335(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wasi_target_lp6g335 F;
    GM_STACK_CHECK_SHALLOW(&F, 35u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 24));
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_svl13be5ca8rt));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    uint8_t t4 = (gm_eq0iqiubfm7e(((uint8_t *)&t2), ((uint8_t *)&t3)));
    F.ret = t4;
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
inline __attribute__((aligned(4))) void gm_f_base_cflags_irg71ui(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_base_cflags_irg71ui F;
    GM_STACK_CHECK(&F, 170u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t4;
        gm_f_list_epvducg((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t4;
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    void * t6 = (void *)((uint8_t *)gm_c9kbl60m0p1);
    uint64_t t7 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(((uint8_t *)t6 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(t7));
    gm_b0_1 t9 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t5, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 24));
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_s048hmhpmbi7c));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(7));
            uint8_t t12 = (!gm_eq0iqiubfm7e(((uint8_t *)&t10), ((uint8_t *)&t11)));
            if (!t12) {
                goto gm_lb2;
            }
            gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 24));
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_svl13be5ca8rt));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(4));
            uint8_t t15 = (!gm_eq0iqiubfm7e(((uint8_t *)&t13), ((uint8_t *)&t14)));
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sguhoqhco0rfk));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(8));
            gm_b0_1 t18 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t16, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) void gm_f_base_cflags_irg71ui_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_base_cflags_irg71ui F;
    GM_STACK_CHECK(&F, 170u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t4;
        gm_f_list_epvducg_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t4;
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    void * t6 = (void *)((uint8_t *)gm_c9kbl60m0p1);
    uint64_t t7 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(((uint8_t *)t6 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(t7));
    gm_b0_1 t9 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t5, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 24));
            gm_b16_8 t11;
            GM_ST(void *, (uint8_t *)&t11, (void *)(gm_s048hmhpmbi7c));
            GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(7));
            uint8_t t12 = (!gm_eq0iqiubfm7e(((uint8_t *)&t10), ((uint8_t *)&t11)));
            if (!t12) {
                goto gm_lb2;
            }
            gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 24));
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_svl13be5ca8rt));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(4));
            uint8_t t15 = (!gm_eq0iqiubfm7e(((uint8_t *)&t13), ((uint8_t *)&t14)));
            if (!t15) {
                goto gm_lb2;
            }
            void * t16 = (void *)((uint8_t *)&F.l1);
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sguhoqhco0rfk));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(8));
            gm_b0_1 t18 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t16, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) void gm_f_build_flags_sn2j41p(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_build_flags_sn2j41p F;
    void * gm_l0; /* opts */
    gm_th2lqbo77pvsc gm_l1; /* version */
    GM_STACK_CHECK(&F, 303u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij gm_l3;
    {
        void * t4 = gm_l0;
        gm_trqfvmjtt4sij t5;
        gm_f_base_cflags_irg71ui((void *)&t5, (void *)NULL, cx, NULL, &(*(gm_ta606rss5bi4r *)(((uint8_t *)t4) + 440)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t5;
    }
    void * t6 = (void *)((uint8_t *)&F.l2);
    void * t7 = gm_l0;
    gm_b16_8 t8 = gm_f_opt_level_gnm5dcm(t7);
    gm_b0_1 t9 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t6, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            void * t10 = gm_l0;
            gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t10) + 4));
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
            uint8_t t13 = (uint8_t)((t12 == ((uint8_t)3ULL)));
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = gm_l0;
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t14) + 33));
            uint8_t t16 = (uint8_t)!t15;
            if (!t16) {
                goto gm_lb2;
            }
            void * t17 = (void *)((uint8_t *)&F.l2);
            gm_b16_8 t18;
            GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sfa3rhi9o7p3f));
            GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(20));
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)3ULL));
            gm_b0_1 t20 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t17, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t21 = (void *)((uint8_t *)&F.l2);
        void * t22 = gm_l0;
        gm_th2lqbo77pvsc t23 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)a1));
        gm_f_gcc_flags_2b8pv2r((void *)&gm_l3, (void *)NULL, cx, NULL, t22, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        gm_b0_1 t26 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t21, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t27 = gm_l0;
    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 33));
    if (t28) {
        void * t29 = (void *)((uint8_t *)&F.l2);
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_sn0peadng5i31));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(2));
        gm_b0_1 t31 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t29, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) void gm_f_build_flags_sn2j41p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_build_flags_sn2j41p F;
    void * gm_l0; /* opts */
    gm_th2lqbo77pvsc gm_l1; /* version */
    GM_STACK_CHECK(&F, 303u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_trqfvmjtt4sij gm_l3;
    {
        void * t4 = gm_l0;
        gm_trqfvmjtt4sij t5;
        gm_f_base_cflags_irg71ui_sso7d0d((void *)&t5, (void *)NULL, cx, NULL, &(*(gm_ta606rss5bi4r *)(((uint8_t *)t4) + 440)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t5;
    }
    void * t6 = (void *)((uint8_t *)&F.l2);
    void * t7 = gm_l0;
    gm_b16_8 t8 = gm_f_opt_level_gnm5dcm(t7);
    gm_b0_1 t9 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t6, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            void * t10 = gm_l0;
            gm_t9qkh0rsooc8d t11 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t10) + 4));
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&t11) + 0));
            uint8_t t13 = (uint8_t)((t12 == ((uint8_t)3ULL)));
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = gm_l0;
            uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)t14) + 33));
            uint8_t t16 = (uint8_t)!t15;
            if (!t16) {
                goto gm_lb2;
            }
            void * t17 = (void *)((uint8_t *)&F.l2);
            gm_b16_8 t18;
            GM_ST(void *, (uint8_t *)&t18, (void *)(gm_sfa3rhi9o7p3f));
            GM_ST(uintptr_t, (uint8_t *)&t18 + 8, (uintptr_t)(20));
            gm_t9qkh0rsooc8d t19;
            GM_ST(uint8_t, ((uint8_t *)&t19 + 0), ((uint8_t)3ULL));
            gm_b0_1 t20 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t17, t18);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t21 = (void *)((uint8_t *)&F.l2);
        void * t22 = gm_l0;
        gm_th2lqbo77pvsc t23 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)a1));
        gm_f_gcc_flags_2b8pv2r_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t22, &t23);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        gm_b0_1 t26 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t21, t25);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t27 = gm_l0;
    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t27) + 33));
    if (t28) {
        void * t29 = (void *)((uint8_t *)&F.l2);
        gm_b16_8 t30;
        GM_ST(void *, (uint8_t *)&t30, (void *)(gm_sn0peadng5i31));
        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(2));
        gm_b0_1 t31 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t29, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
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
inline __attribute__((aligned(4))) uint8_t gm_f_build_object_r4906f3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_build_object_r4906f3 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* path */
    gm_b16_8 gm_l3; /* obj */
    GM_STACK_CHECK(&F, 1312u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_b16_8 gm_l7;
    gm_th6ndr6oc82uc gm_l8;
    uint8_t t2 = (uint8_t)(((((uint8_t *)&F.l2) + 8))[16] != 0);
    if (t2) {
        gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 8));
        gm_l3 = t3;
    } else {
        gm_b16_8 t4 = gm_l1;
        gm_b16_8 t5 = gm_f_stem_of_t9qmlhi((void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t6;
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t5);
        gm_b16_8 t7 = gm_f_format_pf7dqps((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        gm_l3 = t8;
    }
    uint8_t t9 = (uint8_t)(((((uint8_t *)&F.l2) + 504))[56] != 0);
    if (t9) {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&F.l2) + 504), 56);
    } else {
        uint8_t t10 = (uint8_t)(((((uint8_t *)&F.l2) + 568))[16] != 0);
        if (t10) {
            gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 568));
            gm_l7 = t11;
        } else {
            gm_b16_8 t12;
            GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(0));
            gm_l7 = t12;
        }
        gm_b16_8 t13 = gm_l7;
        if (gm_pf454qfrpt6r(cx, gm_s5lqhiu2bn6of, 7, gm_srcqr4ch56kv6bv, 52, 9)) {
            goto gm_lad;
        }
        if ((GM_LD(uintptr_t, ((uint8_t *)&t13) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t13)), GM_LD(uintptr_t, ((uint8_t *)&t13) + 8), gm_srcqr4ch56kv6bv, 52, 9))) {
            goto gm_lad;
        }
        if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcqr4ch56kv6bv, 52, 9)) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t14 = gm_l0;
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 992) + 8));
    uint8_t t16 = ((t15 == ((uint64_t)0ULL)));
    if (t16) {
        if (gm_pf454qfrpt6r(cx, gm_skm48m2qkkghv, 115, gm_srcqr4ch56kv6bv, 56, 9)) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_go2qg0b((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t17;
    }
    void * t18 = (void *)((uint8_t *)&F.l5);
    void * t19 = gm_l0;
    gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)t19) + 1032));
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
    gm_b0_1 t22 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t18, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t23 = gm_l0;
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        gm_b16_8 t26 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
        gm_t4f862nh4dv5t t28 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)&F.l2));
        gm_f_generate_program_9mr9pv8((void *)&gm_l8, (void *)NULL, cx, NULL, t23, t25, t27, ((uint8_t)0), &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l8))[296] != 0);
    if (t29) {
        memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l8), 296);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t30 = (void *)((uint8_t *)&F.l6);
        void * t31 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t32 = gm_l3;
        uint8_t t33 = gm_f_compile_object_k7kbtpr((void *)NULL, cx, NULL, t30, t31, t32, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t33;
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
inline __attribute__((aligned(4))) uint8_t gm_f_build_object_r4906f3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_build_object_r4906f3 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* path */
    gm_b16_8 gm_l3; /* obj */
    GM_STACK_CHECK(&F, 1312u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    gm_b16_8 gm_l7;
    gm_th6ndr6oc82uc gm_l8;
    uint8_t t2 = (uint8_t)(((((uint8_t *)&F.l2) + 8))[16] != 0);
    if (t2) {
        gm_b16_8 t3 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 8));
        gm_l3 = t3;
    } else {
        gm_b16_8 t4 = gm_l1;
        gm_b16_8 t5 = gm_f_stem_of_t9qmlhi_sso7d0d((void *)NULL, cx, NULL, t4);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t6;
        GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t5);
        gm_b16_8 t7 = gm_f_format_pf7dqps_sso7d0d((void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
        gm_l3 = t8;
    }
    uint8_t t9 = (uint8_t)(((((uint8_t *)&F.l2) + 504))[56] != 0);
    if (t9) {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&F.l2) + 504), 56);
    } else {
        uint8_t t10 = (uint8_t)(((((uint8_t *)&F.l2) + 568))[16] != 0);
        if (t10) {
            gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 568));
            gm_l7 = t11;
        } else {
            gm_b16_8 t12;
            GM_ST(void *, (uint8_t *)&t12, (void *)(gm_sr4qbrk6tlgaa));
            GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(0));
            gm_l7 = t12;
        }
        gm_b16_8 t13 = gm_l7;
        if (gm_pf454qfrpt6r(cx, gm_s5lqhiu2bn6of, 7, gm_srcqr4ch56kv6bv, 52, 9)) {
            goto gm_lad;
        }
        if ((GM_LD(uintptr_t, ((uint8_t *)&t13) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t13)), GM_LD(uintptr_t, ((uint8_t *)&t13) + 8), gm_srcqr4ch56kv6bv, 52, 9))) {
            goto gm_lad;
        }
        if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcqr4ch56kv6bv, 52, 9)) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t14 = gm_l0;
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 992) + 8));
    uint8_t t16 = ((t15 == ((uint64_t)0ULL)));
    if (t16) {
        if (gm_pf454qfrpt6r(cx, gm_skm48m2qkkghv, 115, gm_srcqr4ch56kv6bv, 56, 9)) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t17;
        gm_f_list_go2qg0b_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t17;
    }
    void * t18 = (void *)((uint8_t *)&F.l5);
    void * t19 = gm_l0;
    gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)t19) + 1032));
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
    gm_b0_1 t22 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t18, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t23 = gm_l0;
        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&t24));
        gm_b16_8 t26 = gm_f_empty_slice_d914i5u();
        gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
        gm_t4f862nh4dv5t t28 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)&F.l2));
        gm_f_generate_program_9mr9pv8_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t23, t25, t27, ((uint8_t)0), &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t29 = (uint8_t)((((uint8_t *)&gm_l8))[296] != 0);
    if (t29) {
        memmove(((uint8_t *)&F.l6), ((uint8_t *)&gm_l8), 296);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t30 = (void *)((uint8_t *)&F.l6);
        void * t31 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t32 = gm_l3;
        uint8_t t33 = gm_f_compile_object_k7kbtpr_sso7d0d((void *)NULL, cx, NULL, t30, t31, t32, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t33;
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
inline __attribute__((aligned(4))) uint8_t gm_f_build_vkmrjt3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, const void * a3) {
    struct gm_fr_build_vkmrjt3 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* root */
    gm_b16_8 gm_l2; /* path */
    gm_b16_8 gm_l4; /* o */
    gm_b16_8 gm_l5; /* name */
    gm_b16_8 gm_l6; /* exe */
    gm_b16_8 gm_l7; /* printers */
    GM_STACK_CHECK(&F, 606u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&F.l3, a3, sizeof F.l3);
    gm_b16_8 gm_l8;
    gm_b16_8 gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l3) + 440) + 24));
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(gm_soo4rtckloi4d));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(12));
    uint8_t t8 = (gm_eq0iqiubfm7e(((uint8_t *)&t6), ((uint8_t *)&t7)));
    if (t8) {
        void * t9 = gm_l0;
        gm_b16_8 t10 = gm_l2;
        uint8_t t11 = gm_f_build_object_r4906f3((void *)NULL, cx, NULL, t9, t10, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t11;
        goto gm_fret;
    }
    {
        {
            uint8_t t12 = (uint8_t)(((((uint8_t *)&F.l3) + 8))[16] != 0);
            if (!t12) {
                goto gm_lb2;
            }
            gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 8));
            gm_l4 = t13;
            gm_b16_8 t14 = gm_l4;
            uint8_t t15 = gm_f_has_extension_sdfv93u((void *)NULL, cx, NULL, t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t15) {
                gm_b16_8 t16 = gm_l4;
                gm_l8 = t16;
            } else {
                void * t17 = (void *)((uint8_t *)&F.l3);
                gm_b16_8 t18 = gm_l4;
                gm_b16_8 t19 = gm_f_native_exe_name_rqchv3n((void *)NULL, cx, NULL, t17, t18);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t19;
            }
            gm_b16_8 t20 = gm_l8;
            gm_l6 = t20;
            goto gm_lb1;
        }
gm_lb2:;
        gm_b16_8 t21 = gm_l2;
        gm_b16_8 t22 = gm_f_default_exe_194tkju(t21);
        gm_l5 = t22;
        void * t23 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t24 = gm_l5;
        uint8_t t25 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t25) {
            gm_b16_8 t26 = gm_l5;
            gm_b16_8 t27 = gm_l2;
            gm_b16_8 t28 = gm_f_stem_of_t9qmlhi((void *)NULL, cx, NULL, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t29 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t26, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t29;
        } else {
            gm_b16_8 t30 = gm_l5;
            gm_l9 = t30;
        }
        gm_b16_8 t31 = gm_l9;
        gm_b16_8 t32 = gm_f_native_exe_name_rqchv3n((void *)NULL, cx, NULL, t23, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t32;
    }
gm_lb1:;
    gm_b16_8 t33 = gm_l6;
    gm_l6 = t33;
    void * t34 = gm_l0;
    uint64_t t35 = gm_l1;
    gm_b16_8 t36 = gm_l6;
    uint8_t t37 = gm_f_compile_cdm3hj7((void *)NULL, cx, NULL, t34, t35, t36, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l3)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t38 = (uint8_t)!t37;
    if (t38) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 33));
            if (!t39) {
                goto gm_lb4;
            }
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 32));
            uint8_t t41 = (uint8_t)!t40;
            if (!t41) {
                goto gm_lb4;
            }
            gm_b16_8 t42;
            GM_ST(void *, (uint8_t *)&t42, (void *)(gm_skp6qpvju2t5u));
            GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(18));
            gm_f_runtime_text_37culso((void *)&gm_l10, (void *)NULL, cx, NULL, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
            if (t43) {
                gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l7 = t44;
            } else {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            gm_b16_8 t45 = gm_l6;
            gm_b16_8 t46 = gm_l7;
            uint8_t t47 = gm_f_write_lldb_formatters_m0rjk7q((void *)NULL, cx, NULL, t45, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t47;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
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
inline __attribute__((aligned(4))) uint8_t gm_f_build_vkmrjt3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, const void * a3) {
    struct gm_fr_build_vkmrjt3 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* root */
    gm_b16_8 gm_l2; /* path */
    gm_b16_8 gm_l4; /* o */
    gm_b16_8 gm_l5; /* name */
    gm_b16_8 gm_l6; /* exe */
    gm_b16_8 gm_l7; /* printers */
    GM_STACK_CHECK(&F, 606u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&F.l3, a3, sizeof F.l3);
    gm_b16_8 gm_l8;
    gm_b16_8 gm_l9;
    gm_th2lqbo77pvsc gm_l10;
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l3) + 440) + 24));
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(gm_soo4rtckloi4d));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(12));
    uint8_t t8 = (gm_eq0iqiubfm7e(((uint8_t *)&t6), ((uint8_t *)&t7)));
    if (t8) {
        void * t9 = gm_l0;
        gm_b16_8 t10 = gm_l2;
        uint8_t t11 = gm_f_build_object_r4906f3_sso7d0d((void *)NULL, cx, NULL, t9, t10, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l3)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t11;
        goto gm_fret;
    }
    {
        {
            uint8_t t12 = (uint8_t)(((((uint8_t *)&F.l3) + 8))[16] != 0);
            if (!t12) {
                goto gm_lb2;
            }
            gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 8));
            gm_l4 = t13;
            gm_b16_8 t14 = gm_l4;
            uint8_t t15 = gm_f_has_extension_sdfv93u_sso7d0d((void *)NULL, cx, NULL, t14);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t15) {
                gm_b16_8 t16 = gm_l4;
                gm_l8 = t16;
            } else {
                void * t17 = (void *)((uint8_t *)&F.l3);
                gm_b16_8 t18 = gm_l4;
                gm_b16_8 t19 = gm_f_native_exe_name_rqchv3n_sso7d0d((void *)NULL, cx, NULL, t17, t18);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t19;
            }
            gm_b16_8 t20 = gm_l8;
            gm_l6 = t20;
            goto gm_lb1;
        }
gm_lb2:;
        gm_b16_8 t21 = gm_l2;
        gm_b16_8 t22 = gm_f_default_exe_194tkju(t21);
        gm_l5 = t22;
        void * t23 = (void *)((uint8_t *)&F.l3);
        gm_b16_8 t24 = gm_l5;
        uint8_t t25 = gm_f_is_dir_6sd3mnh((void *)NULL, cx, NULL, t24);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t25) {
            gm_b16_8 t26 = gm_l5;
            gm_b16_8 t27 = gm_l2;
            gm_b16_8 t28 = gm_f_stem_of_t9qmlhi_sso7d0d((void *)NULL, cx, NULL, t27);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t29 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t26, t28);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l9 = t29;
        } else {
            gm_b16_8 t30 = gm_l5;
            gm_l9 = t30;
        }
        gm_b16_8 t31 = gm_l9;
        gm_b16_8 t32 = gm_f_native_exe_name_rqchv3n_sso7d0d((void *)NULL, cx, NULL, t23, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t32;
    }
gm_lb1:;
    gm_b16_8 t33 = gm_l6;
    gm_l6 = t33;
    void * t34 = gm_l0;
    uint64_t t35 = gm_l1;
    gm_b16_8 t36 = gm_l6;
    uint8_t t37 = gm_f_compile_cdm3hj7_sso7d0d((void *)NULL, cx, NULL, t34, t35, t36, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l3)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t38 = (uint8_t)!t37;
    if (t38) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 33));
            if (!t39) {
                goto gm_lb4;
            }
            uint8_t t40 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 32));
            uint8_t t41 = (uint8_t)!t40;
            if (!t41) {
                goto gm_lb4;
            }
            gm_b16_8 t42;
            GM_ST(void *, (uint8_t *)&t42, (void *)(gm_skp6qpvju2t5u));
            GM_ST(uintptr_t, (uint8_t *)&t42 + 8, (uintptr_t)(18));
            gm_f_runtime_text_37culso_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t42);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t43 = (uint8_t)((((uint8_t *)&gm_l10))[16] != 0);
            if (t43) {
                gm_b16_8 t44 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
                gm_l7 = t44;
            } else {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            gm_b16_8 t45 = gm_l6;
            gm_b16_8 t46 = gm_l7;
            uint8_t t47 = gm_f_write_lldb_formatters_m0rjk7q_sso7d0d((void *)NULL, cx, NULL, t45, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t47;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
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
__attribute__((aligned(4))) uint8_t gm_f_compile_built_8o9nmfu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_compile_built_8o9nmfu F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l1; /* exe */
    gm_b16_8 gm_l3; /* object */
    void * gm_l4; /* generated */
    gm_b16_8 gm_l5; /* c_file */
    uint8_t gm_l6; /* safe */
    gm_t6j6smj7qoctu gm_l7; /* split */
    gm_b16_8 gm_l8; /* code */
    gm_b16_8 gm_l9; /* text */
    gm_b16_8 gm_l13; /* e */
    GM_STACK_CHECK(&F, 1503u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    uint8_t gm_l14;
    gm_ttu09lij36f8c gm_l15;
    gm_b16_8 gm_l16;
    gm_tk2lc304hfpci gm_l17;
    gm_tllkbcpqeka9b gm_l18;
    {
        {
            {
                void * t9 = gm_l0;
                uint8_t t10 = (uint8_t)(((((uint8_t *)t9) + 224))[16] != 0);
                if (!t10) {
                    goto gm_lb3;
                }
                gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t9) + 224));
                gm_l3 = t11;
                void * t12 = gm_l0;
                gm_b16_8 t13 = gm_l3;
                gm_b16_8 t14 = gm_l1;
                uint8_t t15 = gm_f_link_native_4kmnfh7((void *)NULL, cx, NULL, t12, t13, t14, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t15;
                goto gm_fret;
            }
gm_lb3:;
        }
gm_lb2:;
        void * t16 = gm_l0;
        void * t17 = (void *)((uint8_t *)t16);
        gm_l4 = t17;
        gm_b16_8 t18 = gm_l1;
        gm_tnpifv20irnph t19;
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t18);
        gm_b16_8 t20 = gm_f_format_cncadt9((void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t20;
        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 32));
        if (t21) {
            gm_t9qkh0rsooc8d t22 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 4));
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&t22) + 0));
            uint8_t t24 = (uint8_t)((t23 == ((uint8_t)2ULL)));
            gm_t9qkh0rsooc8d t25;
            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)2ULL));
            gm_l6 = t24;
            {
                {
                    {
                        void * t26 = gm_l0;
                        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 33));
                        gm_f_emitted_units_7f3nie0((void *)&gm_l15, (void *)NULL, cx, NULL, t26, t27);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l15))[32] != 0);
                    if (!t28) {
                        goto gm_lb5;
                    }
                    {
                        memmove(((uint8_t *)&gm_l7), ((uint8_t *)&gm_l15), 32);
                    }
                    {
                        void * t29 = gm_l0;
                        gm_b16_8 t30 = gm_l1;
                        uint8_t t31 = gm_l6;
                        uint8_t t32 = gm_f_write_units_hc5dqp8((void *)NULL, cx, NULL, t29, &(*(gm_t6j6smj7qoctu *)((uint8_t *)&gm_l7)), t30, t31);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t32;
                        goto gm_fret;
                    }
                }
gm_lb5:;
            }
gm_lb4:;
            uint8_t t33 = gm_l6;
            gm_b16_8 t34 = gm_f_safe_prelude_1sfobp7(t33);
            void * t35 = gm_l0;
            gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t35) + 264));
            void * t37 = gm_l0;
            gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 280));
            void * t39 = gm_l4;
            gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)t39));
            gm_t0uuhaljsf410 t41;
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t34);
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 16), t36);
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 32), t38);
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 48), t40);
            gm_b16_8 t42 = gm_f_format_79n8l9f((void *)NULL, cx, NULL, &t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t42;
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 33));
            if (t43) {
                gm_b16_8 t44 = gm_l8;
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
                gm_b16_8 t46 = gm_l5;
                gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
                gm_b16_8 t48 = gm_f_absolute_6pqhsaj((void *)NULL, cx, NULL, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t49 = gm_f_resolve_lines_h4bf30f((void *)NULL, cx, NULL, t45, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l9 = t49;
            } else {
                gm_b16_8 t50 = gm_l8;
                gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
                gm_l9 = t51;
            }
            gm_b16_8 t52 = gm_l5;
            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
            gm_b16_8 t54 = gm_l9;
            uint8_t t55 = gm_f_write_generated_c_kb09043((void *)NULL, cx, NULL, t53, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t55;
            goto gm_fret;
        }
        uint8_t t56 = (uint8_t)(((((uint8_t *)&F.l2) + 504))[56] != 0);
        if (t56) {
            memmove(((uint8_t *)&F.l10), (((uint8_t *)&F.l2) + 504), 56);
        } else {
            uint8_t t57 = (uint8_t)(((((uint8_t *)&F.l2) + 568))[16] != 0);
            if (t57) {
                gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 568));
                gm_l16 = t58;
            } else {
                gm_b16_8 t59;
                GM_ST(void *, (uint8_t *)&t59, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(0));
                gm_l16 = t59;
            }
            gm_b16_8 t60 = gm_l16;
            if (gm_pf454qfrpt6r(cx, gm_s5lqhiu2bn6of, 7, gm_srcqr4ch56kv6bv, 238, 9)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t60) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t60)), GM_LD(uintptr_t, ((uint8_t *)&t60) + 8), gm_srcqr4ch56kv6bv, 238, 9))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcqr4ch56kv6bv, 238, 9)) {
                goto gm_lad;
            }
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        uint8_t t61 = (uint8_t)(((((uint8_t *)&F.l2) + 288))[120] != 0);
        if (t61) {
            memmove(((uint8_t *)&F.l11), (((uint8_t *)&F.l2) + 288), 120);
        } else {
            gm_tr8dvlu9ik4gj t62;
            gm_f_extras_joquqpb((void *)&t62, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l11 = t62;
        }
        {
            gm_tk2lc304hfpci t63;
            gm_f_no_link_sn7h3c0((void *)&t63, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l12 = t63;
        }
        void * t64 = (void *)((uint8_t *)&F.l11);
        uint8_t t65 = gm_f_is_empty_8l7niee(t64);
        uint8_t t66 = (uint8_t)!t65;
        if (t66) {
            {
                void * t67 = (void *)((uint8_t *)&F.l11);
                void * t68 = (void *)((uint8_t *)&F.l10);
                gm_b16_8 t69 = gm_l1;
                gm_t9qkh0rsooc8d t70 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 4));
                uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&t70) + 0));
                uint8_t t72 = (uint8_t)((t71 == ((uint8_t)0ULL)));
                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 33));
                gm_t9qkh0rsooc8d t74;
                GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)0ULL));
                gm_ta606rss5bi4r t75 = GM_LD(gm_ta606rss5bi4r, (((uint8_t *)&F.l2) + 440));
                gm_f_package_link_q0071pm((void *)&gm_l18, (void *)NULL, cx, NULL, t67, t68, t69, t72, t73, &t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t76 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
            if (t76) {
                memmove(((uint8_t *)&gm_l17), (((uint8_t *)&gm_l18) + 8), 112);
            } else {
                gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
                gm_l13 = t77;
                gm_b16_8 t78 = gm_l13;
                if ((GM_LD(uintptr_t, ((uint8_t *)&t78) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t78)), GM_LD(uintptr_t, ((uint8_t *)&t78) + 8), gm_srcqr4ch56kv6bv, 245, 13))) {
                    goto gm_lad;
                }
                if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcqr4ch56kv6bv, 245, 13)) {
                    goto gm_lad;
                }
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            {
                memmove(((uint8_t *)&F.l12), ((uint8_t *)&gm_l17), 112);
            }
        }
        {
            void * t79 = gm_l0;
            void * t80 = (void *)((uint8_t *)&F.l10);
            void * t81 = (void *)((uint8_t *)&F.l12);
            gm_b16_8 t82 = gm_l1;
            uint8_t t83 = gm_f_compile_c_bkb1gkm((void *)NULL, cx, NULL, t79, t80, t81, t82, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)));
            if (gm_unw.kind) {
                goto gm_ld8_1;
            }
            gm_l14 = t83;
        }
    }
    {
        {
            gm_t2cmv53p8kr8d t86 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt84;
            }
            gm_t2cmv53p8kr8d t87 = t86;
            gm_node wn88 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t87, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            void * t91 = (void *)((uint8_t *)&F.l12);
            gm_b0_1 t92 = gm_f_remove_objects_aoo0ki7_sb9n84p((void *)NULL, (&wn88), NULL, t91);
            if (gm_unw.kind) {
                goto gm_ll90;
            }
        }
        goto gm_ls93;
gm_ll90:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
        gm_unw.kind = GM_NONE; goto we89; }
        goto gm_lt84;
gm_ls93:;
gm_lb85:;
we89:;
        goto gm_ls94;
gm_lt84:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcqr4ch56kv6bv, 249, 11);
gm_ls94:;
    }
    goto gm_ls95;
gm_ld8_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        {
            gm_t2cmv53p8kr8d t98 = gm_f_cleanup_alloc_6ctj98l((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt96;
            }
            gm_t2cmv53p8kr8d t99 = t98;
            gm_node wn100 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t99, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            void * t103 = (void *)((uint8_t *)&F.l12);
            gm_b0_1 t104 = gm_f_remove_objects_aoo0ki7_sb9n84p((void *)NULL, (&wn100), NULL, t103);
            if (gm_unw.kind) {
                goto gm_ll102;
            }
        }
        goto gm_ls105;
gm_ll102:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
        gm_unw.kind = GM_NONE; goto we101; }
        goto gm_lt96;
gm_ls105:;
gm_lb97:;
we101:;
        goto gm_ls106;
gm_lt96:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcqr4ch56kv6bv, 249, 11);
gm_ls106:;
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls95:;
gm_lb1:;
    uint8_t t107 = gm_l14;
    F.ret = t107;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_compile_built_8o9nmfu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2) {
    struct gm_fr_compile_built_8o9nmfu F;
    void * gm_l0; /* b */
    gm_b16_8 gm_l1; /* exe */
    gm_b16_8 gm_l3; /* object */
    void * gm_l4; /* generated */
    gm_b16_8 gm_l5; /* c_file */
    uint8_t gm_l6; /* safe */
    gm_t6j6smj7qoctu gm_l7; /* split */
    gm_b16_8 gm_l8; /* code */
    gm_b16_8 gm_l9; /* text */
    gm_b16_8 gm_l13; /* e */
    GM_STACK_CHECK(&F, 1503u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l2, a2, sizeof F.l2);
    uint8_t gm_l14;
    gm_ttu09lij36f8c gm_l15;
    gm_b16_8 gm_l16;
    gm_tk2lc304hfpci gm_l17;
    gm_tllkbcpqeka9b gm_l18;
    {
        {
            {
                void * t9 = gm_l0;
                uint8_t t10 = (uint8_t)(((((uint8_t *)t9) + 224))[16] != 0);
                if (!t10) {
                    goto gm_lb3;
                }
                gm_b16_8 t11 = GM_LD(gm_b16_8, (((uint8_t *)t9) + 224));
                gm_l3 = t11;
                void * t12 = gm_l0;
                gm_b16_8 t13 = gm_l3;
                gm_b16_8 t14 = gm_l1;
                uint8_t t15 = gm_f_link_native_4kmnfh7_sso7d0d((void *)NULL, cx, NULL, t12, t13, t14, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t15;
                goto gm_fret;
            }
gm_lb3:;
        }
gm_lb2:;
        void * t16 = gm_l0;
        void * t17 = (void *)((uint8_t *)t16);
        gm_l4 = t17;
        gm_b16_8 t18 = gm_l1;
        gm_tnpifv20irnph t19;
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t18);
        gm_b16_8 t20 = gm_f_format_cncadt9_sso7d0d((void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l5 = t20;
        uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 32));
        if (t21) {
            gm_t9qkh0rsooc8d t22 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 4));
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&t22) + 0));
            uint8_t t24 = (uint8_t)((t23 == ((uint8_t)2ULL)));
            gm_t9qkh0rsooc8d t25;
            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)2ULL));
            gm_l6 = t24;
            {
                {
                    {
                        void * t26 = gm_l0;
                        uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 33));
                        gm_f_emitted_units_7f3nie0_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t26, t27);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l15))[32] != 0);
                    if (!t28) {
                        goto gm_lb5;
                    }
                    {
                        memmove(((uint8_t *)&gm_l7), ((uint8_t *)&gm_l15), 32);
                    }
                    {
                        void * t29 = gm_l0;
                        gm_b16_8 t30 = gm_l1;
                        uint8_t t31 = gm_l6;
                        uint8_t t32 = gm_f_write_units_hc5dqp8_sso7d0d((void *)NULL, cx, NULL, t29, &(*(gm_t6j6smj7qoctu *)((uint8_t *)&gm_l7)), t30, t31);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t32;
                        goto gm_fret;
                    }
                }
gm_lb5:;
            }
gm_lb4:;
            uint8_t t33 = gm_l6;
            gm_b16_8 t34 = gm_f_safe_prelude_1sfobp7(t33);
            void * t35 = gm_l0;
            gm_b16_8 t36 = GM_LD(gm_b16_8, (((uint8_t *)t35) + 264));
            void * t37 = gm_l0;
            gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 280));
            void * t39 = gm_l4;
            gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)t39));
            gm_t0uuhaljsf410 t41;
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 0), t34);
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 16), t36);
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 32), t38);
            GM_ST(gm_b16_8, ((uint8_t *)&t41 + 48), t40);
            gm_b16_8 t42 = gm_f_format_79n8l9f_sso7d0d((void *)NULL, cx, NULL, &t41);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t42;
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 33));
            if (t43) {
                gm_b16_8 t44 = gm_l8;
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
                gm_b16_8 t46 = gm_l5;
                gm_b16_8 t47 = GM_LD(gm_b16_8, ((uint8_t *)&t46));
                gm_b16_8 t48 = gm_f_absolute_6pqhsaj_sso7d0d((void *)NULL, cx, NULL, t47);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t49 = gm_f_resolve_lines_h4bf30f_sso7d0d((void *)NULL, cx, NULL, t45, t48);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l9 = t49;
            } else {
                gm_b16_8 t50 = gm_l8;
                gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&t50));
                gm_l9 = t51;
            }
            gm_b16_8 t52 = gm_l5;
            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)&t52));
            gm_b16_8 t54 = gm_l9;
            uint8_t t55 = gm_f_write_generated_c_kb09043_sso7d0d((void *)NULL, cx, NULL, t53, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t55;
            goto gm_fret;
        }
        uint8_t t56 = (uint8_t)(((((uint8_t *)&F.l2) + 504))[56] != 0);
        if (t56) {
            memmove(((uint8_t *)&F.l10), (((uint8_t *)&F.l2) + 504), 56);
        } else {
            uint8_t t57 = (uint8_t)(((((uint8_t *)&F.l2) + 568))[16] != 0);
            if (t57) {
                gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 568));
                gm_l16 = t58;
            } else {
                gm_b16_8 t59;
                GM_ST(void *, (uint8_t *)&t59, (void *)(gm_sr4qbrk6tlgaa));
                GM_ST(uintptr_t, (uint8_t *)&t59 + 8, (uintptr_t)(0));
                gm_l16 = t59;
            }
            gm_b16_8 t60 = gm_l16;
            if (gm_pf454qfrpt6r(cx, gm_s5lqhiu2bn6of, 7, gm_srcqr4ch56kv6bv, 238, 9)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t60) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t60)), GM_LD(uintptr_t, ((uint8_t *)&t60) + 8), gm_srcqr4ch56kv6bv, 238, 9))) {
                goto gm_lad;
            }
            if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcqr4ch56kv6bv, 238, 9)) {
                goto gm_lad;
            }
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        uint8_t t61 = (uint8_t)(((((uint8_t *)&F.l2) + 288))[120] != 0);
        if (t61) {
            memmove(((uint8_t *)&F.l11), (((uint8_t *)&F.l2) + 288), 120);
        } else {
            gm_tr8dvlu9ik4gj t62;
            gm_f_extras_joquqpb_sso7d0d((void *)&t62, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l11 = t62;
        }
        {
            gm_tk2lc304hfpci t63;
            gm_f_no_link_sn7h3c0_sso7d0d((void *)&t63, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l12 = t63;
        }
        void * t64 = (void *)((uint8_t *)&F.l11);
        uint8_t t65 = gm_f_is_empty_8l7niee(t64);
        uint8_t t66 = (uint8_t)!t65;
        if (t66) {
            {
                void * t67 = (void *)((uint8_t *)&F.l11);
                void * t68 = (void *)((uint8_t *)&F.l10);
                gm_b16_8 t69 = gm_l1;
                gm_t9qkh0rsooc8d t70 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l2) + 4));
                uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&t70) + 0));
                uint8_t t72 = (uint8_t)((t71 == ((uint8_t)0ULL)));
                uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&F.l2) + 33));
                gm_t9qkh0rsooc8d t74;
                GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)0ULL));
                gm_ta606rss5bi4r t75 = GM_LD(gm_ta606rss5bi4r, (((uint8_t *)&F.l2) + 440));
                gm_f_package_link_q0071pm_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t67, t68, t69, t72, t73, &t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t76 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
            if (t76) {
                memmove(((uint8_t *)&gm_l17), (((uint8_t *)&gm_l18) + 8), 112);
            } else {
                gm_b16_8 t77 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l18) + 8));
                gm_l13 = t77;
                gm_b16_8 t78 = gm_l13;
                if ((GM_LD(uintptr_t, ((uint8_t *)&t78) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t78)), GM_LD(uintptr_t, ((uint8_t *)&t78) + 8), gm_srcqr4ch56kv6bv, 245, 13))) {
                    goto gm_lad;
                }
                if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcqr4ch56kv6bv, 245, 13)) {
                    goto gm_lad;
                }
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            {
                memmove(((uint8_t *)&F.l12), ((uint8_t *)&gm_l17), 112);
            }
        }
        {
            void * t79 = gm_l0;
            void * t80 = (void *)((uint8_t *)&F.l10);
            void * t81 = (void *)((uint8_t *)&F.l12);
            gm_b16_8 t82 = gm_l1;
            uint8_t t83 = gm_f_compile_c_bkb1gkm_sso7d0d((void *)NULL, cx, NULL, t79, t80, t81, t82, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l2)));
            if (gm_unw.kind) {
                goto gm_ld8_1;
            }
            gm_l14 = t83;
        }
    }
    {
        {
            gm_t2cmv53p8kr8d t86 = gm_f_cleanup_alloc_6ctj98l_sso7d0d((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt84;
            }
            gm_t2cmv53p8kr8d t87 = t86;
            gm_node wn88 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t87, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            void * t91 = (void *)((uint8_t *)&F.l12);
            gm_b0_1 t92 = gm_f_remove_objects_aoo0ki7_sb9n84p((void *)NULL, (&wn88), NULL, t91);
            if (gm_unw.kind) {
                goto gm_ll90;
            }
        }
        goto gm_ls93;
gm_ll90:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
        gm_unw.kind = GM_NONE; goto we89; }
        goto gm_lt84;
gm_ls93:;
gm_lb85:;
we89:;
        goto gm_ls94;
gm_lt84:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcqr4ch56kv6bv, 249, 11);
gm_ls94:;
    }
    goto gm_ls95;
gm_ld8_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        {
            gm_t2cmv53p8kr8d t98 = gm_f_cleanup_alloc_6ctj98l_sso7d0d((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lt96;
            }
            gm_t2cmv53p8kr8d t99 = t98;
            gm_node wn100 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hdc8vom6of5j, .env = (void *)&t99, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            void * t103 = (void *)((uint8_t *)&F.l12);
            gm_b0_1 t104 = gm_f_remove_objects_aoo0ki7_sb9n84p((void *)NULL, (&wn100), NULL, t103);
            if (gm_unw.kind) {
                goto gm_ll102;
            }
        }
        goto gm_ls105;
gm_ll102:;
        if (gm_unw.kind == GM_BREAK && gm_unw.frame == &F.h && gm_unw.label == 0) {
        gm_unw.kind = GM_NONE; goto we101; }
        goto gm_lt96;
gm_ls105:;
gm_lb97:;
we101:;
        goto gm_ls106;
gm_lt96:;
        gm_trap("an exit left a deferred statement (§8.8)", gm_srcqr4ch56kv6bv, 249, 11);
gm_ls106:;
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls95:;
gm_lb1:;
    uint8_t t107 = gm_l14;
    F.ret = t107;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_compile_c_bkb1gkm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, const void * a4) {
    struct gm_fr_compile_c_bkb1gkm F;
    void * gm_l0; /* b */
    void * gm_l1; /* tc */
    void * gm_l2; /* link */
    gm_b16_8 gm_l3; /* exe */
    void * gm_l5; /* generated */
    gm_b16_8 gm_l6; /* opt */
    uint8_t gm_l7; /* debug */
    uint8_t gm_l8; /* safe */
    gm_tf5srh4mp4b3i gm_l9; /* forced */
    gm_b16_8 gm_l10; /* v */
    uint64_t gm_l11; /* cpus */
    uint64_t gm_l12; /* n */
    uint8_t gm_l13; /* separate */
    gm_th2lqbo77pvsc gm_l14; /* version */
    uint8_t gm_l15; /* lto */
    gm_th2lqbo77pvsc gm_l16; /* runtime */
    gm_th2lqbo77pvsc gm_l19; /* cached */
    gm_t6j6smj7qoctu gm_l20; /* split */
    gm_b16_8 gm_l22; /* objs */
    gm_b16_8 gm_l23; /* prelude */
    gm_th2lqbo77pvsc gm_l24; /* split_units */
    gm_b16_8 gm_l25; /* units */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_b16_8 gm_l28; /* u */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint64_t gm_l32; /* i */
    gm_b16_8 gm_l33; /* src */
    gm_b16_8 gm_l34; /* path */
    gm_b16_8 gm_l35; /* text */
    uint8_t gm_l37; /* wasi */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* i */
    uint8_t gm_l44; /* ok */
    gm_b16_8 gm_l45; /* <tmp> */
    uint64_t gm_l46; /* <tmp> */
    gm_b16_8 gm_l47; /* o */
    gm_b16_8 gm_l49; /* <tmp> */
    uint64_t gm_l50; /* <tmp> */
    gm_b16_8 gm_l51; /* f */
    gm_b16_8 gm_l53; /* objs */
    gm_b16_8 gm_l54; /* r */
    uint8_t gm_l56; /* ok */
    gm_b16_8 gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    gm_b16_8 gm_l59; /* o */
    gm_b16_8 gm_l60; /* e */
    GM_STACK_CHECK(&F, 4675u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&F.l4, a4, sizeof F.l4);
    gm_th2lqbo77pvsc gm_l61;
    gm_tf5srh4mp4b3i gm_l62;
    gm_tutnubt6u4hoq gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    gm_ttu09lij36f8c gm_l68;
    gm_tl572d7579hns gm_l69;
    uint8_t gm_l70;
    uint8_t gm_l71;
    uint8_t gm_l72;
    uint8_t gm_l73;
    uint8_t gm_l74;
    gm_tf1bjg81u0glv gm_l75;
    uint8_t gm_l76;
    uint8_t gm_l77;
    gm_trqfvmjtt4sij gm_l78;
    gm_trqfvmjtt4sij gm_l79;
    gm_tl572d7579hns gm_l80;
    {
        void * t65 = gm_l0;
        void * t66 = (void *)((uint8_t *)t65);
        gm_l5 = t66;
        void * t67 = gm_l5;
        uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t67) + 208));
        if (t68) {
            void * t69 = gm_l0;
            void * t70 = gm_l1;
            gm_b16_8 t71 = gm_l3;
            uint8_t t72 = gm_f_compile_object_k7kbtpr((void *)NULL, cx, NULL, t69, t70, t71, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l4)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t72;
            goto gm_fret;
        }
        void * t73 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t74 = gm_f_opt_level_gnm5dcm(t73);
        gm_l6 = t74;
        gm_t9qkh0rsooc8d t75 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l4) + 4));
        uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&t75) + 0));
        uint8_t t77 = (uint8_t)((t76 == ((uint8_t)0ULL)));
        gm_t9qkh0rsooc8d t78;
        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)0ULL));
        gm_l7 = t77;
        gm_t9qkh0rsooc8d t79 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l4) + 4));
        uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&t79) + 0));
        uint8_t t81 = (uint8_t)((t80 == ((uint8_t)2ULL)));
        gm_t9qkh0rsooc8d t82;
        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)2ULL));
        gm_l8 = t81;
        gm_tf5srh4mp4b3i t83;
        memset(&t83, 0, sizeof t83);
        gm_l9 = t83;
        {
            {
                {
                    gm_b16_8 t84;
                    GM_ST(void *, (uint8_t *)&t84, (void *)(gm_sdahvc1997d01));
                    GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(13));
                    gm_node *pn85 = gm_find(cx, 621690230);
                    if (!pn85) gm_trap("no handler installed for effect `Env`", gm_srcqr4ch56kv6bv, 356, 13);
                    gm_th2lqbo77pvsc t86;
                    if (pn85->kind == GM_NATIVE) {
                        const uint8_t *ev; size_t evn;
                        bool evok = gm_env_var(GM_LD(void *, &t84), GM_LD(uintptr_t, (uint8_t *)&t84 + 8), &ev, &evn);
                        gm_b16_8 t87;
                        GM_ST(void *, (uint8_t *)&t87, (void *)(ev));
                        GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(evn));
                        gm_th2lqbo77pvsc t88;
                        GM_ST(uint8_t, (uint8_t *)&t88 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t88 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t88 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t88), t87);
                        ((uint8_t *)&t88)[16] = 1;
                        gm_th2lqbo77pvsc t89;
                        memset(&t89, 0, sizeof t89);
                        t86 = evok ? t88 : t89;
                    } else {
                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn85->clauses[1])((void *)&t86, pn85->env, pn85->hctx, pn85, t84);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l61 = t86;
                }
                uint8_t t90 = (uint8_t)((((uint8_t *)&gm_l61))[16] != 0);
                if (!t90) {
                    goto gm_lb2;
                }
                gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l61));
                gm_l10 = t91;
                {
                    gm_b16_8 t92 = gm_l10;
                    gm_f_parse_int_3ce02np((void *)&gm_l63, t92);
                }
                uint8_t t93 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                if (t93) {
                    uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l63) + 8));
                    gm_tf5srh4mp4b3i t95;
                    GM_ST(uint8_t, (uint8_t *)&t95 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t95 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t95 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t95), t94);
                    ((uint8_t *)&t95)[8] = 1;
                    gm_l62 = t95;
                } else {
                    gm_tf5srh4mp4b3i t96;
                    memset(&t96, 0, sizeof t96);
                    gm_l62 = t96;
                }
                gm_tf5srh4mp4b3i t97 = gm_l62;
                gm_l9 = t97;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        uint32_t t98 = gm_f_cpu_count_0o5882g();
        uint64_t t99 = (uint64_t)t98;
        gm_l11 = t99;
        uint8_t t100 = gm_l7;
        if (t100) {
            void * t101 = gm_l5;
            void * t102 = (void *)(((uint8_t *)t101) + 16);
            uint64_t t103 = gm_l11;
            gm_tf5srh4mp4b3i t104 = gm_l9;
            uint64_t t105 = gm_f_unit_count_dk0d2e4(t102, t103, t104);
            gm_l12 = t105;
        } else {
            void * t106 = gm_l5;
            void * t107 = (void *)(((uint8_t *)t106) + 16);
            uint64_t t108 = gm_l11;
            gm_tf5srh4mp4b3i t109 = gm_l9;
            uint64_t t110 = gm_f_optimized_unit_count_5mur81l(t107, t108, t109);
            gm_l12 = t110;
        }
    }
    {
        uint8_t t111 = gm_l7;
        if (t111) {
            gm_l64 = ((uint8_t)1);
        } else {
            uint64_t t112 = gm_l12;
            uint8_t t113 = (t112 > ((uint64_t)1ULL));
            gm_l64 = t113;
        }
        uint8_t t114 = gm_l64;
        gm_l13 = t114;
        void * t115 = gm_l1;
        gm_f_compiler_version_hj63jgf((void *)&gm_l14, (void *)NULL, cx, NULL, t115);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t116 = gm_l7;
        uint8_t t117 = (uint8_t)!t116;
        if (t117) {
            uint64_t t118 = gm_l12;
            uint8_t t119 = (t118 > ((uint64_t)1ULL));
            gm_l66 = t119;
        } else {
            gm_l66 = ((uint8_t)0);
        }
        uint8_t t120 = gm_l66;
        if (t120) {
            void * t121 = gm_l1;
            void * t122 = (void *)((uint8_t *)&F.l4);
            uint8_t t123 = gm_f_thin_lto_klroq4v((void *)NULL, cx, NULL, t121, t122, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l14)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l65 = t123;
        } else {
            gm_l65 = ((uint8_t)0);
        }
        uint8_t t124 = gm_l65;
        gm_l15 = t124;
        memset(&gm_l16, 0, sizeof gm_l16);
        uint8_t t125 = gm_l13;
        if (t125) {
            {
                void * t126 = (void *)((uint8_t *)&F.l4);
                gm_trqfvmjtt4sij t127;
                gm_f_rt_flags_oeql34c((void *)&t127, (void *)NULL, cx, NULL, t126);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l17 = t127;
            }
            uint8_t t128 = gm_l15;
            if (t128) {
                void * t129 = (void *)((uint8_t *)&F.l17);
                gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)gm_c302jkvduvb));
                gm_b0_1 t131 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t129, t130);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t132 = gm_l1;
                gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&t133));
                void * t135 = gm_l0;
                uint8_t t136 = gm_l8;
                gm_b16_8 t137 = gm_f_runtime_source_skilk06((void *)NULL, cx, NULL, t135, t136);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t138;
                GM_ST(void *, (uint8_t *)&t138, (void *)(gm_smi2s23d2qqne));
                GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(5));
                gm_th2lqbo77pvsc t139 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l14));
                gm_f_runtime_object_oihv3ss((void *)&gm_l16, (void *)NULL, cx, NULL, t132, t134, t137, t138, &t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
        gm_trqfvmjtt4sij t140;
        gm_f_list_epvducg((void *)&t140, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l18 = t140;
        memset(&gm_l19, 0, sizeof gm_l19);
        {
            {
                {
                    {
                        uint8_t t141 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                        if (t141) {
                            goto gm_lb6;
                        }
                        gm_l67 = ((uint8_t)0);
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        gm_l67 = ((uint8_t)1);
                        goto gm_lb5;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 374, 8);
                }
gm_lb5:;
                uint8_t t142 = gm_l67;
                if (!t142) {
                    goto gm_lb4;
                }
                uint64_t t143 = gm_l12;
                uint8_t t144 = (t143 > ((uint64_t)1ULL));
                if (!t144) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            void * t145 = gm_l5;
                            void * t146 = (void *)(((uint8_t *)t145) + 16);
                            gm_f_split_by_file_hgjqgsp((void *)&gm_l68, (void *)NULL, cx, NULL, t146);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t147 = (uint8_t)((((uint8_t *)&gm_l68))[32] != 0);
                        if (!t147) {
                            goto gm_lb9;
                        }
                        {
                            memmove(((uint8_t *)&gm_l20), ((uint8_t *)&gm_l68), 32);
                        }
                        {
                            void * t148 = gm_l0;
                            void * t149 = (void *)((uint8_t *)&gm_l20);
                            uint8_t t150 = gm_l8;
                            gm_trqfvmjtt4sij t151;
                            gm_f_unit_sources_329det7((void *)&t151, (void *)NULL, cx, NULL, t148, t149, t150);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l18 = t151;
                        }
                        {
                            void * t152 = (void *)((uint8_t *)&F.l4);
                            gm_trqfvmjtt4sij t153;
                            gm_f_build_flags_sn2j41p((void *)&t153, (void *)NULL, cx, NULL, t152, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l14)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l21 = t153;
                        }
                        void * t154 = (void *)((uint8_t *)&F.l21);
                        gm_b16_8 t155;
                        GM_ST(void *, (uint8_t *)&t155, (void *)(gm_sm8m7jldttgpj));
                        GM_ST(uintptr_t, (uint8_t *)&t155 + 8, (uintptr_t)(37));
                        gm_b0_1 t156 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t154, t155);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t157 = gm_l15;
                        if (t157) {
                            void * t158 = (void *)((uint8_t *)&F.l21);
                            gm_b16_8 t159 = GM_LD(gm_b16_8, ((uint8_t *)gm_c302jkvduvb));
                            gm_b0_1 t160 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t158, t159);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t161 = gm_l1;
                            gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                            gm_b16_8 t163 = GM_LD(gm_b16_8, ((uint8_t *)&t162));
                            gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                            gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&t164));
                            uint64_t t166 = gm_l11;
                            uint8_t t167 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
                            gm_th2lqbo77pvsc t168 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l14));
                            gm_f_unit_objects_3f31tcd((void *)&gm_l69, (void *)NULL, cx, NULL, t161, t163, t165, &t168, t166, t167);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&gm_l69) + 0));
                                uint8_t t170 = (uint8_t)(t169 == ((uint8_t)0ULL));
                                if (!t170) {
                                    goto gm_lb11;
                                }
                                gm_b16_8 t171 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l69) + 8));
                                gm_l22 = t171;
                                gm_b16_8 t172 = gm_l22;
                                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l19), t172);
                                ((uint8_t *)&gm_l19)[16] = 1;
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                uint8_t t173 = GM_LD(uint8_t, (((uint8_t *)&gm_l69) + 0));
                                uint8_t t174 = (uint8_t)(t173 == ((uint8_t)2ULL));
                                if (!t174) {
                                    goto gm_lb12;
                                }
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
gm_lb12:;
                            {
                                uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)&gm_l69) + 0));
                                uint8_t t176 = (uint8_t)(t175 == ((uint8_t)1ULL));
                                if (!t176) {
                                    goto gm_lb13;
                                }
                                goto gm_lb10;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 380, 13);
                        }
gm_lb10:;
                        goto gm_lb8;
                    }
gm_lb9:;
                }
gm_lb8:;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        {
            {
                uint8_t t177 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                if (t177) {
                    goto gm_lb15;
                }
                gm_l71 = ((uint8_t)0);
                goto gm_lb14;
            }
gm_lb15:;
            {
                gm_l71 = ((uint8_t)1);
                goto gm_lb14;
            }
gm_lb16:;
            gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 387, 8);
        }
gm_lb14:;
        uint8_t t178 = gm_l71;
        if (t178) {
            gm_l70 = ((uint8_t)1);
        } else {
            uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&F.l18) + 8));
            uint8_t t180 = (t179 > ((uint64_t)0ULL));
            gm_l70 = t180;
        }
        uint8_t t181 = gm_l70;
        if (t181) {
        } else {
            {
                {
                    uint8_t t182 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                    if (t182) {
                        goto gm_lb18;
                    }
                    gm_l72 = ((uint8_t)0);
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    gm_l72 = ((uint8_t)1);
                    goto gm_lb17;
                }
gm_lb19:;
                gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 389, 15);
            }
gm_lb17:;
            uint8_t t183 = gm_l72;
            if (t183) {
                uint8_t t184 = gm_l8;
                gm_b16_8 t185 = gm_f_safe_prelude_1sfobp7(t184);
                gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)gm_c69snm9duhi));
                void * t187 = gm_l0;
                gm_b16_8 t188 = GM_LD(gm_b16_8, (((uint8_t *)t187) + 264));
                gm_tfeab279c16rr t189;
                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 0), t185);
                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 16), t186);
                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 32), t188);
                gm_b16_8 t190 = gm_f_format_padvetv((void *)NULL, cx, NULL, &t189);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l23 = t190;
                uint64_t t191 = gm_l12;
                uint8_t t192 = (t191 > ((uint64_t)1ULL));
                if (t192) {
                    void * t193 = gm_l5;
                    void * t194 = (void *)(((uint8_t *)t193) + 16);
                    uint64_t t195 = gm_l12;
                    gm_f_split_jendjdm((void *)&gm_l24, (void *)NULL, cx, NULL, t194, t195);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    memset(&gm_l24, 0, sizeof gm_l24);
                }
                {
                    {
                        uint8_t t196 = (uint8_t)((((uint8_t *)&gm_l24))[16] != 0);
                        if (!t196) {
                            goto gm_lb21;
                        }
                        gm_b16_8 t197 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                        gm_l25 = t197;
                        gm_b16_8 t198 = gm_l25;
                        gm_l26 = t198;
                        gm_l27 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t199 = gm_l27;
                                uint64_t t200 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                uint8_t t201 = (t199 < t200);
                                if (!t201) {
                                    goto gm_lb22;
                                }
                                {
                                    void * t202 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                    uint64_t t203 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                    uint64_t t204 = gm_l27;
                                    {
                                        {
                                            gm_b16_8 t205 = GM_LD(gm_b16_8, (((uint8_t *)t202) + (uintptr_t)t204 * 16));
                                            gm_l28 = t205;
                                            void * t206 = (void *)((uint8_t *)&F.l18);
                                            gm_b16_8 t207 = gm_l23;
                                            gm_b16_8 t208 = gm_l28;
                                            gm_t6j6smj7qoctu t209;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t209 + 0), t207);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t209 + 16), t208);
                                            gm_b16_8 t210 = gm_f_format_5029eea((void *)NULL, cx, NULL, &t209);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&t210));
                                            gm_b0_1 t212 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t206, t211);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb25;
                                        }
gm_lb26:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 393, 13);
                                    }
gm_lb25:;
                                }
gm_lb24:;
                                uint64_t t213 = gm_l27;
                                uint64_t t214 = (uint64_t)((uint64_t)t213 + (uint64_t)((uint64_t)1ULL));
                                gm_l27 = t214;
                            }
                        }
gm_lb22:;
                        goto gm_lb20;
                    }
gm_lb21:;
                    {
                        {
                            uint64_t t215 = gm_l12;
                            uint8_t t216 = (t215 > ((uint64_t)1ULL));
                            if (!t216) {
                                goto gm_lb28;
                            }
                            {
                                {
                                    uint8_t t217 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
                                    if (t217) {
                                        goto gm_lb30;
                                    }
                                    gm_l73 = ((uint8_t)0);
                                    goto gm_lb29;
                                }
gm_lb30:;
                                {
                                    gm_l73 = ((uint8_t)1);
                                    goto gm_lb29;
                                }
gm_lb31:;
                                gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 395, 26);
                            }
gm_lb29:;
                            uint8_t t218 = gm_l73;
                            if (!t218) {
                                goto gm_lb28;
                            }
                            if (gm_pf454qfrpt6r(cx, gm_sad95m298up5o, 43, gm_srcqr4ch56kv6bv, 396, 17)) {
                                goto gm_lad;
                            }
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb28:;
                    }
gm_lb27:;
                    void * t219 = (void *)((uint8_t *)&F.l18);
                    gm_b16_8 t220 = gm_l23;
                    void * t221 = gm_l5;
                    gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)t221));
                    gm_t6j6smj7qoctu t223;
                    GM_ST(gm_b16_8, ((uint8_t *)&t223 + 0), t220);
                    GM_ST(gm_b16_8, ((uint8_t *)&t223 + 16), t222);
                    gm_b16_8 t224 = gm_f_format_5029eea((void *)NULL, cx, NULL, &t223);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t225 = GM_LD(gm_b16_8, ((uint8_t *)&t224));
                    gm_b0_1 t226 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t219, t225);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
gm_lb20:;
            } else {
                void * t227 = (void *)((uint8_t *)&F.l18);
                uint8_t t228 = gm_l8;
                gm_b16_8 t229 = gm_f_safe_prelude_1sfobp7(t228);
                void * t230 = gm_l0;
                gm_b16_8 t231 = GM_LD(gm_b16_8, (((uint8_t *)t230) + 264));
                void * t232 = gm_l0;
                gm_b16_8 t233 = GM_LD(gm_b16_8, (((uint8_t *)t232) + 280));
                void * t234 = gm_l5;
                gm_b16_8 t235 = GM_LD(gm_b16_8, ((uint8_t *)t234));
                gm_t0uuhaljsf410 t236;
                GM_ST(gm_b16_8, ((uint8_t *)&t236 + 0), t229);
                GM_ST(gm_b16_8, ((uint8_t *)&t236 + 16), t231);
                GM_ST(gm_b16_8, ((uint8_t *)&t236 + 32), t233);
                GM_ST(gm_b16_8, ((uint8_t *)&t236 + 48), t235);
                gm_b16_8 t237 = gm_f_format_79n8l9f((void *)NULL, cx, NULL, &t236);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&t237));
                gm_b0_1 t239 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t227, t238);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
    }
    {
        gm_trqfvmjtt4sij t240;
        gm_f_list_epvducg((void *)&t240, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l29 = t240;
        {
            {
                uint8_t t241 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                if (t241) {
                    goto gm_lb33;
                }
                gm_l74 = ((uint8_t)0);
                goto gm_lb32;
            }
gm_lb33:;
            {
                gm_l74 = ((uint8_t)1);
                goto gm_lb32;
            }
gm_lb34:;
            gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 405, 8);
        }
gm_lb32:;
        uint8_t t242 = gm_l74;
        if (t242) {
            void * t243 = (void *)((uint8_t *)&F.l18);
            gm_f_clear_dvdem7p(t243);
        }
        gm_b16_8 t244 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
        gm_b16_8 t245 = GM_LD(gm_b16_8, ((uint8_t *)&t244));
        gm_l30 = t245;
        gm_l31 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t246 = gm_l31;
                uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                uint8_t t248 = (t246 < t247);
                if (!t248) {
                    goto gm_lb35;
                }
                {
                    uint64_t t249 = gm_l31;
                    void * t250 = GM_LD(void *, ((uint8_t *)&gm_l30));
                    uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                    uint64_t t252 = gm_l31;
                    gm_b16_8 t253 = GM_LD(gm_b16_8, (((uint8_t *)t250) + (uintptr_t)t252 * 16));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l75 + 0), t249);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l75 + 8), t253);
                    {
                        {
                            uint64_t t254 = GM_LD(uint64_t, ((uint8_t *)&gm_l75));
                            gm_l32 = t254;
                            gm_b16_8 t255 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l75) + 8));
                            gm_l33 = t255;
                            gm_b16_8 t256 = gm_l3;
                            uint64_t t257 = gm_l32;
                            gm_b16_8 t258 = gm_f_unit_path_3tdv4sg((void *)NULL, cx, NULL, t256, t257);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l34 = t258;
                            uint8_t t259 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
                            if (t259) {
                                gm_b16_8 t260 = gm_l33;
                                gm_b16_8 t261 = gm_l34;
                                gm_b16_8 t262 = gm_f_absolute_6pqhsaj((void *)NULL, cx, NULL, t261);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t263 = gm_f_resolve_lines_h4bf30f((void *)NULL, cx, NULL, t260, t262);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l35 = t263;
                            } else {
                                gm_b16_8 t264 = gm_l33;
                                gm_l35 = t264;
                            }
                            gm_b16_8 t265 = gm_l34;
                            gm_b16_8 t266 = gm_l35;
                            uint8_t t267 = gm_f_write_generated_c_kb09043((void *)NULL, cx, NULL, t265, t266);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t268 = (uint8_t)!t267;
                            if (t268) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            void * t269 = (void *)((uint8_t *)&F.l29);
                            gm_b16_8 t270 = gm_l34;
                            gm_b0_1 t271 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t269, t270);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb38;
                        }
gm_lb39:;
                        gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 406, 5);
                    }
gm_lb38:;
                }
gm_lb37:;
                uint64_t t272 = gm_l31;
                uint64_t t273 = (uint64_t)((uint64_t)t272 + (uint64_t)((uint64_t)1ULL));
                gm_l31 = t273;
            }
        }
gm_lb35:;
    }
    {
        void * t274 = (void *)((uint8_t *)&F.l4);
        gm_th2lqbo77pvsc t275 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l14));
        gm_f_build_flags_sn2j41p((void *)&F.l36, (void *)NULL, cx, NULL, t274, &t275);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t276 = gm_f_wasi_target_lp6g335(&(*(gm_ta606rss5bi4r *)(((uint8_t *)&F.l4) + 440)));
        gm_l37 = t276;
        gm_trqfvmjtt4sij t277;
        gm_f_list_epvducg((void *)&t277, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l38 = t277;
        gm_trqfvmjtt4sij t278;
        gm_f_list_epvducg((void *)&t278, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l39 = t278;
        uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&F.l29) + 8));
        uint8_t t280 = (t279 > ((uint64_t)1ULL));
        if (t280) {
            gm_l76 = ((uint8_t)1);
        } else {
            uint8_t t281 = gm_l37;
            gm_l76 = t281;
        }
        uint8_t t282 = gm_l76;
        if (t282) {
            gm_l41 = ((uint64_t)0ULL);
            uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&F.l29) + 8));
            gm_l40 = t283;
            {
                for (;;) {
                    uint64_t t284 = gm_l41;
                    uint64_t t285 = gm_l40;
                    uint8_t t286 = (t284 < t285);
                    if (!t286) {
                        goto gm_lb40;
                    }
                    {
                        {
                            {
                                uint64_t t287 = gm_l41;
                                gm_l42 = t287;
                                void * t288 = (void *)((uint8_t *)&F.l39);
                                gm_b16_8 t289 = gm_l3;
                                uint64_t t290 = gm_l42;
                                gm_b16_8 t291 = gm_f_pid_token_c444nkv((void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tq3m5qgvkpje8 t292;
                                GM_ST(gm_b16_8, ((uint8_t *)&t292 + 0), t289);
                                GM_ST(uint64_t, ((uint8_t *)&t292 + 16), t290);
                                GM_ST(gm_b16_8, ((uint8_t *)&t292 + 24), t291);
                                gm_b16_8 t293 = gm_f_format_kdp6nh1((void *)NULL, cx, NULL, &t292);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t294 = GM_LD(gm_b16_8, ((uint8_t *)&t293));
                                gm_b0_1 t295 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t288, t294);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb43;
                            }
gm_lb44:;
                            gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 421, 9);
                        }
gm_lb43:;
                    }
gm_lb42:;
                    uint64_t t296 = gm_l41;
                    uint64_t t297 = (uint64_t)((uint64_t)t296 + (uint64_t)((uint64_t)1ULL));
                    gm_l41 = t297;
                }
            }
gm_lb40:;
            gm_trqfvmjtt4sij t298;
            gm_f_list_epvducg((void *)&t298, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l43 = t298;
            void * t299 = (void *)((uint8_t *)&F.l43);
            gm_b16_8 t300 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
            gm_b16_8 t301 = GM_LD(gm_b16_8, ((uint8_t *)&t300));
            gm_b0_1 t302 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t299, t301);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t303 = (void *)((uint8_t *)&F.l43);
            gm_b16_8 t304;
            GM_ST(void *, (uint8_t *)&t304, (void *)(gm_sm8m7jldttgpj));
            GM_ST(uintptr_t, (uint8_t *)&t304 + 8, (uintptr_t)(37));
            gm_b0_1 t305 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t303, t304);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t306 = gm_l1;
            gm_b16_8 t307 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
            gm_b16_8 t308 = GM_LD(gm_b16_8, ((uint8_t *)&t307));
            gm_b16_8 t309 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
            gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&t309));
            gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
            gm_b16_8 t312 = GM_LD(gm_b16_8, ((uint8_t *)&t311));
            uint64_t t313 = gm_l11;
            uint8_t t314 = gm_f_compile_objects_mu5secm((void *)NULL, cx, NULL, t306, t308, t310, t312, t313);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l44 = t314;
            uint8_t t315 = gm_l44;
            uint8_t t316 = (uint8_t)!t315;
            if (t316) {
                gm_b16_8 t317 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
                gm_l45 = t317;
                gm_l46 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t318 = gm_l46;
                        uint64_t t319 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                        uint8_t t320 = (t318 < t319);
                        if (!t320) {
                            goto gm_lb45;
                        }
                        {
                            void * t321 = GM_LD(void *, ((uint8_t *)&gm_l45));
                            uint64_t t322 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                            uint64_t t323 = gm_l46;
                            {
                                {
                                    gm_b16_8 t324 = GM_LD(gm_b16_8, (((uint8_t *)t321) + (uintptr_t)t323 * 16));
                                    gm_l47 = t324;
                                    gm_b16_8 t325 = gm_l47;
                                    gm_ttln0d0hd70en t326 = gm_f_remove_all_h0k1qkh((void *)NULL, cx, NULL, t325);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb48;
                                }
gm_lb49:;
                                gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 429, 13);
                            }
gm_lb48:;
                        }
gm_lb47:;
                        uint64_t t327 = gm_l46;
                        uint64_t t328 = (uint64_t)((uint64_t)t327 + (uint64_t)((uint64_t)1ULL));
                        gm_l46 = t328;
                    }
                }
gm_lb45:;
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            void * t329 = (void *)((uint8_t *)&F.l38);
            gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
            gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&t330));
            gm_b0_1 t332 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t329, t331);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t333 = (void *)((uint8_t *)&F.l38);
            gm_b16_8 t334 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
            gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
            gm_b0_1 t336 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t333, t335);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        gm_trqfvmjtt4sij t337;
        gm_f_list_epvducg((void *)&t337, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l48 = t337;
        gm_b16_8 t338 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
        gm_l49 = t338;
        gm_l50 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t339 = gm_l50;
                uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                uint8_t t341 = (t339 < t340);
                if (!t341) {
                    goto gm_lb50;
                }
                {
                    void * t342 = GM_LD(void *, ((uint8_t *)&gm_l49));
                    uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                    uint64_t t344 = gm_l50;
                    {
                        {
                            gm_b16_8 t345 = GM_LD(gm_b16_8, (((uint8_t *)t342) + (uintptr_t)t344 * 16));
                            gm_l51 = t345;
                            uint8_t t346 = gm_l37;
                            if (t346) {
                                gm_b16_8 t347 = gm_l51;
                                gm_b16_8 t348 = gm_l6;
                                uint8_t t349 = (gm_eq0iqiubfm7e(((uint8_t *)&t347), ((uint8_t *)&t348)));
                                gm_l77 = t349;
                            } else {
                                gm_l77 = ((uint8_t)0);
                            }
                            uint8_t t350 = gm_l77;
                            uint8_t t351 = (uint8_t)!t350;
                            if (t351) {
                                void * t352 = (void *)((uint8_t *)&F.l48);
                                gm_b16_8 t353 = gm_l51;
                                gm_b0_1 t354 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t352, t353);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb53;
                        }
gm_lb54:;
                        gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 437, 5);
                    }
gm_lb53:;
                }
gm_lb52:;
                uint64_t t355 = gm_l50;
                uint64_t t356 = (uint64_t)((uint64_t)t355 + (uint64_t)((uint64_t)1ULL));
                gm_l50 = t356;
            }
        }
gm_lb50:;
        uint8_t t357 = gm_l37;
        if (t357) {
            void * t358 = (void *)((uint8_t *)&F.l48);
            gm_b16_8 t359 = gm_f_wasi_link_flags_6mu198c((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t360 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t358, t359);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t361 = gm_l15;
        if (t361) {
            void * t362 = (void *)((uint8_t *)&F.l48);
            gm_f_lto_link_flags_0rmh9d3((void *)&gm_l78, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t363 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l78));
            gm_b16_8 t364 = GM_LD(gm_b16_8, ((uint8_t *)&t363));
            gm_b0_1 t365 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t362, t364);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_trqfvmjtt4sij t366;
        gm_f_list_epvducg((void *)&t366, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l52 = t366;
        void * t367 = (void *)((uint8_t *)&F.l52);
        gm_b16_8 t368;
        GM_ST(void *, (uint8_t *)&t368, (void *)(gm_s65qt8qo64cje));
        GM_ST(uintptr_t, (uint8_t *)&t368 + 8, (uintptr_t)(2));
        gm_b0_1 t369 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t367, t368);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t370 = (void *)((uint8_t *)&F.l52);
        gm_b16_8 t371 = gm_l3;
        gm_b0_1 t372 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t370, t371);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t373 = (void *)((uint8_t *)&F.l52);
        gm_b16_8 t374 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
        gm_b16_8 t375 = GM_LD(gm_b16_8, ((uint8_t *)&t374));
        gm_b0_1 t376 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t373, t375);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t377 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                if (!t377) {
                    goto gm_lb56;
                }
                gm_b16_8 t378 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
                gm_l53 = t378;
                void * t379 = (void *)((uint8_t *)&F.l52);
                gm_b16_8 t380 = gm_l53;
                gm_b0_1 t381 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t379, t380);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb55;
            }
gm_lb56:;
        }
gm_lb55:;
    }
    {
        {
            {
                uint8_t t382 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                if (!t382) {
                    goto gm_lb58;
                }
                gm_b16_8 t383 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                gm_l54 = t383;
                void * t384 = (void *)((uint8_t *)&F.l52);
                gm_b16_8 t385 = gm_l54;
                gm_b0_1 t386 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t384, t385);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb57;
            }
gm_lb58:;
        }
gm_lb57:;
        void * t387 = (void *)((uint8_t *)&F.l52);
        void * t388 = gm_l2;
        gm_b16_8 t389 = GM_LD(gm_b16_8, ((uint8_t *)t388));
        gm_b16_8 t390 = GM_LD(gm_b16_8, ((uint8_t *)&t389));
        gm_b0_1 t391 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t387, t390);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t392 = (void *)((uint8_t *)&F.l52);
        void * t393 = gm_l1;
        gm_b16_8 t394 = GM_LD(gm_b16_8, (((uint8_t *)t393) + 32));
        gm_b0_1 t395 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t392, t394);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t396 = (void *)((uint8_t *)&F.l52);
        void * t397 = gm_l2;
        void * t398 = gm_l5;
        gm_b16_8 t399 = GM_LD(gm_b16_8, (((uint8_t *)t398) + 192));
        gm_ta606rss5bi4r t400 = GM_LD(gm_ta606rss5bi4r, (((uint8_t *)&F.l4) + 440));
        gm_f_library_args_tffsh8e((void *)&gm_l79, (void *)NULL, cx, NULL, t397, t399, &t400);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t401 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l79));
        gm_b16_8 t402 = GM_LD(gm_b16_8, ((uint8_t *)&t401));
        gm_b0_1 t403 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t396, t402);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t404 = (void *)((uint8_t *)&F.l52);
        gm_b16_8 t405;
        GM_ST(void *, (uint8_t *)&t405, (void *)(gm_s6077qnlc299h));
        GM_ST(uintptr_t, (uint8_t *)&t405 + 8, (uintptr_t)(3));
        gm_b0_1 t406 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t404, t405);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t407 = (void *)((uint8_t *)&F.l52);
        gm_b16_8 t408 = gm_f_windows_libs_hmrgs9s((void *)NULL, cx, NULL, &(*(gm_ta606rss5bi4r *)(((uint8_t *)&F.l4) + 440)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t409 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t407, t408);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t410 = gm_l1;
        gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
        gm_b16_8 t412 = GM_LD(gm_b16_8, ((uint8_t *)&t411));
        gm_b16_8 t413 = GM_LD(gm_b16_8, ((uint8_t *)&F.l52));
        gm_b16_8 t414 = GM_LD(gm_b16_8, ((uint8_t *)&t413));
        gm_f_command_i0kdobf((void *)&F.l55, (void *)NULL, cx, NULL, t410, t412, t414);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t415 = gm_l1;
        gm_b16_8 t416 = GM_LD(gm_b16_8, ((uint8_t *)&F.l55));
        gm_b16_8 t417 = GM_LD(gm_b16_8, ((uint8_t *)&t416));
        uint8_t t418 = gm_f_run_compiler_ulaqcb1((void *)NULL, cx, NULL, t415, t417);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l56 = t418;
        gm_b16_8 t419 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
        gm_l57 = t419;
        gm_l58 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t420 = gm_l58;
                uint64_t t421 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                uint8_t t422 = (t420 < t421);
                if (!t422) {
                    goto gm_lb59;
                }
                {
                    void * t423 = GM_LD(void *, ((uint8_t *)&gm_l57));
                    uint64_t t424 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                    uint64_t t425 = gm_l58;
                    {
                        {
                            gm_b16_8 t426 = GM_LD(gm_b16_8, (((uint8_t *)t423) + (uintptr_t)t425 * 16));
                            gm_l59 = t426;
                            gm_b16_8 t427 = gm_l59;
                            gm_ttln0d0hd70en t428 = gm_f_remove_all_h0k1qkh((void *)NULL, cx, NULL, t427);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb62;
                        }
gm_lb63:;
                        gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 455, 5);
                    }
gm_lb62:;
                }
gm_lb61:;
                uint64_t t429 = gm_l58;
                uint64_t t430 = (uint64_t)((uint64_t)t429 + (uint64_t)((uint64_t)1ULL));
                gm_l58 = t430;
            }
        }
gm_lb59:;
    }
    {
        uint8_t t431 = gm_l56;
        uint8_t t432 = (uint8_t)!t431;
        if (t432) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        uint8_t t433 = gm_l37;
        if (t433) {
            gm_b16_8 t434 = gm_l3;
            gm_b16_8 t435 = gm_l6;
            uint8_t t436 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
            gm_f_asyncify_bs28ebq((void *)&gm_l80, (void *)NULL, cx, NULL, t434, t435, t436);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t437 = (uint8_t)!((((uint8_t *)&gm_l80))[0] != 0);
            if (t437) {
            } else {
                gm_b16_8 t438 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l80) + 8));
                gm_l60 = t438;
                gm_b16_8 t439 = gm_l60;
                if ((GM_LD(uintptr_t, ((uint8_t *)&t439) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t439)), GM_LD(uintptr_t, ((uint8_t *)&t439) + 8), gm_srcqr4ch56kv6bv, 459, 13))) {
                    goto gm_lad;
                }
                if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcqr4ch56kv6bv, 459, 13)) {
                    goto gm_lad;
                }
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
        }
        F.ret = ((uint8_t)1);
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
__attribute__((aligned(4))) uint8_t gm_f_compile_c_bkb1gkm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, const void * a4) {
    struct gm_fr_compile_c_bkb1gkm F;
    void * gm_l0; /* b */
    void * gm_l1; /* tc */
    void * gm_l2; /* link */
    gm_b16_8 gm_l3; /* exe */
    void * gm_l5; /* generated */
    gm_b16_8 gm_l6; /* opt */
    uint8_t gm_l7; /* debug */
    uint8_t gm_l8; /* safe */
    gm_tf5srh4mp4b3i gm_l9; /* forced */
    gm_b16_8 gm_l10; /* v */
    uint64_t gm_l11; /* cpus */
    uint64_t gm_l12; /* n */
    uint8_t gm_l13; /* separate */
    gm_th2lqbo77pvsc gm_l14; /* version */
    uint8_t gm_l15; /* lto */
    gm_th2lqbo77pvsc gm_l16; /* runtime */
    gm_th2lqbo77pvsc gm_l19; /* cached */
    gm_t6j6smj7qoctu gm_l20; /* split */
    gm_b16_8 gm_l22; /* objs */
    gm_b16_8 gm_l23; /* prelude */
    gm_th2lqbo77pvsc gm_l24; /* split_units */
    gm_b16_8 gm_l25; /* units */
    gm_b16_8 gm_l26; /* <tmp> */
    uint64_t gm_l27; /* <tmp> */
    gm_b16_8 gm_l28; /* u */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint64_t gm_l32; /* i */
    gm_b16_8 gm_l33; /* src */
    gm_b16_8 gm_l34; /* path */
    gm_b16_8 gm_l35; /* text */
    uint8_t gm_l37; /* wasi */
    uint64_t gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* i */
    uint8_t gm_l44; /* ok */
    gm_b16_8 gm_l45; /* <tmp> */
    uint64_t gm_l46; /* <tmp> */
    gm_b16_8 gm_l47; /* o */
    gm_b16_8 gm_l49; /* <tmp> */
    uint64_t gm_l50; /* <tmp> */
    gm_b16_8 gm_l51; /* f */
    gm_b16_8 gm_l53; /* objs */
    gm_b16_8 gm_l54; /* r */
    uint8_t gm_l56; /* ok */
    gm_b16_8 gm_l57; /* <tmp> */
    uint64_t gm_l58; /* <tmp> */
    gm_b16_8 gm_l59; /* o */
    gm_b16_8 gm_l60; /* e */
    GM_STACK_CHECK(&F, 4675u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&F.l4, a4, sizeof F.l4);
    gm_th2lqbo77pvsc gm_l61;
    gm_tf5srh4mp4b3i gm_l62;
    gm_tutnubt6u4hoq gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    uint8_t gm_l66;
    uint8_t gm_l67;
    gm_ttu09lij36f8c gm_l68;
    gm_tl572d7579hns gm_l69;
    uint8_t gm_l70;
    uint8_t gm_l71;
    uint8_t gm_l72;
    uint8_t gm_l73;
    uint8_t gm_l74;
    gm_tf1bjg81u0glv gm_l75;
    uint8_t gm_l76;
    uint8_t gm_l77;
    gm_trqfvmjtt4sij gm_l78;
    gm_trqfvmjtt4sij gm_l79;
    gm_tl572d7579hns gm_l80;
    {
        void * t65 = gm_l0;
        void * t66 = (void *)((uint8_t *)t65);
        gm_l5 = t66;
        void * t67 = gm_l5;
        uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t67) + 208));
        if (t68) {
            void * t69 = gm_l0;
            void * t70 = gm_l1;
            gm_b16_8 t71 = gm_l3;
            uint8_t t72 = gm_f_compile_object_k7kbtpr_sso7d0d((void *)NULL, cx, NULL, t69, t70, t71, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l4)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t72;
            goto gm_fret;
        }
        void * t73 = (void *)((uint8_t *)&F.l4);
        gm_b16_8 t74 = gm_f_opt_level_gnm5dcm(t73);
        gm_l6 = t74;
        gm_t9qkh0rsooc8d t75 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l4) + 4));
        uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&t75) + 0));
        uint8_t t77 = (uint8_t)((t76 == ((uint8_t)0ULL)));
        gm_t9qkh0rsooc8d t78;
        GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)0ULL));
        gm_l7 = t77;
        gm_t9qkh0rsooc8d t79 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l4) + 4));
        uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&t79) + 0));
        uint8_t t81 = (uint8_t)((t80 == ((uint8_t)2ULL)));
        gm_t9qkh0rsooc8d t82;
        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)2ULL));
        gm_l8 = t81;
        gm_tf5srh4mp4b3i t83;
        memset(&t83, 0, sizeof t83);
        gm_l9 = t83;
        {
            {
                {
                    gm_b16_8 t84;
                    GM_ST(void *, (uint8_t *)&t84, (void *)(gm_sdahvc1997d01));
                    GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(13));
                    gm_node *pn85 = gm_find(cx, 621690230);
                    if (!pn85) gm_trap("no handler installed for effect `Env`", gm_srcqr4ch56kv6bv, 356, 13);
                    gm_th2lqbo77pvsc t86;
                    if (pn85->kind == GM_NATIVE) {
                        const uint8_t *ev; size_t evn;
                        bool evok = gm_env_var(GM_LD(void *, &t84), GM_LD(uintptr_t, (uint8_t *)&t84 + 8), &ev, &evn);
                        gm_b16_8 t87;
                        GM_ST(void *, (uint8_t *)&t87, (void *)(ev));
                        GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(evn));
                        gm_th2lqbo77pvsc t88;
                        GM_ST(uint8_t, (uint8_t *)&t88 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&t88 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&t88 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t88), t87);
                        ((uint8_t *)&t88)[16] = 1;
                        gm_th2lqbo77pvsc t89;
                        memset(&t89, 0, sizeof t89);
                        t86 = evok ? t88 : t89;
                    } else {
                        ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn85->clauses[1])((void *)&t86, pn85->env, pn85->hctx, pn85, t84);
                    }
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l61 = t86;
                }
                uint8_t t90 = (uint8_t)((((uint8_t *)&gm_l61))[16] != 0);
                if (!t90) {
                    goto gm_lb2;
                }
                gm_b16_8 t91 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l61));
                gm_l10 = t91;
                {
                    gm_b16_8 t92 = gm_l10;
                    gm_f_parse_int_3ce02np((void *)&gm_l63, t92);
                }
                uint8_t t93 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                if (t93) {
                    uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l63) + 8));
                    gm_tf5srh4mp4b3i t95;
                    GM_ST(uint8_t, (uint8_t *)&t95 + 9, 0);
                    GM_ST(uint16_t, (uint8_t *)&t95 + 10, 0);
                    GM_ST(uint32_t, (uint8_t *)&t95 + 12, 0);
                    GM_ST(uint64_t, ((uint8_t *)&t95), t94);
                    ((uint8_t *)&t95)[8] = 1;
                    gm_l62 = t95;
                } else {
                    gm_tf5srh4mp4b3i t96;
                    memset(&t96, 0, sizeof t96);
                    gm_l62 = t96;
                }
                gm_tf5srh4mp4b3i t97 = gm_l62;
                gm_l9 = t97;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
        uint32_t t98 = gm_f_cpu_count_0o5882g();
        uint64_t t99 = (uint64_t)t98;
        gm_l11 = t99;
        uint8_t t100 = gm_l7;
        if (t100) {
            void * t101 = gm_l5;
            void * t102 = (void *)(((uint8_t *)t101) + 16);
            uint64_t t103 = gm_l11;
            gm_tf5srh4mp4b3i t104 = gm_l9;
            uint64_t t105 = gm_f_unit_count_dk0d2e4(t102, t103, t104);
            gm_l12 = t105;
        } else {
            void * t106 = gm_l5;
            void * t107 = (void *)(((uint8_t *)t106) + 16);
            uint64_t t108 = gm_l11;
            gm_tf5srh4mp4b3i t109 = gm_l9;
            uint64_t t110 = gm_f_optimized_unit_count_5mur81l(t107, t108, t109);
            gm_l12 = t110;
        }
    }
    {
        uint8_t t111 = gm_l7;
        if (t111) {
            gm_l64 = ((uint8_t)1);
        } else {
            uint64_t t112 = gm_l12;
            uint8_t t113 = (t112 > ((uint64_t)1ULL));
            gm_l64 = t113;
        }
        uint8_t t114 = gm_l64;
        gm_l13 = t114;
        void * t115 = gm_l1;
        gm_f_compiler_version_hj63jgf_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t115);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t116 = gm_l7;
        uint8_t t117 = (uint8_t)!t116;
        if (t117) {
            uint64_t t118 = gm_l12;
            uint8_t t119 = (t118 > ((uint64_t)1ULL));
            gm_l66 = t119;
        } else {
            gm_l66 = ((uint8_t)0);
        }
        uint8_t t120 = gm_l66;
        if (t120) {
            void * t121 = gm_l1;
            void * t122 = (void *)((uint8_t *)&F.l4);
            uint8_t t123 = gm_f_thin_lto_klroq4v_sso7d0d((void *)NULL, cx, NULL, t121, t122, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l14)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l65 = t123;
        } else {
            gm_l65 = ((uint8_t)0);
        }
        uint8_t t124 = gm_l65;
        gm_l15 = t124;
        memset(&gm_l16, 0, sizeof gm_l16);
        uint8_t t125 = gm_l13;
        if (t125) {
            {
                void * t126 = (void *)((uint8_t *)&F.l4);
                gm_trqfvmjtt4sij t127;
                gm_f_rt_flags_oeql34c_sso7d0d((void *)&t127, (void *)NULL, cx, NULL, t126);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l17 = t127;
            }
            uint8_t t128 = gm_l15;
            if (t128) {
                void * t129 = (void *)((uint8_t *)&F.l17);
                gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)gm_c302jkvduvb));
                gm_b0_1 t131 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t129, t130);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t132 = gm_l1;
                gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                gm_b16_8 t134 = GM_LD(gm_b16_8, ((uint8_t *)&t133));
                void * t135 = gm_l0;
                uint8_t t136 = gm_l8;
                gm_b16_8 t137 = gm_f_runtime_source_skilk06_sso7d0d((void *)NULL, cx, NULL, t135, t136);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t138;
                GM_ST(void *, (uint8_t *)&t138, (void *)(gm_smi2s23d2qqne));
                GM_ST(uintptr_t, (uint8_t *)&t138 + 8, (uintptr_t)(5));
                gm_th2lqbo77pvsc t139 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l14));
                gm_f_runtime_object_oihv3ss_sso7d0d((void *)&gm_l16, (void *)NULL, cx, NULL, t132, t134, t137, t138, &t139);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
        gm_trqfvmjtt4sij t140;
        gm_f_list_epvducg_sso7d0d((void *)&t140, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l18 = t140;
        memset(&gm_l19, 0, sizeof gm_l19);
        {
            {
                {
                    {
                        uint8_t t141 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                        if (t141) {
                            goto gm_lb6;
                        }
                        gm_l67 = ((uint8_t)0);
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        gm_l67 = ((uint8_t)1);
                        goto gm_lb5;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 374, 8);
                }
gm_lb5:;
                uint8_t t142 = gm_l67;
                if (!t142) {
                    goto gm_lb4;
                }
                uint64_t t143 = gm_l12;
                uint8_t t144 = (t143 > ((uint64_t)1ULL));
                if (!t144) {
                    goto gm_lb4;
                }
                {
                    {
                        {
                            void * t145 = gm_l5;
                            void * t146 = (void *)(((uint8_t *)t145) + 16);
                            gm_f_split_by_file_hgjqgsp_sso7d0d((void *)&gm_l68, (void *)NULL, cx, NULL, t146);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t147 = (uint8_t)((((uint8_t *)&gm_l68))[32] != 0);
                        if (!t147) {
                            goto gm_lb9;
                        }
                        {
                            memmove(((uint8_t *)&gm_l20), ((uint8_t *)&gm_l68), 32);
                        }
                        {
                            void * t148 = gm_l0;
                            void * t149 = (void *)((uint8_t *)&gm_l20);
                            uint8_t t150 = gm_l8;
                            gm_trqfvmjtt4sij t151;
                            gm_f_unit_sources_329det7_sso7d0d((void *)&t151, (void *)NULL, cx, NULL, t148, t149, t150);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l18 = t151;
                        }
                        {
                            void * t152 = (void *)((uint8_t *)&F.l4);
                            gm_trqfvmjtt4sij t153;
                            gm_f_build_flags_sn2j41p_sso7d0d((void *)&t153, (void *)NULL, cx, NULL, t152, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l14)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l21 = t153;
                        }
                        void * t154 = (void *)((uint8_t *)&F.l21);
                        gm_b16_8 t155;
                        GM_ST(void *, (uint8_t *)&t155, (void *)(gm_sm8m7jldttgpj));
                        GM_ST(uintptr_t, (uint8_t *)&t155 + 8, (uintptr_t)(37));
                        gm_b0_1 t156 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t154, t155);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t157 = gm_l15;
                        if (t157) {
                            void * t158 = (void *)((uint8_t *)&F.l21);
                            gm_b16_8 t159 = GM_LD(gm_b16_8, ((uint8_t *)gm_c302jkvduvb));
                            gm_b0_1 t160 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t158, t159);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t161 = gm_l1;
                            gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&F.l21));
                            gm_b16_8 t163 = GM_LD(gm_b16_8, ((uint8_t *)&t162));
                            gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                            gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&t164));
                            uint64_t t166 = gm_l11;
                            uint8_t t167 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
                            gm_th2lqbo77pvsc t168 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l14));
                            gm_f_unit_objects_3f31tcd_sso7d0d((void *)&gm_l69, (void *)NULL, cx, NULL, t161, t163, t165, &t168, t166, t167);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            {
                                uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&gm_l69) + 0));
                                uint8_t t170 = (uint8_t)(t169 == ((uint8_t)0ULL));
                                if (!t170) {
                                    goto gm_lb11;
                                }
                                gm_b16_8 t171 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l69) + 8));
                                gm_l22 = t171;
                                gm_b16_8 t172 = gm_l22;
                                GM_ST(uint8_t, (uint8_t *)&gm_l19 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l19 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l19 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&gm_l19), t172);
                                ((uint8_t *)&gm_l19)[16] = 1;
                                goto gm_lb10;
                            }
gm_lb11:;
                            {
                                uint8_t t173 = GM_LD(uint8_t, (((uint8_t *)&gm_l69) + 0));
                                uint8_t t174 = (uint8_t)(t173 == ((uint8_t)2ULL));
                                if (!t174) {
                                    goto gm_lb12;
                                }
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
gm_lb12:;
                            {
                                uint8_t t175 = GM_LD(uint8_t, (((uint8_t *)&gm_l69) + 0));
                                uint8_t t176 = (uint8_t)(t175 == ((uint8_t)1ULL));
                                if (!t176) {
                                    goto gm_lb13;
                                }
                                goto gm_lb10;
                            }
gm_lb13:;
                            gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 380, 13);
                        }
gm_lb10:;
                        goto gm_lb8;
                    }
gm_lb9:;
                }
gm_lb8:;
                goto gm_lb3;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        {
            {
                uint8_t t177 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                if (t177) {
                    goto gm_lb15;
                }
                gm_l71 = ((uint8_t)0);
                goto gm_lb14;
            }
gm_lb15:;
            {
                gm_l71 = ((uint8_t)1);
                goto gm_lb14;
            }
gm_lb16:;
            gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 387, 8);
        }
gm_lb14:;
        uint8_t t178 = gm_l71;
        if (t178) {
            gm_l70 = ((uint8_t)1);
        } else {
            uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&F.l18) + 8));
            uint8_t t180 = (t179 > ((uint64_t)0ULL));
            gm_l70 = t180;
        }
        uint8_t t181 = gm_l70;
        if (t181) {
        } else {
            {
                {
                    uint8_t t182 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                    if (t182) {
                        goto gm_lb18;
                    }
                    gm_l72 = ((uint8_t)0);
                    goto gm_lb17;
                }
gm_lb18:;
                {
                    gm_l72 = ((uint8_t)1);
                    goto gm_lb17;
                }
gm_lb19:;
                gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 389, 15);
            }
gm_lb17:;
            uint8_t t183 = gm_l72;
            if (t183) {
                uint8_t t184 = gm_l8;
                gm_b16_8 t185 = gm_f_safe_prelude_1sfobp7(t184);
                gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)gm_c69snm9duhi));
                void * t187 = gm_l0;
                gm_b16_8 t188 = GM_LD(gm_b16_8, (((uint8_t *)t187) + 264));
                gm_tfeab279c16rr t189;
                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 0), t185);
                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 16), t186);
                GM_ST(gm_b16_8, ((uint8_t *)&t189 + 32), t188);
                gm_b16_8 t190 = gm_f_format_padvetv_sso7d0d((void *)NULL, cx, NULL, &t189);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l23 = t190;
                uint64_t t191 = gm_l12;
                uint8_t t192 = (t191 > ((uint64_t)1ULL));
                if (t192) {
                    void * t193 = gm_l5;
                    void * t194 = (void *)(((uint8_t *)t193) + 16);
                    uint64_t t195 = gm_l12;
                    gm_f_split_jendjdm_sso7d0d((void *)&gm_l24, (void *)NULL, cx, NULL, t194, t195);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                } else {
                    memset(&gm_l24, 0, sizeof gm_l24);
                }
                {
                    {
                        uint8_t t196 = (uint8_t)((((uint8_t *)&gm_l24))[16] != 0);
                        if (!t196) {
                            goto gm_lb21;
                        }
                        gm_b16_8 t197 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l24));
                        gm_l25 = t197;
                        gm_b16_8 t198 = gm_l25;
                        gm_l26 = t198;
                        gm_l27 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t199 = gm_l27;
                                uint64_t t200 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                uint8_t t201 = (t199 < t200);
                                if (!t201) {
                                    goto gm_lb22;
                                }
                                {
                                    void * t202 = GM_LD(void *, ((uint8_t *)&gm_l26));
                                    uint64_t t203 = GM_LD(uint64_t, (((uint8_t *)&gm_l26) + 8));
                                    uint64_t t204 = gm_l27;
                                    {
                                        {
                                            gm_b16_8 t205 = GM_LD(gm_b16_8, (((uint8_t *)t202) + (uintptr_t)t204 * 16));
                                            gm_l28 = t205;
                                            void * t206 = (void *)((uint8_t *)&F.l18);
                                            gm_b16_8 t207 = gm_l23;
                                            gm_b16_8 t208 = gm_l28;
                                            gm_t6j6smj7qoctu t209;
                                            GM_ST(gm_b16_8, ((uint8_t *)&t209 + 0), t207);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t209 + 16), t208);
                                            gm_b16_8 t210 = gm_f_format_5029eea_sso7d0d((void *)NULL, cx, NULL, &t209);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&t210));
                                            gm_b0_1 t212 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t206, t211);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb25;
                                        }
gm_lb26:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 393, 13);
                                    }
gm_lb25:;
                                }
gm_lb24:;
                                uint64_t t213 = gm_l27;
                                uint64_t t214 = (uint64_t)((uint64_t)t213 + (uint64_t)((uint64_t)1ULL));
                                gm_l27 = t214;
                            }
                        }
gm_lb22:;
                        goto gm_lb20;
                    }
gm_lb21:;
                    {
                        {
                            uint64_t t215 = gm_l12;
                            uint8_t t216 = (t215 > ((uint64_t)1ULL));
                            if (!t216) {
                                goto gm_lb28;
                            }
                            {
                                {
                                    uint8_t t217 = (uint8_t)((((uint8_t *)&gm_l9))[8] != 0);
                                    if (t217) {
                                        goto gm_lb30;
                                    }
                                    gm_l73 = ((uint8_t)0);
                                    goto gm_lb29;
                                }
gm_lb30:;
                                {
                                    gm_l73 = ((uint8_t)1);
                                    goto gm_lb29;
                                }
gm_lb31:;
                                gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 395, 26);
                            }
gm_lb29:;
                            uint8_t t218 = gm_l73;
                            if (!t218) {
                                goto gm_lb28;
                            }
                            if (gm_pf454qfrpt6r(cx, gm_sad95m298up5o, 43, gm_srcqr4ch56kv6bv, 396, 17)) {
                                goto gm_lad;
                            }
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
gm_lb28:;
                    }
gm_lb27:;
                    void * t219 = (void *)((uint8_t *)&F.l18);
                    gm_b16_8 t220 = gm_l23;
                    void * t221 = gm_l5;
                    gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)t221));
                    gm_t6j6smj7qoctu t223;
                    GM_ST(gm_b16_8, ((uint8_t *)&t223 + 0), t220);
                    GM_ST(gm_b16_8, ((uint8_t *)&t223 + 16), t222);
                    gm_b16_8 t224 = gm_f_format_5029eea_sso7d0d((void *)NULL, cx, NULL, &t223);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t225 = GM_LD(gm_b16_8, ((uint8_t *)&t224));
                    gm_b0_1 t226 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t219, t225);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
gm_lb20:;
            } else {
                void * t227 = (void *)((uint8_t *)&F.l18);
                uint8_t t228 = gm_l8;
                gm_b16_8 t229 = gm_f_safe_prelude_1sfobp7(t228);
                void * t230 = gm_l0;
                gm_b16_8 t231 = GM_LD(gm_b16_8, (((uint8_t *)t230) + 264));
                void * t232 = gm_l0;
                gm_b16_8 t233 = GM_LD(gm_b16_8, (((uint8_t *)t232) + 280));
                void * t234 = gm_l5;
                gm_b16_8 t235 = GM_LD(gm_b16_8, ((uint8_t *)t234));
                gm_t0uuhaljsf410 t236;
                GM_ST(gm_b16_8, ((uint8_t *)&t236 + 0), t229);
                GM_ST(gm_b16_8, ((uint8_t *)&t236 + 16), t231);
                GM_ST(gm_b16_8, ((uint8_t *)&t236 + 32), t233);
                GM_ST(gm_b16_8, ((uint8_t *)&t236 + 48), t235);
                gm_b16_8 t237 = gm_f_format_79n8l9f_sso7d0d((void *)NULL, cx, NULL, &t236);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&t237));
                gm_b0_1 t239 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t227, t238);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
        }
    }
    {
        gm_trqfvmjtt4sij t240;
        gm_f_list_epvducg_sso7d0d((void *)&t240, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l29 = t240;
        {
            {
                uint8_t t241 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                if (t241) {
                    goto gm_lb33;
                }
                gm_l74 = ((uint8_t)0);
                goto gm_lb32;
            }
gm_lb33:;
            {
                gm_l74 = ((uint8_t)1);
                goto gm_lb32;
            }
gm_lb34:;
            gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 405, 8);
        }
gm_lb32:;
        uint8_t t242 = gm_l74;
        if (t242) {
            void * t243 = (void *)((uint8_t *)&F.l18);
            gm_f_clear_dvdem7p(t243);
        }
        gm_b16_8 t244 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
        gm_b16_8 t245 = GM_LD(gm_b16_8, ((uint8_t *)&t244));
        gm_l30 = t245;
        gm_l31 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t246 = gm_l31;
                uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                uint8_t t248 = (t246 < t247);
                if (!t248) {
                    goto gm_lb35;
                }
                {
                    uint64_t t249 = gm_l31;
                    void * t250 = GM_LD(void *, ((uint8_t *)&gm_l30));
                    uint64_t t251 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                    uint64_t t252 = gm_l31;
                    gm_b16_8 t253 = GM_LD(gm_b16_8, (((uint8_t *)t250) + (uintptr_t)t252 * 16));
                    GM_ST(uint64_t, ((uint8_t *)&gm_l75 + 0), t249);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l75 + 8), t253);
                    {
                        {
                            uint64_t t254 = GM_LD(uint64_t, ((uint8_t *)&gm_l75));
                            gm_l32 = t254;
                            gm_b16_8 t255 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l75) + 8));
                            gm_l33 = t255;
                            gm_b16_8 t256 = gm_l3;
                            uint64_t t257 = gm_l32;
                            gm_b16_8 t258 = gm_f_unit_path_3tdv4sg_sso7d0d((void *)NULL, cx, NULL, t256, t257);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l34 = t258;
                            uint8_t t259 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
                            if (t259) {
                                gm_b16_8 t260 = gm_l33;
                                gm_b16_8 t261 = gm_l34;
                                gm_b16_8 t262 = gm_f_absolute_6pqhsaj_sso7d0d((void *)NULL, cx, NULL, t261);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t263 = gm_f_resolve_lines_h4bf30f_sso7d0d((void *)NULL, cx, NULL, t260, t262);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l35 = t263;
                            } else {
                                gm_b16_8 t264 = gm_l33;
                                gm_l35 = t264;
                            }
                            gm_b16_8 t265 = gm_l34;
                            gm_b16_8 t266 = gm_l35;
                            uint8_t t267 = gm_f_write_generated_c_kb09043_sso7d0d((void *)NULL, cx, NULL, t265, t266);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t268 = (uint8_t)!t267;
                            if (t268) {
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
                            void * t269 = (void *)((uint8_t *)&F.l29);
                            gm_b16_8 t270 = gm_l34;
                            gm_b0_1 t271 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t269, t270);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb38;
                        }
gm_lb39:;
                        gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 406, 5);
                    }
gm_lb38:;
                }
gm_lb37:;
                uint64_t t272 = gm_l31;
                uint64_t t273 = (uint64_t)((uint64_t)t272 + (uint64_t)((uint64_t)1ULL));
                gm_l31 = t273;
            }
        }
gm_lb35:;
    }
    {
        void * t274 = (void *)((uint8_t *)&F.l4);
        gm_th2lqbo77pvsc t275 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l14));
        gm_f_build_flags_sn2j41p_sso7d0d((void *)&F.l36, (void *)NULL, cx, NULL, t274, &t275);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t276 = gm_f_wasi_target_lp6g335(&(*(gm_ta606rss5bi4r *)(((uint8_t *)&F.l4) + 440)));
        gm_l37 = t276;
        gm_trqfvmjtt4sij t277;
        gm_f_list_epvducg_sso7d0d((void *)&t277, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l38 = t277;
        gm_trqfvmjtt4sij t278;
        gm_f_list_epvducg_sso7d0d((void *)&t278, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l39 = t278;
        uint64_t t279 = GM_LD(uint64_t, (((uint8_t *)&F.l29) + 8));
        uint8_t t280 = (t279 > ((uint64_t)1ULL));
        if (t280) {
            gm_l76 = ((uint8_t)1);
        } else {
            uint8_t t281 = gm_l37;
            gm_l76 = t281;
        }
        uint8_t t282 = gm_l76;
        if (t282) {
            gm_l41 = ((uint64_t)0ULL);
            uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&F.l29) + 8));
            gm_l40 = t283;
            {
                for (;;) {
                    uint64_t t284 = gm_l41;
                    uint64_t t285 = gm_l40;
                    uint8_t t286 = (t284 < t285);
                    if (!t286) {
                        goto gm_lb40;
                    }
                    {
                        {
                            {
                                uint64_t t287 = gm_l41;
                                gm_l42 = t287;
                                void * t288 = (void *)((uint8_t *)&F.l39);
                                gm_b16_8 t289 = gm_l3;
                                uint64_t t290 = gm_l42;
                                gm_b16_8 t291 = gm_f_pid_token_c444nkv_sso7d0d((void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tq3m5qgvkpje8 t292;
                                GM_ST(gm_b16_8, ((uint8_t *)&t292 + 0), t289);
                                GM_ST(uint64_t, ((uint8_t *)&t292 + 16), t290);
                                GM_ST(gm_b16_8, ((uint8_t *)&t292 + 24), t291);
                                gm_b16_8 t293 = gm_f_format_kdp6nh1_sso7d0d((void *)NULL, cx, NULL, &t292);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t294 = GM_LD(gm_b16_8, ((uint8_t *)&t293));
                                gm_b0_1 t295 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t288, t294);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb43;
                            }
gm_lb44:;
                            gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 421, 9);
                        }
gm_lb43:;
                    }
gm_lb42:;
                    uint64_t t296 = gm_l41;
                    uint64_t t297 = (uint64_t)((uint64_t)t296 + (uint64_t)((uint64_t)1ULL));
                    gm_l41 = t297;
                }
            }
gm_lb40:;
            gm_trqfvmjtt4sij t298;
            gm_f_list_epvducg_sso7d0d((void *)&t298, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l43 = t298;
            void * t299 = (void *)((uint8_t *)&F.l43);
            gm_b16_8 t300 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
            gm_b16_8 t301 = GM_LD(gm_b16_8, ((uint8_t *)&t300));
            gm_b0_1 t302 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t299, t301);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t303 = (void *)((uint8_t *)&F.l43);
            gm_b16_8 t304;
            GM_ST(void *, (uint8_t *)&t304, (void *)(gm_sm8m7jldttgpj));
            GM_ST(uintptr_t, (uint8_t *)&t304 + 8, (uintptr_t)(37));
            gm_b0_1 t305 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t303, t304);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t306 = gm_l1;
            gm_b16_8 t307 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
            gm_b16_8 t308 = GM_LD(gm_b16_8, ((uint8_t *)&t307));
            gm_b16_8 t309 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
            gm_b16_8 t310 = GM_LD(gm_b16_8, ((uint8_t *)&t309));
            gm_b16_8 t311 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
            gm_b16_8 t312 = GM_LD(gm_b16_8, ((uint8_t *)&t311));
            uint64_t t313 = gm_l11;
            uint8_t t314 = gm_f_compile_objects_mu5secm_sso7d0d((void *)NULL, cx, NULL, t306, t308, t310, t312, t313);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l44 = t314;
            uint8_t t315 = gm_l44;
            uint8_t t316 = (uint8_t)!t315;
            if (t316) {
                gm_b16_8 t317 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
                gm_l45 = t317;
                gm_l46 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t318 = gm_l46;
                        uint64_t t319 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                        uint8_t t320 = (t318 < t319);
                        if (!t320) {
                            goto gm_lb45;
                        }
                        {
                            void * t321 = GM_LD(void *, ((uint8_t *)&gm_l45));
                            uint64_t t322 = GM_LD(uint64_t, (((uint8_t *)&gm_l45) + 8));
                            uint64_t t323 = gm_l46;
                            {
                                {
                                    gm_b16_8 t324 = GM_LD(gm_b16_8, (((uint8_t *)t321) + (uintptr_t)t323 * 16));
                                    gm_l47 = t324;
                                    gm_b16_8 t325 = gm_l47;
                                    gm_ttln0d0hd70en t326 = gm_f_remove_all_h0k1qkh_sso7d0d((void *)NULL, cx, NULL, t325);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb48;
                                }
gm_lb49:;
                                gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 429, 13);
                            }
gm_lb48:;
                        }
gm_lb47:;
                        uint64_t t327 = gm_l46;
                        uint64_t t328 = (uint64_t)((uint64_t)t327 + (uint64_t)((uint64_t)1ULL));
                        gm_l46 = t328;
                    }
                }
gm_lb45:;
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            void * t329 = (void *)((uint8_t *)&F.l38);
            gm_b16_8 t330 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
            gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&t330));
            gm_b0_1 t332 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t329, t331);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t333 = (void *)((uint8_t *)&F.l38);
            gm_b16_8 t334 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
            gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
            gm_b0_1 t336 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t333, t335);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
        gm_trqfvmjtt4sij t337;
        gm_f_list_epvducg_sso7d0d((void *)&t337, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l48 = t337;
        gm_b16_8 t338 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
        gm_l49 = t338;
        gm_l50 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t339 = gm_l50;
                uint64_t t340 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                uint8_t t341 = (t339 < t340);
                if (!t341) {
                    goto gm_lb50;
                }
                {
                    void * t342 = GM_LD(void *, ((uint8_t *)&gm_l49));
                    uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&gm_l49) + 8));
                    uint64_t t344 = gm_l50;
                    {
                        {
                            gm_b16_8 t345 = GM_LD(gm_b16_8, (((uint8_t *)t342) + (uintptr_t)t344 * 16));
                            gm_l51 = t345;
                            uint8_t t346 = gm_l37;
                            if (t346) {
                                gm_b16_8 t347 = gm_l51;
                                gm_b16_8 t348 = gm_l6;
                                uint8_t t349 = (gm_eq0iqiubfm7e(((uint8_t *)&t347), ((uint8_t *)&t348)));
                                gm_l77 = t349;
                            } else {
                                gm_l77 = ((uint8_t)0);
                            }
                            uint8_t t350 = gm_l77;
                            uint8_t t351 = (uint8_t)!t350;
                            if (t351) {
                                void * t352 = (void *)((uint8_t *)&F.l48);
                                gm_b16_8 t353 = gm_l51;
                                gm_b0_1 t354 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t352, t353);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb53;
                        }
gm_lb54:;
                        gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 437, 5);
                    }
gm_lb53:;
                }
gm_lb52:;
                uint64_t t355 = gm_l50;
                uint64_t t356 = (uint64_t)((uint64_t)t355 + (uint64_t)((uint64_t)1ULL));
                gm_l50 = t356;
            }
        }
gm_lb50:;
        uint8_t t357 = gm_l37;
        if (t357) {
            void * t358 = (void *)((uint8_t *)&F.l48);
            gm_b16_8 t359 = gm_f_wasi_link_flags_6mu198c_sso7d0d((void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b0_1 t360 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t358, t359);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        uint8_t t361 = gm_l15;
        if (t361) {
            void * t362 = (void *)((uint8_t *)&F.l48);
            gm_f_lto_link_flags_0rmh9d3_sso7d0d((void *)&gm_l78, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t363 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l78));
            gm_b16_8 t364 = GM_LD(gm_b16_8, ((uint8_t *)&t363));
            gm_b0_1 t365 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t362, t364);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        gm_trqfvmjtt4sij t366;
        gm_f_list_epvducg_sso7d0d((void *)&t366, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l52 = t366;
        void * t367 = (void *)((uint8_t *)&F.l52);
        gm_b16_8 t368;
        GM_ST(void *, (uint8_t *)&t368, (void *)(gm_s65qt8qo64cje));
        GM_ST(uintptr_t, (uint8_t *)&t368 + 8, (uintptr_t)(2));
        gm_b0_1 t369 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t367, t368);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t370 = (void *)((uint8_t *)&F.l52);
        gm_b16_8 t371 = gm_l3;
        gm_b0_1 t372 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t370, t371);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t373 = (void *)((uint8_t *)&F.l52);
        gm_b16_8 t374 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
        gm_b16_8 t375 = GM_LD(gm_b16_8, ((uint8_t *)&t374));
        gm_b0_1 t376 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t373, t375);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        {
            {
                uint8_t t377 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
                if (!t377) {
                    goto gm_lb56;
                }
                gm_b16_8 t378 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
                gm_l53 = t378;
                void * t379 = (void *)((uint8_t *)&F.l52);
                gm_b16_8 t380 = gm_l53;
                gm_b0_1 t381 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t379, t380);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb55;
            }
gm_lb56:;
        }
gm_lb55:;
    }
    {
        {
            {
                uint8_t t382 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                if (!t382) {
                    goto gm_lb58;
                }
                gm_b16_8 t383 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                gm_l54 = t383;
                void * t384 = (void *)((uint8_t *)&F.l52);
                gm_b16_8 t385 = gm_l54;
                gm_b0_1 t386 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t384, t385);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb57;
            }
gm_lb58:;
        }
gm_lb57:;
        void * t387 = (void *)((uint8_t *)&F.l52);
        void * t388 = gm_l2;
        gm_b16_8 t389 = GM_LD(gm_b16_8, ((uint8_t *)t388));
        gm_b16_8 t390 = GM_LD(gm_b16_8, ((uint8_t *)&t389));
        gm_b0_1 t391 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t387, t390);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t392 = (void *)((uint8_t *)&F.l52);
        void * t393 = gm_l1;
        gm_b16_8 t394 = GM_LD(gm_b16_8, (((uint8_t *)t393) + 32));
        gm_b0_1 t395 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t392, t394);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t396 = (void *)((uint8_t *)&F.l52);
        void * t397 = gm_l2;
        void * t398 = gm_l5;
        gm_b16_8 t399 = GM_LD(gm_b16_8, (((uint8_t *)t398) + 192));
        gm_ta606rss5bi4r t400 = GM_LD(gm_ta606rss5bi4r, (((uint8_t *)&F.l4) + 440));
        gm_f_library_args_tffsh8e_sso7d0d((void *)&gm_l79, (void *)NULL, cx, NULL, t397, t399, &t400);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t401 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l79));
        gm_b16_8 t402 = GM_LD(gm_b16_8, ((uint8_t *)&t401));
        gm_b0_1 t403 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t396, t402);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t404 = (void *)((uint8_t *)&F.l52);
        gm_b16_8 t405;
        GM_ST(void *, (uint8_t *)&t405, (void *)(gm_s6077qnlc299h));
        GM_ST(uintptr_t, (uint8_t *)&t405 + 8, (uintptr_t)(3));
        gm_b0_1 t406 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t404, t405);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t407 = (void *)((uint8_t *)&F.l52);
        gm_b16_8 t408 = gm_f_windows_libs_hmrgs9s_sso7d0d((void *)NULL, cx, NULL, &(*(gm_ta606rss5bi4r *)(((uint8_t *)&F.l4) + 440)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t409 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t407, t408);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t410 = gm_l1;
        gm_b16_8 t411 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
        gm_b16_8 t412 = GM_LD(gm_b16_8, ((uint8_t *)&t411));
        gm_b16_8 t413 = GM_LD(gm_b16_8, ((uint8_t *)&F.l52));
        gm_b16_8 t414 = GM_LD(gm_b16_8, ((uint8_t *)&t413));
        gm_f_command_i0kdobf_sso7d0d((void *)&F.l55, (void *)NULL, cx, NULL, t410, t412, t414);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t415 = gm_l1;
        gm_b16_8 t416 = GM_LD(gm_b16_8, ((uint8_t *)&F.l55));
        gm_b16_8 t417 = GM_LD(gm_b16_8, ((uint8_t *)&t416));
        uint8_t t418 = gm_f_run_compiler_ulaqcb1_sso7d0d((void *)NULL, cx, NULL, t415, t417);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l56 = t418;
        gm_b16_8 t419 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
        gm_l57 = t419;
        gm_l58 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t420 = gm_l58;
                uint64_t t421 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                uint8_t t422 = (t420 < t421);
                if (!t422) {
                    goto gm_lb59;
                }
                {
                    void * t423 = GM_LD(void *, ((uint8_t *)&gm_l57));
                    uint64_t t424 = GM_LD(uint64_t, (((uint8_t *)&gm_l57) + 8));
                    uint64_t t425 = gm_l58;
                    {
                        {
                            gm_b16_8 t426 = GM_LD(gm_b16_8, (((uint8_t *)t423) + (uintptr_t)t425 * 16));
                            gm_l59 = t426;
                            gm_b16_8 t427 = gm_l59;
                            gm_ttln0d0hd70en t428 = gm_f_remove_all_h0k1qkh_sso7d0d((void *)NULL, cx, NULL, t427);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb62;
                        }
gm_lb63:;
                        gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 455, 5);
                    }
gm_lb62:;
                }
gm_lb61:;
                uint64_t t429 = gm_l58;
                uint64_t t430 = (uint64_t)((uint64_t)t429 + (uint64_t)((uint64_t)1ULL));
                gm_l58 = t430;
            }
        }
gm_lb59:;
    }
    {
        uint8_t t431 = gm_l56;
        uint8_t t432 = (uint8_t)!t431;
        if (t432) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        uint8_t t433 = gm_l37;
        if (t433) {
            gm_b16_8 t434 = gm_l3;
            gm_b16_8 t435 = gm_l6;
            uint8_t t436 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
            gm_f_asyncify_bs28ebq_sso7d0d((void *)&gm_l80, (void *)NULL, cx, NULL, t434, t435, t436);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t437 = (uint8_t)!((((uint8_t *)&gm_l80))[0] != 0);
            if (t437) {
            } else {
                gm_b16_8 t438 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l80) + 8));
                gm_l60 = t438;
                gm_b16_8 t439 = gm_l60;
                if ((GM_LD(uintptr_t, ((uint8_t *)&t439) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t439)), GM_LD(uintptr_t, ((uint8_t *)&t439) + 8), gm_srcqr4ch56kv6bv, 459, 13))) {
                    goto gm_lad;
                }
                if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcqr4ch56kv6bv, 459, 13)) {
                    goto gm_lad;
                }
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
        }
        F.ret = ((uint8_t)1);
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
inline __attribute__((aligned(4))) uint8_t gm_f_compile_cdm3hj7(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, const void * a3) {
    struct gm_fr_compile_cdm3hj7 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* root */
    gm_b16_8 gm_l2; /* exe */
    uint64_t gm_l4; /* d */
    uint32_t gm_l5; /* main */
    gm_tdvq40fmif5j0 gm_l6; /* entries */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&F.l3, a3, sizeof F.l3);
    gm_tf5srh4mp4b3i gm_l7;
    uint8_t gm_l8;
    gm_t6c63nqn0p47o gm_l9;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = gm_l1;
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sog4rksrmsqd2));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(4));
    gm_tf5srh4mp4b3i t8 = gm_f_lookup_59juqoo(t5, t6, t7);
    gm_l7 = t8;
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
    if (t9) {
        uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
        gm_l4 = t10;
    } else {
        if (gm_pf454qfrpt6r(cx, gm_setv7ejg35cg9, 42, gm_srcqr4ch56kv6bv, 86, 9)) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            {
                void * t11 = gm_l0;
                uint64_t t12 = gm_l4;
                gm_f_resolve_decl_pus042v((void *)&gm_l9, (void *)NULL, cx, NULL, t11, t12);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)6ULL));
            if (!t14) {
                goto gm_lb2;
            }
            uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 8));
            gm_l5 = t15;
            void * t16 = gm_l0;
            uint32_t t17 = gm_l5;
            uint32_t t18 = gm_f_entry_point_n2gu79u((void *)NULL, cx, NULL, t16, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tdvq40fmif5j0 t19;
            GM_ST(uint32_t, ((uint8_t *)&t19 + 0), t18);
            gm_l6 = t19;
            {
                void * t20 = gm_l0;
                void * t21 = (void *)((uint8_t *)&gm_l6);
                uint64_t t22 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t21 + (uintptr_t)((uint64_t)0ULL) * 4)));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
                gm_b16_8 t25 = gm_l2;
                uint8_t t26 = gm_f_compile_entries_l9qlniu((void *)NULL, cx, NULL, t20, t24, ((uint8_t)0), t25, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l3)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t26;
            }
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l8 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t27 = gm_l8;
    F.ret = t27;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_compile_cdm3hj7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2, const void * a3) {
    struct gm_fr_compile_cdm3hj7 F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* root */
    gm_b16_8 gm_l2; /* exe */
    uint64_t gm_l4; /* d */
    uint32_t gm_l5; /* main */
    gm_tdvq40fmif5j0 gm_l6; /* entries */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&F.l3, a3, sizeof F.l3);
    gm_tf5srh4mp4b3i gm_l7;
    uint8_t gm_l8;
    gm_t6c63nqn0p47o gm_l9;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = gm_l1;
    gm_b16_8 t7;
    GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sog4rksrmsqd2));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(4));
    gm_tf5srh4mp4b3i t8 = gm_f_lookup_59juqoo(t5, t6, t7);
    gm_l7 = t8;
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l7))[8] != 0);
    if (t9) {
        uint64_t t10 = GM_LD(uint64_t, ((uint8_t *)&gm_l7));
        gm_l4 = t10;
    } else {
        if (gm_pf454qfrpt6r(cx, gm_setv7ejg35cg9, 42, gm_srcqr4ch56kv6bv, 86, 9)) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            {
                void * t11 = gm_l0;
                uint64_t t12 = gm_l4;
                gm_f_resolve_decl_pus042v_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t11, t12);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)6ULL));
            if (!t14) {
                goto gm_lb2;
            }
            uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)&gm_l9) + 8));
            gm_l5 = t15;
            void * t16 = gm_l0;
            uint32_t t17 = gm_l5;
            uint32_t t18 = gm_f_entry_point_n2gu79u_sso7d0d((void *)NULL, cx, NULL, t16, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tdvq40fmif5j0 t19;
            GM_ST(uint32_t, ((uint8_t *)&t19 + 0), t18);
            gm_l6 = t19;
            {
                void * t20 = gm_l0;
                void * t21 = (void *)((uint8_t *)&gm_l6);
                uint64_t t22 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t23;
                GM_ST(void *, (uint8_t *)&t23, (void *)(((uint8_t *)t21 + (uintptr_t)((uint64_t)0ULL) * 4)));
                GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(t22));
                gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&t23));
                gm_b16_8 t25 = gm_l2;
                uint8_t t26 = gm_f_compile_entries_l9qlniu_sso7d0d((void *)NULL, cx, NULL, t20, t24, ((uint8_t)0), t25, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l3)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l8 = t26;
            }
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l8 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t27 = gm_l8;
    F.ret = t27;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_compile_entries_l9qlniu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, gm_b16_8 a3, const void * a4) {
    struct gm_fr_compile_entries_l9qlniu F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* entries */
    uint8_t gm_l2; /* select */
    gm_b16_8 gm_l3; /* exe */
    GM_STACK_CHECK(&F, 1006u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&F.l4, a4, sizeof F.l4);
    gm_th6ndr6oc82uc gm_l6;
    {
        void * t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_b16_8 t4 = gm_l1;
        uint8_t t5 = gm_l2;
        gm_t4f862nh4dv5t t6 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)&F.l4));
        gm_f_generate_program_9mr9pv8((void *)&gm_l6, (void *)NULL, cx, NULL, t2, t3, t4, t5, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l6))[296] != 0);
    if (t7) {
        memmove(((uint8_t *)&F.l5), ((uint8_t *)&gm_l6), 296);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t8 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t9 = gm_l3;
        uint8_t t10 = gm_f_compile_built_8o9nmfu((void *)NULL, cx, NULL, t8, t9, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t10;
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
inline __attribute__((aligned(4))) uint8_t gm_f_compile_entries_l9qlniu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint8_t a2, gm_b16_8 a3, const void * a4) {
    struct gm_fr_compile_entries_l9qlniu F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* entries */
    uint8_t gm_l2; /* select */
    gm_b16_8 gm_l3; /* exe */
    GM_STACK_CHECK(&F, 1006u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&F.l4, a4, sizeof F.l4);
    gm_th6ndr6oc82uc gm_l6;
    {
        void * t2 = gm_l0;
        gm_b16_8 t3 = gm_l1;
        gm_b16_8 t4 = gm_l1;
        uint8_t t5 = gm_l2;
        gm_t4f862nh4dv5t t6 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)&F.l4));
        gm_f_generate_program_9mr9pv8_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL, t2, t3, t4, t5, &t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l6))[296] != 0);
    if (t7) {
        memmove(((uint8_t *)&F.l5), ((uint8_t *)&gm_l6), 296);
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        void * t8 = (void *)((uint8_t *)&F.l5);
        gm_b16_8 t9 = gm_l3;
        uint8_t t10 = gm_f_compile_built_8o9nmfu_sso7d0d((void *)NULL, cx, NULL, t8, t9, &(*(gm_t4f862nh4dv5t *)((uint8_t *)&F.l4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t10;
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
__attribute__((aligned(4))) uint8_t gm_f_compile_object_k7kbtpr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, const void * a3) {
    struct gm_fr_compile_object_k7kbtpr F;
    void * gm_l0; /* b */
    void * gm_l1; /* tc */
    gm_b16_8 gm_l2; /* obj */
    gm_b16_8 gm_l4; /* c_file */
    gm_b16_8 gm_l5; /* opt */
    gm_b16_8 gm_l6; /* prelude */
    gm_b16_8 gm_l7; /* code */
    GM_STACK_CHECK(&F, 1248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&F.l3, a3, sizeof F.l3);
    gm_b16_8 gm_l11;
    gm_trqfvmjtt4sij gm_l12;
    gm_b16_8 t2 = gm_l2;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_cncadt9((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t4;
    void * t5 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t6 = gm_f_opt_level_gnm5dcm(t5);
    gm_l5 = t6;
    void * t7 = gm_l0;
    uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t7) + 209));
    if (t8) {
        gm_b16_8 t9;
        GM_ST(void *, (uint8_t *)&t9, (void *)(gm_s7qmtc95nc11i));
        GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(23));
        gm_l11 = t9;
    } else {
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(0));
        gm_l11 = t10;
    }
    {
        gm_b16_8 t11 = gm_l11;
        gm_t9qkh0rsooc8d t12 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 4));
        uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&t12) + 0));
        uint8_t t14 = (uint8_t)((t13 == ((uint8_t)2ULL)));
        gm_t9qkh0rsooc8d t15;
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)2ULL));
        gm_b16_8 t16 = gm_f_safe_prelude_1sfobp7(t14);
        gm_t6j6smj7qoctu t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
        gm_b16_8 t18 = gm_f_format_obks939((void *)NULL, cx, NULL, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t18;
    }
    gm_t9qkh0rsooc8d t19 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 4));
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
    uint8_t t21 = (uint8_t)((t20 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t22;
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)2ULL));
    if (t21) {
        gm_b16_8 t23 = gm_l6;
        void * t24 = gm_l0;
        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 216));
        gm_t3877pk7lv748 t26;
        GM_ST(gm_b16_8, ((uint8_t *)&t26 + 0), t23);
        GM_ST(uint64_t, ((uint8_t *)&t26 + 16), t25);
        gm_b16_8 t27 = gm_f_format_c9f2e50((void *)NULL, cx, NULL, &t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t27;
    }
    {
        gm_b16_8 t28 = gm_l6;
        void * t29 = gm_l0;
        gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t29) + 264));
        void * t31 = gm_l0;
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 280));
        void * t33 = gm_l0;
        gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)t33));
        gm_t0uuhaljsf410 t35;
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 0), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 16), t30);
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 32), t32);
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 48), t34);
        gm_b16_8 t36 = gm_f_format_f2pdud5((void *)NULL, cx, NULL, &t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
        gm_l7 = t37;
    }
    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 33));
    if (t38) {
        gm_b16_8 t39 = gm_l7;
        gm_b16_8 t40 = gm_l4;
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
        gm_b16_8 t42 = gm_f_absolute_6pqhsaj((void *)NULL, cx, NULL, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t43 = gm_f_resolve_lines_h4bf30f((void *)NULL, cx, NULL, t39, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t43;
    }
    gm_b16_8 t44 = gm_l4;
    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
    gm_b16_8 t46 = gm_l7;
    uint8_t t47 = gm_f_write_generated_c_kb09043((void *)NULL, cx, NULL, t45, t46);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t48 = (uint8_t)!t47;
    if (t48) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t49;
        gm_f_list_epvducg((void *)&t49, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t49;
    }
    void * t50 = (void *)((uint8_t *)&F.l8);
    void * t51 = (void *)((uint8_t *)gm_c9kbl60m0p1);
    uint64_t t52 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t53;
    GM_ST(void *, (uint8_t *)&t53, (void *)(((uint8_t *)t51 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(t52));
    gm_b0_1 t54 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t50, t53);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t55 = (void *)((uint8_t *)&F.l8);
    gm_b16_8 t56;
    GM_ST(void *, (uint8_t *)&t56, (void *)(gm_s463po27vtmnn));
    GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(14));
    gm_b0_1 t57 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t55, t56);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t58 = (void *)((uint8_t *)&F.l8);
    gm_b16_8 t59 = gm_l5;
    gm_b0_1 t60 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t58, t59);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t61 = (void *)((uint8_t *)&F.l8);
        void * t62 = (void *)((uint8_t *)&F.l3);
        void * t63 = gm_l1;
        gm_th2lqbo77pvsc t64;
        gm_f_compiler_version_hj63jgf((void *)&t64, (void *)NULL, cx, NULL, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_gcc_flags_2b8pv2r((void *)&gm_l12, (void *)NULL, cx, NULL, t62, &t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
        gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
        gm_b0_1 t67 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t61, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 33));
    if (t68) {
        void * t69 = (void *)((uint8_t *)&F.l8);
        gm_b16_8 t70;
        GM_ST(void *, (uint8_t *)&t70, (void *)(gm_sn0peadng5i31));
        GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(2));
        gm_b0_1 t71 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t69, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t72;
        GM_ST(void *, (uint8_t *)&t72, (void *)(gm_s4vd6e3mkiiso));
        GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(2));
        gm_b16_8 t73;
        GM_ST(void *, (uint8_t *)&t73, (void *)(gm_s65qt8qo64cje));
        GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(2));
        gm_b16_8 t74 = gm_l2;
        gm_b16_8 t75 = gm_l4;
        gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
        gm_tdmi4fk9nhqa7 t77;
        GM_ST(gm_b16_8, ((uint8_t *)&t77 + 0), t72);
        GM_ST(gm_b16_8, ((uint8_t *)&t77 + 16), t73);
        GM_ST(gm_b16_8, ((uint8_t *)&t77 + 32), t74);
        GM_ST(gm_b16_8, ((uint8_t *)&t77 + 48), t76);
        F.l9 = t77;
    }
    {
        void * t78 = gm_l1;
        gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
        void * t81 = (void *)((uint8_t *)&F.l9);
        uint64_t t82 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t83;
        GM_ST(void *, (uint8_t *)&t83, (void *)(((uint8_t *)t81 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(t82));
        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
        gm_f_command_i0kdobf((void *)&F.l10, (void *)NULL, cx, NULL, t78, t80, t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t85 = gm_l1;
    gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
    gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&t86));
    uint8_t t88 = gm_f_run_compiler_ulaqcb1((void *)NULL, cx, NULL, t85, t87);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) uint8_t gm_f_compile_object_k7kbtpr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_b16_8 a2, const void * a3) {
    struct gm_fr_compile_object_k7kbtpr F;
    void * gm_l0; /* b */
    void * gm_l1; /* tc */
    gm_b16_8 gm_l2; /* obj */
    gm_b16_8 gm_l4; /* c_file */
    gm_b16_8 gm_l5; /* opt */
    gm_b16_8 gm_l6; /* prelude */
    gm_b16_8 gm_l7; /* code */
    GM_STACK_CHECK(&F, 1248u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&F.l3, a3, sizeof F.l3);
    gm_b16_8 gm_l11;
    gm_trqfvmjtt4sij gm_l12;
    gm_b16_8 t2 = gm_l2;
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    gm_b16_8 t4 = gm_f_format_cncadt9_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t4;
    void * t5 = (void *)((uint8_t *)&F.l3);
    gm_b16_8 t6 = gm_f_opt_level_gnm5dcm(t5);
    gm_l5 = t6;
    void * t7 = gm_l0;
    uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t7) + 209));
    if (t8) {
        gm_b16_8 t9;
        GM_ST(void *, (uint8_t *)&t9, (void *)(gm_s7qmtc95nc11i));
        GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(23));
        gm_l11 = t9;
    } else {
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(0));
        gm_l11 = t10;
    }
    {
        gm_b16_8 t11 = gm_l11;
        gm_t9qkh0rsooc8d t12 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 4));
        uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&t12) + 0));
        uint8_t t14 = (uint8_t)((t13 == ((uint8_t)2ULL)));
        gm_t9qkh0rsooc8d t15;
        GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)2ULL));
        gm_b16_8 t16 = gm_f_safe_prelude_1sfobp7(t14);
        gm_t6j6smj7qoctu t17;
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t11);
        GM_ST(gm_b16_8, ((uint8_t *)&t17 + 16), t16);
        gm_b16_8 t18 = gm_f_format_obks939_sso7d0d((void *)NULL, cx, NULL, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t18;
    }
    gm_t9qkh0rsooc8d t19 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l3) + 4));
    uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&t19) + 0));
    uint8_t t21 = (uint8_t)((t20 == ((uint8_t)2ULL)));
    gm_t9qkh0rsooc8d t22;
    GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)2ULL));
    if (t21) {
        gm_b16_8 t23 = gm_l6;
        void * t24 = gm_l0;
        uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)t24) + 216));
        gm_t3877pk7lv748 t26;
        GM_ST(gm_b16_8, ((uint8_t *)&t26 + 0), t23);
        GM_ST(uint64_t, ((uint8_t *)&t26 + 16), t25);
        gm_b16_8 t27 = gm_f_format_c9f2e50_sso7d0d((void *)NULL, cx, NULL, &t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t27;
    }
    {
        gm_b16_8 t28 = gm_l6;
        void * t29 = gm_l0;
        gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)t29) + 264));
        void * t31 = gm_l0;
        gm_b16_8 t32 = GM_LD(gm_b16_8, (((uint8_t *)t31) + 280));
        void * t33 = gm_l0;
        gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)t33));
        gm_t0uuhaljsf410 t35;
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 0), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 16), t30);
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 32), t32);
        GM_ST(gm_b16_8, ((uint8_t *)&t35 + 48), t34);
        gm_b16_8 t36 = gm_f_format_f2pdud5_sso7d0d((void *)NULL, cx, NULL, &t35);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&t36));
        gm_l7 = t37;
    }
    uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 33));
    if (t38) {
        gm_b16_8 t39 = gm_l7;
        gm_b16_8 t40 = gm_l4;
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&t40));
        gm_b16_8 t42 = gm_f_absolute_6pqhsaj_sso7d0d((void *)NULL, cx, NULL, t41);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t43 = gm_f_resolve_lines_h4bf30f_sso7d0d((void *)NULL, cx, NULL, t39, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t43;
    }
    gm_b16_8 t44 = gm_l4;
    gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&t44));
    gm_b16_8 t46 = gm_l7;
    uint8_t t47 = gm_f_write_generated_c_kb09043_sso7d0d((void *)NULL, cx, NULL, t45, t46);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t48 = (uint8_t)!t47;
    if (t48) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t49;
        gm_f_list_epvducg_sso7d0d((void *)&t49, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l8 = t49;
    }
    void * t50 = (void *)((uint8_t *)&F.l8);
    void * t51 = (void *)((uint8_t *)gm_c9kbl60m0p1);
    uint64_t t52 = ((uintptr_t)((uint64_t)8ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t53;
    GM_ST(void *, (uint8_t *)&t53, (void *)(((uint8_t *)t51 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(t52));
    gm_b0_1 t54 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t50, t53);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t55 = (void *)((uint8_t *)&F.l8);
    gm_b16_8 t56;
    GM_ST(void *, (uint8_t *)&t56, (void *)(gm_s463po27vtmnn));
    GM_ST(uintptr_t, (uint8_t *)&t56 + 8, (uintptr_t)(14));
    gm_b0_1 t57 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t55, t56);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t58 = (void *)((uint8_t *)&F.l8);
    gm_b16_8 t59 = gm_l5;
    gm_b0_1 t60 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t58, t59);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t61 = (void *)((uint8_t *)&F.l8);
        void * t62 = (void *)((uint8_t *)&F.l3);
        void * t63 = gm_l1;
        gm_th2lqbo77pvsc t64;
        gm_f_compiler_version_hj63jgf_sso7d0d((void *)&t64, (void *)NULL, cx, NULL, t63);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_gcc_flags_2b8pv2r_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t62, &t64);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t65 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l12));
        gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
        gm_b0_1 t67 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t61, t66);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 33));
    if (t68) {
        void * t69 = (void *)((uint8_t *)&F.l8);
        gm_b16_8 t70;
        GM_ST(void *, (uint8_t *)&t70, (void *)(gm_sn0peadng5i31));
        GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(2));
        gm_b0_1 t71 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t69, t70);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_b16_8 t72;
        GM_ST(void *, (uint8_t *)&t72, (void *)(gm_s4vd6e3mkiiso));
        GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(2));
        gm_b16_8 t73;
        GM_ST(void *, (uint8_t *)&t73, (void *)(gm_s65qt8qo64cje));
        GM_ST(uintptr_t, (uint8_t *)&t73 + 8, (uintptr_t)(2));
        gm_b16_8 t74 = gm_l2;
        gm_b16_8 t75 = gm_l4;
        gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
        gm_tdmi4fk9nhqa7 t77;
        GM_ST(gm_b16_8, ((uint8_t *)&t77 + 0), t72);
        GM_ST(gm_b16_8, ((uint8_t *)&t77 + 16), t73);
        GM_ST(gm_b16_8, ((uint8_t *)&t77 + 32), t74);
        GM_ST(gm_b16_8, ((uint8_t *)&t77 + 48), t76);
        F.l9 = t77;
    }
    {
        void * t78 = gm_l1;
        gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&F.l8));
        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
        void * t81 = (void *)((uint8_t *)&F.l9);
        uint64_t t82 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t83;
        GM_ST(void *, (uint8_t *)&t83, (void *)(((uint8_t *)t81 + (uintptr_t)((uint64_t)0ULL) * 16)));
        GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(t82));
        gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&t83));
        gm_f_command_i0kdobf_sso7d0d((void *)&F.l10, (void *)NULL, cx, NULL, t78, t80, t84);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t85 = gm_l1;
    gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
    gm_b16_8 t87 = GM_LD(gm_b16_8, ((uint8_t *)&t86));
    uint8_t t88 = gm_f_run_compiler_ulaqcb1_sso7d0d((void *)NULL, cx, NULL, t85, t87);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_emitted_units_7f3nie0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_emitted_units_7f3nie0 F;
    void * gm_l0; /* b */
    uint8_t gm_l1; /* debug_info */
    gm_b16_8 gm_l2; /* v */
    uint64_t gm_l3; /* n */
    GM_STACK_CHECK(&F, 253u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l4;
    gm_tutnubt6u4hoq gm_l5;
    uint8_t t2 = gm_l1;
    if (t2) {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    {
        gm_b16_8 t3;
        GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdahvc1997d01));
        GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
        gm_node *pn4 = gm_find(cx, 621690230);
        if (!pn4) gm_trap("no handler installed for effect `Env`", gm_srcqr4ch56kv6bv, 260, 10);
        gm_th2lqbo77pvsc t5;
        if (pn4->kind == GM_NATIVE) {
            const uint8_t *ev; size_t evn;
            bool evok = gm_env_var(GM_LD(void *, &t3), GM_LD(uintptr_t, (uint8_t *)&t3 + 8), &ev, &evn);
            gm_b16_8 t6;
            GM_ST(void *, (uint8_t *)&t6, (void *)(ev));
            GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(evn));
            gm_th2lqbo77pvsc t7;
            GM_ST(uint8_t, (uint8_t *)&t7 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t7 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t7 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t7), t6);
            ((uint8_t *)&t7)[16] = 1;
            gm_th2lqbo77pvsc t8;
            memset(&t8, 0, sizeof t8);
            t5 = evok ? t7 : t8;
        } else {
            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn4->clauses[1])((void *)&t5, pn4->env, pn4->hctx, pn4, t3);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t5;
    }
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        gm_l2 = t10;
    } else {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    {
        gm_b16_8 t11 = gm_l2;
        gm_f_parse_int_3ce02np((void *)&gm_l5, t11);
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t12) {
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        gm_l3 = t13;
    } else {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    uint64_t t14 = gm_l3;
    uint8_t t15 = (t14 < ((uint64_t)2ULL));
    if (t15) {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    {
        void * t16 = gm_l0;
        void * t17 = (void *)(((uint8_t *)t16) + 16);
        gm_f_split_by_file_hgjqgsp((void *)&(*(gm_ttu09lij36f8c *)gm_out), (void *)NULL, cx, NULL, t17);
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
inline __attribute__((aligned(4))) void gm_f_emitted_units_7f3nie0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_emitted_units_7f3nie0 F;
    void * gm_l0; /* b */
    uint8_t gm_l1; /* debug_info */
    gm_b16_8 gm_l2; /* v */
    uint64_t gm_l3; /* n */
    GM_STACK_CHECK(&F, 253u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_th2lqbo77pvsc gm_l4;
    gm_tutnubt6u4hoq gm_l5;
    uint8_t t2 = gm_l1;
    if (t2) {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    {
        gm_b16_8 t3;
        GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdahvc1997d01));
        GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(13));
        gm_node *pn4 = gm_find(cx, 621690230);
        if (!pn4) gm_trap("no handler installed for effect `Env`", gm_srcqr4ch56kv6bv, 260, 10);
        gm_th2lqbo77pvsc t5;
        if (pn4->kind == GM_NATIVE) {
            const uint8_t *ev; size_t evn;
            bool evok = gm_env_var(GM_LD(void *, &t3), GM_LD(uintptr_t, (uint8_t *)&t3 + 8), &ev, &evn);
            gm_b16_8 t6;
            GM_ST(void *, (uint8_t *)&t6, (void *)(ev));
            GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(evn));
            gm_th2lqbo77pvsc t7;
            GM_ST(uint8_t, (uint8_t *)&t7 + 17, 0);
            GM_ST(uint16_t, (uint8_t *)&t7 + 18, 0);
            GM_ST(uint32_t, (uint8_t *)&t7 + 20, 0);
            GM_ST(gm_b16_8, ((uint8_t *)&t7), t6);
            ((uint8_t *)&t7)[16] = 1;
            gm_th2lqbo77pvsc t8;
            memset(&t8, 0, sizeof t8);
            t5 = evok ? t7 : t8;
        } else {
            ((void (*)(void *, void *, gm_node *, gm_node *, gm_b16_8))pn4->clauses[1])((void *)&t5, pn4->env, pn4->hctx, pn4, t3);
        }
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t5;
    }
    uint8_t t9 = (uint8_t)((((uint8_t *)&gm_l4))[16] != 0);
    if (t9) {
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l4));
        gm_l2 = t10;
    } else {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    {
        gm_b16_8 t11 = gm_l2;
        gm_f_parse_int_3ce02np((void *)&gm_l5, t11);
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
    if (t12) {
        uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        gm_l3 = t13;
    } else {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    uint64_t t14 = gm_l3;
    uint8_t t15 = (t14 < ((uint64_t)2ULL));
    if (t15) {
        memset(&(*(gm_ttu09lij36f8c *)gm_out), 0, sizeof (*(gm_ttu09lij36f8c *)gm_out));
        goto gm_fdone;
    }
    {
        void * t16 = gm_l0;
        void * t17 = (void *)(((uint8_t *)t16) + 16);
        gm_f_split_by_file_hgjqgsp_sso7d0d((void *)&(*(gm_ttu09lij36f8c *)gm_out), (void *)NULL, cx, NULL, t17);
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
inline __attribute__((aligned(4))) void gm_f_gcc_flags_2b8pv2r(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_gcc_flags_2b8pv2r F;
    void * gm_l0; /* opts */
    gm_th2lqbo77pvsc gm_l1; /* version */
    GM_STACK_CHECK(&F, 164u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t4;
        gm_f_list_epvducg((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t4;
    }
    {
        {
            void * t5 = gm_l0;
            gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t5) + 4));
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
            uint8_t t8 = (uint8_t)((t7 == ((uint8_t)0ULL)));
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = gm_l0;
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t9) + 33));
            uint8_t t11 = (uint8_t)!t10;
            if (!t11) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t12;
            GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
            uint8_t t13 = gm_f_is_gcc_epb17a6(&(*(gm_th2lqbo77pvsc *)((uint8_t *)a1)));
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = (void *)((uint8_t *)&F.l2);
            void * t15 = (void *)((uint8_t *)gm_cfa8lmn3344);
            uint64_t t16 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(((uint8_t *)t15 + (uintptr_t)((uint64_t)0ULL) * 16)));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(t16));
            gm_b0_1 t18 = gm_f_extend_vogsd72((void *)NULL, cx, NULL, t14, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        uint32_t t19 = gm_f_gcc_major_34i0icj(&(*(gm_th2lqbo77pvsc *)((uint8_t *)a1)));
        uint8_t t20 = (t19 >= ((uint32_t)15ULL));
        if (t20) {
            void * t21 = (void *)((uint8_t *)&F.l2);
            gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)gm_c7ao5v6vdtt));
            gm_b0_1 t23 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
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
inline __attribute__((aligned(4))) void gm_f_gcc_flags_2b8pv2r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_gcc_flags_2b8pv2r F;
    void * gm_l0; /* opts */
    gm_th2lqbo77pvsc gm_l1; /* version */
    GM_STACK_CHECK(&F, 164u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t4;
        gm_f_list_epvducg_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t4;
    }
    {
        {
            void * t5 = gm_l0;
            gm_t9qkh0rsooc8d t6 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t5) + 4));
            uint8_t t7 = GM_LD(uint8_t, (((uint8_t *)&t6) + 0));
            uint8_t t8 = (uint8_t)((t7 == ((uint8_t)0ULL)));
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = gm_l0;
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t9) + 33));
            uint8_t t11 = (uint8_t)!t10;
            if (!t11) {
                goto gm_lb2;
            }
            gm_t9qkh0rsooc8d t12;
            GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)0ULL));
            uint8_t t13 = gm_f_is_gcc_epb17a6(&(*(gm_th2lqbo77pvsc *)((uint8_t *)a1)));
            if (!t13) {
                goto gm_lb2;
            }
            void * t14 = (void *)((uint8_t *)&F.l2);
            void * t15 = (void *)((uint8_t *)gm_cfa8lmn3344);
            uint64_t t16 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t17;
            GM_ST(void *, (uint8_t *)&t17, (void *)(((uint8_t *)t15 + (uintptr_t)((uint64_t)0ULL) * 16)));
            GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(t16));
            gm_b0_1 t18 = gm_f_extend_vogsd72_sso7d0d((void *)NULL, cx, NULL, t14, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        uint32_t t19 = gm_f_gcc_major_34i0icj(&(*(gm_th2lqbo77pvsc *)((uint8_t *)a1)));
        uint8_t t20 = (t19 >= ((uint32_t)15ULL));
        if (t20) {
            void * t21 = (void *)((uint8_t *)&F.l2);
            gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)gm_c7ao5v6vdtt));
            gm_b0_1 t23 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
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
__attribute__((aligned(4))) void gm_f_generate_program_9mr9pv8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint8_t a3, const void * a4) {
    struct gm_fr_generate_program_9mr9pv8 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* roots_in */
    gm_b16_8 gm_l2; /* entries */
    uint8_t gm_l3; /* select */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* f */
    uint8_t gm_l11; /* <tmp> */
    gm_tl3h15bqrjfga gm_l12; /* copts */
    gm_b16_8 gm_l14; /* rt */
    gm_b16_8 gm_l15; /* rt_h */
    gm_b16_8 gm_l16; /* rt_c */
    gm_t08olq97rscn3 gm_l17; /* u */
    gm_t08olq97rscn3 gm_l19; /* u */
    GM_STACK_CHECK(&F, 4043u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&F.l4, a4, sizeof F.l4);
    uint8_t gm_l20;
    gm_th6ndr6oc82uc gm_l21;
    gm_b16_8 gm_l22;
    gm_th2lqbo77pvsc gm_l23;
    gm_tijcoq1e20edi gm_l24;
    gm_t5uv522f0p612 gm_l25;
    gm_th2lqbo77pvsc gm_l26;
    gm_tqgtd5gtgj65s gm_l27;
    {
        gm_trqfvmjtt4sij t18;
        gm_f_list_go2qg0b((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t18;
    }
    void * t19 = (void *)((uint8_t *)&F.l5);
    gm_b16_8 t20 = gm_l1;
    gm_b0_1 t21 = gm_f_extend_7hs67uj((void *)NULL, cx, NULL, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t22 = gm_l0;
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t22) + 1032));
    gm_l6 = t23;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t24 = gm_l7;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                void * t27 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t29 = gm_l7;
                {
                    {
                        uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t27) + (uintptr_t)t29 * 4));
                        gm_l8 = t30;
                        uint32_t t31 = gm_l8;
                        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                        uint8_t t33 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t32) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t32))) + i * 4, ((uint8_t *)&t31))) { t33 = 1; break; }
                        uint8_t t34 = (uint8_t)(!t33);
                        if (t34) {
                            void * t35 = (void *)((uint8_t *)&F.l5);
                            uint32_t t36 = gm_l8;
                            gm_b0_1 t37 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t35, t36);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 119, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t38 = gm_l7;
            uint64_t t39 = (uint64_t)((uint64_t)t38 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t39;
        }
    }
gm_lb1:;
    void * t40 = gm_l0;
    gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
    uint8_t t43 = gm_f_prepare_codegen_4hnlio1((void *)NULL, cx, NULL, t40, t42);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t44 = (uint8_t)!t43;
    if (t44) {
        memset(&(*(gm_th6ndr6oc82uc *)gm_out), 0, sizeof (*(gm_th6ndr6oc82uc *)gm_out));
        goto gm_fdone;
    }
    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 57));
    if (t45) {
        void * t46 = gm_l0;
        gm_b16_8 t47 = gm_l2;
        uint8_t t48 = gm_l3;
        gm_t4f862nh4dv5t t49 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)&F.l4));
        gm_f_generate_native_j6fs29m((void *)&(*(gm_th6ndr6oc82uc *)gm_out), (void *)NULL, cx, NULL, t46, t47, t48, &t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        {
            uint8_t t50 = gm_l3;
            if (t50) {
                gm_l20 = ((uint8_t)1);
            } else {
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t52 = (t51 > ((uint64_t)0ULL));
                gm_l20 = t52;
            }
            uint8_t t53 = gm_l20;
            if (!t53) {
                goto gm_lb7;
            }
            void * t54 = (void *)((uint8_t *)&F.l4);
            uint8_t t55 = gm_f_prefers_native_9jfqaf6((void *)NULL, cx, NULL, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t55) {
                goto gm_lb7;
            }
            {
                {
                    {
                        void * t56 = gm_l0;
                        gm_b16_8 t57 = gm_l2;
                        uint8_t t58 = gm_l3;
                        gm_t4f862nh4dv5t t59 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)&F.l4));
                        gm_f_generate_native_j6fs29m((void *)&gm_l21, (void *)NULL, cx, NULL, t56, t57, t58, &t59);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t60 = (uint8_t)((((uint8_t *)&gm_l21))[296] != 0);
                    if (!t60) {
                        goto gm_lb9;
                    }
                    {
                        memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l21), 296);
                    }
                    {
                        gm_t398cm1e0nfsj t61 = GM_LD(gm_t398cm1e0nfsj, ((uint8_t *)&F.l9));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out) + 297, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out) + 298, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out) + 300, 0);
                        GM_ST(gm_t398cm1e0nfsj, ((uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out)), t61);
                        ((uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out))[296] = 1;
                        goto gm_fdone;
                    }
                }
gm_lb9:;
            }
gm_lb8:;
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        void * t62 = gm_l0;
        gm_taes8ijeapj5t t63;
        gm_f_prog_dsf83jn((void *)&t63, (void *)NULL, cx, NULL, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t63;
    }
    {
        {
            uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 4) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)0ULL));
            if (!t65) {
                goto gm_lb11;
            }
            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgsmfcq937e));
            GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 1), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 2), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 3), t66);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l12 + 8), t67);
            goto gm_lb10;
        }
gm_lb11:;
        {
            uint8_t t68 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 4) + 0));
            uint8_t t69 = (uint8_t)(t68 == ((uint8_t)1ULL));
            if (!t69) {
                goto gm_lb12;
            }
            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
            gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgsmfcq937e));
            GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 1), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 2), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 3), t70);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l12 + 8), t71);
            goto gm_lb10;
        }
gm_lb12:;
        {
            uint8_t t72 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 4) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)2ULL));
            if (!t73) {
                goto gm_lb13;
            }
            uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
            gm_l11 = t74;
            uint8_t t75 = gm_l11;
            gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgsmfcq937e));
            GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 1), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 2), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 3), t75);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l12 + 8), t76);
            goto gm_lb10;
        }
gm_lb13:;
        {
            uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 4) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)3ULL));
            if (!t78) {
                goto gm_lb14;
            }
            uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
            gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgsmfcq937e));
            GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 0), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 1), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 2), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 3), t79);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l12 + 8), t80);
            goto gm_lb10;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 127, 14);
    }
gm_lb10:;
    {
        memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l12), 24);
    }
    {
        {
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
            if (!t81) {
                goto gm_lb16;
            }
            {
                gm_b16_8 t82 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l10) + 80) + 24));
                gm_b16_8 t83;
                GM_ST(void *, (uint8_t *)&t83, (void *)(gm_scq91tgm9lph4));
                GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(5));
                gm_b16_8 t84;
                GM_ST(void *, (uint8_t *)&t84, (void *)(gm_sn3ltks10rrv7));
                GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(7));
                gm_t6j6smj7qoctu t85;
                GM_ST(gm_b16_8, ((uint8_t *)&t85 + 0), t83);
                GM_ST(gm_b16_8, ((uint8_t *)&t85 + 16), t84);
                uint8_t t86 = 0;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t85) + 0, ((uint8_t *)&t82))) t86 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t85) + 16, ((uint8_t *)&t82))) t86 = 1;
                uint8_t t87 = (uint8_t)(t86);
                if (!t87) {
                    goto gm_lb16;
                }
            }
            {
                gm_b16_8 t88;
                GM_ST(void *, (uint8_t *)&t88, (void *)(gm_sg5khilhaakst));
                GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(15));
                gm_f_runtime_text_37culso((void *)&gm_l23, (void *)NULL, cx, NULL, t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t89 = (uint8_t)((((uint8_t *)&gm_l23))[16] != 0);
            if (t89) {
                gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l23));
                gm_l22 = t90;
            } else {
                memset(&(*(gm_th6ndr6oc82uc *)gm_out), 0, sizeof (*(gm_th6ndr6oc82uc *)gm_out));
                goto gm_fdone;
            }
            gm_b16_8 t91 = gm_l22;
            GM_ST(gm_b16_8, (((uint8_t *)&gm_l12) + 8), t91);
            goto gm_lb15;
        }
gm_lb16:;
    }
gm_lb15:;
    uint8_t t92 = gm_l3;
    if (t92) {
        void * t93 = (void *)((uint8_t *)&F.l10);
        gm_b16_8 t94 = gm_l2;
        gm_tl3h15bqrjfga t95 = GM_LD(gm_tl3h15bqrjfga, ((uint8_t *)&gm_l12));
        gm_f_generate_tests_462i0us((void *)&F.l13, (void *)NULL, cx, NULL, t93, t94, &t95);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint8_t t97 = ((t96 == ((uint64_t)0ULL)));
        if (t97) {
            void * t98 = (void *)((uint8_t *)&F.l10);
            gm_tl3h15bqrjfga t99 = GM_LD(gm_tl3h15bqrjfga, ((uint8_t *)&gm_l12));
            gm_f_generate_object_rgfvem4((void *)&gm_l24, (void *)NULL, cx, NULL, t98, &t99);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t100 = (void *)((uint8_t *)&F.l10);
            void * t101 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t102)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t102, gm_srcqr4ch56kv6bv, 137, 151);
            uint32_t t103 = GM_LD(uint32_t, (((uint8_t *)t101) + (uintptr_t)((uint64_t)0ULL) * 4));
            gm_tl3h15bqrjfga t104 = GM_LD(gm_tl3h15bqrjfga, ((uint8_t *)&gm_l12));
            gm_f_generate_6no5tn1((void *)&gm_l24, (void *)NULL, cx, NULL, t100, t103, &t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l24), 232);
    }
    gm_b16_8 t105 = gm_f_std_root_rbsgjs4((void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t106 = gm_f_runtime_dir_mkno2mn((void *)NULL, cx, NULL, t105);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t106;
    {
        gm_b16_8 t107 = gm_l14;
        gm_b16_8 t108;
        GM_ST(void *, (uint8_t *)&t108, (void *)(gm_s55g9qp4arkn7));
        GM_ST(uintptr_t, (uint8_t *)&t108 + 8, (uintptr_t)(7));
        gm_b16_8 t109 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t107, t108);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_read_all_r9rh9qd((void *)&gm_l25, (void *)NULL, cx, NULL, t109);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t110 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
    if (t110) {
        gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l25) + 8));
        gm_l15 = t111;
    } else {
        gm_b16_8 t112 = gm_l14;
        if (gm_pf454qfrpt6r(cx, gm_sg87p4r5apham, 35, gm_srcqr4ch56kv6bv, 140, 9)) {
            goto gm_lad;
        }
        if ((GM_LD(uintptr_t, ((uint8_t *)&t112) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t112)), GM_LD(uintptr_t, ((uint8_t *)&t112) + 8), gm_srcqr4ch56kv6bv, 140, 9))) {
            goto gm_lad;
        }
        if (gm_pf454qfrpt6r(cx, gm_s06m3met1mb9v, 2, gm_srcqr4ch56kv6bv, 140, 9)) {
            goto gm_lad;
        }
        memset(&(*(gm_th6ndr6oc82uc *)gm_out), 0, sizeof (*(gm_th6ndr6oc82uc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_b16_8 t113 = gm_l14;
        gm_f_read_runtime_c_859ndrj((void *)&gm_l26, (void *)NULL, cx, NULL, t113);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t114 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
    if (t114) {
        gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l26));
        gm_l16 = t115;
    } else {
        memset(&(*(gm_th6ndr6oc82uc *)gm_out), 0, sizeof (*(gm_th6ndr6oc82uc *)gm_out));
        goto gm_fdone;
    }
    uint8_t t116 = (uint8_t)!((((uint8_t *)&F.l13))[0] != 0);
    if (t116) {
        memmove(((uint8_t *)&F.l18), (((uint8_t *)&F.l13) + 8), 224);
    } else {
        {
            memmove(((uint8_t *)&gm_l17), (((uint8_t *)&F.l13) + 8), 32);
        }
        {
            void * t117 = gm_l0;
            gm_b0_1 t118 = gm_f_report_unsupported_9rg6nq1((void *)NULL, cx, NULL, t117, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l17)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memset(&(*(gm_th6ndr6oc82uc *)gm_out), 0, sizeof (*(gm_th6ndr6oc82uc *)gm_out));
            goto gm_fdone;
        }
    }
    {
        void * t119 = (void *)((uint8_t *)&F.l10);
        gm_b16_8 t120 = gm_l15;
        gm_b16_8 t121 = gm_l16;
        gm_t6j6smj7qoctu t122;
        GM_ST(gm_b16_8, ((uint8_t *)&t122 + 0), t120);
        GM_ST(gm_b16_8, ((uint8_t *)&t122 + 16), t121);
        gm_b16_8 t123 = gm_f_format_m4l4oc4((void *)NULL, cx, NULL, &t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
        gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
        gm_f_check_export_names_mirc4me((void *)&gm_l27, (void *)NULL, cx, NULL, t119, t124, t125);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t126 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
    if (t126) {
    } else {
        {
            memmove(((uint8_t *)&gm_l19), (((uint8_t *)&gm_l27) + 8), 32);
        }
        {
            void * t127 = gm_l0;
            gm_b0_1 t128 = gm_f_report_unsupported_9rg6nq1((void *)NULL, cx, NULL, t127, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l19)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memset(&(*(gm_th6ndr6oc82uc *)gm_out), 0, sizeof (*(gm_th6ndr6oc82uc *)gm_out));
            goto gm_fdone;
        }
    }
    {
        gm_th2lqbo77pvsc t129;
        memset(&t129, 0, sizeof t129);
        gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)gm_caaestmq2sn));
        gm_b16_8 t131 = gm_l15;
        gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&t131));
        gm_b16_8 t133 = gm_l16;
        gm_tn6d9a50e0n3p t134 = GM_LD(gm_tn6d9a50e0n3p, ((uint8_t *)&F.l18));
        gm_t398cm1e0nfsj t135;
        GM_ST(gm_tn6d9a50e0n3p, ((uint8_t *)&t135 + 0), t134);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t135 + 224), t129);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 248), t130);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 264), t132);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 280), t133);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out) + 297, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out) + 298, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out) + 300, 0);
        GM_ST(gm_t398cm1e0nfsj, ((uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out)), t135);
        ((uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out))[296] = 1;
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
__attribute__((aligned(4))) void gm_f_generate_program_9mr9pv8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2, uint8_t a3, const void * a4) {
    struct gm_fr_generate_program_9mr9pv8 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* roots_in */
    gm_b16_8 gm_l2; /* entries */
    uint8_t gm_l3; /* select */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint32_t gm_l8; /* f */
    uint8_t gm_l11; /* <tmp> */
    gm_tl3h15bqrjfga gm_l12; /* copts */
    gm_b16_8 gm_l14; /* rt */
    gm_b16_8 gm_l15; /* rt_h */
    gm_b16_8 gm_l16; /* rt_c */
    gm_t08olq97rscn3 gm_l17; /* u */
    gm_t08olq97rscn3 gm_l19; /* u */
    GM_STACK_CHECK(&F, 4043u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    memcpy(&F.l4, a4, sizeof F.l4);
    uint8_t gm_l20;
    gm_th6ndr6oc82uc gm_l21;
    gm_b16_8 gm_l22;
    gm_th2lqbo77pvsc gm_l23;
    gm_tijcoq1e20edi gm_l24;
    gm_t5uv522f0p612 gm_l25;
    gm_th2lqbo77pvsc gm_l26;
    gm_tqgtd5gtgj65s gm_l27;
    {
        gm_trqfvmjtt4sij t18;
        gm_f_list_go2qg0b_sso7d0d((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t18;
    }
    void * t19 = (void *)((uint8_t *)&F.l5);
    gm_b16_8 t20 = gm_l1;
    gm_b0_1 t21 = gm_f_extend_7hs67uj_sso7d0d((void *)NULL, cx, NULL, t19, t20);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t22 = gm_l0;
    gm_b16_8 t23 = GM_LD(gm_b16_8, (((uint8_t *)t22) + 1032));
    gm_l6 = t23;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t24 = gm_l7;
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t26 = (t24 < t25);
            if (!t26) {
                goto gm_lb1;
            }
            {
                void * t27 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t29 = gm_l7;
                {
                    {
                        uint32_t t30 = GM_LD(uint32_t, (((uint8_t *)t27) + (uintptr_t)t29 * 4));
                        gm_l8 = t30;
                        uint32_t t31 = gm_l8;
                        gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                        uint8_t t33 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t32) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t32))) + i * 4, ((uint8_t *)&t31))) { t33 = 1; break; }
                        uint8_t t34 = (uint8_t)(!t33);
                        if (t34) {
                            void * t35 = (void *)((uint8_t *)&F.l5);
                            uint32_t t36 = gm_l8;
                            gm_b0_1 t37 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t35, t36);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 119, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t38 = gm_l7;
            uint64_t t39 = (uint64_t)((uint64_t)t38 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t39;
        }
    }
gm_lb1:;
    void * t40 = gm_l0;
    gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
    gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
    uint8_t t43 = gm_f_prepare_codegen_4hnlio1_sso7d0d((void *)NULL, cx, NULL, t40, t42);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t44 = (uint8_t)!t43;
    if (t44) {
        memset(&(*(gm_th6ndr6oc82uc *)gm_out), 0, sizeof (*(gm_th6ndr6oc82uc *)gm_out));
        goto gm_fdone;
    }
    uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 57));
    if (t45) {
        void * t46 = gm_l0;
        gm_b16_8 t47 = gm_l2;
        uint8_t t48 = gm_l3;
        gm_t4f862nh4dv5t t49 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)&F.l4));
        gm_f_generate_native_j6fs29m_sso7d0d((void *)&(*(gm_th6ndr6oc82uc *)gm_out), (void *)NULL, cx, NULL, t46, t47, t48, &t49);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    {
        {
            uint8_t t50 = gm_l3;
            if (t50) {
                gm_l20 = ((uint8_t)1);
            } else {
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t52 = (t51 > ((uint64_t)0ULL));
                gm_l20 = t52;
            }
            uint8_t t53 = gm_l20;
            if (!t53) {
                goto gm_lb7;
            }
            void * t54 = (void *)((uint8_t *)&F.l4);
            uint8_t t55 = gm_f_prefers_native_9jfqaf6((void *)NULL, cx, NULL, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (!t55) {
                goto gm_lb7;
            }
            {
                {
                    {
                        void * t56 = gm_l0;
                        gm_b16_8 t57 = gm_l2;
                        uint8_t t58 = gm_l3;
                        gm_t4f862nh4dv5t t59 = GM_LD(gm_t4f862nh4dv5t, ((uint8_t *)&F.l4));
                        gm_f_generate_native_j6fs29m_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t56, t57, t58, &t59);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t60 = (uint8_t)((((uint8_t *)&gm_l21))[296] != 0);
                    if (!t60) {
                        goto gm_lb9;
                    }
                    {
                        memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l21), 296);
                    }
                    {
                        gm_t398cm1e0nfsj t61 = GM_LD(gm_t398cm1e0nfsj, ((uint8_t *)&F.l9));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out) + 297, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out) + 298, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out) + 300, 0);
                        GM_ST(gm_t398cm1e0nfsj, ((uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out)), t61);
                        ((uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out))[296] = 1;
                        goto gm_fdone;
                    }
                }
gm_lb9:;
            }
gm_lb8:;
            goto gm_lb6;
        }
gm_lb7:;
    }
gm_lb6:;
    {
        void * t62 = gm_l0;
        gm_taes8ijeapj5t t63;
        gm_f_prog_dsf83jn_sso7d0d((void *)&t63, (void *)NULL, cx, NULL, t62);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l10 = t63;
    }
    {
        {
            uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 4) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)0ULL));
            if (!t65) {
                goto gm_lb11;
            }
            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
            gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgsmfcq937e));
            GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 1), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 2), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 3), t66);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l12 + 8), t67);
            goto gm_lb10;
        }
gm_lb11:;
        {
            uint8_t t68 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 4) + 0));
            uint8_t t69 = (uint8_t)(t68 == ((uint8_t)1ULL));
            if (!t69) {
                goto gm_lb12;
            }
            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
            gm_b16_8 t71 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgsmfcq937e));
            GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 1), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 2), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 3), t70);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l12 + 8), t71);
            goto gm_lb10;
        }
gm_lb12:;
        {
            uint8_t t72 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 4) + 0));
            uint8_t t73 = (uint8_t)(t72 == ((uint8_t)2ULL));
            if (!t73) {
                goto gm_lb13;
            }
            uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
            gm_l11 = t74;
            uint8_t t75 = gm_l11;
            gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgsmfcq937e));
            GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 1), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 2), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 3), t75);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l12 + 8), t76);
            goto gm_lb10;
        }
gm_lb13:;
        {
            uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)&F.l4) + 4) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)3ULL));
            if (!t78) {
                goto gm_lb14;
            }
            uint8_t t79 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
            gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)gm_cgsmfcq937e));
            GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 0), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 1), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 2), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&gm_l12 + 3), t79);
            GM_ST(gm_b16_8, ((uint8_t *)&gm_l12 + 8), t80);
            goto gm_lb10;
        }
gm_lb14:;
        gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 127, 14);
    }
gm_lb10:;
    {
        memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l12), 24);
    }
    {
        {
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 33));
            if (!t81) {
                goto gm_lb16;
            }
            {
                gm_b16_8 t82 = GM_LD(gm_b16_8, ((((uint8_t *)&F.l10) + 80) + 24));
                gm_b16_8 t83;
                GM_ST(void *, (uint8_t *)&t83, (void *)(gm_scq91tgm9lph4));
                GM_ST(uintptr_t, (uint8_t *)&t83 + 8, (uintptr_t)(5));
                gm_b16_8 t84;
                GM_ST(void *, (uint8_t *)&t84, (void *)(gm_sn3ltks10rrv7));
                GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(7));
                gm_t6j6smj7qoctu t85;
                GM_ST(gm_b16_8, ((uint8_t *)&t85 + 0), t83);
                GM_ST(gm_b16_8, ((uint8_t *)&t85 + 16), t84);
                uint8_t t86 = 0;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t85) + 0, ((uint8_t *)&t82))) t86 = 1;
                if (gm_eq0iqiubfm7e(((uint8_t *)&t85) + 16, ((uint8_t *)&t82))) t86 = 1;
                uint8_t t87 = (uint8_t)(t86);
                if (!t87) {
                    goto gm_lb16;
                }
            }
            {
                gm_b16_8 t88;
                GM_ST(void *, (uint8_t *)&t88, (void *)(gm_sg5khilhaakst));
                GM_ST(uintptr_t, (uint8_t *)&t88 + 8, (uintptr_t)(15));
                gm_f_runtime_text_37culso_sso7d0d((void *)&gm_l23, (void *)NULL, cx, NULL, t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t89 = (uint8_t)((((uint8_t *)&gm_l23))[16] != 0);
            if (t89) {
                gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l23));
                gm_l22 = t90;
            } else {
                memset(&(*(gm_th6ndr6oc82uc *)gm_out), 0, sizeof (*(gm_th6ndr6oc82uc *)gm_out));
                goto gm_fdone;
            }
            gm_b16_8 t91 = gm_l22;
            GM_ST(gm_b16_8, (((uint8_t *)&gm_l12) + 8), t91);
            goto gm_lb15;
        }
gm_lb16:;
    }
gm_lb15:;
    uint8_t t92 = gm_l3;
    if (t92) {
        void * t93 = (void *)((uint8_t *)&F.l10);
        gm_b16_8 t94 = gm_l2;
        gm_tl3h15bqrjfga t95 = GM_LD(gm_tl3h15bqrjfga, ((uint8_t *)&gm_l12));
        gm_f_generate_tests_462i0us_sso7d0d((void *)&F.l13, (void *)NULL, cx, NULL, t93, t94, &t95);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    } else {
        uint64_t t96 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint8_t t97 = ((t96 == ((uint64_t)0ULL)));
        if (t97) {
            void * t98 = (void *)((uint8_t *)&F.l10);
            gm_tl3h15bqrjfga t99 = GM_LD(gm_tl3h15bqrjfga, ((uint8_t *)&gm_l12));
            gm_f_generate_object_rgfvem4_sso7d0d((void *)&gm_l24, (void *)NULL, cx, NULL, t98, &t99);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        } else {
            void * t100 = (void *)((uint8_t *)&F.l10);
            void * t101 = GM_LD(void *, ((uint8_t *)&gm_l2));
            uint64_t t102 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t102)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t102, gm_srcqr4ch56kv6bv, 137, 151);
            uint32_t t103 = GM_LD(uint32_t, (((uint8_t *)t101) + (uintptr_t)((uint64_t)0ULL) * 4));
            gm_tl3h15bqrjfga t104 = GM_LD(gm_tl3h15bqrjfga, ((uint8_t *)&gm_l12));
            gm_f_generate_6no5tn1_sso7d0d((void *)&gm_l24, (void *)NULL, cx, NULL, t100, t103, &t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        memmove(((uint8_t *)&F.l13), ((uint8_t *)&gm_l24), 232);
    }
    gm_b16_8 t105 = gm_f_std_root_rbsgjs4_sso7d0d((void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t106 = gm_f_runtime_dir_mkno2mn_sso7d0d((void *)NULL, cx, NULL, t105);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l14 = t106;
    {
        gm_b16_8 t107 = gm_l14;
        gm_b16_8 t108;
        GM_ST(void *, (uint8_t *)&t108, (void *)(gm_s55g9qp4arkn7));
        GM_ST(uintptr_t, (uint8_t *)&t108 + 8, (uintptr_t)(7));
        gm_b16_8 t109 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t107, t108);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_read_all_r9rh9qd_sso7d0d((void *)&gm_l25, (void *)NULL, cx, NULL, t109);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t110 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
    if (t110) {
        gm_b16_8 t111 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l25) + 8));
        gm_l15 = t111;
    } else {
        gm_b16_8 t112 = gm_l14;
        if (gm_pf454qfrpt6r(cx, gm_sg87p4r5apham, 35, gm_srcqr4ch56kv6bv, 140, 9)) {
            goto gm_lad;
        }
        if ((GM_LD(uintptr_t, ((uint8_t *)&t112) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t112)), GM_LD(uintptr_t, ((uint8_t *)&t112) + 8), gm_srcqr4ch56kv6bv, 140, 9))) {
            goto gm_lad;
        }
        if (gm_pf454qfrpt6r(cx, gm_s06m3met1mb9v, 2, gm_srcqr4ch56kv6bv, 140, 9)) {
            goto gm_lad;
        }
        memset(&(*(gm_th6ndr6oc82uc *)gm_out), 0, sizeof (*(gm_th6ndr6oc82uc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_b16_8 t113 = gm_l14;
        gm_f_read_runtime_c_859ndrj_sso7d0d((void *)&gm_l26, (void *)NULL, cx, NULL, t113);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t114 = (uint8_t)((((uint8_t *)&gm_l26))[16] != 0);
    if (t114) {
        gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l26));
        gm_l16 = t115;
    } else {
        memset(&(*(gm_th6ndr6oc82uc *)gm_out), 0, sizeof (*(gm_th6ndr6oc82uc *)gm_out));
        goto gm_fdone;
    }
    uint8_t t116 = (uint8_t)!((((uint8_t *)&F.l13))[0] != 0);
    if (t116) {
        memmove(((uint8_t *)&F.l18), (((uint8_t *)&F.l13) + 8), 224);
    } else {
        {
            memmove(((uint8_t *)&gm_l17), (((uint8_t *)&F.l13) + 8), 32);
        }
        {
            void * t117 = gm_l0;
            gm_b0_1 t118 = gm_f_report_unsupported_9rg6nq1_sso7d0d((void *)NULL, cx, NULL, t117, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l17)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memset(&(*(gm_th6ndr6oc82uc *)gm_out), 0, sizeof (*(gm_th6ndr6oc82uc *)gm_out));
            goto gm_fdone;
        }
    }
    {
        void * t119 = (void *)((uint8_t *)&F.l10);
        gm_b16_8 t120 = gm_l15;
        gm_b16_8 t121 = gm_l16;
        gm_t6j6smj7qoctu t122;
        GM_ST(gm_b16_8, ((uint8_t *)&t122 + 0), t120);
        GM_ST(gm_b16_8, ((uint8_t *)&t122 + 16), t121);
        gm_b16_8 t123 = gm_f_format_m4l4oc4_sso7d0d((void *)NULL, cx, NULL, &t122);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
        gm_b16_8 t125 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
        gm_f_check_export_names_mirc4me_sso7d0d((void *)&gm_l27, (void *)NULL, cx, NULL, t119, t124, t125);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t126 = (uint8_t)!((((uint8_t *)&gm_l27))[0] != 0);
    if (t126) {
    } else {
        {
            memmove(((uint8_t *)&gm_l19), (((uint8_t *)&gm_l27) + 8), 32);
        }
        {
            void * t127 = gm_l0;
            gm_b0_1 t128 = gm_f_report_unsupported_9rg6nq1_sso7d0d((void *)NULL, cx, NULL, t127, &(*(gm_t08olq97rscn3 *)((uint8_t *)&gm_l19)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memset(&(*(gm_th6ndr6oc82uc *)gm_out), 0, sizeof (*(gm_th6ndr6oc82uc *)gm_out));
            goto gm_fdone;
        }
    }
    {
        gm_th2lqbo77pvsc t129;
        memset(&t129, 0, sizeof t129);
        gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)gm_caaestmq2sn));
        gm_b16_8 t131 = gm_l15;
        gm_b16_8 t132 = GM_LD(gm_b16_8, ((uint8_t *)&t131));
        gm_b16_8 t133 = gm_l16;
        gm_tn6d9a50e0n3p t134 = GM_LD(gm_tn6d9a50e0n3p, ((uint8_t *)&F.l18));
        gm_t398cm1e0nfsj t135;
        GM_ST(gm_tn6d9a50e0n3p, ((uint8_t *)&t135 + 0), t134);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t135 + 224), t129);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 248), t130);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 264), t132);
        GM_ST(gm_b16_8, ((uint8_t *)&t135 + 280), t133);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out) + 297, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out) + 298, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out) + 300, 0);
        GM_ST(gm_t398cm1e0nfsj, ((uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out)), t135);
        ((uint8_t *)&(*(gm_th6ndr6oc82uc *)gm_out))[296] = 1;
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
extern __attribute__((aligned(4))) uint8_t gm_f_has_extension_sdfv93u(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_extension_sdfv93u_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_has_extension_sdfv93u F;
    gm_b16_8 gm_l0; /* p */
    gm_b16_8 gm_l1; /* name */
    uint64_t gm_l2; /* dot */
    GM_STACK_CHECK(&F, 181u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l3;
    gm_tf5srh4mp4b3i gm_l4;
    gm_b16_8 t2 = gm_l0;
    gm_f_file_name_em7v8lv_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (t3) {
        gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        gm_l1 = t4;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t5 = gm_l1;
    gm_b16_8 t6;
    GM_ST(void *, (uint8_t *)&t6, (void *)(gm_sl3q52ep6aa53));
    GM_ST(uintptr_t, (uint8_t *)&t6 + 8, (uintptr_t)(1));
    gm_tf5srh4mp4b3i t7 = gm_f_rfind_ai5s2js(t5, t6);
    gm_l4 = t7;
    uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
    if (t8) {
        uint64_t t9 = GM_LD(uint64_t, ((uint8_t *)&gm_l4));
        gm_l2 = t9;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    uint64_t t10 = gm_l2;
    uint8_t t11 = (t10 > ((uint64_t)0ULL));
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
inline __attribute__((aligned(4))) void gm_f_lto_link_flags_0rmh9d3(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_lto_link_flags_0rmh9d3 F;
    gm_b16_8 gm_l1; /* dir */
    GM_STACK_CHECK(&F, 273u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l2;
    {
        gm_trqfvmjtt4sij t4;
        gm_f_list_epvducg((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l0 = t4;
    }
    void * t5 = (void *)((uint8_t *)&F.l0);
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)gm_c302jkvduvb));
    gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = (void *)((uint8_t *)&F.l0);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(gm_s2bp4nvcgkqlc));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(12));
    gm_b0_1 t10 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            gm_f_cache_dir_81h90qu((void *)&gm_l2, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
            if (!t11) {
                goto gm_lb2;
            }
            gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
            gm_l1 = t12;
            void * t13 = (void *)((uint8_t *)&F.l0);
            gm_b16_8 t14 = gm_l1;
            gm_b16_8 t15;
            GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sngj7pcs9ksq7));
            GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(7));
            gm_b16_8 t16 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t14, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t17;
            GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t16);
            gm_b16_8 t18 = gm_f_format_hcgsrs3((void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
            gm_b0_1 t20 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t13, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t21 = (void *)((uint8_t *)&F.l0);
            gm_b16_8 t22;
            GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sagpv7fgcnm3e));
            GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(63));
            gm_b0_1 t23 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l0), 40);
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
inline __attribute__((aligned(4))) void gm_f_lto_link_flags_0rmh9d3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_lto_link_flags_0rmh9d3 F;
    gm_b16_8 gm_l1; /* dir */
    GM_STACK_CHECK(&F, 273u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_th2lqbo77pvsc gm_l2;
    {
        gm_trqfvmjtt4sij t4;
        gm_f_list_epvducg_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l0 = t4;
    }
    void * t5 = (void *)((uint8_t *)&F.l0);
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)gm_c302jkvduvb));
    gm_b0_1 t7 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t5, t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t8 = (void *)((uint8_t *)&F.l0);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(gm_s2bp4nvcgkqlc));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(12));
    gm_b0_1 t10 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t8, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        {
            gm_f_cache_dir_81h90qu_sso7d0d((void *)&gm_l2, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t11 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
            if (!t11) {
                goto gm_lb2;
            }
            gm_b16_8 t12 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
            gm_l1 = t12;
            void * t13 = (void *)((uint8_t *)&F.l0);
            gm_b16_8 t14 = gm_l1;
            gm_b16_8 t15;
            GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sngj7pcs9ksq7));
            GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(7));
            gm_b16_8 t16 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t14, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t17;
            GM_ST(gm_b16_8, ((uint8_t *)&t17 + 0), t16);
            gm_b16_8 t18 = gm_f_format_hcgsrs3_sso7d0d((void *)NULL, cx, NULL, t17);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&t18));
            gm_b0_1 t20 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t13, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t21 = (void *)((uint8_t *)&F.l0);
            gm_b16_8 t22;
            GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sagpv7fgcnm3e));
            GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(63));
            gm_b0_1 t23 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t21, t22);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l0), 40);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_opt_level_gnm5dcm(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_opt_level_gnm5dcm F;
    void * gm_l0; /* opts */
    GM_STACK_CHECK_SHALLOW(&F, 193u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l1;
    gm_b16_8 gm_l2;
    void * t9 = gm_l0;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 4) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            void * t12 = gm_l0;
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t12) + 33));
            if (t13) {
                gm_b16_8 t14;
                GM_ST(void *, (uint8_t *)&t14, (void *)(gm_s3vboaodpmi9a));
                GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(3));
                gm_l2 = t14;
            } else {
                gm_b16_8 t15;
                GM_ST(void *, (uint8_t *)&t15, (void *)(gm_shgi3g6gdv99o));
                GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(3));
                gm_l2 = t15;
            }
            gm_b16_8 t16 = gm_l2;
            gm_l1 = t16;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t9) + 4) + 0));
                    uint8_t t18 = (uint8_t)(t17 == ((uint8_t)1ULL));
                    if (!t18) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t9) + 4) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)2ULL));
                    if (!t20) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                goto gm_lb3;
            }
gm_lb4:;
            gm_b16_8 t21;
            GM_ST(void *, (uint8_t *)&t21, (void *)(gm_sr2df1mc0vbea));
            GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(3));
            gm_l1 = t21;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t22 = GM_LD(uint8_t, ((((uint8_t *)t9) + 4) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)3ULL));
            if (!t23) {
                goto gm_lb7;
            }
            gm_b16_8 t24;
            GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sv6aum92v93la));
            GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(3));
            gm_l1 = t24;
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 198, 52);
    }
gm_lb1:;
    gm_b16_8 t25 = gm_l1;
    F.ret = t25;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_pid_token_c444nkv(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_pid_token_c444nkv F;
    gm_tpvg3mjn3dp06 gm_l0; /* r */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memset(((uint8_t *)&gm_l0), 0, 4);
    void * t2 = (void *)((uint8_t *)&gm_l0);
    uint64_t t3 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(((uint8_t *)t2 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(t3));
    gm_node *pn5 = gm_find(cx, 1087599154);
    if (!pn5) gm_trap("no handler installed for effect `Rand`", gm_srcqr4ch56kv6bv, 511, 5);
    gm_b0_1 t6;
    t6 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))pn5->clauses[0])(pn5->env, pn5->hctx, pn5, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = (void *)((uint8_t *)&gm_l0);
    uint64_t t8 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t7 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
    gm_b16_8 t11 = gm_f_hex_euih242((void *)NULL, cx, NULL, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_pid_token_c444nkv_sso7d0d(void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_pid_token_c444nkv F;
    gm_tpvg3mjn3dp06 gm_l0; /* r */
    GM_STACK_CHECK(&F, 132u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memset(((uint8_t *)&gm_l0), 0, 4);
    void * t2 = (void *)((uint8_t *)&gm_l0);
    uint64_t t3 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t4;
    GM_ST(void *, (uint8_t *)&t4, (void *)(((uint8_t *)t2 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(t3));
    gm_node *pn5 = gm_find(cx, 1087599154);
    if (!pn5) gm_trap("no handler installed for effect `Rand`", gm_srcqr4ch56kv6bv, 511, 5);
    gm_b0_1 t6;
    t6 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_b16_8))pn5->clauses[0])(pn5->env, pn5->hctx, pn5, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = (void *)((uint8_t *)&gm_l0);
    uint64_t t8 = ((uintptr_t)((uint64_t)4ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t9;
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t7 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
    gm_b16_8 t11 = gm_f_hex_euih242_sso7d0d((void *)NULL, cx, NULL, t10);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) void gm_f_read_runtime_c_859ndrj(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_read_runtime_c_859ndrj F;
    gm_b16_8 gm_l0; /* rt */
    gm_b16_8 gm_l1; /* raw */
    uint64_t gm_l3; /* pos */
    uint64_t gm_l4; /* nl */
    uint64_t gm_l5; /* end */
    gm_b16_8 gm_l6; /* line */
    gm_b16_8 gm_l7; /* trimmed */
    gm_b16_8 gm_l8; /* name */
    gm_b16_8 gm_l9; /* part */
    GM_STACK_CHECK(&F, 1091u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5uv522f0p612 gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    gm_t5uv522f0p612 gm_l12;
    uint64_t gm_l13;
    {
        gm_b16_8 t9 = gm_l0;
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sr98hl2rjopi2));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(7));
        gm_b16_8 t11 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_read_all_r9rh9qd((void *)&gm_l10, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t12) {
        gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
        gm_l1 = t13;
    } else {
        gm_b16_8 t14 = gm_l0;
        if (gm_pf454qfrpt6r(cx, gm_sg87p4r5apham, 35, gm_srcqr4ch56kv6bv, 159, 9)) {
            goto gm_lad;
        }
        if ((GM_LD(uintptr_t, ((uint8_t *)&t14) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t14)), GM_LD(uintptr_t, ((uint8_t *)&t14) + 8), gm_srcqr4ch56kv6bv, 159, 9))) {
            goto gm_lad;
        }
        if (gm_pf454qfrpt6r(cx, gm_s06m3met1mb9v, 2, gm_srcqr4ch56kv6bv, 159, 9)) {
            goto gm_lad;
        }
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_uvfu1k1((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t15;
    }
    void * t16 = (void *)((uint8_t *)&F.l2);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_b0_1 t18 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l3;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t24 = gm_l3;
                uint64_t t25 = ((uintptr_t)t23) - (uintptr_t)t24;
                gm_b16_8 t26;
                GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t22 + (uintptr_t)t24 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
                gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
                gm_b16_8 t28;
                GM_ST(void *, (uint8_t *)&t28, (void *)(gm_so514oj5nbhcu));
                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(1));
                gm_tf5srh4mp4b3i t29 = gm_f_find_nab29co(t27, t28);
                gm_l11 = t29;
                uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                if (t30) {
                    uint64_t t31 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
                    gm_l4 = t31;
                } else {
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t33 = gm_l3;
                    uint64_t x36 = t32;
                    uint64_t r34 = (uint64_t)(x36 - t33); bool o35 = r34 > x36;
                    if (o35) gm_trap("integer overflow in `-`", gm_srcqr4ch56kv6bv, 166, 46);
                    uint64_t t37 = r34;
                    gm_l4 = t37;
                }
                uint64_t t38 = gm_l3;
                uint64_t t39 = gm_l4;
                uint64_t r40; bool o41 = __builtin_add_overflow(t38, t39, &r40);
                if (o41) gm_trap("integer overflow in `+`", gm_srcqr4ch56kv6bv, 167, 16);
                uint64_t t42 = r40;
                gm_l5 = t42;
                void * t43 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t45 = gm_l3;
                uint64_t t46 = gm_l5;
                uint64_t t47 = (uintptr_t)t45;
                uint64_t t48 = (uintptr_t)t46;
                if (t47 > t48 || t48 > (uintptr_t)t44) gm_trap_slice(t47, t48, t44, gm_srcqr4ch56kv6bv, 168, 17);
                uint64_t t49 = ((uintptr_t)t46) - (uintptr_t)t45;
                gm_b16_8 t50;
                GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t43 + (uintptr_t)t45 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
                gm_l6 = t50;
                gm_b16_8 t51 = gm_l6;
                gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                gm_b16_8 t53 = gm_f_trim_end_6sjv6rg(t52);
                gm_l7 = t53;
                {
                    {
                        gm_b16_8 t54 = gm_l7;
                        gm_b16_8 t55;
                        GM_ST(void *, (uint8_t *)&t55, (void *)(gm_soe86rcb2s0ic));
                        GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(13));
                        uint8_t t56 = gm_f_starts_with_6vvt01e(t54, t55);
                        if (!t56) {
                            goto gm_lb5;
                        }
                        gm_b16_8 t57 = gm_l7;
                        gm_b16_8 t58;
                        GM_ST(void *, (uint8_t *)&t58, (void *)(gm_sb54ui2amic32));
                        GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(1));
                        uint8_t t59 = gm_f_ends_with_biriu5l(t57, t58);
                        if (!t59) {
                            goto gm_lb5;
                        }
                        void * t60 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t x65 = t62;
                        uint64_t r63 = (uint64_t)(x65 - ((uint64_t)1ULL)); bool o64 = r63 > x65;
                        if (o64) gm_trap("integer overflow in `-`", gm_srcqr4ch56kv6bv, 171, 33);
                        uint64_t t66 = r63;
                        uint64_t t67 = (uintptr_t)((uint64_t)10ULL);
                        uint64_t t68 = (uintptr_t)t66;
                        if (t67 > t68 || t68 > (uintptr_t)t61) gm_trap_slice(t67, t68, t61, gm_srcqr4ch56kv6bv, 171, 21);
                        uint64_t t69 = ((uintptr_t)t66) - (uintptr_t)((uint64_t)10ULL);
                        gm_b16_8 t70;
                        GM_ST(void *, (uint8_t *)&t70, (void *)(((uint8_t *)t60 + (uintptr_t)((uint64_t)10ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(t69));
                        gm_l8 = t70;
                        gm_b16_8 t71 = gm_l0;
                        gm_b16_8 t72 = gm_l8;
                        gm_b16_8 t73 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t71, t72);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_read_all_r9rh9qd((void *)&gm_l12, (void *)NULL, cx, NULL, t73);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t74 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                        if (t74) {
                            gm_b16_8 t75 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
                            gm_l9 = t75;
                        } else {
                            gm_b16_8 t76 = gm_l8;
                            gm_b16_8 t77 = gm_l0;
                            if (gm_pf454qfrpt6r(cx, gm_snkd6gvgqkc4j, 35, gm_srcqr4ch56kv6bv, 173, 17)) {
                                goto gm_lad;
                            }
                            if ((GM_LD(uintptr_t, ((uint8_t *)&t76) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t76)), GM_LD(uintptr_t, ((uint8_t *)&t76) + 8), gm_srcqr4ch56kv6bv, 173, 17))) {
                                goto gm_lad;
                            }
                            if (gm_pf454qfrpt6r(cx, gm_sjlm3iqiuuhuo, 6, gm_srcqr4ch56kv6bv, 173, 17)) {
                                goto gm_lad;
                            }
                            if ((GM_LD(uintptr_t, ((uint8_t *)&t77) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t77)), GM_LD(uintptr_t, ((uint8_t *)&t77) + 8), gm_srcqr4ch56kv6bv, 173, 17))) {
                                goto gm_lad;
                            }
                            if (gm_pf454qfrpt6r(cx, gm_s06m3met1mb9v, 2, gm_srcqr4ch56kv6bv, 173, 17)) {
                                goto gm_lad;
                            }
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                        void * t78 = (void *)((uint8_t *)&F.l2);
                        gm_b16_8 t79 = gm_l9;
                        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                        gm_b0_1 t81 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t78, t80);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            {
                                uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint8_t t83 = (t82 > ((uint64_t)0ULL));
                                if (!t83) {
                                    goto gm_lb7;
                                }
                                void * t84 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint64_t x89 = t86;
                                uint64_t r87 = (uint64_t)(x89 - ((uint64_t)1ULL)); bool o88 = r87 > x89;
                                if (o88) gm_trap("integer overflow in `-`", gm_srcqr4ch56kv6bv, 177, 38);
                                uint64_t t90 = r87;
                                if ((uintptr_t)t90 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t90, t85, gm_srcqr4ch56kv6bv, 177, 33);
                                uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)t84) + (uintptr_t)t90 * 1));
                                uint8_t t92 = (!(t91 == ((uint8_t)10ULL)));
                                if (!t92) {
                                    goto gm_lb7;
                                }
                                void * t93 = (void *)((uint8_t *)&F.l2);
                                gm_b0_1 t94 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t93, ((uint8_t)10ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t95 = (void *)((uint8_t *)&F.l2);
                    gm_b16_8 t96 = gm_l6;
                    gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&t96));
                    gm_b0_1 t98 = gm_f_extend_0cs85gs((void *)NULL, cx, NULL, t95, t97);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t99 = gm_l5;
                    uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint8_t t101 = (t99 < t100);
                    if (t101) {
                        void * t102 = (void *)((uint8_t *)&F.l2);
                        gm_b0_1 t103 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t102, ((uint8_t)10ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                }
gm_lb4:;
                uint64_t t104 = gm_l5;
                uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t106 = (t104 < t105);
                if (t106) {
                    uint64_t t107 = gm_l5;
                    uint64_t r108; bool o109 = __builtin_add_overflow(t107, ((uint64_t)1ULL), &r108);
                    if (o109) gm_trap("integer overflow in `+`", gm_srcqr4ch56kv6bv, 182, 35);
                    uint64_t t110 = r108;
                    gm_l13 = t110;
                } else {
                    uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    gm_l13 = t111;
                }
                uint64_t t112 = gm_l13;
                gm_l3 = t112;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&t113));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t114);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
__attribute__((aligned(4))) void gm_f_read_runtime_c_859ndrj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_read_runtime_c_859ndrj F;
    gm_b16_8 gm_l0; /* rt */
    gm_b16_8 gm_l1; /* raw */
    uint64_t gm_l3; /* pos */
    uint64_t gm_l4; /* nl */
    uint64_t gm_l5; /* end */
    gm_b16_8 gm_l6; /* line */
    gm_b16_8 gm_l7; /* trimmed */
    gm_b16_8 gm_l8; /* name */
    gm_b16_8 gm_l9; /* part */
    GM_STACK_CHECK(&F, 1091u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5uv522f0p612 gm_l10;
    gm_tf5srh4mp4b3i gm_l11;
    gm_t5uv522f0p612 gm_l12;
    uint64_t gm_l13;
    {
        gm_b16_8 t9 = gm_l0;
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sr98hl2rjopi2));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(7));
        gm_b16_8 t11 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_read_all_r9rh9qd_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t12 = (uint8_t)!((((uint8_t *)&gm_l10))[0] != 0);
    if (t12) {
        gm_b16_8 t13 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l10) + 8));
        gm_l1 = t13;
    } else {
        gm_b16_8 t14 = gm_l0;
        if (gm_pf454qfrpt6r(cx, gm_sg87p4r5apham, 35, gm_srcqr4ch56kv6bv, 159, 9)) {
            goto gm_lad;
        }
        if ((GM_LD(uintptr_t, ((uint8_t *)&t14) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t14)), GM_LD(uintptr_t, ((uint8_t *)&t14) + 8), gm_srcqr4ch56kv6bv, 159, 9))) {
            goto gm_lad;
        }
        if (gm_pf454qfrpt6r(cx, gm_s06m3met1mb9v, 2, gm_srcqr4ch56kv6bv, 159, 9)) {
            goto gm_lad;
        }
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t15;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t15;
    }
    void * t16 = (void *)((uint8_t *)&F.l2);
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    gm_b0_1 t18 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l3;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t24 = gm_l3;
                uint64_t t25 = ((uintptr_t)t23) - (uintptr_t)t24;
                gm_b16_8 t26;
                GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t22 + (uintptr_t)t24 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
                gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
                gm_b16_8 t28;
                GM_ST(void *, (uint8_t *)&t28, (void *)(gm_so514oj5nbhcu));
                GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(1));
                gm_tf5srh4mp4b3i t29 = gm_f_find_nab29co(t27, t28);
                gm_l11 = t29;
                uint8_t t30 = (uint8_t)((((uint8_t *)&gm_l11))[8] != 0);
                if (t30) {
                    uint64_t t31 = GM_LD(uint64_t, ((uint8_t *)&gm_l11));
                    gm_l4 = t31;
                } else {
                    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint64_t t33 = gm_l3;
                    uint64_t x36 = t32;
                    uint64_t r34 = (uint64_t)(x36 - t33); bool o35 = r34 > x36;
                    if (o35) gm_trap("integer overflow in `-`", gm_srcqr4ch56kv6bv, 166, 46);
                    uint64_t t37 = r34;
                    gm_l4 = t37;
                }
                uint64_t t38 = gm_l3;
                uint64_t t39 = gm_l4;
                uint64_t r40; bool o41 = __builtin_add_overflow(t38, t39, &r40);
                if (o41) gm_trap("integer overflow in `+`", gm_srcqr4ch56kv6bv, 167, 16);
                uint64_t t42 = r40;
                gm_l5 = t42;
                void * t43 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t45 = gm_l3;
                uint64_t t46 = gm_l5;
                uint64_t t47 = (uintptr_t)t45;
                uint64_t t48 = (uintptr_t)t46;
                if (t47 > t48 || t48 > (uintptr_t)t44) gm_trap_slice(t47, t48, t44, gm_srcqr4ch56kv6bv, 168, 17);
                uint64_t t49 = ((uintptr_t)t46) - (uintptr_t)t45;
                gm_b16_8 t50;
                GM_ST(void *, (uint8_t *)&t50, (void *)(((uint8_t *)t43 + (uintptr_t)t45 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t50 + 8, (uintptr_t)(t49));
                gm_l6 = t50;
                gm_b16_8 t51 = gm_l6;
                gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&t51));
                gm_b16_8 t53 = gm_f_trim_end_6sjv6rg(t52);
                gm_l7 = t53;
                {
                    {
                        gm_b16_8 t54 = gm_l7;
                        gm_b16_8 t55;
                        GM_ST(void *, (uint8_t *)&t55, (void *)(gm_soe86rcb2s0ic));
                        GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(13));
                        uint8_t t56 = gm_f_starts_with_6vvt01e(t54, t55);
                        if (!t56) {
                            goto gm_lb5;
                        }
                        gm_b16_8 t57 = gm_l7;
                        gm_b16_8 t58;
                        GM_ST(void *, (uint8_t *)&t58, (void *)(gm_sb54ui2amic32));
                        GM_ST(uintptr_t, (uint8_t *)&t58 + 8, (uintptr_t)(1));
                        uint8_t t59 = gm_f_ends_with_biriu5l(t57, t58);
                        if (!t59) {
                            goto gm_lb5;
                        }
                        void * t60 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t x65 = t62;
                        uint64_t r63 = (uint64_t)(x65 - ((uint64_t)1ULL)); bool o64 = r63 > x65;
                        if (o64) gm_trap("integer overflow in `-`", gm_srcqr4ch56kv6bv, 171, 33);
                        uint64_t t66 = r63;
                        uint64_t t67 = (uintptr_t)((uint64_t)10ULL);
                        uint64_t t68 = (uintptr_t)t66;
                        if (t67 > t68 || t68 > (uintptr_t)t61) gm_trap_slice(t67, t68, t61, gm_srcqr4ch56kv6bv, 171, 21);
                        uint64_t t69 = ((uintptr_t)t66) - (uintptr_t)((uint64_t)10ULL);
                        gm_b16_8 t70;
                        GM_ST(void *, (uint8_t *)&t70, (void *)(((uint8_t *)t60 + (uintptr_t)((uint64_t)10ULL) * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(t69));
                        gm_l8 = t70;
                        gm_b16_8 t71 = gm_l0;
                        gm_b16_8 t72 = gm_l8;
                        gm_b16_8 t73 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t71, t72);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_read_all_r9rh9qd_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t73);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t74 = (uint8_t)!((((uint8_t *)&gm_l12))[0] != 0);
                        if (t74) {
                            gm_b16_8 t75 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l12) + 8));
                            gm_l9 = t75;
                        } else {
                            gm_b16_8 t76 = gm_l8;
                            gm_b16_8 t77 = gm_l0;
                            if (gm_pf454qfrpt6r(cx, gm_snkd6gvgqkc4j, 35, gm_srcqr4ch56kv6bv, 173, 17)) {
                                goto gm_lad;
                            }
                            if ((GM_LD(uintptr_t, ((uint8_t *)&t76) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t76)), GM_LD(uintptr_t, ((uint8_t *)&t76) + 8), gm_srcqr4ch56kv6bv, 173, 17))) {
                                goto gm_lad;
                            }
                            if (gm_pf454qfrpt6r(cx, gm_sjlm3iqiuuhuo, 6, gm_srcqr4ch56kv6bv, 173, 17)) {
                                goto gm_lad;
                            }
                            if ((GM_LD(uintptr_t, ((uint8_t *)&t77) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t77)), GM_LD(uintptr_t, ((uint8_t *)&t77) + 8), gm_srcqr4ch56kv6bv, 173, 17))) {
                                goto gm_lad;
                            }
                            if (gm_pf454qfrpt6r(cx, gm_s06m3met1mb9v, 2, gm_srcqr4ch56kv6bv, 173, 17)) {
                                goto gm_lad;
                            }
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                        void * t78 = (void *)((uint8_t *)&F.l2);
                        gm_b16_8 t79 = gm_l9;
                        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                        gm_b0_1 t81 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t78, t80);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        {
                            {
                                uint64_t t82 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint8_t t83 = (t82 > ((uint64_t)0ULL));
                                if (!t83) {
                                    goto gm_lb7;
                                }
                                void * t84 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint64_t t86 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                uint64_t x89 = t86;
                                uint64_t r87 = (uint64_t)(x89 - ((uint64_t)1ULL)); bool o88 = r87 > x89;
                                if (o88) gm_trap("integer overflow in `-`", gm_srcqr4ch56kv6bv, 177, 38);
                                uint64_t t90 = r87;
                                if ((uintptr_t)t90 >= (uintptr_t)(t85)) gm_trap_index((uintptr_t)t90, t85, gm_srcqr4ch56kv6bv, 177, 33);
                                uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)t84) + (uintptr_t)t90 * 1));
                                uint8_t t92 = (!(t91 == ((uint8_t)10ULL)));
                                if (!t92) {
                                    goto gm_lb7;
                                }
                                void * t93 = (void *)((uint8_t *)&F.l2);
                                gm_b0_1 t94 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t93, ((uint8_t)10ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t95 = (void *)((uint8_t *)&F.l2);
                    gm_b16_8 t96 = gm_l6;
                    gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&t96));
                    gm_b0_1 t98 = gm_f_extend_0cs85gs_sso7d0d((void *)NULL, cx, NULL, t95, t97);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint64_t t99 = gm_l5;
                    uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    uint8_t t101 = (t99 < t100);
                    if (t101) {
                        void * t102 = (void *)((uint8_t *)&F.l2);
                        gm_b0_1 t103 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t102, ((uint8_t)10ULL));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                }
gm_lb4:;
                uint64_t t104 = gm_l5;
                uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint8_t t106 = (t104 < t105);
                if (t106) {
                    uint64_t t107 = gm_l5;
                    uint64_t r108; bool o109 = __builtin_add_overflow(t107, ((uint64_t)1ULL), &r108);
                    if (o109) gm_trap("integer overflow in `+`", gm_srcqr4ch56kv6bv, 182, 35);
                    uint64_t t110 = r108;
                    gm_l13 = t110;
                } else {
                    uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                    gm_l13 = t111;
                }
                uint64_t t112 = gm_l13;
                gm_l3 = t112;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        gm_b16_8 t113 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t114 = GM_LD(gm_b16_8, ((uint8_t *)&t113));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t114);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_unsupported_9rg6nq1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_report_unsupported_9rg6nq1 F;
    void * gm_l0; /* s */
    gm_t08olq97rscn3 gm_l1; /* u */
    void * gm_l2; /* file */
    gm_tcc1rq4n1avb2 gm_l3; /* lc */
    gm_b16_8 gm_l4; /* place */
    GM_STACK_CHECK(&F, 305u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tl874t2atnlh3 t2 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 16));
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t4 = (gm_eqff85ac10o3(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(0));
        gm_l4 = t5;
    } else {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
        void * t10 = gm_f_file_o15fqku(t8, t9);
        gm_l2 = t10;
        void * t11 = gm_l2;
        uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)a1) + 16) + 4));
        gm_tcc1rq4n1avb2 t13 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t11, t12));
        gm_l3 = t13;
        void * t14 = gm_l2;
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)t14));
        uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
        uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
        gm_t5hdnnftkup6m t18;
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 0), t15);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 16), t16);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 20), t17);
        gm_b16_8 t19 = gm_f_format_cv7qh05((void *)NULL, cx, NULL, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_l4 = t20;
    }
    gm_b16_8 t21 = gm_l4;
    gm_l4 = t21;
    gm_b16_8 t22 = gm_l4;
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    if ((GM_LD(uintptr_t, ((uint8_t *)&t22) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t22)), GM_LD(uintptr_t, ((uint8_t *)&t22) + 8), gm_srcqr4ch56kv6bv, 194, 5))) {
        goto gm_lad;
    }
    if (gm_pf454qfrpt6r(cx, gm_sfss9c30cdmun, 7, gm_srcqr4ch56kv6bv, 194, 5)) {
        goto gm_lad;
    }
    if ((GM_LD(uintptr_t, ((uint8_t *)&t23) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t23)), GM_LD(uintptr_t, ((uint8_t *)&t23) + 8), gm_srcqr4ch56kv6bv, 194, 5))) {
        goto gm_lad;
    }
    if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcqr4ch56kv6bv, 194, 5)) {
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_unsupported_9rg6nq1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_report_unsupported_9rg6nq1 F;
    void * gm_l0; /* s */
    gm_t08olq97rscn3 gm_l1; /* u */
    void * gm_l2; /* file */
    gm_tcc1rq4n1avb2 gm_l3; /* lc */
    gm_b16_8 gm_l4; /* place */
    GM_STACK_CHECK(&F, 305u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tl874t2atnlh3 t2 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a1) + 16));
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t4 = (gm_eqff85ac10o3(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        gm_b16_8 t5;
        GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(0));
        gm_l4 = t5;
    } else {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)a1) + 16));
        void * t10 = gm_f_file_o15fqku(t8, t9);
        gm_l2 = t10;
        void * t11 = gm_l2;
        uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)a1) + 16) + 4));
        gm_tcc1rq4n1avb2 t13 = GM_CONV(gm_tcc1rq4n1avb2, gm_f_line_col_9vn24mu(t11, t12));
        gm_l3 = t13;
        void * t14 = gm_l2;
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)t14));
        uint32_t t16 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
        uint32_t t17 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
        gm_t5hdnnftkup6m t18;
        GM_ST(gm_b16_8, ((uint8_t *)&t18 + 0), t15);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 16), t16);
        GM_ST(uint32_t, ((uint8_t *)&t18 + 20), t17);
        gm_b16_8 t19 = gm_f_format_cv7qh05_sso7d0d((void *)NULL, cx, NULL, &t18);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
        gm_l4 = t20;
    }
    gm_b16_8 t21 = gm_l4;
    gm_l4 = t21;
    gm_b16_8 t22 = gm_l4;
    gm_b16_8 t23 = GM_LD(gm_b16_8, ((uint8_t *)a1));
    if ((GM_LD(uintptr_t, ((uint8_t *)&t22) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t22)), GM_LD(uintptr_t, ((uint8_t *)&t22) + 8), gm_srcqr4ch56kv6bv, 194, 5))) {
        goto gm_lad;
    }
    if (gm_pf454qfrpt6r(cx, gm_sfss9c30cdmun, 7, gm_srcqr4ch56kv6bv, 194, 5)) {
        goto gm_lad;
    }
    if ((GM_LD(uintptr_t, ((uint8_t *)&t23) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t23)), GM_LD(uintptr_t, ((uint8_t *)&t23) + 8), gm_srcqr4ch56kv6bv, 194, 5))) {
        goto gm_lad;
    }
    if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcqr4ch56kv6bv, 194, 5)) {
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
inline __attribute__((aligned(4))) void gm_f_rt_flags_oeql34c(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_rt_flags_oeql34c F;
    void * gm_l0; /* opts */
    GM_STACK_CHECK(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        gm_trqfvmjtt4sij t3;
        gm_f_base_cflags_irg71ui((void *)&t3, (void *)NULL, cx, NULL, &(*(gm_ta606rss5bi4r *)(((uint8_t *)t2) + 440)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t3;
    }
    void * t4 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sr2df1mc0vbea));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(3));
    gm_b0_1 t6 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = gm_l0;
    uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t7) + 33));
    if (t8) {
        void * t9 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sn0peadng5i31));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(2));
        gm_b0_1 t11 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
inline __attribute__((aligned(4))) void gm_f_rt_flags_oeql34c_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_rt_flags_oeql34c F;
    void * gm_l0; /* opts */
    GM_STACK_CHECK(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        void * t2 = gm_l0;
        gm_trqfvmjtt4sij t3;
        gm_f_base_cflags_irg71ui_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, &(*(gm_ta606rss5bi4r *)(((uint8_t *)t2) + 440)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t3;
    }
    void * t4 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t5;
    GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sr2df1mc0vbea));
    GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(3));
    gm_b0_1 t6 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t7 = gm_l0;
    uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t7) + 33));
    if (t8) {
        void * t9 = (void *)((uint8_t *)&F.l1);
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sn0peadng5i31));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(2));
        gm_b0_1 t11 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 40);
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_runtime_source_skilk06(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_runtime_source_skilk06_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) void gm_f_runtime_text_37culso(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_runtime_text_37culso F;
    gm_b16_8 gm_l0; /* name */
    gm_b16_8 gm_l1; /* rt */
    GM_STACK_CHECK(&F, 217u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l2;
    gm_t5uv522f0p612 gm_l3;
    gm_b16_8 t2 = gm_f_std_root_rbsgjs4((void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t3 = gm_f_runtime_dir_mkno2mn((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t3;
    {
        gm_b16_8 t4 = gm_l1;
        gm_b16_8 t5 = gm_l0;
        gm_b16_8 t6 = gm_f_join_qveh5b2((void *)NULL, cx, NULL, t4, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_read_all_r9rh9qd((void *)&gm_l3, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t7) {
        gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
        gm_l2 = t8;
    } else {
        gm_b16_8 t9 = gm_l1;
        if (gm_pf454qfrpt6r(cx, gm_sg87p4r5apham, 35, gm_srcqr4ch56kv6bv, 78, 9)) {
            goto gm_lad;
        }
        if ((GM_LD(uintptr_t, ((uint8_t *)&t9) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t9)), GM_LD(uintptr_t, ((uint8_t *)&t9) + 8), gm_srcqr4ch56kv6bv, 78, 9))) {
            goto gm_lad;
        }
        if (gm_pf454qfrpt6r(cx, gm_s06m3met1mb9v, 2, gm_srcqr4ch56kv6bv, 78, 9)) {
            goto gm_lad;
        }
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_b16_8 t10 = gm_l2;
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t11);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
inline __attribute__((aligned(4))) void gm_f_runtime_text_37culso_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_runtime_text_37culso F;
    gm_b16_8 gm_l0; /* name */
    gm_b16_8 gm_l1; /* rt */
    GM_STACK_CHECK(&F, 217u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 gm_l2;
    gm_t5uv522f0p612 gm_l3;
    gm_b16_8 t2 = gm_f_std_root_rbsgjs4_sso7d0d((void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t3 = gm_f_runtime_dir_mkno2mn_sso7d0d((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l1 = t3;
    {
        gm_b16_8 t4 = gm_l1;
        gm_b16_8 t5 = gm_l0;
        gm_b16_8 t6 = gm_f_join_qveh5b2_sso7d0d((void *)NULL, cx, NULL, t4, t5);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_read_all_r9rh9qd_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t6);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t7 = (uint8_t)!((((uint8_t *)&gm_l3))[0] != 0);
    if (t7) {
        gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l3) + 8));
        gm_l2 = t8;
    } else {
        gm_b16_8 t9 = gm_l1;
        if (gm_pf454qfrpt6r(cx, gm_sg87p4r5apham, 35, gm_srcqr4ch56kv6bv, 78, 9)) {
            goto gm_lad;
        }
        if ((GM_LD(uintptr_t, ((uint8_t *)&t9) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t9)), GM_LD(uintptr_t, ((uint8_t *)&t9) + 8), gm_srcqr4ch56kv6bv, 78, 9))) {
            goto gm_lad;
        }
        if (gm_pf454qfrpt6r(cx, gm_s06m3met1mb9v, 2, gm_srcqr4ch56kv6bv, 78, 9)) {
            goto gm_lad;
        }
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_b16_8 t10 = gm_l2;
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t11);
        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_safe_prelude_1sfobp7(uint8_t a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_stem_of_t9qmlhi(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_stem_of_t9qmlhi F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* base */
    GM_STACK_CHECK(&F, 258u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l3;
    gm_b16_8 gm_l4;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_default_exe_194tkju(t2);
    gm_l1 = t3;
    gm_b16_8 t4 = gm_l1;
    gm_f_file_name_em7v8lv((void *)&gm_l3, (void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (t5) {
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sog4rksrmsqd2));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(4));
        F.ret = t7;
        goto gm_fret;
    }
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t9 = ((t8 == ((uint64_t)0ULL)));
    if (t9) {
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sog4rksrmsqd2));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(4));
        gm_l4 = t10;
    } else {
        gm_b16_8 t11 = gm_l2;
        gm_l4 = t11;
    }
    gm_b16_8 t12 = gm_l4;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_stem_of_t9qmlhi_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_stem_of_t9qmlhi F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l1; /* name */
    gm_b16_8 gm_l2; /* base */
    GM_STACK_CHECK(&F, 258u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_th2lqbo77pvsc gm_l3;
    gm_b16_8 gm_l4;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_default_exe_194tkju(t2);
    gm_l1 = t3;
    gm_b16_8 t4 = gm_l1;
    gm_f_file_name_em7v8lv_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
    if (t5) {
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_sog4rksrmsqd2));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(4));
        F.ret = t7;
        goto gm_fret;
    }
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t9 = ((t8 == ((uint64_t)0ULL)));
    if (t9) {
        gm_b16_8 t10;
        GM_ST(void *, (uint8_t *)&t10, (void *)(gm_sog4rksrmsqd2));
        GM_ST(uintptr_t, (uint8_t *)&t10 + 8, (uintptr_t)(4));
        gm_l4 = t10;
    } else {
        gm_b16_8 t11 = gm_l2;
        gm_l4 = t11;
    }
    gm_b16_8 t12 = gm_l4;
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
inline __attribute__((aligned(4))) uint8_t gm_f_thin_lto_klroq4v(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_thin_lto_klroq4v F;
    void * gm_l0; /* tc */
    void * gm_l1; /* opts */
    gm_th2lqbo77pvsc gm_l2; /* version */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_th2lqbo77pvsc gm_l6;
    {
        void * t5 = gm_l1;
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((((uint8_t *)t5) + 440) + 24));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s048hmhpmbi7c));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(7));
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_svl13be5ca8rt));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(4));
        gm_t6j6smj7qoctu t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t7);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        uint8_t t10 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t9) + 0, ((uint8_t *)&t6))) t10 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t9) + 16, ((uint8_t *)&t6))) t10 = 1;
        uint8_t t11 = (uint8_t)(t10);
        if (t11) {
            gm_l3 = ((uint8_t)1);
        } else {
            void * t12 = gm_l0;
            uint8_t t13 = gm_f_is_default_24c3cui(t12);
            uint8_t t14 = (uint8_t)!t13;
            gm_l3 = t14;
        }
    }
    uint8_t t15 = gm_l3;
    if (t15) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        uint8_t t16 = gm_f_is_clang_7du2shk(&(*(gm_th2lqbo77pvsc *)((uint8_t *)a2)));
        uint8_t t17 = (uint8_t)!t16;
        if (t17) {
            gm_l4 = ((uint8_t)1);
        } else {
            gm_f_cache_dir_81h90qu((void *)&gm_l6, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
                    if (t18) {
                        goto gm_lb2;
                    }
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    gm_l5 = ((uint8_t)0);
                    goto gm_lb1;
                }
gm_lb3:;
                gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 477, 33);
            }
gm_lb1:;
            uint8_t t19 = gm_l5;
            gm_l4 = t19;
        }
    }
    uint8_t t20 = gm_l4;
    if (t20) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(gm_s3hhdo4dfru76));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(6));
    uint8_t t22 = gm_f_program_on_path_fm43kjf((void *)NULL, cx, NULL, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) uint8_t gm_f_thin_lto_klroq4v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, const void * a2) {
    struct gm_fr_thin_lto_klroq4v F;
    void * gm_l0; /* tc */
    void * gm_l1; /* opts */
    gm_th2lqbo77pvsc gm_l2; /* version */
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    uint8_t gm_l4;
    uint8_t gm_l5;
    gm_th2lqbo77pvsc gm_l6;
    {
        void * t5 = gm_l1;
        gm_b16_8 t6 = GM_LD(gm_b16_8, ((((uint8_t *)t5) + 440) + 24));
        gm_b16_8 t7;
        GM_ST(void *, (uint8_t *)&t7, (void *)(gm_s048hmhpmbi7c));
        GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(7));
        gm_b16_8 t8;
        GM_ST(void *, (uint8_t *)&t8, (void *)(gm_svl13be5ca8rt));
        GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(4));
        gm_t6j6smj7qoctu t9;
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 0), t7);
        GM_ST(gm_b16_8, ((uint8_t *)&t9 + 16), t8);
        uint8_t t10 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t9) + 0, ((uint8_t *)&t6))) t10 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t9) + 16, ((uint8_t *)&t6))) t10 = 1;
        uint8_t t11 = (uint8_t)(t10);
        if (t11) {
            gm_l3 = ((uint8_t)1);
        } else {
            void * t12 = gm_l0;
            uint8_t t13 = gm_f_is_default_24c3cui(t12);
            uint8_t t14 = (uint8_t)!t13;
            gm_l3 = t14;
        }
    }
    uint8_t t15 = gm_l3;
    if (t15) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        uint8_t t16 = gm_f_is_clang_7du2shk(&(*(gm_th2lqbo77pvsc *)((uint8_t *)a2)));
        uint8_t t17 = (uint8_t)!t16;
        if (t17) {
            gm_l4 = ((uint8_t)1);
        } else {
            gm_f_cache_dir_81h90qu_sso7d0d((void *)&gm_l6, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint8_t t18 = (uint8_t)((((uint8_t *)&gm_l6))[16] != 0);
                    if (t18) {
                        goto gm_lb2;
                    }
                    gm_l5 = ((uint8_t)1);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    gm_l5 = ((uint8_t)0);
                    goto gm_lb1;
                }
gm_lb3:;
                gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 477, 33);
            }
gm_lb1:;
            uint8_t t19 = gm_l5;
            gm_l4 = t19;
        }
    }
    uint8_t t20 = gm_l4;
    if (t20) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(gm_s3hhdo4dfru76));
    GM_ST(uintptr_t, (uint8_t *)&t21 + 8, (uintptr_t)(6));
    uint8_t t22 = gm_f_program_on_path_fm43kjf_sso7d0d((void *)NULL, cx, NULL, t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
extern __attribute__((aligned(4))) gm_b16_8 gm_f_unit_path_3tdv4sg(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
extern __attribute__((aligned(4))) gm_b16_8 gm_f_unit_path_3tdv4sg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_unit_sources_329det7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_unit_sources_329det7 F;
    void * gm_l0; /* b */
    void * gm_l1; /* split */
    uint8_t gm_l2; /* safe */
    gm_b16_8 gm_l4; /* prelude */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* u */
    GM_STACK_CHECK(&F, 475u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_epvducg((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    {
        uint8_t t8 = gm_l2;
        gm_b16_8 t9 = gm_f_safe_prelude_1sfobp7(t8);
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)gm_c69snm9duhi));
        void * t11 = gm_l0;
        gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)t11) + 264));
        void * t13 = gm_l1;
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t13));
        gm_t0uuhaljsf410 t15;
        GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t9);
        GM_ST(gm_b16_8, ((uint8_t *)&t15 + 16), t10);
        GM_ST(gm_b16_8, ((uint8_t *)&t15 + 32), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&t15 + 48), t14);
        gm_b16_8 t16 = gm_f_format_o7ei948((void *)NULL, cx, NULL, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t16;
    }
    void * t17 = gm_l1;
    gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 16));
    gm_l5 = t18;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l6;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t24 = gm_l6;
                {
                    {
                        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t22) + (uintptr_t)t24 * 16));
                        gm_l7 = t25;
                        void * t26 = (void *)((uint8_t *)&F.l3);
                        gm_b16_8 t27 = gm_l4;
                        gm_b16_8 t28 = gm_l7;
                        gm_t6j6smj7qoctu t29;
                        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t27);
                        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 16), t28);
                        gm_b16_8 t30 = gm_f_format_5029eea((void *)NULL, cx, NULL, &t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
                        gm_b0_1 t32 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t26, t31);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 286, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t33 = gm_l6;
            uint64_t t34 = (uint64_t)((uint64_t)t33 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t34;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 40);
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
inline __attribute__((aligned(4))) void gm_f_unit_sources_329det7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_unit_sources_329det7 F;
    void * gm_l0; /* b */
    void * gm_l1; /* split */
    uint8_t gm_l2; /* safe */
    gm_b16_8 gm_l4; /* prelude */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* u */
    GM_STACK_CHECK(&F, 475u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        gm_trqfvmjtt4sij t7;
        gm_f_list_epvducg_sso7d0d((void *)&t7, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t7;
    }
    {
        uint8_t t8 = gm_l2;
        gm_b16_8 t9 = gm_f_safe_prelude_1sfobp7(t8);
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)gm_c69snm9duhi));
        void * t11 = gm_l0;
        gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)t11) + 264));
        void * t13 = gm_l1;
        gm_b16_8 t14 = GM_LD(gm_b16_8, ((uint8_t *)t13));
        gm_t0uuhaljsf410 t15;
        GM_ST(gm_b16_8, ((uint8_t *)&t15 + 0), t9);
        GM_ST(gm_b16_8, ((uint8_t *)&t15 + 16), t10);
        GM_ST(gm_b16_8, ((uint8_t *)&t15 + 32), t12);
        GM_ST(gm_b16_8, ((uint8_t *)&t15 + 48), t14);
        gm_b16_8 t16 = gm_f_format_o7ei948_sso7d0d((void *)NULL, cx, NULL, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l4 = t16;
    }
    void * t17 = gm_l1;
    gm_b16_8 t18 = GM_LD(gm_b16_8, (((uint8_t *)t17) + 16));
    gm_l5 = t18;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t19 = gm_l6;
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t21 = (t19 < t20);
            if (!t21) {
                goto gm_lb1;
            }
            {
                void * t22 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t24 = gm_l6;
                {
                    {
                        gm_b16_8 t25 = GM_LD(gm_b16_8, (((uint8_t *)t22) + (uintptr_t)t24 * 16));
                        gm_l7 = t25;
                        void * t26 = (void *)((uint8_t *)&F.l3);
                        gm_b16_8 t27 = gm_l4;
                        gm_b16_8 t28 = gm_l7;
                        gm_t6j6smj7qoctu t29;
                        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 0), t27);
                        GM_ST(gm_b16_8, ((uint8_t *)&t29 + 16), t28);
                        gm_b16_8 t30 = gm_f_format_5029eea_sso7d0d((void *)NULL, cx, NULL, &t29);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
                        gm_b0_1 t32 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t26, t31);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 286, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t33 = gm_l6;
            uint64_t t34 = (uint64_t)((uint64_t)t33 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t34;
        }
    }
gm_lb1:;
    {
        memmove(gm_out, ((uint8_t *)&F.l3), 40);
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
extern __attribute__((aligned(4))) uint8_t gm_f_wasi_target_lp6g335(const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_wasi_target_lp6g335_c(gm_ta606rss5bi4r a0) { return gm_f_wasi_target_lp6g335(&a0); }
inline __attribute__((aligned(4))) gm_b16_8 gm_f_windows_libs_hmrgs9s(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_windows_libs_hmrgs9s F;
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* l */
    GM_STACK_CHECK(&F, 578u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 24));
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_s048hmhpmbi7c));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(7));
    uint8_t t9 = (!gm_eq0iqiubfm7e(((uint8_t *)&t7), ((uint8_t *)&t8)));
    if (t9) {
        gm_b16_8 t10 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        F.ret = t11;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_epvducg((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t12;
    }
    {
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_skbmmrtbskpao));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(7));
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(gm_s5hode9408atm));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(8));
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sir0litoa3fk0));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(17));
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sftkp1r7uetfv));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(9));
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sqd102436v4lo));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(8));
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 0), t13);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 16), t14);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 32), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 48), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 64), t17);
    }
    {
        gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 32));
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 48));
        gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 64));
        gm_tjgkb0mi112kg t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t18);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 32), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 48), t21);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 64), t22);
        F.l3 = t23;
    }
    void * t24 = (void *)((uint8_t *)&F.l3);
    uint64_t t25 = ((uintptr_t)((uint64_t)5ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t24 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    gm_l4 = t26;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t27 = gm_l5;
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t29 = (t27 < t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                void * t30 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t32 = gm_l5;
                {
                    {
                        gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t30) + (uintptr_t)t32 * 16));
                        gm_l6 = t33;
                        void * t34 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t35 = gm_l6;
                        gm_b0_1 t36 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t34, t35);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 330, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t37 = gm_l5;
            uint64_t t38 = (uint64_t)((uint64_t)t37 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t38;
        }
    }
gm_lb1:;
    gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
    F.ret = t40;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_windows_libs_hmrgs9s_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_windows_libs_hmrgs9s F;
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_b16_8 gm_l6; /* l */
    GM_STACK_CHECK(&F, 578u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)&F.l0) + 24));
    gm_b16_8 t8;
    GM_ST(void *, (uint8_t *)&t8, (void *)(gm_s048hmhpmbi7c));
    GM_ST(uintptr_t, (uint8_t *)&t8 + 8, (uintptr_t)(7));
    uint8_t t9 = (!gm_eq0iqiubfm7e(((uint8_t *)&t7), ((uint8_t *)&t8)));
    if (t9) {
        gm_b16_8 t10 = gm_f_empty_slice_5nn7ph0();
        gm_b16_8 t11 = GM_LD(gm_b16_8, ((uint8_t *)&t10));
        F.ret = t11;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_epvducg_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t12;
    }
    {
        gm_b16_8 t13;
        GM_ST(void *, (uint8_t *)&t13, (void *)(gm_skbmmrtbskpao));
        GM_ST(uintptr_t, (uint8_t *)&t13 + 8, (uintptr_t)(7));
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(gm_s5hode9408atm));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(8));
        gm_b16_8 t15;
        GM_ST(void *, (uint8_t *)&t15, (void *)(gm_sir0litoa3fk0));
        GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(17));
        gm_b16_8 t16;
        GM_ST(void *, (uint8_t *)&t16, (void *)(gm_sftkp1r7uetfv));
        GM_ST(uintptr_t, (uint8_t *)&t16 + 8, (uintptr_t)(9));
        gm_b16_8 t17;
        GM_ST(void *, (uint8_t *)&t17, (void *)(gm_sqd102436v4lo));
        GM_ST(uintptr_t, (uint8_t *)&t17 + 8, (uintptr_t)(8));
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 0), t13);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 16), t14);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 32), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 48), t16);
        GM_ST(gm_b16_8, ((uint8_t *)&F.l2 + 64), t17);
    }
    {
        gm_b16_8 t18 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t19 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 16));
        gm_b16_8 t20 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 32));
        gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 48));
        gm_b16_8 t22 = GM_LD(gm_b16_8, (((uint8_t *)&F.l2) + 64));
        gm_tjgkb0mi112kg t23;
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 0), t18);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 16), t19);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 32), t20);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 48), t21);
        GM_ST(gm_b16_8, ((uint8_t *)&t23 + 64), t22);
        F.l3 = t23;
    }
    void * t24 = (void *)((uint8_t *)&F.l3);
    uint64_t t25 = ((uintptr_t)((uint64_t)5ULL)) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t24 + (uintptr_t)((uint64_t)0ULL) * 16)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    gm_l4 = t26;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t27 = gm_l5;
            uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t29 = (t27 < t28);
            if (!t29) {
                goto gm_lb1;
            }
            {
                void * t30 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t32 = gm_l5;
                {
                    {
                        gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t30) + (uintptr_t)t32 * 16));
                        gm_l6 = t33;
                        void * t34 = (void *)((uint8_t *)&F.l1);
                        gm_b16_8 t35 = gm_l6;
                        gm_b0_1 t36 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t34, t35);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 330, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t37 = gm_l5;
            uint64_t t38 = (uint64_t)((uint64_t)t37 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t38;
        }
    }
gm_lb1:;
    gm_b16_8 t39 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
    F.ret = t40;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_write_generated_c_kb09043(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_write_generated_c_kb09043 F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l1; /* code */
    gm_tm98ap4112hee gm_l2; /* f */
    uint64_t gm_l4; /* n */
    GM_STACK_CHECK(&F, 390u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t62ebbi2i5rkd gm_l5;
    gm_thf5kr0is9u9i gm_l6;
    gm_ttln0d0hd70en gm_l7;
    {
        {
            gm_b16_8 t6 = gm_l0;
            gm_t4q2b5ibsrdik t7;
            GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 1), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 2), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 3), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 4), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 5), ((uint8_t)0));
            gm_node *pn8 = gm_find(cx, 2126215853);
            if (!pn8) gm_trap("no handler installed for effect `Fs`", gm_srcqr4ch56kv6bv, 548, 13);
            gm_t62ebbi2i5rkd t9;
            t9 = ((gm_t62ebbi2i5rkd (*)(void *, gm_node *, gm_node *, gm_b16_8, gm_t4q2b5ibsrdik))pn8->clauses[0])(pn8->env, pn8->hctx, pn8, t6, t7);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t9;
            uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            gm_tm98ap4112hee t11 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)&gm_l5) + 8));
            gm_l2 = t11;
            GM_UNSPECIFIED(((uint8_t *)&F.l3), 4096);
            gm_tm98ap4112hee t12 = gm_l2;
            void * t13 = (void *)((uint8_t *)&F.l3);
            uint64_t t14 = ((uintptr_t)((uint64_t)4096ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t15;
            GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t13 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
            gm_node *pn16 = gm_find(cx, 2126215853);
            if (!pn16) gm_trap("no handler installed for effect `Fs`", gm_srcqr4ch56kv6bv, 550, 14);
            gm_thf5kr0is9u9i t17;
            t17 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee, gm_b16_8))pn16->clauses[2])(pn16->env, pn16->hctx, pn16, t12, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t17;
            uint8_t t18 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
            if (t18) {
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                gm_l4 = t19;
            } else {
                gm_l4 = ((uint64_t)0ULL);
            }
            gm_tm98ap4112hee t20 = gm_l2;
            gm_node *pn21 = gm_find(cx, 2126215853);
            if (!pn21) gm_trap("no handler installed for effect `Fs`", gm_srcqr4ch56kv6bv, 551, 9);
            gm_b0_1 t22;
            t22 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn21->clauses[1])(pn21->env, pn21->hctx, pn21, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint64_t t23 = gm_l4;
                    uint8_t t24 = (t23 > ((uint64_t)0ULL));
                    if (!t24) {
                        goto gm_lb4;
                    }
                    void * t25 = (void *)((uint8_t *)&F.l3);
                    uint64_t t26 = gm_l4;
                    uint64_t t27 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t28 = (uintptr_t)t26;
                    if (t27 > t28 || t28 > (uintptr_t)((uint64_t)4096ULL)) gm_trap_slice(t27, t28, ((uint64_t)4096ULL), gm_srcqr4ch56kv6bv, 552, 46);
                    uint64_t t29 = ((uintptr_t)t26) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t30;
                    GM_ST(void *, (uint8_t *)&t30, (void *)(((uint8_t *)t25 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(t29));
                    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
                    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)gm_cl1ove1i7cb));
                    uint8_t t33 = gm_f_contains_gkki4kq(t31, t32);
                    uint8_t t34 = (uint8_t)!t33;
                    if (!t34) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t35 = gm_l0;
                    if ((GM_LD(uintptr_t, ((uint8_t *)&t35) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t35)), GM_LD(uintptr_t, ((uint8_t *)&t35) + 8), gm_srcqr4ch56kv6bv, 553, 13))) {
                        goto gm_lad;
                    }
                    if (gm_pf454qfrpt6r(cx, gm_s5g0cpgo64peg, 103, gm_srcqr4ch56kv6bv, 553, 13)) {
                        goto gm_lad;
                    }
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t36 = gm_l0;
    gm_b16_8 t37 = gm_l1;
    gm_ttln0d0hd70en t38 = gm_f_write_all_o8ucaji((void *)NULL, cx, NULL, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t38;
    uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t39) {
    } else {
        gm_b16_8 t40 = gm_l0;
        if (gm_pf454qfrpt6r(cx, gm_snekrjln06tfl, 13, gm_srcqr4ch56kv6bv, 558, 9)) {
            goto gm_lad;
        }
        if ((GM_LD(uintptr_t, ((uint8_t *)&t40) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t40)), GM_LD(uintptr_t, ((uint8_t *)&t40) + 8), gm_srcqr4ch56kv6bv, 558, 9))) {
            goto gm_lad;
        }
        if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcqr4ch56kv6bv, 558, 9)) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)0);
        goto gm_fret;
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
inline __attribute__((aligned(4))) uint8_t gm_f_write_generated_c_kb09043_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_write_generated_c_kb09043 F;
    gm_b16_8 gm_l0; /* path */
    gm_b16_8 gm_l1; /* code */
    gm_tm98ap4112hee gm_l2; /* f */
    uint64_t gm_l4; /* n */
    GM_STACK_CHECK(&F, 390u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t62ebbi2i5rkd gm_l5;
    gm_thf5kr0is9u9i gm_l6;
    gm_ttln0d0hd70en gm_l7;
    {
        {
            gm_b16_8 t6 = gm_l0;
            gm_t4q2b5ibsrdik t7;
            GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)1));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 1), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 2), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 3), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 4), ((uint8_t)0));
            GM_ST(uint8_t, ((uint8_t *)&t7 + 5), ((uint8_t)0));
            gm_node *pn8 = gm_find(cx, 2126215853);
            if (!pn8) gm_trap("no handler installed for effect `Fs`", gm_srcqr4ch56kv6bv, 548, 13);
            gm_t62ebbi2i5rkd t9;
            t9 = ((gm_t62ebbi2i5rkd (*)(void *, gm_node *, gm_node *, gm_b16_8, gm_t4q2b5ibsrdik))pn8->clauses[0])(pn8->env, pn8->hctx, pn8, t6, t7);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t9;
            uint8_t t10 = (uint8_t)!((((uint8_t *)&gm_l5))[0] != 0);
            if (!t10) {
                goto gm_lb2;
            }
            gm_tm98ap4112hee t11 = GM_LD(gm_tm98ap4112hee, (((uint8_t *)&gm_l5) + 8));
            gm_l2 = t11;
            GM_UNSPECIFIED(((uint8_t *)&F.l3), 4096);
            gm_tm98ap4112hee t12 = gm_l2;
            void * t13 = (void *)((uint8_t *)&F.l3);
            uint64_t t14 = ((uintptr_t)((uint64_t)4096ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t15;
            GM_ST(void *, (uint8_t *)&t15, (void *)(((uint8_t *)t13 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t15 + 8, (uintptr_t)(t14));
            gm_node *pn16 = gm_find(cx, 2126215853);
            if (!pn16) gm_trap("no handler installed for effect `Fs`", gm_srcqr4ch56kv6bv, 550, 14);
            gm_thf5kr0is9u9i t17;
            t17 = ((gm_thf5kr0is9u9i (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee, gm_b16_8))pn16->clauses[2])(pn16->env, pn16->hctx, pn16, t12, t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t17;
            uint8_t t18 = (uint8_t)!((((uint8_t *)&gm_l6))[0] != 0);
            if (t18) {
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                gm_l4 = t19;
            } else {
                gm_l4 = ((uint64_t)0ULL);
            }
            gm_tm98ap4112hee t20 = gm_l2;
            gm_node *pn21 = gm_find(cx, 2126215853);
            if (!pn21) gm_trap("no handler installed for effect `Fs`", gm_srcqr4ch56kv6bv, 551, 9);
            gm_b0_1 t22;
            t22 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_tm98ap4112hee))pn21->clauses[1])(pn21->env, pn21->hctx, pn21, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                {
                    uint64_t t23 = gm_l4;
                    uint8_t t24 = (t23 > ((uint64_t)0ULL));
                    if (!t24) {
                        goto gm_lb4;
                    }
                    void * t25 = (void *)((uint8_t *)&F.l3);
                    uint64_t t26 = gm_l4;
                    uint64_t t27 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t28 = (uintptr_t)t26;
                    if (t27 > t28 || t28 > (uintptr_t)((uint64_t)4096ULL)) gm_trap_slice(t27, t28, ((uint64_t)4096ULL), gm_srcqr4ch56kv6bv, 552, 46);
                    uint64_t t29 = ((uintptr_t)t26) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t30;
                    GM_ST(void *, (uint8_t *)&t30, (void *)(((uint8_t *)t25 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(t29));
                    gm_b16_8 t31 = GM_LD(gm_b16_8, ((uint8_t *)&t30));
                    gm_b16_8 t32 = GM_LD(gm_b16_8, ((uint8_t *)gm_cl1ove1i7cb));
                    uint8_t t33 = gm_f_contains_gkki4kq(t31, t32);
                    uint8_t t34 = (uint8_t)!t33;
                    if (!t34) {
                        goto gm_lb4;
                    }
                    gm_b16_8 t35 = gm_l0;
                    if ((GM_LD(uintptr_t, ((uint8_t *)&t35) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t35)), GM_LD(uintptr_t, ((uint8_t *)&t35) + 8), gm_srcqr4ch56kv6bv, 553, 13))) {
                        goto gm_lad;
                    }
                    if (gm_pf454qfrpt6r(cx, gm_s5g0cpgo64peg, 103, gm_srcqr4ch56kv6bv, 553, 13)) {
                        goto gm_lad;
                    }
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_b16_8 t36 = gm_l0;
    gm_b16_8 t37 = gm_l1;
    gm_ttln0d0hd70en t38 = gm_f_write_all_o8ucaji((void *)NULL, cx, NULL, t36, t37);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l7 = t38;
    uint8_t t39 = (uint8_t)!((((uint8_t *)&gm_l7))[0] != 0);
    if (t39) {
    } else {
        gm_b16_8 t40 = gm_l0;
        if (gm_pf454qfrpt6r(cx, gm_snekrjln06tfl, 13, gm_srcqr4ch56kv6bv, 558, 9)) {
            goto gm_lad;
        }
        if ((GM_LD(uintptr_t, ((uint8_t *)&t40) + 8) != 0 && gm_pf454qfrpt6r(cx, GM_LD(void *, ((uint8_t *)&t40)), GM_LD(uintptr_t, ((uint8_t *)&t40) + 8), gm_srcqr4ch56kv6bv, 558, 9))) {
            goto gm_lad;
        }
        if (gm_pf454qfrpt6r(cx, gm_so514oj5nbhcu, 1, gm_srcqr4ch56kv6bv, 558, 9)) {
            goto gm_lad;
        }
        F.ret = ((uint8_t)0);
        goto gm_fret;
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
inline __attribute__((aligned(4))) uint8_t gm_f_write_units_hc5dqp8(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, uint8_t a3) {
    struct gm_fr_write_units_hc5dqp8 F;
    void * gm_l0; /* b */
    gm_t6j6smj7qoctu gm_l1; /* split */
    gm_b16_8 gm_l2; /* exe */
    uint8_t gm_l3; /* safe */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_b16_8 gm_l7; /* u */
    GM_STACK_CHECK(&F, 474u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_trqfvmjtt4sij gm_l8;
    gm_tf1bjg81u0glv gm_l9;
    gm_b16_8 t7 = gm_l2;
    gm_tnpifv20irnph t8;
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t7);
    gm_b16_8 t9 = gm_f_format_7os4s22((void *)NULL, cx, NULL, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
    void * t11 = gm_l0;
    uint8_t t12 = gm_l3;
    gm_b16_8 t13 = gm_f_runtime_source_skilk06((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t14 = gm_f_write_generated_c_kb09043((void *)NULL, cx, NULL, t10, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t15 = (uint8_t)!t14;
    if (t15) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t16 = gm_l0;
    void * t17 = (void *)((uint8_t *)&gm_l1);
    uint8_t t18 = gm_l3;
    gm_f_unit_sources_329det7((void *)&gm_l8, (void *)NULL, cx, NULL, t16, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
    gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
    gm_l4 = t20;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t21 = gm_l5;
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t23 = (t21 < t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                uint64_t t24 = gm_l5;
                void * t25 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t27 = gm_l5;
                gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t25) + (uintptr_t)t27 * 16));
                GM_ST(uint64_t, ((uint8_t *)&gm_l9 + 0), t24);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l9 + 8), t28);
                {
                    {
                        uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                        gm_l6 = t29;
                        gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                        gm_l7 = t30;
                        gm_b16_8 t31 = gm_l2;
                        uint64_t t32 = gm_l6;
                        gm_b16_8 t33 = gm_f_unit_path_3tdv4sg((void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t34 = gm_l7;
                        uint8_t t35 = gm_f_write_generated_c_kb09043((void *)NULL, cx, NULL, t33, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t36 = (uint8_t)!t35;
                        if (t36) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 272, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t37 = gm_l5;
            uint64_t t38 = (uint64_t)((uint64_t)t37 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t38;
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
inline __attribute__((aligned(4))) uint8_t gm_f_write_units_hc5dqp8_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, uint8_t a3) {
    struct gm_fr_write_units_hc5dqp8 F;
    void * gm_l0; /* b */
    gm_t6j6smj7qoctu gm_l1; /* split */
    gm_b16_8 gm_l2; /* exe */
    uint8_t gm_l3; /* safe */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    gm_b16_8 gm_l7; /* u */
    GM_STACK_CHECK(&F, 474u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&gm_l1, a1, sizeof gm_l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_trqfvmjtt4sij gm_l8;
    gm_tf1bjg81u0glv gm_l9;
    gm_b16_8 t7 = gm_l2;
    gm_tnpifv20irnph t8;
    GM_ST(gm_b16_8, ((uint8_t *)&t8 + 0), t7);
    gm_b16_8 t9 = gm_f_format_7os4s22_sso7d0d((void *)NULL, cx, NULL, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
    void * t11 = gm_l0;
    uint8_t t12 = gm_l3;
    gm_b16_8 t13 = gm_f_runtime_source_skilk06_sso7d0d((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t14 = gm_f_write_generated_c_kb09043_sso7d0d((void *)NULL, cx, NULL, t10, t13);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t15 = (uint8_t)!t14;
    if (t15) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t16 = gm_l0;
    void * t17 = (void *)((uint8_t *)&gm_l1);
    uint8_t t18 = gm_l3;
    gm_f_unit_sources_329det7_sso7d0d((void *)&gm_l8, (void *)NULL, cx, NULL, t16, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l8));
    gm_b16_8 t20 = GM_LD(gm_b16_8, ((uint8_t *)&t19));
    gm_l4 = t20;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t21 = gm_l5;
            uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t23 = (t21 < t22);
            if (!t23) {
                goto gm_lb1;
            }
            {
                uint64_t t24 = gm_l5;
                void * t25 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t26 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t27 = gm_l5;
                gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t25) + (uintptr_t)t27 * 16));
                GM_ST(uint64_t, ((uint8_t *)&gm_l9 + 0), t24);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l9 + 8), t28);
                {
                    {
                        uint64_t t29 = GM_LD(uint64_t, ((uint8_t *)&gm_l9));
                        gm_l6 = t29;
                        gm_b16_8 t30 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l9) + 8));
                        gm_l7 = t30;
                        gm_b16_8 t31 = gm_l2;
                        uint64_t t32 = gm_l6;
                        gm_b16_8 t33 = gm_f_unit_path_3tdv4sg_sso7d0d((void *)NULL, cx, NULL, t31, t32);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t34 = gm_l7;
                        uint8_t t35 = gm_f_write_generated_c_kb09043_sso7d0d((void *)NULL, cx, NULL, t33, t34);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t36 = (uint8_t)!t35;
                        if (t36) {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcqr4ch56kv6bv, 272, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t37 = gm_l5;
            uint64_t t38 = (uint64_t)((uint64_t)t37 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t38;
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
