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
 * (see "context switching" in gm_rt.c). */
#define GM_WASI 1
#define GM_TLS
#else
#define GM_TLS _Thread_local
#endif

#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* pthread_getattr_np */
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
#ifdef _WIN32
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
 * table and alignment means nothing, the top bit, as no table is that large. */
#define GM_INT_TO_PTR(n) ((void *)(uintptr_t)(n))
#define GM_PTR_ADD(p, n) ((void *)((uintptr_t)(p) + (uintptr_t)(n)))
#ifdef __wasm__
#define GM_PTR_TAG_BIT ((uintptr_t)1 << (sizeof(uintptr_t) * 8 - 1))
#else
#define GM_PTR_TAG_BIT ((uintptr_t)1)
#endif
#define GM_PTR_TAG(p) ((void *)((uintptr_t)(p) | GM_PTR_TAG_BIT))
#define GM_PTR_UNTAG(p) ((void *)((uintptr_t)(p) & ~GM_PTR_TAG_BIT))
#define GM_PTR_TAGGED(p) (((uintptr_t)(p) & GM_PTR_TAG_BIT) != 0)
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
GM_API_VAR GM_TLS gm_bt *gm_bt_top;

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
    GM_CAP_FOREIGN  = 1u << 7,
    GM_CAP_FREED    = 1u << 8
};

typedef struct gm_cap {
    uint64_t gen_flags; /* upper 36 bits: generation; lower 28 bits: GM_CAP_* flags */
    uintptr_t lo;       /* base address (or function entry address for GM_CAP_FUNC) */
    size_t orig_size;   /* original byte length (for diagnostics & aux sizing) */
    size_t r_size;      /* readable byte length (0 if FREED or FUNC) */
    size_t w_size;      /* writable byte length (0 if READONLY, FREED, or FUNC) */
    uint64_t *aux;      /* lazily allocated shadow array of capability handles */
    uint64_t extra;     /* HEAP: (uintptr_t)raw malloc ptr; FUNC: signature hash */
    uintptr_t c_entry;  /* FUNC: optional C-ABI trampoline for foreign callbacks */
} gm_cap;

typedef struct gm_safe_frame_cap {
    uint64_t cap;
    struct gm_safe_frame_cap *prev;
} gm_safe_frame_cap;

typedef struct gm_safe_ffi_frame {
    struct gm_safe_ffi_frame *prev;
    const gm_sptr *args;
    size_t nargs;
    uint64_t *saved;
    size_t nsaved;
    uint64_t saved_inline[32];
} gm_safe_ffi_frame;

typedef struct {
    uint64_t *handle;
    const void *addr;
    size_t size;
    uint32_t flags;
    uint64_t fn_sig;
    const void *c_entry;
} gm_safe_static_desc;

typedef struct {
    uint64_t *owner_handle;
    size_t offset;
    uint64_t *target_handle;
} gm_safe_aux_desc;

#ifdef GM_FREESTANDING
#define GM_CAP_CHUNK_BITS 8
#define GM_CAP_MAX_CHUNKS 1
#else
#define GM_CAP_CHUNK_BITS 14
#define GM_CAP_MAX_CHUNKS 16384
#endif
#define GM_CAP_CHUNK_SIZE (1u << GM_CAP_CHUNK_BITS)
#define GM_CAP_CHUNK_MASK (GM_CAP_CHUNK_SIZE - 1u)
#define GM_CAP_IDX_BITS 28
#define GM_CAP_IDX_MASK ((1ULL << GM_CAP_IDX_BITS) - 1ULL)
#define GM_CAP_GEN_MASK (~GM_CAP_IDX_MASK)
#define GM_CAP_MAX_GEN ((1ULL << (64 - GM_CAP_IDX_BITS)) - 1ULL)
#define GM_SPTR_NULL ((gm_sptr){0, 0})

GM_API_VAR gm_cap *gm_safe_chunks[GM_CAP_MAX_CHUNKS];
GM_API_VAR GM_TLS gm_safe_frame_cap *gm_safe_stack_top;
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
GM_API void gm_safe_tls_cleanup(void);
GM_API uint64_t *gm_safe_alloc_aux(gm_cap *c);
GM_API void gm_safe_clear_aux(uint64_t *aux, size_t off, size_t len);
GM_API void gm_safe_init_statics(const gm_safe_static_desc *descs, size_t n);
GM_API void gm_safe_init_aux_table(const gm_safe_aux_desc *descs, size_t n);
GM_API void gm_safe_load_sb(gm_sptr src, uint8_t *dst_b, uint64_t *dst_c, size_t size, size_t nwords,
                            const char *file, uint32_t line, uint32_t col);
GM_API void gm_safe_store_sb(gm_sptr dst, const uint8_t *src_b, const uint64_t *src_c, size_t size, size_t nwords,
                             const char *file, uint32_t line, uint32_t col);
GM_API void gm_safe_memmove(gm_sptr dst, gm_sptr src, size_t len, const char *file, uint32_t line, uint32_t col);
GM_API uintptr_t gm_safe_cstr_len(gm_sptr p, const char *file, uint32_t line, uint32_t col);
GM_API gm_sptr gm_safe_atomic_load_ptr(gm_sptr p, int ord, const char *file, uint32_t line, uint32_t col);
GM_API void gm_safe_atomic_store_ptr(gm_sptr p, gm_sptr v, int ord, const char *file, uint32_t line, uint32_t col);
GM_API gm_sptr gm_safe_atomic_swap_ptr(gm_sptr p, gm_sptr v, int ord, const char *file, uint32_t line, uint32_t col);
GM_API bool gm_safe_atomic_cas_ptr(gm_sptr p, gm_sptr *exp, gm_sptr des, int ok_ord, int fail_ord,
                                   const char *file, uint32_t line, uint32_t col);
GM_API void *gm_safe_to_c(gm_sptr p, const char *file, uint32_t line, uint32_t col);
GM_API void *gm_safe_to_c_fn(gm_sptr p, const char *file, uint32_t line, uint32_t col);
GM_API gm_sptr gm_safe_from_c(void *raw, const gm_sptr *args, size_t nargs);
GM_API void gm_safe_ffi_begin(gm_safe_ffi_frame *f, const gm_sptr *args, size_t nargs);
GM_API void gm_safe_ffi_sync(gm_safe_ffi_frame *f);
GM_API void gm_safe_ffi_end(gm_safe_ffi_frame *f);
GM_API void gm_safe_refresh_out_ptr(gm_sptr out_p, const gm_sptr *args, size_t nargs);
GM_API void gm_safe_check_str_slice(gm_sptr s, size_t count, const char *file, uint32_t line, uint32_t col);
GM_API gm_sptr gm_safe_heap_alloc(size_t size, size_t align);
GM_API void gm_safe_heap_free(gm_sptr p, size_t size, size_t align, const char *file, uint32_t line, uint32_t col);
GM_API gm_sptr gm_safe_heap_remap(gm_sptr p, size_t old_sz, size_t new_sz, size_t align);

static inline gm_sptr gm_safe_ptr_add(gm_sptr p, uintptr_t n) { return (gm_sptr){p.ptr + n, p.cap}; }
static inline gm_sptr gm_safe_ptr_tag(gm_sptr p) { return (gm_sptr){p.ptr | GM_PTR_TAG_BIT, p.cap}; }
static inline gm_sptr gm_safe_ptr_untag(gm_sptr p) { return (gm_sptr){p.ptr & ~GM_PTR_TAG_BIT, p.cap}; }
static inline bool gm_safe_ptr_tagged(gm_sptr p) { return (p.ptr & GM_PTR_TAG_BIT) != 0; }
static inline gm_sptr gm_safe_int_to_ptr(uintptr_t n) { return (gm_sptr){n, 0}; }

static inline uint64_t *gm_safe_ensure_aux(gm_cap *c) {
    uint64_t *a = __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
    return __builtin_expect(a != NULL, 1) ? a : gm_safe_alloc_aux(c);
}

static inline gm_cap *gm_safe_check_r(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) {
    uint64_t h = p.cap;
    if (__builtin_expect(h == 0, 0)) gm_safe_trap_null(p.ptr, file, line, col);
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = &gm_safe_chunks[idx >> GM_CAP_CHUNK_BITS][idx & GM_CAP_CHUNK_MASK];
    uint64_t gf = __atomic_load_n(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (__builtin_expect(((gf ^ h) & GM_CAP_GEN_MASK) != 0, 0)) gm_safe_trap_uaf(p, len, false, file, line, col);
    uintptr_t off = p.ptr - c->lo;
    size_t sz = __atomic_load_n(&c->r_size, __ATOMIC_RELAXED);
    if (__builtin_expect(off > sz || len > sz - off || (len == 0 && (gf & (GM_CAP_FREED | GM_CAP_FUNC)) != 0), 0))
        gm_safe_trap_oob(p, c, len, false, file, line, col);
    return c;
}

static inline gm_cap *gm_safe_check_w(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) {
    uint64_t h = p.cap;
    if (__builtin_expect(h == 0, 0)) gm_safe_trap_null(p.ptr, file, line, col);
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = &gm_safe_chunks[idx >> GM_CAP_CHUNK_BITS][idx & GM_CAP_CHUNK_MASK];
    uint64_t gf = __atomic_load_n(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (__builtin_expect(((gf ^ h) & GM_CAP_GEN_MASK) != 0, 0)) gm_safe_trap_uaf(p, len, true, file, line, col);
    uintptr_t off = p.ptr - c->lo;
    size_t sz = __atomic_load_n(&c->w_size, __ATOMIC_RELAXED);
    if (__builtin_expect(off > sz || len > sz - off || (len == 0 && (gf & (GM_CAP_FREED | GM_CAP_FUNC | GM_CAP_READONLY)) != 0), 0))
        gm_safe_trap_oob(p, c, len, true, file, line, col);
    return c;
}

static inline void *gm_safe_check_fn(gm_sptr p, uint64_t expected_sig, const char *file, uint32_t line, uint32_t col) {
    uint64_t h = p.cap;
    if (__builtin_expect(h == 0, 0)) gm_safe_trap_fn(p, "null or forged function pointer", file, line, col);
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = &gm_safe_chunks[idx >> GM_CAP_CHUNK_BITS][idx & GM_CAP_CHUNK_MASK];
    uint64_t gf = __atomic_load_n(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (__builtin_expect(((gf ^ h) & GM_CAP_GEN_MASK) != 0 || (gf & GM_CAP_FUNC) == 0, 0))
        gm_safe_trap_fn(p, "pointer is not a function capability", file, line, col);
    uintptr_t addr = p.ptr & ~GM_PTR_TAG_BIT;
    if (__builtin_expect(addr != c->lo, 0))
        gm_safe_trap_fn(p, "address does not match function entry point", file, line, col);
    if (__builtin_expect(expected_sig != 0 && c->extra != 0 && c->extra != expected_sig, 0))
        gm_safe_trap_fn(p, "function signature mismatch", file, line, col);
    return (void *)addr;
}

static inline gm_sptr gm_safe_load_ptr(gm_sptr src, const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_r(src, sizeof(uintptr_t), file, line, col);
    uintptr_t v;
    size_t off = (size_t)(src.ptr - c->lo);
    if ((src.ptr & (sizeof(uintptr_t) - 1)) == 0) {
        v = __atomic_load_n((const uintptr_t *)src.ptr, __ATOMIC_RELAXED);
    } else {
        memcpy(&v, (const void *)src.ptr, sizeof v);
    }
    uint64_t cap = 0;
    if (__builtin_expect((off & (sizeof(uintptr_t) - 1)) == 0, 1)) {
        uint64_t *aux = __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
        if (aux != NULL) cap = __atomic_load_n(&aux[off / sizeof(uintptr_t)], __ATOMIC_RELAXED);
    }
    return (gm_sptr){v, cap};
}

static inline void gm_safe_store_ptr(gm_sptr dst, gm_sptr v, const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_w(dst, sizeof(uintptr_t), file, line, col);
    if ((dst.ptr & (sizeof(uintptr_t) - 1)) == 0) {
        __atomic_store_n((uintptr_t *)dst.ptr, v.ptr, __ATOMIC_RELAXED);
    } else {
        memcpy((void *)dst.ptr, &v.ptr, sizeof v.ptr);
    }
    size_t off = (size_t)(dst.ptr - c->lo);
    if (__builtin_expect((off & (sizeof(uintptr_t) - 1)) == 0, 1)) {
        if (v.cap != 0) {
            uint64_t *aux = gm_safe_ensure_aux(c);
            __atomic_store_n(&aux[off / sizeof(uintptr_t)], v.cap, __ATOMIC_RELAXED);
        } else {
            uint64_t *aux = __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
            if (aux != NULL) __atomic_store_n(&aux[off / sizeof(uintptr_t)], 0ULL, __ATOMIC_RELAXED);
        }
    } else {
        uint64_t *aux = __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
        if (aux != NULL) gm_safe_clear_aux(aux, off, sizeof(uintptr_t));
    }
}

static inline void gm_safe_load_bytes(gm_sptr src, void *dst, size_t len, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    (void)gm_safe_check_r(src, len, file, line, col);
    memcpy(dst, (const void *)src.ptr, len);
}

static inline void gm_safe_store_bytes(gm_sptr dst, const void *src, size_t len, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    gm_cap *c = gm_safe_check_w(dst, len, file, line, col);
    memcpy((void *)dst.ptr, src, len);
    uint64_t *aux = __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
    if (__builtin_expect(aux != NULL, 0)) gm_safe_clear_aux(aux, (size_t)(dst.ptr - c->lo), len);
}

static inline void gm_safe_memset(gm_sptr dst, int val, size_t len, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    gm_cap *c = gm_safe_check_w(dst, len, file, line, col);
    memset((void *)dst.ptr, val, len);
    uint64_t *aux = __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
    if (__builtin_expect(aux != NULL, 0)) gm_safe_clear_aux(aux, (size_t)(dst.ptr - c->lo), len);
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
    uint64_t *aux = __atomic_load_n(&c->aux, __ATOMIC_ACQUIRE);
    size_t off = (size_t)(p.ptr - c->lo);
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
GM_API size_t gm_format_view(gm_buf *b, uint8_t *scratch, const gm_type *t, gm_sview v, const void **data);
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
GM_API_VAR GM_TLS gm_unwind gm_unw;

/* Runs entry `f` of the program under context `cx` on a thread with a large stack and
 * returns its exit status. */
GM_API int gm_run_main(int (*f)(gm_node *), gm_node *cx);
/* The same for a program that switches fibers: on WASI, that takes the fiber driver at the
 * bottom of the stack (which brings in the code of the switch, see gm_rt.c). */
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
typedef struct { gm_fiber *fiber; uintptr_t epoch; } gm_cont;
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
GM_API_VAR GM_TLS gm_fiber *gm_cur_fiber;   /* the running fiber, or NULL on the thread's stack */
GM_API_VAR GM_TLS uintptr_t gm_stack_limit;        /* of the running stack; 0 if unknown */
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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c23qivcb2qk_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[8]; const void *f56; uint8_t f57[8]; const void *f58; uint8_t f59[8]; const void *f60; uint8_t f61[8]; const void *f62; uint8_t f63[8]; const void *f64; uint8_t f65[8]; const void *f66; uint8_t f67[8]; const void *f68; uint8_t f69[8]; const void *f70; uint8_t f71[8]; const void *f72; uint8_t f73[8]; const void *f74; uint8_t f75[8]; const void *f76; uint8_t f77[8]; const void *f78; uint8_t f79[8]; const void *f80; uint8_t f81[8]; const void *f82; uint8_t f83[8]; const void *f84; uint8_t f85[8]; const void *f86; uint8_t f87[8]; const void *f88; uint8_t f89[8]; const void *f90; uint8_t f91[8]; const void *f92; uint8_t f93[8]; const void *f94; uint8_t f95[8]; const void *f96; uint8_t f97[8]; const void *f98; uint8_t f99[8]; const void *f100; uint8_t f101[8]; const void *f102; uint8_t f103[8]; const void *f104; uint8_t f105[8]; const void *f106; uint8_t f107[8]; const void *f108; uint8_t f109[8]; const void *f110; uint8_t f111[8]; const void *f112; uint8_t f113[8]; const void *f114; uint8_t f115[8]; const void *f116; uint8_t f117[8]; const void *f118; uint8_t f119[8]; const void *f120; uint8_t f121[8]; const void *f122; uint8_t f123[8]; const void *f124; uint8_t f125[8]; const void *f126; uint8_t f127[8]; const void *f128; uint8_t f129[8]; const void *f130; uint8_t f131[8]; const void *f132; uint8_t f133[8]; const void *f134; uint8_t f135[8]; const void *f136; uint8_t f137[8]; const void *f138; uint8_t f139[8]; const void *f140; uint8_t f141[8]; const void *f142; uint8_t f143[8]; const void *f144; uint8_t f145[8]; const void *f146; uint8_t f147[8]; const void *f148; uint8_t f149[8]; const void *f150; uint8_t f151[8]; const void *f152; uint8_t f153[8]; const void *f154; uint8_t f155[8]; const void *f156; uint8_t f157[8]; const void *f158; uint8_t f159[8]; const void *f160; uint8_t f161[8]; const void *f162; uint8_t f163[8]; const void *f164; uint8_t f165[8]; const void *f166; uint8_t f167[8]; const void *f168; uint8_t f169[8]; const void *f170; uint8_t f171[8]; const void *f172; uint8_t f173[8]; const void *f174; uint8_t f175[8]; const void *f176; uint8_t f177[8]; const void *f178; uint8_t f179[8]; const void *f180; uint8_t f181[8]; const void *f182; uint8_t f183[8]; const void *f184; uint8_t f185[8]; const void *f186; uint8_t f187[8]; const void *f188; uint8_t f189[8]; const void *f190; uint8_t f191[8]; const void *f192; uint8_t f193[8]; const void *f194; uint8_t f195[8]; const void *f196; uint8_t f197[8]; const void *f198; uint8_t f199[8]; const void *f200; uint8_t f201[8]; const void *f202; uint8_t f203[8]; const void *f204; uint8_t f205[8]; const void *f206; uint8_t f207[8]; const void *f208; uint8_t f209[8]; const void *f210; uint8_t f211[8]; const void *f212; uint8_t f213[8]; const void *f214; uint8_t f215[8]; const void *f216; uint8_t f217[8]; const void *f218; uint8_t f219[8]; const void *f220; uint8_t f221[8]; const void *f222; uint8_t f223[8]; const void *f224; uint8_t f225[8]; const void *f226; uint8_t f227[8]; const void *f228; uint8_t f229[8]; const void *f230; uint8_t f231[8]; const void *f232; uint8_t f233[8]; const void *f234; uint8_t f235[8]; const void *f236; uint8_t f237[8]; const void *f238; uint8_t f239[8]; const void *f240; uint8_t f241[8]; const void *f242; uint8_t f243[8]; const void *f244; uint8_t f245[8]; const void *f246; uint8_t f247[8]; const void *f248; uint8_t f249[8]; const void *f250; uint8_t f251[8]; const void *f252; uint8_t f253[8]; const void *f254; uint8_t f255[8]; const void *f256; uint8_t f257[8]; const void *f258; uint8_t f259[8]; const void *f260; uint8_t f261[8]; const void *f262; uint8_t f263[8]; const void *f264; uint8_t f265[8]; const void *f266; uint8_t f267[8]; const void *f268; uint8_t f269[8]; const void *f270; uint8_t f271[8]; const void *f272; uint8_t f273[8]; const void *f274; uint8_t f275[8]; const void *f276; uint8_t f277[8]; const void *f278; uint8_t f279[8]; const void *f280; uint8_t f281[8]; const void *f282; uint8_t f283[8]; const void *f284; uint8_t f285[8]; const void *f286; uint8_t f287[8]; const void *f288; uint8_t f289[8]; const void *f290; uint8_t f291[8]; const void *f292; uint8_t f293[8]; const void *f294; uint8_t f295[8]; const void *f296; uint8_t f297[8]; const void *f298; uint8_t f299[8]; const void *f300; uint8_t f301[8]; const void *f302; uint8_t f303[8]; const void *f304; uint8_t f305[8]; const void *f306; uint8_t f307[8]; const void *f308; uint8_t f309[8]; const void *f310; uint8_t f311[8]; const void *f312; uint8_t f313[8]; const void *f314; uint8_t f315[8]; const void *f316; uint8_t f317[8]; const void *f318; uint8_t f319[8]; const void *f320; uint8_t f321[8]; const void *f322; uint8_t f323[8]; const void *f324; uint8_t f325[8]; const void *f326; uint8_t f327[8]; const void *f328; uint8_t f329[8]; const void *f330; uint8_t f331[8]; const void *f332; uint8_t f333[8]; const void *f334; uint8_t f335[8]; const void *f336; uint8_t f337[8]; const void *f338; uint8_t f339[8]; const void *f340; uint8_t f341[8]; const void *f342; uint8_t f343[8]; const void *f344; uint8_t f345[8]; const void *f346; uint8_t f347[8]; const void *f348; uint8_t f349[8]; const void *f350; uint8_t f351[8]; const void *f352; uint8_t f353[8]; const void *f354; uint8_t f355[8]; const void *f356; uint8_t f357[8]; const void *f358; uint8_t f359[8]; const void *f360; uint8_t f361[8]; const void *f362; uint8_t f363[8]; const void *f364; uint8_t f365[8]; const void *f366; uint8_t f367[8]; const void *f368; uint8_t f369[8]; const void *f370; uint8_t f371[8]; const void *f372; uint8_t f373[8]; const void *f374; uint8_t f375[8]; const void *f376; uint8_t f377[8]; const void *f378; uint8_t f379[8]; const void *f380; uint8_t f381[8]; const void *f382; uint8_t f383[8]; const void *f384; uint8_t f385[8]; const void *f386; uint8_t f387[8]; const void *f388; uint8_t f389[8]; const void *f390; uint8_t f391[8]; const void *f392; uint8_t f393[8]; const void *f394; uint8_t f395[8]; const void *f396; uint8_t f397[8]; const void *f398; uint8_t f399[8]; const void *f400; uint8_t f401[8]; const void *f402; uint8_t f403[8]; const void *f404; uint8_t f405[8]; const void *f406; uint8_t f407[8]; const void *f408; uint8_t f409[8]; const void *f410; uint8_t f411[8]; const void *f412; uint8_t f413[8]; const void *f414; uint8_t f415[8]; const void *f416; uint8_t f417[8]; const void *f418; uint8_t f419[8]; const void *f420; uint8_t f421[8]; const void *f422; uint8_t f423[8]; const void *f424; uint8_t f425[8]; const void *f426; uint8_t f427[8]; const void *f428; uint8_t f429[8]; const void *f430; uint8_t f431[8]; const void *f432; uint8_t f433[8]; const void *f434; uint8_t f435[8]; const void *f436; uint8_t f437[8]; const void *f438; uint8_t f439[8]; const void *f440; uint8_t f441[8]; const void *f442; uint8_t f443[8]; const void *f444; uint8_t f445[8]; const void *f446; uint8_t f447[8]; const void *f448; uint8_t f449[8]; const void *f450; uint8_t f451[8]; const void *f452; uint8_t f453[8]; const void *f454; uint8_t f455[8]; const void *f456; uint8_t f457[8]; const void *f458; uint8_t f459[8]; const void *f460; uint8_t f461[8]; const void *f462; uint8_t f463[8]; const void *f464; uint8_t f465[8]; const void *f466; uint8_t f467[8]; const void *f468; uint8_t f469[8]; const void *f470; uint8_t f471[8]; const void *f472; uint8_t f473[8]; const void *f474; uint8_t f475[8]; const void *f476; uint8_t f477[8]; const void *f478; uint8_t f479[8]; const void *f480; uint8_t f481[8]; const void *f482; uint8_t f483[8]; const void *f484; uint8_t f485[8]; const void *f486; uint8_t f487[8]; const void *f488; uint8_t f489[8]; const void *f490; uint8_t f491[8]; const void *f492; uint8_t f493[8]; const void *f494; uint8_t f495[8]; const void *f496; uint8_t f497[8]; const void *f498; uint8_t f499[8]; const void *f500; uint8_t f501[8]; const void *f502; uint8_t f503[8]; const void *f504; uint8_t f505[8]; const void *f506; uint8_t f507[8]; const void *f508; uint8_t f509[8]; const void *f510; uint8_t f511[8]; const void *f512; uint8_t f513[8]; const void *f514; uint8_t f515[8]; const void *f516; uint8_t f517[8]; const void *f518; uint8_t f519[8]; const void *f520; uint8_t f521[8]; const void *f522; uint8_t f523[8]; const void *f524; uint8_t f525[8]; const void *f526; uint8_t f527[8]; const void *f528; uint8_t f529[8]; const void *f530; uint8_t f531[8]; const void *f532; uint8_t f533[8]; const void *f534; uint8_t f535[8]; const void *f536; uint8_t f537[8]; const void *f538; uint8_t f539[8]; const void *f540; uint8_t f541[8]; const void *f542; uint8_t f543[8]; const void *f544; uint8_t f545[8]; const void *f546; uint8_t f547[8]; const void *f548; uint8_t f549[8]; const void *f550; uint8_t f551[8]; const void *f552; uint8_t f553[8]; const void *f554; uint8_t f555[8]; const void *f556; uint8_t f557[8]; const void *f558; uint8_t f559[8]; const void *f560; uint8_t f561[8]; const void *f562; uint8_t f563[8]; const void *f564; uint8_t f565[8]; const void *f566; uint8_t f567[8]; const void *f568; uint8_t f569[8]; const void *f570; uint8_t f571[8]; const void *f572; uint8_t f573[8]; const void *f574; uint8_t f575[8]; const void *f576; uint8_t f577[8]; const void *f578; uint8_t f579[8]; const void *f580; uint8_t f581[8]; const void *f582; uint8_t f583[8]; const void *f584; uint8_t f585[8]; const void *f586; uint8_t f587[8]; const void *f588; uint8_t f589[8]; const void *f590; uint8_t f591[8]; const void *f592; uint8_t f593[8]; const void *f594; uint8_t f595[8]; const void *f596; uint8_t f597[8]; const void *f598; uint8_t f599[8]; const void *f600; uint8_t f601[8]; const void *f602; uint8_t f603[8]; const void *f604; uint8_t f605[8]; const void *f606; uint8_t f607[8]; const void *f608; uint8_t f609[8]; const void *f610; uint8_t f611[8]; const void *f612; uint8_t f613[8]; const void *f614; uint8_t f615[8]; const void *f616; uint8_t f617[8]; const void *f618; uint8_t f619[8]; const void *f620; uint8_t f621[8]; const void *f622; uint8_t f623[8]; const void *f624; uint8_t f625[8]; const void *f626; uint8_t f627[8]; const void *f628; uint8_t f629[8]; const void *f630; uint8_t f631[8]; const void *f632; uint8_t f633[8]; const void *f634; uint8_t f635[8]; const void *f636; uint8_t f637[8]; const void *f638; uint8_t f639[8]; const void *f640; uint8_t f641[8]; const void *f642; uint8_t f643[8]; const void *f644; uint8_t f645[8]; const void *f646; uint8_t f647[8]; const void *f648; uint8_t f649[8]; const void *f650; uint8_t f651[8]; const void *f652; uint8_t f653[8]; const void *f654; uint8_t f655[8]; const void *f656; uint8_t f657[8]; const void *f658; uint8_t f659[8]; const void *f660; uint8_t f661[8]; const void *f662; uint8_t f663[8]; const void *f664; uint8_t f665[8]; const void *f666; uint8_t f667[8]; const void *f668; uint8_t f669[8]; const void *f670; uint8_t f671[8]; const void *f672; uint8_t f673[8]; const void *f674; uint8_t f675[8]; const void *f676; uint8_t f677[8]; const void *f678; uint8_t f679[8]; const void *f680; uint8_t f681[8]; const void *f682; uint8_t f683[8]; const void *f684; uint8_t f685[8]; const void *f686; uint8_t f687[8]; const void *f688; uint8_t f689[8]; const void *f690; uint8_t f691[8]; const void *f692; uint8_t f693[8]; const void *f694; uint8_t f695[8]; const void *f696; uint8_t f697[8]; const void *f698; uint8_t f699[8]; const void *f700; uint8_t f701[8]; const void *f702; uint8_t f703[8]; const void *f704; uint8_t f705[8]; const void *f706; uint8_t f707[8]; const void *f708; uint8_t f709[8]; const void *f710; uint8_t f711[8]; const void *f712; uint8_t f713[8]; const void *f714; uint8_t f715[8]; const void *f716; uint8_t f717[8]; const void *f718; uint8_t f719[8]; const void *f720; uint8_t f721[8]; const void *f722; uint8_t f723[8]; const void *f724; uint8_t f725[8]; const void *f726; uint8_t f727[8]; const void *f728; uint8_t f729[8]; const void *f730; uint8_t f731[8]; const void *f732; uint8_t f733[8]; const void *f734; uint8_t f735[8]; const void *f736; uint8_t f737[8]; const void *f738; uint8_t f739[8]; const void *f740; uint8_t f741[8]; const void *f742; uint8_t f743[8]; const void *f744; uint8_t f745[8]; const void *f746; uint8_t f747[8]; const void *f748; uint8_t f749[8]; const void *f750; uint8_t f751[8]; const void *f752; uint8_t f753[8]; const void *f754; uint8_t f755[8]; const void *f756; uint8_t f757[8]; const void *f758; uint8_t f759[8]; const void *f760; uint8_t f761[8]; const void *f762; uint8_t f763[8]; const void *f764; uint8_t f765[8]; const void *f766; uint8_t f767[8]; const void *f768; uint8_t f769[8]; const void *f770; uint8_t f771[8]; const void *f772; uint8_t f773[8]; const void *f774; uint8_t f775[8]; const void *f776; uint8_t f777[8]; const void *f778; uint8_t f779[8]; const void *f780; uint8_t f781[8]; const void *f782; uint8_t f783[8]; const void *f784; uint8_t f785[8]; const void *f786; uint8_t f787[8]; const void *f788; uint8_t f789[8]; const void *f790; uint8_t f791[8]; const void *f792; uint8_t f793[8]; const void *f794; uint8_t f795[8]; const void *f796; uint8_t f797[8]; const void *f798; uint8_t f799[8]; const void *f800; uint8_t f801[8]; const void *f802; uint8_t f803[8]; const void *f804; uint8_t f805[8]; const void *f806; uint8_t f807[8]; const void *f808; uint8_t f809[8]; } gm_c366r6t0122_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c4i68jc4bv0_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_c8tck9qi6pl_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cdgbrlsjvrb_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; } gm_cq1lnrajb0n_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_crqb3tjd618_t;
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k0gn7sac5pt_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k110umq8hn4_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1ci04hg3pd_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k2djsb24bdu_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3iblj1j3pp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4rppo6gvcb_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k6npgb58vg9_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kbu3o43jr57_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kcdn8q7rsvc_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kcsgamibg8t_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdkv6b6ft37_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kf24ji180ne_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kihs3be4rv6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kl5b02juaoa_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klg5tq04n5s_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmkb6hbaqj6_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmt37v6m84f_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_knvhkf6cslq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kp550dhuma7_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kptpc7q7hc4_t;
typedef struct { const void *f0; uint8_t f1[16]; } gm_kr85ffi32os_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ksdcjqjfqsj_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktbnd3fuoao_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { int64_t f0; } gm_tm98ap4112hee;
typedef struct { uint8_t f0; uint8_t p1[3]; union { int32_t v0; } f1; } gm_toe5fmr3vvf4d;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; int32_t v1; } f1; } gm_tsoiri44d0i6q;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; gm_tm98ap4112hee v1; } f1; } gm_t62ebbi2i5rkd;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_toe5fmr3vvf4d v0; uint64_t v1; } f1; } gm_thf5kr0is9u9i;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; gm_tsoiri44d0i6q v1; } f1; } gm_tlmjd3nndlf3r;
_Static_assert(sizeof(gm_tm98ap4112hee) == 8 && _Alignof(gm_tm98ap4112hee) == 8 && offsetof(gm_tm98ap4112hee, f0) == 0, "layout of `File`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
_Static_assert(sizeof(gm_toe5fmr3vvf4d) == 8 && _Alignof(gm_toe5fmr3vvf4d) == 4 && offsetof(gm_toe5fmr3vvf4d, f0) == 0 && offsetof(gm_toe5fmr3vvf4d, f1) == 4, "layout of `IoError`");
typedef struct { gm_tsoiri44d0i6q f0; uint8_t f1; uint8_t pe[3]; } gm_tqnlpelep1582;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tsoiri44d0i6q) == 8 && _Alignof(gm_tsoiri44d0i6q) == 4 && offsetof(gm_tsoiri44d0i6q, f0) == 0 && offsetof(gm_tsoiri44d0i6q, f1) == 4, "layout of `ExitStatus`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; } f1; } gm_ttln0d0hd70en;
_Static_assert(sizeof(gm_t62ebbi2i5rkd) == 16 && _Alignof(gm_t62ebbi2i5rkd) == 8 && offsetof(gm_t62ebbi2i5rkd, f0) == 0 && offsetof(gm_t62ebbi2i5rkd, f1) == 8, "layout of `IoError!File`");
typedef struct { gm_b16_8 f0; gm_th2lqbo77pvsc f1; } gm_t6ok5tvcjc200;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thf5kr0is9u9i) == 16 && _Alignof(gm_thf5kr0is9u9i) == 8 && offsetof(gm_thf5kr0is9u9i, f0) == 0 && offsetof(gm_thf5kr0is9u9i, f1) == 8, "layout of `IoError!usize`");
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t p2[7]; gm_b16_8 f2; gm_th2lqbo77pvsc f3; } gm_tl5cuhjfnc4cr;
_Static_assert(sizeof(gm_tlmjd3nndlf3r) == 12 && _Alignof(gm_tlmjd3nndlf3r) == 4 && offsetof(gm_tlmjd3nndlf3r, f0) == 0 && offsetof(gm_tlmjd3nndlf3r, f1) == 4, "layout of `IoError!ExitStatus`");
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
_Static_assert(sizeof(gm_tqnlpelep1582) == 12 && _Alignof(gm_tqnlpelep1582) == 4 && offsetof(gm_tqnlpelep1582, f0) == 0 && offsetof(gm_tqnlpelep1582, f1) == 8, "layout of `?ExitStatus`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_toe5fmr3vvf4d v0; gm_tqnlpelep1582 v1; } f1; } gm_tr6norheal11n;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ttln0d0hd70en) == 12 && _Alignof(gm_ttln0d0hd70en) == 4 && offsetof(gm_ttln0d0hd70en, f0) == 0 && offsetof(gm_ttln0d0hd70en, f1) == 4, "layout of `IoError!()`");
typedef struct { uint32_t f0; uint32_t f1; gm_toceffb697p0u f2; } gm_tu6ladb6432hk;
_Static_assert(sizeof(gm_t6ok5tvcjc200) == 40 && _Alignof(gm_t6ok5tvcjc200) == 8 && offsetof(gm_t6ok5tvcjc200, f0) == 0 && offsetof(gm_t6ok5tvcjc200, f1) == 16, "layout of `Key`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_t6ok5tvcjc200 f1; } gm_t8scu1osgcra5;
typedef struct { gm_tl5cuhjfnc4cr f0; gm_tl874t2atnlh3 f1; uint32_t f2; uint32_t f3; uint8_t pe[4]; } gm_tfgiovingnnea;
_Static_assert(sizeof(gm_tl5cuhjfnc4cr) == 64 && _Alignof(gm_tl5cuhjfnc4cr) == 8 && offsetof(gm_tl5cuhjfnc4cr, f0) == 0 && offsetof(gm_tl5cuhjfnc4cr, f1) == 16 && offsetof(gm_tl5cuhjfnc4cr, f2) == 24 && offsetof(gm_tl5cuhjfnc4cr, f3) == 40, "layout of `Item`");
_Static_assert(sizeof(gm_tr6norheal11n) == 16 && _Alignof(gm_tr6norheal11n) == 4 && offsetof(gm_tr6norheal11n, f0) == 0 && offsetof(gm_tr6norheal11n, f1) == 4, "layout of `IoError!?ExitStatus`");
_Static_assert(sizeof(gm_tu6ladb6432hk) == 24 && _Alignof(gm_tu6ladb6432hk) == 4 && offsetof(gm_tu6ladb6432hk, f0) == 0 && offsetof(gm_tu6ladb6432hk, f1) == 4 && offsetof(gm_tu6ladb6432hk, f2) == 8, "layout of `Narrowest`");
_Static_assert(sizeof(gm_t8scu1osgcra5) == 56 && _Alignof(gm_t8scu1osgcra5) == 8 && offsetof(gm_t8scu1osgcra5, f0) == 0 && offsetof(gm_t8scu1osgcra5, f1) == 16, "layout of `HoverResult`");
_Static_assert(sizeof(gm_tfgiovingnnea) == 88 && _Alignof(gm_tfgiovingnnea) == 8 && offsetof(gm_tfgiovingnnea, f0) == 0 && offsetof(gm_tfgiovingnnea, f1) == 64 && offsetof(gm_tfgiovingnnea, f2) == 76 && offsetof(gm_tfgiovingnnea, f3) == 80, "layout of `LocalScope`");
struct gm_fr_declared_at_31b77n7 {
    gm_frame h;
    gm_tu6ladb6432hk l3; /* n */
    gm_closure l4; /* consider */
    gm_tfgiovingnnea l10; /* sc */
    gm_toceffb697p0u ret;
    gm_b0_1 w2;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_for_body_5cjd9cq {
    gm_frame h;
    gm_t8scu1osgcra5 l0; /* <item> */
    gm_t8scu1osgcra5 l1; /* kv */
    gm_b0_1 ret;
};
struct gm_fr_for_body_nn16jt1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_member_names_17el54k {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
    gm_b0_1 w0;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
gm_t3mf58gv9kf3n gm_dt3vv13rje3f_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dt3vv13rje3f_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
gm_t62ebbi2i5rkd gm_dt48fi57divu_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1, const void * a2);
gm_thf5kr0is9u9i gm_dt48fi57divu_1(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_b0_1 gm_dt48fi57divu_2(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
void gm_dt48fi57divu_3(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1, gm_b16_8 a2);
gm_tlmjd3nndlf3r gm_dt48fi57divu_4(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_tr6norheal11n gm_dt48fi57divu_5(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
gm_ttln0d0hd70en gm_dt48fi57divu_6(void *env, gm_node *cx, gm_node *inst, gm_tm98ap4112hee a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_5cjd9cq(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_h9in7ki_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_nn16jt1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_pu3gp6f(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
extern const uint8_t gm_c04b63k7q71[12] __attribute__((aligned(1)));
extern const uint8_t gm_c0595i964hp[17] __attribute__((aligned(1)));
extern const uint8_t gm_c05lr2re1fu[18] __attribute__((aligned(1)));
extern const uint8_t gm_c05mu9tuona[15] __attribute__((aligned(1)));
extern const uint8_t gm_c07d4dqa8rp[11] __attribute__((aligned(1)));
extern const uint8_t gm_c08nj74isec[14] __attribute__((aligned(1)));
extern const uint8_t gm_c095154pcob[15] __attribute__((aligned(1)));
extern const uint8_t gm_c0ikv5r68mf[18] __attribute__((aligned(1)));
extern const uint8_t gm_c0meb6sd3t0[13] __attribute__((aligned(1)));
extern const uint8_t gm_c0o34b4dluq[10] __attribute__((aligned(1)));
extern const uint8_t gm_c0oks327osr[10] __attribute__((aligned(1)));
extern const uint8_t gm_c0qs2s3sogv[15] __attribute__((aligned(1)));
extern const uint8_t gm_c0sht7povnf[12] __attribute__((aligned(1)));
extern const uint8_t gm_c0uds5em6s9[11] __attribute__((aligned(1)));
extern const uint8_t gm_c10ruurbv7t[10] __attribute__((aligned(1)));
extern const uint8_t gm_c134j7fd34o[12] __attribute__((aligned(1)));
extern const uint8_t gm_c1acjk88bp8[46] __attribute__((aligned(1)));
extern const uint8_t gm_c1cnfh42kke[21] __attribute__((aligned(1)));
extern const uint8_t gm_c1j57n0190m[12] __attribute__((aligned(1)));
extern const uint8_t gm_c1m49utf476[4] __attribute__((aligned(1)));
extern const uint8_t gm_c1t0q1p1b6a[14] __attribute__((aligned(1)));
extern const uint8_t gm_c1t52r46kn8[15] __attribute__((aligned(1)));
extern const uint8_t gm_c203v2nnpm7[11] __attribute__((aligned(1)));
extern const uint8_t gm_c238on222ql[13] __attribute__((aligned(1)));
extern const gm_c23qivcb2qk_t gm_c23qivcb2qk[1] __attribute__((aligned(8)));
extern const uint8_t gm_c23ubrpmonq[5] __attribute__((aligned(1)));
extern const uint8_t gm_c257tqod3h8[13] __attribute__((aligned(1)));
extern const uint8_t gm_c25kmt7isg5[10] __attribute__((aligned(1)));
extern const uint8_t gm_c2ebcullicr[10] __attribute__((aligned(1)));
extern const uint8_t gm_c2h53ll3r7c[14] __attribute__((aligned(1)));
extern const uint8_t gm_c2lef5c7lpr[16] __attribute__((aligned(1)));
extern const uint8_t gm_c2lg5kc93km[14] __attribute__((aligned(1)));
extern const uint8_t gm_c2pgnmr38k4[4] __attribute__((aligned(1)));
extern const uint8_t gm_c2qrvc9nf65[9] __attribute__((aligned(1)));
extern const uint8_t gm_c2r802u85cf[13] __attribute__((aligned(1)));
extern const uint8_t gm_c2s5lc0om79[14] __attribute__((aligned(1)));
extern const uint8_t gm_c30oan5kmei[14] __attribute__((aligned(1)));
extern const gm_c366r6t0122_t gm_c366r6t0122[1] __attribute__((aligned(8)));
extern const uint8_t gm_c38odbpsori[19] __attribute__((aligned(1)));
extern const uint8_t gm_c38t245tvct[4] __attribute__((aligned(1)));
extern const uint8_t gm_c39mmi7mn1r[12] __attribute__((aligned(1)));
extern const uint8_t gm_c3aau7hto23[11] __attribute__((aligned(1)));
extern const uint8_t gm_c3ajh4plpnf[9] __attribute__((aligned(1)));
extern const uint8_t gm_c3b66huh167[150] __attribute__((aligned(1)));
extern const uint8_t gm_c3bbiupctln[11] __attribute__((aligned(1)));
extern const uint8_t gm_c3db2uv0slg[13] __attribute__((aligned(1)));
extern const uint8_t gm_c3dhsa88avp[23] __attribute__((aligned(1)));
extern const uint8_t gm_c3ff2or0vbs[15] __attribute__((aligned(1)));
extern const uint8_t gm_c3hkelu4fhk[13] __attribute__((aligned(1)));
extern const uint8_t gm_c3jme5rro6g[16] __attribute__((aligned(1)));
extern const uint8_t gm_c3ll5v2ds5d[13] __attribute__((aligned(1)));
extern const uint8_t gm_c41lmoprf0d[15] __attribute__((aligned(1)));
extern const uint8_t gm_c42rspkso75[20] __attribute__((aligned(1)));
extern const uint8_t gm_c45u3vlbqm0[8] __attribute__((aligned(1)));
extern const uint8_t gm_c4643e2rh1o[15] __attribute__((aligned(1)));
extern const uint8_t gm_c46jv6lnh88[19] __attribute__((aligned(1)));
extern const uint8_t gm_c4a01gn0kg5[10] __attribute__((aligned(1)));
extern const uint8_t gm_c4d48bkjgjj[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4d8h2b82ul[13] __attribute__((aligned(1)));
extern const uint8_t gm_c4f9actohni[8] __attribute__((aligned(1)));
extern const uint8_t gm_c4fkuhno2go[11] __attribute__((aligned(1)));
extern const uint8_t gm_c4hja4a9c3g[23] __attribute__((aligned(1)));
extern const gm_c4i68jc4bv0_t gm_c4i68jc4bv0[1] __attribute__((aligned(8)));
extern const uint8_t gm_c4oqes55hac[11] __attribute__((aligned(1)));
extern const uint8_t gm_c4qf6ovkotu[7] __attribute__((aligned(1)));
extern const uint8_t gm_c4qpvcvf524[14] __attribute__((aligned(1)));
extern const uint8_t gm_c4sh0ifieab[16] __attribute__((aligned(1)));
extern const uint8_t gm_c4sjjn4tbqr[13] __attribute__((aligned(1)));
extern const uint8_t gm_c4v8nksdc6e[16] __attribute__((aligned(1)));
extern const uint8_t gm_c5243drugg1[21] __attribute__((aligned(1)));
extern const uint8_t gm_c52sk7dj9ue[14] __attribute__((aligned(1)));
extern const uint8_t gm_c56aucdvsfl[2] __attribute__((aligned(1)));
extern const uint8_t gm_c570bgj31s2[2] __attribute__((aligned(1)));
extern const uint8_t gm_c578jomkip6[13] __attribute__((aligned(1)));
extern const uint8_t gm_c57fsvjgfml[23] __attribute__((aligned(1)));
extern const uint8_t gm_c5g6bh5rjlf[14] __attribute__((aligned(1)));
extern const uint8_t gm_c5hpl1hlrim[8] __attribute__((aligned(1)));
extern const uint8_t gm_c5jlmhee30g[12] __attribute__((aligned(1)));
extern const uint8_t gm_c5k0ejh04an[16] __attribute__((aligned(1)));
extern const uint8_t gm_c5n7aboievc[7] __attribute__((aligned(1)));
extern const uint8_t gm_c5orh3c3snp[7] __attribute__((aligned(1)));
extern const uint8_t gm_c5rlniov24k[12] __attribute__((aligned(1)));
extern const uint8_t gm_c5sm4ii1em6[14] __attribute__((aligned(1)));
extern const uint8_t gm_c5ujdkjqfjj[15] __attribute__((aligned(1)));
extern const uint8_t gm_c5vd8j1fp5d[18] __attribute__((aligned(1)));
extern const uint8_t gm_c61bgs8ea9b[12] __attribute__((aligned(1)));
extern const uint8_t gm_c62ff0gck18[13] __attribute__((aligned(1)));
extern const uint8_t gm_c62sev3r509[1] __attribute__((aligned(1)));
extern const uint8_t gm_c63pncd80ni[10] __attribute__((aligned(1)));
extern const uint8_t gm_c69g34cdunj[7] __attribute__((aligned(1)));
extern const uint8_t gm_c6alv6uv4kf[14] __attribute__((aligned(1)));
extern const uint8_t gm_c6au17db77u[7] __attribute__((aligned(1)));
extern const uint8_t gm_c6diek9ccnh[10] __attribute__((aligned(1)));
extern const uint8_t gm_c6ijq6qvq42[10] __attribute__((aligned(1)));
extern const uint8_t gm_c6jkio69mfr[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6kld4ulq0f[20] __attribute__((aligned(1)));
extern const uint8_t gm_c6kp6hpk2a9[13] __attribute__((aligned(1)));
extern const uint8_t gm_c6m8v8ovama[14] __attribute__((aligned(1)));
extern const uint8_t gm_c6si0af7ovf[17] __attribute__((aligned(1)));
extern const uint8_t gm_c6tlbi59l5u[14] __attribute__((aligned(1)));
extern const uint8_t gm_c6tree4ndtq[7] __attribute__((aligned(1)));
extern const uint8_t gm_c6u16tfpidg[10] __attribute__((aligned(1)));
extern const uint8_t gm_c6u58inud9f[14] __attribute__((aligned(1)));
extern const uint8_t gm_c7167246mac[5] __attribute__((aligned(1)));
extern const uint8_t gm_c71p7q4nslo[11] __attribute__((aligned(1)));
extern const uint8_t gm_c74e2elfbk9[14] __attribute__((aligned(1)));
extern const uint8_t gm_c74gaujo8gd[12] __attribute__((aligned(1)));
extern const uint8_t gm_c76quc0kh65[9] __attribute__((aligned(1)));
extern const uint8_t gm_c7gfij120n5[16] __attribute__((aligned(1)));
extern const uint8_t gm_c7h8q65s7l3[20] __attribute__((aligned(1)));
extern const uint8_t gm_c7hrmpt0lva[10] __attribute__((aligned(1)));
extern const uint8_t gm_c7k2o7e3uv7[3] __attribute__((aligned(1)));
extern const uint8_t gm_c7mlrb441nd[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7s8ra8m3k6[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7u1to52tqh[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7vtf6vlv0a[14] __attribute__((aligned(1)));
extern const uint8_t gm_c81h6jchf8f[8] __attribute__((aligned(1)));
extern const uint8_t gm_c826s9n0er5[13] __attribute__((aligned(1)));
extern const uint8_t gm_c82m8trer6h[6] __attribute__((aligned(1)));
extern const uint8_t gm_c83u52qqb3v[11] __attribute__((aligned(1)));
extern const uint8_t gm_c84thasg6uu[15] __attribute__((aligned(1)));
extern const uint8_t gm_c85fr3ek2ob[12] __attribute__((aligned(1)));
extern const uint8_t gm_c85i34fcals[11] __attribute__((aligned(1)));
extern const uint8_t gm_c871ajokb6c[10] __attribute__((aligned(1)));
extern const uint8_t gm_c8anr3qu9ks[42] __attribute__((aligned(1)));
extern const uint8_t gm_c8bbbc009ga[16] __attribute__((aligned(1)));
extern const uint8_t gm_c8eg8klngcv[16] __attribute__((aligned(1)));
extern const uint8_t gm_c8fcl4afv3p[8] __attribute__((aligned(1)));
extern const uint8_t gm_c8ldt4ggbqk[11] __attribute__((aligned(1)));
extern const uint8_t gm_c8lries3c2a[1442] __attribute__((aligned(1)));
extern const uint8_t gm_c8n2snqh7oa[7] __attribute__((aligned(1)));
extern const uint8_t gm_c8q3ufmgi1g[9] __attribute__((aligned(1)));
extern const uint8_t gm_c8stmj3lla6[12] __attribute__((aligned(1)));
extern const uint8_t gm_c8t8gjg10fu[13] __attribute__((aligned(1)));
extern const gm_c8tck9qi6pl_t gm_c8tck9qi6pl[1] __attribute__((aligned(8)));
extern const uint8_t gm_c8up2hq9p77[12] __attribute__((aligned(1)));
extern const uint8_t gm_c90nlp6169j[1] __attribute__((aligned(1)));
extern const uint8_t gm_c92c4d2fdus[24] __attribute__((aligned(1)));
extern const uint8_t gm_c98ej52bt0t[6] __attribute__((aligned(1)));
extern const uint8_t gm_c98rvms52ts[6] __attribute__((aligned(1)));
extern const uint8_t gm_c99sknsfnts[12] __attribute__((aligned(1)));
extern const uint8_t gm_c9a6rnn2hn4[15] __attribute__((aligned(1)));
extern const uint8_t gm_c9f4lq4t7vf[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9hq8lnnvs9[11] __attribute__((aligned(1)));
extern const uint8_t gm_c9jbdg1m7o3[12] __attribute__((aligned(1)));
extern const uint8_t gm_c9jtph8kvpf[17] __attribute__((aligned(1)));
extern const uint8_t gm_c9kd44f3ei4[12] __attribute__((aligned(1)));
extern const uint8_t gm_c9q58f0jo7m[14] __attribute__((aligned(1)));
extern const uint8_t gm_c9smt58mcql[5] __attribute__((aligned(1)));
extern const uint8_t gm_ca00lbkq8a6[39] __attribute__((aligned(1)));
extern const uint8_t gm_ca2h1snj7eb[12] __attribute__((aligned(1)));
extern const uint8_t gm_ca3biv4uaeg[16] __attribute__((aligned(1)));
extern const uint8_t gm_ca6gg8rcvd4[9] __attribute__((aligned(1)));
extern const uint8_t gm_ca9acv9vqlk[6] __attribute__((aligned(1)));
extern const uint8_t gm_ca9bcg6961o[16] __attribute__((aligned(16)));
extern const uint8_t gm_cacgooep6js[23] __attribute__((aligned(1)));
extern const uint8_t gm_cacotsgbf6n[15] __attribute__((aligned(1)));
extern const uint8_t gm_cadrn6mrm0n[16] __attribute__((aligned(1)));
extern const uint8_t gm_cakqc479bg1[10] __attribute__((aligned(1)));
extern const uint8_t gm_cap3k8n2gtr[11] __attribute__((aligned(1)));
extern const uint8_t gm_caqhj247ors[24] __attribute__((aligned(1)));
extern const uint8_t gm_carc902ajhb[16] __attribute__((aligned(1)));
extern const uint8_t gm_cb29vqq0cd5[11] __attribute__((aligned(1)));
extern const uint8_t gm_cb2mik0mvc7[13] __attribute__((aligned(1)));
extern const uint8_t gm_cb7lacebfik[14] __attribute__((aligned(1)));
extern const uint8_t gm_cbb676v2r3l[7] __attribute__((aligned(1)));
extern const uint8_t gm_cbbqdhe0ksb[7] __attribute__((aligned(1)));
extern const uint8_t gm_cbcum3bnni3[20] __attribute__((aligned(1)));
extern const uint8_t gm_cbdrtkvqtkm[12] __attribute__((aligned(1)));
extern const uint8_t gm_cbfdknpnjjs[14] __attribute__((aligned(1)));
extern const uint8_t gm_cbgcbcgjb8q[16] __attribute__((aligned(1)));
extern const uint8_t gm_cbikseq3l6t[13] __attribute__((aligned(1)));
extern const uint8_t gm_cbjbav8de14[18] __attribute__((aligned(1)));
extern const uint8_t gm_cbjqevgjtvh[10] __attribute__((aligned(1)));
extern const uint8_t gm_cbmkdu8jbdp[14] __attribute__((aligned(1)));
extern const uint8_t gm_cbp93q8v648[15] __attribute__((aligned(1)));
extern const uint8_t gm_cbt7geuvcis[3] __attribute__((aligned(1)));
extern const uint8_t gm_cc2i6om84oi[14] __attribute__((aligned(1)));
extern const uint8_t gm_cc3rt1ic0jr[13] __attribute__((aligned(1)));
extern const uint8_t gm_cc5cujrkfj9[16] __attribute__((aligned(1)));
extern const uint8_t gm_cc7987j6kar[17] __attribute__((aligned(1)));
extern const uint8_t gm_ccbr9v7nacj[7] __attribute__((aligned(1)));
extern const uint8_t gm_cccbckc4etd[14] __attribute__((aligned(1)));
extern const uint8_t gm_ccp51pdh5cb[15] __attribute__((aligned(1)));
extern const uint8_t gm_ccqi2tpeuqn[112] __attribute__((aligned(1)));
extern const uint8_t gm_ccvd6nn89vj[7] __attribute__((aligned(1)));
extern const uint8_t gm_cd3gcmr36i6[19] __attribute__((aligned(1)));
extern const uint8_t gm_cd61tldhaja[10] __attribute__((aligned(1)));
extern const uint8_t gm_cdfr6mtekf1[13] __attribute__((aligned(1)));
extern const gm_cdgbrlsjvrb_t gm_cdgbrlsjvrb[1] __attribute__((aligned(8)));
extern const uint8_t gm_cdgdlo30jjt[13] __attribute__((aligned(1)));
extern const uint8_t gm_cdmg1vu8t5t[17] __attribute__((aligned(1)));
extern const uint8_t gm_cdo119ra5j3[20] __attribute__((aligned(1)));
extern const uint8_t gm_cdoua65vl1s[15] __attribute__((aligned(1)));
extern const uint8_t gm_cdqv37qaa18[14] __attribute__((aligned(1)));
extern const uint8_t gm_cds98g8u8t0[9] __attribute__((aligned(1)));
extern const uint8_t gm_cdukhmp3crr[9] __attribute__((aligned(1)));
extern const uint8_t gm_cdus6h57brk[6] __attribute__((aligned(1)));
extern const uint8_t gm_ce4ihd9dmia[17] __attribute__((aligned(1)));
extern const uint8_t gm_ce4ne8q6v48[10] __attribute__((aligned(1)));
extern const uint8_t gm_ce60r8slpr0[11] __attribute__((aligned(1)));
extern const uint8_t gm_ceapah3fa71[12] __attribute__((aligned(1)));
extern const uint8_t gm_cec2g3bv38p[7] __attribute__((aligned(1)));
extern const uint8_t gm_cecg5isk61t[13] __attribute__((aligned(1)));
extern const uint8_t gm_ceg3i1f6gu8[15] __attribute__((aligned(1)));
extern const uint8_t gm_ceght0boqas[17] __attribute__((aligned(1)));
extern const uint8_t gm_cej1cnkkirt[12] __attribute__((aligned(1)));
extern const uint8_t gm_cejjqo8og4p[11] __attribute__((aligned(1)));
extern const uint8_t gm_cek88r8cr9l[5] __attribute__((aligned(1)));
extern const uint8_t gm_cesm14gq4bu[7] __attribute__((aligned(1)));
extern const uint8_t gm_cethr1eteqb[13] __attribute__((aligned(1)));
extern const uint8_t gm_cevihuk4qme[24] __attribute__((aligned(1)));
extern const uint8_t gm_cf3d7ajio0o[19] __attribute__((aligned(1)));
extern const uint8_t gm_cf43he6s9c4[3] __attribute__((aligned(1)));
extern const uint8_t gm_cf70gmk799g[15] __attribute__((aligned(1)));
extern const uint8_t gm_cf7pk1osbs1[11] __attribute__((aligned(1)));
extern const uint8_t gm_cfanpemtive[11] __attribute__((aligned(1)));
extern const uint8_t gm_cfbi9e3ro3h[13] __attribute__((aligned(1)));
extern const uint8_t gm_cfe77gs145a[17] __attribute__((aligned(1)));
extern const uint8_t gm_cff8jblfus6[11] __attribute__((aligned(1)));
extern const uint8_t gm_cfg7rnpfaii[7] __attribute__((aligned(1)));
extern const uint8_t gm_cfhcj0skuhf[18] __attribute__((aligned(1)));
extern const uint8_t gm_cfj2cvp0vvo[14] __attribute__((aligned(1)));
extern const uint8_t gm_cfjie0vfuau[14] __attribute__((aligned(1)));
extern const uint8_t gm_cflv76aprdh[16] __attribute__((aligned(1)));
extern const uint8_t gm_cfmksd5e1go[9] __attribute__((aligned(1)));
extern const uint8_t gm_cfo894sstvn[15] __attribute__((aligned(1)));
extern const uint8_t gm_cfpbie20fss[16] __attribute__((aligned(1)));
extern const uint8_t gm_cfunat6lk7l[11] __attribute__((aligned(1)));
extern const uint8_t gm_cfvpsbnq1hf[15] __attribute__((aligned(1)));
extern const uint8_t gm_cg2gm9ndqso[4] __attribute__((aligned(1)));
extern const uint8_t gm_cg4mq03kkbe[6] __attribute__((aligned(1)));
extern const uint8_t gm_cga37fdnf9v[11] __attribute__((aligned(1)));
extern const uint8_t gm_cghoqn1mu0q[9] __attribute__((aligned(1)));
extern const uint8_t gm_cgik6jt97k1[17] __attribute__((aligned(1)));
extern const uint8_t gm_cgmthqm4k28[4] __attribute__((aligned(1)));
extern const uint8_t gm_cgot0mrje50[20] __attribute__((aligned(1)));
extern const uint8_t gm_cgpd92730f7[12] __attribute__((aligned(1)));
extern const uint8_t gm_cgroq8f4af5[9] __attribute__((aligned(1)));
extern const uint8_t gm_cgsjau30liv[12] __attribute__((aligned(1)));
extern const uint8_t gm_ch037afqg9e[8] __attribute__((aligned(1)));
extern const uint8_t gm_ch6ebmtht4s[7] __attribute__((aligned(1)));
extern const uint8_t gm_chavfkuvm3p[12] __attribute__((aligned(1)));
extern const uint8_t gm_chb79lcjctl[16] __attribute__((aligned(1)));
extern const uint8_t gm_chf8dvhc1ii[7] __attribute__((aligned(1)));
extern const uint8_t gm_chf8f66jhe1[10] __attribute__((aligned(1)));
extern const uint8_t gm_chhigek9st0[23] __attribute__((aligned(1)));
extern const uint8_t gm_chhmnuagu26[12] __attribute__((aligned(1)));
extern const uint8_t gm_chijkkb9v7j[24] __attribute__((aligned(1)));
extern const uint8_t gm_chl22eh39f0[14] __attribute__((aligned(1)));
extern const uint8_t gm_cho483af6bf[16] __attribute__((aligned(1)));
extern const uint8_t gm_chp53488rr8[12] __attribute__((aligned(1)));
extern const uint8_t gm_chri9chthqr[9] __attribute__((aligned(1)));
extern const uint8_t gm_chstft6ovlg[14] __attribute__((aligned(1)));
extern const uint8_t gm_chttgijp1sl[15] __attribute__((aligned(1)));
extern const uint8_t gm_chuau05jtgl[11] __attribute__((aligned(1)));
extern const uint8_t gm_chvpbn3c6ol[14] __attribute__((aligned(1)));
extern const uint8_t gm_ci0m8pkfv0i[5] __attribute__((aligned(1)));
extern const uint8_t gm_ci4saedfvm6[18] __attribute__((aligned(1)));
extern const uint8_t gm_ci5l4ka5bmn[14] __attribute__((aligned(1)));
extern const uint8_t gm_ci6svdtbee4[11] __attribute__((aligned(1)));
extern const uint8_t gm_cibj24dglm2[5] __attribute__((aligned(1)));
extern const uint8_t gm_cie17hi13a7[4] __attribute__((aligned(1)));
extern const uint8_t gm_cinbcrr4hpk[13] __attribute__((aligned(1)));
extern const uint8_t gm_ciom30bi8n5[15] __attribute__((aligned(1)));
extern const uint8_t gm_ciqko37gl9c[7] __attribute__((aligned(1)));
extern const uint8_t gm_ciu2pmjaram[7] __attribute__((aligned(1)));
extern const uint8_t gm_cj0ila2gn56[14] __attribute__((aligned(1)));
extern const uint8_t gm_cj255hk7016[12] __attribute__((aligned(1)));
extern const uint8_t gm_cj36gu1di7g[12] __attribute__((aligned(1)));
extern const uint8_t gm_cj6a38i5mck[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjairua77dj[19] __attribute__((aligned(1)));
extern const uint8_t gm_cjcnec1jfbd[9] __attribute__((aligned(1)));
extern const uint8_t gm_cje2hnt22iq[15] __attribute__((aligned(1)));
extern const uint8_t gm_cjgbo7pf7l2[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjl0krmt5b6[16] __attribute__((aligned(1)));
extern const uint8_t gm_cjm0djhcng2[12] __attribute__((aligned(1)));
extern const uint8_t gm_cjmmsq5vr92[18] __attribute__((aligned(1)));
extern const uint8_t gm_cjo6gin5ggg[8] __attribute__((aligned(1)));
extern const uint8_t gm_cjpf1cujtt3[15] __attribute__((aligned(1)));
extern const uint8_t gm_cjrgehlgmj3[14] __attribute__((aligned(1)));
extern const uint8_t gm_cjt5ooqge36[14] __attribute__((aligned(1)));
extern const uint8_t gm_ck58ppsf3cf[11] __attribute__((aligned(1)));
extern const uint8_t gm_ck84am9858f[19] __attribute__((aligned(1)));
extern const uint8_t gm_ck8pun5h44v[7] __attribute__((aligned(1)));
extern const uint8_t gm_ck97hpn5qta[19] __attribute__((aligned(1)));
extern const uint8_t gm_ckdlv1rb10m[10] __attribute__((aligned(1)));
extern const uint8_t gm_cke5fo0hhcv[13] __attribute__((aligned(1)));
extern const uint8_t gm_cke9f8odt2r[22] __attribute__((aligned(1)));
extern const uint8_t gm_ckgsrth1c8u[9] __attribute__((aligned(1)));
extern const uint8_t gm_ckj981c3iv6[16] __attribute__((aligned(1)));
extern const uint8_t gm_ckminr7rtjm[13] __attribute__((aligned(1)));
extern const uint8_t gm_cku5pq1r5qt[13] __attribute__((aligned(1)));
extern const uint8_t gm_cl1653q3euc[16] __attribute__((aligned(1)));
extern const uint8_t gm_cl1rbn7o2ep[10] __attribute__((aligned(1)));
extern const uint8_t gm_cl2dsotptsn[13] __attribute__((aligned(1)));
extern const uint8_t gm_cl52c4gq4cg[17] __attribute__((aligned(1)));
extern const uint8_t gm_cl6o5828o10[15] __attribute__((aligned(1)));
extern const uint8_t gm_cl6qp4vu79g[18] __attribute__((aligned(1)));
extern const uint8_t gm_cl74ql49rf5[15] __attribute__((aligned(1)));
extern const uint8_t gm_cl7oftkr4k8[15] __attribute__((aligned(1)));
extern const uint8_t gm_clf5na4794o[13] __attribute__((aligned(1)));
extern const uint8_t gm_clj6df69arb[10] __attribute__((aligned(1)));
extern const uint8_t gm_clj9pbkpsar[7] __attribute__((aligned(1)));
extern const uint8_t gm_cm0mmuf8ppe[11] __attribute__((aligned(1)));
extern const uint8_t gm_cm2d1nhofra[17] __attribute__((aligned(1)));
extern const uint8_t gm_cmbi7ihmo79[16] __attribute__((aligned(1)));
extern const uint8_t gm_cmbujdo5rrq[17] __attribute__((aligned(1)));
extern const uint8_t gm_cmdj8293p44[15] __attribute__((aligned(1)));
extern const uint8_t gm_cmgrg9icgcd[20] __attribute__((aligned(1)));
extern const uint8_t gm_cmjsegg6pvp[67] __attribute__((aligned(1)));
extern const uint8_t gm_cmnfjjpudg8[18] __attribute__((aligned(1)));
extern const uint8_t gm_cmo4fschl2r[12] __attribute__((aligned(1)));
extern const uint8_t gm_cmp0el0eb1u[11] __attribute__((aligned(1)));
extern const uint8_t gm_cmp1m5a8rok[8] __attribute__((aligned(1)));
extern const uint8_t gm_cmp4l3kc1ap[7] __attribute__((aligned(1)));
extern const uint8_t gm_cmpoeqt553r[7] __attribute__((aligned(1)));
extern const uint8_t gm_cmq3vnf0vkr[19] __attribute__((aligned(1)));
extern const uint8_t gm_cmqvojd59l4[16] __attribute__((aligned(1)));
extern const uint8_t gm_cmri02ib6e8[19] __attribute__((aligned(1)));
extern const uint8_t gm_cmsvoo8tqql[5] __attribute__((aligned(1)));
extern const uint8_t gm_cmtj4uio56h[10] __attribute__((aligned(1)));
extern const uint8_t gm_cmv4ig0vlnd[9] __attribute__((aligned(1)));
extern const uint8_t gm_cn1htr7nqkb[14] __attribute__((aligned(1)));
extern const uint8_t gm_cn2h3cefpnp[12] __attribute__((aligned(1)));
extern const uint8_t gm_cn3otursf0t[15] __attribute__((aligned(1)));
extern const uint8_t gm_cn6n2aou9nu[14] __attribute__((aligned(1)));
extern const uint8_t gm_cn81rsc70mh[9] __attribute__((aligned(1)));
extern const uint8_t gm_cn836np10ke[13] __attribute__((aligned(1)));
extern const uint8_t gm_cn89l6f4qce[15] __attribute__((aligned(1)));
extern const uint8_t gm_cn8opqhdqn4[17] __attribute__((aligned(1)));
extern const uint8_t gm_cnaunnq0qjm[12] __attribute__((aligned(1)));
extern const uint8_t gm_cnbnlb07i5m[17] __attribute__((aligned(1)));
extern const uint8_t gm_cndj1kuo7dm[6] __attribute__((aligned(1)));
extern const uint8_t gm_cndtm7tu6cp[22] __attribute__((aligned(1)));
extern const uint8_t gm_cnevnu05ibr[8] __attribute__((aligned(1)));
extern const uint8_t gm_cngiuh6e56r[10] __attribute__((aligned(1)));
extern const uint8_t gm_cngkpbtce4t[15] __attribute__((aligned(1)));
extern const uint8_t gm_cnh575870id[14] __attribute__((aligned(1)));
extern const uint8_t gm_cnjc2g5l5vk[20] __attribute__((aligned(1)));
extern const uint8_t gm_cno2sbtrlr0[17] __attribute__((aligned(1)));
extern const uint8_t gm_cnttoiqct76[12] __attribute__((aligned(1)));
extern const uint8_t gm_cnu4u1473cp[14] __attribute__((aligned(1)));
extern const uint8_t gm_cnvtmrvjt4v[18] __attribute__((aligned(1)));
extern const uint8_t gm_co0tbsdvmee[16] __attribute__((aligned(1)));
extern const uint8_t gm_co3qna5smov[19] __attribute__((aligned(1)));
extern const uint8_t gm_co5ivlnadin[18] __attribute__((aligned(1)));
extern const uint8_t gm_co8be11gbcj[7] __attribute__((aligned(1)));
extern const uint8_t gm_cobtnootr4o[10] __attribute__((aligned(1)));
extern const uint8_t gm_cod2v2ncold[15] __attribute__((aligned(1)));
extern const uint8_t gm_coehlan55nk[16] __attribute__((aligned(1)));
extern const uint8_t gm_coemjn5i35m[8] __attribute__((aligned(1)));
extern const uint8_t gm_cohm8m6ensr[8] __attribute__((aligned(1)));
extern const uint8_t gm_coidlli77q0[12] __attribute__((aligned(1)));
extern const uint8_t gm_coktikhtrqp[18] __attribute__((aligned(1)));
extern const uint8_t gm_copn394tv1t[16] __attribute__((aligned(1)));
extern const uint8_t gm_coq9segi2e3[15] __attribute__((aligned(1)));
extern const uint8_t gm_cors5ih1a43[19] __attribute__((aligned(1)));
extern const uint8_t gm_cp1jtpucsh4[8] __attribute__((aligned(1)));
extern const uint8_t gm_cp1vm16k00o[16] __attribute__((aligned(1)));
extern const uint8_t gm_cp3jmousrff[17] __attribute__((aligned(1)));
extern const uint8_t gm_cp6pqrh2pe5[18] __attribute__((aligned(1)));
extern const uint8_t gm_cp7vare3klc[9] __attribute__((aligned(1)));
extern const uint8_t gm_cp8b3m8nvbr[11] __attribute__((aligned(1)));
extern const uint8_t gm_cpaem8dtcoi[10] __attribute__((aligned(1)));
extern const uint8_t gm_cpar7uv39tt[14] __attribute__((aligned(1)));
extern const uint8_t gm_cpbkdu2a6cv[13] __attribute__((aligned(1)));
extern const uint8_t gm_cpcptcfv352[8] __attribute__((aligned(1)));
extern const uint8_t gm_cpd1659g7v0[25] __attribute__((aligned(1)));
extern const uint8_t gm_cpda74ib9cb[18] __attribute__((aligned(1)));
extern const uint8_t gm_cpfejl5snsu[12] __attribute__((aligned(1)));
extern const uint8_t gm_cpk26nr5l0v[7] __attribute__((aligned(1)));
extern const uint8_t gm_cpll2r58cdk[18] __attribute__((aligned(1)));
extern const uint8_t gm_cpmknnge7o5[14] __attribute__((aligned(1)));
extern const uint8_t gm_cpmmcnjkqj3[4] __attribute__((aligned(1)));
extern const uint8_t gm_cpmp96a5dbh[13] __attribute__((aligned(1)));
extern const uint8_t gm_cpodmih8rj4[14] __attribute__((aligned(1)));
extern const uint8_t gm_cpsa055071b[17] __attribute__((aligned(1)));
extern const uint8_t gm_cpvejtd9nob[63] __attribute__((aligned(1)));
extern const uint8_t gm_cq1f3jasqjg[18] __attribute__((aligned(1)));
extern const gm_cq1lnrajb0n_t gm_cq1lnrajb0n[1] __attribute__((aligned(8)));
extern const uint8_t gm_cq1scqd8epn[8] __attribute__((aligned(1)));
extern const uint8_t gm_cq38ngtmu0u[14] __attribute__((aligned(1)));
extern const uint8_t gm_cq6gp6ivvss[13] __attribute__((aligned(1)));
extern const uint8_t gm_cq8nqd00i5h[7] __attribute__((aligned(1)));
extern const uint8_t gm_cqd4s0pgf81[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqhr9sibkf1[7] __attribute__((aligned(1)));
extern const uint8_t gm_cqi4qgdvl89[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqie13198br[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqkbfffigve[11] __attribute__((aligned(1)));
extern const uint8_t gm_cqlsitac67h[17] __attribute__((aligned(1)));
extern const uint8_t gm_cqo26t9a95s[13] __attribute__((aligned(1)));
extern const uint8_t gm_cqt5es743hu[23] __attribute__((aligned(1)));
extern const uint8_t gm_cqtg1dsep86[12] __attribute__((aligned(1)));
extern const uint8_t gm_cr1q0jpkiib[10] __attribute__((aligned(1)));
extern const uint8_t gm_cr3vcb82vlj[22] __attribute__((aligned(1)));
extern const uint8_t gm_cr51jruurgq[12] __attribute__((aligned(1)));
extern const uint8_t gm_cr686kj53up[14] __attribute__((aligned(1)));
extern const uint8_t gm_crcmsqrkc30[16] __attribute__((aligned(1)));
extern const uint8_t gm_crotk5osi2r[13] __attribute__((aligned(1)));
extern const uint8_t gm_crpagu83e7o[8] __attribute__((aligned(1)));
extern const gm_crqb3tjd618_t gm_crqb3tjd618[1] __attribute__((aligned(8)));
extern const uint8_t gm_crr9e227f2t[12] __attribute__((aligned(1)));
extern const uint8_t gm_crrc3sqfm10[13] __attribute__((aligned(1)));
extern const uint8_t gm_crsg0ri4hi2[13] __attribute__((aligned(1)));
extern const uint8_t gm_cs01m6q4785[17] __attribute__((aligned(1)));
extern const uint8_t gm_cs0cks2kqpf[13] __attribute__((aligned(1)));
extern const uint8_t gm_cs2bvqc5tqf[12] __attribute__((aligned(1)));
extern const uint8_t gm_cs3tpc6a2sl[13] __attribute__((aligned(1)));
extern const uint8_t gm_cs48p3pk5bn[18] __attribute__((aligned(1)));
extern const uint8_t gm_cs7pcd2m772[10] __attribute__((aligned(1)));
extern const uint8_t gm_csa33nk72ou[23] __attribute__((aligned(1)));
extern const uint8_t gm_csect9q5pi1[14] __attribute__((aligned(1)));
extern const uint8_t gm_csgkh9phjfn[10] __attribute__((aligned(1)));
extern const uint8_t gm_csh1s0nphba[11] __attribute__((aligned(1)));
extern const uint8_t gm_csppkhg0tgn[9] __attribute__((aligned(1)));
extern const uint8_t gm_cspsbl65216[18] __attribute__((aligned(1)));
extern const uint8_t gm_csr277qhh60[12] __attribute__((aligned(1)));
extern const uint8_t gm_ct0nvvelgb3[14] __attribute__((aligned(1)));
extern const uint8_t gm_ct2lajqjpjs[3] __attribute__((aligned(1)));
extern const uint8_t gm_ct7p8qpevi7[8] __attribute__((aligned(1)));
extern const uint8_t gm_ct7t112rjir[10] __attribute__((aligned(1)));
extern const uint8_t gm_ct7t2in5chg[17] __attribute__((aligned(1)));
extern const uint8_t gm_ct86niemt3i[15] __attribute__((aligned(1)));
extern const uint8_t gm_cta94eldhtr[24] __attribute__((aligned(1)));
extern const uint8_t gm_cthei1av5r8[17] __attribute__((aligned(1)));
extern const uint8_t gm_ctmi68o75hk[26] __attribute__((aligned(1)));
extern const uint8_t gm_ctnmpp4ogi4[3] __attribute__((aligned(1)));
extern const uint8_t gm_ctqs1pd3hav[13] __attribute__((aligned(1)));
extern const uint8_t gm_ctqvmqummpu[167] __attribute__((aligned(1)));
extern const uint8_t gm_ctra10i5avi[21] __attribute__((aligned(1)));
extern const uint8_t gm_ctrmqssclsg[17] __attribute__((aligned(1)));
extern const uint8_t gm_ctto7jlkksg[12] __attribute__((aligned(1)));
extern const uint8_t gm_ctup37nprh0[16] __attribute__((aligned(1)));
extern const uint8_t gm_ctvvbc1rmvd[10] __attribute__((aligned(1)));
extern const uint8_t gm_cu0tpaoss6f[11] __attribute__((aligned(1)));
extern const uint8_t gm_cu1jsinlov7[13] __attribute__((aligned(1)));
extern const uint8_t gm_cu47eif2psf[9] __attribute__((aligned(1)));
extern const uint8_t gm_cu6mp422da6[11] __attribute__((aligned(1)));
extern const uint8_t gm_cucuisop6dv[16] __attribute__((aligned(1)));
extern const uint8_t gm_cugpo9ec8qg[11] __attribute__((aligned(1)));
extern const uint8_t gm_cuh8v4lah1d[6] __attribute__((aligned(1)));
extern const uint8_t gm_cuhcro1augf[11] __attribute__((aligned(1)));
extern const uint8_t gm_cui00p62je5[7] __attribute__((aligned(1)));
extern const uint8_t gm_cuk7s23am23[4] __attribute__((aligned(1)));
extern const uint8_t gm_cul8es5daua[11] __attribute__((aligned(1)));
extern const uint8_t gm_cup1137jjmp[11] __attribute__((aligned(1)));
extern const uint8_t gm_cuqok62l0lf[15] __attribute__((aligned(1)));
extern const uint8_t gm_cutqqbo7hh7[5] __attribute__((aligned(1)));
extern const uint8_t gm_cuuqgquta4v[10] __attribute__((aligned(1)));
extern const uint8_t gm_cuuqim6frqp[18] __attribute__((aligned(1)));
extern const uint8_t gm_cuvf0dhmror[16] __attribute__((aligned(1)));
extern const uint8_t gm_cv1a5ii9tot[10] __attribute__((aligned(1)));
extern const uint8_t gm_cv1avmdj81o[7] __attribute__((aligned(1)));
extern const uint8_t gm_cv2p2ru58eq[17] __attribute__((aligned(1)));
extern const uint8_t gm_cva9q1r0ptj[16] __attribute__((aligned(1)));
extern const uint8_t gm_cvb4ad8ghvk[23] __attribute__((aligned(1)));
extern const uint8_t gm_cvc5d38mk4h[8] __attribute__((aligned(1)));
extern const uint8_t gm_cvec8rv3sa2[17] __attribute__((aligned(1)));
extern const uint8_t gm_cvflnkdd6ld[16] __attribute__((aligned(1)));
extern const uint8_t gm_cvftp1uk99v[15] __attribute__((aligned(1)));
extern const uint8_t gm_cvh563a67re[19] __attribute__((aligned(1)));
extern const uint8_t gm_cvjud26cvi5[20] __attribute__((aligned(1)));
extern const uint8_t gm_cvmhgf71ftk[11] __attribute__((aligned(1)));
extern const uint8_t gm_cvnpan5r4mi[9] __attribute__((aligned(1)));
extern const uint8_t gm_cvreqdga7v5[8] __attribute__((aligned(1)));
extern void *const gm_hd3vv13rje3f[];
extern void *const gm_hd48fi57divu[];
extern void *const gm_hl4b7beg3i9i[];
extern void *const gm_hlbghss76p66_sso7d0d[];
extern void *const gm_hloii8tb6kbo_sso7d0d[];
extern void *const gm_hlps9tihqmhg[];
extern const gm_k0gn7sac5pt_t gm_k0gn7sac5pt[1] __attribute__((aligned(8)));
extern const gm_k110umq8hn4_t gm_k110umq8hn4[1] __attribute__((aligned(8)));
extern const gm_k1ci04hg3pd_t gm_k1ci04hg3pd[1] __attribute__((aligned(8)));
extern const gm_k2djsb24bdu_t gm_k2djsb24bdu[1] __attribute__((aligned(8)));
extern const gm_k3iblj1j3pp_t gm_k3iblj1j3pp[1] __attribute__((aligned(8)));
extern const gm_k4rppo6gvcb_t gm_k4rppo6gvcb[1] __attribute__((aligned(8)));
extern const gm_k6npgb58vg9_t gm_k6npgb58vg9[1] __attribute__((aligned(8)));
extern const gm_kbu3o43jr57_t gm_kbu3o43jr57[1] __attribute__((aligned(8)));
extern const gm_kcdn8q7rsvc_t gm_kcdn8q7rsvc[1] __attribute__((aligned(8)));
extern const gm_kcsgamibg8t_t gm_kcsgamibg8t[1] __attribute__((aligned(8)));
extern const gm_kdkv6b6ft37_t gm_kdkv6b6ft37[1] __attribute__((aligned(8)));
extern const gm_kf24ji180ne_t gm_kf24ji180ne[1] __attribute__((aligned(8)));
extern const gm_kihs3be4rv6_t gm_kihs3be4rv6[1] __attribute__((aligned(8)));
extern const gm_kl5b02juaoa_t gm_kl5b02juaoa[1] __attribute__((aligned(8)));
extern const gm_klg5tq04n5s_t gm_klg5tq04n5s[1] __attribute__((aligned(8)));
extern const gm_kmkb6hbaqj6_t gm_kmkb6hbaqj6[1] __attribute__((aligned(8)));
extern const gm_kmt37v6m84f_t gm_kmt37v6m84f[1] __attribute__((aligned(8)));
extern const gm_knvhkf6cslq_t gm_knvhkf6cslq[1] __attribute__((aligned(8)));
extern const gm_kp550dhuma7_t gm_kp550dhuma7[1] __attribute__((aligned(8)));
extern const gm_kptpc7q7hc4_t gm_kptpc7q7hc4[1] __attribute__((aligned(8)));
extern const gm_kr85ffi32os_t gm_kr85ffi32os[1] __attribute__((aligned(8)));
extern const gm_ksdcjqjfqsj_t gm_ksdcjqjfqsj[1] __attribute__((aligned(8)));
extern const gm_ktbnd3fuoao_t gm_ktbnd3fuoao[1] __attribute__((aligned(8)));
extern const uint8_t gm_s00odc15r3q8f[16];
extern const uint8_t gm_s039kgqbmm0mv[10];
extern const uint8_t gm_s03ba7ttd9lk4[52];
extern const uint8_t gm_s03c24qg7i06q[13];
extern const uint8_t gm_s041tbii048j3[8];
extern const uint8_t gm_s06sbklusedgl[5];
extern const uint8_t gm_s08sdh8q6l3vj[49];
extern const uint8_t gm_s0c0b0t3frgo8[11];
extern const uint8_t gm_s0e7fc6bi49jj[84];
extern const uint8_t gm_s0eemp7of8buc[3];
extern const uint8_t gm_s0eqrtq5mqb3a[16];
extern const uint8_t gm_s0ffe093dar6e[19];
extern const uint8_t gm_s0fgdcd1ggor2[18];
extern const uint8_t gm_s0iid7nkkvf30[55];
extern const uint8_t gm_s0jho24omhfui[7];
extern const uint8_t gm_s0kbmt1jdfkkg[14];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0mchol17raon[21];
extern const uint8_t gm_s0mpcnom7nq2p[47];
extern const uint8_t gm_s0mppcr6a4lgb[9];
extern const uint8_t gm_s0nf1rg04f3m5[4];
extern const uint8_t gm_s0r9vb1qh90ue[116];
extern const uint8_t gm_s0sg56e5fp4di[12];
extern const uint8_t gm_s10qn2lc8ck56[78];
extern const uint8_t gm_s174sqhpcliev[43];
extern const uint8_t gm_s19m2tlro6kap[45];
extern const uint8_t gm_s1a1820qk5dro[23];
extern const uint8_t gm_s1alpdaq78k1g[5];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1bf3a5i0lcmm[21];
extern const uint8_t gm_s1bpuqd44lur7[7];
extern const uint8_t gm_s1btmm2esmgsd[27];
extern const uint8_t gm_s1dmrsprfdp53[8];
extern const uint8_t gm_s1em47ck0102g[9];
extern const uint8_t gm_s1gm12po6spua[18];
extern const uint8_t gm_s1k9ppdml4qoi[24];
extern const uint8_t gm_s1lomal6al3te[71];
extern const uint8_t gm_s1mh1dhprjqfo[19];
extern const uint8_t gm_s1qrqfh656g4q[6];
extern const uint8_t gm_s1sspofc2u3bb[37];
extern const uint8_t gm_s1tfd03l0gv6e[14];
extern const uint8_t gm_s1u0m6lm5u1su[7];
extern const uint8_t gm_s20tdu9mtc6fi[8];
extern const uint8_t gm_s227chtk543nk[56];
extern const uint8_t gm_s22cd6dihn1b9[11];
extern const uint8_t gm_s289ga0mk9fi6[20];
extern const uint8_t gm_s2c267emk2nni[6];
extern const uint8_t gm_s2c5ns5u9qs90[35];
extern const uint8_t gm_s2cartb32o2of[10];
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s2dr5fk8djior[58];
extern const uint8_t gm_s2gc3ifijtskd[70];
extern const uint8_t gm_s2gpk5q7mg4o8[5];
extern const uint8_t gm_s2h8cr50573go[8];
extern const uint8_t gm_s2hgdf6b9d53s[5];
extern const uint8_t gm_s2j5j1obh5p7l[6];
extern const uint8_t gm_s2jd4r04un9mn[52];
extern const uint8_t gm_s2k0lgorflgl4[11];
extern const uint8_t gm_s2k10bppjct5i[11];
extern const uint8_t gm_s2lvi3hi0vkjl[30];
extern const uint8_t gm_s2micd2hub1nf[26];
extern const uint8_t gm_s2mvbldeg43ph[9];
extern const uint8_t gm_s2n0v309tod60[70];
extern const uint8_t gm_s2n3d0ogcjggg[14];
extern const uint8_t gm_s2o5ifj7t71g2[45];
extern const uint8_t gm_s2p0dacnmvuhi[7];
extern const uint8_t gm_s2qp8mqi0c2le[48];
extern const uint8_t gm_s2r7keqsravo0[6];
extern const uint8_t gm_s2rbapbbig1pe[19];
extern const uint8_t gm_s2ttad1cg71bm[18];
extern const uint8_t gm_s2umangg4hn1g[15];
extern const uint8_t gm_s30cnsbbn0c4o[4];
extern const uint8_t gm_s3123vvv2kgff[20];
extern const uint8_t gm_s352761194jbs[9];
extern const uint8_t gm_s35hbb2rhhdvv[33];
extern const uint8_t gm_s35ivqmhul4pa[9];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s3dmlbstkrcdn[5];
extern const uint8_t gm_s3dov523r8ujn[53];
extern const uint8_t gm_s3e0g1895m0j9[2];
extern const uint8_t gm_s3emon0a31046[81];
extern const uint8_t gm_s3ergh2il1tjf[43];
extern const uint8_t gm_s3hersi16nhbp[34];
extern const uint8_t gm_s3i3n5bvpvmmi[16];
extern const uint8_t gm_s3i4u8njbi6bh[5];
extern const uint8_t gm_s3ijb9gbhdbib[27];
extern const uint8_t gm_s3j69epdb3egk[26];
extern const uint8_t gm_s3jjagsr07dhv[41];
extern const uint8_t gm_s3kb1co7e63ka[37];
extern const uint8_t gm_s3klpr9p78hh4[24];
extern const uint8_t gm_s3lq4s2q8ds4c[32];
extern const uint8_t gm_s3m769if3iik9[32];
extern const uint8_t gm_s3o37fp7c0sqt[15];
extern const uint8_t gm_s3o8dsbklmfsh[10];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3p7j3gd0dpvd[56];
extern const uint8_t gm_s3s4n6ehcrs2b[17];
extern const uint8_t gm_s3tacjdl2ciei[13];
extern const uint8_t gm_s41047ga9d9tq[26];
extern const uint8_t gm_s416f45d95c6h[14];
extern const uint8_t gm_s41bap0m04tt9[12];
extern const uint8_t gm_s42aeamnkrchf[31];
extern const uint8_t gm_s43ls0s4m665j[57];
extern const uint8_t gm_s43sk7g92lovh[13];
extern const uint8_t gm_s45i8231l5fma[10];
extern const uint8_t gm_s465vmg9c4jq6[14];
extern const uint8_t gm_s46hd12jj0ijn[17];
extern const uint8_t gm_s46khuklhbvqd[21];
extern const uint8_t gm_s495moo6tjeh0[20];
extern const uint8_t gm_s4a6o0t8isvlm[17];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4b7rupj9231c[111];
extern const uint8_t gm_s4div03f0lvce[12];
extern const uint8_t gm_s4ft5s33591qg[7];
extern const uint8_t gm_s4hj0beu8p6ao[27];
extern const uint8_t gm_s4l676io35g5u[12];
extern const uint8_t gm_s4oil3epcv041[3];
extern const uint8_t gm_s4oloc6hggc50[92];
extern const uint8_t gm_s4pucugl3svdm[11];
extern const uint8_t gm_s4t89div5i959[80];
extern const uint8_t gm_s4t8kk8uuclvr[27];
extern const uint8_t gm_s4usqf8odue0l[16];
extern const uint8_t gm_s4vqnsfknimfg[28];
extern const uint8_t gm_s52ul4dg63jhe[11];
extern const uint8_t gm_s56n05s0kn0p9[27];
extern const uint8_t gm_s585om8jb9mop[25];
extern const uint8_t gm_s59324ebn9ll6[43];
extern const uint8_t gm_s5974q1kmorlc[52];
extern const uint8_t gm_s59st1i1tm2m1[9];
extern const uint8_t gm_s5d58k7uql7sf[72];
extern const uint8_t gm_s5ecjs0hs1bpf[20];
extern const uint8_t gm_s5g1e6qrps9q6[19];
extern const uint8_t gm_s5irlrsnb30cc[24];
extern const uint8_t gm_s5j8t1cg2erp9[8];
extern const uint8_t gm_s5l2i6ke0df90[21];
extern const uint8_t gm_s5l9pthekhea6[8];
extern const uint8_t gm_s5m9qimbv7e8k[3];
extern const uint8_t gm_s5nt88lj0viqk[4];
extern const uint8_t gm_s5pm13tivcrur[15];
extern const uint8_t gm_s5rb1e1n8ivr7[48];
extern const uint8_t gm_s5te1cco2c256[13];
extern const uint8_t gm_s60bni5maq4df[12];
extern const uint8_t gm_s611oo9f4c9f4[63];
extern const uint8_t gm_s62t7qmf3ajh5[69];
extern const uint8_t gm_s63qpv8hba1m1[20];
extern const uint8_t gm_s65ftmvtj458k[11];
extern const uint8_t gm_s66tm1dhbrd58[5];
extern const uint8_t gm_s6akg46qmuksa[48];
extern const uint8_t gm_s6d57grm686e3[27];
extern const uint8_t gm_s6e8s18mgu3dj[19];
extern const uint8_t gm_s6f83og3gefc1[8];
extern const uint8_t gm_s6hgf366ivqrg[34];
extern const uint8_t gm_s6hp19vgdsi0o[24];
extern const uint8_t gm_s6i25barjtv55[64];
extern const uint8_t gm_s6kq1mi4s1g58[3];
extern const uint8_t gm_s6mvc5jp4o5mi[30];
extern const uint8_t gm_s6ommaq7bo382[4];
extern const uint8_t gm_s6p5i58jsib94[8];
extern const uint8_t gm_s6p6u3ogotq4f[50];
extern const uint8_t gm_s6pceda0js0g8[6];
extern const uint8_t gm_s6peoato8pau5[13];
extern const uint8_t gm_s6pilvbjelm5p[4];
extern const uint8_t gm_s6pninsjpn7qe[5];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s6tjae9vapiku[109];
extern const uint8_t gm_s6vl5jv0tf2n4[8];
extern const uint8_t gm_s709tdhiijp4r[78];
extern const uint8_t gm_s72c6fd4d79tp[13];
extern const uint8_t gm_s75snq6p722c8[19];
extern const uint8_t gm_s76i8mdsri6em[70];
extern const uint8_t gm_s782upvbe60fj[42];
extern const uint8_t gm_s786i8duem00q[27];
extern const uint8_t gm_s78m6s8sukfpa[13];
extern const uint8_t gm_s79m5echv69dr[14];
extern const uint8_t gm_s7c2mvkr8kl49[35];
extern const uint8_t gm_s7cgs2v5oap5i[11];
extern const uint8_t gm_s7cvig9qav6l5[3];
extern const uint8_t gm_s7hkl5mqa15gm[5];
extern const uint8_t gm_s7i2mni64durc[18];
extern const uint8_t gm_s7mqv7hf4fso0[27];
extern const uint8_t gm_s7nelggmsos42[27];
extern const uint8_t gm_s7nt72u848oha[28];
extern const uint8_t gm_s7t6piod5m229[72];
extern const uint8_t gm_s7vj61tk4g1rp[14];
extern const uint8_t gm_s7vusn2lig3dp[65];
extern const uint8_t gm_s802sbfa6mtsg[27];
extern const uint8_t gm_s84smn81idetm[11];
extern const uint8_t gm_s85hqf14lbkns[8];
extern const uint8_t gm_s85m9c4pt0ikp[6];
extern const uint8_t gm_s87e746eia9j4[6];
extern const uint8_t gm_s88lqrfvhc8i3[46];
extern const uint8_t gm_s8abg3vemofr6[4];
extern const uint8_t gm_s8aj3oag1l1u0[14];
extern const uint8_t gm_s8b49h6svih4r[82];
extern const uint8_t gm_s8c8rk8g529qc[32];
extern const uint8_t gm_s8ckgohq4msba[19];
extern const uint8_t gm_s8cr606ter6p9[39];
extern const uint8_t gm_s8dbdqj1sqibj[3];
extern const uint8_t gm_s8gaig0cs2uce[19];
extern const uint8_t gm_s8i44sm1b77f2[121];
extern const uint8_t gm_s8kqvufq85h9e[77];
extern const uint8_t gm_s8m45dpj5ugr4[6];
extern const uint8_t gm_s8njmmuc1nmrr[6];
extern const uint8_t gm_s8nqtbn86t1qf[16];
extern const uint8_t gm_s8ps5ka0vnf6d[42];
extern const uint8_t gm_s8qkarceaerkr[22];
extern const uint8_t gm_s8qvuobg6jcbo[13];
extern const uint8_t gm_s8rsp9val5ful[5];
extern const uint8_t gm_s8sv99c8q8gbc[71];
extern const uint8_t gm_s8ukphi4920cc[11];
extern const uint8_t gm_s92hgp9htn7k0[21];
extern const uint8_t gm_s930a5k4dd69o[10];
extern const uint8_t gm_s93ft79mfnlvp[10];
extern const uint8_t gm_s99ra887gkc8u[39];
extern const uint8_t gm_s9a0n41a8i82u[4];
extern const uint8_t gm_s9eiod3sq367m[7];
extern const uint8_t gm_s9go9vvkpcjpd[48];
extern const uint8_t gm_s9grefqkso86a[3];
extern const uint8_t gm_s9loa14tklecu[3];
extern const uint8_t gm_s9na1al6msa27[27];
extern const uint8_t gm_s9oo6ammv0sch[17];
extern const uint8_t gm_s9p37ubghllhn[64];
extern const uint8_t gm_s9vag5co36u2r[18];
extern const uint8_t gm_s9vg8k4mbj38f[22];
extern const uint8_t gm_sa08ng4iak8eo[20];
extern const uint8_t gm_sa1pcp92k3aj3[7];
extern const uint8_t gm_sa39b9bt4jpna[36];
extern const uint8_t gm_sa7ftmqbpnt8o[28];
extern const uint8_t gm_sa8mbp35lh2ts[84];
extern const uint8_t gm_sa9mckopi2o5a[86];
extern const uint8_t gm_sabg8jacekhg6[96];
extern const uint8_t gm_saccghshg4m96[45];
extern const uint8_t gm_sacgk36da7umf[74];
extern const uint8_t gm_sacu50km66bn7[4];
extern const uint8_t gm_saefgd8cv1aea[20];
extern const uint8_t gm_sahim4484f9l7[3];
extern const uint8_t gm_sajpbdgkjnse7[8];
extern const uint8_t gm_sal1kdi1rij5t[10];
extern const uint8_t gm_samei7p8526dh[102];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_saoa4m7dh2vl3[55];
extern const uint8_t gm_sapu6l8enc7d7[7];
extern const uint8_t gm_sasea0sobfkrs[8];
extern const uint8_t gm_sashggc7h0o3s[49];
extern const uint8_t gm_sauknalgur9no[11];
extern const uint8_t gm_sav0q47tkm7j2[20];
extern const uint8_t gm_savlppb39i8g6[6];
extern const uint8_t gm_sb1nc8gh4as5h[15];
extern const uint8_t gm_sb2nfo787ropg[6];
extern const uint8_t gm_sb398tg9q30m5[6];
extern const uint8_t gm_sb3c9ehk423nf[6];
extern const uint8_t gm_sb3o3ij0n2htb[5];
extern const uint8_t gm_sb455a3lakuom[60];
extern const uint8_t gm_sb54ui2amic32[2];
extern const uint8_t gm_sb8ag7vcv52jt[5];
extern const uint8_t gm_sb8c0irhu65ra[140];
extern const uint8_t gm_sbe7f0bkvca75[43];
extern const uint8_t gm_sbec11r2rv4ti[23];
extern const uint8_t gm_sbiv3c5qa6ipi[6];
extern const uint8_t gm_sbkmg1rlq4fa7[27];
extern const uint8_t gm_sbm4560lv1lt5[25];
extern const uint8_t gm_sbu4asq8trfta[26];
extern const uint8_t gm_sbvdvkd7bikd7[25];
extern const uint8_t gm_sbvet41ukod2k[16];
extern const uint8_t gm_sc0brfbvonphe[64];
extern const uint8_t gm_sc0mj6111f7cc[10];
extern const uint8_t gm_sc4daeflaltnv[3];
extern const uint8_t gm_sc4r4l9k6f577[3];
extern const uint8_t gm_sc5ekkhtqttfb[4];
extern const uint8_t gm_sc7jgo9oqhoja[21];
extern const uint8_t gm_sc7nhpcejp1mj[21];
extern const uint8_t gm_sc9p2e0c29ni7[29];
extern const uint8_t gm_scak4selic6pl[21];
extern const uint8_t gm_scar79rh7pbib[5];
extern const uint8_t gm_scbrbhepkh2rj[25];
extern const uint8_t gm_scd1bb5dijnis[15];
extern const uint8_t gm_sce17b5bgr106[38];
extern const uint8_t gm_scf54410fgl4j[39];
extern const uint8_t gm_scfdk5i1nqc6a[30];
extern const uint8_t gm_scifaj4dn1ok5[6];
extern const uint8_t gm_scm3afv9qr78v[5];
extern const uint8_t gm_scmcg8350emvu[19];
extern const uint8_t gm_scn0a8pnba0ho[41];
extern const uint8_t gm_scn0pl9eq3k2k[24];
extern const uint8_t gm_scne9acm49p4h[11];
extern const uint8_t gm_scommn379heqq[14];
extern const uint8_t gm_scotq6054g01h[6];
extern const uint8_t gm_scq06n33arhgv[5];
extern const uint8_t gm_scq0i5n3f7it5[41];
extern const uint8_t gm_sct928cj9v78e[137];
extern const uint8_t gm_sd323o3qr3mfd[64];
extern const uint8_t gm_sd4sd2h1n94bh[7];
extern const uint8_t gm_sd667aplubiqu[34];
extern const uint8_t gm_sd6vqnf9glo8m[51];
extern const uint8_t gm_sd8o4m7695hpq[38];
extern const uint8_t gm_sd96cluvcn3lj[33];
extern const uint8_t gm_sd99er7oafmtu[17];
extern const uint8_t gm_sd9o9rh5qe8e7[11];
extern const uint8_t gm_sd9seio28rbeg[43];
extern const uint8_t gm_sda3e1h0cqfji[23];
extern const uint8_t gm_sdarhudj711nk[17];
extern const uint8_t gm_sdb0r861se9vc[6];
extern const uint8_t gm_sdbih7ptecvdq[39];
extern const uint8_t gm_sddbbtt734m9j[9];
extern const uint8_t gm_sdes3rh8ctb7v[21];
extern const uint8_t gm_sdfl2t7s13ucr[12];
extern const uint8_t gm_sdg1ovmjdibb5[6];
extern const uint8_t gm_sdh3pk0b3jsnu[67];
extern const uint8_t gm_sdi58fds59v3t[30];
extern const uint8_t gm_sdinre9qvo2vq[28];
extern const uint8_t gm_sdjk9c005ec9t[13];
extern const uint8_t gm_sdkht7hv4j4q6[32];
extern const uint8_t gm_sdo8qcbf74mp0[7];
extern const uint8_t gm_sdo9t6m49dsco[5];
extern const uint8_t gm_sdogehgrilpeb[3];
extern const uint8_t gm_sdpf7uf4ias00[24];
extern const uint8_t gm_sdqssko83l66b[28];
extern const uint8_t gm_sdvtt0l0jh9bp[10];
extern const uint8_t gm_se08n5d1gngu7[5];
extern const uint8_t gm_se1t3fpfm9j7m[12];
extern const uint8_t gm_se25mtccq2mtg[42];
extern const uint8_t gm_se4r520bkfair[18];
extern const uint8_t gm_se5tulnsn3o9s[10];
extern const uint8_t gm_se64as7gfqfsc[36];
extern const uint8_t gm_se8ggmq7h9bin[35];
extern const uint8_t gm_seak3hcpfjfp2[70];
extern const uint8_t gm_sebnh3ba276b8[17];
extern const uint8_t gm_secrjke11f3ph[13];
extern const uint8_t gm_seeo26ergtcha[5];
extern const uint8_t gm_seflbetisd1ui[3];
extern const uint8_t gm_seg7e1ca8e64l[5];
extern const uint8_t gm_segch6a5dme9u[5];
extern const uint8_t gm_segf4vgfc9qjh[78];
extern const uint8_t gm_segg9fp6ae3nr[25];
extern const uint8_t gm_segr993uh2crm[11];
extern const uint8_t gm_seh85cpcgte1u[57];
extern const uint8_t gm_seimuk2ck2a6g[38];
extern const uint8_t gm_sejinh96g1530[26];
extern const uint8_t gm_sek5urp41gn7l[48];
extern const uint8_t gm_selnb2co583fc[6];
extern const uint8_t gm_senhrlorjabcl[3];
extern const uint8_t gm_seohfka1b0c2g[47];
extern const uint8_t gm_seojbs1tqr33k[46];
extern const uint8_t gm_sev4jhp8o91jv[35];
extern const uint8_t gm_sevf8q26aov70[6];
extern const uint8_t gm_sf2lr85hprd3e[40];
extern const uint8_t gm_sf3f9da3960bu[6];
extern const uint8_t gm_sf46mekb18qm8[14];
extern const uint8_t gm_sf70uj74f828j[30];
extern const uint8_t gm_sf76hs71uqrav[11];
extern const uint8_t gm_sf9ilivr4c86m[4];
extern const uint8_t gm_sf9jbfdavngmr[79];
extern const uint8_t gm_sfc071avthns7[21];
extern const uint8_t gm_sfcm41q17pr37[46];
extern const uint8_t gm_sffd375a90o1u[3];
extern const uint8_t gm_sffd7ppku35fr[10];
extern const uint8_t gm_sfg1v6bqcbbav[10];
extern const uint8_t gm_sfhbo1m6f9ql4[35];
extern const uint8_t gm_sfl0m0vifcu3m[82];
extern const uint8_t gm_sfll40jgr4opl[4];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfq3o7cad07rv[14];
extern const uint8_t gm_sfvlma33khle8[11];
extern const uint8_t gm_sfvsgjcg86bbl[45];
extern const uint8_t gm_sg0ns322676oc[26];
extern const uint8_t gm_sg1pc6fb3gsqc[26];
extern const uint8_t gm_sg39dr0kaebm0[10];
extern const uint8_t gm_sg3dnv3iaqhkk[8];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg6b42o7q3v50[64];
extern const uint8_t gm_sg82mujgottmf[25];
extern const uint8_t gm_sg91clgj6l88m[6];
extern const uint8_t gm_sg92g0je3abps[14];
extern const uint8_t gm_sg93rj30beob9[29];
extern const uint8_t gm_sgb0oed9c3voo[5];
extern const uint8_t gm_sgbc4ttaujtih[40];
extern const uint8_t gm_sgcku4bq4407l[19];
extern const uint8_t gm_sgd12614fmk3j[34];
extern const uint8_t gm_sge7ihldgqi49[20];
extern const uint8_t gm_sge9mrih5euc5[13];
extern const uint8_t gm_sgekdmqbrecpp[9];
extern const uint8_t gm_sgf1euukkdve3[14];
extern const uint8_t gm_sgfqei77bsia8[4];
extern const uint8_t gm_sgh9nkjgl73of[27];
extern const uint8_t gm_sgiadc3jhhq91[23];
extern const uint8_t gm_sgmhc3klfmn46[5];
extern const uint8_t gm_sgmjl48sjjf69[22];
extern const uint8_t gm_sgmt0q35kl6hc[5];
extern const uint8_t gm_sgpbh21omcikf[41];
extern const uint8_t gm_sgqm14lko9hkq[75];
extern const uint8_t gm_sgqs124m28gfg[7];
extern const uint8_t gm_sgrkf3bk77nul[17];
extern const uint8_t gm_sgtmc08t3k49t[42];
extern const uint8_t gm_sgukm1evmrjal[4];
extern const uint8_t gm_sgur19lpnttci[7];
extern const uint8_t gm_sh0adpq1lnkpj[40];
extern const uint8_t gm_sh0is7j09prt2[23];
extern const uint8_t gm_sh11qqm8nqu68[8];
extern const uint8_t gm_sh1mtg7vgtsom[11];
extern const uint8_t gm_sh2bu6u8oapg5[73];
extern const uint8_t gm_sh40na9qbga3l[2];
extern const uint8_t gm_sh43rpq1oqm5d[6];
extern const uint8_t gm_sh5f7b7njpj3l[6];
extern const uint8_t gm_sh5pvtrftn30p[24];
extern const uint8_t gm_sh60ig4u675k6[74];
extern const uint8_t gm_sh89s9kbi478a[10];
extern const uint8_t gm_sh9sks72142ms[17];
extern const uint8_t gm_sha303gigke52[10];
extern const uint8_t gm_sharnvllqpvms[17];
extern const uint8_t gm_shb921rk4rkpo[5];
extern const uint8_t gm_sheqb7b5r1kps[28];
extern const uint8_t gm_shesnhdok5fgk[55];
extern const uint8_t gm_shf0g22rjm3o7[5];
extern const uint8_t gm_shfuf0tdpqgc0[320];
extern const uint8_t gm_shhn92c601tgo[29];
extern const uint8_t gm_shi7nidbc64qf[4];
extern const uint8_t gm_shl9ceh0q5tpe[6];
extern const uint8_t gm_shn8mjp9kc2n2[9];
extern const uint8_t gm_shncvaenjonsu[41];
extern const uint8_t gm_shnkfdgrsoopu[4];
extern const uint8_t gm_shntnl6m6g3am[27];
extern const uint8_t gm_shpgcu8us1vm6[11];
extern const uint8_t gm_shpjiqltl04un[33];
extern const uint8_t gm_shq77is85iktk[17];
extern const uint8_t gm_shqo0ddctipkm[128];
extern const uint8_t gm_shroj9d6fajb6[4];
extern const uint8_t gm_shror0skne60i[45];
extern const uint8_t gm_shugujoaj44pr[386];
extern const uint8_t gm_shv3ttlq9l359[15];
extern const uint8_t gm_shv5ofgc65v68[3];
extern const uint8_t gm_si4l87dl4tpkq[8];
extern const uint8_t gm_si6sr5gqkcui7[6];
extern const uint8_t gm_si864rafo584f[17];
extern const uint8_t gm_si8jv2q8d22kl[10];
extern const uint8_t gm_si8mfk78m2qdp[31];
extern const uint8_t gm_siabpto2siqmj[7];
extern const uint8_t gm_siapf4ssb1jv4[5];
extern const uint8_t gm_sicq0s9qknrke[25];
extern const uint8_t gm_sidiiakhbvqqi[9];
extern const uint8_t gm_sig8ahbvm8eb8[10];
extern const uint8_t gm_sigjilgl161c6[5];
extern const uint8_t gm_sigq4ahgd0l2a[64];
extern const uint8_t gm_sigup1gvr7a13[5];
extern const uint8_t gm_siihmb4jo3dsn[125];
extern const uint8_t gm_siji3oo7ud53t[10];
extern const uint8_t gm_sijp8lh2g2ld5[34];
extern const uint8_t gm_sinascreuruqm[31];
extern const uint8_t gm_siuacbf0blrje[9];
extern const uint8_t gm_siv8n5ojlp0dd[18];
extern const uint8_t gm_sivm2ee5886a0[8];
extern const uint8_t gm_sj2b1u1jl8sml[25];
extern const uint8_t gm_sj3latd2s2af2[5];
extern const uint8_t gm_sj3pu3861qt39[8];
extern const uint8_t gm_sj49v74ko3ghf[15];
extern const uint8_t gm_sj56dkk1peu3m[54];
extern const uint8_t gm_sj5j224m4ulf9[3];
extern const uint8_t gm_sj9krj49k3580[10];
extern const uint8_t gm_sj9kuut55po7f[46];
extern const uint8_t gm_sjbjet56e96co[17];
extern const uint8_t gm_sjcm18p35o9rq[4];
extern const uint8_t gm_sjdmecn43mg7g[5];
extern const uint8_t gm_sjdrosvte680q[12];
extern const uint8_t gm_sjfdnh735o7f8[5];
extern const uint8_t gm_sjg4ie5b5ufsm[8];
extern const uint8_t gm_sjgrq0dv175qo[30];
extern const uint8_t gm_sjiao13m1cclm[24];
extern const uint8_t gm_sjkj5g78lejrj[4];
extern const uint8_t gm_sjm54r6h90i7e[63];
extern const uint8_t gm_sjnkguo0atpm5[3];
extern const uint8_t gm_sjojf6rrbl49u[6];
extern const uint8_t gm_sjssolp3qfpqg[7];
extern const uint8_t gm_sjtp8ip8t28uh[7];
extern const uint8_t gm_sjtvahbmcg250[7];
extern const uint8_t gm_sk2dpusgkm375[22];
extern const uint8_t gm_sk531tvbsm11t[44];
extern const uint8_t gm_sk721elh8ouv2[11];
extern const uint8_t gm_sk7ci1bi2fpqu[13];
extern const uint8_t gm_sk8hn2ar9njah[15];
extern const uint8_t gm_sk8r2qbdun3l0[35];
extern const uint8_t gm_sk9at358cmauo[27];
extern const uint8_t gm_ska15gu934h1b[17];
extern const uint8_t gm_skb7ep63k2hrh[10];
extern const uint8_t gm_skbd3tdpfkbk5[24];
extern const uint8_t gm_skedh3k15mgd3[18];
extern const uint8_t gm_skf7p5rvjvl7f[27];
extern const uint8_t gm_skff6pclobvnu[40];
extern const uint8_t gm_skictdhaf7k5v[6];
extern const uint8_t gm_skitebsmtce1i[34];
extern const uint8_t gm_skk0hh6be703h[20];
extern const uint8_t gm_skm5ng1ir37l8[8];
extern const uint8_t gm_skmai4uvseje8[24];
extern const uint8_t gm_skmfilbqoc8lo[87];
extern const uint8_t gm_skmueji31ds5r[49];
extern const uint8_t gm_sknmobmi72noh[8];
extern const uint8_t gm_skpk7m7mpsr06[6];
extern const uint8_t gm_skvko85ql2e6c[62];
extern const uint8_t gm_sl1kcdemlk6n0[10];
extern const uint8_t gm_sl2gfi3ik4b1u[11];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl4gq9e3k2i6t[19];
extern const uint8_t gm_sl58ekc3js5bs[30];
extern const uint8_t gm_sl84tf4h2e7v7[29];
extern const uint8_t gm_sla366gd7nphd[58];
extern const uint8_t gm_sla3unrbmgc0v[6];
extern const uint8_t gm_slb6cj7ndgvdm[6];
extern const uint8_t gm_slcgg5l8i9236[50];
extern const uint8_t gm_slfinpjh0406b[47];
extern const uint8_t gm_slfnv05vuf0b8[22];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_slhllpfip1vpg[3];
extern const uint8_t gm_sli291jkgotin[31];
extern const uint8_t gm_slipvb5272ocn[4];
extern const uint8_t gm_sljdfefkkeqgn[90];
extern const uint8_t gm_sllcm1pqagh28[6];
extern const uint8_t gm_sln88h001q3mp[19];
extern const uint8_t gm_sln8fsf91t26l[12];
extern const uint8_t gm_slof5tl7m8grj[4];
extern const uint8_t gm_slogre7vmagad[35];
extern const uint8_t gm_slolcr6ikvg33[7];
extern const uint8_t gm_slpqve1dqssq0[8];
extern const uint8_t gm_slq8b0dsnkd8e[14];
extern const uint8_t gm_slr4hrkmmmk3q[7];
extern const uint8_t gm_slsa15rinti36[12];
extern const uint8_t gm_slsbknfpio6sr[9];
extern const uint8_t gm_slu92ianijdhp[7];
extern const uint8_t gm_sm55k23067j17[16];
extern const uint8_t gm_smbjf525bk9a0[20];
extern const uint8_t gm_smcv6j7b18cjr[17];
extern const uint8_t gm_smeedfgq03cpi[3];
extern const uint8_t gm_smegqdtqvvvs6[9];
extern const uint8_t gm_smgvt83efirng[53];
extern const uint8_t gm_smh4q1ndijmcf[39];
extern const uint8_t gm_smiavg3q7ucd9[8];
extern const uint8_t gm_smkjt85hud8qu[30];
extern const uint8_t gm_smlifs2umbvsq[8];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smop6ueqrddak[77];
extern const uint8_t gm_smp6ue9h98hbc[31];
extern const uint8_t gm_smpb7l3te3i8n[52];
extern const uint8_t gm_smr5ddngcjuao[19];
extern const uint8_t gm_smrla0cd2esrp[14];
extern const uint8_t gm_smu09h1llkt2t[25];
extern const uint8_t gm_sn1m0t4k3vpa5[5];
extern const uint8_t gm_sn1r957vteiku[8];
extern const uint8_t gm_sn2qlgie5sklu[45];
extern const uint8_t gm_sn4e8vibva5m7[45];
extern const uint8_t gm_sn4ua1mltfudn[13];
extern const uint8_t gm_sn5pv7k63ni4c[11];
extern const uint8_t gm_sn5rcg6kpf9gq[36];
extern const uint8_t gm_sn8rsfehl79d6[52];
extern const uint8_t gm_sn9fg2capllh2[79];
extern const uint8_t gm_snauhge6bheis[14];
extern const uint8_t gm_snbkfu70dq3fp[33];
extern const uint8_t gm_sngn7trhgdnc2[43];
extern const uint8_t gm_snh2jpqenu534[17];
extern const uint8_t gm_snhr0nlm0epj5[60];
extern const uint8_t gm_snja7imrvdfb7[11];
extern const uint8_t gm_snjonc4tmu56e[21];
extern const uint8_t gm_snl0g0eaf7ift[8];
extern const uint8_t gm_snldug1bl0l7h[6];
extern const uint8_t gm_snls9i3gr3n3f[41];
extern const uint8_t gm_sno069vrt5g9q[4];
extern const uint8_t gm_snq4uaiieftl8[6];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_sns2lv549pkqt[53];
extern const uint8_t gm_snsu3jrv1dbtj[32];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_snurnbocs9786[49];
extern const uint8_t gm_snvncjka7ph6m[7];
extern const uint8_t gm_so4bvja70211d[63];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so6kuvn2nvuue[4];
extern const uint8_t gm_so78814tnt5g5[2];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_so9fl7jecsmrb[27];
extern const uint8_t gm_soa9mnl4ahjud[8];
extern const uint8_t gm_soakgb2h3g40i[4];
extern const uint8_t gm_sod98slk3vnra[20];
extern const uint8_t gm_soddt1qk53ki9[8];
extern const uint8_t gm_soekcc5voj24d[18];
extern const uint8_t gm_sof77pc3u6m60[25];
extern const uint8_t gm_sog4l3h5q9oa6[84];
extern const uint8_t gm_sog6ie61bmisu[7];
extern const uint8_t gm_soimgd0jo62fr[28];
extern const uint8_t gm_soj8art8cj0h6[25];
extern const uint8_t gm_sojjfobemrapa[48];
extern const uint8_t gm_solbcai20h8gs[7];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_somb5c8vs83de[35];
extern const uint8_t gm_somhu4vltiil1[4];
extern const uint8_t gm_soohe0i8iafj3[20];
extern const uint8_t gm_soqhrfmr1feii[7];
extern const uint8_t gm_sotb03b2eqtp5[20];
extern const uint8_t gm_soulf4opjqcvv[10];
extern const uint8_t gm_sovg8lhrcqaa0[34];
extern const uint8_t gm_sovtt6julbcd8[12];
extern const uint8_t gm_sovv48653dnju[40];
extern const uint8_t gm_sp02qqgucmpt7[3];
extern const uint8_t gm_sp1cnbsshsv9k[18];
extern const uint8_t gm_sp2a19d61vbe0[4];
extern const uint8_t gm_sp30r3m0bk0fe[58];
extern const uint8_t gm_sp39731r4i1pk[10];
extern const uint8_t gm_sp3k6emq42nh4[10];
extern const uint8_t gm_sp3rdossibc7f[4];
extern const uint8_t gm_sp6v7m39nim1k[5];
extern const uint8_t gm_sp7cdd0n91vli[8];
extern const uint8_t gm_sp8o48ld4n4jq[24];
extern const uint8_t gm_sp8ppesjprts0[67];
extern const uint8_t gm_sp929adkqo1cd[93];
extern const uint8_t gm_spak5smc8j24b[14];
extern const uint8_t gm_spbqvmg1179vc[24];
extern const uint8_t gm_spe8t3e79vnal[7];
extern const uint8_t gm_spevct0q3cjgb[5];
extern const uint8_t gm_spf3a0kmdpgm5[6];
extern const uint8_t gm_spffvcegd6os6[6];
extern const uint8_t gm_spg6s3e4lci26[10];
extern const uint8_t gm_sphmte453j9c2[12];
extern const uint8_t gm_spiov306ab2eh[10];
extern const uint8_t gm_spit8mdn0781q[26];
extern const uint8_t gm_spmlh93537vbl[26];
extern const uint8_t gm_spmv5l6cklh5d[18];
extern const uint8_t gm_spn4jhv77b56t[23];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_spp1c7975jken[5];
extern const uint8_t gm_sppohbjp90mol[3];
extern const uint8_t gm_sprptr6qc36t4[176];
extern const uint8_t gm_spu2f0on5ea6g[70];
extern const uint8_t gm_spv9savsu9h0b[4];
extern const uint8_t gm_sq02q1bjdgrej[123];
extern const uint8_t gm_sq12h87ngj5nl[9];
extern const uint8_t gm_sq2e6tj3vu7de[10];
extern const uint8_t gm_sq5khm5l62ens[37];
extern const uint8_t gm_sq68mfjf87n5h[16];
extern const uint8_t gm_sq8if5trt5uq0[23];
extern const uint8_t gm_sq94kuvk30n36[6];
extern const uint8_t gm_sqahda31evi4f[9];
extern const uint8_t gm_sqas1r3k72n65[51];
extern const uint8_t gm_sqci13ris3rb0[16];
extern const uint8_t gm_sqcvjnsub5bfs[53];
extern const uint8_t gm_sqdfr4k3vea5p[4];
extern const uint8_t gm_sqg5j5mj6tkb3[77];
extern const uint8_t gm_sqhj00be09q5v[9];
extern const uint8_t gm_sqirjnd2segia[40];
extern const uint8_t gm_sqkcsn1qihjbl[41];
extern const uint8_t gm_sqks3pnobj8kr[36];
extern const uint8_t gm_sqldj8dr0j7rf[12];
extern const uint8_t gm_sqslcbfraugjg[8];
extern const uint8_t gm_sqtc9fffut4s2[13];
extern const uint8_t gm_sqtdrs7a8a9fj[5];
extern const uint8_t gm_sqtouugmg03b1[5];
extern const uint8_t gm_sqtrdhljiapb8[17];
extern const uint8_t gm_sqvepl1893o5g[3];
extern const uint8_t gm_sr0ifp0tsc2o8[82];
extern const uint8_t gm_sr244s00qj01d[3];
extern const uint8_t gm_sr249jcbafdbm[8];
extern const uint8_t gm_sr26j6lp0gfqo[11];
extern const uint8_t gm_sr2kfei26cj64[18];
extern const uint8_t gm_sr2qa646easkn[56];
extern const uint8_t gm_sr3d1fuhp5k5v[47];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr56mr8nmdqbt[5];
extern const uint8_t gm_sr60aeh9mn0b7[36];
extern const uint8_t gm_sr8de1o4do8v1[11];
extern const uint8_t gm_srbq5qj276c59[30];
extern const char gm_src2955num0q9tm[];
extern const char gm_src2u46tincrqmv[];
extern const char gm_src67rm113kplqs[];
extern const char gm_src6hq50r4rk7e6[];
extern const char gm_src94heo671ss5e[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcfde9lsgge1ld[];
extern const char gm_srcgc0h5so8ul3j[];
extern const char gm_srck9pqpjjfjkmq[];
extern const char gm_srckfibkpt681aa[];
extern const char gm_srcn13n69hd0cht[];
extern const char gm_srcns60k96jj1mt[];
extern const char gm_srco24pprak16p4[];
extern const char gm_srco4ljquuk5d87[];
extern const char gm_srcrchqfd7obmqe[];
extern const uint8_t gm_srcs6slmq8ak7[15];
extern const char gm_srcsk3h2du2ldnc[];
extern const uint8_t gm_srcsoo8lineh7[3];
extern const char gm_srcuiab49hlgv7g[];
extern const uint8_t gm_srefpimq1sas7[4];
extern const uint8_t gm_srg9h7ti0cg3a[25];
extern const uint8_t gm_srk5ceapd1q08[35];
extern const uint8_t gm_srk8hgivpmv60[18];
extern const uint8_t gm_srkue5qoqvtpg[41];
extern const uint8_t gm_srnejjd9belbk[18];
extern const uint8_t gm_srni26bloa03c[12];
extern const uint8_t gm_srol0ktjpbtfv[58];
extern const uint8_t gm_srq3d3uf3ufcd[16];
extern const uint8_t gm_srs4ljjaijhd2[24];
extern const uint8_t gm_srvjd672a5cf5[12];
extern const uint8_t gm_ss3lpq4se4ir5[5];
extern const uint8_t gm_ss4e1np28qvnl[11];
extern const uint8_t gm_ss6cscjfm4jfc[11];
extern const uint8_t gm_ss77f3h3rt6l8[30];
extern const uint8_t gm_ss7fs3kpfok5g[10];
extern const uint8_t gm_ss7pu45qp7oic[6];
extern const uint8_t gm_ss7qhfi2s00na[11];
extern const uint8_t gm_ss8fufid8t1o1[32];
extern const uint8_t gm_ss8mnjves3ogt[12];
extern const uint8_t gm_ss8q42tvppqf5[79];
extern const uint8_t gm_ss8v6rf5v54r7[9];
extern const uint8_t gm_ssbpo4qatmvlq[7];
extern const uint8_t gm_ssd6k1tnvttos[15];
extern const uint8_t gm_ssd7h3tuipgq5[55];
extern const uint8_t gm_sse9uo3ffn4rj[167];
extern const uint8_t gm_ssffver18si54[25];
extern const uint8_t gm_sshj97ls6n4f3[18];
extern const uint8_t gm_ssittsnqegtmd[16];
extern const uint8_t gm_ssk4a01soguqj[7];
extern const uint8_t gm_sskf3okq81n04[11];
extern const uint8_t gm_ssmuvuejgvj6b[27];
extern const uint8_t gm_ssor6j0m3frue[14];
extern const uint8_t gm_ssp6molhm7a6p[38];
extern const uint8_t gm_ssqifgr2icd6s[3];
extern const uint8_t gm_ssqnq2c6rlomr[60];
extern const uint8_t gm_ssru90kh143sf[57];
extern const uint8_t gm_st52k2850n5r5[5];
extern const uint8_t gm_st5nnur2j246q[36];
extern const uint8_t gm_st8ki5f85lc2j[13];
extern const uint8_t gm_st9n2vprlv3c1[22];
extern const uint8_t gm_sta33ql7gg6dk[46];
extern const uint8_t gm_staavgn0someg[56];
extern const uint8_t gm_stb45mimrpgat[22];
extern const uint8_t gm_stbhepq9jpndg[18];
extern const uint8_t gm_stbt78k7uqc0m[24];
extern const uint8_t gm_stc3e0j0moc2h[5];
extern const uint8_t gm_stdh0kbfgj33k[9];
extern const uint8_t gm_stidgejoe9ul2[11];
extern const uint8_t gm_stj03kcg480o9[89];
extern const uint8_t gm_stk3086jlthon[31];
extern const uint8_t gm_stl5olh2jfr0d[40];
extern const uint8_t gm_stmsadvf54k73[3];
extern const uint8_t gm_stnjfufi640fe[200];
extern const uint8_t gm_sto6ssj6r66e3[30];
extern const uint8_t gm_stq0db711o573[15];
extern const uint8_t gm_strsld72u30ds[9];
extern const uint8_t gm_su0agms0tqg5k[15];
extern const uint8_t gm_su13ngtdjura3[15];
extern const uint8_t gm_su1oqg46rlg2d[10];
extern const uint8_t gm_su2eceicte7s7[6];
extern const uint8_t gm_su5mku12ctc3k[92];
extern const uint8_t gm_su7ofilkdis5t[12];
extern const uint8_t gm_su823o267lacu[103];
extern const uint8_t gm_su8dibgnmpcpa[42];
extern const uint8_t gm_sua01pcqp9hid[29];
extern const uint8_t gm_suaek0bfou9a6[14];
extern const uint8_t gm_suctpm7bivu2g[48];
extern const uint8_t gm_sudnegb3umvac[12];
extern const uint8_t gm_sudt5i80tm2k2[121];
extern const uint8_t gm_sue26fe85rntf[5];
extern const uint8_t gm_sue4ionbe9lgh[21];
extern const uint8_t gm_sueub9r3m6fh4[39];
extern const uint8_t gm_sufil5dud65av[62];
extern const uint8_t gm_suio2i7004ufh[8];
extern const uint8_t gm_sujipgkhb2fih[8];
extern const uint8_t gm_sulfrs2bmdlu2[6];
extern const uint8_t gm_sumukbecpe78i[25];
extern const uint8_t gm_suno9ilftpfht[12];
extern const uint8_t gm_suor7sr2pkoei[12];
extern const uint8_t gm_supf808555d3d[13];
extern const uint8_t gm_sus38q16nfojv[7];
extern const uint8_t gm_sut5kfu0n4de9[5];
extern const uint8_t gm_sv10m8g115ng3[59];
extern const uint8_t gm_sv3d9namfmaua[9];
extern const uint8_t gm_sv61f25m0b9gs[4];
extern const uint8_t gm_sv89ta651gq7u[20];
extern const uint8_t gm_svaet5ugb1fj3[22];
extern const uint8_t gm_svdi2pk0uienp[45];
extern const uint8_t gm_svegu6hi5aibp[40];
extern const uint8_t gm_svghvlr5om8a6[29];
extern const uint8_t gm_svhavo13qha5k[4];
extern const uint8_t gm_svjma6m3jtkda[144];
extern const uint8_t gm_svkdb6kaja59r[7];
extern const uint8_t gm_svl5ddjf64ul7[18];
extern const uint8_t gm_svnpflkpvd513[5];
extern const uint8_t gm_svo5cmtmvr0t5[11];
extern const uint8_t gm_svqq3k9j6h1lu[8];
extern const uint8_t gm_svsegvhrrmf7h[18];
extern const uint8_t gm_svthrqc59hf0v[21];
extern const uint8_t gm_svv7om4nubgua[22];
extern const uint8_t gm_svv9dg17rf923[20];
extern const gm_tmpl gm_tpl00rv7vuig9ur;
extern const uint32_t gm_tpl00rv7vuig9ur_i[];
extern const gm_tmpl_piece gm_tpl00rv7vuig9ur_p[];
extern const gm_spec *const gm_tpl00rv7vuig9ur_s[];
extern const gm_spec *const gm_tpl028d8ncdt3eq_s[];
extern const gm_tmpl gm_tpl05osb04qe3ad;
extern const uint32_t gm_tpl05osb04qe3ad_i[];
extern const gm_tmpl_piece gm_tpl05osb04qe3ad_p[];
extern const gm_spec *const gm_tpl05osb04qe3ad_s[];
extern const gm_tmpl gm_tpl086m1ajg247c;
extern const uint32_t gm_tpl086m1ajg247c_i[];
extern const gm_tmpl_piece gm_tpl086m1ajg247c_p[];
extern const gm_spec *const gm_tpl086m1ajg247c_s[];
extern const gm_tmpl gm_tpl0c6dqa77t4d7;
extern const uint32_t gm_tpl0c6dqa77t4d7_i[];
extern const gm_tmpl_piece gm_tpl0c6dqa77t4d7_p[];
extern const gm_spec *const gm_tpl0c6dqa77t4d7_s[];
extern const gm_tmpl_piece gm_tpl0c7sat2t7j6v_p[];
extern const gm_tmpl_piece gm_tpl0e2i60vm7gtr_p[];
extern const uint32_t gm_tpl0e9lsd9cbqaf_i[];
extern const gm_spec *const gm_tpl0elencma14kh_s[];
extern const gm_tmpl_piece gm_tpl0emlhhlpmv0s_p[];
extern const gm_spec *const gm_tpl0emlhhlpmv0s_s[];
extern const uint32_t gm_tpl0epjr4745p10_i[];
extern const gm_spec *const gm_tpl0eumfheo3vtt_s[];
extern const gm_tmpl gm_tpl0fpifsdum8e8;
extern const uint32_t gm_tpl0fpifsdum8e8_i[];
extern const gm_tmpl_piece gm_tpl0fpifsdum8e8_p[];
extern const gm_spec *const gm_tpl0fpifsdum8e8_s[];
extern const uint32_t gm_tpl0i3m534oiqrt_i[];
extern const gm_tmpl gm_tpl0lggla435q5r;
extern const uint32_t gm_tpl0lggla435q5r_i[];
extern const gm_tmpl_piece gm_tpl0lggla435q5r_p[];
extern const gm_spec *const gm_tpl0lggla435q5r_s[];
extern const gm_tmpl gm_tpl0o80ilivc5vg;
extern const uint32_t gm_tpl0o80ilivc5vg_i[];
extern const gm_tmpl_piece gm_tpl0o80ilivc5vg_p[];
extern const gm_spec *const gm_tpl0o80ilivc5vg_s[];
extern const uint32_t gm_tpl0oli8trq10sp_i[];
extern const gm_spec *const gm_tpl0p9msdiklpek_s[];
extern const gm_tmpl gm_tpl0rcpsn4p91ap;
extern const uint32_t gm_tpl0rcpsn4p91ap_i[];
extern const gm_tmpl_piece gm_tpl0rcpsn4p91ap_p[];
extern const gm_spec *const gm_tpl0rcpsn4p91ap_s[];
extern const uint32_t gm_tpl0rhldcdavmcg_i[];
extern const uint32_t gm_tpl0rlavm9oqi24_i[];
extern const uint32_t gm_tpl0s5pedus6lo1_i[];
extern const gm_tmpl_piece gm_tpl0vock46lp3ec_p[];
extern const gm_tmpl gm_tpl15v8rvh46nek;
extern const uint32_t gm_tpl15v8rvh46nek_i[];
extern const gm_tmpl_piece gm_tpl15v8rvh46nek_p[];
extern const gm_spec *const gm_tpl15v8rvh46nek_s[];
extern const gm_spec *const gm_tpl1bno78mc58dl_s[];
extern const gm_spec *const gm_tpl1c419vqpem2n_s[];
extern const gm_spec *const gm_tpl1f7c1o805fpf_s[];
extern const gm_tmpl gm_tpl1jgkoe8u9299;
extern const uint32_t gm_tpl1jgkoe8u9299_i[];
extern const gm_tmpl_piece gm_tpl1jgkoe8u9299_p[];
extern const gm_spec *const gm_tpl1jgkoe8u9299_s[];
extern const uint32_t gm_tpl1o8uodh0pvjc_i[];
extern const uint32_t gm_tpl1q6o13b940dg_i[];
extern const gm_tmpl gm_tpl1qq6rf1tb5ds;
extern const uint32_t gm_tpl1qq6rf1tb5ds_i[];
extern const gm_tmpl_piece gm_tpl1qq6rf1tb5ds_p[];
extern const gm_spec *const gm_tpl1qq6rf1tb5ds_s[];
extern const gm_tmpl_piece gm_tpl1sdu3l536hkg_p[];
extern const uint32_t gm_tpl1trglbf33oss_i[];
extern const uint32_t gm_tpl1u8koiam5nmo_i[];
extern const gm_spec *const gm_tpl1u8koiam5nmo_s[];
extern const gm_spec *const gm_tpl20a4acojo21c_s[];
extern const gm_tmpl gm_tpl23mh8eh9cef6;
extern const uint32_t gm_tpl23mh8eh9cef6_i[];
extern const gm_tmpl_piece gm_tpl23mh8eh9cef6_p[];
extern const gm_spec *const gm_tpl23mh8eh9cef6_s[];
extern const gm_tmpl_piece gm_tpl29spsi1atllj_p[];
extern const uint32_t gm_tpl2arnv1ofugei_i[];
extern const gm_tmpl gm_tpl2elhnsa5eket;
extern const uint32_t gm_tpl2elhnsa5eket_i[];
extern const gm_tmpl_piece gm_tpl2elhnsa5eket_p[];
extern const gm_spec *const gm_tpl2elhnsa5eket_s[];
extern const uint32_t gm_tpl2fb8qlpeqlet_i[];
extern const gm_tmpl gm_tpl2gebin91ghlu;
extern const uint32_t gm_tpl2gebin91ghlu_i[];
extern const gm_tmpl_piece gm_tpl2gebin91ghlu_p[];
extern const gm_spec *const gm_tpl2gebin91ghlu_s[];
extern const uint32_t gm_tpl2jsq89buriv9_i[];
extern const gm_tmpl gm_tpl2lqr5lnbpsvm;
extern const uint32_t gm_tpl2lqr5lnbpsvm_i[];
extern const gm_tmpl_piece gm_tpl2lqr5lnbpsvm_p[];
extern const gm_spec *const gm_tpl2lqr5lnbpsvm_s[];
extern const gm_tmpl gm_tpl2od99j0nh2ah;
extern const uint32_t gm_tpl2od99j0nh2ah_i[];
extern const gm_tmpl_piece gm_tpl2od99j0nh2ah_p[];
extern const gm_spec *const gm_tpl2od99j0nh2ah_s[];
extern const gm_tmpl gm_tpl2re1r0fre48m;
extern const uint32_t gm_tpl2re1r0fre48m_i[];
extern const gm_tmpl_piece gm_tpl2re1r0fre48m_p[];
extern const gm_spec *const gm_tpl2re1r0fre48m_s[];
extern const gm_tmpl gm_tpl2t32b8pbge3k;
extern const uint32_t gm_tpl2t32b8pbge3k_i[];
extern const gm_tmpl_piece gm_tpl2t32b8pbge3k_p[];
extern const gm_spec *const gm_tpl2t32b8pbge3k_s[];
extern const gm_spec *const gm_tpl344kemfor61g_s[];
extern const gm_tmpl_piece gm_tpl34lim186g0fm_p[];
extern const gm_spec *const gm_tpl352s0p85j412_s[];
extern const gm_tmpl gm_tpl386j11hdkrib;
extern const uint32_t gm_tpl386j11hdkrib_i[];
extern const gm_tmpl_piece gm_tpl386j11hdkrib_p[];
extern const gm_spec *const gm_tpl386j11hdkrib_s[];
extern const gm_spec *const gm_tpl3dk57j0u1551_s[];
extern const gm_spec *const gm_tpl3melp777ubs8_s[];
extern const gm_spec *const gm_tpl3ssq6hkk3qrj_s[];
extern const uint32_t gm_tpl3tcah2c39gjk_i[];
extern const uint32_t gm_tpl3vt9nasckl6p_i[];
extern const gm_tmpl gm_tpl409di1gnsfit;
extern const uint32_t gm_tpl409di1gnsfit_i[];
extern const gm_tmpl_piece gm_tpl409di1gnsfit_p[];
extern const gm_spec *const gm_tpl409di1gnsfit_s[];
extern const gm_spec *const gm_tpl40m4ah8dc3ae_s[];
extern const gm_spec *const gm_tpl44lhnt293q4f_s[];
extern const gm_spec *const gm_tpl45q9srugpqts_s[];
extern const gm_tmpl gm_tpl46u099ch4aa2;
extern const uint32_t gm_tpl46u099ch4aa2_i[];
extern const gm_tmpl_piece gm_tpl46u099ch4aa2_p[];
extern const gm_spec *const gm_tpl46u099ch4aa2_s[];
extern const uint32_t gm_tpl4agmckd5aebn_i[];
extern const uint32_t gm_tpl4egrmgrt7crq_i[];
extern const gm_tmpl gm_tpl4fsqp48pmnd1;
extern const uint32_t gm_tpl4fsqp48pmnd1_i[];
extern const gm_tmpl_piece gm_tpl4fsqp48pmnd1_p[];
extern const gm_spec *const gm_tpl4fsqp48pmnd1_s[];
extern const gm_tmpl_piece gm_tpl4g6bpqlb10dt_p[];
extern const uint32_t gm_tpl4isjs1bg9fhg_i[];
extern const gm_tmpl_piece gm_tpl4kmab8oiki17_p[];
extern const gm_tmpl_piece gm_tpl4mhnbmvg0r80_p[];
extern const gm_spec *const gm_tpl4n3cnfr6vo96_s[];
extern const gm_tmpl_piece gm_tpl4upfck3qu2er_p[];
extern const gm_tmpl gm_tpl51u3ki3ilqou;
extern const uint32_t gm_tpl51u3ki3ilqou_i[];
extern const gm_tmpl_piece gm_tpl51u3ki3ilqou_p[];
extern const gm_spec *const gm_tpl51u3ki3ilqou_s[];
extern const gm_tmpl gm_tpl53ihvkdedd31;
extern const uint32_t gm_tpl53ihvkdedd31_i[];
extern const gm_tmpl_piece gm_tpl53ihvkdedd31_p[];
extern const gm_spec *const gm_tpl53ihvkdedd31_s[];
extern const uint32_t gm_tpl54tnh29jjfju_i[];
extern const gm_spec *const gm_tpl54tnh29jjfju_s[];
extern const uint32_t gm_tpl56mvlv70ecs8_i[];
extern const gm_tmpl gm_tpl59iq1fkasntv;
extern const uint32_t gm_tpl59iq1fkasntv_i[];
extern const gm_tmpl_piece gm_tpl59iq1fkasntv_p[];
extern const gm_spec *const gm_tpl59iq1fkasntv_s[];
extern const gm_spec *const gm_tpl5a82k57h7h7l_s[];
extern const gm_tmpl_piece gm_tpl5a8og2hcltt3_p[];
extern const gm_tmpl_piece gm_tpl5cbugllfe764_p[];
extern const gm_spec *const gm_tpl5gsbuafad9iq_s[];
extern const uint32_t gm_tpl5ib07ttm8l1f_i[];
extern const gm_spec *const gm_tpl5kgb1tfsut02_s[];
extern const uint32_t gm_tpl5ldtdub2029b_i[];
extern const uint32_t gm_tpl5prdhjdrg194_i[];
extern const uint32_t gm_tpl5r25bpo8hobt_i[];
extern const uint32_t gm_tpl5s6q12qjusi2_i[];
extern const gm_tmpl_piece gm_tpl5svfna5ij5ui_p[];
extern const gm_spec *const gm_tpl5u1243j7rbdp_s[];
extern const gm_tmpl_piece gm_tpl5vfcnh2qs08h_p[];
extern const gm_tmpl gm_tpl60bi48lvp2qn;
extern const uint32_t gm_tpl60bi48lvp2qn_i[];
extern const gm_tmpl_piece gm_tpl60bi48lvp2qn_p[];
extern const gm_spec *const gm_tpl60bi48lvp2qn_s[];
extern const gm_tmpl gm_tpl60na9lt7qpkj;
extern const uint32_t gm_tpl60na9lt7qpkj_i[];
extern const gm_tmpl_piece gm_tpl60na9lt7qpkj_p[];
extern const gm_spec *const gm_tpl60na9lt7qpkj_s[];
extern const gm_spec *const gm_tpl6186pbdul6ge_s[];
extern const gm_tmpl_piece gm_tpl63iuq3je4sbr_p[];
extern const gm_tmpl_piece gm_tpl642cf7k81lop_p[];
extern const uint32_t gm_tpl64ltc7suc5qg_i[];
extern const gm_tmpl_piece gm_tpl64qrh372lslh_p[];
extern const gm_spec *const gm_tpl65jqebqot15g_s[];
extern const gm_spec *const gm_tpl68ptcev1olm6_s[];
extern const gm_tmpl_piece gm_tpl69qlgb4nvkqp_p[];
extern const gm_tmpl gm_tpl6aun18n95934;
extern const uint32_t gm_tpl6aun18n95934_i[];
extern const gm_tmpl_piece gm_tpl6aun18n95934_p[];
extern const gm_spec *const gm_tpl6aun18n95934_s[];
extern const gm_tmpl_piece gm_tpl6boglt2rkmh4_p[];
extern const uint32_t gm_tpl6f612gert49l_i[];
extern const gm_tmpl gm_tpl6fm59pne5ng7;
extern const uint32_t gm_tpl6fm59pne5ng7_i[];
extern const gm_tmpl_piece gm_tpl6fm59pne5ng7_p[];
extern const gm_spec *const gm_tpl6fm59pne5ng7_s[];
extern const gm_tmpl gm_tpl6hqg4qptvadc;
extern const uint32_t gm_tpl6hqg4qptvadc_i[];
extern const gm_tmpl_piece gm_tpl6hqg4qptvadc_p[];
extern const gm_spec *const gm_tpl6hqg4qptvadc_s[];
extern const uint32_t gm_tpl6itong91gv3f_i[];
extern const gm_spec *const gm_tpl6itong91gv3f_s[];
extern const uint32_t gm_tpl6lgf07g31gim_i[];
extern const gm_tmpl_piece gm_tpl6lpvgmmqlalm_p[];
extern const uint32_t gm_tpl6m9kug8eghlg_i[];
extern const gm_spec *const gm_tpl6q4b2p6tude6_s[];
extern const gm_spec *const gm_tpl6r9reg6pnruq_s[];
extern const uint32_t gm_tpl6rgl0akrj87c_i[];
extern const uint32_t gm_tpl6tnfk0d9dl8e_i[];
extern const gm_spec *const gm_tpl6tu8f1h1mg85_s[];
extern const gm_tmpl gm_tpl6ue06erksjt1;
extern const uint32_t gm_tpl6ue06erksjt1_i[];
extern const gm_tmpl_piece gm_tpl6ue06erksjt1_p[];
extern const gm_spec *const gm_tpl6ue06erksjt1_s[];
extern const gm_tmpl gm_tpl7077ik6tacjs;
extern const uint32_t gm_tpl7077ik6tacjs_i[];
extern const gm_tmpl_piece gm_tpl7077ik6tacjs_p[];
extern const gm_spec *const gm_tpl7077ik6tacjs_s[];
extern const gm_tmpl gm_tpl70tkged35ahl;
extern const uint32_t gm_tpl70tkged35ahl_i[];
extern const gm_tmpl_piece gm_tpl70tkged35ahl_p[];
extern const gm_spec *const gm_tpl70tkged35ahl_s[];
extern const gm_tmpl_piece gm_tpl75b43ohtuvq2_p[];
extern const uint32_t gm_tpl78lk9ugsmc0b_i[];
extern const gm_tmpl_piece gm_tpl78lk9ugsmc0b_p[];
extern const gm_tmpl gm_tpl7b1ibjg22p4i;
extern const uint32_t gm_tpl7b1ibjg22p4i_i[];
extern const gm_tmpl_piece gm_tpl7b1ibjg22p4i_p[];
extern const gm_spec *const gm_tpl7b1ibjg22p4i_s[];
extern const gm_tmpl gm_tpl7b2kb2ainpff;
extern const uint32_t gm_tpl7b2kb2ainpff_i[];
extern const gm_tmpl_piece gm_tpl7b2kb2ainpff_p[];
extern const gm_spec *const gm_tpl7b2kb2ainpff_s[];
extern const gm_tmpl_piece gm_tpl7cjap0b34jjm_p[];
extern const gm_tmpl gm_tpl7e5tr64a0u6e;
extern const uint32_t gm_tpl7e5tr64a0u6e_i[];
extern const gm_tmpl_piece gm_tpl7e5tr64a0u6e_p[];
extern const gm_spec *const gm_tpl7e5tr64a0u6e_s[];
extern const gm_tmpl_piece gm_tpl7eehu7c1eqka_p[];
extern const gm_tmpl_piece gm_tpl7f353bgqsspm_p[];
extern const uint32_t gm_tpl7ilj5n9objtq_i[];
extern const gm_tmpl gm_tpl7jcipkfrf2s5;
extern const uint32_t gm_tpl7jcipkfrf2s5_i[];
extern const gm_tmpl_piece gm_tpl7jcipkfrf2s5_p[];
extern const gm_spec *const gm_tpl7jcipkfrf2s5_s[];
extern const gm_tmpl gm_tpl7jm92eald8b2;
extern const uint32_t gm_tpl7jm92eald8b2_i[];
extern const gm_tmpl_piece gm_tpl7jm92eald8b2_p[];
extern const gm_spec *const gm_tpl7jm92eald8b2_s[];
extern const uint32_t gm_tpl7kdhh1egc9gc_i[];
extern const uint32_t gm_tpl7meurf74nbc1_i[];
extern const gm_tmpl_piece gm_tpl7net9ifts13e_p[];
extern const uint32_t gm_tpl7oj2vfshts60_i[];
extern const uint32_t gm_tpl7pm1mtuteh6j_i[];
extern const gm_tmpl_piece gm_tpl7t589bv3t4us_p[];
extern const gm_tmpl gm_tpl80avf3gokjno;
extern const uint32_t gm_tpl80avf3gokjno_i[];
extern const gm_tmpl_piece gm_tpl80avf3gokjno_p[];
extern const gm_spec *const gm_tpl80avf3gokjno_s[];
extern const uint32_t gm_tpl82jcbmk7trf0_i[];
extern const gm_spec *const gm_tpl84s3o9ou695u_s[];
extern const gm_tmpl_piece gm_tpl8e3bstsiunnf_p[];
extern const gm_tmpl gm_tpl8f1efhudc5d4;
extern const uint32_t gm_tpl8f1efhudc5d4_i[];
extern const gm_tmpl_piece gm_tpl8f1efhudc5d4_p[];
extern const gm_spec *const gm_tpl8f1efhudc5d4_s[];
extern const gm_spec *const gm_tpl8gj5o7rmo2fl_s[];
extern const gm_tmpl_piece gm_tpl8pjr7njsa2l2_p[];
extern const gm_spec *const gm_tpl8qng452btr2a_s[];
extern const gm_tmpl gm_tpl8ssnfo686ogd;
extern const uint32_t gm_tpl8ssnfo686ogd_i[];
extern const gm_tmpl_piece gm_tpl8ssnfo686ogd_p[];
extern const gm_spec *const gm_tpl8ssnfo686ogd_s[];
extern const gm_spec *const gm_tpl8un0qv11eeom_s[];
extern const uint32_t gm_tpl90il9jd672g8_i[];
extern const gm_spec *const gm_tpl91b7sjgnmine_s[];
extern const gm_tmpl_piece gm_tpl94ei7rae9si2_p[];
extern const gm_tmpl gm_tpl99gkjqjgohl8;
extern const uint32_t gm_tpl99gkjqjgohl8_i[];
extern const gm_tmpl_piece gm_tpl99gkjqjgohl8_p[];
extern const gm_spec *const gm_tpl99gkjqjgohl8_s[];
extern const uint32_t gm_tpl9bgt4fcokuq6_i[];
extern const gm_tmpl_piece gm_tpl9cnobsjbh0r2_p[];
extern const gm_tmpl_piece gm_tpl9e18q8to9md2_p[];
extern const gm_tmpl gm_tpl9iaqf5bbsv8o;
extern const uint32_t gm_tpl9iaqf5bbsv8o_i[];
extern const gm_tmpl_piece gm_tpl9iaqf5bbsv8o_p[];
extern const gm_spec *const gm_tpl9iaqf5bbsv8o_s[];
extern const gm_tmpl gm_tpl9ibjmfjq0iar;
extern const uint32_t gm_tpl9ibjmfjq0iar_i[];
extern const gm_tmpl_piece gm_tpl9ibjmfjq0iar_p[];
extern const gm_spec *const gm_tpl9ibjmfjq0iar_s[];
extern const gm_spec *const gm_tpl9jpnn57fadge_s[];
extern const gm_tmpl gm_tpl9jrfnomsrfk1;
extern const uint32_t gm_tpl9jrfnomsrfk1_i[];
extern const gm_tmpl_piece gm_tpl9jrfnomsrfk1_p[];
extern const gm_spec *const gm_tpl9jrfnomsrfk1_s[];
extern const gm_tmpl gm_tpl9kqhb5r0uube;
extern const uint32_t gm_tpl9kqhb5r0uube_i[];
extern const gm_tmpl_piece gm_tpl9kqhb5r0uube_p[];
extern const gm_spec *const gm_tpl9kqhb5r0uube_s[];
extern const gm_tmpl gm_tpl9kt3nn7p3a92;
extern const uint32_t gm_tpl9kt3nn7p3a92_i[];
extern const gm_tmpl_piece gm_tpl9kt3nn7p3a92_p[];
extern const gm_spec *const gm_tpl9kt3nn7p3a92_s[];
extern const gm_spec *const gm_tpl9qc0voknsp7g_s[];
extern const gm_spec *const gm_tpl9qg0hlqqke7e_s[];
extern const gm_spec *const gm_tpl9ufa4j1b7kal_s[];
extern const gm_tmpl_piece gm_tpl9uslg4i3oo2s_p[];
extern const gm_tmpl_piece gm_tpl9v7lb7n4a602_p[];
extern const gm_spec *const gm_tpla0a5a633lqve_s[];
extern const gm_tmpl gm_tpla1fscog446dv;
extern const uint32_t gm_tpla1fscog446dv_i[];
extern const gm_tmpl_piece gm_tpla1fscog446dv_p[];
extern const gm_spec *const gm_tpla1fscog446dv_s[];
extern const uint32_t gm_tpla1i8rr6vfju7_i[];
extern const gm_tmpl gm_tpla4jdv6pnguh4;
extern const uint32_t gm_tpla4jdv6pnguh4_i[];
extern const gm_tmpl_piece gm_tpla4jdv6pnguh4_p[];
extern const gm_spec *const gm_tpla4jdv6pnguh4_s[];
extern const gm_spec *const gm_tpla6b7o385jo3o_s[];
extern const gm_tmpl gm_tplaahjt316h1v3;
extern const uint32_t gm_tplaahjt316h1v3_i[];
extern const gm_tmpl_piece gm_tplaahjt316h1v3_p[];
extern const gm_spec *const gm_tplaahjt316h1v3_s[];
extern const gm_tmpl_piece gm_tplae28pp9b49u1_p[];
extern const gm_spec *const gm_tplahe2bplk207i_s[];
extern const gm_tmpl_piece gm_tplaka4u9f9dfvk_p[];
extern const gm_spec *const gm_tplaljstchd88ft_s[];
extern const gm_spec *const gm_tplanhmvcr622qo_s[];
extern const gm_tmpl_piece gm_tplaoelja80vfud_p[];
extern const gm_spec *const gm_tplb1gestv9ofck_s[];
extern const gm_tmpl_piece gm_tplb2ihdc8dbskd_p[];
extern const gm_spec *const gm_tplb5ldvki5nntc_s[];
extern const uint32_t gm_tplb899rpghqa93_i[];
extern const gm_tmpl_piece gm_tplb899rpghqa93_p[];
extern const gm_tmpl gm_tplb8kabsvo7ffq;
extern const uint32_t gm_tplb8kabsvo7ffq_i[];
extern const gm_tmpl_piece gm_tplb8kabsvo7ffq_p[];
extern const gm_spec *const gm_tplb8kabsvo7ffq_s[];
extern const gm_tmpl gm_tplbbopfj3f21eb;
extern const uint32_t gm_tplbbopfj3f21eb_i[];
extern const gm_tmpl_piece gm_tplbbopfj3f21eb_p[];
extern const gm_spec *const gm_tplbbopfj3f21eb_s[];
extern const gm_tmpl_piece gm_tplbds9vab28sq8_p[];
extern const gm_spec *const gm_tplbfdkthp45ai4_s[];
extern const uint32_t gm_tplbh7305mc9stu_i[];
extern const gm_tmpl_piece gm_tplblrluopde8aq_p[];
extern const gm_tmpl gm_tplbmcpcu1c6osb;
extern const uint32_t gm_tplbmcpcu1c6osb_i[];
extern const gm_tmpl_piece gm_tplbmcpcu1c6osb_p[];
extern const gm_spec *const gm_tplbmcpcu1c6osb_s[];
extern const gm_tmpl gm_tplbo11j4rgqkb3;
extern const uint32_t gm_tplbo11j4rgqkb3_i[];
extern const gm_tmpl_piece gm_tplbo11j4rgqkb3_p[];
extern const gm_spec *const gm_tplbo11j4rgqkb3_s[];
extern const gm_tmpl_piece gm_tplbuqsocd18odl_p[];
extern const gm_tmpl_piece gm_tplc1tlvqjnir84_p[];
extern const gm_spec *const gm_tplc3kt858jk6jp_s[];
extern const uint32_t gm_tplc65rc46hqohp_i[];
extern const gm_spec *const gm_tplc70rik6173ge_s[];
extern const gm_spec *const gm_tplc8kkdoja48ii_s[];
extern const gm_tmpl_piece gm_tplc8t6jcht87o4_p[];
extern const gm_spec *const gm_tplc8t6jcht87o4_s[];
extern const gm_tmpl gm_tplc9tp23qd34hn;
extern const uint32_t gm_tplc9tp23qd34hn_i[];
extern const gm_tmpl_piece gm_tplc9tp23qd34hn_p[];
extern const gm_spec *const gm_tplc9tp23qd34hn_s[];
extern const uint32_t gm_tplcb1495nujsb7_i[];
extern const gm_tmpl_piece gm_tplcbc0rm8gc6d9_p[];
extern const gm_tmpl gm_tplceemmmm7iuq6;
extern const uint32_t gm_tplceemmmm7iuq6_i[];
extern const gm_tmpl_piece gm_tplceemmmm7iuq6_p[];
extern const gm_spec *const gm_tplceemmmm7iuq6_s[];
extern const gm_tmpl gm_tplceihv99elj2t;
extern const uint32_t gm_tplceihv99elj2t_i[];
extern const gm_tmpl_piece gm_tplceihv99elj2t_p[];
extern const gm_spec *const gm_tplceihv99elj2t_s[];
extern const uint32_t gm_tplcjeg5mjcrb8d_i[];
extern const uint32_t gm_tplckqdtjm5kt6s_i[];
extern const gm_tmpl_piece gm_tplcpp8u5i709mj_p[];
extern const gm_tmpl_piece gm_tplcqfaq9vjn7hh_p[];
extern const gm_spec *const gm_tplcqfaq9vjn7hh_s[];
extern const gm_spec *const gm_tpld1hhk0kef14l_s[];
extern const uint32_t gm_tpld2oe6ri57dvm_i[];
extern const uint32_t gm_tpld5inhq0v5s9r_i[];
extern const gm_tmpl gm_tplde4760b0jcjn;
extern const uint32_t gm_tplde4760b0jcjn_i[];
extern const gm_tmpl_piece gm_tplde4760b0jcjn_p[];
extern const gm_spec *const gm_tplde4760b0jcjn_s[];
extern const uint32_t gm_tpldg1m204qb08c_i[];
extern const gm_spec *const gm_tpldg1m204qb08c_s[];
extern const gm_tmpl gm_tpldiv6dh0or1km;
extern const uint32_t gm_tpldiv6dh0or1km_i[];
extern const gm_tmpl_piece gm_tpldiv6dh0or1km_p[];
extern const gm_spec *const gm_tpldiv6dh0or1km_s[];
extern const gm_tmpl gm_tpldm28gt81dafq;
extern const uint32_t gm_tpldm28gt81dafq_i[];
extern const gm_tmpl_piece gm_tpldm28gt81dafq_p[];
extern const gm_spec *const gm_tpldm28gt81dafq_s[];
extern const gm_tmpl gm_tpldqjt9kdk4ntt;
extern const uint32_t gm_tpldqjt9kdk4ntt_i[];
extern const gm_tmpl_piece gm_tpldqjt9kdk4ntt_p[];
extern const gm_spec *const gm_tpldqjt9kdk4ntt_s[];
extern const gm_spec *const gm_tpldqr3c69jgnqi_s[];
extern const uint32_t gm_tpldqrk6ll2jb23_i[];
extern const gm_spec *const gm_tpldqrk6ll2jb23_s[];
extern const gm_tmpl_piece gm_tpldrfjfgoqe179_p[];
extern const uint32_t gm_tpldsg332pn89g6_i[];
extern const uint32_t gm_tpldtecn6n5hb86_i[];
extern const gm_tmpl gm_tpldu1003b7br77;
extern const uint32_t gm_tpldu1003b7br77_i[];
extern const gm_tmpl_piece gm_tpldu1003b7br77_p[];
extern const gm_spec *const gm_tpldu1003b7br77_s[];
extern const gm_tmpl_piece gm_tplduutdqd8m5r5_p[];
extern const gm_tmpl gm_tple6e96jcr39fk;
extern const uint32_t gm_tple6e96jcr39fk_i[];
extern const gm_tmpl_piece gm_tple6e96jcr39fk_p[];
extern const gm_spec *const gm_tple6e96jcr39fk_s[];
extern const gm_tmpl gm_tple83f280583pu;
extern const uint32_t gm_tple83f280583pu_i[];
extern const gm_tmpl_piece gm_tple83f280583pu_p[];
extern const gm_spec *const gm_tple83f280583pu_s[];
extern const gm_tmpl gm_tplearne4k3u61l;
extern const uint32_t gm_tplearne4k3u61l_i[];
extern const gm_tmpl_piece gm_tplearne4k3u61l_p[];
extern const gm_spec *const gm_tplearne4k3u61l_s[];
extern const gm_tmpl gm_tpleb7ph7fjnlbm;
extern const uint32_t gm_tpleb7ph7fjnlbm_i[];
extern const gm_tmpl_piece gm_tpleb7ph7fjnlbm_p[];
extern const gm_spec *const gm_tpleb7ph7fjnlbm_s[];
extern const gm_spec *const gm_tpled61een8fpfm_s[];
extern const uint32_t gm_tplee1qkrn1cq16_i[];
extern const uint32_t gm_tplehc5f52ftol1_i[];
extern const uint32_t gm_tplei9v853i04sp_i[];
extern const uint32_t gm_tpleiji4s5drk3o_i[];
extern const uint32_t gm_tplej21mtlj140h_i[];
extern const gm_spec *const gm_tplep4rfqi7to9g_s[];
extern const gm_tmpl_piece gm_tples1m1m9iv6b0_p[];
extern const gm_tmpl_piece gm_tpleth0e0pd50mr_p[];
extern const gm_spec *const gm_tplf0dvnr2mq4ft_s[];
extern const gm_tmpl_piece gm_tplf29dvd2t05l7_p[];
extern const gm_tmpl_piece gm_tplf579fe8ol0qp_p[];
extern const gm_tmpl_piece gm_tplf6hbp7abojsd_p[];
extern const gm_tmpl gm_tplf8sk1emh7h9k;
extern const uint32_t gm_tplf8sk1emh7h9k_i[];
extern const gm_tmpl_piece gm_tplf8sk1emh7h9k_p[];
extern const gm_spec *const gm_tplf8sk1emh7h9k_s[];
extern const gm_tmpl_piece gm_tplfc7pk3lpk6ih_p[];
extern const gm_tmpl gm_tplfdsuiujvavc8;
extern const uint32_t gm_tplfdsuiujvavc8_i[];
extern const gm_tmpl_piece gm_tplfdsuiujvavc8_p[];
extern const gm_spec *const gm_tplfdsuiujvavc8_s[];
extern const gm_tmpl_piece gm_tplfn2gtiov604m_p[];
extern const gm_tmpl_piece gm_tplfpi7koctqa7b_p[];
extern const gm_tmpl gm_tplfr9bfp6t7vb7;
extern const uint32_t gm_tplfr9bfp6t7vb7_i[];
extern const gm_tmpl_piece gm_tplfr9bfp6t7vb7_p[];
extern const gm_spec *const gm_tplfr9bfp6t7vb7_s[];
extern const gm_tmpl_piece gm_tplfsrd1mgov7nd_p[];
extern const gm_spec *const gm_tplftg0h8omro11_s[];
extern const gm_tmpl gm_tplfv85d3oogq60;
extern const uint32_t gm_tplfv85d3oogq60_i[];
extern const gm_tmpl_piece gm_tplfv85d3oogq60_p[];
extern const gm_spec *const gm_tplfv85d3oogq60_s[];
extern const gm_tmpl gm_tplg0lh6vujmm6o;
extern const uint32_t gm_tplg0lh6vujmm6o_i[];
extern const gm_tmpl_piece gm_tplg0lh6vujmm6o_p[];
extern const gm_spec *const gm_tplg0lh6vujmm6o_s[];
extern const gm_tmpl_piece gm_tplg2qlrjk1sunc_p[];
extern const uint32_t gm_tplg4866gcgr837_i[];
extern const gm_tmpl gm_tplg575kk57c4i8;
extern const uint32_t gm_tplg575kk57c4i8_i[];
extern const gm_tmpl_piece gm_tplg575kk57c4i8_p[];
extern const gm_spec *const gm_tplg575kk57c4i8_s[];
extern const uint32_t gm_tplg6m9d2l6np6r_i[];
extern const gm_tmpl_piece gm_tplg91jq41nbbkt_p[];
extern const uint32_t gm_tplggnuionimjk9_i[];
extern const gm_spec *const gm_tplgism5t1v67p6_s[];
extern const gm_tmpl gm_tplgm3gpate6ntg;
extern const uint32_t gm_tplgm3gpate6ntg_i[];
extern const gm_tmpl_piece gm_tplgm3gpate6ntg_p[];
extern const gm_spec *const gm_tplgm3gpate6ntg_s[];
extern const gm_spec *const gm_tplgniq1bprrgpo_s[];
extern const uint32_t gm_tplgr5ke8m2gifs_i[];
extern const uint32_t gm_tplgv981r1ornoo_i[];
extern const uint32_t gm_tplgvu725182gad_i[];
extern const gm_tmpl gm_tplh0kdp5708tgq;
extern const uint32_t gm_tplh0kdp5708tgq_i[];
extern const gm_tmpl_piece gm_tplh0kdp5708tgq_p[];
extern const gm_spec *const gm_tplh0kdp5708tgq_s[];
extern const uint32_t gm_tplh13ohn48i2rp_i[];
extern const uint32_t gm_tplh1blptpemhkl_i[];
extern const uint32_t gm_tplh78gsuiavvas_i[];
extern const gm_tmpl gm_tplh99fh88dm5hg;
extern const uint32_t gm_tplh99fh88dm5hg_i[];
extern const gm_tmpl_piece gm_tplh99fh88dm5hg_p[];
extern const gm_spec *const gm_tplh99fh88dm5hg_s[];
extern const gm_tmpl gm_tplhakpdnmel75a;
extern const uint32_t gm_tplhakpdnmel75a_i[];
extern const gm_tmpl_piece gm_tplhakpdnmel75a_p[];
extern const gm_spec *const gm_tplhakpdnmel75a_s[];
extern const gm_tmpl_piece gm_tplhatoh83mi4is_p[];
extern const uint32_t gm_tplhdrbi5vdvbe6_i[];
extern const gm_tmpl_piece gm_tplhiqpct20jd67_p[];
extern const gm_spec *const gm_tplhonv8g349dv9_s[];
extern const uint32_t gm_tplhr6emralh8q6_i[];
extern const gm_tmpl gm_tplht122d0ji4km;
extern const uint32_t gm_tplht122d0ji4km_i[];
extern const gm_tmpl_piece gm_tplht122d0ji4km_p[];
extern const gm_spec *const gm_tplht122d0ji4km_s[];
extern const gm_tmpl gm_tpli2vu74n9ss6f;
extern const uint32_t gm_tpli2vu74n9ss6f_i[];
extern const gm_tmpl_piece gm_tpli2vu74n9ss6f_p[];
extern const gm_spec *const gm_tpli2vu74n9ss6f_s[];
extern const gm_spec *const gm_tpli3i5m2srtl1a_s[];
extern const uint32_t gm_tpli7hldrrhg7sr_i[];
extern const gm_spec *const gm_tpli8aunvo88ks7_s[];
extern const uint32_t gm_tpli8blk453jgvg_i[];
extern const gm_tmpl_piece gm_tpli8blk453jgvg_p[];
extern const gm_spec *const gm_tpli8blk453jgvg_s[];
extern const gm_tmpl_piece gm_tpli9mr2dqh2vqo_p[];
extern const gm_tmpl_piece gm_tplibfhnj0illo7_p[];
extern const gm_tmpl_piece gm_tplicmhpq9e6sbc_p[];
extern const gm_tmpl_piece gm_tplidb7upjrao3q_p[];
extern const gm_tmpl_piece gm_tplidl0tsmrpak6_p[];
extern const gm_tmpl_piece gm_tplilne6f8eq90i_p[];
extern const gm_tmpl_piece gm_tpliq8p2spcvq06_p[];
extern const gm_spec *const gm_tpliq8p2spcvq06_s[];
extern const uint32_t gm_tpliqi7pna59a9o_i[];
extern const gm_tmpl gm_tplirssmhh6k0ov;
extern const uint32_t gm_tplirssmhh6k0ov_i[];
extern const gm_tmpl_piece gm_tplirssmhh6k0ov_p[];
extern const gm_spec *const gm_tplirssmhh6k0ov_s[];
extern const gm_tmpl gm_tplit8jkrg5bt3p;
extern const uint32_t gm_tplit8jkrg5bt3p_i[];
extern const gm_tmpl_piece gm_tplit8jkrg5bt3p_p[];
extern const gm_spec *const gm_tplit8jkrg5bt3p_s[];
extern const gm_spec *const gm_tpliufjdlri3svp_s[];
extern const gm_spec *const gm_tplj0vaqlfn7orc_s[];
extern const uint32_t gm_tplj3bqjm2hv786_i[];
extern const gm_tmpl_piece gm_tplj6imuu9dopvn_p[];
extern const gm_tmpl gm_tpljf9iocqf0fr6;
extern const uint32_t gm_tpljf9iocqf0fr6_i[];
extern const gm_tmpl_piece gm_tpljf9iocqf0fr6_p[];
extern const gm_spec *const gm_tpljf9iocqf0fr6_s[];
extern const gm_tmpl gm_tpljhar6jmbtsst;
extern const uint32_t gm_tpljhar6jmbtsst_i[];
extern const gm_tmpl_piece gm_tpljhar6jmbtsst_p[];
extern const gm_spec *const gm_tpljhar6jmbtsst_s[];
extern const gm_tmpl_piece gm_tpljkecvj49gp71_p[];
extern const uint32_t gm_tpljm6mn1j3nrs6_i[];
extern const gm_tmpl_piece gm_tpljnlsd7076tqd_p[];
extern const uint32_t gm_tpljp2husef3b2l_i[];
extern const uint32_t gm_tpljq1be78i0ptp_i[];
extern const uint32_t gm_tpljqhtbatb6393_i[];
extern const gm_tmpl_piece gm_tpljqlencphm8mb_p[];
extern const uint32_t gm_tpljrnhpq6u2o61_i[];
extern const gm_spec *const gm_tpljt2av4h7c132_s[];
extern const uint32_t gm_tpljubfenqh4454_i[];
extern const gm_tmpl gm_tplk13976gpibvh;
extern const uint32_t gm_tplk13976gpibvh_i[];
extern const gm_tmpl_piece gm_tplk13976gpibvh_p[];
extern const gm_spec *const gm_tplk13976gpibvh_s[];
extern const gm_spec *const gm_tplk1a5101vtct2_s[];
extern const gm_tmpl gm_tplk1bfcgi2onam;
extern const uint32_t gm_tplk1bfcgi2onam_i[];
extern const gm_tmpl_piece gm_tplk1bfcgi2onam_p[];
extern const gm_spec *const gm_tplk1bfcgi2onam_s[];
extern const uint32_t gm_tplk1botso018is_i[];
extern const gm_spec *const gm_tplk1dctbs79mmk_s[];
extern const gm_tmpl gm_tplk311bin6744b;
extern const gm_tmpl_piece gm_tplk311bin6744b_p[];
extern const gm_tmpl_piece gm_tplk34ojqiaho84_p[];
extern const uint32_t gm_tplk66j4h09rih6_i[];
extern const uint32_t gm_tplk7f3hoqrengc_i[];
extern const gm_tmpl gm_tplkinjhvj7vqlj;
extern const uint32_t gm_tplkinjhvj7vqlj_i[];
extern const gm_tmpl_piece gm_tplkinjhvj7vqlj_p[];
extern const gm_spec *const gm_tplkinjhvj7vqlj_s[];
extern const gm_spec *const gm_tplkj8cf8psv8p6_s[];
extern const gm_spec *const gm_tplkjh7li83dd9g_s[];
extern const gm_tmpl_piece gm_tplkk98947i5b3i_p[];
extern const gm_spec *const gm_tplkkvn546crm4n_s[];
extern const gm_tmpl gm_tplkpmnsso79v4r;
extern const uint32_t gm_tplkpmnsso79v4r_i[];
extern const gm_tmpl_piece gm_tplkpmnsso79v4r_p[];
extern const gm_spec *const gm_tplkpmnsso79v4r_s[];
extern const gm_spec *const gm_tplkpqhnfan9vel_s[];
extern const gm_tmpl gm_tplktj7cco9lq40;
extern const uint32_t gm_tplktj7cco9lq40_i[];
extern const gm_tmpl_piece gm_tplktj7cco9lq40_p[];
extern const gm_spec *const gm_tplktj7cco9lq40_s[];
extern const gm_spec *const gm_tplkucr7969socr_s[];
extern const gm_tmpl gm_tpll408251sp58f;
extern const uint32_t gm_tpll408251sp58f_i[];
extern const gm_tmpl_piece gm_tpll408251sp58f_p[];
extern const gm_spec *const gm_tpll408251sp58f_s[];
extern const gm_tmpl_piece gm_tpll598l7v772rm_p[];
extern const gm_spec *const gm_tpll738pfnpjq8c_s[];
extern const gm_spec *const gm_tpllaqikqjbb69k_s[];
extern const gm_spec *const gm_tpllcp48j1qim70_s[];
extern const uint32_t gm_tpllcp8fo2sqc1r_i[];
extern const gm_tmpl gm_tplld9ec28u7qtd;
extern const uint32_t gm_tplld9ec28u7qtd_i[];
extern const gm_tmpl_piece gm_tplld9ec28u7qtd_p[];
extern const gm_spec *const gm_tplld9ec28u7qtd_s[];
extern const gm_spec *const gm_tpllfgb42aufjqd_s[];
extern const gm_tmpl_piece gm_tpllg6ik7v6st8g_p[];
extern const uint32_t gm_tpllhk8pmjfso1j_i[];
extern const gm_tmpl_piece gm_tplli6rlvq5vnvb_p[];
extern const gm_tmpl_piece gm_tpllihoeldkkkhv_p[];
extern const uint32_t gm_tpllir4kiseuk2b_i[];
extern const gm_tmpl_piece gm_tplljgqo309tg8i_p[];
extern const gm_tmpl gm_tpllktp07diubcq;
extern const uint32_t gm_tpllktp07diubcq_i[];
extern const gm_tmpl_piece gm_tpllktp07diubcq_p[];
extern const gm_spec *const gm_tpllktp07diubcq_s[];
extern const uint32_t gm_tplllolcurrktr6_i[];
extern const gm_tmpl gm_tpllovel7a2ips1;
extern const uint32_t gm_tpllovel7a2ips1_i[];
extern const gm_tmpl_piece gm_tpllovel7a2ips1_p[];
extern const gm_spec *const gm_tpllovel7a2ips1_s[];
extern const gm_spec *const gm_tpllp752obmvr55_s[];
extern const gm_spec *const gm_tpllpopiint29pt_s[];
extern const uint32_t gm_tpllqboe50ngs7g_i[];
extern const gm_spec *const gm_tplm01msh3jahhc_s[];
extern const gm_tmpl_piece gm_tplm0hmbm6de8ke_p[];
extern const gm_spec *const gm_tplm0hmbm6de8ke_s[];
extern const gm_tmpl gm_tplm16s64mnihe4;
extern const uint32_t gm_tplm16s64mnihe4_i[];
extern const gm_tmpl_piece gm_tplm16s64mnihe4_p[];
extern const gm_spec *const gm_tplm16s64mnihe4_s[];
extern const uint32_t gm_tplm3r2aiholmt8_i[];
extern const gm_tmpl_piece gm_tplm3s512rbjb67_p[];
extern const gm_tmpl gm_tplm511o9lpn0tb;
extern const uint32_t gm_tplm511o9lpn0tb_i[];
extern const gm_tmpl_piece gm_tplm511o9lpn0tb_p[];
extern const gm_spec *const gm_tplm511o9lpn0tb_s[];
extern const gm_tmpl gm_tplm6g8a9odsasi;
extern const uint32_t gm_tplm6g8a9odsasi_i[];
extern const gm_tmpl_piece gm_tplm6g8a9odsasi_p[];
extern const gm_spec *const gm_tplm6g8a9odsasi_s[];
extern const gm_tmpl_piece gm_tplmf8455dp92a3_p[];
extern const gm_tmpl gm_tplmgfdkn914lr7;
extern const uint32_t gm_tplmgfdkn914lr7_i[];
extern const gm_tmpl_piece gm_tplmgfdkn914lr7_p[];
extern const gm_spec *const gm_tplmgfdkn914lr7_s[];
extern const gm_tmpl gm_tplmkb4jrr2jqel;
extern const uint32_t gm_tplmkb4jrr2jqel_i[];
extern const gm_tmpl_piece gm_tplmkb4jrr2jqel_p[];
extern const gm_spec *const gm_tplmkb4jrr2jqel_s[];
extern const uint32_t gm_tplmkgblgbo7imb_i[];
extern const gm_tmpl_piece gm_tplmpc7ghuokash_p[];
extern const gm_spec *const gm_tplmpc7ghuokash_s[];
extern const gm_tmpl gm_tplmrpf5m9qkka0;
extern const uint32_t gm_tplmrpf5m9qkka0_i[];
extern const gm_tmpl_piece gm_tplmrpf5m9qkka0_p[];
extern const gm_spec *const gm_tplmrpf5m9qkka0_s[];
extern const gm_tmpl gm_tplmurfi7rvdamc;
extern const uint32_t gm_tplmurfi7rvdamc_i[];
extern const gm_tmpl_piece gm_tplmurfi7rvdamc_p[];
extern const gm_spec *const gm_tplmurfi7rvdamc_s[];
extern const gm_spec *const gm_tpln1ol2o7bp7d9_s[];
extern const gm_tmpl_piece gm_tpln2bfb96sbsnj_p[];
extern const gm_tmpl_piece gm_tpln2i759e19cgt_p[];
extern const uint32_t gm_tpln2j7s58m8uan_i[];
extern const gm_tmpl_piece gm_tpln3oiikkmeckc_p[];
extern const gm_spec *const gm_tpln4hlddpv31vi_s[];
extern const gm_tmpl gm_tpln7ptjfs3pum5;
extern const uint32_t gm_tpln7ptjfs3pum5_i[];
extern const gm_tmpl_piece gm_tpln7ptjfs3pum5_p[];
extern const gm_spec *const gm_tpln7ptjfs3pum5_s[];
extern const gm_tmpl gm_tpln94s9is0j4f3;
extern const uint32_t gm_tpln94s9is0j4f3_i[];
extern const gm_tmpl_piece gm_tpln94s9is0j4f3_p[];
extern const gm_spec *const gm_tpln94s9is0j4f3_s[];
extern const uint32_t gm_tplncqge1lihp58_i[];
extern const gm_tmpl_piece gm_tplncscrjg4euhr_p[];
extern const gm_spec *const gm_tplncscrjg4euhr_s[];
extern const gm_tmpl gm_tplnd5opdv87prb;
extern const uint32_t gm_tplnd5opdv87prb_i[];
extern const gm_tmpl_piece gm_tplnd5opdv87prb_p[];
extern const gm_spec *const gm_tplnd5opdv87prb_s[];
extern const gm_tmpl_piece gm_tplneoolql7n1n7_p[];
extern const uint32_t gm_tplng9oodjda6bg_i[];
extern const uint32_t gm_tplngsd5kcuu6fv_i[];
extern const gm_tmpl_piece gm_tplnhago9qukj35_p[];
extern const gm_tmpl gm_tplnj647l00ku7g;
extern const uint32_t gm_tplnj647l00ku7g_i[];
extern const gm_tmpl_piece gm_tplnj647l00ku7g_p[];
extern const gm_spec *const gm_tplnj647l00ku7g_s[];
extern const gm_spec *const gm_tplnj652dueebni_s[];
extern const gm_spec *const gm_tplnkb386hrc6va_s[];
extern const gm_tmpl gm_tplnl7d4k0qgogq;
extern const uint32_t gm_tplnl7d4k0qgogq_i[];
extern const gm_tmpl_piece gm_tplnl7d4k0qgogq_p[];
extern const gm_spec *const gm_tplnl7d4k0qgogq_s[];
extern const gm_spec *const gm_tplnodn319tb55r_s[];
extern const gm_tmpl gm_tplnt454lmhb7iv;
extern const uint32_t gm_tplnt454lmhb7iv_i[];
extern const gm_tmpl_piece gm_tplnt454lmhb7iv_p[];
extern const gm_spec *const gm_tplnt454lmhb7iv_s[];
extern const gm_tmpl_piece gm_tplntk567ck43t8_p[];
extern const gm_spec *const gm_tplnunrbopfpsiq_s[];
extern const uint32_t gm_tplnv6l3ecgreid_i[];
extern const uint32_t gm_tplo12k9ajl5nes_i[];
extern const gm_spec *const gm_tplo203818ggfa8_s[];
extern const gm_spec *const gm_tplo86vjskljqn2_s[];
extern const gm_spec *const gm_tplo9jqsuhc8mto_s[];
extern const gm_tmpl_piece gm_tploc41q7b5gurn_p[];
extern const gm_spec *const gm_tploc8iqi9f2el1_s[];
extern const gm_spec *const gm_tplokoueqaolfmt_s[];
extern const gm_spec *const gm_tplolsc5tfmth66_s[];
extern const gm_spec *const gm_tplopbg40ai4id4_s[];
extern const gm_spec *const gm_tplos5garngkrde_s[];
extern const gm_spec *const gm_tplos649kqnf7fi_s[];
extern const uint32_t gm_tplotas2madniqp_i[];
extern const gm_spec *const gm_tplotost4gd8bha_s[];
extern const gm_tmpl gm_tplp4f8nloo6fdo;
extern const uint32_t gm_tplp4f8nloo6fdo_i[];
extern const gm_tmpl_piece gm_tplp4f8nloo6fdo_p[];
extern const gm_spec *const gm_tplp4f8nloo6fdo_s[];
extern const gm_tmpl gm_tplp5mnidu5m01d;
extern const uint32_t gm_tplp5mnidu5m01d_i[];
extern const gm_tmpl_piece gm_tplp5mnidu5m01d_p[];
extern const gm_spec *const gm_tplp5mnidu5m01d_s[];
extern const uint32_t gm_tplp5vf6lb9j092_i[];
extern const gm_tmpl_piece gm_tplp7faum694g3u_p[];
extern const gm_tmpl gm_tplp81h2rbu9gd2;
extern const uint32_t gm_tplp81h2rbu9gd2_i[];
extern const gm_tmpl_piece gm_tplp81h2rbu9gd2_p[];
extern const gm_spec *const gm_tplp81h2rbu9gd2_s[];
extern const uint32_t gm_tplp8bm1idobgcj_i[];
extern const gm_tmpl gm_tplpaq33rl4cnb8;
extern const uint32_t gm_tplpaq33rl4cnb8_i[];
extern const gm_tmpl_piece gm_tplpaq33rl4cnb8_p[];
extern const gm_spec *const gm_tplpaq33rl4cnb8_s[];
extern const gm_tmpl gm_tplpcjaq35mrruk;
extern const uint32_t gm_tplpcjaq35mrruk_i[];
extern const gm_tmpl_piece gm_tplpcjaq35mrruk_p[];
extern const gm_spec *const gm_tplpcjaq35mrruk_s[];
extern const gm_tmpl_piece gm_tplpdnopu1p8235_p[];
extern const gm_tmpl_piece gm_tplpe5hifub5ms7_p[];
extern const gm_spec *const gm_tplpfv6kueslks8_s[];
extern const gm_tmpl gm_tplphhek0ftk4l3;
extern const uint32_t gm_tplphhek0ftk4l3_i[];
extern const gm_tmpl_piece gm_tplphhek0ftk4l3_p[];
extern const gm_spec *const gm_tplphhek0ftk4l3_s[];
extern const gm_tmpl_piece gm_tplpilpt4lu4sgv_p[];
extern const gm_tmpl gm_tplpntcuu1r3a58;
extern const uint32_t gm_tplpntcuu1r3a58_i[];
extern const gm_tmpl_piece gm_tplpntcuu1r3a58_p[];
extern const gm_spec *const gm_tplpntcuu1r3a58_s[];
extern const uint32_t gm_tplpog54do9oh2a_i[];
extern const uint32_t gm_tplpvmvg9ce66cu_i[];
extern const uint32_t gm_tplq12pt4e53uj3_i[];
extern const gm_tmpl gm_tplq5eond7ctc71;
extern const uint32_t gm_tplq5eond7ctc71_i[];
extern const gm_tmpl_piece gm_tplq5eond7ctc71_p[];
extern const gm_spec *const gm_tplq5eond7ctc71_s[];
extern const uint32_t gm_tplq73iq4gr17op_i[];
extern const uint32_t gm_tplq85e99v067d0_i[];
extern const uint32_t gm_tplq8t63lu2docj_i[];
extern const gm_tmpl_piece gm_tplqde06emotdbi_p[];
extern const gm_tmpl_piece gm_tplqf2cda88og0i_p[];
extern const gm_spec *const gm_tplqfd6psgbs9nh_s[];
extern const gm_tmpl gm_tplqfu63ajpo70a;
extern const uint32_t gm_tplqfu63ajpo70a_i[];
extern const gm_tmpl_piece gm_tplqfu63ajpo70a_p[];
extern const gm_spec *const gm_tplqfu63ajpo70a_s[];
extern const uint32_t gm_tplqipe054or34v_i[];
extern const gm_tmpl gm_tplqnml5avaeikk;
extern const uint32_t gm_tplqnml5avaeikk_i[];
extern const gm_tmpl_piece gm_tplqnml5avaeikk_p[];
extern const gm_spec *const gm_tplqnml5avaeikk_s[];
extern const uint32_t gm_tplqp3jlt332oq5_i[];
extern const uint32_t gm_tplr2tuff1mvdst_i[];
extern const gm_spec *const gm_tplr42r2lp0p4d1_s[];
extern const gm_spec *const gm_tplr658bpp0dnar_s[];
extern const uint32_t gm_tplr7712ujh33fl_i[];
extern const gm_tmpl_piece gm_tplr9kq0pku58q3_p[];
extern const gm_tmpl_piece gm_tplr9mrmvfj4528_p[];
extern const uint32_t gm_tplrevi9h2gqsrg_i[];
extern const uint32_t gm_tplrfab517u4o97_i[];
extern const gm_tmpl gm_tplrfnb607u5hvd;
extern const uint32_t gm_tplrfnb607u5hvd_i[];
extern const gm_tmpl_piece gm_tplrfnb607u5hvd_p[];
extern const gm_spec *const gm_tplrfnb607u5hvd_s[];
extern const uint32_t gm_tplrh70572i8ko0_i[];
extern const gm_tmpl gm_tplrkvt0j8tqlqg;
extern const uint32_t gm_tplrkvt0j8tqlqg_i[];
extern const gm_tmpl_piece gm_tplrkvt0j8tqlqg_p[];
extern const gm_spec *const gm_tplrkvt0j8tqlqg_s[];
extern const gm_spec *const gm_tplrodjuj3fgmsa_s[];
extern const gm_spec *const gm_tplrp27aeu2njq5_s[];
extern const gm_tmpl gm_tplruf3ms5lqgst;
extern const uint32_t gm_tplruf3ms5lqgst_i[];
extern const gm_tmpl_piece gm_tplruf3ms5lqgst_p[];
extern const gm_spec *const gm_tplruf3ms5lqgst_s[];
extern const gm_spec *const gm_tplrvl1hqu8hbkh_s[];
extern const gm_spec *const gm_tpls19nuda8st36_s[];
extern const gm_tmpl gm_tpls2ou5a11vcn7;
extern const uint32_t gm_tpls2ou5a11vcn7_i[];
extern const gm_tmpl_piece gm_tpls2ou5a11vcn7_p[];
extern const gm_spec *const gm_tpls2ou5a11vcn7_s[];
extern const gm_spec *const gm_tpls6cg1uub8gfo_s[];
extern const uint32_t gm_tpls6f1h1hgtqgb_i[];
extern const gm_tmpl gm_tpls80s4u4ujepk;
extern const uint32_t gm_tpls80s4u4ujepk_i[];
extern const gm_tmpl_piece gm_tpls80s4u4ujepk_p[];
extern const gm_spec *const gm_tpls80s4u4ujepk_s[];
extern const gm_spec *const gm_tpls8octb03drbp_s[];
extern const uint32_t gm_tpls8vhh9grl4kc_i[];
extern const uint32_t gm_tpls92cg1g1s0vs_i[];
extern const gm_tmpl gm_tplsc9pqkp31v7e;
extern const uint32_t gm_tplsc9pqkp31v7e_i[];
extern const gm_tmpl_piece gm_tplsc9pqkp31v7e_p[];
extern const gm_spec *const gm_tplsc9pqkp31v7e_s[];
extern const gm_tmpl gm_tplsdokr8v76bhc;
extern const uint32_t gm_tplsdokr8v76bhc_i[];
extern const gm_tmpl_piece gm_tplsdokr8v76bhc_p[];
extern const gm_spec *const gm_tplsdokr8v76bhc_s[];
extern const gm_spec *const gm_tplsgm949s33v8m_s[];
extern const gm_tmpl_piece gm_tplsh3mbm625h0g_p[];
extern const gm_tmpl_piece gm_tplsiiifs0eedvi_p[];
extern const gm_spec *const gm_tplsj9mr6c7bq9f_s[];
extern const uint32_t gm_tplsjkkoakprsj8_i[];
extern const gm_tmpl gm_tplsjufktgf4o1v;
extern const uint32_t gm_tplsjufktgf4o1v_i[];
extern const gm_tmpl_piece gm_tplsjufktgf4o1v_p[];
extern const gm_spec *const gm_tplsjufktgf4o1v_s[];
extern const gm_tmpl gm_tplsk61arhvk7g4;
extern const uint32_t gm_tplsk61arhvk7g4_i[];
extern const gm_tmpl_piece gm_tplsk61arhvk7g4_p[];
extern const gm_spec *const gm_tplsk61arhvk7g4_s[];
extern const uint32_t gm_tplsk8in0nloalf_i[];
extern const uint32_t gm_tplsl0pki4ptj5n_i[];
extern const gm_spec *const gm_tplsm5f7cplsvdp_s[];
extern const uint32_t gm_tplsprcf029gsqc_i[];
extern const uint32_t gm_tplss5b4q9est2j_i[];
extern const gm_tmpl gm_tplstvathjp5opl;
extern const uint32_t gm_tplstvathjp5opl_i[];
extern const gm_tmpl_piece gm_tplstvathjp5opl_p[];
extern const gm_spec *const gm_tplstvathjp5opl_s[];
extern const uint32_t gm_tplsvom444tkjq2_i[];
extern const uint32_t gm_tplt0qsjg06adbb_i[];
extern const gm_spec *const gm_tplt0qsjg06adbb_s[];
extern const gm_spec *const gm_tplt320ru9bfpdd_s[];
extern const uint32_t gm_tplt392n8hqfhn9_i[];
extern const uint32_t gm_tplt524tdio8698_i[];
extern const uint32_t gm_tplt56hco5v1mvf_i[];
extern const gm_spec *const gm_tplt5hu85fc8epn_s[];
extern const uint32_t gm_tplt5ks894658kl_i[];
extern const uint32_t gm_tplt71r3qrvms75_i[];
extern const gm_tmpl gm_tplt8hcvvk31bg7;
extern const uint32_t gm_tplt8hcvvk31bg7_i[];
extern const gm_tmpl_piece gm_tplt8hcvvk31bg7_p[];
extern const gm_spec *const gm_tplt8hcvvk31bg7_s[];
extern const uint32_t gm_tplt9o3qfo5dqct_i[];
extern const uint32_t gm_tpltdh9l4qjtpek_i[];
extern const gm_spec *const gm_tpltdoamgi2k9f9_s[];
extern const gm_tmpl_piece gm_tplte5m1p6h74ia_p[];
extern const gm_tmpl_piece gm_tpltng0q64u6p80_p[];
extern const uint32_t gm_tpltnu092iqmfdd_i[];
extern const uint32_t gm_tplto3kksb9sot8_i[];
extern const uint32_t gm_tplttoavo0o7ugf_i[];
extern const gm_spec *const gm_tplttoavo0o7ugf_s[];
extern const gm_tmpl gm_tplu03n8r1ga123;
extern const uint32_t gm_tplu03n8r1ga123_i[];
extern const gm_tmpl_piece gm_tplu03n8r1ga123_p[];
extern const gm_spec *const gm_tplu03n8r1ga123_s[];
extern const gm_spec *const gm_tplu0h8mqm004jg_s[];
extern const gm_tmpl_piece gm_tplu58b6rd4mq28_p[];
extern const gm_spec *const gm_tplu65jn8nvmavg_s[];
extern const gm_tmpl_piece gm_tplu7gkm8brh8s9_p[];
extern const gm_spec *const gm_tplubod389iot6h_s[];
extern const gm_tmpl_piece gm_tpluc8r0n3peqad_p[];
extern const uint32_t gm_tplucd2r10hh63v_i[];
extern const gm_spec *const gm_tpludt9aee4n14r_s[];
extern const gm_tmpl_piece gm_tplue01enectvb0_p[];
extern const gm_spec *const gm_tplue2kdcikgcof_s[];
extern const gm_spec *const gm_tplui5jhtbi10vv_s[];
extern const gm_spec *const gm_tplujib2v17rmil_s[];
extern const gm_tmpl gm_tplukjghf5ng2te;
extern const uint32_t gm_tplukjghf5ng2te_i[];
extern const gm_tmpl_piece gm_tplukjghf5ng2te_p[];
extern const gm_spec *const gm_tplukjghf5ng2te_s[];
extern const gm_tmpl gm_tpluldhqdblqoav;
extern const uint32_t gm_tpluldhqdblqoav_i[];
extern const gm_tmpl_piece gm_tpluldhqdblqoav_p[];
extern const gm_spec *const gm_tpluldhqdblqoav_s[];
extern const gm_spec *const gm_tplurkkmrij8g4f_s[];
extern const gm_spec *const gm_tplurleasos6378_s[];
extern const gm_tmpl_piece gm_tplv1cj36rb6m0h_p[];
extern const uint32_t gm_tplv1i7e9gejv6a_i[];
extern const gm_spec *const gm_tplv23k7silrvnp_s[];
extern const gm_tmpl_piece gm_tplv8s8fgl2lggu_p[];
extern const gm_tmpl_piece gm_tplv8tr74mkc11s_p[];
extern const uint32_t gm_tplvajlmotjd2qr_i[];
extern const gm_tmpl_piece gm_tplvc30qsg5hfc6_p[];
extern const uint32_t gm_tplvc9hnrt45n6d_i[];
extern const uint32_t gm_tplver5rcnpckae_i[];
extern const gm_tmpl gm_tplvf2bf6hftf4i;
extern const uint32_t gm_tplvf2bf6hftf4i_i[];
extern const gm_tmpl_piece gm_tplvf2bf6hftf4i_p[];
extern const gm_spec *const gm_tplvf2bf6hftf4i_s[];
extern const uint32_t gm_tplvj9n0kinsqlj_i[];
extern const uint32_t gm_tplvm3qupt9dved_i[];
extern const gm_tmpl gm_tplvm7e7lfhcheu;
extern const uint32_t gm_tplvm7e7lfhcheu_i[];
extern const gm_tmpl_piece gm_tplvm7e7lfhcheu_p[];
extern const gm_spec *const gm_tplvm7e7lfhcheu_s[];
extern const gm_tmpl gm_tplvonunpuh0kn8;
extern const uint32_t gm_tplvonunpuh0kn8_i[];
extern const gm_tmpl_piece gm_tplvonunpuh0kn8_p[];
extern const gm_spec *const gm_tplvonunpuh0kn8_s[];
extern const gm_spec *const gm_tplvpehcchgo971_s[];
extern const gm_spec *const gm_tplvpjd91cp2l7g_s[];
extern const uint32_t gm_tplvps26ts7s25j_i[];
extern const uint32_t gm_tplvqa6aqf5q6ij_i[];
extern const gm_tmpl_piece gm_tplvqa6aqf5q6ij_p[];
extern const gm_spec *const gm_tplvqtc1muq8317_s[];
extern const gm_spec *const gm_tplvv610d042tt6_s[];
extern const gm_tmpl gm_tplvvra4j0j9pnt;
extern const uint32_t gm_tplvvra4j0j9pnt_i[];
extern const gm_tmpl_piece gm_tplvvra4j0j9pnt_p[];
extern const gm_spec *const gm_tplvvra4j0j9pnt_s[];
extern const gm_type gm_ty9oqmmiu8qc;
extern const gm_variant gm_tylv5i3f25jk_v[];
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_5cjd9cq(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_for_body_5cjd9cq F;
    GM_STACK_CHECK(&F, 68u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        {
            memmove(((uint8_t *)&F.l1), ((uint8_t *)&F.l0), 56);
            gm_closure t4 = GM_LD(gm_closure, ((uint8_t *)&((struct gm_fr_declared_at_31b77n7 *)((&F.h)->up))->l4));
            gm_tl874t2atnlh3 t5 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l1));
            gm_closure t6 = t4;
            gm_node *ccx7 = t6.cx;
            void * t8 = t6.code;
            gm_b0_1 t9;
            if (GM_PTR_TAGGED(t8)) {
                ((void (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t8))(GM_CONV(gm_cseahvg8v7p0vs, t5));
            } else {
                t9 = ((gm_b0_1 (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t8)(t6.env, ccx7, NULL, t5);
            }
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srck9pqpjjfjkmq, 229, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_nn16jt1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_nn16jt1 F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* k */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_member_names_17el54k *)((&F.h)->up))->l1);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srckfibkpt681aa, 458, 5);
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
const char gm_src2955num0q9tm[] = "compiler/check/optionals.gm";
const char gm_src2u46tincrqmv[] = "compiler/lsp/analysis.gm";
const char gm_src67rm113kplqs[] = "compiler/pkg/select.gm";
const char gm_src6hq50r4rk7e6[] = "compiler/interp/frames.gm";
const char gm_src94heo671ss5e[] = "compiler/ide/items.gm";
const char gm_srcfde9lsgge1ld[] = "compiler/interp/format.gm";
const char gm_srcgc0h5so8ul3j[] = "compiler/interp/vm.gm";
const char gm_srcn13n69hd0cht[] = "compiler/lsp/refs.gm";
const char gm_srcns60k96jj1mt[] = "compiler/interp/vector.gm";
const char gm_srco24pprak16p4[] = "compiler/driver/options.gm";
const char gm_srco4ljquuk5d87[] = "compiler/check/dump.gm";
const char gm_srcrchqfd7obmqe[] = "compiler/fmt/chars.gm";
const char gm_srcsk3h2du2ldnc[] = "compiler/check/pattern.gm";
const char gm_srcuiab49hlgv7g[] = "compiler/parse/parser.gm";
const gm_c23qivcb2qk_t gm_c23qivcb2qk[1] __attribute__((aligned(8))) = {{(const void *)(gm_c4d8h2b82ul), {13,0,0,0,0,0,0,0}}};
const gm_c366r6t0122_t gm_c366r6t0122[1] __attribute__((aligned(8))) = {{(const void *)(gm_cfjie0vfuau), {14,0,0,0,0,0,0,0}, (const void *)(gm_cqd4s0pgf81), {12,0,0,0,0,0,0,0}, (const void *)(gm_cc5cujrkfj9), {16,0,0,0,0,0,0,0}, (const void *)(gm_co0tbsdvmee), {16,0,0,0,0,0,0,0}, (const void *)(gm_c4643e2rh1o), {15,0,0,0,0,0,0,0}, (const void *)(gm_cv2p2ru58eq), {17,0,0,0,0,0,0,0}, (const void *)(gm_ck8pun5h44v), {7,0,0,0,0,0,0,0}, (const void *)(gm_cf3d7ajio0o), {19,0,0,0,0,0,0,0}, (const void *)(gm_cs48p3pk5bn), {18,0,0,0,0,0,0,0}, (const void *)(gm_ck84am9858f), {19,0,0,0,0,0,0,0}, (const void *)(gm_carc902ajhb), {16,0,0,0,0,0,0,0}, (const void *)(gm_caqhj247ors), {24,0,0,0,0,0,0,0}, (const void *)(gm_c92c4d2fdus), {24,0,0,0,0,0,0,0}, (const void *)(gm_cacgooep6js), {23,0,0,0,0,0,0,0}, (const void *)(gm_c3dhsa88avp), {23,0,0,0,0,0,0,0}, (const void *)(gm_c5orh3c3snp), {7,0,0,0,0,0,0,0}, (const void *)(gm_cqkbfffigve), {11,0,0,0,0,0,0,0}, (const void *)(gm_c9jbdg1m7o3), {12,0,0,0,0,0,0,0}, (const void *)(gm_chhmnuagu26), {12,0,0,0,0,0,0,0}, (const void *)(gm_cs2bvqc5tqf), {12,0,0,0,0,0,0,0}, (const void *)(gm_cbdrtkvqtkm), {12,0,0,0,0,0,0,0}, (const void *)(gm_c5hpl1hlrim), {8,0,0,0,0,0,0,0}, (const void *)(gm_cn2h3cefpnp), {12,0,0,0,0,0,0,0}, (const void *)(gm_c8stmj3lla6), {12,0,0,0,0,0,0,0}, (const void *)(gm_cek88r8cr9l), {5,0,0,0,0,0,0,0}, (const void *)(gm_cn81rsc70mh), {9,0,0,0,0,0,0,0}, (const void *)(gm_c98ej52bt0t), {6,0,0,0,0,0,0,0}, (const void *)(gm_cpmp96a5dbh), {13,0,0,0,0,0,0,0}, (const void *)(gm_cff8jblfus6), {11,0,0,0,0,0,0,0}, (const void *)(gm_c6jkio69mfr), {11,0,0,0,0,0,0,0}, (const void *)(gm_cmv4ig0vlnd), {9,0,0,0,0,0,0,0}, (const void *)(gm_cpar7uv39tt), {14,0,0,0,0,0,0,0}, (const void *)(gm_cdus6h57brk), {6,0,0,0,0,0,0,0}, (const void *)(gm_c2qrvc9nf65), {9,0,0,0,0,0,0,0}, (const void *)(gm_cmo4fschl2r), {12,0,0,0,0,0,0,0}, (const void *)(gm_c84thasg6uu), {15,0,0,0,0,0,0,0}, (const void *)(gm_cgpd92730f7), {12,0,0,0,0,0,0,0}, (const void *)(gm_c5g6bh5rjlf), {14,0,0,0,0,0,0,0}, (const void *)(gm_ctqs1pd3hav), {13,0,0,0,0,0,0,0}, (const void *)(gm_c7hrmpt0lva), {10,0,0,0,0,0,0,0}, (const void *)(gm_cecg5isk61t), {13,0,0,0,0,0,0,0}, (const void *)(gm_cbbqdhe0ksb), {7,0,0,0,0,0,0,0}, (const void *)(gm_ctto7jlkksg), {12,0,0,0,0,0,0,0}, (const void *)(gm_coq9segi2e3), {15,0,0,0,0,0,0,0}, (const void *)(gm_c8t8gjg10fu), {13,0,0,0,0,0,0,0}, (const void *)(gm_cs3tpc6a2sl), {13,0,0,0,0,0,0,0}, (const void *)(gm_cr1q0jpkiib), {10,0,0,0,0,0,0,0}, (const void *)(gm_c3ll5v2ds5d), {13,0,0,0,0,0,0,0}, (const void *)(gm_chavfkuvm3p), {12,0,0,0,0,0,0,0}, (const void *)(gm_c69g34cdunj), {7,0,0,0,0,0,0,0}, (const void *)(gm_c257tqod3h8), {13,0,0,0,0,0,0,0}, (const void *)(gm_c2s5lc0om79), {14,0,0,0,0,0,0,0}, (const void *)(gm_cuhcro1augf), {11,0,0,0,0,0,0,0}, (const void *)(gm_c5jlmhee30g), {12,0,0,0,0,0,0,0}, (const void *)(gm_cjo6gin5ggg), {8,0,0,0,0,0,0,0}, (const void *)(gm_ct7p8qpevi7), {8,0,0,0,0,0,0,0}, (const void *)(gm_ca9acv9vqlk), {6,0,0,0,0,0,0,0}, (const void *)(gm_csgkh9phjfn), {10,0,0,0,0,0,0,0}, (const void *)(gm_cq8nqd00i5h), {7,0,0,0,0,0,0,0}, (const void *)(gm_cd61tldhaja), {10,0,0,0,0,0,0,0}, (const void *)(gm_c3aau7hto23), {11,0,0,0,0,0,0,0}, (const void *)(gm_cs7pcd2m772), {10,0,0,0,0,0,0,0}, (const void *)(gm_cnttoiqct76), {12,0,0,0,0,0,0,0}, (const void *)(gm_cflv76aprdh), {16,0,0,0,0,0,0,0}, (const void *)(gm_ccp51pdh5cb), {15,0,0,0,0,0,0,0}, (const void *)(gm_chuau05jtgl), {11,0,0,0,0,0,0,0}, (const void *)(gm_c41lmoprf0d), {15,0,0,0,0,0,0,0}, (const void *)(gm_c8fcl4afv3p), {8,0,0,0,0,0,0,0}, (const void *)(gm_cs0cks2kqpf), {13,0,0,0,0,0,0,0}, (const void *)(gm_c30oan5kmei), {14,0,0,0,0,0,0,0}, (const void *)(gm_cod2v2ncold), {15,0,0,0,0,0,0,0}, (const void *)(gm_c39mmi7mn1r), {12,0,0,0,0,0,0,0}, (const void *)(gm_c2r802u85cf), {13,0,0,0,0,0,0,0}, (const void *)(gm_cjmmsq5vr92), {18,0,0,0,0,0,0,0}, (const void *)(gm_c238on222ql), {13,0,0,0,0,0,0,0}, (const void *)(gm_cq1f3jasqjg), {18,0,0,0,0,0,0,0}, (const void *)(gm_cvreqdga7v5), {8,0,0,0,0,0,0,0}, (const void *)(gm_chl22eh39f0), {14,0,0,0,0,0,0,0}, (const void *)(gm_c5n7aboievc), {7,0,0,0,0,0,0,0}, (const void *)(gm_cdgdlo30jjt), {13,0,0,0,0,0,0,0}, (const void *)(gm_cl7oftkr4k8), {15,0,0,0,0,0,0,0}, (const void *)(gm_c1t0q1p1b6a), {14,0,0,0,0,0,0,0}, (const void *)(gm_cp1jtpucsh4), {8,0,0,0,0,0,0,0}, (const void *)(gm_ca6gg8rcvd4), {9,0,0,0,0,0,0,0}, (const void *)(gm_cku5pq1r5qt), {13,0,0,0,0,0,0,0}, (const void *)(gm_chp53488rr8), {12,0,0,0,0,0,0,0}, (const void *)(gm_cs01m6q4785), {17,0,0,0,0,0,0,0}, (const void *)(gm_clj6df69arb), {10,0,0,0,0,0,0,0}, (const void *)(gm_c4a01gn0kg5), {10,0,0,0,0,0,0,0}, (const void *)(gm_c63pncd80ni), {10,0,0,0,0,0,0,0}, (const void *)(gm_cgroq8f4af5), {9,0,0,0,0,0,0,0}, (const void *)(gm_cpmknnge7o5), {14,0,0,0,0,0,0,0}, (const void *)(gm_c2h53ll3r7c), {14,0,0,0,0,0,0,0}, (const void *)(gm_cmp1m5a8rok), {8,0,0,0,0,0,0,0}, (const void *)(gm_cpsa055071b), {17,0,0,0,0,0,0,0}, (const void *)(gm_cvec8rv3sa2), {17,0,0,0,0,0,0,0}, (const void *)(gm_cc3rt1ic0jr), {13,0,0,0,0,0,0,0}, (const void *)(gm_cfo894sstvn), {15,0,0,0,0,0,0,0}, (const void *)(gm_c4fkuhno2go), {11,0,0,0,0,0,0,0}, (const void *)(gm_ciom30bi8n5), {15,0,0,0,0,0,0,0}, (const void *)(gm_cds98g8u8t0), {9,0,0,0,0,0,0,0}, (const void *)(gm_cp8b3m8nvbr), {11,0,0,0,0,0,0,0}, (const void *)(gm_c6m8v8ovama), {14,0,0,0,0,0,0,0}, (const void *)(gm_cva9q1r0ptj), {16,0,0,0,0,0,0,0}, (const void *)(gm_c25kmt7isg5), {10,0,0,0,0,0,0,0}, (const void *)(gm_c4qpvcvf524), {14,0,0,0,0,0,0,0}, (const void *)(gm_cuuqgquta4v), {10,0,0,0,0,0,0,0}, (const void *)(gm_c095154pcob), {15,0,0,0,0,0,0,0}, (const void *)(gm_c5rlniov24k), {12,0,0,0,0,0,0,0}, (const void *)(gm_cjl0krmt5b6), {16,0,0,0,0,0,0,0}, (const void *)(gm_c1j57n0190m), {12,0,0,0,0,0,0,0}, (const void *)(gm_ct7t112rjir), {10,0,0,0,0,0,0,0}, (const void *)(gm_cc2i6om84oi), {14,0,0,0,0,0,0,0}, (const void *)(gm_cp6pqrh2pe5), {18,0,0,0,0,0,0,0}, (const void *)(gm_cbjqevgjtvh), {10,0,0,0,0,0,0,0}, (const void *)(gm_c0meb6sd3t0), {13,0,0,0,0,0,0,0}, (const void *)(gm_cakqc479bg1), {10,0,0,0,0,0,0,0}, (const void *)(gm_cnh575870id), {14,0,0,0,0,0,0,0}, (const void *)(gm_cb29vqq0cd5), {11,0,0,0,0,0,0,0}, (const void *)(gm_cinbcrr4hpk), {13,0,0,0,0,0,0,0}, (const void *)(gm_cke5fo0hhcv), {13,0,0,0,0,0,0,0}, (const void *)(gm_ckgsrth1c8u), {9,0,0,0,0,0,0,0}, (const void *)(gm_ctvvbc1rmvd), {10,0,0,0,0,0,0,0}, (const void *)(gm_cup1137jjmp), {11,0,0,0,0,0,0,0}, (const void *)(gm_cj6a38i5mck), {12,0,0,0,0,0,0,0}, (const void *)(gm_cv1a5ii9tot), {10,0,0,0,0,0,0,0}, (const void *)(gm_cfmksd5e1go), {9,0,0,0,0,0,0,0}, (const void *)(gm_c10ruurbv7t), {10,0,0,0,0,0,0,0}, (const void *)(gm_c3ajh4plpnf), {9,0,0,0,0,0,0,0}, (const void *)(gm_coemjn5i35m), {8,0,0,0,0,0,0,0}, (const void *)(gm_cl2dsotptsn), {13,0,0,0,0,0,0,0}, (const void *)(gm_cgsjau30liv), {12,0,0,0,0,0,0,0}, (const void *)(gm_ct86niemt3i), {15,0,0,0,0,0,0,0}, (const void *)(gm_cfbi9e3ro3h), {13,0,0,0,0,0,0,0}, (const void *)(gm_cpk26nr5l0v), {7,0,0,0,0,0,0,0}, (const void *)(gm_c98rvms52ts), {6,0,0,0,0,0,0,0}, (const void *)(gm_c6diek9ccnh), {10,0,0,0,0,0,0,0}, (const void *)(gm_cu0tpaoss6f), {11,0,0,0,0,0,0,0}, (const void *)(gm_cejjqo8og4p), {11,0,0,0,0,0,0,0}, (const void *)(gm_c81h6jchf8f), {8,0,0,0,0,0,0,0}, (const void *)(gm_clj9pbkpsar), {7,0,0,0,0,0,0,0}, (const void *)(gm_cnevnu05ibr), {8,0,0,0,0,0,0,0}, (const void *)(gm_cmbujdo5rrq), {17,0,0,0,0,0,0,0}, (const void *)(gm_cul8es5daua), {11,0,0,0,0,0,0,0}, (const void *)(gm_c134j7fd34o), {12,0,0,0,0,0,0,0}, (const void *)(gm_c8up2hq9p77), {12,0,0,0,0,0,0,0}, (const void *)(gm_cbfdknpnjjs), {14,0,0,0,0,0,0,0}, (const void *)(gm_cr51jruurgq), {12,0,0,0,0,0,0,0}, (const void *)(gm_crpagu83e7o), {8,0,0,0,0,0,0,0}, (const void *)(gm_c0sht7povnf), {12,0,0,0,0,0,0,0}, (const void *)(gm_cohm8m6ensr), {8,0,0,0,0,0,0,0}, (const void *)(gm_c7u1to52tqh), {13,0,0,0,0,0,0,0}, (const void *)(gm_c85fr3ek2ob), {12,0,0,0,0,0,0,0}, (const void *)(gm_chstft6ovlg), {14,0,0,0,0,0,0,0}, (const void *)(gm_cnaunnq0qjm), {12,0,0,0,0,0,0,0}, (const void *)(gm_c203v2nnpm7), {11,0,0,0,0,0,0,0}, (const void *)(gm_cn836np10ke), {13,0,0,0,0,0,0,0}, (const void *)(gm_c6si0af7ovf), {17,0,0,0,0,0,0,0}, (const void *)(gm_ck58ppsf3cf), {11,0,0,0,0,0,0,0}, (const void *)(gm_cfanpemtive), {11,0,0,0,0,0,0,0}, (const void *)(gm_c07d4dqa8rp), {11,0,0,0,0,0,0,0}, (const void *)(gm_c38odbpsori), {19,0,0,0,0,0,0,0}, (const void *)(gm_cvftp1uk99v), {15,0,0,0,0,0,0,0}, (const void *)(gm_crsg0ri4hi2), {13,0,0,0,0,0,0,0}, (const void *)(gm_c4qf6ovkotu), {7,0,0,0,0,0,0,0}, (const void *)(gm_cjpf1cujtt3), {15,0,0,0,0,0,0,0}, (const void *)(gm_cuh8v4lah1d), {6,0,0,0,0,0,0,0}, (const void *)(gm_ca2h1snj7eb), {12,0,0,0,0,0,0,0}, (const void *)(gm_cmri02ib6e8), {19,0,0,0,0,0,0,0}, (const void *)(gm_cvh563a67re), {19,0,0,0,0,0,0,0}, (const void *)(gm_c6tlbi59l5u), {14,0,0,0,0,0,0,0}, (const void *)(gm_cbb676v2r3l), {7,0,0,0,0,0,0,0}, (const void *)(gm_ceapah3fa71), {12,0,0,0,0,0,0,0}, (const void *)(gm_co8be11gbcj), {7,0,0,0,0,0,0,0}, (const void *)(gm_cje2hnt22iq), {15,0,0,0,0,0,0,0}, (const void *)(gm_ce60r8slpr0), {11,0,0,0,0,0,0,0}, (const void *)(gm_cu1jsinlov7), {13,0,0,0,0,0,0,0}, (const void *)(gm_chri9chthqr), {9,0,0,0,0,0,0,0}, (const void *)(gm_c74e2elfbk9), {14,0,0,0,0,0,0,0}, (const void *)(gm_cmp4l3kc1ap), {7,0,0,0,0,0,0,0}, (const void *)(gm_c2lef5c7lpr), {16,0,0,0,0,0,0,0}, (const void *)(gm_ci6svdtbee4), {11,0,0,0,0,0,0,0}, (const void *)(gm_cqtg1dsep86), {12,0,0,0,0,0,0,0}, (const void *)(gm_cn6n2aou9nu), {14,0,0,0,0,0,0,0}, (const void *)(gm_cap3k8n2gtr), {11,0,0,0,0,0,0,0}, (const void *)(gm_c99sknsfnts), {12,0,0,0,0,0,0,0}, (const void *)(gm_cadrn6mrm0n), {16,0,0,0,0,0,0,0}, (const void *)(gm_cvflnkdd6ld), {16,0,0,0,0,0,0,0}, (const void *)(gm_crr9e227f2t), {12,0,0,0,0,0,0,0}, (const void *)(gm_cucuisop6dv), {16,0,0,0,0,0,0,0}, (const void *)(gm_crrc3sqfm10), {13,0,0,0,0,0,0,0}, (const void *)(gm_crcmsqrkc30), {16,0,0,0,0,0,0,0}, (const void *)(gm_cq1scqd8epn), {8,0,0,0,0,0,0,0}, (const void *)(gm_cbmkdu8jbdp), {14,0,0,0,0,0,0,0}, (const void *)(gm_c74gaujo8gd), {12,0,0,0,0,0,0,0}, (const void *)(gm_cl1rbn7o2ep), {10,0,0,0,0,0,0,0}, (const void *)(gm_chf8f66jhe1), {10,0,0,0,0,0,0,0}, (const void *)(gm_cu47eif2psf), {9,0,0,0,0,0,0,0}, (const void *)(gm_c82m8trer6h), {6,0,0,0,0,0,0,0}, (const void *)(gm_cf70gmk799g), {15,0,0,0,0,0,0,0}, (const void *)(gm_crotk5osi2r), {13,0,0,0,0,0,0,0}, (const void *)(gm_c871ajokb6c), {10,0,0,0,0,0,0,0}, (const void *)(gm_c6ijq6qvq42), {10,0,0,0,0,0,0,0}, (const void *)(gm_c6alv6uv4kf), {14,0,0,0,0,0,0,0}, (const void *)(gm_cfe77gs145a), {17,0,0,0,0,0,0,0}, (const void *)(gm_cobtnootr4o), {10,0,0,0,0,0,0,0}, (const void *)(gm_c578jomkip6), {13,0,0,0,0,0,0,0}, (const void *)(gm_csppkhg0tgn), {9,0,0,0,0,0,0,0}, (const void *)(gm_c9kd44f3ei4), {12,0,0,0,0,0,0,0}, (const void *)(gm_ckminr7rtjm), {13,0,0,0,0,0,0,0}, (const void *)(gm_cvjud26cvi5), {20,0,0,0,0,0,0,0}, (const void *)(gm_cugpo9ec8qg), {11,0,0,0,0,0,0,0}, (const void *)(gm_coktikhtrqp), {18,0,0,0,0,0,0,0}, (const void *)(gm_ct7t2in5chg), {17,0,0,0,0,0,0,0}, (const void *)(gm_ce4ihd9dmia), {17,0,0,0,0,0,0,0}, (const void *)(gm_cndtm7tu6cp), {22,0,0,0,0,0,0,0}, (const void *)(gm_cvb4ad8ghvk), {23,0,0,0,0,0,0,0}, (const void *)(gm_cbcum3bnni3), {20,0,0,0,0,0,0,0}, (const void *)(gm_cevihuk4qme), {24,0,0,0,0,0,0,0}, (const void *)(gm_chhigek9st0), {23,0,0,0,0,0,0,0}, (const void *)(gm_cho483af6bf), {16,0,0,0,0,0,0,0}, (const void *)(gm_c6kld4ulq0f), {20,0,0,0,0,0,0,0}, (const void *)(gm_c5ujdkjqfjj), {15,0,0,0,0,0,0,0}, (const void *)(gm_cuuqim6frqp), {18,0,0,0,0,0,0,0}, (const void *)(gm_c3db2uv0slg), {13,0,0,0,0,0,0,0}, (const void *)(gm_cfpbie20fss), {16,0,0,0,0,0,0,0}, (const void *)(gm_cngkpbtce4t), {15,0,0,0,0,0,0,0}, (const void *)(gm_c57fsvjgfml), {23,0,0,0,0,0,0,0}, (const void *)(gm_c05mu9tuona), {15,0,0,0,0,0,0,0}, (const void *)(gm_cr686kj53up), {14,0,0,0,0,0,0,0}, (const void *)(gm_cl52c4gq4cg), {17,0,0,0,0,0,0,0}, (const void *)(gm_c3jme5rro6g), {16,0,0,0,0,0,0,0}, (const void *)(gm_cmnfjjpudg8), {18,0,0,0,0,0,0,0}, (const void *)(gm_cnbnlb07i5m), {17,0,0,0,0,0,0,0}, (const void *)(gm_c3ff2or0vbs), {15,0,0,0,0,0,0,0}, (const void *)(gm_c9jtph8kvpf), {17,0,0,0,0,0,0,0}, (const void *)(gm_ckj981c3iv6), {16,0,0,0,0,0,0,0}, (const void *)(gm_cdoua65vl1s), {15,0,0,0,0,0,0,0}, (const void *)(gm_cqlsitac67h), {17,0,0,0,0,0,0,0}, (const void *)(gm_cp1vm16k00o), {16,0,0,0,0,0,0,0}, (const void *)(gm_ctup37nprh0), {16,0,0,0,0,0,0,0}, (const void *)(gm_c8eg8klngcv), {16,0,0,0,0,0,0,0}, (const void *)(gm_chijkkb9v7j), {24,0,0,0,0,0,0,0}, (const void *)(gm_cm2d1nhofra), {17,0,0,0,0,0,0,0}, (const void *)(gm_c6u58inud9f), {14,0,0,0,0,0,0,0}, (const void *)(gm_cq38ngtmu0u), {14,0,0,0,0,0,0,0}, (const void *)(gm_cd3gcmr36i6), {19,0,0,0,0,0,0,0}, (const void *)(gm_c5vd8j1fp5d), {18,0,0,0,0,0,0,0}, (const void *)(gm_ctrmqssclsg), {17,0,0,0,0,0,0,0}, (const void *)(gm_co5ivlnadin), {18,0,0,0,0,0,0,0}, (const void *)(gm_cke9f8odt2r), {22,0,0,0,0,0,0,0}, (const void *)(gm_cgot0mrje50), {20,0,0,0,0,0,0,0}, (const void *)(gm_cpll2r58cdk), {18,0,0,0,0,0,0,0}, (const void *)(gm_cspsbl65216), {18,0,0,0,0,0,0,0}, (const void *)(gm_c5k0ejh04an), {16,0,0,0,0,0,0,0}, (const void *)(gm_cuqok62l0lf), {15,0,0,0,0,0,0,0}, (const void *)(gm_csa33nk72ou), {23,0,0,0,0,0,0,0}, (const void *)(gm_c8bbbc009ga), {16,0,0,0,0,0,0,0}, (const void *)(gm_cl6o5828o10), {15,0,0,0,0,0,0,0}, (const void *)(gm_cjrgehlgmj3), {14,0,0,0,0,0,0,0}, (const void *)(gm_cacotsgbf6n), {15,0,0,0,0,0,0,0}, (const void *)(gm_c4v8nksdc6e), {16,0,0,0,0,0,0,0}, (const void *)(gm_c0qs2s3sogv), {15,0,0,0,0,0,0,0}, (const void *)(gm_cuvf0dhmror), {16,0,0,0,0,0,0,0}, (const void *)(gm_c9a6rnn2hn4), {15,0,0,0,0,0,0,0}, (const void *)(gm_cpda74ib9cb), {18,0,0,0,0,0,0,0}, (const void *)(gm_cl6qp4vu79g), {18,0,0,0,0,0,0,0}, (const void *)(gm_ceght0boqas), {17,0,0,0,0,0,0,0}, (const void *)(gm_c5sm4ii1em6), {14,0,0,0,0,0,0,0}, (const void *)(gm_cn1htr7nqkb), {14,0,0,0,0,0,0,0}, (const void *)(gm_c9f4lq4t7vf), {13,0,0,0,0,0,0,0}, (const void *)(gm_c7s8ra8m3k6), {13,0,0,0,0,0,0,0}, (const void *)(gm_cnvtmrvjt4v), {18,0,0,0,0,0,0,0}, (const void *)(gm_cqt5es743hu), {23,0,0,0,0,0,0,0}, (const void *)(gm_co3qna5smov), {19,0,0,0,0,0,0,0}, (const void *)(gm_c4hja4a9c3g), {23,0,0,0,0,0,0,0}, (const void *)(gm_cfvpsbnq1hf), {15,0,0,0,0,0,0,0}, (const void *)(gm_coidlli77q0), {12,0,0,0,0,0,0,0}, (const void *)(gm_cp3jmousrff), {17,0,0,0,0,0,0,0}, (const void *)(gm_cbjbav8de14), {18,0,0,0,0,0,0,0}, (const void *)(gm_cc7987j6kar), {17,0,0,0,0,0,0,0}, (const void *)(gm_c42rspkso75), {20,0,0,0,0,0,0,0}, (const void *)(gm_cjairua77dj), {19,0,0,0,0,0,0,0}, (const void *)(gm_cors5ih1a43), {19,0,0,0,0,0,0,0}, (const void *)(gm_cn8opqhdqn4), {17,0,0,0,0,0,0,0}, (const void *)(gm_cl1653q3euc), {16,0,0,0,0,0,0,0}, (const void *)(gm_cmqvojd59l4), {16,0,0,0,0,0,0,0}, (const void *)(gm_c4sh0ifieab), {16,0,0,0,0,0,0,0}, (const void *)(gm_c7h8q65s7l3), {20,0,0,0,0,0,0,0}, (const void *)(gm_cmgrg9icgcd), {20,0,0,0,0,0,0,0}, (const void *)(gm_cmq3vnf0vkr), {19,0,0,0,0,0,0,0}, (const void *)(gm_chb79lcjctl), {16,0,0,0,0,0,0,0}, (const void *)(gm_cdfr6mtekf1), {13,0,0,0,0,0,0,0}, (const void *)(gm_c4d48bkjgjj), {12,0,0,0,0,0,0,0}, (const void *)(gm_cbp93q8v648), {15,0,0,0,0,0,0,0}, (const void *)(gm_c1t52r46kn8), {15,0,0,0,0,0,0,0}, (const void *)(gm_cgik6jt97k1), {17,0,0,0,0,0,0,0}, (const void *)(gm_cmbi7ihmo79), {16,0,0,0,0,0,0,0}, (const void *)(gm_copn394tv1t), {16,0,0,0,0,0,0,0}, (const void *)(gm_cr3vcb82vlj), {22,0,0,0,0,0,0,0}, (const void *)(gm_cdo119ra5j3), {20,0,0,0,0,0,0,0}, (const void *)(gm_ck97hpn5qta), {19,0,0,0,0,0,0,0}, (const void *)(gm_c5243drugg1), {21,0,0,0,0,0,0,0}, (const void *)(gm_cnjc2g5l5vk), {20,0,0,0,0,0,0,0}, (const void *)(gm_cmsvoo8tqql), {5,0,0,0,0,0,0,0}, (const void *)(gm_c2ebcullicr), {10,0,0,0,0,0,0,0}, (const void *)(gm_cn89l6f4qce), {15,0,0,0,0,0,0,0}, (const void *)(gm_ceg3i1f6gu8), {15,0,0,0,0,0,0,0}, (const void *)(gm_c05lr2re1fu), {18,0,0,0,0,0,0,0}, (const void *)(gm_cb7lacebfik), {14,0,0,0,0,0,0,0}, (const void *)(gm_cfg7rnpfaii), {7,0,0,0,0,0,0,0}, (const void *)(gm_cfunat6lk7l), {11,0,0,0,0,0,0,0}, (const void *)(gm_c7gfij120n5), {16,0,0,0,0,0,0,0}, (const void *)(gm_chvpbn3c6ol), {14,0,0,0,0,0,0,0}, (const void *)(gm_c8ldt4ggbqk), {11,0,0,0,0,0,0,0}, (const void *)(gm_ciu2pmjaram), {7,0,0,0,0,0,0,0}, (const void *)(gm_cpbkdu2a6cv), {13,0,0,0,0,0,0,0}, (const void *)(gm_c9hq8lnnvs9), {11,0,0,0,0,0,0,0}, (const void *)(gm_cbgcbcgjb8q), {16,0,0,0,0,0,0,0}, (const void *)(gm_cmp0el0eb1u), {11,0,0,0,0,0,0,0}, (const void *)(gm_c0uds5em6s9), {11,0,0,0,0,0,0,0}, (const void *)(gm_cghoqn1mu0q), {9,0,0,0,0,0,0,0}, (const void *)(gm_clf5na4794o), {13,0,0,0,0,0,0,0}, (const void *)(gm_cec2g3bv38p), {7,0,0,0,0,0,0,0}, (const void *)(gm_cu6mp422da6), {11,0,0,0,0,0,0,0}, (const void *)(gm_cvmhgf71ftk), {11,0,0,0,0,0,0,0}, (const void *)(gm_c6kp6hpk2a9), {13,0,0,0,0,0,0,0}, (const void *)(gm_cmpoeqt553r), {7,0,0,0,0,0,0,0}, (const void *)(gm_c4f9actohni), {8,0,0,0,0,0,0,0}, (const void *)(gm_cccbckc4etd), {14,0,0,0,0,0,0,0}, (const void *)(gm_c0595i964hp), {17,0,0,0,0,0,0,0}, (const void *)(gm_cpfejl5snsu), {12,0,0,0,0,0,0,0}, (const void *)(gm_cvnpan5r4mi), {9,0,0,0,0,0,0,0}, (const void *)(gm_cp7vare3klc), {9,0,0,0,0,0,0,0}, (const void *)(gm_c04b63k7q71), {12,0,0,0,0,0,0,0}, (const void *)(gm_ci5l4ka5bmn), {14,0,0,0,0,0,0,0}, (const void *)(gm_c45u3vlbqm0), {8,0,0,0,0,0,0,0}, (const void *)(gm_c83u52qqb3v), {11,0,0,0,0,0,0,0}, (const void *)(gm_c7vtf6vlv0a), {14,0,0,0,0,0,0,0}, (const void *)(gm_c71p7q4nslo), {11,0,0,0,0,0,0,0}, (const void *)(gm_c61bgs8ea9b), {12,0,0,0,0,0,0,0}, (const void *)(gm_cvc5d38mk4h), {8,0,0,0,0,0,0,0}, (const void *)(gm_csr277qhh60), {12,0,0,0,0,0,0,0}, (const void *)(gm_cej1cnkkirt), {12,0,0,0,0,0,0,0}, (const void *)(gm_cbikseq3l6t), {13,0,0,0,0,0,0,0}, (const void *)(gm_cj255hk7016), {12,0,0,0,0,0,0,0}, (const void *)(gm_c826s9n0er5), {13,0,0,0,0,0,0,0}, (const void *)(gm_cdukhmp3crr), {9,0,0,0,0,0,0,0}, (const void *)(gm_coehlan55nk), {16,0,0,0,0,0,0,0}, (const void *)(gm_cjt5ooqge36), {14,0,0,0,0,0,0,0}, (const void *)(gm_c2lg5kc93km), {14,0,0,0,0,0,0,0}, (const void *)(gm_cmdj8293p44), {15,0,0,0,0,0,0,0}, (const void *)(gm_cl74ql49rf5), {15,0,0,0,0,0,0,0}, (const void *)(gm_c1cnfh42kke), {21,0,0,0,0,0,0,0}, (const void *)(gm_ct0nvvelgb3), {14,0,0,0,0,0,0,0}, (const void *)(gm_chttgijp1sl), {15,0,0,0,0,0,0,0}, (const void *)(gm_cmtj4uio56h), {10,0,0,0,0,0,0,0}, (const void *)(gm_chf8dvhc1ii), {7,0,0,0,0,0,0,0}, (const void *)(gm_cqo26t9a95s), {13,0,0,0,0,0,0,0}, (const void *)(gm_c6au17db77u), {7,0,0,0,0,0,0,0}, (const void *)(gm_c7mlrb441nd), {13,0,0,0,0,0,0,0}, (const void *)(gm_cthei1av5r8), {17,0,0,0,0,0,0,0}, (const void *)(gm_cb2mik0mvc7), {13,0,0,0,0,0,0,0}, (const void *)(gm_c4sjjn4tbqr), {13,0,0,0,0,0,0,0}, (const void *)(gm_c0ikv5r68mf), {18,0,0,0,0,0,0,0}, (const void *)(gm_c85i34fcals), {11,0,0,0,0,0,0,0}, (const void *)(gm_cethr1eteqb), {13,0,0,0,0,0,0,0}, (const void *)(gm_cq6gp6ivvss), {13,0,0,0,0,0,0,0}, (const void *)(gm_cpodmih8rj4), {14,0,0,0,0,0,0,0}, (const void *)(gm_ciqko37gl9c), {7,0,0,0,0,0,0,0}, (const void *)(gm_csh1s0nphba), {11,0,0,0,0,0,0,0}, (const void *)(gm_ckdlv1rb10m), {10,0,0,0,0,0,0,0}, (const void *)(gm_cv1avmdj81o), {7,0,0,0,0,0,0,0}, (const void *)(gm_cg4mq03kkbe), {6,0,0,0,0,0,0,0}, (const void *)(gm_cjcnec1jfbd), {9,0,0,0,0,0,0,0}, (const void *)(gm_cqi4qgdvl89), {11,0,0,0,0,0,0,0}, (const void *)(gm_cnu4u1473cp), {14,0,0,0,0,0,0,0}, (const void *)(gm_c0oks327osr), {10,0,0,0,0,0,0,0}, (const void *)(gm_cndj1kuo7dm), {6,0,0,0,0,0,0,0}, (const void *)(gm_csect9q5pi1), {14,0,0,0,0,0,0,0}, (const void *)(gm_cm0mmuf8ppe), {11,0,0,0,0,0,0,0}, (const void *)(gm_c3bbiupctln), {11,0,0,0,0,0,0,0}, (const void *)(gm_c4oqes55hac), {11,0,0,0,0,0,0,0}, (const void *)(gm_c3hkelu4fhk), {13,0,0,0,0,0,0,0}, (const void *)(gm_c62ff0gck18), {13,0,0,0,0,0,0,0}, (const void *)(gm_c46jv6lnh88), {19,0,0,0,0,0,0,0}, (const void *)(gm_c9q58f0jo7m), {14,0,0,0,0,0,0,0}, (const void *)(gm_ca3biv4uaeg), {16,0,0,0,0,0,0,0}, (const void *)(gm_cj36gu1di7g), {12,0,0,0,0,0,0,0}, (const void *)(gm_cdmg1vu8t5t), {17,0,0,0,0,0,0,0}, (const void *)(gm_cn3otursf0t), {15,0,0,0,0,0,0,0}, (const void *)(gm_cj0ila2gn56), {14,0,0,0,0,0,0,0}, (const void *)(gm_ch6ebmtht4s), {7,0,0,0,0,0,0,0}, (const void *)(gm_ccbr9v7nacj), {7,0,0,0,0,0,0,0}, (const void *)(gm_c52sk7dj9ue), {14,0,0,0,0,0,0,0}, (const void *)(gm_c0o34b4dluq), {10,0,0,0,0,0,0,0}, (const void *)(gm_cqhr9sibkf1), {7,0,0,0,0,0,0,0}, (const void *)(gm_cdqv37qaa18), {14,0,0,0,0,0,0,0}, (const void *)(gm_cf7pk1osbs1), {11,0,0,0,0,0,0,0}, (const void *)(gm_cno2sbtrlr0), {17,0,0,0,0,0,0,0}, (const void *)(gm_c6u16tfpidg), {10,0,0,0,0,0,0,0}, (const void *)(gm_cqie13198br), {12,0,0,0,0,0,0,0}, (const void *)(gm_cjm0djhcng2), {12,0,0,0,0,0,0,0}, (const void *)(gm_ce4ne8q6v48), {10,0,0,0,0,0,0,0}, (const void *)(gm_cngiuh6e56r), {10,0,0,0,0,0,0,0}}};
const gm_c4i68jc4bv0_t gm_c4i68jc4bv0[1] __attribute__((aligned(8))) = {{(const void *)(gm_cibj24dglm2), {5,0,0,0,0,0,0,0}}};
const gm_c8tck9qi6pl_t gm_c8tck9qi6pl[1] __attribute__((aligned(8))) = {{(const void *)(gm_c90nlp6169j), {1,0,0,0,0,0,0,0}}};
const gm_cdgbrlsjvrb_t gm_cdgbrlsjvrb[1] __attribute__((aligned(8))) = {{(const void *)(gm_ctmi68o75hk), {26,0,0,0,0,0,0,0}}};
const gm_cq1lnrajb0n_t gm_cq1lnrajb0n[1] __attribute__((aligned(8))) = {{(const void *)(gm_cpcptcfv352), {8,0,0,0,0,0,0,0}, (const void *)(gm_cie17hi13a7), {4,0,0,0,0,0,0,0}, (const void *)(gm_cgmthqm4k28), {4,0,0,0,0,0,0,0}, (const void *)(gm_c6tree4ndtq), {7,0,0,0,0,0,0,0}, (const void *)(gm_c23ubrpmonq), {5,0,0,0,0,0,0,0}, (const void *)(gm_cbt7geuvcis), {3,0,0,0,0,0,0,0}, (const void *)(gm_ct2lajqjpjs), {3,0,0,0,0,0,0,0}, (const void *)(gm_ci0m8pkfv0i), {5,0,0,0,0,0,0,0}, (const void *)(gm_cf43he6s9c4), {3,0,0,0,0,0,0,0}, (const void *)(gm_c56aucdvsfl), {2,0,0,0,0,0,0,0}, (const void *)(gm_cutqqbo7hh7), {5,0,0,0,0,0,0,0}, (const void *)(gm_cjgbo7pf7l2), {12,0,0,0,0,0,0,0}, (const void *)(gm_cpmmcnjkqj3), {4,0,0,0,0,0,0,0}}};
const gm_crqb3tjd618_t gm_crqb3tjd618[1] __attribute__((aligned(8))) = {{(const void *)(gm_c8lries3c2a), {162,5,0,0,0,0,0,0}}};
const gm_k0gn7sac5pt_t gm_k0gn7sac5pt[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,232,0,0,0,86,0,0,0}, (const void *)(gm_sn4ua1mltfudn), {12,0,0,0,0,0,0,0}}};
const gm_k110umq8hn4_t gm_k110umq8hn4[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,227,1,0,0,22,0,0,0}, (const void *)(gm_siapf4ssb1jv4), {4,0,0,0,0,0,0,0}}};
const gm_k1ci04hg3pd_t gm_k1ci04hg3pd[1] __attribute__((aligned(8))) = {{(const void *)(gm_slfnv05vuf0b8), {21,0,0,0,0,0,0,0,49,1,0,0,11,0,0,0}, (const void *)(gm_srnejjd9belbk), {17,0,0,0,0,0,0,0}}};
const gm_k2djsb24bdu_t gm_k2djsb24bdu[1] __attribute__((aligned(8))) = {{(const void *)(gm_sod98slk3vnra), {19,0,0,0,0,0,0,0,110,2,0,0,80,0,0,0}, (const void *)(gm_s0kbmt1jdfkkg), {13,0,0,0,0,0,0,0}}};
const gm_k3iblj1j3pp_t gm_k3iblj1j3pp[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbu4asq8trfta), {25,0,0,0,0,0,0,0,246,0,0,0,11,0,0,0}, (const void *)(gm_ss8mnjves3ogt), {11,0,0,0,0,0,0,0}}};
const gm_k4rppo6gvcb_t gm_k4rppo6gvcb[1] __attribute__((aligned(8))) = {{(const void *)(gm_ssffver18si54), {24,0,0,0,0,0,0,0,177,3,0,0,5,0,0,0}, (const void *)(gm_spg6s3e4lci26), {9,0,0,0,0,0,0,0}}};
const gm_k6npgb58vg9_t gm_k6npgb58vg9[1] __attribute__((aligned(8))) = {{(const void *)(gm_spit8mdn0781q), {25,0,0,0,0,0,0,0,248,1,0,0,9,0,0,0}, (const void *)(gm_slu92ianijdhp), {6,0,0,0,0,0,0,0}}};
const gm_kbu3o43jr57_t gm_kbu3o43jr57[1] __attribute__((aligned(8))) = {{(const void *)(gm_s7nelggmsos42), {26,0,0,0,0,0,0,0,93,2,0,0,45,0,0,0}, (const void *)(gm_sf76hs71uqrav), {10,0,0,0,0,0,0,0}}};
const gm_kcdn8q7rsvc_t gm_kcdn8q7rsvc[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,116,0,0,0,13,0,0,0}, (const void *)(gm_sskf3okq81n04), {10,0,0,0,0,0,0,0}}};
const gm_kcsgamibg8t_t gm_kcsgamibg8t[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,53,1,0,0,22,0,0,0}, (const void *)(gm_sl1kcdemlk6n0), {9,0,0,0,0,0,0,0}}};
const gm_kdkv6b6ft37_t gm_kdkv6b6ft37[1] __attribute__((aligned(8))) = {{(const void *)(gm_sqtrdhljiapb8), {16,0,0,0,0,0,0,0,141,0,0,0,13,0,0,0}, (const void *)(gm_sddbbtt734m9j), {8,0,0,0,0,0,0,0}}};
const gm_kf24ji180ne_t gm_kf24ji180ne[1] __attribute__((aligned(8))) = {{(const void *)(gm_sbu4asq8trfta), {25,0,0,0,0,0,0,0,194,0,0,0,16,0,0,0}, (const void *)(gm_srvjd672a5cf5), {11,0,0,0,0,0,0,0}}};
const gm_kihs3be4rv6_t gm_kihs3be4rv6[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,196,0,0,0,17,0,0,0}, (const void *)(gm_sq2e6tj3vu7de), {9,0,0,0,0,0,0,0}}};
const gm_kl5b02juaoa_t gm_kl5b02juaoa[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,5,1,0,0,69,0,0,0}, (const void *)(gm_s3123vvv2kgff), {19,0,0,0,0,0,0,0}}};
const gm_klg5tq04n5s_t gm_klg5tq04n5s[1] __attribute__((aligned(8))) = {{(const void *)(gm_sqtrdhljiapb8), {16,0,0,0,0,0,0,0,146,0,0,0,13,0,0,0}, (const void *)(gm_sddbbtt734m9j), {8,0,0,0,0,0,0,0}}};
const gm_kmkb6hbaqj6_t gm_kmkb6hbaqj6[1] __attribute__((aligned(8))) = {{(const void *)(gm_spit8mdn0781q), {25,0,0,0,0,0,0,0,251,1,0,0,27,0,0,0}, (const void *)(gm_slu92ianijdhp), {6,0,0,0,0,0,0,0}}};
const gm_kmt37v6m84f_t gm_kmt37v6m84f[1] __attribute__((aligned(8))) = {{(const void *)(gm_s2lvi3hi0vkjl), {29,0,0,0,0,0,0,0,236,1,0,0,36,0,0,0}, (const void *)(gm_soddt1qk53ki9), {7,0,0,0,0,0,0,0}}};
const gm_knvhkf6cslq_t gm_knvhkf6cslq[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,170,0,0,0,13,0,0,0}, (const void *)(gm_sq2e6tj3vu7de), {9,0,0,0,0,0,0,0}}};
const gm_kp550dhuma7_t gm_kp550dhuma7[1] __attribute__((aligned(8))) = {{(const void *)(gm_sejinh96g1530), {25,0,0,0,0,0,0,0,204,0,0,0,37,0,0,0}, (const void *)(gm_sog6ie61bmisu), {6,0,0,0,0,0,0,0}}};
const gm_kptpc7q7hc4_t gm_kptpc7q7hc4[1] __attribute__((aligned(8))) = {{(const void *)(gm_sicq0s9qknrke), {24,0,0,0,0,0,0,0,208,0,0,0,30,0,0,0}, (const void *)(gm_sr249jcbafdbm), {7,0,0,0,0,0,0,0}}};
const gm_kr85ffi32os_t gm_kr85ffi32os[1] __attribute__((aligned(8))) = {{(const void *)(gm_so78814tnt5g5), {1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}}};
const gm_ksdcjqjfqsj_t gm_ksdcjqjfqsj[1] __attribute__((aligned(8))) = {{(const void *)(gm_sg82mujgottmf), {24,0,0,0,0,0,0,0,109,0,0,0,10,0,0,0}, (const void *)(gm_sh89s9kbi478a), {9,0,0,0,0,0,0,0}}};
const gm_ktbnd3fuoao_t gm_ktbnd3fuoao[1] __attribute__((aligned(8))) = {{(const void *)(gm_sue4ionbe9lgh), {20,0,0,0,0,0,0,0,77,0,0,0,21,0,0,0}, (const void *)(gm_sbiv3c5qa6ipi), {5,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl028d8ncdt3eq_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl0elencma14kh_s[] = {NULL};
const gm_spec *const gm_tpl0emlhhlpmv0s_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0eumfheo3vtt_s[] = {NULL};
const gm_spec *const gm_tpl0p9msdiklpek_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl1bno78mc58dl_s[] = {NULL};
const gm_spec *const gm_tpl1c419vqpem2n_s[] = {NULL, NULL};
const gm_spec *const gm_tpl1f7c1o805fpf_s[] = {NULL};
const gm_spec *const gm_tpl1u8koiam5nmo_s[] = {NULL};
const gm_spec *const gm_tpl20a4acojo21c_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl344kemfor61g_s[] = {NULL};
const gm_spec *const gm_tpl352s0p85j412_s[] = {NULL};
const gm_spec *const gm_tpl3dk57j0u1551_s[] = {NULL};
const gm_spec *const gm_tpl3melp777ubs8_s[] = {NULL};
const gm_spec *const gm_tpl3ssq6hkk3qrj_s[] = {NULL};
const gm_spec *const gm_tpl40m4ah8dc3ae_s[] = {NULL};
const gm_spec *const gm_tpl44lhnt293q4f_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl45q9srugpqts_s[] = {NULL};
const gm_spec *const gm_tpl4n3cnfr6vo96_s[] = {NULL};
const gm_spec *const gm_tpl54tnh29jjfju_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl5a82k57h7h7l_s[] = {NULL};
const gm_spec *const gm_tpl5gsbuafad9iq_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl5kgb1tfsut02_s[] = {NULL};
const gm_spec *const gm_tpl5u1243j7rbdp_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl60bi48lvp2qn_s[] = {NULL};
const gm_spec *const gm_tpl6186pbdul6ge_s[] = {NULL, NULL};
const gm_spec *const gm_tpl65jqebqot15g_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl68ptcev1olm6_s[] = {NULL, NULL};
const gm_spec *const gm_tpl6itong91gv3f_s[] = {NULL, NULL};
const gm_spec *const gm_tpl6q4b2p6tude6_s[] = {NULL};
const gm_spec *const gm_tpl6r9reg6pnruq_s[] = {NULL};
const gm_spec *const gm_tpl6tu8f1h1mg85_s[] = {NULL};
const gm_spec *const gm_tpl7jm92eald8b2_s[] = {NULL, NULL};
const gm_spec *const gm_tpl84s3o9ou695u_s[] = {NULL};
const gm_spec *const gm_tpl8gj5o7rmo2fl_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl8qng452btr2a_s[] = {NULL, NULL};
const gm_spec *const gm_tpl8un0qv11eeom_s[] = {NULL};
const gm_spec *const gm_tpl91b7sjgnmine_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl99gkjqjgohl8_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl9jpnn57fadge_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9kqhb5r0uube_s[] = {NULL};
const gm_spec *const gm_tpl9qc0voknsp7g_s[] = {NULL};
const gm_spec *const gm_tpl9qg0hlqqke7e_s[] = {NULL};
const gm_spec *const gm_tpl9ufa4j1b7kal_s[] = {NULL, NULL};
const gm_spec *const gm_tpla0a5a633lqve_s[] = {NULL};
const gm_spec *const gm_tpla1fscog446dv_s[] = {NULL};
const gm_spec *const gm_tpla6b7o385jo3o_s[] = {NULL};
const gm_spec *const gm_tplahe2bplk207i_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplaljstchd88ft_s[] = {NULL, NULL};
const gm_spec *const gm_tplanhmvcr622qo_s[] = {NULL};
const gm_spec *const gm_tplb1gestv9ofck_s[] = {NULL, NULL};
const gm_spec *const gm_tplb5ldvki5nntc_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplbfdkthp45ai4_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplc3kt858jk6jp_s[] = {NULL, NULL};
const gm_spec *const gm_tplc70rik6173ge_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplc8kkdoja48ii_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplc8t6jcht87o4_s[] = {NULL, NULL};
const gm_spec *const gm_tplcqfaq9vjn7hh_s[] = {NULL, NULL};
const gm_spec *const gm_tpld1hhk0kef14l_s[] = {NULL};
const gm_spec *const gm_tpldg1m204qb08c_s[] = {NULL, NULL};
const gm_spec *const gm_tpldqr3c69jgnqi_s[] = {NULL};
const gm_spec *const gm_tpldqrk6ll2jb23_s[] = {NULL};
const gm_spec *const gm_tpled61een8fpfm_s[] = {NULL};
const gm_spec *const gm_tplep4rfqi7to9g_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplf0dvnr2mq4ft_s[] = {NULL, NULL};
const gm_spec *const gm_tplfr9bfp6t7vb7_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplftg0h8omro11_s[] = {NULL};
const gm_spec *const gm_tplgism5t1v67p6_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplgm3gpate6ntg_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplgniq1bprrgpo_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplhonv8g349dv9_s[] = {NULL};
const gm_spec *const gm_tpli3i5m2srtl1a_s[] = {NULL};
const gm_spec *const gm_tpli8aunvo88ks7_s[] = {NULL};
const gm_spec *const gm_tpli8blk453jgvg_s[] = {NULL};
const gm_spec *const gm_tpliq8p2spcvq06_s[] = {NULL, NULL};
const gm_spec *const gm_tpliufjdlri3svp_s[] = {NULL, NULL};
const gm_spec *const gm_tplj0vaqlfn7orc_s[] = {NULL, NULL};
const gm_spec *const gm_tpljt2av4h7c132_s[] = {NULL};
const gm_spec *const gm_tplk1a5101vtct2_s[] = {NULL, NULL};
const gm_spec *const gm_tplk1dctbs79mmk_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplkj8cf8psv8p6_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplkjh7li83dd9g_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplkkvn546crm4n_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplkpqhnfan9vel_s[] = {NULL};
const gm_spec *const gm_tplkucr7969socr_s[] = {NULL};
const gm_spec *const gm_tpll738pfnpjq8c_s[] = {NULL};
const gm_spec *const gm_tpllaqikqjbb69k_s[] = {NULL};
const gm_spec *const gm_tpllcp48j1qim70_s[] = {NULL};
const gm_spec *const gm_tpllfgb42aufjqd_s[] = {NULL};
const gm_spec *const gm_tpllp752obmvr55_s[] = {NULL};
const gm_spec *const gm_tpllpopiint29pt_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplm01msh3jahhc_s[] = {NULL};
const gm_spec *const gm_tplm0hmbm6de8ke_s[] = {NULL, NULL};
const gm_spec *const gm_tplmpc7ghuokash_s[] = {NULL, NULL};
const gm_spec *const gm_tpln1ol2o7bp7d9_s[] = {NULL, NULL};
const gm_spec *const gm_tpln4hlddpv31vi_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpln94s9is0j4f3_s[] = {NULL, NULL};
const gm_spec *const gm_tplncscrjg4euhr_s[] = {NULL, NULL};
const gm_spec *const gm_tplnj652dueebni_s[] = {NULL, NULL};
const gm_spec *const gm_tplnkb386hrc6va_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplnodn319tb55r_s[] = {NULL};
const gm_spec *const gm_tplnt454lmhb7iv_s[] = {NULL};
const gm_spec *const gm_tplnunrbopfpsiq_s[] = {NULL, NULL};
const gm_spec *const gm_tplo203818ggfa8_s[] = {NULL};
const gm_spec *const gm_tplo86vjskljqn2_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplo9jqsuhc8mto_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tploc8iqi9f2el1_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplokoueqaolfmt_s[] = {NULL};
const gm_spec *const gm_tplolsc5tfmth66_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplopbg40ai4id4_s[] = {NULL};
const gm_spec *const gm_tplos5garngkrde_s[] = {NULL, NULL};
const gm_spec *const gm_tplos649kqnf7fi_s[] = {NULL, NULL};
const gm_spec *const gm_tplotost4gd8bha_s[] = {NULL, NULL};
const gm_spec *const gm_tplpfv6kueslks8_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplqfd6psgbs9nh_s[] = {NULL};
const gm_spec *const gm_tplr42r2lp0p4d1_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplr658bpp0dnar_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplrfnb607u5hvd_s[] = {NULL, NULL};
const gm_spec *const gm_tplrodjuj3fgmsa_s[] = {NULL, NULL};
const gm_spec *const gm_tplrp27aeu2njq5_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplrvl1hqu8hbkh_s[] = {NULL, NULL};
const gm_spec *const gm_tpls19nuda8st36_s[] = {NULL};
const gm_spec *const gm_tpls6cg1uub8gfo_s[] = {NULL};
const gm_spec *const gm_tpls8octb03drbp_s[] = {NULL};
const gm_spec *const gm_tplsgm949s33v8m_s[] = {NULL};
const gm_spec *const gm_tplsj9mr6c7bq9f_s[] = {NULL, NULL};
const gm_spec *const gm_tplsm5f7cplsvdp_s[] = {NULL, NULL};
const gm_spec *const gm_tplt0qsjg06adbb_s[] = {NULL, NULL};
const gm_spec *const gm_tplt320ru9bfpdd_s[] = {NULL};
const gm_spec *const gm_tplt5hu85fc8epn_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpltdoamgi2k9f9_s[] = {NULL, NULL};
const gm_spec *const gm_tplttoavo0o7ugf_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplu0h8mqm004jg_s[] = {NULL};
const gm_spec *const gm_tplu65jn8nvmavg_s[] = {NULL};
const gm_spec *const gm_tplubod389iot6h_s[] = {NULL};
const gm_spec *const gm_tpludt9aee4n14r_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplue2kdcikgcof_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplui5jhtbi10vv_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplujib2v17rmil_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplurkkmrij8g4f_s[] = {NULL, NULL};
const gm_spec *const gm_tplurleasos6378_s[] = {NULL};
const gm_spec *const gm_tplv23k7silrvnp_s[] = {NULL};
const gm_spec *const gm_tplvpehcchgo971_s[] = {NULL};
const gm_spec *const gm_tplvpjd91cp2l7g_s[] = {NULL, NULL};
const gm_spec *const gm_tplvqtc1muq8317_s[] = {NULL, NULL};
const gm_spec *const gm_tplvv610d042tt6_s[] = {NULL, NULL, NULL};
const gm_tmpl gm_tpl00rv7vuig9ur = {1u, gm_tpl00rv7vuig9ur_p, gm_tpl00rv7vuig9ur_i, gm_tpl00rv7vuig9ur_s};
const gm_tmpl gm_tpl05osb04qe3ad = {1u, gm_tpl05osb04qe3ad_p, gm_tpl05osb04qe3ad_i, gm_tpl05osb04qe3ad_s};
const gm_tmpl gm_tpl086m1ajg247c = {3u, gm_tpl086m1ajg247c_p, gm_tpl086m1ajg247c_i, gm_tpl086m1ajg247c_s};
const gm_tmpl gm_tpl0c6dqa77t4d7 = {2u, gm_tpl0c6dqa77t4d7_p, gm_tpl0c6dqa77t4d7_i, gm_tpl0c6dqa77t4d7_s};
const gm_tmpl gm_tpl0fpifsdum8e8 = {2u, gm_tpl0fpifsdum8e8_p, gm_tpl0fpifsdum8e8_i, gm_tpl0fpifsdum8e8_s};
const gm_tmpl gm_tpl0lggla435q5r = {1u, gm_tpl0lggla435q5r_p, gm_tpl0lggla435q5r_i, gm_tpl0lggla435q5r_s};
const gm_tmpl gm_tpl0o80ilivc5vg = {2u, gm_tpl0o80ilivc5vg_p, gm_tpl0o80ilivc5vg_i, gm_tpl0o80ilivc5vg_s};
const gm_tmpl gm_tpl0rcpsn4p91ap = {1u, gm_tpl0rcpsn4p91ap_p, gm_tpl0rcpsn4p91ap_i, gm_tpl0rcpsn4p91ap_s};
const gm_tmpl gm_tpl15v8rvh46nek = {1u, gm_tpl15v8rvh46nek_p, gm_tpl15v8rvh46nek_i, gm_tpl15v8rvh46nek_s};
const gm_tmpl gm_tpl1jgkoe8u9299 = {6u, gm_tpl1jgkoe8u9299_p, gm_tpl1jgkoe8u9299_i, gm_tpl1jgkoe8u9299_s};
const gm_tmpl gm_tpl1qq6rf1tb5ds = {1u, gm_tpl1qq6rf1tb5ds_p, gm_tpl1qq6rf1tb5ds_i, gm_tpl1qq6rf1tb5ds_s};
const gm_tmpl gm_tpl23mh8eh9cef6 = {3u, gm_tpl23mh8eh9cef6_p, gm_tpl23mh8eh9cef6_i, gm_tpl23mh8eh9cef6_s};
const gm_tmpl gm_tpl2elhnsa5eket = {1u, gm_tpl2elhnsa5eket_p, gm_tpl2elhnsa5eket_i, gm_tpl2elhnsa5eket_s};
const gm_tmpl gm_tpl2gebin91ghlu = {2u, gm_tpl2gebin91ghlu_p, gm_tpl2gebin91ghlu_i, gm_tpl2gebin91ghlu_s};
const gm_tmpl gm_tpl2lqr5lnbpsvm = {3u, gm_tpl2lqr5lnbpsvm_p, gm_tpl2lqr5lnbpsvm_i, gm_tpl2lqr5lnbpsvm_s};
const gm_tmpl gm_tpl2od99j0nh2ah = {1u, gm_tpl2od99j0nh2ah_p, gm_tpl2od99j0nh2ah_i, gm_tpl2od99j0nh2ah_s};
const gm_tmpl gm_tpl2re1r0fre48m = {1u, gm_tpl2re1r0fre48m_p, gm_tpl2re1r0fre48m_i, gm_tpl2re1r0fre48m_s};
const gm_tmpl gm_tpl2t32b8pbge3k = {2u, gm_tpl2t32b8pbge3k_p, gm_tpl2t32b8pbge3k_i, gm_tpl2t32b8pbge3k_s};
const gm_tmpl gm_tpl386j11hdkrib = {3u, gm_tpl386j11hdkrib_p, gm_tpl386j11hdkrib_i, gm_tpl386j11hdkrib_s};
const gm_tmpl gm_tpl409di1gnsfit = {2u, gm_tpl409di1gnsfit_p, gm_tpl409di1gnsfit_i, gm_tpl409di1gnsfit_s};
const gm_tmpl gm_tpl46u099ch4aa2 = {1u, gm_tpl46u099ch4aa2_p, gm_tpl46u099ch4aa2_i, gm_tpl46u099ch4aa2_s};
const gm_tmpl gm_tpl4fsqp48pmnd1 = {1u, gm_tpl4fsqp48pmnd1_p, gm_tpl4fsqp48pmnd1_i, gm_tpl4fsqp48pmnd1_s};
const gm_tmpl gm_tpl51u3ki3ilqou = {5u, gm_tpl51u3ki3ilqou_p, gm_tpl51u3ki3ilqou_i, gm_tpl51u3ki3ilqou_s};
const gm_tmpl gm_tpl53ihvkdedd31 = {1u, gm_tpl53ihvkdedd31_p, gm_tpl53ihvkdedd31_i, gm_tpl53ihvkdedd31_s};
const gm_tmpl gm_tpl59iq1fkasntv = {8u, gm_tpl59iq1fkasntv_p, gm_tpl59iq1fkasntv_i, gm_tpl59iq1fkasntv_s};
const gm_tmpl gm_tpl60bi48lvp2qn = {1u, gm_tpl60bi48lvp2qn_p, gm_tpl60bi48lvp2qn_i, gm_tpl60bi48lvp2qn_s};
const gm_tmpl gm_tpl60na9lt7qpkj = {2u, gm_tpl60na9lt7qpkj_p, gm_tpl60na9lt7qpkj_i, gm_tpl60na9lt7qpkj_s};
const gm_tmpl gm_tpl6aun18n95934 = {3u, gm_tpl6aun18n95934_p, gm_tpl6aun18n95934_i, gm_tpl6aun18n95934_s};
const gm_tmpl gm_tpl6fm59pne5ng7 = {1u, gm_tpl6fm59pne5ng7_p, gm_tpl6fm59pne5ng7_i, gm_tpl6fm59pne5ng7_s};
const gm_tmpl gm_tpl6hqg4qptvadc = {1u, gm_tpl6hqg4qptvadc_p, gm_tpl6hqg4qptvadc_i, gm_tpl6hqg4qptvadc_s};
const gm_tmpl gm_tpl6ue06erksjt1 = {6u, gm_tpl6ue06erksjt1_p, gm_tpl6ue06erksjt1_i, gm_tpl6ue06erksjt1_s};
const gm_tmpl gm_tpl7077ik6tacjs = {1u, gm_tpl7077ik6tacjs_p, gm_tpl7077ik6tacjs_i, gm_tpl7077ik6tacjs_s};
const gm_tmpl gm_tpl70tkged35ahl = {2u, gm_tpl70tkged35ahl_p, gm_tpl70tkged35ahl_i, gm_tpl70tkged35ahl_s};
const gm_tmpl gm_tpl7b1ibjg22p4i = {1u, gm_tpl7b1ibjg22p4i_p, gm_tpl7b1ibjg22p4i_i, gm_tpl7b1ibjg22p4i_s};
const gm_tmpl gm_tpl7b2kb2ainpff = {6u, gm_tpl7b2kb2ainpff_p, gm_tpl7b2kb2ainpff_i, gm_tpl7b2kb2ainpff_s};
const gm_tmpl gm_tpl7e5tr64a0u6e = {1u, gm_tpl7e5tr64a0u6e_p, gm_tpl7e5tr64a0u6e_i, gm_tpl7e5tr64a0u6e_s};
const gm_tmpl gm_tpl7jcipkfrf2s5 = {1u, gm_tpl7jcipkfrf2s5_p, gm_tpl7jcipkfrf2s5_i, gm_tpl7jcipkfrf2s5_s};
const gm_tmpl gm_tpl7jm92eald8b2 = {2u, gm_tpl7jm92eald8b2_p, gm_tpl7jm92eald8b2_i, gm_tpl7jm92eald8b2_s};
const gm_tmpl gm_tpl80avf3gokjno = {3u, gm_tpl80avf3gokjno_p, gm_tpl80avf3gokjno_i, gm_tpl80avf3gokjno_s};
const gm_tmpl gm_tpl8f1efhudc5d4 = {1u, gm_tpl8f1efhudc5d4_p, gm_tpl8f1efhudc5d4_i, gm_tpl8f1efhudc5d4_s};
const gm_tmpl gm_tpl8ssnfo686ogd = {3u, gm_tpl8ssnfo686ogd_p, gm_tpl8ssnfo686ogd_i, gm_tpl8ssnfo686ogd_s};
const gm_tmpl gm_tpl99gkjqjgohl8 = {3u, gm_tpl99gkjqjgohl8_p, gm_tpl99gkjqjgohl8_i, gm_tpl99gkjqjgohl8_s};
const gm_tmpl gm_tpl9iaqf5bbsv8o = {1u, gm_tpl9iaqf5bbsv8o_p, gm_tpl9iaqf5bbsv8o_i, gm_tpl9iaqf5bbsv8o_s};
const gm_tmpl gm_tpl9ibjmfjq0iar = {1u, gm_tpl9ibjmfjq0iar_p, gm_tpl9ibjmfjq0iar_i, gm_tpl9ibjmfjq0iar_s};
const gm_tmpl gm_tpl9jrfnomsrfk1 = {2u, gm_tpl9jrfnomsrfk1_p, gm_tpl9jrfnomsrfk1_i, gm_tpl9jrfnomsrfk1_s};
const gm_tmpl gm_tpl9kqhb5r0uube = {1u, gm_tpl9kqhb5r0uube_p, gm_tpl9kqhb5r0uube_i, gm_tpl9kqhb5r0uube_s};
const gm_tmpl gm_tpl9kt3nn7p3a92 = {1u, gm_tpl9kt3nn7p3a92_p, gm_tpl9kt3nn7p3a92_i, gm_tpl9kt3nn7p3a92_s};
const gm_tmpl gm_tpla1fscog446dv = {1u, gm_tpla1fscog446dv_p, gm_tpla1fscog446dv_i, gm_tpla1fscog446dv_s};
const gm_tmpl gm_tpla4jdv6pnguh4 = {1u, gm_tpla4jdv6pnguh4_p, gm_tpla4jdv6pnguh4_i, gm_tpla4jdv6pnguh4_s};
const gm_tmpl gm_tplaahjt316h1v3 = {1u, gm_tplaahjt316h1v3_p, gm_tplaahjt316h1v3_i, gm_tplaahjt316h1v3_s};
const gm_tmpl gm_tplb8kabsvo7ffq = {1u, gm_tplb8kabsvo7ffq_p, gm_tplb8kabsvo7ffq_i, gm_tplb8kabsvo7ffq_s};
const gm_tmpl gm_tplbbopfj3f21eb = {1u, gm_tplbbopfj3f21eb_p, gm_tplbbopfj3f21eb_i, gm_tplbbopfj3f21eb_s};
const gm_tmpl gm_tplbmcpcu1c6osb = {6u, gm_tplbmcpcu1c6osb_p, gm_tplbmcpcu1c6osb_i, gm_tplbmcpcu1c6osb_s};
const gm_tmpl gm_tplbo11j4rgqkb3 = {1u, gm_tplbo11j4rgqkb3_p, gm_tplbo11j4rgqkb3_i, gm_tplbo11j4rgqkb3_s};
const gm_tmpl gm_tplc9tp23qd34hn = {1u, gm_tplc9tp23qd34hn_p, gm_tplc9tp23qd34hn_i, gm_tplc9tp23qd34hn_s};
const gm_tmpl gm_tplceemmmm7iuq6 = {2u, gm_tplceemmmm7iuq6_p, gm_tplceemmmm7iuq6_i, gm_tplceemmmm7iuq6_s};
const gm_tmpl gm_tplceihv99elj2t = {2u, gm_tplceihv99elj2t_p, gm_tplceihv99elj2t_i, gm_tplceihv99elj2t_s};
const gm_tmpl gm_tplde4760b0jcjn = {2u, gm_tplde4760b0jcjn_p, gm_tplde4760b0jcjn_i, gm_tplde4760b0jcjn_s};
const gm_tmpl gm_tpldiv6dh0or1km = {4u, gm_tpldiv6dh0or1km_p, gm_tpldiv6dh0or1km_i, gm_tpldiv6dh0or1km_s};
const gm_tmpl gm_tpldm28gt81dafq = {1u, gm_tpldm28gt81dafq_p, gm_tpldm28gt81dafq_i, gm_tpldm28gt81dafq_s};
const gm_tmpl gm_tpldqjt9kdk4ntt = {1u, gm_tpldqjt9kdk4ntt_p, gm_tpldqjt9kdk4ntt_i, gm_tpldqjt9kdk4ntt_s};
const gm_tmpl gm_tpldu1003b7br77 = {3u, gm_tpldu1003b7br77_p, gm_tpldu1003b7br77_i, gm_tpldu1003b7br77_s};
const gm_tmpl gm_tple6e96jcr39fk = {2u, gm_tple6e96jcr39fk_p, gm_tple6e96jcr39fk_i, gm_tple6e96jcr39fk_s};
const gm_tmpl gm_tple83f280583pu = {5u, gm_tple83f280583pu_p, gm_tple83f280583pu_i, gm_tple83f280583pu_s};
const gm_tmpl gm_tplearne4k3u61l = {2u, gm_tplearne4k3u61l_p, gm_tplearne4k3u61l_i, gm_tplearne4k3u61l_s};
const gm_tmpl gm_tpleb7ph7fjnlbm = {2u, gm_tpleb7ph7fjnlbm_p, gm_tpleb7ph7fjnlbm_i, gm_tpleb7ph7fjnlbm_s};
const gm_tmpl gm_tplf8sk1emh7h9k = {1u, gm_tplf8sk1emh7h9k_p, gm_tplf8sk1emh7h9k_i, gm_tplf8sk1emh7h9k_s};
const gm_tmpl gm_tplfdsuiujvavc8 = {3u, gm_tplfdsuiujvavc8_p, gm_tplfdsuiujvavc8_i, gm_tplfdsuiujvavc8_s};
const gm_tmpl gm_tplfr9bfp6t7vb7 = {14u, gm_tplfr9bfp6t7vb7_p, gm_tplfr9bfp6t7vb7_i, gm_tplfr9bfp6t7vb7_s};
const gm_tmpl gm_tplfv85d3oogq60 = {1u, gm_tplfv85d3oogq60_p, gm_tplfv85d3oogq60_i, gm_tplfv85d3oogq60_s};
const gm_tmpl gm_tplg0lh6vujmm6o = {1u, gm_tplg0lh6vujmm6o_p, gm_tplg0lh6vujmm6o_i, gm_tplg0lh6vujmm6o_s};
const gm_tmpl gm_tplg575kk57c4i8 = {2u, gm_tplg575kk57c4i8_p, gm_tplg575kk57c4i8_i, gm_tplg575kk57c4i8_s};
const gm_tmpl gm_tplgm3gpate6ntg = {3u, gm_tplgm3gpate6ntg_p, gm_tplgm3gpate6ntg_i, gm_tplgm3gpate6ntg_s};
const gm_tmpl gm_tplh0kdp5708tgq = {1u, gm_tplh0kdp5708tgq_p, gm_tplh0kdp5708tgq_i, gm_tplh0kdp5708tgq_s};
const gm_tmpl gm_tplh99fh88dm5hg = {6u, gm_tplh99fh88dm5hg_p, gm_tplh99fh88dm5hg_i, gm_tplh99fh88dm5hg_s};
const gm_tmpl gm_tplhakpdnmel75a = {1u, gm_tplhakpdnmel75a_p, gm_tplhakpdnmel75a_i, gm_tplhakpdnmel75a_s};
const gm_tmpl gm_tplht122d0ji4km = {2u, gm_tplht122d0ji4km_p, gm_tplht122d0ji4km_i, gm_tplht122d0ji4km_s};
const gm_tmpl gm_tpli2vu74n9ss6f = {1u, gm_tpli2vu74n9ss6f_p, gm_tpli2vu74n9ss6f_i, gm_tpli2vu74n9ss6f_s};
const gm_tmpl gm_tplirssmhh6k0ov = {3u, gm_tplirssmhh6k0ov_p, gm_tplirssmhh6k0ov_i, gm_tplirssmhh6k0ov_s};
const gm_tmpl gm_tplit8jkrg5bt3p = {1u, gm_tplit8jkrg5bt3p_p, gm_tplit8jkrg5bt3p_i, gm_tplit8jkrg5bt3p_s};
const gm_tmpl gm_tpljf9iocqf0fr6 = {1u, gm_tpljf9iocqf0fr6_p, gm_tpljf9iocqf0fr6_i, gm_tpljf9iocqf0fr6_s};
const gm_tmpl gm_tpljhar6jmbtsst = {1u, gm_tpljhar6jmbtsst_p, gm_tpljhar6jmbtsst_i, gm_tpljhar6jmbtsst_s};
const gm_tmpl gm_tplk13976gpibvh = {1u, gm_tplk13976gpibvh_p, gm_tplk13976gpibvh_i, gm_tplk13976gpibvh_s};
const gm_tmpl gm_tplk1bfcgi2onam = {1u, gm_tplk1bfcgi2onam_p, gm_tplk1bfcgi2onam_i, gm_tplk1bfcgi2onam_s};
const gm_tmpl gm_tplk311bin6744b = {0u, gm_tplk311bin6744b_p, NULL, NULL};
const gm_tmpl gm_tplkinjhvj7vqlj = {1u, gm_tplkinjhvj7vqlj_p, gm_tplkinjhvj7vqlj_i, gm_tplkinjhvj7vqlj_s};
const gm_tmpl gm_tplkpmnsso79v4r = {1u, gm_tplkpmnsso79v4r_p, gm_tplkpmnsso79v4r_i, gm_tplkpmnsso79v4r_s};
const gm_tmpl gm_tplktj7cco9lq40 = {2u, gm_tplktj7cco9lq40_p, gm_tplktj7cco9lq40_i, gm_tplktj7cco9lq40_s};
const gm_tmpl gm_tpll408251sp58f = {1u, gm_tpll408251sp58f_p, gm_tpll408251sp58f_i, gm_tpll408251sp58f_s};
const gm_tmpl gm_tplld9ec28u7qtd = {5u, gm_tplld9ec28u7qtd_p, gm_tplld9ec28u7qtd_i, gm_tplld9ec28u7qtd_s};
const gm_tmpl gm_tpllktp07diubcq = {2u, gm_tpllktp07diubcq_p, gm_tpllktp07diubcq_i, gm_tpllktp07diubcq_s};
const gm_tmpl gm_tpllovel7a2ips1 = {2u, gm_tpllovel7a2ips1_p, gm_tpllovel7a2ips1_i, gm_tpllovel7a2ips1_s};
const gm_tmpl gm_tplm16s64mnihe4 = {1u, gm_tplm16s64mnihe4_p, gm_tplm16s64mnihe4_i, gm_tplm16s64mnihe4_s};
const gm_tmpl gm_tplm511o9lpn0tb = {4u, gm_tplm511o9lpn0tb_p, gm_tplm511o9lpn0tb_i, gm_tplm511o9lpn0tb_s};
const gm_tmpl gm_tplm6g8a9odsasi = {1u, gm_tplm6g8a9odsasi_p, gm_tplm6g8a9odsasi_i, gm_tplm6g8a9odsasi_s};
const gm_tmpl gm_tplmgfdkn914lr7 = {4u, gm_tplmgfdkn914lr7_p, gm_tplmgfdkn914lr7_i, gm_tplmgfdkn914lr7_s};
const gm_tmpl gm_tplmkb4jrr2jqel = {1u, gm_tplmkb4jrr2jqel_p, gm_tplmkb4jrr2jqel_i, gm_tplmkb4jrr2jqel_s};
const gm_tmpl gm_tplmrpf5m9qkka0 = {2u, gm_tplmrpf5m9qkka0_p, gm_tplmrpf5m9qkka0_i, gm_tplmrpf5m9qkka0_s};
const gm_tmpl gm_tplmurfi7rvdamc = {1u, gm_tplmurfi7rvdamc_p, gm_tplmurfi7rvdamc_i, gm_tplmurfi7rvdamc_s};
const gm_tmpl gm_tpln7ptjfs3pum5 = {1u, gm_tpln7ptjfs3pum5_p, gm_tpln7ptjfs3pum5_i, gm_tpln7ptjfs3pum5_s};
const gm_tmpl gm_tpln94s9is0j4f3 = {2u, gm_tpln94s9is0j4f3_p, gm_tpln94s9is0j4f3_i, gm_tpln94s9is0j4f3_s};
const gm_tmpl gm_tplnd5opdv87prb = {1u, gm_tplnd5opdv87prb_p, gm_tplnd5opdv87prb_i, gm_tplnd5opdv87prb_s};
const gm_tmpl gm_tplnj647l00ku7g = {3u, gm_tplnj647l00ku7g_p, gm_tplnj647l00ku7g_i, gm_tplnj647l00ku7g_s};
const gm_tmpl gm_tplnl7d4k0qgogq = {1u, gm_tplnl7d4k0qgogq_p, gm_tplnl7d4k0qgogq_i, gm_tplnl7d4k0qgogq_s};
const gm_tmpl gm_tplnt454lmhb7iv = {1u, gm_tplnt454lmhb7iv_p, gm_tplnt454lmhb7iv_i, gm_tplnt454lmhb7iv_s};
const gm_tmpl gm_tplp4f8nloo6fdo = {1u, gm_tplp4f8nloo6fdo_p, gm_tplp4f8nloo6fdo_i, gm_tplp4f8nloo6fdo_s};
const gm_tmpl gm_tplp5mnidu5m01d = {1u, gm_tplp5mnidu5m01d_p, gm_tplp5mnidu5m01d_i, gm_tplp5mnidu5m01d_s};
const gm_tmpl gm_tplp81h2rbu9gd2 = {1u, gm_tplp81h2rbu9gd2_p, gm_tplp81h2rbu9gd2_i, gm_tplp81h2rbu9gd2_s};
const gm_tmpl gm_tplpaq33rl4cnb8 = {2u, gm_tplpaq33rl4cnb8_p, gm_tplpaq33rl4cnb8_i, gm_tplpaq33rl4cnb8_s};
const gm_tmpl gm_tplpcjaq35mrruk = {3u, gm_tplpcjaq35mrruk_p, gm_tplpcjaq35mrruk_i, gm_tplpcjaq35mrruk_s};
const gm_tmpl gm_tplphhek0ftk4l3 = {1u, gm_tplphhek0ftk4l3_p, gm_tplphhek0ftk4l3_i, gm_tplphhek0ftk4l3_s};
const gm_tmpl gm_tplpntcuu1r3a58 = {8u, gm_tplpntcuu1r3a58_p, gm_tplpntcuu1r3a58_i, gm_tplpntcuu1r3a58_s};
const gm_tmpl gm_tplq5eond7ctc71 = {1u, gm_tplq5eond7ctc71_p, gm_tplq5eond7ctc71_i, gm_tplq5eond7ctc71_s};
const gm_tmpl gm_tplqfu63ajpo70a = {1u, gm_tplqfu63ajpo70a_p, gm_tplqfu63ajpo70a_i, gm_tplqfu63ajpo70a_s};
const gm_tmpl gm_tplqnml5avaeikk = {1u, gm_tplqnml5avaeikk_p, gm_tplqnml5avaeikk_i, gm_tplqnml5avaeikk_s};
const gm_tmpl gm_tplrfnb607u5hvd = {2u, gm_tplrfnb607u5hvd_p, gm_tplrfnb607u5hvd_i, gm_tplrfnb607u5hvd_s};
const gm_tmpl gm_tplrkvt0j8tqlqg = {1u, gm_tplrkvt0j8tqlqg_p, gm_tplrkvt0j8tqlqg_i, gm_tplrkvt0j8tqlqg_s};
const gm_tmpl gm_tplruf3ms5lqgst = {1u, gm_tplruf3ms5lqgst_p, gm_tplruf3ms5lqgst_i, gm_tplruf3ms5lqgst_s};
const gm_tmpl gm_tpls2ou5a11vcn7 = {2u, gm_tpls2ou5a11vcn7_p, gm_tpls2ou5a11vcn7_i, gm_tpls2ou5a11vcn7_s};
const gm_tmpl gm_tpls80s4u4ujepk = {7u, gm_tpls80s4u4ujepk_p, gm_tpls80s4u4ujepk_i, gm_tpls80s4u4ujepk_s};
const gm_tmpl gm_tplsc9pqkp31v7e = {1u, gm_tplsc9pqkp31v7e_p, gm_tplsc9pqkp31v7e_i, gm_tplsc9pqkp31v7e_s};
const gm_tmpl gm_tplsdokr8v76bhc = {1u, gm_tplsdokr8v76bhc_p, gm_tplsdokr8v76bhc_i, gm_tplsdokr8v76bhc_s};
const gm_tmpl gm_tplsjufktgf4o1v = {1u, gm_tplsjufktgf4o1v_p, gm_tplsjufktgf4o1v_i, gm_tplsjufktgf4o1v_s};
const gm_tmpl gm_tplsk61arhvk7g4 = {2u, gm_tplsk61arhvk7g4_p, gm_tplsk61arhvk7g4_i, gm_tplsk61arhvk7g4_s};
const gm_tmpl gm_tplstvathjp5opl = {4u, gm_tplstvathjp5opl_p, gm_tplstvathjp5opl_i, gm_tplstvathjp5opl_s};
const gm_tmpl gm_tplt8hcvvk31bg7 = {1u, gm_tplt8hcvvk31bg7_p, gm_tplt8hcvvk31bg7_i, gm_tplt8hcvvk31bg7_s};
const gm_tmpl gm_tplu03n8r1ga123 = {1u, gm_tplu03n8r1ga123_p, gm_tplu03n8r1ga123_i, gm_tplu03n8r1ga123_s};
const gm_tmpl gm_tplukjghf5ng2te = {2u, gm_tplukjghf5ng2te_p, gm_tplukjghf5ng2te_i, gm_tplukjghf5ng2te_s};
const gm_tmpl gm_tpluldhqdblqoav = {1u, gm_tpluldhqdblqoav_p, gm_tpluldhqdblqoav_i, gm_tpluldhqdblqoav_s};
const gm_tmpl gm_tplvf2bf6hftf4i = {2u, gm_tplvf2bf6hftf4i_p, gm_tplvf2bf6hftf4i_i, gm_tplvf2bf6hftf4i_s};
const gm_tmpl gm_tplvm7e7lfhcheu = {2u, gm_tplvm7e7lfhcheu_p, gm_tplvm7e7lfhcheu_i, gm_tplvm7e7lfhcheu_s};
const gm_tmpl gm_tplvonunpuh0kn8 = {1u, gm_tplvonunpuh0kn8_p, gm_tplvonunpuh0kn8_i, gm_tplvonunpuh0kn8_s};
const gm_tmpl gm_tplvvra4j0j9pnt = {1u, gm_tplvvra4j0j9pnt_p, gm_tplvvra4j0j9pnt_i, gm_tplvvra4j0j9pnt_s};
const gm_tmpl_piece gm_tpl0c7sat2t7j6v_p[] = {{gm_s1mh1dhprjqfo, 18}, {gm_smp6ue9h98hbc, 30}};
const gm_tmpl_piece gm_tpl0e2i60vm7gtr_p[] = {{gm_sao4mumvadoct, 3}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl0emlhhlpmv0s_p[] = {{gm_snls9i3gr3n3f, 40}, {gm_s8abg3vemofr6, 3}, {gm_sp8ppesjprts0, 66}};
const gm_tmpl_piece gm_tpl0vock46lp3ec_p[] = {{gm_s0mpcnom7nq2p, 46}, {gm_skitebsmtce1i, 33}, {gm_sjnkguo0atpm5, 2}};
const gm_tmpl_piece gm_tpl1sdu3l536hkg_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_st52k2850n5r5, 4}, {gm_so9fl7jecsmrb, 26}, {gm_sp2a19d61vbe0, 3}, {gm_sgukm1evmrjal, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl29spsi1atllj_p[] = {{gm_sevf8q26aov70, 5}, {gm_s39mljh669qgl, 1}, {gm_s39mljh669qgl, 1}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl34lim186g0fm_p[] = {{gm_s2mvbldeg43ph, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl4g6bpqlb10dt_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s85m9c4pt0ikp, 5}};
const gm_tmpl_piece gm_tpl4kmab8oiki17_p[] = {{gm_s4t8kk8uuclvr, 26}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tpl4mhnbmvg0r80_p[] = {{gm_sk2dpusgkm375, 21}, {gm_smbjf525bk9a0, 19}};
const gm_tmpl_piece gm_tpl4upfck3qu2er_p[] = {{gm_sr2kfei26cj64, 17}, {gm_s0m0qaokk51g0, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl5a8og2hcltt3_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sf3f9da3960bu, 5}, {gm_sp02qqgucmpt7, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl5cbugllfe764_p[] = {{gm_smooaouqmm8dj, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_s3p0rbs9hc3lg, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl5svfna5ij5ui_p[] = {{gm_shv3ttlq9l359, 14}, {gm_s3p0rbs9hc3lg, 1}, {gm_smooaouqmm8dj, 1}, {gm_scm3afv9qr78v, 4}};
const gm_tmpl_piece gm_tpl5vfcnh2qs08h_p[] = {{gm_strsld72u30ds, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl63iuq3je4sbr_p[] = {{gm_se4r520bkfair, 17}, {gm_sd6vqnf9glo8m, 50}};
const gm_tmpl_piece gm_tpl642cf7k81lop_p[] = {{gm_seflbetisd1ui, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl64qrh372lslh_p[] = {{gm_sudnegb3umvac, 11}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sq12h87ngj5nl, 8}};
const gm_tmpl_piece gm_tpl69qlgb4nvkqp_p[] = {{gm_sj9krj49k3580, 9}, {gm_sqdfr4k3vea5p, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl6boglt2rkmh4_p[] = {{gm_slfinpjh0406b, 46}, {gm_scd1bb5dijnis, 14}};
const gm_tmpl_piece gm_tpl6lpvgmmqlalm_p[] = {{gm_s5pm13tivcrur, 14}, {gm_sh60ig4u675k6, 73}};
const gm_tmpl_piece gm_tpl7077ik6tacjs_p[] = {{gm_sf70uj74f828j, 29}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl75b43ohtuvq2_p[] = {{gm_sasea0sobfkrs, 7}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tpl78lk9ugsmc0b_p[] = {{gm_secrjke11f3ph, 12}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7cjap0b34jjm_p[] = {{gm_s19m2tlro6kap, 44}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl7eehu7c1eqka_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sd323o3qr3mfd, 63}};
const gm_tmpl_piece gm_tpl7f353bgqsspm_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sg1pc6fb3gsqc, 25}, {gm_sev4jhp8o91jv, 34}};
const gm_tmpl_piece gm_tpl7net9ifts13e_p[] = {{gm_sc0mj6111f7cc, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl7t589bv3t4us_p[] = {{gm_so78814tnt5g5, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl8e3bstsiunnf_p[] = {{gm_s2rbapbbig1pe, 18}, {gm_sdb0r861se9vc, 5}, {gm_sr26j6lp0gfqo, 10}, {gm_smooaouqmm8dj, 1}, {gm_si4l87dl4tpkq, 7}, {gm_ssk4a01soguqj, 6}, {gm_s1k9ppdml4qoi, 23}, {gm_scar79rh7pbib, 4}, {gm_sjdmecn43mg7g, 4}, {gm_smkjt85hud8qu, 29}, {gm_sdb0r861se9vc, 5}, {gm_slipvb5272ocn, 3}};
const gm_tmpl_piece gm_tpl8pjr7njsa2l2_p[] = {{gm_s7t6piod5m229, 71}, {gm_s5te1cco2c256, 12}, {gm_sjtvahbmcg250, 6}};
const gm_tmpl_piece gm_tpl94ei7rae9si2_p[] = {{gm_sb1nc8gh4as5h, 14}, {gm_s585om8jb9mop, 24}};
const gm_tmpl_piece gm_tpl9cnobsjbh0r2_p[] = {{gm_s3p0rbs9hc3lg, 1}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl9e18q8to9md2_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_sjfdnh735o7f8, 4}, {gm_sk9at358cmauo, 26}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpl9uslg4i3oo2s_p[] = {{gm_s8ps5ka0vnf6d, 41}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl9v7lb7n4a602_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s7hkl5mqa15gm, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplaahjt316h1v3_p[] = {{gm_s9oo6ammv0sch, 16}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplae28pp9b49u1_p[] = {{gm_sjgrq0dv175qo, 29}, {gm_sjnkguo0atpm5, 2}};
const gm_tmpl_piece gm_tplaka4u9f9dfvk_p[] = {{gm_sla366gd7nphd, 57}, {gm_s9p37ubghllhn, 63}};
const gm_tmpl_piece gm_tplaoelja80vfud_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_svnpflkpvd513, 4}, {gm_sigup1gvr7a13, 4}, {gm_skpk7m7mpsr06, 5}, {gm_se64as7gfqfsc, 35}, {gm_scq06n33arhgv, 4}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplb2ihdc8dbskd_p[] = {{gm_s5d58k7uql7sf, 71}, {gm_sp7cdd0n91vli, 7}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplb899rpghqa93_p[] = {{gm_sdes3rh8ctb7v, 20}, {gm_so514oj5nbhcu, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbds9vab28sq8_p[] = {{gm_s7cgs2v5oap5i, 10}, {gm_ska15gu934h1b, 16}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplblrluopde8aq_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_somhu4vltiil1, 3}, {gm_shi7nidbc64qf, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplbuqsocd18odl_p[] = {{gm_s2umangg4hn1g, 14}, {gm_s782upvbe60fj, 41}};
const gm_tmpl_piece gm_tplc1tlvqjnir84_p[] = {{gm_s174sqhpcliev, 42}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplc8t6jcht87o4_p[] = {{gm_s1a1820qk5dro, 22}, {gm_sg5gdnrith2i6, 2}, {gm_spiov306ab2eh, 9}};
const gm_tmpl_piece gm_tplcbc0rm8gc6d9_p[] = {{gm_sr56mr8nmdqbt, 4}, {gm_ssqnq2c6rlomr, 59}};
const gm_tmpl_piece gm_tplcpp8u5i709mj_p[] = {{gm_s00odc15r3q8f, 15}, {gm_s2p0dacnmvuhi, 6}, {gm_s41bap0m04tt9, 11}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplcqfaq9vjn7hh_p[] = {{gm_sqkcsn1qihjbl, 40}, {gm_s6mvc5jp4o5mi, 29}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tpldrfjfgoqe179_p[] = {{gm_s495moo6tjeh0, 19}, {gm_slogre7vmagad, 34}};
const gm_tmpl_piece gm_tplduutdqd8m5r5_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s4oloc6hggc50, 91}};
const gm_tmpl_piece gm_tples1m1m9iv6b0_p[] = {{gm_soa9mnl4ahjud, 7}, {gm_s3p0rbs9hc3lg, 1}, {gm_smooaouqmm8dj, 1}, {gm_sdo9t6m49dsco, 4}, {gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}, {gm_si6sr5gqkcui7, 5}};
const gm_tmpl_piece gm_tpleth0e0pd50mr_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tplf29dvd2t05l7_p[] = {{gm_s0e7fc6bi49jj, 83}, {gm_s4usqf8odue0l, 15}};
const gm_tmpl_piece gm_tplf579fe8ol0qp_p[] = {{gm_s7vj61tk4g1rp, 13}, {gm_srcs6slmq8ak7, 14}, {gm_s8sv99c8q8gbc, 70}, {gm_srg9h7ti0cg3a, 24}};
const gm_tmpl_piece gm_tplf6hbp7abojsd_p[] = {{gm_s4oil3epcv041, 2}, {gm_s8qkarceaerkr, 21}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplfc7pk3lpk6ih_p[] = {{gm_skk0hh6be703h, 19}, {gm_smlifs2umbvsq, 7}, {gm_s8c8rk8g529qc, 31}};
const gm_tmpl_piece gm_tplfdsuiujvavc8_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3emon0a31046, 80}, {gm_slgmqgkioa4u6, 2}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplfn2gtiov604m_p[] = {{gm_som0q53jqvjh3, 4}, {gm_smooaouqmm8dj, 1}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplfpi7koctqa7b_p[] = {{gm_stbt78k7uqc0m, 23}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tplfsrd1mgov7nd_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sha303gigke52, 9}, {gm_ss8v6rf5v54r7, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplg2qlrjk1sunc_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sovv48653dnju, 39}};
const gm_tmpl_piece gm_tplg91jq41nbbkt_p[] = {{gm_spmv5l6cklh5d, 17}, {gm_snvncjka7ph6m, 6}, {gm_sdo8qcbf74mp0, 6}};
const gm_tmpl_piece gm_tplhatoh83mi4is_p[] = {{gm_sta33ql7gg6dk, 45}, {gm_skvko85ql2e6c, 61}};
const gm_tmpl_piece gm_tplhiqpct20jd67_p[] = {{gm_sb54ui2amic32, 1}, {gm_sb54ui2amic32, 1}};
const gm_tmpl_piece gm_tpli8blk453jgvg_p[] = {{gm_seohfka1b0c2g, 46}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpli9mr2dqh2vqo_p[] = {{gm_spffvcegd6os6, 5}, {gm_shesnhdok5fgk, 54}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplibfhnj0illo7_p[] = {{gm_sto6ssj6r66e3, 29}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplicmhpq9e6sbc_p[] = {{gm_so9fi6r28770a, 2}, {gm_s1asl1e1tvb0k, 1}, {gm_sgrkf3bk77nul, 16}};
const gm_tmpl_piece gm_tplidb7upjrao3q_p[] = {{gm_s6e8s18mgu3dj, 18}, {gm_sdi58fds59v3t, 29}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplidl0tsmrpak6_p[] = {{gm_suio2i7004ufh, 7}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tplilne6f8eq90i_p[] = {{gm_sdpf7uf4ias00, 23}, {gm_s3m769if3iik9, 31}};
const gm_tmpl_piece gm_tpliq8p2spcvq06_p[] = {{gm_spp1c7975jken, 4}, {gm_sfll40jgr4opl, 3}, {gm_sivm2ee5886a0, 7}};
const gm_tmpl_piece gm_tplj6imuu9dopvn_p[] = {{gm_sc7nhpcejp1mj, 20}, {gm_selnb2co583fc, 5}, {gm_st52k2850n5r5, 4}, {gm_sigup1gvr7a13, 4}, {gm_sgfqei77bsia8, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpljkecvj49gp71_p[] = {{gm_supf808555d3d, 12}, {gm_s39mljh669qgl, 1}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpljnlsd7076tqd_p[] = {{gm_s2j5j1obh5p7l, 5}, {gm_snukl6jqep6jf, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljqlencphm8mb_p[] = {{gm_smu09h1llkt2t, 24}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplk34ojqiaho84_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplkk98947i5b3i_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_srefpimq1sas7, 3}, {gm_s9a0n41a8i82u, 3}};
const gm_tmpl_piece gm_tpll598l7v772rm_p[] = {{gm_stmsadvf54k73, 2}, {gm_sn8rsfehl79d6, 51}, {gm_s60bni5maq4df, 11}, {gm_sr244s00qj01d, 2}};
const gm_tmpl_piece gm_tpllg6ik7v6st8g_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_shqo0ddctipkm, 127}};
const gm_tmpl_piece gm_tplli6rlvq5vnvb_p[] = {{gm_soa9mnl4ahjud, 7}, {gm_sgmhc3klfmn46, 4}, {gm_smooaouqmm8dj, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpllihoeldkkkhv_p[] = {{gm_scmcg8350emvu, 18}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplljgqo309tg8i_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_svkdb6kaja59r, 6}, {gm_so514oj5nbhcu, 1}, {gm_s8dbdqj1sqibj, 2}};
const gm_tmpl_piece gm_tpllktp07diubcq_p[] = {{gm_spv9savsu9h0b, 3}, {gm_s039kgqbmm0mv, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplm0hmbm6de8ke_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sg1pc6fb3gsqc, 25}, {gm_sdkht7hv4j4q6, 31}};
const gm_tmpl_piece gm_tplm3s512rbjb67_p[] = {{gm_sacgk36da7umf, 73}};
const gm_tmpl_piece gm_tplmf8455dp92a3_p[] = {{gm_seak3hcpfjfp2, 69}, {gm_sh9sks72142ms, 16}};
const gm_tmpl_piece gm_tplmpc7ghuokash_p[] = {{gm_sg5gdnrith2i6, 2}, {gm_sao4mumvadoct, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplmurfi7rvdamc_p[] = {{gm_som0q53jqvjh3, 4}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpln2bfb96sbsnj_p[] = {{gm_smooaouqmm8dj, 1}, {gm_sgur19lpnttci, 6}};
const gm_tmpl_piece gm_tpln2i759e19cgt_p[] = {{gm_s5l2i6ke0df90, 20}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpln3oiikkmeckc_p[] = {{gm_sh40na9qbga3l, 1}, {gm_sg5gdnrith2i6, 2}, {gm_sjcm18p35o9rq, 3}, {gm_s2cuflhqkkuaq, 1}};
const gm_tmpl_piece gm_tplncscrjg4euhr_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sl3q52ep6aa53, 1}, {gm_sahim4484f9l7, 2}};
const gm_tmpl_piece gm_tplneoolql7n1n7_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s4ft5s33591qg, 6}, {gm_stc3e0j0moc2h, 4}, {gm_sb398tg9q30m5, 5}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplnhago9qukj35_p[] = {{gm_s79m5echv69dr, 13}, {gm_shnkfdgrsoopu, 3}, {gm_sheqb7b5r1kps, 27}, {gm_s35ivqmhul4pa, 8}, {gm_s3dmlbstkrcdn, 4}};
const gm_tmpl_piece gm_tplnt454lmhb7iv_p[] = {{gm_shpjiqltl04un, 32}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplntk567ck43t8_p[] = {{gm_sm55k23067j17, 15}, {gm_sr2qa646easkn, 55}};
const gm_tmpl_piece gm_tploc41q7b5gurn_p[] = {{gm_som0q53jqvjh3, 4}, {gm_slhllpfip1vpg, 2}, {gm_s8m45dpj5ugr4, 5}, {gm_sqtouugmg03b1, 4}};
const gm_tmpl_piece gm_tplp7faum694g3u_p[] = {{gm_s1bpuqd44lur7, 6}, {gm_sjcm18p35o9rq, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplpdnopu1p8235_p[] = {{gm_sb2nfo787ropg, 5}, {gm_sq68mfjf87n5h, 15}, {gm_sbvet41ukod2k, 15}, {gm_sqslcbfraugjg, 7}, {gm_sfg1v6bqcbbav, 9}};
const gm_tmpl_piece gm_tplpe5hifub5ms7_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_soqhrfmr1feii, 6}, {gm_s93ft79mfnlvp, 9}, {gm_s1tfd03l0gv6e, 13}};
const gm_tmpl_piece gm_tplphhek0ftk4l3_p[] = {{gm_sabg8jacekhg6, 95}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplpilpt4lu4sgv_p[] = {{gm_s75snq6p722c8, 18}, {gm_sgqm14lko9hkq, 74}, {gm_svo5cmtmvr0t5, 10}};
const gm_tmpl_piece gm_tplqde06emotdbi_p[] = {{gm_sjojf6rrbl49u, 5}, {gm_sacu50km66bn7, 3}};
const gm_tmpl_piece gm_tplqf2cda88og0i_p[] = {{gm_sdjk9c005ec9t, 12}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplr9kq0pku58q3_p[] = {{gm_s03c24qg7i06q, 12}, {gm_s78m6s8sukfpa, 12}, {gm_sp7cdd0n91vli, 7}, {gm_sgcku4bq4407l, 18}};
const gm_tmpl_piece gm_tplr9mrmvfj4528_p[] = {{gm_sfq3o7cad07rv, 13}, {gm_s84smn81idetm, 10}};
const gm_tmpl_piece gm_tplsh3mbm625h0g_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s7c2mvkr8kl49, 34}, {gm_s0r9vb1qh90ue, 115}};
const gm_tmpl_piece gm_tplsiiifs0eedvi_p[] = {{gm_scotq6054g01h, 5}, {gm_soekcc5voj24d, 17}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplte5m1p6h74ia_p[] = {{gm_stbhepq9jpndg, 17}, {gm_sg5gdnrith2i6, 2}, {gm_sqtdrs7a8a9fj, 4}, {gm_sjdmecn43mg7g, 4}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tpltng0q64u6p80_p[] = {{gm_slq8b0dsnkd8e, 13}, {gm_snjonc4tmu56e, 20}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplu58b6rd4mq28_p[] = {{gm_smooaouqmm8dj, 1}, {gm_svhavo13qha5k, 3}, {gm_ssbpo4qatmvlq, 6}, {gm_s1asl1e1tvb0k, 1}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplu7gkm8brh8s9_p[] = {{gm_srni26bloa03c, 11}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpluc8r0n3peqad_p[] = {{gm_sdbih7ptecvdq, 38}, {gm_sg5gdnrith2i6, 2}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tplue01enectvb0_p[] = {{gm_senhrlorjabcl, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplv1cj36rb6m0h_p[] = {{gm_s4t89div5i959, 79}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplv8s8fgl2lggu_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_ssd7h3tuipgq5, 54}};
const gm_tmpl_piece gm_tplv8tr74mkc11s_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smeedfgq03cpi, 2}};
const gm_tmpl_piece gm_tplvc30qsg5hfc6_p[] = {{gm_sfhbo1m6f9ql4, 34}, {gm_sg92g0je3abps, 13}};
const gm_tmpl_piece gm_tplvqa6aqf5q6ij_p[] = {{gm_s43sk7g92lovh, 12}, {gm_sfm9elkq6bn2e, 1}};
const gm_type gm_ty9oqmmiu8qc = {.size = 2, .align = 2, .kind = GM_K_INT, .bits = 16, .is_signed = false};
const gm_type gm_ty9oqmmiu8qc;
const gm_variant gm_tylv5i3f25jk_v[] = {{"Neg", 0, NULL}, {"BitNot", 1, NULL}, {"Not", 2, NULL}};
const uint32_t gm_tpl0e9lsd9cbqaf_i[] = {0u, 1u};
const uint32_t gm_tpl0epjr4745p10_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tpl0i3m534oiqrt_i[] = {0u, 1u};
const uint32_t gm_tpl0oli8trq10sp_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl0rhldcdavmcg_i[] = {0u, 1u};
const uint32_t gm_tpl0rlavm9oqi24_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl0s5pedus6lo1_i[] = {0u, 1u};
const uint32_t gm_tpl1o8uodh0pvjc_i[] = {0u, 1u};
const uint32_t gm_tpl1q6o13b940dg_i[] = {0u};
const uint32_t gm_tpl1trglbf33oss_i[] = {0u};
const uint32_t gm_tpl1u8koiam5nmo_i[] = {0u};
const uint32_t gm_tpl2arnv1ofugei_i[] = {0u};
const uint32_t gm_tpl2fb8qlpeqlet_i[] = {0u, 1u};
const uint32_t gm_tpl2jsq89buriv9_i[] = {0u};
const uint32_t gm_tpl3tcah2c39gjk_i[] = {0u};
const uint32_t gm_tpl3vt9nasckl6p_i[] = {0u, 1u};
const uint32_t gm_tpl4agmckd5aebn_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpl4egrmgrt7crq_i[] = {0u, 1u};
const uint32_t gm_tpl4isjs1bg9fhg_i[] = {0u};
const uint32_t gm_tpl54tnh29jjfju_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl56mvlv70ecs8_i[] = {0u};
const uint32_t gm_tpl5ib07ttm8l1f_i[] = {0u};
const uint32_t gm_tpl5ldtdub2029b_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl5prdhjdrg194_i[] = {0u, 1u};
const uint32_t gm_tpl5r25bpo8hobt_i[] = {0u, 1u};
const uint32_t gm_tpl5s6q12qjusi2_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl64ltc7suc5qg_i[] = {0u, 1u};
const uint32_t gm_tpl6f612gert49l_i[] = {0u};
const uint32_t gm_tpl6itong91gv3f_i[] = {0u, 1u};
const uint32_t gm_tpl6lgf07g31gim_i[] = {0u, 1u};
const uint32_t gm_tpl6m9kug8eghlg_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl6rgl0akrj87c_i[] = {0u};
const uint32_t gm_tpl6tnfk0d9dl8e_i[] = {0u};
const uint32_t gm_tpl78lk9ugsmc0b_i[] = {0u};
const uint32_t gm_tpl7ilj5n9objtq_i[] = {0u};
const uint32_t gm_tpl7kdhh1egc9gc_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl7meurf74nbc1_i[] = {0u};
const uint32_t gm_tpl7oj2vfshts60_i[] = {0u};
const uint32_t gm_tpl7pm1mtuteh6j_i[] = {0u};
const uint32_t gm_tpl82jcbmk7trf0_i[] = {0u};
const uint32_t gm_tpl8ssnfo686ogd_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl90il9jd672g8_i[] = {0u};
const uint32_t gm_tpl9bgt4fcokuq6_i[] = {0u};
const uint32_t gm_tpla1fscog446dv_i[] = {0u};
const uint32_t gm_tpla1i8rr6vfju7_i[] = {0u};
const uint32_t gm_tplaahjt316h1v3_i[] = {0u};
const uint32_t gm_tplb899rpghqa93_i[] = {0u, 1u};
const uint32_t gm_tplbh7305mc9stu_i[] = {0u, 1u};
const uint32_t gm_tplc65rc46hqohp_i[] = {0u};
const uint32_t gm_tplcb1495nujsb7_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tplcjeg5mjcrb8d_i[] = {0u};
const uint32_t gm_tplckqdtjm5kt6s_i[] = {0u};
const uint32_t gm_tpld2oe6ri57dvm_i[] = {0u};
const uint32_t gm_tpld5inhq0v5s9r_i[] = {0u, 1u};
const uint32_t gm_tpldg1m204qb08c_i[] = {0u, 1u};
const uint32_t gm_tpldqrk6ll2jb23_i[] = {0u};
const uint32_t gm_tpldsg332pn89g6_i[] = {0u};
const uint32_t gm_tpldtecn6n5hb86_i[] = {0u, 1u};
const uint32_t gm_tplearne4k3u61l_i[] = {0u, 1u};
const uint32_t gm_tplee1qkrn1cq16_i[] = {0u, 1u};
const uint32_t gm_tplehc5f52ftol1_i[] = {0u, 1u};
const uint32_t gm_tplei9v853i04sp_i[] = {0u, 1u};
const uint32_t gm_tpleiji4s5drk3o_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplej21mtlj140h_i[] = {0u, 1u};
const uint32_t gm_tplg4866gcgr837_i[] = {0u};
const uint32_t gm_tplg6m9d2l6np6r_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u};
const uint32_t gm_tplggnuionimjk9_i[] = {0u, 1u};
const uint32_t gm_tplgr5ke8m2gifs_i[] = {0u, 1u, 2u};
const uint32_t gm_tplgv981r1ornoo_i[] = {0u};
const uint32_t gm_tplgvu725182gad_i[] = {0u, 1u, 2u};
const uint32_t gm_tplh13ohn48i2rp_i[] = {0u, 1u, 2u};
const uint32_t gm_tplh1blptpemhkl_i[] = {0u};
const uint32_t gm_tplh78gsuiavvas_i[] = {0u};
const uint32_t gm_tplh99fh88dm5hg_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplhdrbi5vdvbe6_i[] = {0u, 1u, 2u};
const uint32_t gm_tplhr6emralh8q6_i[] = {0u};
const uint32_t gm_tpli7hldrrhg7sr_i[] = {0u};
const uint32_t gm_tpli8blk453jgvg_i[] = {0u};
const uint32_t gm_tpliqi7pna59a9o_i[] = {0u};
const uint32_t gm_tplit8jkrg5bt3p_i[] = {0u};
const uint32_t gm_tplj3bqjm2hv786_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tpljm6mn1j3nrs6_i[] = {0u, 1u};
const uint32_t gm_tpljp2husef3b2l_i[] = {0u};
const uint32_t gm_tpljq1be78i0ptp_i[] = {0u};
const uint32_t gm_tpljqhtbatb6393_i[] = {0u, 1u};
const uint32_t gm_tpljrnhpq6u2o61_i[] = {0u, 1u};
const uint32_t gm_tpljubfenqh4454_i[] = {0u};
const uint32_t gm_tplk1botso018is_i[] = {0u};
const uint32_t gm_tplk66j4h09rih6_i[] = {0u};
const uint32_t gm_tplk7f3hoqrengc_i[] = {0u};
const uint32_t gm_tpllcp8fo2sqc1r_i[] = {0u, 1u};
const uint32_t gm_tpllhk8pmjfso1j_i[] = {0u, 1u, 2u};
const uint32_t gm_tpllir4kiseuk2b_i[] = {0u, 1u, 2u};
const uint32_t gm_tplllolcurrktr6_i[] = {0u};
const uint32_t gm_tpllqboe50ngs7g_i[] = {0u};
const uint32_t gm_tplm3r2aiholmt8_i[] = {0u, 1u};
const uint32_t gm_tplmkgblgbo7imb_i[] = {0u};
const uint32_t gm_tpln2j7s58m8uan_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpln7ptjfs3pum5_i[] = {0u};
const uint32_t gm_tplncqge1lihp58_i[] = {0u, 1u};
const uint32_t gm_tplng9oodjda6bg_i[] = {0u, 1u, 2u};
const uint32_t gm_tplngsd5kcuu6fv_i[] = {0u};
const uint32_t gm_tplnv6l3ecgreid_i[] = {0u, 1u};
const uint32_t gm_tplo12k9ajl5nes_i[] = {0u, 1u};
const uint32_t gm_tplotas2madniqp_i[] = {0u};
const uint32_t gm_tplp5vf6lb9j092_i[] = {0u, 1u};
const uint32_t gm_tplp8bm1idobgcj_i[] = {0u};
const uint32_t gm_tplphhek0ftk4l3_i[] = {0u};
const uint32_t gm_tplpntcuu1r3a58_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tplpog54do9oh2a_i[] = {0u, 1u};
const uint32_t gm_tplpvmvg9ce66cu_i[] = {0u};
const uint32_t gm_tplq12pt4e53uj3_i[] = {0u, 1u};
const uint32_t gm_tplq73iq4gr17op_i[] = {0u};
const uint32_t gm_tplq85e99v067d0_i[] = {0u};
const uint32_t gm_tplq8t63lu2docj_i[] = {0u};
const uint32_t gm_tplqipe054or34v_i[] = {0u};
const uint32_t gm_tplqp3jlt332oq5_i[] = {0u};
const uint32_t gm_tplr2tuff1mvdst_i[] = {0u};
const uint32_t gm_tplr7712ujh33fl_i[] = {0u, 1u};
const uint32_t gm_tplrevi9h2gqsrg_i[] = {0u};
const uint32_t gm_tplrfab517u4o97_i[] = {0u};
const uint32_t gm_tplrh70572i8ko0_i[] = {0u};
const uint32_t gm_tpls6f1h1hgtqgb_i[] = {0u};
const uint32_t gm_tpls8vhh9grl4kc_i[] = {0u, 1u};
const uint32_t gm_tpls92cg1g1s0vs_i[] = {0u, 1u, 2u, 3u, 4u, 5u};
const uint32_t gm_tplsjkkoakprsj8_i[] = {0u};
const uint32_t gm_tplsk8in0nloalf_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplsl0pki4ptj5n_i[] = {0u, 1u, 2u};
const uint32_t gm_tplsprcf029gsqc_i[] = {0u, 1u};
const uint32_t gm_tplss5b4q9est2j_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u};
const uint32_t gm_tplsvom444tkjq2_i[] = {0u, 1u};
const uint32_t gm_tplt0qsjg06adbb_i[] = {0u, 1u};
const uint32_t gm_tplt392n8hqfhn9_i[] = {0u};
const uint32_t gm_tplt524tdio8698_i[] = {0u};
const uint32_t gm_tplt56hco5v1mvf_i[] = {0u};
const uint32_t gm_tplt5ks894658kl_i[] = {0u};
const uint32_t gm_tplt71r3qrvms75_i[] = {0u, 1u};
const uint32_t gm_tplt8hcvvk31bg7_i[] = {0u};
const uint32_t gm_tplt9o3qfo5dqct_i[] = {0u};
const uint32_t gm_tpltdh9l4qjtpek_i[] = {0u};
const uint32_t gm_tpltnu092iqmfdd_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u};
const uint32_t gm_tplto3kksb9sot8_i[] = {0u};
const uint32_t gm_tplttoavo0o7ugf_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplucd2r10hh63v_i[] = {0u, 1u};
const uint32_t gm_tpluldhqdblqoav_i[] = {0u};
const uint32_t gm_tplv1i7e9gejv6a_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplvajlmotjd2qr_i[] = {0u, 1u};
const uint32_t gm_tplvc9hnrt45n6d_i[] = {0u, 1u};
const uint32_t gm_tplver5rcnpckae_i[] = {0u};
const uint32_t gm_tplvj9n0kinsqlj_i[] = {0u};
const uint32_t gm_tplvm3qupt9dved_i[] = {0u};
const uint32_t gm_tplvps26ts7s25j_i[] = {0u};
const uint32_t gm_tplvqa6aqf5q6ij_i[] = {0u};
const uint8_t gm_c04b63k7q71[12] __attribute__((aligned(1))) = {103,109,95,115,117,115,112,95,108,105,110,107};
const uint8_t gm_c0595i964hp[17] __attribute__((aligned(1))) = {103,109,95,115,116,97,99,107,95,111,118,101,114,102,108,111,119};
const uint8_t gm_c08nj74isec[14] __attribute__((aligned(1))) = {71,73,84,95,73,78,68,69,88,95,70,73,76,69};
const uint8_t gm_c1acjk88bp8[46] __attribute__((aligned(1))) = {97,110,32,105,109,112,111,114,116,32,116,104,97,116,32,110,111,116,104,105,110,103,32,105,110,32,105,116,115,32,109,111,100,117,108,101,32,114,101,102,101,114,115,32,116,111};
const uint8_t gm_c1m49utf476[4] __attribute__((aligned(1))) = {99,97,115,101};
const uint8_t gm_c203v2nnpm7[11] __attribute__((aligned(1))) = {103,109,95,110,101,116,95,105,110,105,116};
const uint8_t gm_c2pgnmr38k4[4] __attribute__((aligned(1))) = {115,111,114,116};
const uint8_t gm_c38t245tvct[4] __attribute__((aligned(1))) = {116,101,115,116};
const uint8_t gm_c3b66huh167[150] __attribute__((aligned(1))) = {97,100,100,32,100,101,98,117,103,32,105,110,102,111,114,109,97,116,105,111,110,32,116,104,97,116,32,109,97,112,115,32,116,104,101,32,101,120,101,99,117,116,97,98,108,101,32,98,97,99,107,32,116,111,32,116,104,101,10,71,97,109,109,97,32,115,111,117,114,99,101,32,40,98,117,105,108,100,32,97,108,115,111,32,119,114,105,116,101,115,32,116,104,101,32,108,108,100,98,32,102,111,114,109,97,116,116,101,114,115,44,32,103,97,109,109,97,95,108,108,100,98,46,112,121,44,10,110,101,120,116,32,116,111,32,116,104,101,32,101,120,101,99,117,116,97,98,108,101,41};
const uint8_t gm_c4hja4a9c3g[23] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,114,101,102,114,101,115,104,95,111,117,116,95,112,116,114};
const uint8_t gm_c5243drugg1[21] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,118,97,108,95,115,116,111,114,101,95,112,116,114};
const uint8_t gm_c570bgj31s2[2] __attribute__((aligned(1))) = {45,111};
const uint8_t gm_c62ff0gck18[13] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,101,110,116,114,121};
const uint8_t gm_c62sev3r509[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c7167246mac[5] __attribute__((aligned(1))) = {67,104,105,108,100};
const uint8_t gm_c76quc0kh65[9] __attribute__((aligned(1))) = {70,117,110,99,116,105,111,110,115};
const uint8_t gm_c7k2o7e3uv7[3] __attribute__((aligned(1))) = {105,110,116};
const uint8_t gm_c7vtf6vlv0a[14] __attribute__((aligned(1))) = {103,109,95,115,118,105,101,119,95,115,108,105,99,101};
const uint8_t gm_c8anr3qu9ks[42] __attribute__((aligned(1))) = {97,115,121,110,99,32,99,111,114,111,117,116,105,110,101,32,102,105,98,101,114,32,99,111,110,116,105,110,117,97,116,105,111,110,32,115,117,115,112,101,110,100};
const uint8_t gm_c8lries3c2a[1442] __attribute__((aligned(1))) = {112,97,99,107,97,103,101,32,99,111,109,109,97,110,100,115,58,10,32,32,110,101,119,32,32,32,32,32,99,114,101,97,116,101,32,97,32,112,97,99,107,97,103,101,32,105,110,32,97,32,110,101,119,32,100,105,114,101,99,116,111,114,121,58,32,103,97,109,109,97,32,110,101,119,32,60,100,105,114,62,32,91,45,45,110,97,109,101,61,60,110,97,109,101,62,93,32,91,45,45,118,99,115,61,110,111,110,101,93,10,32,32,105,110,105,116,32,32,32,32,99,114,101,97,116,101,32,97,32,112,97,99,107,97,103,101,32,105,110,32,97,110,32,101,120,105,115,116,105,110,103,32,100,105,114,101,99,116,111,114,121,58,32,103,97,109,109,97,32,105,110,105,116,32,91,100,105,114,93,32,91,45,45,110,97,109,101,61,60,110,97,109,101,62,93,32,91,45,45,118,99,115,61,110,111,110,101,93,10,32,32,102,101,116,99,104,32,32,32,114,101,115,111,108,118,101,32,97,110,100,32,100,111,119,110,108,111,97,100,32,116,104,101,32,103,105,116,32,97,110,100,32,97,114,99,104,105,118,101,32,100,101,112,101,110,100,101,110,99,105,101,115,44,32,97,110,100,32,119,114,105,116,101,32,103,97,109,109,97,46,108,111,99,107,58,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,102,101,116,99,104,32,91,45,45,100,105,114,32,60,100,105,114,62,93,32,91,45,45,111,102,102,108,105,110,101,93,32,91,45,45,108,111,99,107,101,100,93,10,32,32,117,112,100,97,116,101,32,32,109,111,118,101,32,103,105,116,32,100,101,112,101,110,100,101,110,99,105,101,115,32,116,111,32,116,104,101,32,110,101,119,101,115,116,32,114,101,118,105,115,105,111,110,115,32,116,104,101,105,114,32,114,101,113,117,105,114,101,109,101,110,116,115,32,97,108,108,111,119,58,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,117,112,100,97,116,101,32,91,110,97,109,101,46,46,46,93,32,91,45,45,100,105,114,32,60,100,105,114,62,93,10,32,32,97,100,100,32,32,32,32,32,97,100,100,32,97,32,100,101,112,101,110,100,101,110,99,121,32,116,111,32,103,97,109,109,97,46,116,111,109,108,32,97,110,100,32,102,101,116,99,104,32,105,116,58,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,97,100,100,32,60,110,97,109,101,62,32,45,45,112,97,116,104,32,60,100,105,114,62,32,91,45,45,100,105,114,32,60,100,105,114,62,93,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,97,100,100,32,60,110,97,109,101,62,32,45,45,103,105,116,32,60,117,114,108,62,32,91,45,45,116,97,103,32,60,116,97,103,62,32,124,32,45,45,98,114,97,110,99,104,32,60,98,114,97,110,99,104,62,32,124,32,45,45,114,101,118,32,60,114,101,118,62,32,124,32,45,45,118,101,114,115,105,111,110,32,60,114,101,113,62,93,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,91,45,45,115,117,98,100,105,114,32,60,112,97,116,104,62,93,32,91,45,45,100,105,114,32,60,100,105,114,62,93,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,97,100,100,32,60,110,97,109,101,62,32,45,45,117,114,108,32,60,117,114,108,46,116,97,114,46,103,122,62,32,91,45,45,115,104,97,50,53,54,32,60,104,101,120,62,93,32,91,45,45,115,117,98,100,105,114,32,60,112,97,116,104,62,93,32,91,45,45,100,105,114,32,60,100,105,114,62,93,10,32,32,114,101,109,111,118,101,32,32,114,101,109,111,118,101,32,97,32,100,101,112,101,110,100,101,110,99,121,58,32,103,97,109,109,97,32,114,101,109,111,118,101,32,60,110,97,109,101,62,32,91,45,45,100,105,114,32,60,100,105,114,62,93,10,32,32,99,97,99,104,101,32,32,32,116,104,101,32,99,97,99,104,101,32,111,102,32,102,101,116,99,104,101,100,32,112,97,99,107,97,103,101,115,32,97,110,100,32,110,97,116,105,118,101,32,98,117,105,108,100,115,58,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,99,97,99,104,101,32,100,105,114,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,112,114,105,110,116,32,116,104,101,32,99,97,99,104,101,32,100,105,114,101,99,116,111,114,121,10,32,32,32,32,32,32,32,32,32,32,103,97,109,109,97,32,99,97,99,104,101,32,99,108,101,97,110,32,91,45,45,111,108,100,101,114,45,116,104,97,110,61,60,100,97,121,115,62,93,32,91,45,45,97,108,108,93,32,91,45,45,100,114,121,45,114,117,110,93,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,114,101,109,111,118,101,32,112,97,99,107,97,103,101,32,99,104,101,99,107,111,117,116,115,32,97,110,100,32,98,117,105,108,100,115,32,117,110,117,115,101,100,32,102,111,114,32,60,100,97,121,115,62,32,40,100,101,102,97,117,108,116,32,51,48,41,44,10,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,97,110,100,32,109,105,114,114,111,114,115,32,110,111,32,99,104,101,99,107,111,117,116,32,110,101,101,100,115,59,32,45,45,97,108,108,32,114,101,109,111,118,101,115,32,101,118,101,114,121,116,104,105,110,103,10,10,98,117,105,108,100,32,115,101,116,116,105,110,103,115,32,40,96,91,98,117,105,108,100,93,96,44,32,96,91,112,114,111,102,105,108,101,46,60,110,97,109,101,62,93,96,41,32,97,114,101,32,100,101,115,99,114,105,98,101,100,32,105,110,32,100,111,99,115,47,103,117,105,100,101,47,49,53,45,112,97,99,107,97,103,101,115,46,109,100,59,10,96,45,45,112,114,111,102,105,108,101,61,60,110,97,109,101,62,96,32,115,101,108,101,99,116,115,32,97,32,112,114,111,102,105,108,101,32,105,110,32,99,104,101,99,107,44,32,114,117,110,44,32,98,117,105,108,100,44,32,116,101,115,116,32,97,110,100,32,98,101,110,99,104,46,10};
const uint8_t gm_c8n2snqh7oa[7] __attribute__((aligned(1))) = {45,102,119,114,97,112,118};
const uint8_t gm_c8q3ufmgi1g[9] __attribute__((aligned(1))) = {86,97,114,105,97,98,108,101,115};
const uint8_t gm_c90nlp6169j[1] __attribute__((aligned(1))) = {58};
const uint8_t gm_c9f4lq4t7vf[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,113,104,101,97,100};
const uint8_t gm_c9jbdg1m7o3[12] __attribute__((aligned(1))) = {103,109,95,97,116,97,103,95,102,105,110,100};
const uint8_t gm_c9smt58mcql[5] __attribute__((aligned(1))) = {98,114,101,97,107};
const uint8_t gm_ca00lbkq8a6[39] __attribute__((aligned(1))) = {115,116,111,112,32,97,102,116,101,114,32,119,114,105,116,105,110,103,32,116,104,101,32,67,32,102,105,108,101,32,40,60,101,120,101,62,46,99,41};
const uint8_t gm_ca9bcg6961o[16] __attribute__((aligned(16))) = {34,34,34,34,34,34,34,34,34,34,34,34,34,34,34,34};
const uint8_t gm_ccqi2tpeuqn[112] __attribute__((aligned(1))) = {97,32,108,111,99,97,108,32,104,111,108,100,105,110,103,32,97,32,99,111,112,121,32,111,102,32,97,32,108,105,115,116,44,32,109,97,112,32,111,114,32,111,116,104,101,114,32,118,97,108,117,101,32,119,105,116,104,32,97,32,114,101,115,105,122,97,98,108,101,32,98,117,102,102,101,114,44,32,99,104,97,110,103,101,100,32,97,115,32,105,102,32,105,116,32,119,101,114,101,32,116,104,101,32,111,114,105,103,105,110,97,108};
const uint8_t gm_ccvd6nn89vj[7] __attribute__((aligned(1))) = {45,45,114,117,108,101,115};
const uint8_t gm_cesm14gq4bu[7] __attribute__((aligned(1))) = {97,108,105,103,110,111,102};
const uint8_t gm_cfg7rnpfaii[7] __attribute__((aligned(1))) = {103,109,95,115,101,103,118};
const uint8_t gm_cfhcj0skuhf[18] __attribute__((aligned(1))) = {115,116,97,98,108,101,95,115,111,114,116,95,98,121,95,107,101,121};
const uint8_t gm_cfj2cvp0vvo[14] __attribute__((aligned(1))) = {45,102,116,114,101,101,45,98,105,116,45,99,99,112};
const uint8_t gm_cg2gm9ndqso[4] __attribute__((aligned(1))) = {102,105,108,108};
const uint8_t gm_cga37fdnf9v[11] __attribute__((aligned(1))) = {115,111,114,116,95,98,121,95,107,101,121};
const uint8_t gm_ch037afqg9e[8] __attribute__((aligned(1))) = {114,101,103,105,115,116,101,114};
const uint8_t gm_ci4saedfvm6[18] __attribute__((aligned(1))) = {117,110,110,101,99,101,115,115,97,114,121,45,112,97,114,101,110,115};
const uint8_t gm_ciu2pmjaram[7] __attribute__((aligned(1))) = {103,109,95,115,105,110,107};
const uint8_t gm_ck97hpn5qta[19] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,118,97,108,95,108,111,97,100,95,115,98};
const uint8_t gm_cl1rbn7o2ep[10] __attribute__((aligned(1))) = {103,109,95,114,101,112,97,114,115,101};
const uint8_t gm_cmjsegg6pvp[67] __attribute__((aligned(1))) = {96,114,101,116,117,114,110,32,118,96,32,97,116,32,116,104,101,32,101,110,100,32,111,102,32,97,32,102,117,110,99,116,105,111,110,44,32,119,104,105,99,104,32,101,110,100,115,32,119,105,116,104,32,96,118,96,32,119,105,116,104,111,117,116,32,105,116};
const uint8_t gm_cmp4l3kc1ap[7] __attribute__((aligned(1))) = {103,109,95,112,114,111,99};
const uint8_t gm_cnevnu05ibr[8] __attribute__((aligned(1))) = {103,109,95,108,100,95,118,95};
const uint8_t gm_cpaem8dtcoi[10] __attribute__((aligned(1))) = {115,105,103,110,101,100,32,105,110,116};
const uint8_t gm_cpbkdu2a6cv[13] __attribute__((aligned(1))) = {103,109,95,115,105,110,107,95,102,108,111,97,116};
const uint8_t gm_cpd1659g7v0[25] __attribute__((aligned(1))) = {112,111,105,110,116,101,114,32,114,101,102,101,114,101,110,99,101,32,97,100,100,114,101,115,115};
const uint8_t gm_cpvejtd9nob[63] __attribute__((aligned(1))) = {97,32,96,100,101,102,101,114,96,32,111,114,32,96,101,114,114,100,101,102,101,114,96,32,116,104,97,116,32,105,115,32,116,104,101,32,108,97,115,116,32,115,116,97,116,101,109,101,110,116,32,111,102,32,105,116,115,32,98,108,111,99,107};
const uint8_t gm_cr686kj53up[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,104,117,110,107,115};
const uint8_t gm_cs0cks2kqpf[13] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114,95,99,111,110,116};
const uint8_t gm_cs2bvqc5tqf[12] __attribute__((aligned(1))) = {103,109,95,97,116,97,103,95,115,108,111,116};
const uint8_t gm_cta94eldhtr[24] __attribute__((aligned(1))) = {109,97,120,45,119,97,115,109,45,115,116,97,99,107,61,50,54,56,52,51,53,52,53,54};
const uint8_t gm_ctnmpp4ogi4[3] __attribute__((aligned(1))) = {63,65,67};
const uint8_t gm_ctqvmqummpu[167] __attribute__((aligned(1))) = {110,111,116,101,32,101,97,99,104,32,98,111,117,110,100,115,32,111,114,32,115,108,105,99,105,110,103,32,99,104,101,99,107,32,111,102,32,116,104,101,32,112,97,99,107,97,103,101,32,116,104,97,116,32,115,116,97,121,115,32,105,110,32,97,10,108,111,111,112,32,40,68,101,98,117,103,32,97,110,100,32,67,104,101,99,107,101,100,32,98,117,105,108,100,115,32,112,101,114,102,111,114,109,32,105,116,32,111,110,32,101,118,101,114,121,32,105,116,101,114,97,116,105,111,110,41,44,32,97,110,100,10,104,111,119,32,109,97,110,121,32,99,104,101,99,107,115,32,99,111,109,112,97,114,105,115,111,110,115,32,114,101,109,111,118,101,100};
const uint8_t gm_ctra10i5avi[21] __attribute__((aligned(1))) = {112,114,105,110,116,32,116,104,101,32,115,121,110,116,97,120,32,116,114,101,101};
const uint8_t gm_cu47eif2psf[9] __attribute__((aligned(1))) = {103,109,95,114,101,115,117,109,101};
const uint8_t gm_cui00p62je5[7] __attribute__((aligned(1))) = {114,101,118,101,114,115,101};
const uint8_t gm_cuk7s23am23[4] __attribute__((aligned(1))) = {116,121,112,101};
const uint8_t gm_cuuqgquta4v[10] __attribute__((aligned(1))) = {103,109,95,102,115,95,114,101,97,100};
const uint8_t gm_cv2p2ru58eq[17] __attribute__((aligned(1))) = {103,109,95,97,108,116,115,116,97,99,107,95,107,101,121,101,100};
const uint8_t gm_s03ba7ttd9lk4[52] = "` is reserved for the builtin of that name (\302\2477.10)";
const uint8_t gm_s041tbii048j3[8] = "newName";
const uint8_t gm_s06sbklusedgl[5] = " \077 (";
const uint8_t gm_s08sdh8q6l3vj[49] = "` is an effect set, not a single effect (\302\24716.6)";
const uint8_t gm_s0c0b0t3frgo8[11] = "` (\302\24715.7)";
const uint8_t gm_s0eemp7of8buc[3] = "->";
const uint8_t gm_s0eqrtq5mqb3a[16] = "ArrayPtrToSlice";
const uint8_t gm_s0ffe093dar6e[19] = "cannot complement ";
const uint8_t gm_s0fgdcd1ggor2[18] = "    {} r = {}();\012";
const uint8_t gm_s0iid7nkkvf30[55] = "error: input is not valid UTF-8; the line was ignored\012";
const uint8_t gm_s0jho24omhfui[7] = "branch";
const uint8_t gm_s0m0qaokk51g0[4] = " + ";
const uint8_t gm_s0mchol17raon[21] = "needless-unit-return";
const uint8_t gm_s0mppcr6a4lgb[9] = "{:.1} {}";
const uint8_t gm_s0nf1rg04f3m5[4] = "all";
const uint8_t gm_s0sg56e5fp4di[12] = "(*({} *){})";
const uint8_t gm_s10qn2lc8ck56[78] = "` refers to itself, so it needs a declared return type: write `-> R` (\302\24711.1)";
const uint8_t gm_s1alpdaq78k1g[5] = "seen";
const uint8_t gm_s1asl1e1tvb0k[2] = ")";
const uint8_t gm_s1bf3a5i0lcmm[21] = "Library/Caches/gamma";
const uint8_t gm_s1btmm2esmgsd[27] = "`{}` has no variant `{}`{}";
const uint8_t gm_s1dmrsprfdp53[8] = "{} = {}";
const uint8_t gm_s1em47ck0102g[9] = "smallest";
const uint8_t gm_s1gm12po6spua[18] = "; gm_unw.frame = ";
const uint8_t gm_s1lomal6al3te[71] = "if ({} == {} && {} == ({})-1) gm_trap(\"integer overflow in `{}`\", {});";
const uint8_t gm_s1qrqfh656g4q[6] = "Alloc";
const uint8_t gm_s1sspofc2u3bb[37] = "`.cross` needs three elements, and `";
const uint8_t gm_s1u0m6lm5u1su[7] = ".ptr, ";
const uint8_t gm_s20tdu9mtc6fi[8] = " = {0};";
const uint8_t gm_s227chtk543nk[56] = "`.{}` needs an enum type, but the expected type is `{}`";
const uint8_t gm_s22cd6dihn1b9[11] = "({} && {})";
const uint8_t gm_s289ga0mk9fi6[20] = "install decls {} {}";
const uint8_t gm_s2c267emk2nni[6] = ".data";
const uint8_t gm_s2c5ns5u9qs90[35] = "` contains the second-class type `";
const uint8_t gm_s2cartb32o2of[10] = ") { gm_gi";
const uint8_t gm_s2dr5fk8djior[58] = "(cx, a, file, line, col);\012    return gm_unw.kind != 0;\012}\012";
const uint8_t gm_s2gc3ifijtskd[70] = "    for (uint64_t i = 0; i < {}; i++) if (!{}({}, {})) return false;\012";
const uint8_t gm_s2gpk5q7mg4o8[5] = "swap";
const uint8_t gm_s2h8cr50573go[8] = "PtrDiff";
const uint8_t gm_s2hgdf6b9d53s[5] = "Some";
const uint8_t gm_s2jd4r04un9mn[52] = "`.trunc` rounds float lanes; the integer lanes of `";
const uint8_t gm_s2k0lgorflgl4[11] = "{}({}[{}])";
const uint8_t gm_s2k10bppjct5i[11] = ".ptr != 0)";
const uint8_t gm_s2micd2hub1nf[26] = "F.h.up = (gm_frame *)env;";
const uint8_t gm_s2n0v309tod60[70] = "`--tag`, `--branch`, `--rev`, `--version` and `--subdir` need `--git`";
const uint8_t gm_s2n3d0ogcjggg[14] = "     Created ";
const uint8_t gm_s2o5ifj7t71g2[45] = "gm_safe_load_sb({}, {}.b, {}.c, {}, {}, {});";
const uint8_t gm_s2qp8mqi0c2le[48] = "internal error: a vector access of a non-vector";
const uint8_t gm_s2r7keqsravo0[6] = "print";
const uint8_t gm_s2ttad1cg71bm[18] = "`}` to close the ";
const uint8_t gm_s30cnsbbn0c4o[4] = "vcs";
const uint8_t gm_s352761194jbs[9] = "--worker";
const uint8_t gm_s35hbb2rhhdvv[33] = "to close the attribute arguments";
const uint8_t gm_s3dov523r8ujn[53] = "static const gm_tmpl {} = {{0u, {}_p, NULL, NULL}};\012";
const uint8_t gm_s3e0g1895m0j9[2] = "B";
const uint8_t gm_s3ergh2il1tjf[43] = "from_tag of a value that is not an integer";
const uint8_t gm_s3hersi16nhbp[34] = "uninitialized values of this type";
const uint8_t gm_s3i3n5bvpvmmi[16] = "the initializer";
const uint8_t gm_s3i4u8njbi6bh[5] = " [0]";
const uint8_t gm_s3ijb9gbhdbib[27] = "`in` is not defined for {}";
const uint8_t gm_s3j69epdb3egk[26] = ", cx->env, cx->hctx, cx{}";
const uint8_t gm_s3jjagsr07dhv[41] = "the escape is not a Unicode scalar value";
const uint8_t gm_s3kb1co7e63ka[37] = "expected a value, found the effect `";
const uint8_t gm_s3klpr9p78hh4[24] = "a place of unknown type";
const uint8_t gm_s3lq4s2q8ds4c[32] = "{ gm_buf mb = {0}; size_t ml = ";
const uint8_t gm_s3o37fp7c0sqt[15] = "GM_INT_TO_PTR(";
const uint8_t gm_s3o8dsbklmfsh[10] = "workspace";
const uint8_t gm_s3p0rbs9hc3lg[2] = " ";
const uint8_t gm_s3p7j3gd0dpvd[56] = "a `using` field must have a struct or slice type, not `";
const uint8_t gm_s3s4n6ehcrs2b[17] = "builtin function";
const uint8_t gm_s3tacjdl2ciei[13] = "((uintptr_t)";
const uint8_t gm_s41047ga9d9tq[26] = " {\012    gm_frame_overflow(";
const uint8_t gm_s416f45d95c6h[14] = "gm_safe_to_c(";
const uint8_t gm_s42aeamnkrchf[31] = "the calling conventions differ";
const uint8_t gm_s43ls0s4m665j[57] = "attribute `#callconv` does not apply to a foreign member";
const uint8_t gm_s45i8231l5fma[10] = "fields = ";
const uint8_t gm_s465vmg9c4jq6[14] = " not applied\012";
const uint8_t gm_s46hd12jj0ijn[17] = "uint8_t f{}[{}];";
const uint8_t gm_s46khuklhbvqd[21] = "cannot create {}: {}";
const uint8_t gm_s4a6o0t8isvlm[17] = "((uint8_t *)gm_g";
const uint8_t gm_s4b7rupj9231c[111] = "`{}` is an untagged `union`: it has no tag, so it cannot be matched; read one of its fields instead (\302\2475.11.1)";
const uint8_t gm_s4div03f0lvce[12] = "F.w{} = {};";
const uint8_t gm_s4ft5s33591qg[7] = " |= ((";
const uint8_t gm_s4l676io35g5u[12] = "((void (*)(";
const uint8_t gm_s4pucugl3svdm[11] = "extern {}\012";
const uint8_t gm_s4vqnsfknimfg[28] = "`pub` cannot be applied to ";
const uint8_t gm_s52ul4dg63jhe[11] = " < 0) == (";
const uint8_t gm_s56n05s0kn0p9[27] = "cannot read GAMMA_RUNNER: ";
const uint8_t gm_s59324ebn9ll6[43] = "expected a value, found the generic type `";
const uint8_t gm_s5974q1kmorlc[52] = "`.{}` is not supported on this target (x86-64 only)";
const uint8_t gm_s59st1i1tm2m1[9] = "`~` on `";
const uint8_t gm_s5ecjs0hs1bpf[20] = "[All modules]({})\012\012";
const uint8_t gm_s5g1e6qrps9q6[19] = "definitionProvider";
const uint8_t gm_s5irlrsnb30cc[24] = "no gamma.toml found in ";
const uint8_t gm_s5j8t1cg2erp9[8] = " needs ";
const uint8_t gm_s5l9pthekhea6[8] = "gm_cr{}";
const uint8_t gm_s5m9qimbv7e8k[3] = " }";
const uint8_t gm_s5nt88lj0viqk[4] = "b{}";
const uint8_t gm_s5pm13tivcrur[15] = "this performs ";
const uint8_t gm_s5rb1e1n8ivr7[48] = "the import path `{}` leaves the package (\302\2473.2)";
const uint8_t gm_s611oo9f4c9f4[63] = "`#tied` names the parameter the result points into: `#tied(l)`";
const uint8_t gm_s62t7qmf3ajh5[69] = "package `{}`: `subdir` must be a relative path inside the repository";
const uint8_t gm_s63qpv8hba1m1[20] = "memcpy({}, {}, {});";
const uint8_t gm_s65ftmvtj458k[11] = "{}{}\012{}\012{}";
const uint8_t gm_s66tm1dhbrd58[5] = "std/";
const uint8_t gm_s6akg46qmuksa[48] = "; if (ml != 0) (void)gm_safe_check_r(mp_s, ml, ";
const uint8_t gm_s6d57grm686e3[27] = "compiler/check/template.gm";
const uint8_t gm_s6f83og3gefc1[8] = "->fmt[k";
const uint8_t gm_s6hgf366ivqrg[34] = "duplicate tuple element name `{}`";
const uint8_t gm_s6hp19vgdsi0o[24] = "No space left on device";
const uint8_t gm_s6i25barjtv55[64] = "the slice starts at {} and ends at {}, before its start (\302\2477.9)";
const uint8_t gm_s6kq1mi4s1g58[3] = ":\077";
const uint8_t gm_s6ommaq7bo382[4] = "MAX";
const uint8_t gm_s6p5i58jsib94[8] = "{:016x}";
const uint8_t gm_s6p6u3ogotq4f[50] = "` in the other; only pointers convert to pointers";
const uint8_t gm_s6pceda0js0g8[6] = "</p>\012";
const uint8_t gm_s6peoato8pau5[13] = "((uint8_t *)";
const uint8_t gm_s6pilvbjelm5p[4] = "str";
const uint8_t gm_s6pninsjpn7qe[5] = ", 0)";
const uint8_t gm_s6tjae9vapiku[109] = "`try` does not convert between optionals and results; give the absent value an error: `try (x or !.Missing)`";
const uint8_t gm_s6vl5jv0tf2n4[8] = "\012note: ";
const uint8_t gm_s709tdhiijp4r[78] = "`&` needs a place (a variable, `p^`, field or element), not a temporary value";
const uint8_t gm_s72c6fd4d79tp[13] = " *)gm_out = ";
const uint8_t gm_s76i8mdsri6em[70] = "invalid free of {:#x}: not the start of a live heap block of {} bytes";
const uint8_t gm_s786i8duem00q[27] = "compiler/check/matching.gm";
const uint8_t gm_s7c2mvkr8kl49[35] = "` is not available on vectors of `";
const uint8_t gm_s7cgs2v5oap5i[11] = "int64_t ts";
const uint8_t gm_s7cvig9qav6l5[3] = "0b";
const uint8_t gm_s7i2mni64durc[18] = "the target of `&`";
const uint8_t gm_s7mqv7hf4fso0[27] = "     Nothing to create in ";
const uint8_t gm_s7nt72u848oha[28] = "compiler/check/construct.gm";
const uint8_t gm_s7vusn2lig3dp[65] = "`{}` is an operation of `{}`; call it as `{}{}.{}(\342\200\246)` (\302\24712.1)";
const uint8_t gm_s802sbfa6mtsg[27] = "missing element {} of `{}`";
const uint8_t gm_s85hqf14lbkns[8] = "AbsDiff";
const uint8_t gm_s87e746eia9j4[6] = " > 0)";
const uint8_t gm_s88lqrfvhc8i3[46] = "internal error in the Gamma language server: ";
const uint8_t gm_s8aj3oag1l1u0[14] = "optional-type";
const uint8_t gm_s8b49h6svih4r[82] = "(\342\200\246)` is an iterator, not a value: it cannot be passed for a parameter of type `";
const uint8_t gm_s8c8rk8g529qc[32] = ";\012    gm_sview va = a, vb = b;\012";
const uint8_t gm_s8ckgohq4msba[19] = "{} was called here";
const uint8_t gm_s8cr606ter6p9[39] = "this `{}` does not match the open `{}`";
const uint8_t gm_s8gaig0cs2uce[19] = "dependency cycle: ";
const uint8_t gm_s8i44sm1b77f2[121] = "this program switches fibers, which on WASI needs Binaryen's `wasm-opt` (https://github.com/WebAssembly/binaryen), but `";
const uint8_t gm_s8kqvufq85h9e[77] = "a named struct does not become an anonymous one; spread it: `(..x)` (\302\2475.10)";
const uint8_t gm_s8m45dpj5ugr4[6] = "; /* ";
const uint8_t gm_s8njmmuc1nmrr[6] = ") => ";
const uint8_t gm_s8nqtbn86t1qf[16] = "(const void *)&";
const uint8_t gm_s8qvuobg6jcbo[13] = "((void *){})";
const uint8_t gm_s8rsp9val5ful[5] = "gm_s";
const uint8_t gm_s8ukphi4920cc[11] = "archive = ";
const uint8_t gm_s92hgp9htn7k0[21] = "gm_fret:\012    return ";
const uint8_t gm_s930a5k4dd69o[10] = "truncated";
const uint8_t gm_s99ra887gkc8u[39] = "parameter `{}` is given more than once";
const uint8_t gm_s9eiod3sq367m[7] = "utf-16";
const uint8_t gm_s9go9vvkpcjpd[48] = "size_t argn; const void *argp = gm_args(&argn);";
const uint8_t gm_s9grefqkso86a[3] = "pn";
const uint8_t gm_s9loa14tklecu[3] = "md";
const uint8_t gm_s9na1al6msa27[27] = "std/big: base out of range";
const uint8_t gm_s9vag5co36u2r[18] = "`{}` clause in {}";
const uint8_t gm_sa08ng4iak8eo[20] = "gm_safe_int_to_ptr(";
const uint8_t gm_sa1pcp92k3aj3[7] = "GetPtr";
const uint8_t gm_sa39b9bt4jpna[36] = "the `Yield` effect is not available";
const uint8_t gm_sa7ftmqbpnt8o[28] = "compiler/cgen/lirc_split.gm";
const uint8_t gm_sa8mbp35lh2ts[84] = "gm_bt B = {{ gm_bt_top \077 gm_bt_top->prev : NULL, {}, NULL, 0, 0 }}; gm_bt_top = &B;";
const uint8_t gm_sa9mckopi2o5a[86] = "a `ctl` clause cannot `continue`: end it with `resume`, `break` or an exit (\302\24712.7.1)";
const uint8_t gm_saccghshg4m96[45] = "` is freed again after it was freed (\302\24715.6)";
const uint8_t gm_saefgd8cv1aea[20] = " && !gm_unw.kind) {";
const uint8_t gm_sajpbdgkjnse7[8] = "main.gm";
const uint8_t gm_sal1kdi1rij5t[10] = "fs_rename";
const uint8_t gm_samei7p8526dh[102] = "gm_sptr sp{} = {}; uintptr_t sn{} = {}; if (sn{} != 0) (void)gm_safe_check_r(sp{}, sn{}, NULL, 0, 0);";
const uint8_t gm_saoa4m7dh2vl3[55] = "a character literal must contain exactly one character";
const uint8_t gm_sapu6l8enc7d7[7] = "</dd>\012";
const uint8_t gm_sashggc7h0o3s[49] = "gm_sview {} = gm_safe_mem_view({}, {} * {}, {});";
const uint8_t gm_sauknalgur9no[11] = "({} == {})";
const uint8_t gm_sav0q47tkm7j2[20] = "` (known profiles: ";
const uint8_t gm_savlppb39i8g6[6] = "</th>";
const uint8_t gm_sb1nc8gh4as5h[15] = "the directory ";
const uint8_t gm_sb3c9ehk423nf[6] = "Debug";
const uint8_t gm_sb3o3ij0n2htb[5] = "F.{}";
const uint8_t gm_sb455a3lakuom[60] = "`not` cannot be an operand here; parenthesize it: `(not x)`";
const uint8_t gm_sb8ag7vcv52jt[5] = "gm_k";
const uint8_t gm_sb8c0irhu65ra[140] = "a block body's last expression is not its value: write `return \342\200\246`, or `=> \342\200\246` for a body that is one expression (this function returns `";
const uint8_t gm_sbe7f0bkvca75[43] = "a compile-time function value of this type";
const uint8_t gm_sbec11r2rv4ti[23] = "flag_offset = GM_NICHE";
const uint8_t gm_sbkmg1rlq4fa7[27] = "; choose one with `--name`";
const uint8_t gm_sbm4560lv1lt5[25] = "expected `bool`, found `";
const uint8_t gm_sbvdvkd7bikd7[25] = ", (void *){}, {}, NULL{}";
const uint8_t gm_sc0brfbvonphe[64] = "a function pointer performs only the effects in its type, and `";
const uint8_t gm_sc4daeflaltnv[3] = "- ";
const uint8_t gm_sc4r4l9k6f577[3] = "ev";
const uint8_t gm_sc5ekkhtqttfb[4] = "_ =";
const uint8_t gm_sc7jgo9oqhoja[21] = "memmove({}, {}, {});";
const uint8_t gm_sc9p2e0c29ni7[29] = "__asm__ volatile (\"\" : \"+r\"(";
const uint8_t gm_scak4selic6pl[21] = "invalid template: {}";
const uint8_t gm_scbrbhepkh2rj[25] = "        gm_buf_push(&b, ";
const uint8_t gm_sce17b5bgr106[38] = ", 0, (gm_sptr){(uintptr_t)msg, cm});\012";
const uint8_t gm_scf54410fgl4j[39] = "cannot run `curl` (is it installed\077): ";
const uint8_t gm_scfdk5i1nqc6a[30] = "unknown escape sequence `\\{}`";
const uint8_t gm_scifaj4dn1ok5[6] = "title";
const uint8_t gm_scn0a8pnba0ho[41] = "`{}` cannot take a receiver of type `{}`";
const uint8_t gm_scn0pl9eq3k2k[24] = "ratio: division by zero";
const uint8_t gm_scne9acm49p4h[11] = "1 value is";
const uint8_t gm_scommn379heqq[14] = "{}^{{commit}}";
const uint8_t gm_scq0i5n3f7it5[41] = "{} has no branch `{}` (required by `{}`)";
const uint8_t gm_sct928cj9v78e[137] = "` cannot be passed to a variadic parameter: use a C-compatible scalar of at least C `int` width or `f64`, converting explicitly (\302\24719.2)";
const uint8_t gm_sd4sd2h1n94bh[7] = ".index";
const uint8_t gm_sd667aplubiqu[34] = "    h = gm_mix_bytes(h, {}, {});\012";
const uint8_t gm_sd8o4m7695hpq[38] = "internal error: not a network service";
const uint8_t gm_sd96cluvcn3lj[33] = "    if (((uint8_t *)&r)[{}]) {{\012";
const uint8_t gm_sd99er7oafmtu[17] = " is out of range";
const uint8_t gm_sd9o9rh5qe8e7[11] = "fs_symlink";
const uint8_t gm_sd9seio28rbeg[43] = "(intptr_t)({}.ptr - {}.ptr) / (intptr_t){}";
const uint8_t gm_sda3e1h0cqfji[23] = "#if defined(__SSSE3__)";
const uint8_t gm_sdarhudj711nk[17] = "this dereference";
const uint8_t gm_sdb0r861se9vc[6] = ".p + ";
const uint8_t gm_sdfl2t7s13ucr[12] = "continue {}";
const uint8_t gm_sdg1ovmjdibb5[6] = ":quit";
const uint8_t gm_sdh3pk0b3jsnu[67] = "`, which might be the same effect for some type arguments (\302\24716.6)";
const uint8_t gm_sdinre9qvo2vq[28] = "cannot convert `{}` to `{}`";
const uint8_t gm_sdogehgrilpeb[3] = "ul";
const uint8_t gm_sdqssko83l66b[28] = "GM_API int gm_checks = {};\012";
const uint8_t gm_sdvtt0l0jh9bp[10] = "timed out";
const uint8_t gm_se08n5d1gngu7[5] = "` = ";
const uint8_t gm_se1t3fpfm9j7m[12] = "extern {};\012";
const uint8_t gm_se25mtccq2mtg[42] = "({} & (((unsigned __int128)1 << {}) - 1))";
const uint8_t gm_se5tulnsn3o9s[10] = "handlers ";
const uint8_t gm_se8ggmq7h9bin[35] = "` lives until the end of its scope";
const uint8_t gm_sebnh3ba276b8[17] = "` is not (\302\2474.4)";
const uint8_t gm_seeo26ergtcha[5] = "Ceil";
const uint8_t gm_seg7e1ca8e64l[5] = "}`: ";
const uint8_t gm_segch6a5dme9u[5] = "-inf";
const uint8_t gm_segf4vgfc9qjh[78] = "    gm_safe_val_store_ptr(m.b, m.c, {}, 0, (gm_sptr){{(uintptr_t)msg, cm}});\012";
const uint8_t gm_segg9fp6ae3nr[25] = "expected `=` after a key";
const uint8_t gm_segr993uh2crm[11] = "FsCloseDir";
const uint8_t gm_seh85cpcgte1u[57] = "a shift amount must have an unsigned integer type, not `";
const uint8_t gm_seimuk2ck2a6g[38] = " = gm_fiber_new(inst->fw, (uint8_t *)";
const uint8_t gm_sek5urp41gn7l[48] = "a `with \342\200\246 on` body reading an outer temporary";
const uint8_t gm_seojbs1tqr33k[46] = "radix prefixes must be lowercase; write `0{}`";
const uint8_t gm_sf2lr85hprd3e[40] = "the value of this expression (of type `";
const uint8_t gm_sf46mekb18qm8[14] = "gm_fret:\012    ";
const uint8_t gm_sf9ilivr4c86m[4] = "rev";
const uint8_t gm_sf9jbfdavngmr[79] = "`{}` may be used after a call of `{}` freed or moved the memory it points into";
const uint8_t gm_sfc071avthns7[21] = "`{}` is deprecated{}";
const uint8_t gm_sfcm41q17pr37[46] = "error: the input ends where more is expected\012";
const uint8_t gm_sffd375a90o1u[3] = "-f";
const uint8_t gm_sffd7ppku35fr[10] = "--missing";
const uint8_t gm_sfl0m0vifcu3m[82] = "the template numbers its values, so this spread must be a tuple of them, not `{}`";
const uint8_t gm_sfvlma33khle8[11] = "` (\302\2477.10)";
const uint8_t gm_sfvsgjcg86bbl[45] = "a function type cannot have a rest parameter";
const uint8_t gm_sg0ns322676oc[26] = "compiler/load/manifest.gm";
const uint8_t gm_sg39dr0kaebm0[10] = "branch={}";
const uint8_t gm_sg3dnv3iaqhkk[8] = " pieces";
const uint8_t gm_sg6b42o7q3v50[64] = "the result of this constant expression is too large (more than ";
const uint8_t gm_sg91clgj6l88m[6] = "curl:";
const uint8_t gm_sg92g0je3abps[14] = "` is an array";
const uint8_t gm_sg93rj30beob9[29] = "a handler is declared for `^";
const uint8_t gm_sgb0oed9c3voo[5] = "make";
const uint8_t gm_sgbc4ttaujtih[40] = "    gm_safe_init_aux_table(gm_ad, {});\012";
const uint8_t gm_sgd12614fmk3j[34] = "an enum's tag is the conversion `";
const uint8_t gm_sge7ihldgqi49[20] = "min/max/clamp on {}";
const uint8_t gm_sge9mrih5euc5[13] = "the import `";
const uint8_t gm_sgekdmqbrecpp[9] = "{}({}){}";
const uint8_t gm_sgf1euukkdve3[14] = "many-ptr-type";
const uint8_t gm_sgh9nkjgl73of[27] = "textDocument/prepareRename";
const uint8_t gm_sgiadc3jhhq91[23] = ",\"line\":{},\"offset\":{}";
const uint8_t gm_sgmjl48sjjf69[22] = "((uint8_t *)&{} + {})";
const uint8_t gm_sgmt0q35kl6hc[5] = "ret ";
const uint8_t gm_sgpbh21omcikf[41] = "    uint64_t n = GM_LD(uintptr_t, v.p + ";
const uint8_t gm_sgqs124m28gfg[7] = "Socket";
const uint8_t gm_sgtmc08t3k49t[42] = "\012\012| Module | Description |\012| --- | --- |\012";
const uint8_t gm_sh0adpq1lnkpj[40] = "`{}({})` is not a lossless conversion{}";
const uint8_t gm_sh0is7j09prt2[23] = "to close the subscript";
const uint8_t gm_sh11qqm8nqu68[8] = "CstrLen";
const uint8_t gm_sh1mtg7vgtsom[11] = "uintptr_t ";
const uint8_t gm_sh2bu6u8oapg5[73] = "`{}` is not a first-class type, so it cannot be a type argument (\302\24716.1)";
const uint8_t gm_sh43rpq1oqm5d[6] = "gm_xa";
const uint8_t gm_sh5f7b7njpj3l[6] = "apple";
const uint8_t gm_sh5pvtrftn30p[24] = "gm_safe_ffi_frame gm_ff";
const uint8_t gm_sharnvllqpvms[17] = "Invalid argument";
const uint8_t gm_shb921rk4rkpo[5] = "<td>";
const uint8_t gm_shf0g22rjm3o7[5] = "line";
const uint8_t gm_shfuf0tdpqgc0[320] = "GM_NOINLINE {} {{\012    gm_node *pn = gm_find(cx, {});\012    if (!pn) gm_trap(\"no handler installed for effect `{}`\", file, line, col);\012    if (pn->kind == GM_NATIVE) {{\012        {}(GM_LD(void *, &a), GM_LD(uintptr_t, (uint8_t *)&a + {}));\012    }} else {{\012        ((({})pn->clauses[{}]))(pn->env, pn->hctx, pn, a);\012    }}\012}}\012";
const uint8_t gm_shhn92c601tgo[29] = "((((unsigned __int128)GM_LD(";
const uint8_t gm_shl9ceh0q5tpe[6] = "debug";
const uint8_t gm_shn8mjp9kc2n2[9] = "uint64_t";
const uint8_t gm_shncvaenjonsu[41] = "an alignment must be an integer constant";
const uint8_t gm_shntnl6m6g3am[27] = "compiler/interp/threads.gm";
const uint8_t gm_shpgcu8us1vm6[11] = "uint32_t j";
const uint8_t gm_shq77is85iktk[17] = "soa_copy_columns";
const uint8_t gm_shroj9d6fajb6[4] = "+{}";
const uint8_t gm_shror0skne60i[45] = "`{}` is declared twice in this foreign block";
const uint8_t gm_shugujoaj44pr[386] = " {\012    gm_buf b = {0};\012    uint8_t sb[GM_VIEW_SCRATCH];\012    const void *d;\012    size_t n;\012    if (s) { gm_format_spec(&b, t, v, s); d = b.data; n = b.len; } else n = gm_format_view(&b, sb, t, v, &d);\012    bool u = false;\012    if (n != 0) {\012        gm_safe_frame_cap *mark = gm_safe_stack_top; gm_safe_frame_cap fc;\012        uint64_t ch = gm_safe_stack_push(&fc, (void *)d, n);\012        u = ";
const uint8_t gm_shv5ofgc65v68[3] = "[[";
const uint8_t gm_si864rafo584f[17] = "first freed here";
const uint8_t gm_si8jv2q8d22kl[10] = "proc_kill";
const uint8_t gm_si8mfk78m2qdp[31] = "if (gm_safe_ptr_tagged({})) {{";
const uint8_t gm_siabpto2siqmj[7] = "err = ";
const uint8_t gm_sicq0s9qknrke[25] = "compiler/eval/builtin.gm";
const uint8_t gm_sidiiakhbvqqi[9] = "`; not `";
const uint8_t gm_sig8ahbvm8eb8[10] = "{} {} yet";
const uint8_t gm_sigjilgl161c6[5] = "cn{}";
const uint8_t gm_sigq4ahgd0l2a[64] = "this call is not an iterator: its effects include no `Yield(T)`";
const uint8_t gm_siihmb4jo3dsn[125] = "    gm_buf b = {0};\012    uint8_t sb[GM_VIEW_SCRATCH];\012    const void *fd;\012    size_t fn = gm_format_view(&b, sb, d, v, &fd);\012";
const uint8_t gm_siji3oo7ud53t[10] = "void *env";
const uint8_t gm_sijp8lh2g2ld5[34] = "calls to foreign functions (`{}`)";
const uint8_t gm_sinascreuruqm[31] = "    if (n != GM_LD(uintptr_t, ";
const uint8_t gm_siuacbf0blrje[9] = "label {}";
const uint8_t gm_siv8n5ojlp0dd[18] = "triggerCharacters";
const uint8_t gm_sj2b1u1jl8sml[25] = "gm_safe_frame_cap *gm_bm";
const uint8_t gm_sj3latd2s2af2[5] = "_t;\012";
const uint8_t gm_sj3pu3861qt39[8] = "->lo), ";
const uint8_t gm_sj49v74ko3ghf[15] = "net_local_port";
const uint8_t gm_sj56dkk1peu3m[54] = "unknown `cache` subcommand `{}`: use `dir` or `clean`";
const uint8_t gm_sj5j224m4ulf9[3] = "%=";
const uint8_t gm_sj9kuut55po7f[46] = "expected a continuation `cont(R)`, found `{}`";
const uint8_t gm_sjbjet56e96co[17] = "note: `main` in ";
const uint8_t gm_sjdrosvte680q[12] = "ProcCloseIn";
const uint8_t gm_sjg4ie5b5ufsm[8] = "{}..={}";
const uint8_t gm_sjiao13m1cclm[24] = "the second-class type `";
const uint8_t gm_sjkj5g78lejrj[4] = "int";
const uint8_t gm_sjm54r6h90i7e[63] = "`; the constraints are Eq, Ord, Num, Int, Neg, Float and Plain";
const uint8_t gm_sjssolp3qfpqg[7] = "stored";
const uint8_t gm_sjtp8ip8t28uh[7] = "({}){}";
const uint8_t gm_sk531tvbsm11t[44] = "`is` compares a type only with another type";
const uint8_t gm_sk721elh8ouv2[11] = "FsTruncate";
const uint8_t gm_sk7ci1bi2fpqu[13] = "{ uint8_t a[";
const uint8_t gm_sk8hn2ar9njah[15] = "_Bool present;";
const uint8_t gm_sk8r2qbdun3l0[35] = "the {} has no parameter named `{}`";
const uint8_t gm_skb7ep63k2hrh[10] = "dv_forget";
const uint8_t gm_skbd3tdpfkbk5[24] = "invalid format spec `{:";
const uint8_t gm_skedh3k15mgd3[18] = "` this performs; ";
const uint8_t gm_skf7p5rvjvl7f[27] = "` would name both (\302\2477.10)";
const uint8_t gm_skff6pclobvnu[40] = "a compile-time value of this float type";
const uint8_t gm_skictdhaf7k5v[6] = ", r, ";
const uint8_t gm_skk0hh6be703h[20] = "    uintptr_t na = ";
const uint8_t gm_skm5ng1ir37l8[8] = "Removed";
const uint8_t gm_skmai4uvseje8[24] = "empty character literal";
const uint8_t gm_skmfilbqoc8lo[87] = "`{}` uses local variables of the enclosing function, so it cannot call itself (\302\24711.8)";
const uint8_t gm_skmueji31ds5r[49] = "expected a closing run of exactly {} backtick(s)";
const uint8_t gm_sknmobmi72noh[8] = "sizeof(";
const uint8_t gm_sl2gfi3ik4b1u[11] = "\")\012#undef ";
const uint8_t gm_sl4gq9e3k2i6t[19] = "window/showMessage";
const uint8_t gm_sl58ekc3js5bs[30] = "invalid version requirement `";
const uint8_t gm_sl84tf4h2e7v7[29] = "(({})code)(env, cx, NULL, a)";
const uint8_t gm_sla3unrbmgc0v[6] = "evn{}";
const uint8_t gm_slb6cj7ndgvdm[6] = "allow";
const uint8_t gm_slcgg5l8i9236[50] = "((((unsigned __int128)GM_LD({}, {})) >> {}) & {})";
const uint8_t gm_sli291jkgotin[31] = " entries, which is not allowed";
const uint8_t gm_sljdfefkkeqgn[90] = "`@copy_elems` takes a slice and a slice of the same element type: `@copy_elems(dst, src)`";
const uint8_t gm_sllcm1pqagh28[6] = "defer";
const uint8_t gm_sln88h001q3mp[19] = "Input/output error";
const uint8_t gm_sln8fsf91t26l[12] = ", NULL, 0})";
const uint8_t gm_slof5tl7m8grj[4] = "c{}";
const uint8_t gm_slolcr6ikvg33[7] = "rawptr";
const uint8_t gm_slpqve1dqssq0[8] = "GM_TLS ";
const uint8_t gm_slr4hrkmmmk3q[7] = "no-arm";
const uint8_t gm_slsa15rinti36[12] = "alloc_frame";
const uint8_t gm_slsbknfpio6sr[9] = "Some({})";
const uint8_t gm_smcv6j7b18cjr[17] = "gamma: <stdin>: ";
const uint8_t gm_smegqdtqvvvs6[9] = "<stdin>\012";
const uint8_t gm_smgvt83efirng[53] = "if ({} >= {}) gm_trap_shift((uint64_t){}, \"{}\", {});";
const uint8_t gm_smh4q1ndijmcf[39] = "nothing after it in its block names it";
const uint8_t gm_smiavg3q7ucd9[8] = "gm_hval";
const uint8_t gm_smop6ueqrddak[77] = "memset(&{}, 0, sizeof {}); memcpy(&{}, {}, sizeof {} < {} \077 sizeof {} : {});";
const uint8_t gm_smpb7l3te3i8n[52] = "`@stack_size` needs the name of a function (\302\24714.8)";
const uint8_t gm_smr5ddngcjuao[19] = "if (gm_unw.kind) {";
const uint8_t gm_smrla0cd2esrp[14] = "write `{}.{}`";
const uint8_t gm_sn1m0t4k3vpa5[5] = " fix";
const uint8_t gm_sn1r957vteiku[8] = "dv_scan";
const uint8_t gm_sn2qlgie5sklu[45] = "if (gm_unw.frame == &F.h && gm_unw.label == ";
const uint8_t gm_sn4e8vibva5m7[45] = "`break` and `continue` must be inside a loop";
const uint8_t gm_sn5pv7k63ni4c[11] = "` is empty";
const uint8_t gm_sn5rcg6kpf9gq[36] = "`@{}` takes {} positional arguments";
const uint8_t gm_sn9fg2capllh2[79] = "static bool {}(void *code, void *env, gm_node *cx, const void *d, uintptr_t n)";
const uint8_t gm_snauhge6bheis[14] = "--speed-limit";
const uint8_t gm_snbkfu70dq3fp[33] = "Resource temporarily unavailable";
const uint8_t gm_sngn7trhgdnc2[43] = "`{}` is indexed by `{}` values, not `{}`{}";
const uint8_t gm_snh2jpqenu534[17] = "memmove(&F.ret, ";
const uint8_t gm_snhr0nlm0epj5[60] = "`{}` is permitted only in the body of a `ctl` clause (\302\24714)";
const uint8_t gm_snja7imrvdfb7[11] = "\\u{{{:x}}}";
const uint8_t gm_snl0g0eaf7ift[8] = "sparc64";
const uint8_t gm_snldug1bl0l7h[6] = ")) : ";
const uint8_t gm_sno069vrt5g9q[4] = " } ";
const uint8_t gm_snq4uaiieftl8[6] = "BitOr";
const uint8_t gm_sns2lv549pkqt[53] = "--format=%(refname)%09%(objectname)%09%(*objectname)";
const uint8_t gm_snsu3jrv1dbtj[32] = "` is the name of a builtin type";
const uint8_t gm_snurnbocs9786[49] = "static __attribute__((aligned(4))) {}{}{} {}({})";
const uint8_t gm_so4bvja70211d[63] = "`in` compares with `is`, which is not defined for `{}` (\302\2477.6)";
const uint8_t gm_so6kuvn2nvuue[4] = "lex";
const uint8_t gm_soakgb2h3g40i[4] = "'''";
const uint8_t gm_sod98slk3vnra[20] = "compiler/tir/tir.gm";
const uint8_t gm_sof77pc3u6m60[25] = " __attribute__((aligned(";
const uint8_t gm_sog4l3h5q9oa6[84] = "the left side of an assignment must be a place (a variable, `p^`, field or element)";
const uint8_t gm_soj8art8cj0h6[25] = "*(volatile {} *){} = {};";
const uint8_t gm_sojjfobemrapa[48] = "`{}` is a `{}`, which holds no pointer (\302\24715.7)";
const uint8_t gm_solbcai20h8gs[7] = "table ";
const uint8_t gm_somb5c8vs83de[35] = "a number cannot have leading zeros";
const uint8_t gm_soohe0i8iafj3[20] = "unknown option `{}`";
const uint8_t gm_sotb03b2eqtp5[20] = "collapsible-else-if";
const uint8_t gm_soulf4opjqcvv[10] = "tag of {}";
const uint8_t gm_sovg8lhrcqaa0[34] = "`--jobs` needs a number, not `{}`";
const uint8_t gm_sovtt6julbcd8[12] = "`--profile=";
const uint8_t gm_sp1cnbsshsv9k[18] = "` has no method `";
const uint8_t gm_sp30r3m0bk0fe[58] = "the {} `{}` overflows or divides by zero with {} (\302\24716.5)";
const uint8_t gm_sp39731r4i1pk[10] = "rev-parse";
const uint8_t gm_sp3k6emq42nh4[10] = "` (\302\2477.6)";
const uint8_t gm_sp3rdossibc7f[4] = "<<\077";
const uint8_t gm_sp6v7m39nim1k[5] = " | (";
const uint8_t gm_sp8o48ld4n4jq[24] = "compiler/parse/types.gm";
const uint8_t gm_sp929adkqo1cd[93] = "effect parameters are types or effect sets: `effect(T: type)`, `effect(E: effects)` (\302\24712.1)";
const uint8_t gm_spak5smc8j24b[14] = "{}(*({} *){})";
const uint8_t gm_spbqvmg1179vc[24] = "cannot {} `{}` and `{}`";
const uint8_t gm_spe8t3e79vnal[7] = "export";
const uint8_t gm_spevct0q3cjgb[5] = "fill";
const uint8_t gm_spf3a0kmdpgm5[6] = "{}#{}";
const uint8_t gm_sphmte453j9c2[12] = " = handler ";
const uint8_t gm_spmlh93537vbl[26] = "compiler/parse/pattern.gm";
const uint8_t gm_spmv5l6cklh5d[18] = "the template has ";
const uint8_t gm_spn4jhv77b56t[23] = "\012pub endian :: Endian.";
const uint8_t gm_sppohbjp90mol[3] = "-C";
const uint8_t gm_sprptr6qc36t4[176] = "gm_cap *ac{} = gm_safe_check_w({}, {}, {}); uint64_t *aa{} = __atomic_load_n(&ac{}->aux, __ATOMIC_ACQUIRE); if (aa{}) gm_safe_clear_aux(aa{}, (size_t)({}.ptr - ac{}->lo), {});";
const uint8_t gm_spu2f0on5ea6g[70] = "    {}.c[{}] = gm_safe_from_c(GM_LD(void *, {}.b + {}), {}, {}).cap;\012";
const uint8_t gm_spv9savsu9h0b[4] = "fn ";
const uint8_t gm_sq02q1bjdgrej[123] = ". The server restarted; please report this, with the file that caused it, at https://github.com/chroma04/gamma-lang/issues";
const uint8_t gm_sq5khm5l62ens[37] = "call through a null function pointer";
const uint8_t gm_sq8if5trt5uq0[23] = "(void *)sp{}.ptr, sn{}";
const uint8_t gm_sq94kuvk30n36[6] = "gm_ga";
const uint8_t gm_sqahda31evi4f[9] = " (int)((";
const uint8_t gm_sqas1r3k72n65[51] = "gm_fret:\012    {}return;\012gm_fprop:\012    {}return;\012}}\012";
const uint8_t gm_sqci13ris3rb0[16] = "prepare_codegen";
const uint8_t gm_sqcvjnsub5bfs[53] = "invalid template (in an instantiation used here): {}";
const uint8_t gm_sqg5j5mj6tkb3[77] = "an `if` that gives a value of one expression per branch is written with `=>`";
const uint8_t gm_sqhj00be09q5v[9] = " #packed";
const uint8_t gm_sqirjnd2segia[40] = "array elements are written positionally";
const uint8_t gm_sqks3pnobj8kr[36] = "invalid tag value S({}) for enum {}";
const uint8_t gm_sqldj8dr0j7rf[12] = "#line {} {}";
const uint8_t gm_sqtc9fffut4s2[13] = "const void *";
const uint8_t gm_sr0ifp0tsc2o8[82] = "`; use `.trunc`, `.round`, `.floor`, `.ceil`, `.checked` or `.sat` for an integer";
const uint8_t gm_sr2kfei26cj64[18] = "GM_LD(uintptr_t, ";
const uint8_t gm_sr3d1fuhp5k5v[47] = "    static const gm_safe_aux_desc gm_ad[] = {\012";
const uint8_t gm_sr60aeh9mn0b7[36] = "gm_safe_int_to_ptr((uintptr_t)({}))";
const uint8_t gm_sr8de1o4do8v1[11] = "atomic_xor";
const uint8_t gm_srbq5qj276c59[30] = "invalid `url` of dependency `";
const uint8_t gm_srcsoo8lineh7[3] = "&=";
const uint8_t gm_srk5ceapd1q08[35] = "`, which holds no pointer (\302\24715.7)";
const uint8_t gm_srk8hgivpmv60[18] = "__atomic_store_n(";
const uint8_t gm_srkue5qoqvtpg[41] = "the name of the test as a string literal";
const uint8_t gm_srol0ktjpbtfv[58] = "cannot be checked against `{}`: unknown architecture `{}`";
const uint8_t gm_srq3d3uf3ufcd[16] = "InstanceDefault";
const uint8_t gm_srs4ljjaijhd2[24] = " lanes with a slice of ";
const uint8_t gm_ss3lpq4se4ir5[5] = "{} *";
const uint8_t gm_ss4e1np28qvnl[11] = " addressed";
const uint8_t gm_ss6cscjfm4jfc[11] = "--location";
const uint8_t gm_ss77f3h3rt6l8[30] = ": return GM_RUN_MAIN(gm_entry";
const uint8_t gm_ss7fs3kpfok5g[10] = "dv_assign";
const uint8_t gm_ss7pu45qp7oic[6] = "<iter";
const uint8_t gm_ss7qhfi2s00na[11] = "<for body>";
const uint8_t gm_ss8fufid8t1o1[32] = "array length {} is out of range";
const uint8_t gm_ss8q42tvppqf5[79] = "invalid integer width in suffix `{}`: widths are 1 to 128 with no leading zero";
const uint8_t gm_ssbpo4qatmvlq[7] = ")0 - (";
const uint8_t gm_ssd6k1tnvttos[15] = "intrinsic @{}\012";
const uint8_t gm_sse9uo3ffn4rj[167] = "static GM_TLS uint8_t gm_gi{};\012static void gm_ginit{}(void);\012static inline uint8_t *gm_ga{}(void) {{ if (!gm_gi{}) {{ gm_gi{} = 1; gm_ginit{}(); }} return gm_g{}; }}\012";
const uint8_t gm_sshj97ls6n4f3[18] = "unmatched closing";
const uint8_t gm_ssittsnqegtmd[16] = "the result of `";
const uint8_t gm_ssmuvuejgvj6b[27] = "` needs a mutable receiver";
const uint8_t gm_ssor6j0m3frue[14] = "(uintptr_t){}";
const uint8_t gm_ssp6molhm7a6p[38] = "after the effects of a `with` handler";
const uint8_t gm_ssqifgr2icd6s[3] = " *";
const uint8_t gm_ssru90kh143sf[57] = "gm_safe_val_load_sb({}, {}, {}, {}, {}.b, {}.c, {}, {});";
const uint8_t gm_st5nnur2j246q[36] = ", line);\012    GM_ST(uint32_t, loc + ";
const uint8_t gm_st8ki5f85lc2j[13] = "StaticAssert";
const uint8_t gm_st9n2vprlv3c1[22] = "`is` on `#soa` slices";
const uint8_t gm_staavgn0someg[56] = "expected a handler, but no handler is declared for `{}`";
const uint8_t gm_stb45mimrpgat[22] = "install handler {} {}";
const uint8_t gm_stdh0kbfgj33k[9] = "` with `";
const uint8_t gm_stidgejoe9ul2[11] = "FsReadLink";
const uint8_t gm_stj03kcg480o9[89] = "(uint64_t)(uint16_t)__builtin_ia32_pmovmskb128(-GM_LD(gm_c16, (uint8_t *){} + {})) << {}";
const uint8_t gm_stk3086jlthon[31] = "((gm_sview){{{}.b, {}.c, {}}})";
const uint8_t gm_stl5olh2jfr0d[40] = "; an array is not a slice: pass `a[..]`";
const uint8_t gm_stnjfufi640fe[200] = "static GM_TLS uint64_t gm_cap_gm_g{};\012static inline gm_sptr gm_ga{}(void) {{ if (!gm_cap_gm_g{}) gm_cap_gm_g{} = gm_safe_reg_tls(&errno, {}); return (gm_sptr){{(uintptr_t)&errno, gm_cap_gm_g{}}}; }}\012";
const uint8_t gm_stq0db711o573[15] = "</blockquote>\012";
const uint8_t gm_su0agms0tqg5k[15] = "{}call {} ({})";
const uint8_t gm_su13ngtdjura3[15] = "(void *)&F.w{}";
const uint8_t gm_su1oqg46rlg2d[10] = "this copy";
const uint8_t gm_su2eceicte7s7[6] = " gm_l";
const uint8_t gm_su5mku12ctc3k[92] = "this compile-time evaluation calls `{}`, which depends on it; the cycle cannot be evaluated";
const uint8_t gm_su7ofilkdis5t[12] = "{} = F.w{};";
const uint8_t gm_su823o267lacu[103] = ") is no longer available in the repository (a tag moved or history was rewritten\077); run `gamma update ";
const uint8_t gm_su8dibgnmpcpa[42] = "effects without a handler at compile time";
const uint8_t gm_sua01pcqp9hid[29] = ") : (size_t)__builtin_clzll(";
const uint8_t gm_suaek0bfou9a6[14] = "GM_ROUNDEVEN(";
const uint8_t gm_suctpm7bivu2g[48] = "`@bswap` needs an integer of whole bytes, not `";
const uint8_t gm_sudt5i80tm2k2[121] = "both sides of `and` must fail the same way: `{}` and `{}` are error types neither of which lifts into the other (\302\24710.6)";
const uint8_t gm_sue26fe85rntf[5] = "note";
const uint8_t gm_sueub9r3m6fh4[39] = "(gm_node *cx, gm_sptr d, uintptr_t n, ";
const uint8_t gm_sufil5dud65av[62] = "if (!{}) gm_trap(\"no handler installed for effect `{}`\", {});";
const uint8_t gm_sujipgkhb2fih[8] = "`, but ";
const uint8_t gm_sulfrs2bmdlu2[6] = "Child";
const uint8_t gm_sumukbecpe78i[25] = "gm_safe_cstr_len({}, {})";
const uint8_t gm_suno9ilftpfht[12] = "net_connect";
const uint8_t gm_suor7sr2pkoei[12] = "__typeof__(";
const uint8_t gm_sus38q16nfojv[7] = "soa {}";
const uint8_t gm_sut5kfu0n4de9[5] = " {} ";
const uint8_t gm_sv10m8g115ng3[59] = "` is a variable, so its value is not known at compile time";
const uint8_t gm_sv3d9namfmaua[9] = "{} *ptr;";
const uint8_t gm_sv61f25m0b9gs[4] = "lib";
const uint8_t gm_sv89ta651gq7u[20] = "#define F (*gm_Fp)\012";
const uint8_t gm_svaet5ugb1fj3[22] = "0x7fffffffffffffffull";
const uint8_t gm_svdi2pk0uienp[45] = "a tuple pattern needs a tuple, but this is `";
const uint8_t gm_svegu6hi5aibp[40] = "`---` requires a plain-data type, but `";
const uint8_t gm_svghvlr5om8a6[29] = "memcpy(&{}, a{}, sizeof {});";
const uint8_t gm_svjma6m3jtkda[144] = "`.{}` rounds a float; an integer converts with `.to(T)`, which traps if the value does not fit, or `.wrap(T)`, which keeps the low bits (\302\2476.6)";
const uint8_t gm_svl5ddjf64ul7[18] = "(); } return gm_g";
const uint8_t gm_svo5cmtmvr0t5[11] = "` (\302\24711.2)";
const uint8_t gm_svqq3k9j6h1lu[8] = "LaneMax";
const uint8_t gm_svsegvhrrmf7h[18] = "cannot use {}: {}";
const uint8_t gm_svthrqc59hf0v[21] = "function returning `";
const uint8_t gm_svv7om4nubgua[22] = ": \342\200\246)`, or filled: `";
const uint8_t gm_svv9dg17rf923[20] = " = gm_mul_ovf_i128(";
void *const gm_hd3vv13rje3f[] = {(void *)gm_dt3vv13rje3f_0, (void *)gm_dt3vv13rje3f_1};
void *const gm_hd48fi57divu[] = {(void *)gm_dt48fi57divu_0, (void *)gm_dt48fi57divu_1, (void *)gm_dt48fi57divu_2, (void *)gm_dt48fi57divu_3, (void *)gm_dt48fi57divu_4, (void *)gm_dt48fi57divu_5, (void *)gm_dt48fi57divu_6};
void *const gm_hl4b7beg3i9i[] = {(void *)gm_f_for_body_pu3gp6f};
void *const gm_hlbghss76p66_sso7d0d[] = {(void *)gm_f_for_body_nn16jt1_sso7d0d};
void *const gm_hloii8tb6kbo_sso7d0d[] = {(void *)gm_f_for_body_h9in7ki_sso7d0d};
void *const gm_hlps9tihqmhg[] = {(void *)gm_f_for_body_5cjd9cq};
