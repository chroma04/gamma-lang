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
    GM_CAP_FOREIGN  = 1u << 7,  /* memory of C, of unknown extent: the one capability they share */
    GM_CAP_FREED    = 1u << 8,
    GM_CAP_SHARED   = 1u << 9,  /* a STACK or TLS capability that another thread has used */
    GM_CAP_EXPOSED  = 1u << 10, /* C has been given its address (gm_safe_expose) */
    GM_CAP_IN_C     = 1u << 11, /* a running foreign call may be moving the pointers it holds */
    GM_CAP_LENT     = 1u << 12, /* in use as a fiber's stack (freestanding) */
    GM_CAP_ROOM     = 1u << 13  /* a HEAP block with zeroed room for its shadow after it */
};

typedef struct gm_cap {
    uint64_t gen_flags; /* upper 36 bits: generation; lower 28 bits: GM_CAP_* flags */
    uintptr_t lo;       /* base address (or function entry address for GM_CAP_FUNC) */
    size_t orig_size;   /* original byte length (for diagnostics & aux sizing) */
    size_t r_size;      /* readable byte length (0 if FREED or FUNC) */
    size_t w_size;      /* writable byte length (0 if READONLY, FREED, or FUNC) */
    uint64_t *aux;      /* lazily allocated shadow array of capability handles */
    uint64_t extra;     /* HEAP: the block malloc returned; FUNC: signature hash; STACK, TLS:
                           the thread it belongs to (&gm_safe_me) */
    uintptr_t uses;     /* FUNC: its entry point for Gamma code (`lo` is the one for C);
                           otherwise the number of calls of the system and of C that are
                           using the memory */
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
GM_API gm_sptr gm_safe_heap_remap(gm_sptr p, size_t old_sz, size_t new_sz, size_t align);

static inline gm_sptr gm_safe_ptr_add(gm_sptr p, uintptr_t n) { return (gm_sptr){p.ptr + n, p.cap}; }
static inline gm_sptr gm_safe_ptr_tag(gm_sptr p) { return (gm_sptr){p.ptr | GM_PTR_TAG_BIT, p.cap}; }
static inline gm_sptr gm_safe_ptr_untag(gm_sptr p) { return (gm_sptr){p.ptr & ~GM_PTR_TAG_BIT, p.cap}; }
static inline bool gm_safe_ptr_tagged(gm_sptr p) { return (p.ptr & GM_PTR_TAG_BIT) != 0; }
static inline gm_sptr gm_safe_int_to_ptr(uintptr_t n) { return (gm_sptr){n, 0}; }

#ifdef GM_SAFE_THREADS
/* What the runtime knows of a thread that runs Gamma code. */
typedef struct gm_safe_thread gm_safe_thread;
typedef struct { uint32_t idx; void *payload; uint64_t *aux; size_t bytes; } gm_safe_retired;
typedef struct gm_safe_batch gm_safe_batch;
#define GM_SAFE_BATCH 64
#define GM_SAFE_IDX_CACHE 128
struct gm_safe_thread {
    uint64_t epoch;                 /* the last epoch it has seen; 0 while it uses no memory */
    gm_safe_thread *next, *prev;    /* the registered threads (guarded by gm_rt_lock) */
    bool registered;
    uint32_t nfree;
    uint32_t free[GM_SAFE_IDX_CACHE];       /* indices to reuse */
    size_t nretired, retired_bytes;
    gm_safe_retired retired[GM_SAFE_BATCH]; /* freed, not in a batch yet */
    gm_safe_batch *batches, *batches_end;   /* waiting for other threads, oldest first */
    size_t nbatches, batch_bytes;
};
GM_API_VAR GM_TLS gm_safe_thread gm_safe_me;
GM_API_VAR int gm_safe_waiting;     /* some freed memory waits for the threads to go on */
GM_API void gm_safe_quiesce(void);
/* At the head of every loop and function: the thread is in the middle of no access. */
#define GM_SAFE_POLL() do { if (__builtin_expect(GM_SAFE_LOAD(&gm_safe_waiting, __ATOMIC_RELAXED) != 0, 0)) gm_safe_quiesce(); } while (0)
GM_API void gm_safe_share(gm_cap *c, gm_sptr p, size_t len, bool write, const char *file, uint32_t line, uint32_t col);
/* Another thread's local: that thread must wait for this one before its frame goes. */
#define GM_SAFE_SHARE(c, gf, p, len, write, file, line, col) \
    do { if (__builtin_expect(((gf) & GM_CAP_SHARED) == 0 && (c)->extra != (uint64_t)(uintptr_t)&gm_safe_me, 0)) gm_safe_share(c, p, len, write, file, line, col); } while (0)
#else
#define GM_SAFE_POLL() ((void)0)
#define GM_SAFE_SHARE(c, gf, p, len, write, file, line, col) ((void)0)
#endif

#ifdef GM_FREESTANDING
/* Whether an access to memory of which some is a fiber's stack is to the rest of it. */
GM_API bool gm_safe_unlent(gm_cap *c, uintptr_t a, size_t len);
#define GM_SAFE_UNLENT(c, gf, p, len) (((gf) & GM_CAP_LENT) != 0 && gm_safe_unlent(c, (p).ptr, len))
#else
#define GM_SAFE_UNLENT(c, gf, p, len) false
#endif

/* n elements of `size` bytes; the largest size, which no allocation has, if that overflows. */
static inline size_t gm_safe_bytes(uint64_t n, size_t size) {
    size_t r;
    return __builtin_mul_overflow(n, size, &r) ? SIZE_MAX : r;
}

/* Memory of C has no shadow: what a pointer there may access is found from its address. */
static inline bool gm_safe_is_foreign(gm_sptr p) { return p.cap == GM_SAFE_FOREIGN_CAP; }
/* While a foreign call that may be moving the pointers of `c` runs (we are in a callback). */
#define GM_SAFE_IN_C(c) __builtin_expect((GM_SAFE_LOAD(&(c)->gen_flags, __ATOMIC_RELAXED) & GM_CAP_IN_C) != 0, 0)

/* The shadow of `c`, made if it has none; NULL for memory of C. */
static inline uint64_t *gm_safe_ensure_aux(gm_cap *c) {
    uint64_t *a = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    return __builtin_expect(a != NULL, 1) ? a : gm_safe_alloc_aux(c);
}

/* Every access goes through these. A compiler that is left to choose stops inlining them in
   a function with many accesses, and then nothing about the pointer stays in registers. */
#define GM_SAFE_ACCESS static inline __attribute__((always_inline))

GM_SAFE_ACCESS gm_cap *gm_safe_check_r(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) {
    uint64_t h = p.cap;
    if (__builtin_expect(h == 0, 0)) gm_safe_trap_null(p.ptr, file, line, col);
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = GM_CAP_AT(idx);
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (__builtin_expect(((gf ^ (h & GM_CAP_GEN_MASK)) & (GM_CAP_GEN_MASK | GM_CAP_STACK | GM_CAP_TLS)) != 0, 0)) {
        if (((gf ^ h) & GM_CAP_GEN_MASK) != 0) gm_safe_trap_uaf(p, len, false, file, line, col);
        GM_SAFE_SHARE(c, gf, p, len, false, file, line, col);
    }
    uintptr_t off = p.ptr - c->lo;
    size_t sz = GM_SAFE_LOAD(&c->r_size, __ATOMIC_RELAXED);
    if (__builtin_expect(off > sz || len > sz - off || (len == 0 && (gf & (GM_CAP_FREED | GM_CAP_FUNC)) != 0), 0) && !GM_SAFE_UNLENT(c, gf, p, len))
        gm_safe_trap_oob(p, c, len, false, file, line, col);
    return c;
}

GM_SAFE_ACCESS gm_cap *gm_safe_check_w(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) {
    uint64_t h = p.cap;
    if (__builtin_expect(h == 0, 0)) gm_safe_trap_null(p.ptr, file, line, col);
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = GM_CAP_AT(idx);
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (__builtin_expect(((gf ^ (h & GM_CAP_GEN_MASK)) & (GM_CAP_GEN_MASK | GM_CAP_STACK | GM_CAP_TLS)) != 0, 0)) {
        if (((gf ^ h) & GM_CAP_GEN_MASK) != 0) gm_safe_trap_uaf(p, len, true, file, line, col);
        GM_SAFE_SHARE(c, gf, p, len, true, file, line, col);
    }
    uintptr_t off = p.ptr - c->lo;
    size_t sz = GM_SAFE_LOAD(&c->w_size, __ATOMIC_RELAXED);
    if (__builtin_expect(off > sz || len > sz - off || (len == 0 && (gf & (GM_CAP_FREED | GM_CAP_FUNC | GM_CAP_READONLY)) != 0), 0) && !GM_SAFE_UNLENT(c, gf, p, len))
        gm_safe_trap_oob(p, c, len, true, file, line, col);
    return c;
}

/* Checks memory that something other than a store of the program is about to fill with bytes
 * that are no pointers. */
static inline void gm_safe_check_out(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_w(p, len, file, line, col);
    uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    if (aux != NULL) gm_safe_clear_aux(aux, (size_t)(p.ptr - c->lo), len);
}

static inline void *gm_safe_check_fn(gm_sptr p, uint64_t expected_sig, const char *file, uint32_t line, uint32_t col) {
    uint64_t h = p.cap;
    if (__builtin_expect(h == 0, 0)) gm_safe_trap_fn(p, "null or forged function pointer", file, line, col);
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = GM_CAP_AT(idx);
    uint64_t gf = GM_SAFE_LOAD(&c->gen_flags, __ATOMIC_ACQUIRE);
    if (__builtin_expect(((gf ^ h) & GM_CAP_GEN_MASK) != 0 || (gf & GM_CAP_FUNC) == 0, 0))
        gm_safe_trap_fn(p, "pointer is not a function capability", file, line, col);
    uintptr_t addr = p.ptr & ~GM_PTR_TAG_BIT;
    if (__builtin_expect(addr != (c->lo & ~GM_PTR_TAG_BIT), 0))
        gm_safe_trap_fn(p, "address does not match function entry point", file, line, col);
    if (__builtin_expect(expected_sig != 0 && c->extra != 0 && c->extra != expected_sig, 0))
        gm_safe_trap_fn(p, "function signature mismatch", file, line, col);
    return (void *)c->uses;
}

GM_SAFE_ACCESS gm_sptr gm_safe_load_ptr(gm_sptr src, const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_r(src, sizeof(uintptr_t), file, line, col);
    uintptr_t v;
    size_t off = (size_t)(src.ptr - c->lo);
    if ((src.ptr & (sizeof(uintptr_t) - 1)) == 0) {
        v = GM_SAFE_LOAD((const uintptr_t *)src.ptr, __ATOMIC_RELAXED);
    } else {
        memcpy(&v, (const void *)src.ptr, sizeof v);
    }
    uint64_t cap = 0;
    if (__builtin_expect((off & (sizeof(uintptr_t) - 1)) == 0, 1)) {
        if (GM_SAFE_IN_C(c)) gm_safe_ffi_sync(c, off, sizeof(uintptr_t));
        uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
        if (__builtin_expect(aux != NULL, 1)) cap = GM_SAFE_LOAD(&aux[off / sizeof(uintptr_t)], __ATOMIC_RELAXED);
    }
    if (__builtin_expect(gm_safe_is_foreign(src), 0)) return gm_safe_from_c((void *)v, NULL, 0);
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
            uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
            if (aux != NULL) GM_SAFE_STORE(&aux[off / sizeof(uintptr_t)], 0ULL, __ATOMIC_RELAXED);
        }
    } else {
        uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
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
    uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    if (__builtin_expect(aux != NULL, 0)) gm_safe_clear_aux(aux, (size_t)(dst.ptr - c->lo), len);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, (size_t)(dst.ptr - c->lo), len);
}

static inline void gm_safe_memset(gm_sptr dst, int val, size_t len, const char *file, uint32_t line, uint32_t col) {
    if (len == 0) return;
    gm_cap *c = gm_safe_check_w(dst, len, file, line, col);
    memset((void *)dst.ptr, val, len);
    uint64_t *aux = GM_SAFE_LOAD(&c->aux, __ATOMIC_ACQUIRE);
    if (__builtin_expect(aux != NULL, 0)) gm_safe_clear_aux(aux, (size_t)(dst.ptr - c->lo), len);
    if (GM_SAFE_IN_C(c)) gm_safe_ffi_stored(c, (size_t)(dst.ptr - c->lo), len);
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
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { uint8_t a[8]; } gm_t2doi72kmmlil;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; } gm_tkpb4kplftgaa;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { uint64_t f0; uint64_t f1; gm_t2lqu8jsj511d f2; uint64_t f3; uint64_t f4; } gm_t1hfnlc9mhrjq;
_Static_assert(sizeof(gm_t2doi72kmmlil) == 8 && _Alignof(gm_t2doi72kmmlil) == 1 && offsetof(gm_t2doi72kmmlil, a) == 0, "layout of `[8]u8`");
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { uint64_t f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_t617vr72bd7b3;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(u64, u64, u64, u64)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_ttovhfee8mf28 f0; uint8_t f1; uint8_t pe[3]; } gm_tg5lql6itufk7;
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; } gm_tgbgti82mf879;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { uint64_t f0; uint64_t f1; gm_t9qkh0rsooc8d f2; uint8_t f3; uint8_t pe[6]; } gm_tilak255t5m34;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tkpb4kplftgaa) == 24 && _Alignof(gm_tkpb4kplftgaa) == 8 && offsetof(gm_tkpb4kplftgaa, f0) == 0 && offsetof(gm_tkpb4kplftgaa, f1) == 8 && offsetof(gm_tkpb4kplftgaa, f2) == 16, "layout of `(u64, u64, u64)`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; uint8_t v1; } f1; } gm_t1ec8br9ddkav;
_Static_assert(sizeof(gm_t1hfnlc9mhrjq) == 48 && _Alignof(gm_t1hfnlc9mhrjq) == 8 && offsetof(gm_t1hfnlc9mhrjq, f0) == 0 && offsetof(gm_t1hfnlc9mhrjq, f1) == 8 && offsetof(gm_t1hfnlc9mhrjq, f2) == 16 && offsetof(gm_t1hfnlc9mhrjq, f3) == 32 && offsetof(gm_t1hfnlc9mhrjq, f4) == 40, "layout of `AllocTag`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t617vr72bd7b3) == 16 && _Alignof(gm_t617vr72bd7b3) == 8 && offsetof(gm_t617vr72bd7b3, f0) == 0 && offsetof(gm_t617vr72bd7b3, f1) == 8, "layout of `DirEntry`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; } f1; } gm_tcfa6l7reoosn;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; gm_b16_8 v1; } f1; } gm_td0ept12e7q8b;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tg5lql6itufk7) == 12 && _Alignof(gm_tg5lql6itufk7) == 4 && offsetof(gm_tg5lql6itufk7, f0) == 0 && offsetof(gm_tg5lql6itufk7, f1) == 8, "layout of `?(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_tgbgti82mf879) == 32 && _Alignof(gm_tgbgti82mf879) == 8 && offsetof(gm_tgbgti82mf879, f0) == 0 && offsetof(gm_tgbgti82mf879, f1) == 16 && offsetof(gm_tgbgti82mf879, f2) == 24, "layout of `PayloadUnion`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tilak255t5m34) == 24 && _Alignof(gm_tilak255t5m34) == 8 && offsetof(gm_tilak255t5m34, f0) == 0 && offsetof(gm_tilak255t5m34, f1) == 8 && offsetof(gm_tilak255t5m34, f2) == 16 && offsetof(gm_tilak255t5m34, f3) == 17, "layout of `(base: u64, size: u64, kind: AllocKind, live: bool)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
typedef struct { gm_t1hfnlc9mhrjq f0; uint8_t f1; uint8_t pe[7]; } gm_tm7c53s68971m;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t2lqu8jsj511d v0; gm_t617vr72bd7b3 v1; gm_t66j1im9ip128 v2; gm_t2lqu8jsj511d v3; uint64_t v4; gm_t617vr72bd7b3 v5; } f1; } gm_tpekhfs32op0f;
typedef struct { gm_tilak255t5m34 f0; uint8_t f1; uint8_t pe[7]; } gm_tqvpud5umqqp1;
_Static_assert(sizeof(gm_t1ec8br9ddkav) == 32 && _Alignof(gm_t1ec8br9ddkav) == 8 && offsetof(gm_t1ec8br9ddkav, f0) == 0 && offsetof(gm_t1ec8br9ddkav, f1) == 8, "layout of `Flow!bool`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tpekhfs32op0f v0; uint64_t v1; } f1; } gm_t3j6egd6cfnk5;
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tpekhfs32op0f v0; gm_b16_8 v1; } f1; } gm_t934k1j7u70ct;
_Static_assert(sizeof(gm_tcfa6l7reoosn) == 32 && _Alignof(gm_tcfa6l7reoosn) == 8 && offsetof(gm_tcfa6l7reoosn, f0) == 0 && offsetof(gm_tcfa6l7reoosn, f1) == 8, "layout of `Flow!()`");
_Static_assert(sizeof(gm_td0ept12e7q8b) == 32 && _Alignof(gm_td0ept12e7q8b) == 8 && offsetof(gm_td0ept12e7q8b, f0) == 0 && offsetof(gm_td0ept12e7q8b, f1) == 8, "layout of `Flow!string`");
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tpekhfs32op0f v0; } f1; } gm_tgfdnufetdnfc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tm7c53s68971m) == 56 && _Alignof(gm_tm7c53s68971m) == 8 && offsetof(gm_tm7c53s68971m, f0) == 0 && offsetof(gm_tm7c53s68971m, f1) == 48, "layout of `?AllocTag`");
_Static_assert(sizeof(gm_tpekhfs32op0f) == 40 && _Alignof(gm_tpekhfs32op0f) == 8 && offsetof(gm_tpekhfs32op0f, f0) == 0 && offsetof(gm_tpekhfs32op0f, f1) == 8, "layout of `MemError`");
_Static_assert(sizeof(gm_tqvpud5umqqp1) == 32 && _Alignof(gm_tqvpud5umqqp1) == 8 && offsetof(gm_tqvpud5umqqp1, f0) == 0 && offsetof(gm_tqvpud5umqqp1, f1) == 24, "layout of `?(base: u64, size: u64, kind: AllocKind, live: bool)`");
_Static_assert(sizeof(gm_t3j6egd6cfnk5) == 48 && _Alignof(gm_t3j6egd6cfnk5) == 8 && offsetof(gm_t3j6egd6cfnk5, f0) == 0 && offsetof(gm_t3j6egd6cfnk5, f1) == 8, "layout of `MemError!u64`");
_Static_assert(sizeof(gm_t934k1j7u70ct) == 48 && _Alignof(gm_t934k1j7u70ct) == 8 && offsetof(gm_t934k1j7u70ct, f0) == 0 && offsetof(gm_t934k1j7u70ct, f1) == 8, "layout of `MemError![]u8`");
_Static_assert(sizeof(gm_tgfdnufetdnfc) == 48 && _Alignof(gm_tgfdnufetdnfc) == 8 && offsetof(gm_tgfdnufetdnfc, f0) == 0 && offsetof(gm_tgfdnufetdnfc, f1) == 8, "layout of `MemError!()`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
struct gm_fr_align_15fjgq1 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_aligned_q6sor4h {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_copy_from_f7j6p05 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_fast_23em7sv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fill_abmf5g5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_37g0gks {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bv13gdl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e7344u2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_jc3ftg7 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_p0ej7hu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_u3ioj90 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_unbcnc5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_get_u64_tgpb2vh {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_kind_htv6093 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_mem_trap_ecogko0 {
    gm_frame h;
    gm_tpekhfs32op0f l2; /* e */
    gm_t76123gfet73g ret;
};
struct gm_fr_memory_builtin_9s47dk8 {
    gm_frame h;
    gm_t1hfnlc9mhrjq l22; /* tag */
    gm_tpekhfs32op0f l39; /* e */
    gm_tpekhfs32op0f l42; /* e */
    gm_tpekhfs32op0f l45; /* e */
    gm_tcfa6l7reoosn ret;
};
struct gm_fr_ptr_of_b77b4c9 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_put_ptr_188p3mm {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_put_u64_irp77r2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rd_word_8flcq6o {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_read_u6r4vns {
    gm_frame h;
    gm_t934k1j7u70ct ret;
};
struct gm_fr_tag_site_msl07u1 {
    gm_frame h;
    gm_tpekhfs32op0f l5; /* e */
    gm_td0ept12e7q8b ret;
};
struct gm_fr_tmp_8k6u9c9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_view_qalkbv1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_wr_word_npte9fs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_write_view_pebit6h {
    gm_frame h;
    gm_t934k1j7u70ct ret;
};
inline __attribute__((aligned(4))) uint64_t gm_f_align_15fjgq1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_aligned_q6sor4h(uint64_t a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_alloc_bfo8187(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2, gm_t9qkh0rsooc8d a3, uint8_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_describe_t62jhnt(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) void gm_f_equal_e5vf82h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2, gm_b16_8 a3, gm_b16_8 a4);
inline __attribute__((aligned(4))) uint8_t gm_f_fast_23em7sv(void * a0);
__attribute__((aligned(4))) void gm_f_fault_u31b92l(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3, uint8_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_fill_abmf5g5(gm_b16_8 a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_37g0gks(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bv13gdl(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e7344u2(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fja4j2u(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ig8f8pl(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jc3ftg7(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ej7hu(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_q33vns6(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u3ioj90(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_unbcnc5(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_get_hd4d6j0(void *gm_out, void * a0, uint64_t a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_int_pg7p4gc(void * a0, gm_csguankko4lmhd a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_get_uint_bq8c4b7(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tg5lql6itufk7 gm_f_int_info_ulcevdv(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_kill_3kcavfd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_load_at_6u81jcc(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2, uint64_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_make_some_tvb9ubk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_mem_message_e0go901(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_mem_trap_ecogko0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2);
__attribute__((aligned(4))) void gm_f_memory_builtin_9s47dk8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_b16_8 a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6);
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_64ej4om(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, const void * a2);
inline __attribute__((aligned(4))) void gm_f_put_ptr_188p3mm(void * a0, gm_b16_8 a1, uint64_t a2);
inline __attribute__((aligned(4))) void gm_f_put_u64_irp77r2(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_put_uint_cddin99(void * a0, gm_b16_8 a1, unsigned __int128 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_read_u6r4vns(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_remove_gjirbtf(void *gm_out, void * a0, uint64_t a1);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_slice_parts_1se5hu4(void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_store_at_ktabiji(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, uint64_t a2, uint64_t a3, gm_b16_8 a4);
__attribute__((aligned(4))) void gm_f_tag_site_msl07u1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t2lqu8jsj511d a2, uint64_t a3, uint64_t a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((noinline)) gm_b16_8 gm_f_tmp_next_dalgo1f(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_trap_qh84l9d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_write_5gub0ul(void *gm_out, void * a0, uint64_t a1, gm_b16_8 a2, uint64_t a3);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_write_view_pebit6h(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3);
extern const uint8_t gm_s0ugop4l95o1j[6];
extern const uint8_t gm_s1gjt02j7um1i[37];
extern const uint8_t gm_s2qp8mqi0c2le[48];
extern const uint8_t gm_s76i8mdsri6em[70];
extern const uint8_t gm_s7j165k7b6shl[32];
extern const uint8_t gm_s8pst1ovjhtbk[71];
extern const uint8_t gm_sdv3b0kjlrdl2[46];
extern const uint8_t gm_sgooul7ab8sa1[65];
extern const uint8_t gm_sm884rqp4fp7u[68];
extern const uint8_t gm_so94vinsu4uib[50];
extern const uint8_t gm_sp0ag7curvl4o[42];
extern const uint8_t gm_sqfrv3g5v9m2n[5];
extern const uint8_t gm_sqofr58g480ri[39];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcc24pnihhgkug[];
extern const char gm_srccp2mbkjs1vn4[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcnqtpfma6qe4a[];
extern const char gm_srcpit8mdn0781q[];
extern const char gm_srcq7ohh8h77bn7[];
extern const uint8_t gm_sukbpodfceoe1[9];
extern const gm_tmpl gm_tpl4bpbmadpmu1i;
extern const gm_tmpl gm_tpl5prdhjdrg194;
extern const gm_tmpl gm_tplcein5d5pq2cs;
extern const gm_tmpl gm_tple7ukme0qchh6;
extern const gm_tmpl gm_tplf3e41f3siie3;
extern const gm_tmpl gm_tpllhk8pmjfso1j;
extern const gm_tmpl gm_tplrgo7romk0g20;
inline __attribute__((aligned(4))) uint64_t gm_f_align_15fjgq1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_align_15fjgq1 F;
    void * gm_l0; /* m */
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
    uint64_t t5 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint8_t gm_f_aligned_q6sor4h(uint64_t a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_aligned_q6sor4h F;
    uint64_t gm_l0; /* addr */
    uint64_t gm_l1; /* align */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    uint8_t t3 = (t2 <= ((uint64_t)1ULL));
    if (t3) {
        F.ret = ((uint8_t)1);
        goto gm_fret;
    }
    uint64_t t4 = gm_l1;
    uint64_t t5 = gm_l1;
    uint64_t x8 = t5;
    uint64_t r6 = (uint64_t)(x8 - ((uint64_t)1ULL)); bool o7 = r6 > x8;
    if (o7) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 200, 17);
    uint64_t t9 = r6;
    uint64_t t10 = (uint64_t)(t4 & t9);
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        uint64_t t12 = gm_l0;
        uint64_t t13 = gm_l1;
        uint64_t x16 = t13;
        uint64_t r14 = (uint64_t)(x16 - ((uint64_t)1ULL)); bool o15 = r14 > x16;
        if (o15) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 200, 50);
        uint64_t t17 = r14;
        uint64_t t18 = (uint64_t)(t12 & t17);
        uint8_t t19 = ((t18 == ((uint64_t)0ULL)));
        F.ret = t19;
        goto gm_fret;
    }
    uint64_t t20 = gm_l0;
    uint64_t t21 = gm_l1;
    if (t21 == 0) gm_trap("division by zero", gm_srcq7ohh8h77bn7, 201, 5);
    uint64_t t22 = (uint64_t)(t20 % t21);
    uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
    F.ret = t23;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_copy_from_f7j6p05(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_copy_from_f7j6p05 F;
    gm_b16_8 gm_l0; /* s */
    gm_b16_8 gm_l1; /* src */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t4 = ((t2 == t3));
        if (t4) {
        } else {
            gm_b16_8 t5;
            GM_ST(void *, (uint8_t *)&t5, (void *)(gm_sqofr58g480ri));
            GM_ST(uintptr_t, (uint8_t *)&t5 + 8, (uintptr_t)(38));
            { gm_buf mb = {0}; size_t ml = GM_LD(uintptr_t, ((uint8_t *)&t5) + 8); const uint8_t *mp = GM_LD(void *, ((uint8_t *)&t5)); if (ml == 16 && memcmp(mp, "assertion failed", 16) == 0) gm_buf_push(&mb, mp, ml); else { gm_buf_push(&mb, "assertion failed: ", 18); gm_buf_push(&mb, mp, ml); } gm_trap_bytes(mb.data, mb.len, gm_srcc24pnihhgkug, 24, 5); }
        }
    }
    gm_b16_8 t6 = gm_l0;
    gm_b16_8 t7 = gm_l1;
    if (GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t6)), GM_LD(void *, ((uint8_t *)&t7)), GM_LD(uintptr_t, ((uint8_t *)&t6) + 8) * 1);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) uint8_t gm_f_fast_23em7sv(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fast_23em7sv F;
    void * gm_l0; /* m */
    GM_STACK_CHECK_SHALLOW(&F, 22u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t2) + 16));
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t5 = (uint8_t)((t4 == ((uint8_t)3ULL)));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)3ULL));
    F.ret = t5;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_37g0gks(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_37g0gks F;
    gm_tgbgti82mf879 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_so94vinsu4uib));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(49));
    gm_b16_8 t3 = gm_f_format_fja4j2u((void *)NULL, cx, NULL, &(*(gm_tgbgti82mf879 *)((uint8_t *)a0)), ((void *)&gm_tpllhk8pmjfso1j), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bv13gdl(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_bv13gdl F;
    gm_tgbgti82mf879 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sukbpodfceoe1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(8));
    gm_b16_8 t3 = gm_f_format_fja4j2u((void *)NULL, cx, NULL, &(*(gm_tgbgti82mf879 *)((uint8_t *)a0)), ((void *)&gm_tpl4bpbmadpmu1i), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e7344u2(void *env, gm_node *cx, gm_node *inst, gm_t2lqu8jsj511d a0) {
    struct gm_fr_format_e7344u2 F;
    gm_t2lqu8jsj511d gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t2lqu8jsj511d t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s76i8mdsri6em));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(69));
    gm_b16_8 t4 = gm_f_format_ig8f8pl((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5prdhjdrg194), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_jc3ftg7(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_jc3ftg7 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdv3b0kjlrdl2));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(45));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplrgo7romk0g20), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_p0ej7hu(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_p0ej7hu F;
    gm_tkpb4kplftgaa gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sgooul7ab8sa1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(64));
    gm_b16_8 t3 = gm_f_format_q33vns6((void *)NULL, cx, NULL, &(*(gm_tkpb4kplftgaa *)((uint8_t *)a0)), ((void *)&gm_tplf3e41f3siie3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u3ioj90(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_u3ioj90 F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s7j165k7b6shl));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(31));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tple7ukme0qchh6), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_unbcnc5(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_unbcnc5 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sm884rqp4fp7u));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(67));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplcein5d5pq2cs), t2);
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
inline __attribute__((aligned(4))) uint64_t gm_f_get_u64_tgpb2vh(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_u64_tgpb2vh F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t gm_l2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_f_rd_word_8flcq6o(t4, t5);
        gm_l2 = t6;
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        unsigned __int128 t9 = gm_f_get_uint_bq8c4b7(t7, t8);
        uint64_t t10 = (uint64_t)t9;
        gm_l2 = t10;
    }
    uint64_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_kind_htv6093 F;
    void * gm_l0; /* m */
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
inline __attribute__((aligned(4))) void gm_f_mem_trap_ecogko0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, const void * a2) {
    struct gm_fr_mem_trap_ecogko0 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_b16_8 t4 = gm_f_mem_message_e0go901((void *)NULL, cx, NULL, &(*(gm_tpekhfs32op0f *)((uint8_t *)a2)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_trap_qh84l9d((void *)&(*(gm_t76123gfet73g *)gm_out), (void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) uint64_t gm_f_ptr_of_b77b4c9(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_of_b77b4c9 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    GM_STACK_CHECK(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 104));
    uint64_t t7 = gm_f_us_cuv01fp(t6);
    uint64_t t8 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t4) gm_trap_slice(t8, t9, t4, gm_srcnqtpfma6qe4a, 104, 68);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    uint64_t t12 = gm_f_get_u64_tgpb2vh(t2, t11);
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_put_ptr_188p3mm(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_put_ptr_188p3mm F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* addr */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)&gm_l1));
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t5) + 104));
    uint64_t t7 = gm_f_us_cuv01fp(t6);
    uint64_t t8 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t9 = (uintptr_t)t7;
    if (t8 > t9 || t9 > (uintptr_t)t4) gm_trap_slice(t8, t9, t4, gm_srcnqtpfma6qe4a, 106, 67);
    uint64_t t10 = ((uintptr_t)t7) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t11;
    GM_ST(void *, (uint8_t *)&t11, (void *)(((uint8_t *)t3 + (uintptr_t)((uint64_t)0ULL) * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t11 + 8, (uintptr_t)(t10));
    uint64_t t12 = gm_l2;
    gm_f_put_u64_irp77r2(t2, t11, t12);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_put_u64_irp77r2(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_put_u64_irp77r2 F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t3 = (t2 <= ((uint64_t)8ULL));
    if (t3) {
        void * t4 = gm_l0;
        gm_b16_8 t5 = gm_l1;
        uint64_t t6 = gm_l2;
        gm_f_wr_word_npte9fs(t4, t5, t6);
    } else {
        void * t7 = gm_l0;
        gm_b16_8 t8 = gm_l1;
        uint64_t t9 = gm_l2;
        unsigned __int128 t10 = (unsigned __int128)t9;
        gm_f_put_uint_cddin99(t7, t8, t10);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_rd_word_8flcq6o(void * a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_rd_word_8flcq6o F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 17));
    if (t3) {
        uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t5 = ((t4 == ((uint64_t)8ULL)));
        if (t5) {
            void * t6 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t7, gm_srcnqtpfma6qe4a, 327, 36);
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t6) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t9 = (uint64_t)t8;
            void * t10 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t11, gm_srcnqtpfma6qe4a, 327, 49);
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t13 = (uint64_t)t12;
            unsigned __int128 n14 = (unsigned __int128)((uint64_t)8ULL);
            if (n14 >= 64) gm_trap_shift((uint64_t)n14, "u64", gm_srcnqtpfma6qe4a, 327, 45);
            uint64_t r15 = (uint64_t)((uint64_t)t13 << (int)n14);
            bool o16 = (uint64_t)(r15 >> (int)n14) != t13;
            if (o16) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 45);
            uint64_t t17 = r15;
            uint64_t t18 = (uint64_t)(t9 | t17);
            void * t19 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t20, gm_srcnqtpfma6qe4a, 327, 68);
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t19) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t22 = (uint64_t)t21;
            unsigned __int128 n23 = (unsigned __int128)((uint64_t)16ULL);
            if (n23 >= 64) gm_trap_shift((uint64_t)n23, "u64", gm_srcnqtpfma6qe4a, 327, 64);
            uint64_t r24 = (uint64_t)((uint64_t)t22 << (int)n23);
            bool o25 = (uint64_t)(r24 >> (int)n23) != t22;
            if (o25) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 64);
            uint64_t t26 = r24;
            uint64_t t27 = (uint64_t)(t18 | t26);
            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t29, gm_srcnqtpfma6qe4a, 327, 88);
            uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)t28) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t31 = (uint64_t)t30;
            unsigned __int128 n32 = (unsigned __int128)((uint64_t)24ULL);
            if (n32 >= 64) gm_trap_shift((uint64_t)n32, "u64", gm_srcnqtpfma6qe4a, 327, 84);
            uint64_t r33 = (uint64_t)((uint64_t)t31 << (int)n32);
            bool o34 = (uint64_t)(r33 >> (int)n32) != t31;
            if (o34) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 84);
            uint64_t t35 = r33;
            uint64_t t36 = (uint64_t)(t27 | t35);
            void * t37 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t38)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t38, gm_srcnqtpfma6qe4a, 327, 108);
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)t37) + (uintptr_t)((uint64_t)4ULL) * 1));
            uint64_t t40 = (uint64_t)t39;
            unsigned __int128 n41 = (unsigned __int128)((uint64_t)32ULL);
            if (n41 >= 64) gm_trap_shift((uint64_t)n41, "u64", gm_srcnqtpfma6qe4a, 327, 104);
            uint64_t r42 = (uint64_t)((uint64_t)t40 << (int)n41);
            bool o43 = (uint64_t)(r42 >> (int)n41) != t40;
            if (o43) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 104);
            uint64_t t44 = r42;
            uint64_t t45 = (uint64_t)(t36 | t44);
            void * t46 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t47, gm_srcnqtpfma6qe4a, 327, 128);
            uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)t46) + (uintptr_t)((uint64_t)5ULL) * 1));
            uint64_t t49 = (uint64_t)t48;
            unsigned __int128 n50 = (unsigned __int128)((uint64_t)40ULL);
            if (n50 >= 64) gm_trap_shift((uint64_t)n50, "u64", gm_srcnqtpfma6qe4a, 327, 124);
            uint64_t r51 = (uint64_t)((uint64_t)t49 << (int)n50);
            bool o52 = (uint64_t)(r51 >> (int)n50) != t49;
            if (o52) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 124);
            uint64_t t53 = r51;
            uint64_t t54 = (uint64_t)(t45 | t53);
            void * t55 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t56 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t56)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t56, gm_srcnqtpfma6qe4a, 327, 148);
            uint8_t t57 = GM_LD(uint8_t, (((uint8_t *)t55) + (uintptr_t)((uint64_t)6ULL) * 1));
            uint64_t t58 = (uint64_t)t57;
            unsigned __int128 n59 = (unsigned __int128)((uint64_t)48ULL);
            if (n59 >= 64) gm_trap_shift((uint64_t)n59, "u64", gm_srcnqtpfma6qe4a, 327, 144);
            uint64_t r60 = (uint64_t)((uint64_t)t58 << (int)n59);
            bool o61 = (uint64_t)(r60 >> (int)n59) != t58;
            if (o61) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 144);
            uint64_t t62 = r60;
            uint64_t t63 = (uint64_t)(t54 | t62);
            void * t64 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t65, gm_srcnqtpfma6qe4a, 327, 168);
            uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)t64) + (uintptr_t)((uint64_t)7ULL) * 1));
            uint64_t t67 = (uint64_t)t66;
            unsigned __int128 n68 = (unsigned __int128)((uint64_t)56ULL);
            if (n68 >= 64) gm_trap_shift((uint64_t)n68, "u64", gm_srcnqtpfma6qe4a, 327, 164);
            uint64_t r69 = (uint64_t)((uint64_t)t67 << (int)n68);
            bool o70 = (uint64_t)(r69 >> (int)n68) != t67;
            if (o70) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 327, 164);
            uint64_t t71 = r69;
            uint64_t t72 = (uint64_t)(t63 | t71);
            F.ret = t72;
            goto gm_fret;
        }
        uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t74 = ((t73 == ((uint64_t)4ULL)));
        if (t74) {
            void * t75 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t76, gm_srcnqtpfma6qe4a, 328, 36);
            uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t75) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t78 = (uint64_t)t77;
            void * t79 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t80, gm_srcnqtpfma6qe4a, 328, 49);
            uint8_t t81 = GM_LD(uint8_t, (((uint8_t *)t79) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t82 = (uint64_t)t81;
            unsigned __int128 n83 = (unsigned __int128)((uint64_t)8ULL);
            if (n83 >= 64) gm_trap_shift((uint64_t)n83, "u64", gm_srcnqtpfma6qe4a, 328, 45);
            uint64_t r84 = (uint64_t)((uint64_t)t82 << (int)n83);
            bool o85 = (uint64_t)(r84 >> (int)n83) != t82;
            if (o85) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 328, 45);
            uint64_t t86 = r84;
            uint64_t t87 = (uint64_t)(t78 | t86);
            void * t88 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t89)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t89, gm_srcnqtpfma6qe4a, 328, 68);
            uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)t88) + (uintptr_t)((uint64_t)2ULL) * 1));
            uint64_t t91 = (uint64_t)t90;
            unsigned __int128 n92 = (unsigned __int128)((uint64_t)16ULL);
            if (n92 >= 64) gm_trap_shift((uint64_t)n92, "u64", gm_srcnqtpfma6qe4a, 328, 64);
            uint64_t r93 = (uint64_t)((uint64_t)t91 << (int)n92);
            bool o94 = (uint64_t)(r93 >> (int)n92) != t91;
            if (o94) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 328, 64);
            uint64_t t95 = r93;
            uint64_t t96 = (uint64_t)(t87 | t95);
            void * t97 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t98, gm_srcnqtpfma6qe4a, 328, 88);
            uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)t97) + (uintptr_t)((uint64_t)3ULL) * 1));
            uint64_t t100 = (uint64_t)t99;
            unsigned __int128 n101 = (unsigned __int128)((uint64_t)24ULL);
            if (n101 >= 64) gm_trap_shift((uint64_t)n101, "u64", gm_srcnqtpfma6qe4a, 328, 84);
            uint64_t r102 = (uint64_t)((uint64_t)t100 << (int)n101);
            bool o103 = (uint64_t)(r102 >> (int)n101) != t100;
            if (o103) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 328, 84);
            uint64_t t104 = r102;
            uint64_t t105 = (uint64_t)(t96 | t104);
            F.ret = t105;
            goto gm_fret;
        }
        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t107 = ((t106 == ((uint64_t)1ULL)));
        if (t107) {
            void * t108 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t109, gm_srcnqtpfma6qe4a, 329, 36);
            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)t108) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t111 = (uint64_t)t110;
            F.ret = t111;
            goto gm_fret;
        }
        uint64_t t112 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t113 = ((t112 == ((uint64_t)2ULL)));
        if (t113) {
            void * t114 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t115)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t115, gm_srcnqtpfma6qe4a, 330, 36);
            uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t114) + (uintptr_t)((uint64_t)0ULL) * 1));
            uint64_t t117 = (uint64_t)t116;
            void * t118 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t119)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t119, gm_srcnqtpfma6qe4a, 330, 49);
            uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)t118) + (uintptr_t)((uint64_t)1ULL) * 1));
            uint64_t t121 = (uint64_t)t120;
            unsigned __int128 n122 = (unsigned __int128)((uint64_t)8ULL);
            if (n122 >= 64) gm_trap_shift((uint64_t)n122, "u64", gm_srcnqtpfma6qe4a, 330, 45);
            uint64_t r123 = (uint64_t)((uint64_t)t121 << (int)n122);
            bool o124 = (uint64_t)(r123 >> (int)n122) != t121;
            if (o124) gm_trap("integer overflow in `<<`", gm_srcnqtpfma6qe4a, 330, 45);
            uint64_t t125 = r123;
            uint64_t t126 = (uint64_t)(t117 | t125);
            F.ret = t126;
            goto gm_fret;
        }
    }
    void * t127 = gm_l0;
    gm_b16_8 t128 = gm_l1;
    unsigned __int128 t129 = gm_f_get_uint_bq8c4b7(t127, t128);
    uint64_t t130 = (uint64_t)t129;
    F.ret = t130;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_read_u6r4vns(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_read_u6r4vns F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint64_t gm_l3; /* align */
    void * gm_l4; /* p */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l5;
    {
        {
            uint64_t t6 = gm_l2;
            uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = gm_l3;
            uint8_t t9 = (t8 <= ((uint64_t)1ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = gm_f_empty_slice_ijtp9lo();
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t10);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    uint64_t t11 = gm_l1;
    uint64_t t12 = gm_l3;
    uint8_t t13 = gm_f_aligned_q6sor4h(t11, t12);
    if (t13) {
        {
            {
                void * t14 = gm_l0;
                uint64_t t15 = gm_l1;
                uint64_t t16 = gm_l2;
                void * t17 = gm_f_view_qalkbv1(t14, t15, t16, ((uint8_t)0));
                gm_l5 = t17;
                uint8_t t18 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                if (!t18) {
                    goto gm_lb4;
                }
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_l4 = t19;
                void * t20 = gm_l4;
                uint64_t t21 = gm_l2;
                uint64_t t22 = gm_f_us_cuv01fp(t21);
                uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t24);
                goto gm_fdone;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        void * t25 = gm_l0;
        uint64_t t26 = gm_l1;
        uint64_t t27 = gm_l2;
        uint64_t t28 = gm_l3;
        gm_tpekhfs32op0f t29;
        gm_f_fault_u31b92l((void *)&t29, t25, t26, t27, t28, ((uint8_t)0));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 1;
        GM_ST(gm_tpekhfs32op0f, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t29);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b16_8 gm_f_tmp_8k6u9c9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_tmp_8k6u9c9 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* n */
    void * gm_l2; /* sc */
    gm_b16_8 gm_l3; /* chunk */
    uint64_t gm_l4; /* base */
    uint64_t gm_l5; /* top */
    uint64_t gm_l6; /* size */
    gm_b16_8 gm_l7; /* b */
    GM_STACK_CHECK(&F, 524u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 288);
    gm_l2 = t3;
    void * t4 = gm_l2;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t4) + 8));
    void * t7 = gm_l2;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t7) + 40));
    if ((uintptr_t)t8 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t8, t6, gm_srcpit8mdn0781q, 391, 14);
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)t5) + (uintptr_t)t8 * 16));
    gm_l3 = t9;
    void * t10 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t11 = (uintptr_t)t10;
    gm_l4 = t11;
    uint64_t t12 = gm_l4;
    void * t13 = gm_l2;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)t13) + 48));
    uint64_t r15; bool o16 = __builtin_add_overflow(t12, t14, &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 395, 14);
    uint64_t t17 = r15;
    uint64_t r18; bool o19 = __builtin_add_overflow(t17, ((uint64_t)7ULL), &r18);
    if (o19) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 395, 14);
    uint64_t t20 = r18;
    uint64_t t21 = gm_f_us_cuv01fp(((uint64_t)7ULL));
    uint64_t t22 = (uint64_t)~t21;
    uint64_t t23 = (uint64_t)(t20 & t22);
    uint64_t t24 = gm_l4;
    uint64_t x27 = t23;
    uint64_t r25 = (uint64_t)(x27 - t24); bool o26 = r25 > x27;
    if (o26) gm_trap("integer overflow in `-`", gm_srcpit8mdn0781q, 395, 12);
    uint64_t t28 = r25;
    gm_l5 = t28;
    uint64_t t29 = gm_l1;
    uint64_t t30 = gm_f_us_cuv01fp(t29);
    gm_l6 = t30;
    uint64_t t31 = gm_l1;
    uint8_t t32 = ((t31 == ((uint64_t)0ULL)));
    if (t32) {
        gm_l8 = ((uint8_t)1);
    } else {
        uint64_t t33 = gm_l5;
        uint64_t t34 = gm_l6;
        uint64_t r35; bool o36 = __builtin_add_overflow(t33, t34, &r35);
        if (o36) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 397, 18);
        uint64_t t37 = r35;
        uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint8_t t39 = (t37 > t38);
        gm_l8 = t39;
    }
    uint8_t t40 = gm_l8;
    if (t40) {
        void * t41 = gm_l0;
        uint64_t t42 = gm_l1;
        gm_b16_8 t43 = gm_f_tmp_next_dalgo1f((void *)NULL, cx, NULL, t41, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t43;
        goto gm_fret;
    }
    void * t44 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t46 = gm_l5;
    uint64_t t47 = gm_l5;
    uint64_t t48 = gm_l6;
    uint64_t r49; bool o50 = __builtin_add_overflow(t47, t48, &r49);
    if (o50) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 398, 21);
    uint64_t t51 = r49;
    uint64_t t52 = (uintptr_t)t46;
    uint64_t t53 = (uintptr_t)t51;
    if (t52 > t53 || t53 > (uintptr_t)t45) gm_trap_slice(t52, t53, t45, gm_srcpit8mdn0781q, 398, 10);
    uint64_t t54 = ((uintptr_t)t51) - (uintptr_t)t46;
    gm_b16_8 t55;
    GM_ST(void *, (uint8_t *)&t55, (void *)(((uint8_t *)t44 + (uintptr_t)t46 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t55 + 8, (uintptr_t)(t54));
    gm_l7 = t55;
    void * t56 = gm_l2;
    uint64_t t57 = gm_l5;
    uint64_t t58 = gm_l6;
    uint64_t r59; bool o60 = __builtin_add_overflow(t57, t58, &r59);
    if (o60) gm_trap("integer overflow in `+`", gm_srcpit8mdn0781q, 399, 14);
    uint64_t t61 = r59;
    GM_ST(uint64_t, (((uint8_t *)t56) + 48), t61);
    gm_b16_8 t62 = gm_l7;
    gm_f_fill_abmf5g5(t62, ((uint8_t)0ULL));
    gm_b16_8 t63 = gm_l7;
    F.ret = t63;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_us_cuv01fp F;
    uint64_t gm_l0; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    uint64_t t3 = (uint64_t)t2;
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void * gm_f_view_qalkbv1(void * a0, uint64_t a1, uint64_t a2, uint8_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_view_qalkbv1 F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint8_t gm_l3; /* write */
    uint64_t gm_l4; /* p */
    void * gm_l5; /* pg */
    void * gm_l6; /* ss */
    uint64_t gm_l7; /* rel */
    uint64_t gm_l8; /* i */
    void * gm_l9; /* s */
    uint64_t gm_l10; /* off */
    GM_STACK_CHECK_SHALLOW(&F, 514u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 40));
    uint64_t t5 = (uint64_t)((uint64_t)t2 - (uint64_t)t4);
    unsigned __int128 n6 = (unsigned __int128)((uint64_t)12ULL);
    if (n6 >= 64) gm_trap_shift((uint64_t)n6, "u64", gm_srcq7ohh8h77bn7, 209, 10);
    uint64_t t7 = (uint64_t)(t5 >> (int)n6);
    gm_l4 = t7;
    uint64_t t8 = gm_l4;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)t9) + 8));
    uint64_t t11 = (uint64_t)t10;
    uint8_t t12 = (t8 >= t11);
    if (t12) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t13 = gm_l0;
    void * t14 = GM_LD(void *, ((uint8_t *)t13));
    uint64_t t15 = gm_l4;
    uint64_t t16 = gm_f_us_cuv01fp(t15);
    void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 32);
    gm_l5 = t17;
    void * t18 = gm_l5;
    uint8_t t19 = (uint8_t)(GM_LD(void *, ((uint8_t *)t18)) != 0);
    if (t19) {
        void * t20 = GM_LD(void *, ((uint8_t *)t18));
        gm_l6 = t20;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    uint64_t t21 = gm_l1;
    void * t22 = gm_l5;
    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t22) + 8));
    uint64_t x26 = t21;
    uint64_t r24 = (uint64_t)(x26 - t23); bool o25 = r24 > x26;
    if (o25) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 213, 12);
    uint64_t t27 = r24;
    gm_l7 = t27;
    uint64_t t28 = gm_l7;
    void * t29 = gm_l5;
    uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)t29) + 16));
    unsigned __int128 n31 = (unsigned __int128)t30;
    if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcq7ohh8h77bn7, 214, 10);
    uint64_t t32 = (uint64_t)(t28 >> (int)n31);
    gm_l8 = t32;
    void * t33 = gm_l6;
    uint64_t t34 = gm_l8;
    uint64_t t35 = gm_f_us_cuv01fp(t34);
    void * t36 = (void *)(((uint8_t *)t33) + (uintptr_t)t35 * 24);
    gm_l9 = t36;
    uint64_t t37 = gm_l7;
    uint64_t t38 = gm_l8;
    void * t39 = gm_l5;
    uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)t39) + 16));
    unsigned __int128 n41 = (unsigned __int128)t40;
    if (n41 >= 64) gm_trap_shift((uint64_t)n41, "u64", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t r42 = (uint64_t)((uint64_t)t38 << (int)n41);
    bool o43 = (uint64_t)(r42 >> (int)n41) != t38;
    if (o43) gm_trap("integer overflow in `<<`", gm_srcq7ohh8h77bn7, 216, 19);
    uint64_t t44 = r42;
    uint64_t x47 = t37;
    uint64_t r45 = (uint64_t)(x47 - t44); bool o46 = r45 > x47;
    if (o46) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 216, 12);
    uint64_t t48 = r45;
    gm_l10 = t48;
    void * t49 = gm_l9;
    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t49) + 17));
    uint8_t t51 = (uint8_t)!t50;
    if (t51) {
        gm_l13 = ((uint8_t)1);
    } else {
        uint64_t t52 = gm_l2;
        void * t53 = gm_l9;
        uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)t53) + 8));
        uint8_t t55 = (t52 > t54);
        gm_l13 = t55;
    }
    uint8_t t56 = gm_l13;
    if (t56) {
        gm_l12 = ((uint8_t)1);
    } else {
        uint64_t t57 = gm_l10;
        void * t58 = gm_l9;
        uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)t58) + 8));
        uint64_t t60 = gm_l2;
        uint64_t x63 = t59;
        uint64_t r61 = (uint64_t)(x63 - t60); bool o62 = r61 > x63;
        if (o62) gm_trap("integer overflow in `-`", gm_srcq7ohh8h77bn7, 217, 44);
        uint64_t t64 = r61;
        uint8_t t65 = (t57 > t64);
        gm_l12 = t65;
    }
    uint8_t t66 = gm_l12;
    if (t66) {
        gm_l11 = ((uint8_t)1);
    } else {
        uint8_t t67 = gm_l3;
        if (t67) {
            void * t68 = gm_l9;
            uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)t68) + 18));
            uint8_t t70 = (uint8_t)!t69;
            gm_l14 = t70;
        } else {
            gm_l14 = ((uint8_t)0);
        }
        uint8_t t71 = gm_l14;
        gm_l11 = t71;
    }
    uint8_t t72 = gm_l11;
    if (t72) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t73 = gm_l9;
    void * t74 = GM_LD(void *, ((uint8_t *)t73));
    uint64_t t75 = gm_l10;
    uint64_t t76 = gm_f_us_cuv01fp(t75);
    void * t77 = (void *)(((uint8_t *)t74) + (uintptr_t)t76 * 1);
    void * t78 = t77;
    F.ret = t78;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_wr_word_npte9fs(void * a0, gm_b16_8 a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wr_word_npte9fs F;
    void * gm_l0; /* m */
    gm_b16_8 gm_l1; /* b */
    uint64_t gm_l2; /* v */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, (((uint8_t *)t2) + 17));
    if (t3) {
        uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t5 = ((t4 == ((uint64_t)8ULL)));
        if (t5) {
            void * t6 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t7, gm_srcnqtpfma6qe4a, 340, 13);
            uint64_t t8 = gm_l2;
            uint8_t t9 = (uint8_t)t8;
            GM_ST(uint8_t, (((uint8_t *)t6) + (uintptr_t)((uint64_t)0ULL) * 1), t9);
            void * t10 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t11, gm_srcnqtpfma6qe4a, 341, 13);
            uint64_t t12 = gm_l2;
            unsigned __int128 n13 = (unsigned __int128)((uint64_t)8ULL);
            if (n13 >= 64) gm_trap_shift((uint64_t)n13, "u64", gm_srcnqtpfma6qe4a, 341, 21);
            uint64_t t14 = (uint64_t)(t12 >> (int)n13);
            uint8_t t15 = (uint8_t)t14;
            GM_ST(uint8_t, (((uint8_t *)t10) + (uintptr_t)((uint64_t)1ULL) * 1), t15);
            void * t16 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t17, gm_srcnqtpfma6qe4a, 342, 13);
            uint64_t t18 = gm_l2;
            unsigned __int128 n19 = (unsigned __int128)((uint64_t)16ULL);
            if (n19 >= 64) gm_trap_shift((uint64_t)n19, "u64", gm_srcnqtpfma6qe4a, 342, 21);
            uint64_t t20 = (uint64_t)(t18 >> (int)n19);
            uint8_t t21 = (uint8_t)t20;
            GM_ST(uint8_t, (((uint8_t *)t16) + (uintptr_t)((uint64_t)2ULL) * 1), t21);
            void * t22 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t23, gm_srcnqtpfma6qe4a, 343, 13);
            uint64_t t24 = gm_l2;
            unsigned __int128 n25 = (unsigned __int128)((uint64_t)24ULL);
            if (n25 >= 64) gm_trap_shift((uint64_t)n25, "u64", gm_srcnqtpfma6qe4a, 343, 21);
            uint64_t t26 = (uint64_t)(t24 >> (int)n25);
            uint8_t t27 = (uint8_t)t26;
            GM_ST(uint8_t, (((uint8_t *)t22) + (uintptr_t)((uint64_t)3ULL) * 1), t27);
            void * t28 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t29, gm_srcnqtpfma6qe4a, 344, 13);
            uint64_t t30 = gm_l2;
            unsigned __int128 n31 = (unsigned __int128)((uint64_t)32ULL);
            if (n31 >= 64) gm_trap_shift((uint64_t)n31, "u64", gm_srcnqtpfma6qe4a, 344, 21);
            uint64_t t32 = (uint64_t)(t30 >> (int)n31);
            uint8_t t33 = (uint8_t)t32;
            GM_ST(uint8_t, (((uint8_t *)t28) + (uintptr_t)((uint64_t)4ULL) * 1), t33);
            void * t34 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t35, gm_srcnqtpfma6qe4a, 345, 13);
            uint64_t t36 = gm_l2;
            unsigned __int128 n37 = (unsigned __int128)((uint64_t)40ULL);
            if (n37 >= 64) gm_trap_shift((uint64_t)n37, "u64", gm_srcnqtpfma6qe4a, 345, 21);
            uint64_t t38 = (uint64_t)(t36 >> (int)n37);
            uint8_t t39 = (uint8_t)t38;
            GM_ST(uint8_t, (((uint8_t *)t34) + (uintptr_t)((uint64_t)5ULL) * 1), t39);
            void * t40 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)6ULL) >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)((uint64_t)6ULL), t41, gm_srcnqtpfma6qe4a, 346, 13);
            uint64_t t42 = gm_l2;
            unsigned __int128 n43 = (unsigned __int128)((uint64_t)48ULL);
            if (n43 >= 64) gm_trap_shift((uint64_t)n43, "u64", gm_srcnqtpfma6qe4a, 346, 21);
            uint64_t t44 = (uint64_t)(t42 >> (int)n43);
            uint8_t t45 = (uint8_t)t44;
            GM_ST(uint8_t, (((uint8_t *)t40) + (uintptr_t)((uint64_t)6ULL) * 1), t45);
            void * t46 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)7ULL) >= (uintptr_t)(t47)) gm_trap_index((uintptr_t)((uint64_t)7ULL), t47, gm_srcnqtpfma6qe4a, 347, 13);
            uint64_t t48 = gm_l2;
            unsigned __int128 n49 = (unsigned __int128)((uint64_t)56ULL);
            if (n49 >= 64) gm_trap_shift((uint64_t)n49, "u64", gm_srcnqtpfma6qe4a, 347, 21);
            uint64_t t50 = (uint64_t)(t48 >> (int)n49);
            uint8_t t51 = (uint8_t)t50;
            GM_ST(uint8_t, (((uint8_t *)t46) + (uintptr_t)((uint64_t)7ULL) * 1), t51);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t53 = ((t52 == ((uint64_t)1ULL)));
        if (t53) {
            void * t54 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t55, gm_srcnqtpfma6qe4a, 351, 13);
            uint64_t t56 = gm_l2;
            uint8_t t57 = (uint8_t)t56;
            GM_ST(uint8_t, (((uint8_t *)t54) + (uintptr_t)((uint64_t)0ULL) * 1), t57);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint64_t t58 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t59 = ((t58 == ((uint64_t)4ULL)));
        if (t59) {
            void * t60 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t61 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t61)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t61, gm_srcnqtpfma6qe4a, 355, 13);
            uint64_t t62 = gm_l2;
            uint8_t t63 = (uint8_t)t62;
            GM_ST(uint8_t, (((uint8_t *)t60) + (uintptr_t)((uint64_t)0ULL) * 1), t63);
            void * t64 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t65, gm_srcnqtpfma6qe4a, 356, 13);
            uint64_t t66 = gm_l2;
            unsigned __int128 n67 = (unsigned __int128)((uint64_t)8ULL);
            if (n67 >= 64) gm_trap_shift((uint64_t)n67, "u64", gm_srcnqtpfma6qe4a, 356, 21);
            uint64_t t68 = (uint64_t)(t66 >> (int)n67);
            uint8_t t69 = (uint8_t)t68;
            GM_ST(uint8_t, (((uint8_t *)t64) + (uintptr_t)((uint64_t)1ULL) * 1), t69);
            void * t70 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t71, gm_srcnqtpfma6qe4a, 357, 13);
            uint64_t t72 = gm_l2;
            unsigned __int128 n73 = (unsigned __int128)((uint64_t)16ULL);
            if (n73 >= 64) gm_trap_shift((uint64_t)n73, "u64", gm_srcnqtpfma6qe4a, 357, 21);
            uint64_t t74 = (uint64_t)(t72 >> (int)n73);
            uint8_t t75 = (uint8_t)t74;
            GM_ST(uint8_t, (((uint8_t *)t70) + (uintptr_t)((uint64_t)2ULL) * 1), t75);
            void * t76 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t77, gm_srcnqtpfma6qe4a, 358, 13);
            uint64_t t78 = gm_l2;
            unsigned __int128 n79 = (unsigned __int128)((uint64_t)24ULL);
            if (n79 >= 64) gm_trap_shift((uint64_t)n79, "u64", gm_srcnqtpfma6qe4a, 358, 21);
            uint64_t t80 = (uint64_t)(t78 >> (int)n79);
            uint8_t t81 = (uint8_t)t80;
            GM_ST(uint8_t, (((uint8_t *)t76) + (uintptr_t)((uint64_t)3ULL) * 1), t81);
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
    }
    void * t82 = gm_l0;
    gm_b16_8 t83 = gm_l1;
    uint64_t t84 = gm_l2;
    unsigned __int128 t85 = (unsigned __int128)t84;
    gm_f_put_uint_cddin99(t82, t83, t85);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_write_view_pebit6h(void *gm_out, void * a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_write_view_pebit6h F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* addr */
    uint64_t gm_l2; /* len */
    uint64_t gm_l3; /* align */
    void * gm_l4; /* p */
    GM_STACK_CHECK(&F, 260u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l5;
    {
        {
            uint64_t t6 = gm_l2;
            uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
            if (!t7) {
                goto gm_lb2;
            }
            uint64_t t8 = gm_l3;
            uint8_t t9 = (t8 <= ((uint64_t)1ULL));
            if (!t9) {
                goto gm_lb2;
            }
            gm_b16_8 t10 = gm_f_empty_slice_ijtp9lo();
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
            ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t10);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    uint64_t t11 = gm_l1;
    uint64_t t12 = gm_l3;
    uint8_t t13 = gm_f_aligned_q6sor4h(t11, t12);
    if (t13) {
        {
            {
                void * t14 = gm_l0;
                uint64_t t15 = gm_l1;
                uint64_t t16 = gm_l2;
                void * t17 = gm_f_view_qalkbv1(t14, t15, t16, ((uint8_t)1));
                gm_l5 = t17;
                uint8_t t18 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l5)) != 0);
                if (!t18) {
                    goto gm_lb4;
                }
                void * t19 = GM_LD(void *, ((uint8_t *)&gm_l5));
                gm_l4 = t19;
                void * t20 = gm_l4;
                uint64_t t21 = gm_l2;
                uint64_t t22 = gm_f_us_cuv01fp(t21);
                uint64_t t23 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t24;
                GM_ST(void *, (uint8_t *)&t24, (void *)(((uint8_t *)t20 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(t23));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 40, 0);
                ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 0;
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t24);
                goto gm_fdone;
            }
gm_lb4:;
        }
gm_lb3:;
    }
    {
        void * t25 = gm_l0;
        uint64_t t26 = gm_l1;
        uint64_t t27 = gm_l2;
        uint64_t t28 = gm_l3;
        gm_tpekhfs32op0f t29;
        gm_f_fault_u31b92l((void *)&t29, t25, t26, t27, t28, ((uint8_t)1));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out))[0] = 1;
        GM_ST(gm_tpekhfs32op0f, ((uint8_t *)&(*(gm_t934k1j7u70ct *)gm_out) + 8), t29);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) void gm_f_memory_builtin_9s47dk8(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t15hmfia7l7vj a2, gm_b16_8 a3, gm_b16_8 a4, gm_t88rcucg1b7uk a5, gm_b16_8 a6) {
    struct gm_fr_memory_builtin_9s47dk8 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t15hmfia7l7vj gm_l2; /* op */
    gm_b16_8 gm_l3; /* args */
    gm_b16_8 gm_l4; /* v */
    gm_t88rcucg1b7uk gm_l5; /* res_ty */
    gm_b16_8 gm_l6; /* dst */
    uint64_t gm_l7; /* size */
    uint64_t gm_l8; /* al */
    uint64_t gm_l9; /* addr */
    gm_b16_8 gm_l10; /* d */
    gm_t2doi72kmmlil gm_l11; /* pb */
    gm_b16_8 gm_l12; /* p */
    uint64_t gm_l13; /* p */
    uint64_t gm_l14; /* size */
    gm_tilak255t5m34 gm_l15; /* d */
    uint64_t gm_l16; /* p */
    uint64_t gm_l17; /* owner */
    uint64_t gm_l18; /* vt */
    gm_t2lqu8jsj511d gm_l19; /* file */
    uint64_t gm_l20; /* line */
    uint64_t gm_l21; /* column */
    gm_b16_8 gm_l23; /* at */
    gm_b16_8 gm_l24; /* here */
    uint64_t gm_l25; /* addr */
    gm_t88rcucg1b7uk gm_l26; /* ty */
    uint64_t gm_l27; /* al */
    gm_b16_8 gm_l28; /* old */
    gm_t9qkh0rsooc8d gm_l29; /* rmw */
    unsigned __int128 gm_l30; /* x */
    unsigned __int128 gm_l31; /* y */
    uint8_t gm_l32; /* signed */
    unsigned __int128 gm_l33; /* r */
    gm_b16_8 gm_l34; /* nb */
    gm_t88rcucg1b7uk gm_l35; /* elem */
    gm_t2lqu8jsj511d gm_l36; /* d */
    gm_t2lqu8jsj511d gm_l37; /* s */
    uint64_t gm_l38; /* n */
    gm_b16_8 gm_l40; /* src */
    gm_b16_8 gm_l41; /* tmp */
    uint64_t gm_l43; /* p */
    uint64_t gm_l44; /* n */
    gm_b16_8 gm_l46; /* b */
    gm_t88rcucg1b7uk gm_l47; /* vt */
    gm_t2lqu8jsj511d gm_l48; /* sp */
    uint64_t gm_l49; /* n */
    gm_t88rcucg1b7uk gm_l50; /* lane */
    gm_b16_8 gm_l51; /* what */
    uint64_t gm_l52; /* al */
    GM_STACK_CHECK(&F, 7546u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_tcfa6l7reoosn gm_l53;
    gm_t3j6egd6cfnk5 gm_l54;
    gm_t934k1j7u70ct gm_l55;
    gm_tqvpud5umqqp1 gm_l56;
    gm_tm7c53s68971m gm_l57;
    uint8_t gm_l58;
    gm_td0ept12e7q8b gm_l59;
    gm_td0ept12e7q8b gm_l60;
    gm_tcfa6l7reoosn gm_l61;
    gm_tlehlk3mrhb8h gm_l62;
    gm_tcfa6l7reoosn gm_l63;
    gm_tcfa6l7reoosn gm_l64;
    gm_tcfa6l7reoosn gm_l65;
    gm_tcfa6l7reoosn gm_l66;
    gm_tcfa6l7reoosn gm_l67;
    gm_t1ec8br9ddkav gm_l68;
    gm_tcfa6l7reoosn gm_l69;
    gm_ttovhfee8mf28 gm_l70;
    gm_tg5lql6itufk7 gm_l71;
    gm_ttovhfee8mf28 gm_l72;
    unsigned __int128 gm_l73;
    uint8_t gm_l74;
    uint8_t gm_l75;
    uint8_t gm_l76;
    unsigned __int128 gm_l77;
    uint8_t gm_l78;
    uint8_t gm_l79;
    uint8_t gm_l80;
    gm_tcfa6l7reoosn gm_l81;
    gm_tcfa6l7reoosn gm_l82;
    gm_tlehlk3mrhb8h gm_l83;
    gm_t934k1j7u70ct gm_l84;
    gm_tgfdnufetdnfc gm_l85;
    gm_t934k1j7u70ct gm_l86;
    gm_b16_8 gm_l87;
    gm_tcfa6l7reoosn gm_l88;
    gm_tlehlk3mrhb8h gm_l89;
    gm_tcfa6l7reoosn gm_l90;
    gm_tcfa6l7reoosn gm_l91;
    gm_tcfa6l7reoosn gm_l92;
    {
        {
            {
                {
                    uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t68 = (uint8_t)(t67 == ((uint8_t)78ULL));
                    if (!t68) {
                        goto gm_lb2;
                    }
                    void * t69 = gm_l0;
                    void * t70 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t71, gm_srccp2mbkjs1vn4, 11, 27);
                    gm_b16_8 t72 = GM_LD(gm_b16_8, (((uint8_t *)t70) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&t72));
                    uint64_t t74 = gm_f_get_u64_tgpb2vh(t69, t73);
                    gm_l7 = t74;
                    void * t75 = gm_l0;
                    void * t76 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t77)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t77, gm_srccp2mbkjs1vn4, 12, 25);
                    gm_b16_8 t78 = GM_LD(gm_b16_8, (((uint8_t *)t76) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t79 = GM_LD(gm_b16_8, ((uint8_t *)&t78));
                    uint64_t t80 = gm_f_get_u64_tgpb2vh(t75, t79);
                    uint64_t t81 = (t80 > ((uint64_t)1ULL) ? t80 : ((uint64_t)1ULL));
                    gm_l8 = t81;
                    uint64_t t82 = gm_l8;
                    uint64_t t83 = gm_l8;
                    uint64_t x86 = t83;
                    uint64_t r84 = (uint64_t)(x86 - ((uint64_t)1ULL)); bool o85 = r84 > x86;
                    if (o85) gm_trap("integer overflow in `-`", gm_srccp2mbkjs1vn4, 13, 18);
                    uint64_t t87 = r84;
                    uint64_t t88 = (uint64_t)(t82 & t87);
                    uint8_t t89 = (!(t88 == ((uint64_t)0ULL)));
                    if (t89) {
                        void * t90 = gm_l0;
                        gm_tl874t2atnlh3 t91 = gm_l1;
                        uint64_t t92 = gm_l8;
                        gm_t4ce0jd3tdro4 t93;
                        GM_ST(uint64_t, ((uint8_t *)&t93 + 0), t92);
                        gm_b16_8 t94 = gm_f_format_jc3ftg7((void *)NULL, cx, NULL, t93);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&t94));
                        gm_t76123gfet73g t96;
                        gm_f_trap_qh84l9d((void *)&t96, (void *)NULL, cx, NULL, t90, t91, t95);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t96);
                        goto gm_fdone;
                    }
                    uint64_t t97 = gm_l8;
                    uint8_t t98 = (t97 > ((uint64_t)4294967296ULL));
                    if (t98) {
                        gm_b16_8 t99 = gm_l6;
                        gm_f_fill_abmf5g5(t99, ((uint8_t)0ULL));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        void * t100 = gm_l0;
                        void * t101 = (void *)(((uint8_t *)t100) + 112);
                        uint64_t t102 = gm_l7;
                        uint64_t t103 = gm_l8;
                        gm_t9qkh0rsooc8d t104;
                        GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)2ULL));
                        gm_f_alloc_bfo8187((void *)&gm_l54, (void *)NULL, cx, NULL, t101, t102, t103, t104, ((uint8_t)1));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t105 = (uint8_t)!((((uint8_t *)&gm_l54))[0] != 0);
                    if (t105) {
                        uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l54) + 8));
                        gm_l9 = t106;
                    } else {
                        gm_b16_8 t107 = gm_l6;
                        gm_f_fill_abmf5g5(t107, ((uint8_t)0ULL));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        {
                            void * t108 = gm_l0;
                            gm_t9qkh0rsooc8d t109 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t108) + 16));
                            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&t109) + 0));
                            uint8_t t111 = (uint8_t)((t110 == ((uint8_t)0ULL)));
                            if (!t111) {
                                goto gm_lb4;
                            }
                            uint64_t t112 = gm_l7;
                            uint8_t t113 = (t112 > ((uint64_t)0ULL));
                            if (!t113) {
                                goto gm_lb4;
                            }
                            void * t114 = gm_l0;
                            void * t115 = (void *)(((uint8_t *)t114) + 112);
                            uint64_t t116 = gm_l9;
                            uint64_t t117 = gm_l7;
                            gm_t9qkh0rsooc8d t118;
                            GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)0ULL));
                            gm_f_write_view_pebit6h((void *)&gm_l55, t115, t116, t117, ((uint64_t)1ULL));
                            uint8_t t119 = (uint8_t)!((((uint8_t *)&gm_l55))[0] != 0);
                            if (t119) {
                                gm_b16_8 t120 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l55) + 8));
                                gm_l10 = t120;
                            } else {
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            gm_b16_8 t121 = gm_l10;
                            gm_f_fill_abmf5g5(t121, ((uint8_t)170ULL));
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    gm_t2doi72kmmlil t122;
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 0), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 1), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 2), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 3), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 4), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 5), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 6), ((uint8_t)0ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t122 + 7), ((uint8_t)0ULL));
                    gm_l11 = t122;
                    void * t123 = (void *)((uint8_t *)&gm_l11);
                    void * t124 = gm_l0;
                    uint64_t t125 = GM_LD(uint64_t, (((uint8_t *)t124) + 104));
                    uint64_t t126 = gm_f_us_cuv01fp(t125);
                    uint64_t t127 = (uintptr_t)((uint64_t)0ULL);
                    uint64_t t128 = (uintptr_t)t126;
                    if (t127 > t128 || t128 > (uintptr_t)((uint64_t)8ULL)) gm_trap_slice(t127, t128, ((uint64_t)8ULL), gm_srccp2mbkjs1vn4, 31, 14);
                    uint64_t t129 = ((uintptr_t)t126) - (uintptr_t)((uint64_t)0ULL);
                    gm_b16_8 t130;
                    GM_ST(void *, (uint8_t *)&t130, (void *)(((uint8_t *)t123 + (uintptr_t)((uint64_t)0ULL) * 1)));
                    GM_ST(uintptr_t, (uint8_t *)&t130 + 8, (uintptr_t)(t129));
                    gm_l12 = t130;
                    void * t131 = gm_l0;
                    gm_b16_8 t132 = gm_l12;
                    uint64_t t133 = gm_l9;
                    gm_f_put_ptr_188p3mm(t131, t132, t133);
                    void * t134 = gm_l0;
                    gm_t88rcucg1b7uk t135 = gm_l5;
                    gm_b16_8 t136 = gm_l6;
                    gm_b16_8 t137 = gm_l12;
                    gm_b16_8 t138 = GM_LD(gm_b16_8, ((uint8_t *)&t137));
                    gm_b0_1 t139 = gm_f_make_some_tvb9ubk((void *)NULL, cx, NULL, t134, t135, t136, t138);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                        ((uint8_t *)&gm_l53)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t141 = (uint8_t)(t140 == ((uint8_t)79ULL));
                    if (!t141) {
                        goto gm_lb5;
                    }
                    void * t142 = gm_l0;
                    void * t143 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t144, gm_srccp2mbkjs1vn4, 36, 23);
                    gm_b16_8 t145 = GM_LD(gm_b16_8, (((uint8_t *)t143) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&t145));
                    uint64_t t147 = gm_f_ptr_of_b77b4c9(t142, t146);
                    gm_l13 = t147;
                    void * t148 = gm_l0;
                    void * t149 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t150)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t150, gm_srccp2mbkjs1vn4, 37, 27);
                    gm_b16_8 t151 = GM_LD(gm_b16_8, (((uint8_t *)t149) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t152 = GM_LD(gm_b16_8, ((uint8_t *)&t151));
                    uint64_t t153 = gm_f_get_u64_tgpb2vh(t148, t152);
                    gm_l14 = t153;
                    {
                        void * t154 = gm_l0;
                        void * t155 = (void *)(((uint8_t *)t154) + 112);
                        uint64_t t156 = gm_l13;
                        gm_f_describe_t62jhnt((void *)&gm_l56, t155, t156);
                    }
                    uint8_t t157 = (uint8_t)((((uint8_t *)&gm_l56))[24] != 0);
                    if (t157) {
                        memmove(((uint8_t *)&gm_l15), ((uint8_t *)&gm_l56), 24);
                    } else {
                        void * t158 = gm_l0;
                        gm_tl874t2atnlh3 t159 = gm_l1;
                        uint64_t t160 = gm_l13;
                        uint64_t t161 = gm_l14;
                        gm_t2lqu8jsj511d t162;
                        GM_ST(uint64_t, ((uint8_t *)&t162 + 0), t160);
                        GM_ST(uint64_t, ((uint8_t *)&t162 + 8), t161);
                        gm_b16_8 t163 = gm_f_format_e7344u2((void *)NULL, cx, NULL, t162);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t164 = GM_LD(gm_b16_8, ((uint8_t *)&t163));
                        gm_t76123gfet73g t165;
                        gm_f_trap_qh84l9d((void *)&t165, (void *)NULL, cx, NULL, t158, t159, t164);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t165);
                        goto gm_fdone;
                    }
                    {
                        {
                            gm_t9qkh0rsooc8d t166 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l15) + 16));
                            uint8_t t167 = GM_LD(uint8_t, (((uint8_t *)&t166) + 0));
                            uint8_t t168 = (uint8_t)((t167 == ((uint8_t)2ULL)));
                            if (!t168) {
                                goto gm_lb7;
                            }
                            uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 17));
                            if (!t169) {
                                goto gm_lb7;
                            }
                            uint64_t t170 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                            uint64_t t171 = gm_l13;
                            uint8_t t172 = ((t170 == t171));
                            if (!t172) {
                                goto gm_lb7;
                            }
                            uint64_t t173 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint64_t t174 = gm_l14;
                            uint8_t t175 = ((t173 == t174));
                            if (!t175) {
                                goto gm_lb7;
                            }
                            void * t176 = gm_l0;
                            void * t177 = (void *)(((uint8_t *)t176) + 112);
                            uint64_t t178 = gm_l13;
                            gm_t9qkh0rsooc8d t179;
                            GM_ST(uint8_t, ((uint8_t *)&t179 + 0), ((uint8_t)2ULL));
                            uint8_t t180 = gm_f_kill_3kcavfd((void *)NULL, cx, NULL, t177, t178);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
gm_lb7:;
                    }
gm_lb6:;
                    {
                        {
                            gm_t9qkh0rsooc8d t181 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l15) + 16));
                            uint8_t t182 = GM_LD(uint8_t, (((uint8_t *)&t181) + 0));
                            uint8_t t183 = (uint8_t)((t182 == ((uint8_t)2ULL)));
                            if (!t183) {
                                goto gm_lb9;
                            }
                            uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 17));
                            uint8_t t185 = (uint8_t)!t184;
                            if (!t185) {
                                goto gm_lb9;
                            }
                            {
                                void * t186 = gm_l0;
                                gm_tl874t2atnlh3 t187 = gm_l1;
                                uint64_t t188 = gm_l13;
                                gm_t4ce0jd3tdro4 t189;
                                GM_ST(uint64_t, ((uint8_t *)&t189 + 0), t188);
                                gm_b16_8 t190 = gm_f_format_u3ioj90((void *)NULL, cx, NULL, t189);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                                gm_t76123gfet73g t192;
                                gm_f_trap_qh84l9d((void *)&t192, (void *)NULL, cx, NULL, t186, t187, t191);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t192);
                                goto gm_fdone;
                            }
                        }
gm_lb9:;
                    }
gm_lb8:;
                    {
                        {
                            gm_t9qkh0rsooc8d t193 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l15) + 16));
                            uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&t193) + 0));
                            uint8_t t195 = (uint8_t)((t194 == ((uint8_t)2ULL)));
                            if (!t195) {
                                goto gm_lb11;
                            }
                            uint64_t t196 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                            uint64_t t197 = gm_l13;
                            uint8_t t198 = ((t196 == t197));
                            if (!t198) {
                                goto gm_lb11;
                            }
                            {
                                void * t199 = gm_l0;
                                gm_tl874t2atnlh3 t200 = gm_l1;
                                uint64_t t201 = gm_l13;
                                uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t203 = gm_l14;
                                gm_tkpb4kplftgaa t204;
                                GM_ST(uint64_t, ((uint8_t *)&t204 + 0), t201);
                                GM_ST(uint64_t, ((uint8_t *)&t204 + 8), t202);
                                GM_ST(uint64_t, ((uint8_t *)&t204 + 16), t203);
                                gm_b16_8 t205 = gm_f_format_p0ej7hu((void *)NULL, cx, NULL, &t204);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t206 = GM_LD(gm_b16_8, ((uint8_t *)&t205));
                                gm_t76123gfet73g t207;
                                gm_f_trap_qh84l9d((void *)&t207, (void *)NULL, cx, NULL, t199, t200, t206);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t207);
                                goto gm_fdone;
                            }
                        }
gm_lb11:;
                    }
gm_lb10:;
                    {
                        void * t208 = gm_l0;
                        gm_tl874t2atnlh3 t209 = gm_l1;
                        uint64_t t210 = gm_l13;
                        uint64_t t211 = gm_l14;
                        gm_t2lqu8jsj511d t212;
                        GM_ST(uint64_t, ((uint8_t *)&t212 + 0), t210);
                        GM_ST(uint64_t, ((uint8_t *)&t212 + 8), t211);
                        gm_b16_8 t213 = gm_f_format_e7344u2((void *)NULL, cx, NULL, t212);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t214 = GM_LD(gm_b16_8, ((uint8_t *)&t213));
                        gm_t76123gfet73g t215;
                        gm_f_trap_qh84l9d((void *)&t215, (void *)NULL, cx, NULL, t208, t209, t214);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                        ((uint8_t *)&gm_l53)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l53 + 8), t215);
                    }
                    goto gm_lb1;
                }
gm_lb5:;
            }
            {
                {
                    uint8_t t216 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t217 = (uint8_t)(t216 == ((uint8_t)80ULL));
                    if (!t217) {
                        goto gm_lb12;
                    }
                    gm_b16_8 t218 = gm_l6;
                    gm_f_fill_abmf5g5(t218, ((uint8_t)0ULL));
                    GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                    ((uint8_t *)&gm_l53)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    {
                        {
                            uint8_t t219 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t220 = (uint8_t)(t219 == ((uint8_t)81ULL));
                            if (!t220) {
                                goto gm_lb15;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            uint8_t t221 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t222 = (uint8_t)(t221 == ((uint8_t)82ULL));
                            if (!t222) {
                                goto gm_lb16;
                            }
                            goto gm_lb14;
                        }
gm_lb16:;
                        goto gm_lb13;
                    }
gm_lb14:;
                    void * t223 = gm_l0;
                    gm_t9qkh0rsooc8d t224 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t223) + 16));
                    uint8_t t225 = GM_LD(uint8_t, (((uint8_t *)&t224) + 0));
                    uint8_t t226 = (uint8_t)(!(t225 == ((uint8_t)0ULL)));
                    gm_t9qkh0rsooc8d t227;
                    GM_ST(uint8_t, ((uint8_t *)&t227 + 0), ((uint8_t)0ULL));
                    if (t226) {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    void * t228 = gm_l0;
                    void * t229 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t230 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t230)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t230, gm_srccp2mbkjs1vn4, 52, 23);
                    gm_b16_8 t231 = GM_LD(gm_b16_8, (((uint8_t *)t229) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t232 = GM_LD(gm_b16_8, ((uint8_t *)&t231));
                    uint64_t t233 = gm_f_ptr_of_b77b4c9(t228, t232);
                    gm_l16 = t233;
                    void * t234 = gm_l0;
                    void * t235 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t236)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t236, gm_srccp2mbkjs1vn4, 53, 27);
                    gm_b16_8 t237 = GM_LD(gm_b16_8, (((uint8_t *)t235) + (uintptr_t)((uint64_t)1ULL) * 16));
                    gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&t237));
                    uint64_t t239 = gm_f_ptr_of_b77b4c9(t234, t238);
                    gm_l17 = t239;
                    void * t240 = gm_l0;
                    void * t241 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t242 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t242)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t242, gm_srccp2mbkjs1vn4, 54, 24);
                    gm_b16_8 t243 = GM_LD(gm_b16_8, (((uint8_t *)t241) + (uintptr_t)((uint64_t)2ULL) * 16));
                    gm_b16_8 t244 = GM_LD(gm_b16_8, ((uint8_t *)&t243));
                    uint64_t t245 = gm_f_ptr_of_b77b4c9(t240, t244);
                    gm_l18 = t245;
                    void * t246 = gm_l0;
                    void * t247 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t248 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)3ULL) >= (uintptr_t)(t248)) gm_trap_index((uintptr_t)((uint64_t)3ULL), t248, gm_srccp2mbkjs1vn4, 55, 31);
                    gm_b16_8 t249 = GM_LD(gm_b16_8, (((uint8_t *)t247) + (uintptr_t)((uint64_t)3ULL) * 16));
                    gm_b16_8 t250 = GM_LD(gm_b16_8, ((uint8_t *)&t249));
                    gm_t2lqu8jsj511d t251 = gm_f_slice_parts_1se5hu4(t246, t250);
                    gm_l19 = t251;
                    void * t252 = gm_l0;
                    void * t253 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t254 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)4ULL) >= (uintptr_t)(t254)) gm_trap_index((uintptr_t)((uint64_t)4ULL), t254, gm_srccp2mbkjs1vn4, 56, 27);
                    gm_b16_8 t255 = GM_LD(gm_b16_8, (((uint8_t *)t253) + (uintptr_t)((uint64_t)4ULL) * 16));
                    gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&t255));
                    uint64_t t257 = gm_f_get_u64_tgpb2vh(t252, t256);
                    gm_l20 = t257;
                    void * t258 = gm_l0;
                    void * t259 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)5ULL) >= (uintptr_t)(t260)) gm_trap_index((uintptr_t)((uint64_t)5ULL), t260, gm_srccp2mbkjs1vn4, 57, 29);
                    gm_b16_8 t261 = GM_LD(gm_b16_8, (((uint8_t *)t259) + (uintptr_t)((uint64_t)5ULL) * 16));
                    gm_b16_8 t262 = GM_LD(gm_b16_8, ((uint8_t *)&t261));
                    uint64_t t263 = gm_f_get_u64_tgpb2vh(t258, t262);
                    gm_l21 = t263;
                    gm_t15hmfia7l7vj t264 = gm_l2;
                    uint8_t t265 = GM_LD(uint8_t, (((uint8_t *)&t264) + 0));
                    uint8_t t266 = (uint8_t)((t265 == ((uint8_t)81ULL)));
                    gm_t15hmfia7l7vj t267;
                    GM_ST(uint8_t, (uint8_t *)&t267 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t267 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t267 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t267 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t267 + 0), ((uint8_t)81ULL));
                    if (t266) {
                        {
                            void * t268 = gm_l0;
                            void * t269 = (void *)(((uint8_t *)t268) + 1200);
                            uint64_t t270 = gm_l16;
                            uint64_t t271 = gm_l17;
                            uint64_t t272 = gm_l18;
                            uint64_t t273 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                            uint64_t t274 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                            gm_t2lqu8jsj511d t275;
                            GM_ST(uint64_t, ((uint8_t *)&t275 + 0), t273);
                            GM_ST(uint64_t, ((uint8_t *)&t275 + 8), t274);
                            uint64_t t276 = gm_l20;
                            uint64_t t277 = gm_l21;
                            gm_t1hfnlc9mhrjq t278;
                            GM_ST(uint64_t, ((uint8_t *)&t278 + 0), t271);
                            GM_ST(uint64_t, ((uint8_t *)&t278 + 8), t272);
                            GM_ST(gm_t2lqu8jsj511d, ((uint8_t *)&t278 + 16), t275);
                            GM_ST(uint64_t, ((uint8_t *)&t278 + 32), t276);
                            GM_ST(uint64_t, ((uint8_t *)&t278 + 40), t277);
                            gm_b0_1 t279 = gm_f_put_64ej4om((void *)NULL, cx, NULL, t269, t270, &t278);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                            GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                            goto gm_fdone;
                        }
                    }
                    {
                        void * t280 = gm_l0;
                        void * t281 = (void *)(((uint8_t *)t280) + 1200);
                        uint64_t t282 = gm_l16;
                        gm_f_get_hd4d6j0((void *)&gm_l57, t281, t282);
                    }
                    uint8_t t283 = (uint8_t)((((uint8_t *)&gm_l57))[48] != 0);
                    if (t283) {
                        memmove(((uint8_t *)&F.l22), ((uint8_t *)&gm_l57), 48);
                    } else {
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                        goto gm_fdone;
                    }
                    {
                        void * t284 = gm_l0;
                        void * t285 = (void *)(((uint8_t *)t284) + 1200);
                        uint64_t t286 = gm_l16;
                        gm_tm7c53s68971m t287;
                        gm_f_remove_gjirbtf((void *)&t287, t285, t286);
                    }
                    uint64_t t288 = GM_LD(uint64_t, ((uint8_t *)&F.l22));
                    uint64_t t289 = gm_l17;
                    uint8_t t290 = (!(t288 == t289));
                    if (t290) {
                        gm_l58 = ((uint8_t)1);
                    } else {
                        uint64_t t291 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 8));
                        uint64_t t292 = gm_l18;
                        uint8_t t293 = (!(t291 == t292));
                        gm_l58 = t293;
                    }
                    uint8_t t294 = gm_l58;
                    if (t294) {
                        {
                            void * t295 = gm_l0;
                            gm_tl874t2atnlh3 t296 = gm_l1;
                            gm_t2lqu8jsj511d t297 = GM_LD(gm_t2lqu8jsj511d, (((uint8_t *)&F.l22) + 16));
                            uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 32));
                            uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&F.l22) + 40));
                            gm_f_tag_site_msl07u1((void *)&gm_l59, (void *)NULL, cx, NULL, t295, t296, t297, t298, t299);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t300 = (uint8_t)!((((uint8_t *)&gm_l59))[0] != 0);
                        if (t300) {
                        } else {
                            gm_t76123gfet73g t301 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l59) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t301);
                            goto gm_fdone;
                        }
                        gm_b16_8 t302 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l59) + 8));
                        gm_l23 = t302;
                        {
                            void * t303 = gm_l0;
                            gm_tl874t2atnlh3 t304 = gm_l1;
                            uint64_t t305 = GM_LD(uint64_t, ((uint8_t *)&gm_l19));
                            uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                            gm_t2lqu8jsj511d t307;
                            GM_ST(uint64_t, ((uint8_t *)&t307 + 0), t305);
                            GM_ST(uint64_t, ((uint8_t *)&t307 + 8), t306);
                            uint64_t t308 = gm_l20;
                            uint64_t t309 = gm_l21;
                            gm_f_tag_site_msl07u1((void *)&gm_l60, (void *)NULL, cx, NULL, t303, t304, t307, t308, t309);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t310 = (uint8_t)!((((uint8_t *)&gm_l60))[0] != 0);
                        if (t310) {
                        } else {
                            gm_t76123gfet73g t311 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l60) + 8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t311);
                            goto gm_fdone;
                        }
                        gm_b16_8 t312 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l60) + 8));
                        gm_l24 = t312;
                        {
                            void * t313 = gm_l0;
                            gm_tl874t2atnlh3 t314 = gm_l1;
                            gm_b16_8 t315 = gm_l23;
                            gm_b16_8 t316 = gm_l24;
                            gm_t6j6smj7qoctu t317;
                            GM_ST(gm_b16_8, ((uint8_t *)&t317 + 0), t315);
                            GM_ST(gm_b16_8, ((uint8_t *)&t317 + 16), t316);
                            gm_b16_8 t318 = gm_f_format_unbcnc5((void *)NULL, cx, NULL, &t317);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t319 = GM_LD(gm_b16_8, ((uint8_t *)&t318));
                            gm_t76123gfet73g t320;
                            gm_f_trap_qh84l9d((void *)&t320, (void *)NULL, cx, NULL, t313, t314, t319);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t320);
                            goto gm_fdone;
                        }
                    }
                    {
                        GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                        ((uint8_t *)&gm_l53)[0] = 0;
                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 8), GM_ZERO(gm_b0_1));
                    }
                    goto gm_lb1;
                }
gm_lb13:;
            }
            {
                {
                    {
                        {
                            {
                                uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t322 = (uint8_t)(t321 == ((uint8_t)68ULL));
                                if (!t322) {
                                    goto gm_lb19;
                                }
                                goto gm_lb18;
                            }
gm_lb19:;
                            {
                                uint8_t t323 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t324 = (uint8_t)(t323 == ((uint8_t)69ULL));
                                if (!t324) {
                                    goto gm_lb20;
                                }
                                goto gm_lb18;
                            }
gm_lb20:;
                            {
                                uint8_t t325 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t326 = (uint8_t)(t325 == ((uint8_t)70ULL));
                                if (!t326) {
                                    goto gm_lb21;
                                }
                                goto gm_lb18;
                            }
gm_lb21:;
                            {
                                uint8_t t327 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t328 = (uint8_t)(t327 == ((uint8_t)71ULL));
                                if (!t328) {
                                    goto gm_lb22;
                                }
                                goto gm_lb18;
                            }
gm_lb22:;
                            {
                                uint8_t t329 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t330 = (uint8_t)(t329 == ((uint8_t)72ULL));
                                if (!t330) {
                                    goto gm_lb23;
                                }
                                goto gm_lb18;
                            }
gm_lb23:;
                            {
                                uint8_t t331 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t332 = (uint8_t)(t331 == ((uint8_t)74ULL));
                                if (!t332) {
                                    goto gm_lb24;
                                }
                                goto gm_lb18;
                            }
gm_lb24:;
                            {
                                uint8_t t333 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                uint8_t t334 = (uint8_t)(t333 == ((uint8_t)75ULL));
                                if (!t334) {
                                    goto gm_lb25;
                                }
                                goto gm_lb18;
                            }
gm_lb25:;
                            goto gm_lb17;
                        }
gm_lb18:;
                        void * t335 = gm_l0;
                        void * t336 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t337)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t337, gm_srccp2mbkjs1vn4, 71, 26);
                        gm_b16_8 t338 = GM_LD(gm_b16_8, (((uint8_t *)t336) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t339 = GM_LD(gm_b16_8, ((uint8_t *)&t338));
                        uint64_t t340 = gm_f_ptr_of_b77b4c9(t335, t339);
                        gm_l25 = t340;
                        {
                            {
                                {
                                    {
                                        void * t341 = gm_l0;
                                        void * t342 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                        uint64_t t343 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t343)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t343, gm_srccp2mbkjs1vn4, 72, 30);
                                        void * t344 = GM_LD(void *, (((uint8_t *)t342) + (uintptr_t)((uint64_t)0ULL) * 8));
                                        gm_t88rcucg1b7uk t345 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t344) + 56));
                                        gm_f_kind_htv6093((void *)&gm_l62, t341, GM_CONV(gm_csguankko4lmhd, t345));
                                        uint8_t t346 = GM_LD(uint8_t, (((uint8_t *)&gm_l62) + 0));
                                        uint8_t t347 = (uint8_t)(t346 == ((uint8_t)8ULL));
                                        if (!t347) {
                                            goto gm_lb27;
                                        }
                                        gm_t88rcucg1b7uk t348 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l62) + 8) + 4));
                                        gm_l26 = t348;
                                        void * t349 = gm_l0;
                                        gm_t88rcucg1b7uk t350 = gm_l26;
                                        uint64_t t351 = gm_f_align_15fjgq1((void *)NULL, cx, NULL, t349, t350);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l27 = t351;
                                        void * t352 = gm_l0;
                                        void * t353 = gm_l0;
                                        gm_t88rcucg1b7uk t354 = gm_l26;
                                        uint64_t t355 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t353, t354);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t356 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t352, t355);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l28 = t356;
                                        void * t357 = gm_l0;
                                        gm_tl874t2atnlh3 t358 = gm_l1;
                                        uint64_t t359 = gm_l25;
                                        uint64_t t360 = gm_l27;
                                        gm_b16_8 t361 = gm_l28;
                                        gm_f_load_at_6u81jcc((void *)&gm_l63, (void *)NULL, cx, NULL, t357, t358, t359, t360, t361);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t362 = (uint8_t)!((((uint8_t *)&gm_l63))[0] != 0);
                                        if (t362) {
                                        } else {
                                            gm_t76123gfet73g t363 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l63) + 8));
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t363);
                                            goto gm_fdone;
                                        }
                                        {
                                            {
                                                {
                                                    {
                                                        {
                                                            uint8_t t364 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                            uint8_t t365 = (uint8_t)(t364 == ((uint8_t)68ULL));
                                                            if (!t365) {
                                                                goto gm_lb31;
                                                            }
                                                            goto gm_lb30;
                                                        }
gm_lb31:;
                                                        {
                                                            uint8_t t366 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                            uint8_t t367 = (uint8_t)(t366 == ((uint8_t)74ULL));
                                                            if (!t367) {
                                                                goto gm_lb32;
                                                            }
                                                            goto gm_lb30;
                                                        }
gm_lb32:;
                                                        goto gm_lb29;
                                                    }
gm_lb30:;
                                                    gm_b16_8 t368 = gm_l6;
                                                    gm_b16_8 t369 = gm_l28;
                                                    gm_b16_8 t370 = GM_LD(gm_b16_8, ((uint8_t *)&t369));
                                                    gm_f_copy_from_f7j6p05(t368, t370);
                                                    GM_ST(uint8_t, (uint8_t *)&gm_l64 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&gm_l64 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&gm_l64 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l64 + 8, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l64 + 16, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l64 + 24, 0);
                                                    ((uint8_t *)&gm_l64)[0] = 0;
                                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 8), GM_ZERO(gm_b0_1));
                                                    goto gm_lb28;
                                                }
gm_lb29:;
                                                {
                                                    {
                                                        {
                                                            uint8_t t371 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                            uint8_t t372 = (uint8_t)(t371 == ((uint8_t)69ULL));
                                                            if (!t372) {
                                                                goto gm_lb35;
                                                            }
                                                            goto gm_lb34;
                                                        }
gm_lb35:;
                                                        {
                                                            uint8_t t373 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                            uint8_t t374 = (uint8_t)(t373 == ((uint8_t)75ULL));
                                                            if (!t374) {
                                                                goto gm_lb36;
                                                            }
                                                            goto gm_lb34;
                                                        }
gm_lb36:;
                                                        goto gm_lb33;
                                                    }
gm_lb34:;
                                                    {
                                                        void * t375 = gm_l0;
                                                        gm_tl874t2atnlh3 t376 = gm_l1;
                                                        uint64_t t377 = gm_l25;
                                                        uint64_t t378 = gm_l27;
                                                        void * t379 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                        uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t380)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t380, gm_srccp2mbkjs1vn4, 78, 78);
                                                        gm_b16_8 t381 = GM_LD(gm_b16_8, (((uint8_t *)t379) + (uintptr_t)((uint64_t)1ULL) * 16));
                                                        gm_b16_8 t382 = GM_LD(gm_b16_8, ((uint8_t *)&t381));
                                                        gm_f_store_at_ktabiji((void *)&gm_l65, (void *)NULL, cx, NULL, t375, t376, t377, t378, t382);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t383 = (uint8_t)!((((uint8_t *)&gm_l65))[0] != 0);
                                                    if (t383) {
                                                    } else {
                                                        gm_t76123gfet73g t384 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l65) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t384);
                                                        goto gm_fdone;
                                                    }
                                                    {
                                                        GM_ST(uint8_t, (uint8_t *)&gm_l64 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&gm_l64 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&gm_l64 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 16, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 24, 0);
                                                        ((uint8_t *)&gm_l64)[0] = 0;
                                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 8), GM_ZERO(gm_b0_1));
                                                    }
                                                    goto gm_lb28;
                                                }
gm_lb33:;
                                                {
                                                    uint8_t t385 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                    uint8_t t386 = (uint8_t)(t385 == ((uint8_t)70ULL));
                                                    if (!t386) {
                                                        goto gm_lb37;
                                                    }
                                                    {
                                                        void * t387 = gm_l0;
                                                        gm_tl874t2atnlh3 t388 = gm_l1;
                                                        uint64_t t389 = gm_l25;
                                                        uint64_t t390 = gm_l27;
                                                        void * t391 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                        uint64_t t392 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t392)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t392, gm_srccp2mbkjs1vn4, 80, 48);
                                                        gm_b16_8 t393 = GM_LD(gm_b16_8, (((uint8_t *)t391) + (uintptr_t)((uint64_t)1ULL) * 16));
                                                        gm_b16_8 t394 = GM_LD(gm_b16_8, ((uint8_t *)&t393));
                                                        gm_f_store_at_ktabiji((void *)&gm_l66, (void *)NULL, cx, NULL, t387, t388, t389, t390, t394);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t395 = (uint8_t)!((((uint8_t *)&gm_l66))[0] != 0);
                                                    if (t395) {
                                                    } else {
                                                        gm_t76123gfet73g t396 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l66) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t396);
                                                        goto gm_fdone;
                                                    }
                                                    gm_b16_8 t397 = gm_l6;
                                                    gm_b16_8 t398 = gm_l28;
                                                    gm_b16_8 t399 = GM_LD(gm_b16_8, ((uint8_t *)&t398));
                                                    gm_f_copy_from_f7j6p05(t397, t399);
                                                    {
                                                        GM_ST(uint8_t, (uint8_t *)&gm_l64 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&gm_l64 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&gm_l64 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 16, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 24, 0);
                                                        ((uint8_t *)&gm_l64)[0] = 0;
                                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 8), GM_ZERO(gm_b0_1));
                                                    }
                                                    goto gm_lb28;
                                                }
gm_lb37:;
                                            }
                                            {
                                                {
                                                    uint8_t t400 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                    uint8_t t401 = (uint8_t)(t400 == ((uint8_t)71ULL));
                                                    if (!t401) {
                                                        goto gm_lb38;
                                                    }
                                                    {
                                                        void * t402 = gm_l0;
                                                        gm_tl874t2atnlh3 t403 = gm_l1;
                                                        gm_t88rcucg1b7uk t404 = gm_l26;
                                                        gm_b16_8 t405 = gm_l28;
                                                        void * t406 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                        uint64_t t407 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t407)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t407, gm_srccp2mbkjs1vn4, 84, 47);
                                                        gm_b16_8 t408 = GM_LD(gm_b16_8, (((uint8_t *)t406) + (uintptr_t)((uint64_t)1ULL) * 16));
                                                        gm_f_equal_e5vf82h((void *)&gm_l68, (void *)NULL, cx, NULL, t402, t403, t404, t405, t408);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t409 = (uint8_t)!((((uint8_t *)&gm_l68))[0] != 0);
                                                    if (t409) {
                                                    } else {
                                                        gm_t76123gfet73g t410 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l68) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t410);
                                                        goto gm_fdone;
                                                    }
                                                    uint8_t t411 = GM_LD(uint8_t, (((uint8_t *)&gm_l68) + 8));
                                                    if (t411) {
                                                        {
                                                            void * t412 = gm_l0;
                                                            gm_tl874t2atnlh3 t413 = gm_l1;
                                                            uint64_t t414 = gm_l25;
                                                            uint64_t t415 = gm_l27;
                                                            void * t416 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                            uint64_t t417 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                            if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t417)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t417, gm_srccp2mbkjs1vn4, 85, 52);
                                                            gm_b16_8 t418 = GM_LD(gm_b16_8, (((uint8_t *)t416) + (uintptr_t)((uint64_t)2ULL) * 16));
                                                            gm_b16_8 t419 = GM_LD(gm_b16_8, ((uint8_t *)&t418));
                                                            gm_f_store_at_ktabiji((void *)&gm_l69, (void *)NULL, cx, NULL, t412, t413, t414, t415, t419);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        uint8_t t420 = (uint8_t)!((((uint8_t *)&gm_l69))[0] != 0);
                                                        if (t420) {
                                                        } else {
                                                            gm_t76123gfet73g t421 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l69) + 8));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t421);
                                                            goto gm_fdone;
                                                        }
                                                        gm_b16_8 t422 = gm_l6;
                                                        gm_f_fill_abmf5g5(t422, ((uint8_t)0ULL));
                                                        {
                                                            GM_ST(uint8_t, (uint8_t *)&gm_l67 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&gm_l67 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&gm_l67 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&gm_l67 + 8, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&gm_l67 + 16, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&gm_l67 + 24, 0);
                                                            ((uint8_t *)&gm_l67)[0] = 0;
                                                            GM_ST(gm_b0_1, ((uint8_t *)&gm_l67 + 8), GM_ZERO(gm_b0_1));
                                                        }
                                                    } else {
                                                        void * t423 = gm_l0;
                                                        gm_t88rcucg1b7uk t424 = gm_l5;
                                                        gm_b16_8 t425 = gm_l6;
                                                        gm_b16_8 t426 = gm_l28;
                                                        gm_b16_8 t427 = GM_LD(gm_b16_8, ((uint8_t *)&t426));
                                                        gm_b0_1 t428 = gm_f_make_some_tvb9ubk((void *)NULL, cx, NULL, t423, t424, t425, t427);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        GM_ST(uint8_t, (uint8_t *)&gm_l67 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&gm_l67 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&gm_l67 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l67 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l67 + 16, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l67 + 24, 0);
                                                        ((uint8_t *)&gm_l67)[0] = 0;
                                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l67 + 8), GM_ZERO(gm_b0_1));
                                                    }
                                                    {
                                                        memmove(((uint8_t *)&gm_l64), ((uint8_t *)&gm_l67), 32);
                                                    }
                                                    goto gm_lb28;
                                                }
gm_lb38:;
                                                {
                                                    uint8_t t429 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                                                    uint8_t t430 = (uint8_t)(t429 == ((uint8_t)72ULL));
                                                    if (!t430) {
                                                        goto gm_lb39;
                                                    }
                                                    gm_t9qkh0rsooc8d t431 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l2) + 4));
                                                    gm_l29 = t431;
                                                    void * t432 = gm_l0;
                                                    gm_t88rcucg1b7uk t433 = gm_l26;
                                                    gm_b16_8 t434 = gm_l28;
                                                    gm_b16_8 t435 = GM_LD(gm_b16_8, ((uint8_t *)&t434));
                                                    unsigned __int128 t436 = gm_f_get_int_pg7p4gc(t432, GM_CONV(gm_csguankko4lmhd, t433), t435);
                                                    gm_l30 = t436;
                                                    void * t437 = gm_l0;
                                                    gm_t88rcucg1b7uk t438 = gm_l26;
                                                    void * t439 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                    uint64_t t440 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t440)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t440, gm_srccp2mbkjs1vn4, 93, 36);
                                                    gm_b16_8 t441 = GM_LD(gm_b16_8, (((uint8_t *)t439) + (uintptr_t)((uint64_t)1ULL) * 16));
                                                    gm_b16_8 t442 = GM_LD(gm_b16_8, ((uint8_t *)&t441));
                                                    unsigned __int128 t443 = gm_f_get_int_pg7p4gc(t437, GM_CONV(gm_csguankko4lmhd, t438), t442);
                                                    gm_l31 = t443;
                                                    void * t444 = gm_l0;
                                                    gm_t88rcucg1b7uk t445 = gm_l26;
                                                    gm_tg5lql6itufk7 t446 = gm_f_int_info_ulcevdv(t444, GM_CONV(gm_csguankko4lmhd, t445));
                                                    gm_l71 = t446;
                                                    uint8_t t447 = (uint8_t)((((uint8_t *)&gm_l71))[8] != 0);
                                                    if (t447) {
                                                        gm_ttovhfee8mf28 t448 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l71));
                                                        gm_l70 = t448;
                                                    } else {
                                                        gm_ttovhfee8mf28 t449;
                                                        GM_ST(uint8_t, (uint8_t *)&t449 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t449 + 2, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t449 + 0), ((uint8_t)0));
                                                        GM_ST(uint32_t, ((uint8_t *)&t449 + 4), ((uint32_t)0ULL));
                                                        gm_l70 = t449;
                                                    }
                                                    gm_ttovhfee8mf28 t450 = gm_l70;
                                                    gm_l72 = t450;
                                                    uint8_t t451 = GM_LD(uint8_t, ((uint8_t *)&gm_l72));
                                                    gm_l32 = t451;
                                                    {
                                                        {
                                                            uint8_t t452 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t453 = (uint8_t)(t452 == ((uint8_t)0ULL));
                                                            if (!t453) {
                                                                goto gm_lb41;
                                                            }
                                                            unsigned __int128 t454 = gm_l30;
                                                            unsigned __int128 t455 = gm_l31;
                                                            unsigned __int128 t456 = (unsigned __int128)((unsigned __int128)t454 + (unsigned __int128)t455);
                                                            gm_l33 = t456;
                                                            goto gm_lb40;
                                                        }
gm_lb41:;
                                                        {
                                                            uint8_t t457 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t458 = (uint8_t)(t457 == ((uint8_t)1ULL));
                                                            if (!t458) {
                                                                goto gm_lb42;
                                                            }
                                                            unsigned __int128 t459 = gm_l30;
                                                            unsigned __int128 t460 = gm_l31;
                                                            unsigned __int128 t461 = (unsigned __int128)((unsigned __int128)t459 - (unsigned __int128)t460);
                                                            gm_l33 = t461;
                                                            goto gm_lb40;
                                                        }
gm_lb42:;
                                                        {
                                                            uint8_t t462 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t463 = (uint8_t)(t462 == ((uint8_t)2ULL));
                                                            if (!t463) {
                                                                goto gm_lb43;
                                                            }
                                                            unsigned __int128 t464 = gm_l30;
                                                            unsigned __int128 t465 = gm_l31;
                                                            unsigned __int128 t466 = (unsigned __int128)(t464 & t465);
                                                            gm_l33 = t466;
                                                            goto gm_lb40;
                                                        }
gm_lb43:;
                                                        {
                                                            uint8_t t467 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t468 = (uint8_t)(t467 == ((uint8_t)3ULL));
                                                            if (!t468) {
                                                                goto gm_lb44;
                                                            }
                                                            unsigned __int128 t469 = gm_l30;
                                                            unsigned __int128 t470 = gm_l31;
                                                            unsigned __int128 t471 = (unsigned __int128)(t469 | t470);
                                                            gm_l33 = t471;
                                                            goto gm_lb40;
                                                        }
gm_lb44:;
                                                        {
                                                            uint8_t t472 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t473 = (uint8_t)(t472 == ((uint8_t)4ULL));
                                                            if (!t473) {
                                                                goto gm_lb45;
                                                            }
                                                            unsigned __int128 t474 = gm_l30;
                                                            unsigned __int128 t475 = gm_l31;
                                                            unsigned __int128 t476 = (unsigned __int128)(t474 ^ t475);
                                                            gm_l33 = t476;
                                                            goto gm_lb40;
                                                        }
gm_lb45:;
                                                        {
                                                            uint8_t t477 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t478 = (uint8_t)(t477 == ((uint8_t)5ULL));
                                                            if (!t478) {
                                                                goto gm_lb46;
                                                            }
                                                            uint8_t t479 = gm_l32;
                                                            if (t479) {
                                                                unsigned __int128 t480 = gm_l31;
                                                                __int128 t481;
                                                                memset(&t481, 0, sizeof t481); memcpy(&t481, ((uint8_t *)&t480), sizeof t481 < 16 ? sizeof t481 : 16);
                                                                unsigned __int128 t482 = gm_l30;
                                                                __int128 t483;
                                                                memset(&t483, 0, sizeof t483); memcpy(&t483, ((uint8_t *)&t482), sizeof t483 < 16 ? sizeof t483 : 16);
                                                                uint8_t t484 = (t481 > t483);
                                                                gm_l75 = t484;
                                                            } else {
                                                                gm_l75 = ((uint8_t)0);
                                                            }
                                                            uint8_t t485 = gm_l75;
                                                            if (t485) {
                                                                gm_l74 = ((uint8_t)1);
                                                            } else {
                                                                uint8_t t486 = gm_l32;
                                                                uint8_t t487 = (uint8_t)!t486;
                                                                if (t487) {
                                                                    unsigned __int128 t488 = gm_l31;
                                                                    unsigned __int128 t489 = gm_l30;
                                                                    uint8_t t490 = (t488 > t489);
                                                                    gm_l76 = t490;
                                                                } else {
                                                                    gm_l76 = ((uint8_t)0);
                                                                }
                                                                uint8_t t491 = gm_l76;
                                                                gm_l74 = t491;
                                                            }
                                                            uint8_t t492 = gm_l74;
                                                            if (t492) {
                                                                unsigned __int128 t493 = gm_l31;
                                                                gm_l73 = t493;
                                                            } else {
                                                                unsigned __int128 t494 = gm_l30;
                                                                gm_l73 = t494;
                                                            }
                                                            unsigned __int128 t495 = gm_l73;
                                                            gm_l33 = t495;
                                                            goto gm_lb40;
                                                        }
gm_lb46:;
                                                        {
                                                            uint8_t t496 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                                            uint8_t t497 = (uint8_t)(t496 == ((uint8_t)6ULL));
                                                            if (!t497) {
                                                                goto gm_lb47;
                                                            }
                                                            uint8_t t498 = gm_l32;
                                                            if (t498) {
                                                                unsigned __int128 t499 = gm_l31;
                                                                __int128 t500;
                                                                memset(&t500, 0, sizeof t500); memcpy(&t500, ((uint8_t *)&t499), sizeof t500 < 16 ? sizeof t500 : 16);
                                                                unsigned __int128 t501 = gm_l30;
                                                                __int128 t502;
                                                                memset(&t502, 0, sizeof t502); memcpy(&t502, ((uint8_t *)&t501), sizeof t502 < 16 ? sizeof t502 : 16);
                                                                uint8_t t503 = (t500 < t502);
                                                                gm_l79 = t503;
                                                            } else {
                                                                gm_l79 = ((uint8_t)0);
                                                            }
                                                            uint8_t t504 = gm_l79;
                                                            if (t504) {
                                                                gm_l78 = ((uint8_t)1);
                                                            } else {
                                                                uint8_t t505 = gm_l32;
                                                                uint8_t t506 = (uint8_t)!t505;
                                                                if (t506) {
                                                                    unsigned __int128 t507 = gm_l31;
                                                                    unsigned __int128 t508 = gm_l30;
                                                                    uint8_t t509 = (t507 < t508);
                                                                    gm_l80 = t509;
                                                                } else {
                                                                    gm_l80 = ((uint8_t)0);
                                                                }
                                                                uint8_t t510 = gm_l80;
                                                                gm_l78 = t510;
                                                            }
                                                            uint8_t t511 = gm_l78;
                                                            if (t511) {
                                                                unsigned __int128 t512 = gm_l31;
                                                                gm_l77 = t512;
                                                            } else {
                                                                unsigned __int128 t513 = gm_l30;
                                                                gm_l77 = t513;
                                                            }
                                                            unsigned __int128 t514 = gm_l77;
                                                            gm_l33 = t514;
                                                            goto gm_lb40;
                                                        }
gm_lb47:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srccp2mbkjs1vn4, 95, 27);
                                                    }
gm_lb40:;
                                                    void * t515 = gm_l0;
                                                    void * t516 = gm_l0;
                                                    gm_t88rcucg1b7uk t517 = gm_l26;
                                                    uint64_t t518 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t516, t517);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t519 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t515, t518);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l34 = t519;
                                                    void * t520 = gm_l0;
                                                    gm_b16_8 t521 = gm_l34;
                                                    unsigned __int128 t522 = gm_l33;
                                                    gm_f_put_uint_cddin99(t520, t521, t522);
                                                    {
                                                        void * t523 = gm_l0;
                                                        gm_tl874t2atnlh3 t524 = gm_l1;
                                                        uint64_t t525 = gm_l25;
                                                        uint64_t t526 = gm_l27;
                                                        gm_b16_8 t527 = gm_l34;
                                                        gm_b16_8 t528 = GM_LD(gm_b16_8, ((uint8_t *)&t527));
                                                        gm_f_store_at_ktabiji((void *)&gm_l81, (void *)NULL, cx, NULL, t523, t524, t525, t526, t528);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t529 = (uint8_t)!((((uint8_t *)&gm_l81))[0] != 0);
                                                    if (t529) {
                                                    } else {
                                                        gm_t76123gfet73g t530 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l81) + 8));
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t530);
                                                        goto gm_fdone;
                                                    }
                                                    gm_b16_8 t531 = gm_l6;
                                                    gm_b16_8 t532 = gm_l28;
                                                    gm_b16_8 t533 = GM_LD(gm_b16_8, ((uint8_t *)&t532));
                                                    gm_f_copy_from_f7j6p05(t531, t533);
                                                    {
                                                        GM_ST(uint8_t, (uint8_t *)&gm_l64 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&gm_l64 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&gm_l64 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 16, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&gm_l64 + 24, 0);
                                                        ((uint8_t *)&gm_l64)[0] = 0;
                                                        GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 8), GM_ZERO(gm_b0_1));
                                                    }
                                                    goto gm_lb28;
                                                }
gm_lb39:;
                                            }
                                            {
                                                {
                                                    GM_ST(uint8_t, (uint8_t *)&gm_l64 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&gm_l64 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&gm_l64 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l64 + 8, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l64 + 16, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&gm_l64 + 24, 0);
                                                    ((uint8_t *)&gm_l64)[0] = 0;
                                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l64 + 8), GM_ZERO(gm_b0_1));
                                                    goto gm_lb28;
                                                }
gm_lb48:;
                                                gm_trap("no match arm matched the scrutinee", gm_srccp2mbkjs1vn4, 76, 9);
                                            }
                                        }
gm_lb28:;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l61), ((uint8_t *)&gm_l64), 32);
                                        goto gm_lb26;
                                    }
                                }
gm_lb27:;
                            }
                            {
                                void * t534 = gm_l0;
                                gm_tl874t2atnlh3 t535 = gm_l1;
                                gm_b16_8 t536;
                                GM_ST(void *, (uint8_t *)&t536, (void *)(gm_s8pst1ovjhtbk));
                                GM_ST(uintptr_t, (uint8_t *)&t536 + 8, (uintptr_t)(70));
                                gm_t76123gfet73g t537;
                                gm_f_trap_qh84l9d((void *)&t537, (void *)NULL, cx, NULL, t534, t535, t536);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t537);
                                goto gm_fdone;
                                gm_l61 = GM_ZERO(gm_tcfa6l7reoosn);
                            }
                        }
gm_lb26:;
                    }
                    {
                        memmove(((uint8_t *)&gm_l53), ((uint8_t *)&gm_l61), 32);
                        goto gm_lb1;
                    }
                }
gm_lb17:;
            }
            {
                {
                    uint8_t t538 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t539 = (uint8_t)(t538 == ((uint8_t)73ULL));
                    if (!t539) {
                        goto gm_lb49;
                    }
                    GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                    ((uint8_t *)&gm_l53)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb49:;
                {
                    uint8_t t540 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t541 = (uint8_t)(t540 == ((uint8_t)83ULL));
                    if (!t541) {
                        goto gm_lb50;
                    }
                    {
                        {
                            {
                                void * t542 = gm_l0;
                                void * t543 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t544 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t544)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t544, gm_srccp2mbkjs1vn4, 114, 34);
                                void * t545 = GM_LD(void *, (((uint8_t *)t543) + (uintptr_t)((uint64_t)0ULL) * 8));
                                gm_t88rcucg1b7uk t546 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t545) + 56));
                                gm_f_kind_htv6093((void *)&gm_l83, t542, GM_CONV(gm_csguankko4lmhd, t546));
                            }
                            uint8_t t547 = GM_LD(uint8_t, (((uint8_t *)&gm_l83) + 0));
                            uint8_t t548 = (uint8_t)(t547 == ((uint8_t)10ULL));
                            if (!t548) {
                                goto gm_lb52;
                            }
                            gm_t88rcucg1b7uk t549 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l83) + 8) + 4));
                            gm_l35 = t549;
                            void * t550 = gm_l0;
                            void * t551 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t552 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t552)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t552, gm_srccp2mbkjs1vn4, 115, 28);
                            gm_b16_8 t553 = GM_LD(gm_b16_8, (((uint8_t *)t551) + (uintptr_t)((uint64_t)0ULL) * 16));
                            gm_b16_8 t554 = GM_LD(gm_b16_8, ((uint8_t *)&t553));
                            gm_t2lqu8jsj511d t555 = gm_f_slice_parts_1se5hu4(t550, t554);
                            gm_l36 = t555;
                            void * t556 = gm_l0;
                            void * t557 = GM_LD(void *, ((uint8_t *)&gm_l4));
                            uint64_t t558 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t558)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t558, gm_srccp2mbkjs1vn4, 116, 28);
                            gm_b16_8 t559 = GM_LD(gm_b16_8, (((uint8_t *)t557) + (uintptr_t)((uint64_t)1ULL) * 16));
                            gm_b16_8 t560 = GM_LD(gm_b16_8, ((uint8_t *)&t559));
                            gm_t2lqu8jsj511d t561 = gm_f_slice_parts_1se5hu4(t556, t560);
                            gm_l37 = t561;
                            uint64_t t562 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                            void * t563 = gm_l0;
                            gm_t88rcucg1b7uk t564 = gm_l35;
                            uint64_t t565 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t563, t564);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint64_t r566; bool o567 = __builtin_mul_overflow(t562, t565, &r566);
                            if (o567) gm_trap("integer overflow in `*`", gm_srccp2mbkjs1vn4, 117, 14);
                            uint64_t t568 = r566;
                            gm_l38 = t568;
                            uint64_t t569 = gm_l38;
                            uint8_t t570 = ((t569 == ((uint64_t)0ULL)));
                            if (t570) {
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 24, 0);
                                ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), GM_ZERO(gm_b0_1));
                                goto gm_fdone;
                            }
                            {
                                void * t571 = gm_l0;
                                void * t572 = (void *)(((uint8_t *)t571) + 112);
                                uint64_t t573 = GM_LD(uint64_t, ((uint8_t *)&gm_l37));
                                uint64_t t574 = gm_l38;
                                gm_f_read_u6r4vns((void *)&gm_l84, t572, t573, t574, ((uint64_t)1ULL));
                            }
                            uint8_t t575 = (uint8_t)!((((uint8_t *)&gm_l84))[0] != 0);
                            if (t575) {
                                gm_b16_8 t576 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l84) + 8));
                                gm_l40 = t576;
                            } else {
                                {
                                    memmove(((uint8_t *)&F.l39), (((uint8_t *)&gm_l84) + 8), 40);
                                }
                                {
                                    void * t577 = gm_l0;
                                    gm_tl874t2atnlh3 t578 = gm_l1;
                                    gm_t76123gfet73g t579;
                                    gm_f_mem_trap_ecogko0((void *)&t579, (void *)NULL, cx, NULL, t577, t578, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l39)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t579);
                                    goto gm_fdone;
                                }
                            }
                            void * t580 = gm_l0;
                            uint64_t t581 = gm_l38;
                            gm_b16_8 t582 = gm_f_tmp_8k6u9c9((void *)NULL, cx, NULL, t580, t581);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l41 = t582;
                            gm_b16_8 t583 = gm_l41;
                            gm_b16_8 t584 = gm_l40;
                            gm_b16_8 t585 = GM_LD(gm_b16_8, ((uint8_t *)&t584));
                            gm_f_copy_from_f7j6p05(t583, t585);
                            {
                                void * t586 = gm_l0;
                                void * t587 = (void *)(((uint8_t *)t586) + 112);
                                uint64_t t588 = GM_LD(uint64_t, ((uint8_t *)&gm_l36));
                                gm_b16_8 t589 = gm_l41;
                                gm_b16_8 t590 = GM_LD(gm_b16_8, ((uint8_t *)&t589));
                                gm_f_write_5gub0ul((void *)&gm_l85, t587, t588, t590, ((uint64_t)1ULL));
                            }
                            uint8_t t591 = (uint8_t)!((((uint8_t *)&gm_l85))[0] != 0);
                            if (t591) {
                            } else {
                                {
                                    memmove(((uint8_t *)&F.l42), (((uint8_t *)&gm_l85) + 8), 40);
                                }
                                {
                                    void * t592 = gm_l0;
                                    gm_tl874t2atnlh3 t593 = gm_l1;
                                    gm_t76123gfet73g t594;
                                    gm_f_mem_trap_ecogko0((void *)&t594, (void *)NULL, cx, NULL, t592, t593, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l42)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t594);
                                    goto gm_fdone;
                                }
                            }
                            {
                                GM_ST(uint8_t, (uint8_t *)&gm_l82 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&gm_l82 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&gm_l82 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l82 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l82 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&gm_l82 + 24, 0);
                                ((uint8_t *)&gm_l82)[0] = 0;
                                GM_ST(gm_b0_1, ((uint8_t *)&gm_l82 + 8), GM_ZERO(gm_b0_1));
                            }
                            goto gm_lb51;
                        }
gm_lb52:;
                        {
                            void * t595 = gm_l0;
                            gm_tl874t2atnlh3 t596 = gm_l1;
                            gm_b16_8 t597;
                            GM_ST(void *, (uint8_t *)&t597, (void *)(gm_sp0ag7curvl4o));
                            GM_ST(uintptr_t, (uint8_t *)&t597 + 8, (uintptr_t)(41));
                            gm_t76123gfet73g t598;
                            gm_f_trap_qh84l9d((void *)&t598, (void *)NULL, cx, NULL, t595, t596, t597);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t598);
                            goto gm_fdone;
                        }
                        gm_l82 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
gm_lb51:;
                    memmove(((uint8_t *)&gm_l53), ((uint8_t *)&gm_l82), 32);
                    goto gm_lb1;
                }
gm_lb50:;
            }
            {
                {
                    uint8_t t599 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                    uint8_t t600 = (uint8_t)(t599 == ((uint8_t)64ULL));
                    if (!t600) {
                        goto gm_lb53;
                    }
                    void * t601 = gm_l0;
                    void * t602 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t603 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t603)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t603, gm_srccp2mbkjs1vn4, 126, 23);
                    gm_b16_8 t604 = GM_LD(gm_b16_8, (((uint8_t *)t602) + (uintptr_t)((uint64_t)0ULL) * 16));
                    gm_b16_8 t605 = GM_LD(gm_b16_8, ((uint8_t *)&t604));
                    uint64_t t606 = gm_f_ptr_of_b77b4c9(t601, t605);
                    gm_l43 = t606;
                    gm_l44 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            if (!((uint8_t)1)) {
                                goto gm_lb54;
                            }
                            {
                                void * t607 = gm_l0;
                                void * t608 = (void *)(((uint8_t *)t607) + 112);
                                uint64_t t609 = gm_l43;
                                uint64_t t610 = gm_l44;
                                uint64_t r611; bool o612 = __builtin_add_overflow(t609, t610, &r611);
                                if (o612) gm_trap("integer overflow in `+`", gm_srccp2mbkjs1vn4, 129, 29);
                                uint64_t t613 = r611;
                                gm_f_read_u6r4vns((void *)&gm_l86, t608, t613, ((uint64_t)1ULL), ((uint64_t)1ULL));
                                uint8_t t614 = (uint8_t)!((((uint8_t *)&gm_l86))[0] != 0);
                                if (t614) {
                                    gm_b16_8 t615 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l86) + 8));
                                    gm_l46 = t615;
                                } else {
                                    {
                                        memmove(((uint8_t *)&F.l45), (((uint8_t *)&gm_l86) + 8), 40);
                                    }
                                    {
                                        void * t616 = gm_l0;
                                        gm_tl874t2atnlh3 t617 = gm_l1;
                                        gm_t76123gfet73g t618;
                                        gm_f_mem_trap_ecogko0((void *)&t618, (void *)NULL, cx, NULL, t616, t617, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l45)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t618);
                                        goto gm_fdone;
                                    }
                                }
                                void * t619 = GM_LD(void *, ((uint8_t *)&gm_l46));
                                uint64_t t620 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t620)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t620, gm_srccp2mbkjs1vn4, 130, 16);
                                uint8_t t621 = GM_LD(uint8_t, (((uint8_t *)t619) + (uintptr_t)((uint64_t)0ULL) * 1));
                                uint8_t t622 = ((t621 == ((uint8_t)0ULL)));
                                if (t622) {
                                    goto gm_lb54;
                                }
                                uint64_t t623 = gm_l44;
                                uint64_t r624; bool o625 = __builtin_add_overflow(t623, ((uint64_t)1ULL), &r624);
                                if (o625) gm_trap("integer overflow in `+`", gm_srccp2mbkjs1vn4, 131, 13);
                                uint64_t t626 = r624;
                                gm_l44 = t626;
                            }
gm_lb56:;
                        }
                    }
gm_lb54:;
                    void * t627 = gm_l0;
                    gm_b16_8 t628 = gm_l6;
                    uint64_t t629 = gm_l44;
                    gm_f_put_u64_irp77r2(t627, t628, t629);
                    GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 16, 0);
                    GM_ST(uint64_t, (uint8_t *)&gm_l53 + 24, 0);
                    ((uint8_t *)&gm_l53)[0] = 0;
                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l53 + 8), GM_ZERO(gm_b0_1));
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    {
                        {
                            uint8_t t630 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t631 = (uint8_t)(t630 == ((uint8_t)62ULL));
                            if (!t631) {
                                goto gm_lb59;
                            }
                            goto gm_lb58;
                        }
gm_lb59:;
                        {
                            uint8_t t632 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
                            uint8_t t633 = (uint8_t)(t632 == ((uint8_t)63ULL));
                            if (!t633) {
                                goto gm_lb60;
                            }
                            goto gm_lb58;
                        }
gm_lb60:;
                        goto gm_lb57;
                    }
gm_lb58:;
                    gm_t15hmfia7l7vj t634 = gm_l2;
                    uint8_t t635 = GM_LD(uint8_t, (((uint8_t *)&t634) + 0));
                    uint8_t t636 = (uint8_t)((t635 == ((uint8_t)62ULL)));
                    gm_t15hmfia7l7vj t637;
                    GM_ST(uint8_t, (uint8_t *)&t637 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t637 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t637 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t637 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t637 + 0), ((uint8_t)62ULL));
                    if (t636) {
                        gm_t88rcucg1b7uk t638 = gm_l5;
                        gm_l47 = t638;
                    } else {
                        void * t639 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t640 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t640)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t640, gm_srccp2mbkjs1vn4, 136, 48);
                        void * t641 = GM_LD(void *, (((uint8_t *)t639) + (uintptr_t)((uint64_t)0ULL) * 8));
                        gm_t88rcucg1b7uk t642 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t641) + 56));
                        gm_l47 = t642;
                    }
                    void * t643 = gm_l0;
                    gm_t15hmfia7l7vj t644 = gm_l2;
                    uint8_t t645 = GM_LD(uint8_t, (((uint8_t *)&t644) + 0));
                    uint8_t t646 = (uint8_t)((t645 == ((uint8_t)62ULL)));
                    gm_t15hmfia7l7vj t647;
                    GM_ST(uint8_t, (uint8_t *)&t647 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t647 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t647 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t647 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t647 + 0), ((uint8_t)62ULL));
                    if (t646) {
                        void * t648 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t649 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t649)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t649, gm_srccp2mbkjs1vn4, 137, 50);
                        gm_b16_8 t650 = GM_LD(gm_b16_8, (((uint8_t *)t648) + (uintptr_t)((uint64_t)0ULL) * 16));
                        gm_b16_8 t651 = GM_LD(gm_b16_8, ((uint8_t *)&t650));
                        gm_l87 = t651;
                    } else {
                        void * t652 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t653 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t653)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t653, gm_srccp2mbkjs1vn4, 137, 60);
                        gm_b16_8 t654 = GM_LD(gm_b16_8, (((uint8_t *)t652) + (uintptr_t)((uint64_t)1ULL) * 16));
                        gm_b16_8 t655 = GM_LD(gm_b16_8, ((uint8_t *)&t654));
                        gm_l87 = t655;
                    }
                    gm_b16_8 t656 = gm_l87;
                    gm_t2lqu8jsj511d t657 = gm_f_slice_parts_1se5hu4(t643, t656);
                    gm_l48 = t657;
                    {
                        {
                            {
                                void * t658 = gm_l0;
                                gm_t88rcucg1b7uk t659 = gm_l47;
                                gm_f_kind_htv6093((void *)&gm_l89, t658, GM_CONV(gm_csguankko4lmhd, t659));
                            }
                            uint8_t t660 = GM_LD(uint8_t, (((uint8_t *)&gm_l89) + 0));
                            uint8_t t661 = (uint8_t)(t660 == ((uint8_t)11ULL));
                            if (!t661) {
                                goto gm_lb62;
                            }
                            uint64_t t662 = GM_LD(uint64_t, (((uint8_t *)&gm_l89) + 8));
                            gm_l49 = t662;
                            gm_t88rcucg1b7uk t663 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l89) + 8) + 8));
                            gm_l50 = t663;
                            {
                                {
                                    uint64_t t664 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                    uint64_t t665 = gm_l49;
                                    uint8_t t666 = (t664 < t665);
                                    if (!t666) {
                                        goto gm_lb64;
                                    }
                                    void * t667 = gm_l0;
                                    uint8_t t668 = gm_f_fast_23em7sv(t667);
                                    uint8_t t669 = (uint8_t)!t668;
                                    if (!t669) {
                                        goto gm_lb64;
                                    }
                                    gm_t15hmfia7l7vj t670 = gm_l2;
                                    uint8_t t671 = GM_LD(uint8_t, (((uint8_t *)&t670) + 0));
                                    uint8_t t672 = (uint8_t)((t671 == ((uint8_t)62ULL)));
                                    gm_t15hmfia7l7vj t673;
                                    GM_ST(uint8_t, (uint8_t *)&t673 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t673 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t673 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t673 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t673 + 0), ((uint8_t)62ULL));
                                    if (t672) {
                                        gm_b16_8 t674;
                                        GM_ST(void *, (uint8_t *)&t674, (void *)(gm_sqfrv3g5v9m2n));
                                        GM_ST(uintptr_t, (uint8_t *)&t674 + 8, (uintptr_t)(4));
                                        gm_l51 = t674;
                                    } else {
                                        gm_b16_8 t675;
                                        GM_ST(void *, (uint8_t *)&t675, (void *)(gm_s0ugop4l95o1j));
                                        GM_ST(uintptr_t, (uint8_t *)&t675 + 8, (uintptr_t)(5));
                                        gm_l51 = t675;
                                    }
                                    {
                                        void * t676 = gm_l0;
                                        gm_tl874t2atnlh3 t677 = gm_l1;
                                        gm_b16_8 t678 = gm_l51;
                                        uint64_t t679 = gm_l49;
                                        uint64_t t680 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                        gm_tgbgti82mf879 t681;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t681 + 0), t678);
                                        GM_ST(uint64_t, ((uint8_t *)&t681 + 16), t679);
                                        GM_ST(uint64_t, ((uint8_t *)&t681 + 24), t680);
                                        gm_b16_8 t682 = gm_f_format_37g0gks((void *)NULL, cx, NULL, &t681);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t683 = GM_LD(gm_b16_8, ((uint8_t *)&t682));
                                        gm_t76123gfet73g t684;
                                        gm_f_trap_qh84l9d((void *)&t684, (void *)NULL, cx, NULL, t676, t677, t683);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                        ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t684);
                                        goto gm_fdone;
                                    }
                                }
gm_lb64:;
                            }
gm_lb63:;
                            void * t685 = gm_l0;
                            gm_t88rcucg1b7uk t686 = gm_l50;
                            uint64_t t687 = gm_f_align_15fjgq1((void *)NULL, cx, NULL, t685, t686);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l52 = t687;
                            gm_t15hmfia7l7vj t688 = gm_l2;
                            uint8_t t689 = GM_LD(uint8_t, (((uint8_t *)&t688) + 0));
                            uint8_t t690 = (uint8_t)((t689 == ((uint8_t)62ULL)));
                            gm_t15hmfia7l7vj t691;
                            GM_ST(uint8_t, (uint8_t *)&t691 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t691 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t691 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t691 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t691 + 0), ((uint8_t)62ULL));
                            if (t690) {
                                {
                                    void * t692 = gm_l0;
                                    gm_tl874t2atnlh3 t693 = gm_l1;
                                    uint64_t t694 = GM_LD(uint64_t, ((uint8_t *)&gm_l48));
                                    uint64_t t695 = gm_l52;
                                    gm_b16_8 t696 = gm_l6;
                                    gm_f_load_at_6u81jcc((void *)&gm_l91, (void *)NULL, cx, NULL, t692, t693, t694, t695, t696);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t697 = (uint8_t)!((((uint8_t *)&gm_l91))[0] != 0);
                                if (t697) {
                                } else {
                                    gm_t76123gfet73g t698 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l91) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t698);
                                    goto gm_fdone;
                                }
                                {
                                    GM_ST(uint8_t, (uint8_t *)&gm_l90 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l90 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l90 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l90 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l90 + 16, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l90 + 24, 0);
                                    ((uint8_t *)&gm_l90)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l90 + 8), GM_ZERO(gm_b0_1));
                                }
                            } else {
                                {
                                    void * t699 = gm_l0;
                                    gm_tl874t2atnlh3 t700 = gm_l1;
                                    uint64_t t701 = GM_LD(uint64_t, ((uint8_t *)&gm_l48));
                                    uint64_t t702 = gm_l52;
                                    void * t703 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t704 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t704)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t704, gm_srccp2mbkjs1vn4, 144, 105);
                                    gm_b16_8 t705 = GM_LD(gm_b16_8, (((uint8_t *)t703) + (uintptr_t)((uint64_t)0ULL) * 16));
                                    gm_b16_8 t706 = GM_LD(gm_b16_8, ((uint8_t *)&t705));
                                    gm_f_store_at_ktabiji((void *)&gm_l92, (void *)NULL, cx, NULL, t699, t700, t701, t702, t706);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                uint8_t t707 = (uint8_t)!((((uint8_t *)&gm_l92))[0] != 0);
                                if (t707) {
                                } else {
                                    gm_t76123gfet73g t708 = GM_LD(gm_t76123gfet73g, (((uint8_t *)&gm_l92) + 8));
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                                    ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                                    GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t708);
                                    goto gm_fdone;
                                }
                                {
                                    GM_ST(uint8_t, (uint8_t *)&gm_l90 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&gm_l90 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&gm_l90 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l90 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l90 + 16, 0);
                                    GM_ST(uint64_t, (uint8_t *)&gm_l90 + 24, 0);
                                    ((uint8_t *)&gm_l90)[0] = 0;
                                    GM_ST(gm_b0_1, ((uint8_t *)&gm_l90 + 8), GM_ZERO(gm_b0_1));
                                }
                            }
                            {
                                memmove(((uint8_t *)&gm_l88), ((uint8_t *)&gm_l90), 32);
                            }
                            goto gm_lb61;
                        }
gm_lb62:;
                        {
                            void * t709 = gm_l0;
                            gm_tl874t2atnlh3 t710 = gm_l1;
                            gm_b16_8 t711;
                            GM_ST(void *, (uint8_t *)&t711, (void *)(gm_s2qp8mqi0c2le));
                            GM_ST(uintptr_t, (uint8_t *)&t711 + 8, (uintptr_t)(47));
                            gm_t76123gfet73g t712;
                            gm_f_trap_qh84l9d((void *)&t712, (void *)NULL, cx, NULL, t709, t710, t711);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 4, 0);
                            ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out))[0] = 1;
                            GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_tcfa6l7reoosn *)gm_out) + 8), t712);
                            goto gm_fdone;
                        }
                        gm_l88 = GM_ZERO(gm_tcfa6l7reoosn);
                    }
gm_lb61:;
                    memmove(((uint8_t *)&gm_l53), ((uint8_t *)&gm_l88), 32);
                    goto gm_lb1;
                }
gm_lb57:;
            }
            {
                {
                    {
                        void * t713 = gm_l0;
                        gm_tl874t2atnlh3 t714 = gm_l1;
                        gm_b16_8 t715;
                        GM_ST(void *, (uint8_t *)&t715, (void *)(gm_s1gjt02j7um1i));
                        GM_ST(uintptr_t, (uint8_t *)&t715 + 8, (uintptr_t)(36));
                        gm_t76123gfet73g t716;
                        gm_f_trap_qh84l9d((void *)&t716, (void *)NULL, cx, NULL, t713, t714, t715);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&gm_l53 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l53 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l53 + 4, 0);
                        ((uint8_t *)&gm_l53)[0] = 1;
                        GM_ST(gm_t76123gfet73g, ((uint8_t *)&gm_l53 + 8), t716);
                    }
                    goto gm_lb1;
                }
gm_lb65:;
                gm_trap("no match arm matched the scrutinee", gm_srccp2mbkjs1vn4, 9, 144);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l53), 32);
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
inline __attribute__((aligned(4))) void gm_f_tag_site_msl07u1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t2lqu8jsj511d a2, uint64_t a3, uint64_t a4) {
    struct gm_fr_tag_site_msl07u1 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t2lqu8jsj511d gm_l2; /* file */
    uint64_t gm_l3; /* line */
    uint64_t gm_l4; /* column */
    gm_b16_8 gm_l6; /* name */
    GM_STACK_CHECK(&F, 378u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_b16_8 gm_l7;
    gm_t934k1j7u70ct gm_l8;
    uint64_t t2 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        gm_b16_8 t4;
        GM_ST(void *, (uint8_t *)&t4, (void *)(gm_sr4qbrk6tlgaa));
        GM_ST(uintptr_t, (uint8_t *)&t4 + 8, (uintptr_t)(0));
        gm_l6 = t4;
    } else {
        void * t5 = gm_l0;
        void * t6 = (void *)(((uint8_t *)t5) + 112);
        uint64_t t7 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_f_read_u6r4vns((void *)&gm_l8, t6, t7, t8, ((uint64_t)1ULL));
        uint8_t t9 = (uint8_t)!((((uint8_t *)&gm_l8))[0] != 0);
        if (t9) {
            gm_b16_8 t10 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l8) + 8));
            gm_l7 = t10;
        } else {
            {
                memmove(((uint8_t *)&F.l5), (((uint8_t *)&gm_l8) + 8), 40);
            }
            {
                void * t11 = gm_l0;
                gm_tl874t2atnlh3 t12 = gm_l1;
                gm_t76123gfet73g t13;
                gm_f_mem_trap_ecogko0((void *)&t13, (void *)NULL, cx, NULL, t11, t12, &(*(gm_tpekhfs32op0f *)((uint8_t *)&F.l5)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 4, 0);
                ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out))[0] = 1;
                GM_ST(gm_t76123gfet73g, ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 8), t13);
                goto gm_fdone;
            }
        }
        gm_b16_8 t14 = gm_l7;
        gm_b16_8 t15 = GM_LD(gm_b16_8, ((uint8_t *)&t14));
        gm_l6 = t15;
    }
    {
        gm_b16_8 t16 = gm_l6;
        uint64_t t17 = gm_l3;
        uint64_t t18 = gm_l4;
        gm_tgbgti82mf879 t19;
        GM_ST(gm_b16_8, ((uint8_t *)&t19 + 0), t16);
        GM_ST(uint64_t, ((uint8_t *)&t19 + 16), t17);
        GM_ST(uint64_t, ((uint8_t *)&t19 + 24), t18);
        gm_b16_8 t20 = gm_f_format_bv13gdl((void *)NULL, cx, NULL, &t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&t20));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 24, 0);
        ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out))[0] = 0;
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_td0ept12e7q8b *)gm_out) + 8), t21);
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
