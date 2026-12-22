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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c50isunhcrj_t;
typedef struct { const void *f0; uint8_t f1[8]; const void *f2; uint8_t f3[8]; const void *f4; uint8_t f5[8]; const void *f6; uint8_t f7[8]; const void *f8; uint8_t f9[8]; const void *f10; uint8_t f11[8]; const void *f12; uint8_t f13[8]; const void *f14; uint8_t f15[8]; const void *f16; uint8_t f17[8]; const void *f18; uint8_t f19[8]; const void *f20; uint8_t f21[8]; const void *f22; uint8_t f23[8]; const void *f24; uint8_t f25[8]; const void *f26; uint8_t f27[8]; const void *f28; uint8_t f29[8]; const void *f30; uint8_t f31[8]; const void *f32; uint8_t f33[8]; const void *f34; uint8_t f35[8]; const void *f36; uint8_t f37[8]; const void *f38; uint8_t f39[8]; const void *f40; uint8_t f41[8]; const void *f42; uint8_t f43[8]; const void *f44; uint8_t f45[8]; const void *f46; uint8_t f47[8]; const void *f48; uint8_t f49[8]; const void *f50; uint8_t f51[8]; const void *f52; uint8_t f53[8]; const void *f54; uint8_t f55[8]; const void *f56; uint8_t f57[8]; const void *f58; uint8_t f59[8]; const void *f60; uint8_t f61[8]; const void *f62; uint8_t f63[8]; const void *f64; uint8_t f65[8]; const void *f66; uint8_t f67[8]; const void *f68; uint8_t f69[8]; const void *f70; uint8_t f71[8]; const void *f72; uint8_t f73[8]; const void *f74; uint8_t f75[8]; const void *f76; uint8_t f77[8]; const void *f78; uint8_t f79[8]; const void *f80; uint8_t f81[8]; const void *f82; uint8_t f83[8]; const void *f84; uint8_t f85[8]; const void *f86; uint8_t f87[8]; const void *f88; uint8_t f89[8]; const void *f90; uint8_t f91[8]; const void *f92; uint8_t f93[8]; const void *f94; uint8_t f95[8]; const void *f96; uint8_t f97[8]; const void *f98; uint8_t f99[8]; const void *f100; uint8_t f101[8]; const void *f102; uint8_t f103[8]; const void *f104; uint8_t f105[8]; const void *f106; uint8_t f107[8]; const void *f108; uint8_t f109[8]; const void *f110; uint8_t f111[8]; const void *f112; uint8_t f113[8]; const void *f114; uint8_t f115[8]; const void *f116; uint8_t f117[8]; const void *f118; uint8_t f119[8]; const void *f120; uint8_t f121[8]; const void *f122; uint8_t f123[8]; const void *f124; uint8_t f125[8]; const void *f126; uint8_t f127[8]; const void *f128; uint8_t f129[8]; const void *f130; uint8_t f131[8]; const void *f132; uint8_t f133[8]; const void *f134; uint8_t f135[8]; const void *f136; uint8_t f137[8]; const void *f138; uint8_t f139[8]; const void *f140; uint8_t f141[8]; const void *f142; uint8_t f143[8]; const void *f144; uint8_t f145[8]; const void *f146; uint8_t f147[8]; const void *f148; uint8_t f149[8]; const void *f150; uint8_t f151[8]; const void *f152; uint8_t f153[8]; const void *f154; uint8_t f155[8]; const void *f156; uint8_t f157[8]; const void *f158; uint8_t f159[8]; const void *f160; uint8_t f161[8]; const void *f162; uint8_t f163[8]; const void *f164; uint8_t f165[8]; const void *f166; uint8_t f167[8]; const void *f168; uint8_t f169[8]; const void *f170; uint8_t f171[8]; const void *f172; uint8_t f173[8]; const void *f174; uint8_t f175[8]; const void *f176; uint8_t f177[8]; const void *f178; uint8_t f179[8]; const void *f180; uint8_t f181[8]; const void *f182; uint8_t f183[8]; const void *f184; uint8_t f185[8]; const void *f186; uint8_t f187[8]; const void *f188; uint8_t f189[8]; const void *f190; uint8_t f191[8]; const void *f192; uint8_t f193[8]; const void *f194; uint8_t f195[8]; const void *f196; uint8_t f197[8]; const void *f198; uint8_t f199[8]; const void *f200; uint8_t f201[8]; const void *f202; uint8_t f203[8]; const void *f204; uint8_t f205[8]; const void *f206; uint8_t f207[8]; const void *f208; uint8_t f209[8]; const void *f210; uint8_t f211[8]; const void *f212; uint8_t f213[8]; const void *f214; uint8_t f215[8]; const void *f216; uint8_t f217[8]; const void *f218; uint8_t f219[8]; const void *f220; uint8_t f221[8]; const void *f222; uint8_t f223[8]; const void *f224; uint8_t f225[8]; const void *f226; uint8_t f227[8]; const void *f228; uint8_t f229[8]; const void *f230; uint8_t f231[8]; const void *f232; uint8_t f233[8]; const void *f234; uint8_t f235[8]; const void *f236; uint8_t f237[8]; const void *f238; uint8_t f239[8]; const void *f240; uint8_t f241[8]; const void *f242; uint8_t f243[8]; const void *f244; uint8_t f245[8]; const void *f246; uint8_t f247[8]; const void *f248; uint8_t f249[8]; const void *f250; uint8_t f251[8]; const void *f252; uint8_t f253[8]; const void *f254; uint8_t f255[8]; const void *f256; uint8_t f257[8]; const void *f258; uint8_t f259[8]; const void *f260; uint8_t f261[8]; const void *f262; uint8_t f263[8]; const void *f264; uint8_t f265[8]; const void *f266; uint8_t f267[8]; const void *f268; uint8_t f269[8]; const void *f270; uint8_t f271[8]; const void *f272; uint8_t f273[8]; const void *f274; uint8_t f275[8]; const void *f276; uint8_t f277[8]; const void *f278; uint8_t f279[8]; const void *f280; uint8_t f281[8]; const void *f282; uint8_t f283[8]; const void *f284; uint8_t f285[8]; const void *f286; uint8_t f287[8]; const void *f288; uint8_t f289[8]; const void *f290; uint8_t f291[8]; const void *f292; uint8_t f293[8]; const void *f294; uint8_t f295[8]; const void *f296; uint8_t f297[8]; const void *f298; uint8_t f299[8]; const void *f300; uint8_t f301[8]; const void *f302; uint8_t f303[8]; const void *f304; uint8_t f305[8]; const void *f306; uint8_t f307[8]; const void *f308; uint8_t f309[8]; const void *f310; uint8_t f311[8]; const void *f312; uint8_t f313[8]; const void *f314; uint8_t f315[8]; const void *f316; uint8_t f317[8]; const void *f318; uint8_t f319[8]; const void *f320; uint8_t f321[8]; const void *f322; uint8_t f323[8]; const void *f324; uint8_t f325[8]; const void *f326; uint8_t f327[8]; const void *f328; uint8_t f329[8]; const void *f330; uint8_t f331[8]; const void *f332; uint8_t f333[8]; const void *f334; uint8_t f335[8]; const void *f336; uint8_t f337[8]; const void *f338; uint8_t f339[8]; const void *f340; uint8_t f341[8]; const void *f342; uint8_t f343[8]; const void *f344; uint8_t f345[8]; const void *f346; uint8_t f347[8]; const void *f348; uint8_t f349[8]; const void *f350; uint8_t f351[8]; const void *f352; uint8_t f353[8]; const void *f354; uint8_t f355[8]; const void *f356; uint8_t f357[8]; const void *f358; uint8_t f359[8]; const void *f360; uint8_t f361[8]; const void *f362; uint8_t f363[8]; const void *f364; uint8_t f365[8]; const void *f366; uint8_t f367[8]; const void *f368; uint8_t f369[8]; const void *f370; uint8_t f371[8]; const void *f372; uint8_t f373[8]; const void *f374; uint8_t f375[8]; const void *f376; uint8_t f377[8]; const void *f378; uint8_t f379[8]; const void *f380; uint8_t f381[8]; const void *f382; uint8_t f383[8]; const void *f384; uint8_t f385[8]; const void *f386; uint8_t f387[8]; const void *f388; uint8_t f389[8]; const void *f390; uint8_t f391[8]; const void *f392; uint8_t f393[8]; const void *f394; uint8_t f395[8]; const void *f396; uint8_t f397[8]; const void *f398; uint8_t f399[8]; const void *f400; uint8_t f401[8]; const void *f402; uint8_t f403[8]; const void *f404; uint8_t f405[8]; const void *f406; uint8_t f407[8]; const void *f408; uint8_t f409[8]; const void *f410; uint8_t f411[8]; const void *f412; uint8_t f413[8]; const void *f414; uint8_t f415[8]; const void *f416; uint8_t f417[8]; const void *f418; uint8_t f419[8]; const void *f420; uint8_t f421[8]; const void *f422; uint8_t f423[8]; const void *f424; uint8_t f425[8]; const void *f426; uint8_t f427[8]; const void *f428; uint8_t f429[8]; const void *f430; uint8_t f431[8]; const void *f432; uint8_t f433[8]; const void *f434; uint8_t f435[8]; const void *f436; uint8_t f437[8]; const void *f438; uint8_t f439[8]; const void *f440; uint8_t f441[8]; const void *f442; uint8_t f443[8]; const void *f444; uint8_t f445[8]; const void *f446; uint8_t f447[8]; const void *f448; uint8_t f449[8]; const void *f450; uint8_t f451[8]; const void *f452; uint8_t f453[8]; const void *f454; uint8_t f455[8]; const void *f456; uint8_t f457[8]; const void *f458; uint8_t f459[8]; const void *f460; uint8_t f461[8]; const void *f462; uint8_t f463[8]; const void *f464; uint8_t f465[8]; const void *f466; uint8_t f467[8]; const void *f468; uint8_t f469[8]; const void *f470; uint8_t f471[8]; const void *f472; uint8_t f473[8]; const void *f474; uint8_t f475[8]; const void *f476; uint8_t f477[8]; const void *f478; uint8_t f479[8]; const void *f480; uint8_t f481[8]; const void *f482; uint8_t f483[8]; const void *f484; uint8_t f485[8]; const void *f486; uint8_t f487[8]; const void *f488; uint8_t f489[8]; const void *f490; uint8_t f491[8]; const void *f492; uint8_t f493[8]; const void *f494; uint8_t f495[8]; const void *f496; uint8_t f497[8]; const void *f498; uint8_t f499[8]; const void *f500; uint8_t f501[8]; const void *f502; uint8_t f503[8]; const void *f504; uint8_t f505[8]; const void *f506; uint8_t f507[8]; const void *f508; uint8_t f509[8]; const void *f510; uint8_t f511[8]; const void *f512; uint8_t f513[8]; const void *f514; uint8_t f515[8]; const void *f516; uint8_t f517[8]; const void *f518; uint8_t f519[8]; const void *f520; uint8_t f521[8]; const void *f522; uint8_t f523[8]; const void *f524; uint8_t f525[8]; const void *f526; uint8_t f527[8]; const void *f528; uint8_t f529[8]; const void *f530; uint8_t f531[8]; const void *f532; uint8_t f533[8]; const void *f534; uint8_t f535[8]; const void *f536; uint8_t f537[8]; const void *f538; uint8_t f539[8]; const void *f540; uint8_t f541[8]; const void *f542; uint8_t f543[8]; const void *f544; uint8_t f545[8]; const void *f546; uint8_t f547[8]; const void *f548; uint8_t f549[8]; const void *f550; uint8_t f551[8]; const void *f552; uint8_t f553[8]; const void *f554; uint8_t f555[8]; const void *f556; uint8_t f557[8]; const void *f558; uint8_t f559[8]; const void *f560; uint8_t f561[8]; const void *f562; uint8_t f563[8]; const void *f564; uint8_t f565[8]; const void *f566; uint8_t f567[8]; const void *f568; uint8_t f569[8]; const void *f570; uint8_t f571[8]; const void *f572; uint8_t f573[8]; const void *f574; uint8_t f575[8]; const void *f576; uint8_t f577[8]; const void *f578; uint8_t f579[8]; const void *f580; uint8_t f581[8]; const void *f582; uint8_t f583[8]; const void *f584; uint8_t f585[8]; const void *f586; uint8_t f587[8]; const void *f588; uint8_t f589[8]; const void *f590; uint8_t f591[8]; const void *f592; uint8_t f593[8]; const void *f594; uint8_t f595[8]; const void *f596; uint8_t f597[8]; const void *f598; uint8_t f599[8]; const void *f600; uint8_t f601[8]; const void *f602; uint8_t f603[8]; const void *f604; uint8_t f605[8]; const void *f606; uint8_t f607[8]; const void *f608; uint8_t f609[8]; const void *f610; uint8_t f611[8]; const void *f612; uint8_t f613[8]; const void *f614; uint8_t f615[8]; const void *f616; uint8_t f617[8]; const void *f618; uint8_t f619[8]; const void *f620; uint8_t f621[8]; const void *f622; uint8_t f623[8]; const void *f624; uint8_t f625[8]; const void *f626; uint8_t f627[8]; const void *f628; uint8_t f629[8]; const void *f630; uint8_t f631[8]; const void *f632; uint8_t f633[8]; const void *f634; uint8_t f635[8]; const void *f636; uint8_t f637[8]; const void *f638; uint8_t f639[8]; const void *f640; uint8_t f641[8]; const void *f642; uint8_t f643[8]; const void *f644; uint8_t f645[8]; const void *f646; uint8_t f647[8]; const void *f648; uint8_t f649[8]; const void *f650; uint8_t f651[8]; const void *f652; uint8_t f653[8]; const void *f654; uint8_t f655[8]; const void *f656; uint8_t f657[8]; const void *f658; uint8_t f659[8]; const void *f660; uint8_t f661[8]; const void *f662; uint8_t f663[8]; const void *f664; uint8_t f665[8]; const void *f666; uint8_t f667[8]; const void *f668; uint8_t f669[8]; const void *f670; uint8_t f671[8]; const void *f672; uint8_t f673[8]; const void *f674; uint8_t f675[8]; const void *f676; uint8_t f677[8]; const void *f678; uint8_t f679[8]; const void *f680; uint8_t f681[8]; const void *f682; uint8_t f683[8]; const void *f684; uint8_t f685[8]; const void *f686; uint8_t f687[8]; const void *f688; uint8_t f689[8]; const void *f690; uint8_t f691[8]; const void *f692; uint8_t f693[8]; const void *f694; uint8_t f695[8]; const void *f696; uint8_t f697[8]; const void *f698; uint8_t f699[8]; const void *f700; uint8_t f701[8]; const void *f702; uint8_t f703[8]; const void *f704; uint8_t f705[8]; const void *f706; uint8_t f707[8]; const void *f708; uint8_t f709[8]; const void *f710; uint8_t f711[8]; const void *f712; uint8_t f713[8]; const void *f714; uint8_t f715[8]; const void *f716; uint8_t f717[8]; const void *f718; uint8_t f719[8]; const void *f720; uint8_t f721[8]; const void *f722; uint8_t f723[8]; const void *f724; uint8_t f725[8]; const void *f726; uint8_t f727[8]; const void *f728; uint8_t f729[8]; const void *f730; uint8_t f731[8]; const void *f732; uint8_t f733[8]; const void *f734; uint8_t f735[8]; const void *f736; uint8_t f737[8]; const void *f738; uint8_t f739[8]; const void *f740; uint8_t f741[8]; const void *f742; uint8_t f743[8]; const void *f744; uint8_t f745[8]; const void *f746; uint8_t f747[8]; const void *f748; uint8_t f749[8]; const void *f750; uint8_t f751[8]; const void *f752; uint8_t f753[8]; const void *f754; uint8_t f755[8]; const void *f756; uint8_t f757[8]; const void *f758; uint8_t f759[8]; const void *f760; uint8_t f761[8]; const void *f762; uint8_t f763[8]; const void *f764; uint8_t f765[8]; const void *f766; uint8_t f767[8]; const void *f768; uint8_t f769[8]; const void *f770; uint8_t f771[8]; const void *f772; uint8_t f773[8]; const void *f774; uint8_t f775[8]; const void *f776; uint8_t f777[8]; const void *f778; uint8_t f779[8]; const void *f780; uint8_t f781[8]; const void *f782; uint8_t f783[8]; const void *f784; uint8_t f785[8]; const void *f786; uint8_t f787[8]; const void *f788; uint8_t f789[8]; const void *f790; uint8_t f791[8]; const void *f792; uint8_t f793[8]; const void *f794; uint8_t f795[8]; const void *f796; uint8_t f797[8]; const void *f798; uint8_t f799[8]; const void *f800; uint8_t f801[8]; const void *f802; uint8_t f803[8]; const void *f804; uint8_t f805[8]; const void *f806; uint8_t f807[8]; const void *f808; uint8_t f809[8]; const void *f810; uint8_t f811[8]; const void *f812; uint8_t f813[8]; const void *f814; uint8_t f815[8]; const void *f816; uint8_t f817[8]; const void *f818; uint8_t f819[8]; const void *f820; uint8_t f821[8]; const void *f822; uint8_t f823[8]; const void *f824; uint8_t f825[8]; const void *f826; uint8_t f827[8]; const void *f828; uint8_t f829[8]; const void *f830; uint8_t f831[8]; const void *f832; uint8_t f833[8]; const void *f834; uint8_t f835[8]; const void *f836; uint8_t f837[8]; const void *f838; uint8_t f839[8]; const void *f840; uint8_t f841[8]; const void *f842; uint8_t f843[8]; const void *f844; uint8_t f845[8]; const void *f846; uint8_t f847[8]; const void *f848; uint8_t f849[8]; const void *f850; uint8_t f851[8]; const void *f852; uint8_t f853[8]; const void *f854; uint8_t f855[8]; const void *f856; uint8_t f857[8]; const void *f858; uint8_t f859[8]; const void *f860; uint8_t f861[8]; const void *f862; uint8_t f863[8]; const void *f864; uint8_t f865[8]; const void *f866; uint8_t f867[8]; const void *f868; uint8_t f869[8]; const void *f870; uint8_t f871[8]; const void *f872; uint8_t f873[8]; const void *f874; uint8_t f875[8]; const void *f876; uint8_t f877[8]; const void *f878; uint8_t f879[8]; const void *f880; uint8_t f881[8]; const void *f882; uint8_t f883[8]; const void *f884; uint8_t f885[8]; const void *f886; uint8_t f887[8]; const void *f888; uint8_t f889[8]; const void *f890; uint8_t f891[8]; const void *f892; uint8_t f893[8]; const void *f894; uint8_t f895[8]; const void *f896; uint8_t f897[8]; const void *f898; uint8_t f899[8]; const void *f900; uint8_t f901[8]; const void *f902; uint8_t f903[8]; const void *f904; uint8_t f905[8]; const void *f906; uint8_t f907[8]; const void *f908; uint8_t f909[8]; const void *f910; uint8_t f911[8]; const void *f912; uint8_t f913[8]; const void *f914; uint8_t f915[8]; const void *f916; uint8_t f917[8]; const void *f918; uint8_t f919[8]; const void *f920; uint8_t f921[8]; const void *f922; uint8_t f923[8]; const void *f924; uint8_t f925[8]; const void *f926; uint8_t f927[8]; const void *f928; uint8_t f929[8]; const void *f930; uint8_t f931[8]; const void *f932; uint8_t f933[8]; const void *f934; uint8_t f935[8]; const void *f936; uint8_t f937[8]; const void *f938; uint8_t f939[8]; const void *f940; uint8_t f941[8]; const void *f942; uint8_t f943[8]; const void *f944; uint8_t f945[8]; const void *f946; uint8_t f947[8]; const void *f948; uint8_t f949[8]; const void *f950; uint8_t f951[8]; const void *f952; uint8_t f953[8]; const void *f954; uint8_t f955[8]; const void *f956; uint8_t f957[8]; const void *f958; uint8_t f959[8]; const void *f960; uint8_t f961[8]; } gm_cshlke6jbah_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_csu9mkbsfpo_t;
typedef struct { const void *f0; uint8_t f1[8]; } gm_cuqbj62gqhf_2_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k4r4naur081_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k6gtpnn5q8m_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k77d1aiacq0_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kdpqmkpiene_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ke3mhat7da8_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ki39jj5pj1o_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kivb8gh6mgo_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjn1j0gvnde_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klsnit0dctq_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kpoqbp2trnu_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kq6te48ps2f_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ks032128i75_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ks677q1halv_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ksh8j8abt9c_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kt4cqvsqr1t_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kvcs84tuhj5_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_for_body_48j23nk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_qe1ttcc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_body_rb4acgi {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* parts */
    gm_b0_1 ret;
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
gm_t3mf58gv9kf3n gm_dtc8vom6of5j_0(void *env, gm_node *cx, gm_node *inst);
gm_b0_1 gm_dtc8vom6of5j_1(void *env, gm_node *cx, gm_node *inst, uint64_t a1, uint64_t a2);
gm_b0_1 gm_dti89od33hkv_0(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_48j23nk(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_ivv15ad(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_qe1ttcc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_qto78er_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_for_body_rlj6k0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
GM_NOINLINE bool gm_pf1m4b8q4e78(gm_node *cx, const void *d, uintptr_t n, const char *file, uint32_t line, uint32_t col);
extern const uint8_t gm_c05d7unl7j8[6] __attribute__((aligned(1)));
extern const uint8_t gm_c05kra925r3[16] __attribute__((aligned(1)));
extern const uint8_t gm_c06gnpbn3ko[7] __attribute__((aligned(1)));
extern const uint8_t gm_c06pe7rbsuu[12] __attribute__((aligned(1)));
extern const uint8_t gm_c077e007ff9[15] __attribute__((aligned(1)));
extern const uint8_t gm_c07i1bmbjcn[14] __attribute__((aligned(1)));
extern const uint8_t gm_c0a1q0esc3j[7] __attribute__((aligned(1)));
extern const uint8_t gm_c0cqle30k74[15] __attribute__((aligned(1)));
extern const uint8_t gm_c0crdf7lfsa[17] __attribute__((aligned(1)));
extern const uint8_t gm_c0dhrvorrg6[12] __attribute__((aligned(1)));
extern const uint8_t gm_c0eh55655hn[17] __attribute__((aligned(1)));
extern const uint8_t gm_c0h8b9qbff5[15] __attribute__((aligned(1)));
extern const uint8_t gm_c0hds7m296r[18] __attribute__((aligned(1)));
extern const uint8_t gm_c0k1sb13c3j[10] __attribute__((aligned(1)));
extern const uint8_t gm_c0m88mom5eg[11] __attribute__((aligned(1)));
extern const uint8_t gm_c0mtn8g8345[15] __attribute__((aligned(1)));
extern const uint8_t gm_c0nit9nrasm[16] __attribute__((aligned(1)));
extern const uint8_t gm_c0p48u2sjhj[16] __attribute__((aligned(1)));
extern const uint8_t gm_c0qimc7q6ks[15] __attribute__((aligned(1)));
extern const uint8_t gm_c0s8mrelpd1[12] __attribute__((aligned(1)));
extern const uint8_t gm_c0udbppofak[17] __attribute__((aligned(1)));
extern const uint8_t gm_c0vgvklrr07[23] __attribute__((aligned(1)));
extern const uint8_t gm_c11ie7umuu2[12] __attribute__((aligned(1)));
extern const uint8_t gm_c1218if7scu[15] __attribute__((aligned(1)));
extern const uint8_t gm_c14bqmqp55k[14] __attribute__((aligned(1)));
extern const uint8_t gm_c18ctuf9q65[50] __attribute__((aligned(1)));
extern const uint8_t gm_c18tcil64bc[13] __attribute__((aligned(1)));
extern const uint8_t gm_c18ua4bd81f[8] __attribute__((aligned(1)));
extern const uint8_t gm_c19617mjl0s[18] __attribute__((aligned(1)));
extern const uint8_t gm_c19scujv4gq[6] __attribute__((aligned(1)));
extern const uint8_t gm_c1b7eidsdsi[6] __attribute__((aligned(1)));
extern const uint8_t gm_c1bu2n50mn3[15] __attribute__((aligned(1)));
extern const uint8_t gm_c1c5tud0e9g[14] __attribute__((aligned(1)));
extern const uint8_t gm_c1gjpqla4he[18] __attribute__((aligned(1)));
extern const uint8_t gm_c1gs1htr6f5[30] __attribute__((aligned(1)));
extern const uint8_t gm_c1n7uha54hc[15] __attribute__((aligned(1)));
extern const uint8_t gm_c1o9bsr61lt[11] __attribute__((aligned(1)));
extern const uint8_t gm_c1ps05d84ln[18] __attribute__((aligned(1)));
extern const uint8_t gm_c1sfm13m9v9[14] __attribute__((aligned(1)));
extern const uint8_t gm_c1t3im14vln[14] __attribute__((aligned(1)));
extern const uint8_t gm_c1u2jf2qkoq[14] __attribute__((aligned(1)));
extern const uint8_t gm_c21ve8bua29[12] __attribute__((aligned(1)));
extern const uint8_t gm_c22tcqmnt40[22] __attribute__((aligned(1)));
extern const uint8_t gm_c27v55kq1f4[14] __attribute__((aligned(1)));
extern const uint8_t gm_c27votd01kk[82] __attribute__((aligned(1)));
extern const uint8_t gm_c291ui8degq[10] __attribute__((aligned(1)));
extern const uint8_t gm_c2acv6h2k7p[6] __attribute__((aligned(1)));
extern const uint8_t gm_c2an395kpsp[14] __attribute__((aligned(1)));
extern const uint8_t gm_c2bdf2q22ct[16] __attribute__((aligned(1)));
extern const uint8_t gm_c2buc0sd2vd[15] __attribute__((aligned(1)));
extern const uint8_t gm_c2cv2h8l1da[13] __attribute__((aligned(1)));
extern const uint8_t gm_c2dlipulhub[14] __attribute__((aligned(1)));
extern const uint8_t gm_c2dmph3g97f[10] __attribute__((aligned(1)));
extern const uint8_t gm_c2eeq5utks9[9] __attribute__((aligned(1)));
extern const uint8_t gm_c2i7374vg9p[16] __attribute__((aligned(1)));
extern const uint8_t gm_c2io533van3[8] __attribute__((aligned(1)));
extern const uint8_t gm_c2jlecpqt4o[12] __attribute__((aligned(1)));
extern const uint8_t gm_c2nm8vl5t0r[13] __attribute__((aligned(1)));
extern const uint8_t gm_c2o500njb9d[16] __attribute__((aligned(1)));
extern const uint8_t gm_c2q4d0575bc[13] __attribute__((aligned(1)));
extern const uint8_t gm_c2t3qsdpl9g[13] __attribute__((aligned(1)));
extern const uint8_t gm_c2tgildlaej[12] __attribute__((aligned(1)));
extern const uint8_t gm_c319i0e3eqo[10] __attribute__((aligned(1)));
extern const uint8_t gm_c333m1vappc[12] __attribute__((aligned(1)));
extern const uint8_t gm_c33lusgqq6b[8] __attribute__((aligned(1)));
extern const uint8_t gm_c342ufvbja8[16] __attribute__((aligned(1)));
extern const uint8_t gm_c349i8h82d6[15] __attribute__((aligned(1)));
extern const uint8_t gm_c35vam8na8c[8] __attribute__((aligned(1)));
extern const uint8_t gm_c3a33rntckm[7] __attribute__((aligned(1)));
extern const uint8_t gm_c3c06k2l3ci[13] __attribute__((aligned(1)));
extern const uint8_t gm_c3kfaoulskd[8] __attribute__((aligned(1)));
extern const uint8_t gm_c3qjl6s7096[9] __attribute__((aligned(1)));
extern const uint8_t gm_c3sn1t8p203[14] __attribute__((aligned(1)));
extern const uint8_t gm_c3vavq0qghe[14] __attribute__((aligned(1)));
extern const uint8_t gm_c41tqs1auhp[21] __attribute__((aligned(1)));
extern const uint8_t gm_c44a75ig970[11] __attribute__((aligned(1)));
extern const uint8_t gm_c4697ikirfc[19] __attribute__((aligned(1)));
extern const uint8_t gm_c49nrpcj8tm[9] __attribute__((aligned(1)));
extern const uint8_t gm_c4a0583ic00[11] __attribute__((aligned(1)));
extern const uint8_t gm_c4dgujr5qms[22] __attribute__((aligned(1)));
extern const uint8_t gm_c4goc1ap55i[14] __attribute__((aligned(1)));
extern const uint8_t gm_c4hlv308f25[12] __attribute__((aligned(1)));
extern const uint8_t gm_c4if1fegf2m[17] __attribute__((aligned(1)));
extern const uint8_t gm_c4klkijsvbf[14] __attribute__((aligned(1)));
extern const uint8_t gm_c4ks66vtedj[16] __attribute__((aligned(1)));
extern const uint8_t gm_c4lk70gj5cj[10] __attribute__((aligned(1)));
extern const uint8_t gm_c4ob86d7fkl[15] __attribute__((aligned(1)));
extern const uint8_t gm_c4qfm55t8rc[3] __attribute__((aligned(1)));
extern const uint8_t gm_c4rj75ag7pv[10] __attribute__((aligned(1)));
extern const gm_c50isunhcrj_t gm_c50isunhcrj[1] __attribute__((aligned(8)));
extern const uint8_t gm_c50v2vu12lv[19] __attribute__((aligned(1)));
extern const uint8_t gm_c52vg2uusgn[14] __attribute__((aligned(1)));
extern const uint8_t gm_c54gepqa041[12] __attribute__((aligned(1)));
extern const uint8_t gm_c56gqg6j1pb[24] __attribute__((aligned(1)));
extern const uint8_t gm_c56ifpo7bpr[10] __attribute__((aligned(1)));
extern const uint8_t gm_c586sbkj9sh[12] __attribute__((aligned(1)));
extern const uint8_t gm_c58l277pps8[17] __attribute__((aligned(1)));
extern const uint8_t gm_c59549cls24[7] __attribute__((aligned(1)));
extern const uint8_t gm_c5aeeauv3ea[10] __attribute__((aligned(1)));
extern const uint8_t gm_c5c1arvjpc6[20] __attribute__((aligned(1)));
extern const uint8_t gm_c5d1ii0g03l[8] __attribute__((aligned(1)));
extern const uint8_t gm_c5f8gm8kg47[13] __attribute__((aligned(1)));
extern const uint8_t gm_c5g5vfqgq0c[11] __attribute__((aligned(1)));
extern const uint8_t gm_c5h370s83b1[15] __attribute__((aligned(1)));
extern const uint8_t gm_c5ip8tsiqa3[17] __attribute__((aligned(1)));
extern const uint8_t gm_c5iqs21r3fr[12] __attribute__((aligned(1)));
extern const uint8_t gm_c5ivnhj82tt[11] __attribute__((aligned(1)));
extern const uint8_t gm_c5jeaalp5hf[6] __attribute__((aligned(1)));
extern const uint8_t gm_c5kd4f3her5[13] __attribute__((aligned(1)));
extern const uint8_t gm_c5kga27gaq7[15] __attribute__((aligned(1)));
extern const uint8_t gm_c5l77n8ia9p[15] __attribute__((aligned(1)));
extern const uint8_t gm_c5lg4v8tl6q[15] __attribute__((aligned(1)));
extern const uint8_t gm_c5oedf9qvgl[13] __attribute__((aligned(1)));
extern const uint8_t gm_c5pk7964ku8[7] __attribute__((aligned(1)));
extern const uint8_t gm_c5tsuagapqg[11] __attribute__((aligned(1)));
extern const uint8_t gm_c60kfu7rhkd[10] __attribute__((aligned(1)));
extern const uint8_t gm_c60mtctk570[12] __attribute__((aligned(1)));
extern const uint8_t gm_c64oc87tlm3[17] __attribute__((aligned(1)));
extern const uint8_t gm_c65qf183vbp[18] __attribute__((aligned(1)));
extern const uint8_t gm_c67i56g0ug6[13] __attribute__((aligned(1)));
extern const uint8_t gm_c699d0m66pa[1] __attribute__((aligned(1)));
extern const uint8_t gm_c6athmirksr[12] __attribute__((aligned(1)));
extern const uint8_t gm_c6bpvuth02j[7] __attribute__((aligned(1)));
extern const uint8_t gm_c6bu0lb9l2j[21] __attribute__((aligned(1)));
extern const uint8_t gm_c6bvd9mta0n[17] __attribute__((aligned(1)));
extern const uint8_t gm_c6dopbv8dp1[10] __attribute__((aligned(1)));
extern const uint8_t gm_c6facks9eg2[9] __attribute__((aligned(1)));
extern const uint8_t gm_c6fgtimd3il[8] __attribute__((aligned(1)));
extern const uint8_t gm_c6gdkqud376[7] __attribute__((aligned(1)));
extern const uint8_t gm_c6hc2vh27jk[11] __attribute__((aligned(1)));
extern const uint8_t gm_c6jjk6eb3t3[13] __attribute__((aligned(1)));
extern const uint8_t gm_c6q5kcgglgv[31] __attribute__((aligned(1)));
extern const uint8_t gm_c6u6b1dv33o[12] __attribute__((aligned(1)));
extern const uint8_t gm_c70qgsgagq7[16] __attribute__((aligned(1)));
extern const uint8_t gm_c73fls0kbpg[14] __attribute__((aligned(1)));
extern const uint8_t gm_c753tdsfpf2[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7alfqad0mp[17] __attribute__((aligned(1)));
extern const uint8_t gm_c7dp09pcfpl[15] __attribute__((aligned(1)));
extern const uint8_t gm_c7g6rm45e3m[7] __attribute__((aligned(1)));
extern const uint8_t gm_c7jig9eqcc8[14] __attribute__((aligned(1)));
extern const uint8_t gm_c7l39nvil37[18] __attribute__((aligned(1)));
extern const uint8_t gm_c7or9k4326h[15] __attribute__((aligned(1)));
extern const uint8_t gm_c7pp13f04ul[13] __attribute__((aligned(1)));
extern const uint8_t gm_c7qbdfredom[12] __attribute__((aligned(1)));
extern const uint8_t gm_c82i6abqvvu[4] __attribute__((aligned(1)));
extern const uint8_t gm_c83iqj9frv9[70] __attribute__((aligned(1)));
extern const uint8_t gm_c864aktiron[18] __attribute__((aligned(1)));
extern const uint8_t gm_c88ldc6uk33[7] __attribute__((aligned(1)));
extern const uint8_t gm_c88qf4qe30u[15] __attribute__((aligned(1)));
extern const uint8_t gm_c8ajvq6kuso[13] __attribute__((aligned(1)));
extern const uint8_t gm_c8c5uve6dfs[12] __attribute__((aligned(1)));
extern const uint8_t gm_c8cv88fgs77[19] __attribute__((aligned(1)));
extern const uint8_t gm_c8dbmjlq5v8[14] __attribute__((aligned(1)));
extern const uint8_t gm_c8iceo5dho4[14] __attribute__((aligned(1)));
extern const uint8_t gm_c8jhahgfu3u[13] __attribute__((aligned(1)));
extern const uint8_t gm_c8ml39ve5r4[10] __attribute__((aligned(1)));
extern const uint8_t gm_c8nvj5abc37[19] __attribute__((aligned(1)));
extern const uint8_t gm_c8sbth0krhb[15] __attribute__((aligned(1)));
extern const uint8_t gm_c8sf4r5mnqm[24] __attribute__((aligned(1)));
extern const uint8_t gm_c8tb9qe6ovn[12] __attribute__((aligned(1)));
extern const uint8_t gm_c916ml9u6s6[11] __attribute__((aligned(1)));
extern const uint8_t gm_c932n0hdkmb[14] __attribute__((aligned(1)));
extern const uint8_t gm_c968lc1ievd[16] __attribute__((aligned(1)));
extern const uint8_t gm_c96gmdlj3ku[7] __attribute__((aligned(1)));
extern const uint8_t gm_c98h7looa1b[19] __attribute__((aligned(1)));
extern const uint8_t gm_c9f2fbuqhe1[17] __attribute__((aligned(1)));
extern const uint8_t gm_c9fpkqj94g7[13] __attribute__((aligned(1)));
extern const uint8_t gm_c9ilskaaum8[12] __attribute__((aligned(1)));
extern const uint8_t gm_c9j471hk14f[17] __attribute__((aligned(1)));
extern const uint8_t gm_c9krj3tp19s[16] __attribute__((aligned(1)));
extern const uint8_t gm_c9t8kuaf8rf[10] __attribute__((aligned(1)));
extern const uint8_t gm_c9tgqru7geu[9] __attribute__((aligned(1)));
extern const uint8_t gm_c9v3adfacqa[12] __attribute__((aligned(1)));
extern const uint8_t gm_ca4v2upc70h[24] __attribute__((aligned(1)));
extern const uint8_t gm_ca661kno1sl[17] __attribute__((aligned(1)));
extern const uint8_t gm_ca7s8k9vmmq[10] __attribute__((aligned(1)));
extern const uint8_t gm_caa0mv15gtv[12] __attribute__((aligned(1)));
extern const uint8_t gm_cab9fndqmv9[6] __attribute__((aligned(1)));
extern const uint8_t gm_cabgl7k4tfc[8] __attribute__((aligned(1)));
extern const uint8_t gm_cae4j0ec2bi[11] __attribute__((aligned(1)));
extern const uint8_t gm_caee5vr5qrm[15] __attribute__((aligned(1)));
extern const uint8_t gm_caf5tt0sfuh[12] __attribute__((aligned(1)));
extern const uint8_t gm_cagk6qrj4jm[8] __attribute__((aligned(1)));
extern const uint8_t gm_cahff7pj1h9[18] __attribute__((aligned(1)));
extern const uint8_t gm_caiikvph8oa[11] __attribute__((aligned(1)));
extern const uint8_t gm_cal94as1gir[10] __attribute__((aligned(1)));
extern const uint8_t gm_calj4fiackm[13] __attribute__((aligned(1)));
extern const uint8_t gm_cap2pevs5d7[10] __attribute__((aligned(1)));
extern const uint8_t gm_caphopbsetr[12] __attribute__((aligned(1)));
extern const uint8_t gm_caprvpmq0ui[19] __attribute__((aligned(1)));
extern const uint8_t gm_caqpkesnq5i[13] __attribute__((aligned(1)));
extern const uint8_t gm_catgs16dglr[18] __attribute__((aligned(1)));
extern const uint8_t gm_cau2q1qvve5[12] __attribute__((aligned(1)));
extern const uint8_t gm_caumhf07pte[15] __attribute__((aligned(1)));
extern const uint8_t gm_cavckuu4uap[11] __attribute__((aligned(1)));
extern const uint8_t gm_cavdg17bna3[10] __attribute__((aligned(1)));
extern const uint8_t gm_cavi4po4spb[13] __attribute__((aligned(1)));
extern const uint8_t gm_cb2j9mv5q4d[19] __attribute__((aligned(1)));
extern const uint8_t gm_cb3bc0fe4aq[13] __attribute__((aligned(1)));
extern const uint8_t gm_cb447a23int[20] __attribute__((aligned(1)));
extern const uint8_t gm_cb83nkmk3pj[6] __attribute__((aligned(1)));
extern const uint8_t gm_cb9pmh8690s[10] __attribute__((aligned(1)));
extern const uint8_t gm_cb9u2ckhggg[16] __attribute__((aligned(1)));
extern const uint8_t gm_cb9un72cm8d[11] __attribute__((aligned(1)));
extern const uint8_t gm_cbcr5uo76r3[13] __attribute__((aligned(1)));
extern const uint8_t gm_cbeboq8k30e[13] __attribute__((aligned(1)));
extern const uint8_t gm_cbgk23h0g4s[8] __attribute__((aligned(1)));
extern const uint8_t gm_cbiefj2bekl[14] __attribute__((aligned(1)));
extern const uint8_t gm_cbio22690sa[17] __attribute__((aligned(1)));
extern const uint8_t gm_cbl92g1c07k[15] __attribute__((aligned(1)));
extern const uint8_t gm_cbn4j462ibt[17] __attribute__((aligned(1)));
extern const uint8_t gm_cbnu8vhl22c[11] __attribute__((aligned(1)));
extern const uint8_t gm_cbocru68uam[11] __attribute__((aligned(1)));
extern const uint8_t gm_cbpqt7ff867[7] __attribute__((aligned(1)));
extern const uint8_t gm_cbqr3u8lsid[13] __attribute__((aligned(1)));
extern const uint8_t gm_cbua6nrv17a[9] __attribute__((aligned(1)));
extern const uint8_t gm_cbvl21ag1ma[13] __attribute__((aligned(1)));
extern const uint8_t gm_cc48u338rcm[19] __attribute__((aligned(1)));
extern const uint8_t gm_cc8d80liasq[14] __attribute__((aligned(1)));
extern const uint8_t gm_cc91u05dfgs[15] __attribute__((aligned(1)));
extern const uint8_t gm_ccavtpq1c25[12] __attribute__((aligned(1)));
extern const uint8_t gm_cce5ki02oo9[10] __attribute__((aligned(1)));
extern const uint8_t gm_ccfo5q7spvl[12] __attribute__((aligned(1)));
extern const uint8_t gm_cci9p0fn79e[11] __attribute__((aligned(1)));
extern const uint8_t gm_cclvsncn4e5[10] __attribute__((aligned(1)));
extern const uint8_t gm_ccmeos6q7lv[15] __attribute__((aligned(1)));
extern const uint8_t gm_ccqq6v8rhoa[11] __attribute__((aligned(1)));
extern const uint8_t gm_ccr8bgokjsb[4] __attribute__((aligned(1)));
extern const uint8_t gm_ccvuovumtol[10] __attribute__((aligned(1)));
extern const uint8_t gm_cd21bv3l35b[15] __attribute__((aligned(1)));
extern const uint8_t gm_cd531t97bn7[14] __attribute__((aligned(1)));
extern const uint8_t gm_cd8o4ne4cii[10] __attribute__((aligned(1)));
extern const uint8_t gm_cdb6rpiprmb[13] __attribute__((aligned(1)));
extern const uint8_t gm_cdei4l4pkfb[13] __attribute__((aligned(1)));
extern const uint8_t gm_cdep53ot69o[15] __attribute__((aligned(1)));
extern const uint8_t gm_cdgfiohuolm[11] __attribute__((aligned(1)));
extern const uint8_t gm_cdh5qiilgrn[13] __attribute__((aligned(1)));
extern const uint8_t gm_cdhcbogk6t1[11] __attribute__((aligned(1)));
extern const uint8_t gm_cdmbq43qcad[15] __attribute__((aligned(1)));
extern const uint8_t gm_cdrt984cm9v[16] __attribute__((aligned(1)));
extern const uint8_t gm_cdspu6rjhq5[9] __attribute__((aligned(1)));
extern const uint8_t gm_cdtddk1cj74[11] __attribute__((aligned(1)));
extern const uint8_t gm_ce0vtv8l8lh[16] __attribute__((aligned(1)));
extern const uint8_t gm_ce2nc3fsnck[6] __attribute__((aligned(1)));
extern const uint8_t gm_ce3b5ae1qva[7] __attribute__((aligned(1)));
extern const uint8_t gm_ce59tu9ppvh[12] __attribute__((aligned(1)));
extern const uint8_t gm_cec1o7ctjqk[18] __attribute__((aligned(1)));
extern const uint8_t gm_cedq0pnflvq[13] __attribute__((aligned(1)));
extern const uint8_t gm_cek5qajm9vo[11] __attribute__((aligned(1)));
extern const uint8_t gm_cel6p901dc1[1] __attribute__((aligned(1)));
extern const uint8_t gm_cem4ikuk7hh[14] __attribute__((aligned(1)));
extern const uint8_t gm_cen8idnq6iv[6] __attribute__((aligned(1)));
extern const uint8_t gm_cepccru8ka8[6] __attribute__((aligned(1)));
extern const uint8_t gm_ceqiab03l59[10] __attribute__((aligned(1)));
extern const uint8_t gm_cer0tkli290[14] __attribute__((aligned(1)));
extern const uint8_t gm_cev2ukp03me[15] __attribute__((aligned(1)));
extern const uint8_t gm_cf23t8abs4p[7] __attribute__((aligned(1)));
extern const uint8_t gm_cf25m7gud5o[16] __attribute__((aligned(1)));
extern const uint8_t gm_cf30iff8p5v[12] __attribute__((aligned(1)));
extern const uint8_t gm_cf7jqql4a1q[7] __attribute__((aligned(1)));
extern const uint8_t gm_cfaq6d74n0p[23] __attribute__((aligned(1)));
extern const uint8_t gm_cfauo506lc2[20] __attribute__((aligned(1)));
extern const uint8_t gm_cfc68bitsbm[18] __attribute__((aligned(1)));
extern const uint8_t gm_cff9jmdn85r[10] __attribute__((aligned(1)));
extern const uint8_t gm_cfg8a059ui7[14] __attribute__((aligned(1)));
extern const uint8_t gm_cfgriii757k[12] __attribute__((aligned(1)));
extern const uint8_t gm_cfm4dgo6ck9[16] __attribute__((aligned(1)));
extern const uint8_t gm_cfql7t1kn72[14] __attribute__((aligned(1)));
extern const uint8_t gm_cfqnl9a5ujp[17] __attribute__((aligned(1)));
extern const uint8_t gm_cfr407gohdm[7] __attribute__((aligned(1)));
extern const uint8_t gm_cfskitdf86l[12] __attribute__((aligned(1)));
extern const uint8_t gm_cfslp7hoejg[3] __attribute__((aligned(1)));
extern const uint8_t gm_cg013sgvpgj[21] __attribute__((aligned(1)));
extern const uint8_t gm_cg6727raji4[18] __attribute__((aligned(1)));
extern const uint8_t gm_cg7qavecf9k[3] __attribute__((aligned(1)));
extern const uint8_t gm_cgc926jaogs[13] __attribute__((aligned(1)));
extern const uint8_t gm_cge9jq9epp9[12] __attribute__((aligned(1)));
extern const uint8_t gm_cgj6bvq7iim[21] __attribute__((aligned(1)));
extern const uint8_t gm_cgmt2mbv7qa[10] __attribute__((aligned(1)));
extern const uint8_t gm_cgnr7qvm21f[2] __attribute__((aligned(1)));
extern const uint8_t gm_cgo0j5mc2j5[14] __attribute__((aligned(1)));
extern const uint8_t gm_cgpmkquvlv8[14] __attribute__((aligned(1)));
extern const uint8_t gm_cgpo0hj6dig[20] __attribute__((aligned(1)));
extern const uint8_t gm_cgsatlrqc4j[3] __attribute__((aligned(1)));
extern const uint8_t gm_cgvm1okfml3[14] __attribute__((aligned(1)));
extern const uint8_t gm_ch2k3r4aekb[13] __attribute__((aligned(1)));
extern const uint8_t gm_ch3qbgr9crf[12] __attribute__((aligned(1)));
extern const uint8_t gm_ch82pdplknk[12] __attribute__((aligned(1)));
extern const uint8_t gm_ch84rinpa6u[16] __attribute__((aligned(1)));
extern const uint8_t gm_chhaqbkq203[69] __attribute__((aligned(1)));
extern const uint8_t gm_chi739291c7[15] __attribute__((aligned(1)));
extern const uint8_t gm_chj4fkc3dl9[11] __attribute__((aligned(1)));
extern const uint8_t gm_chlreqb05ro[10] __attribute__((aligned(1)));
extern const uint8_t gm_cho5v0f42jo[11] __attribute__((aligned(1)));
extern const uint8_t gm_chsk2j6neh1[15] __attribute__((aligned(1)));
extern const uint8_t gm_cht9771nlgp[13] __attribute__((aligned(1)));
extern const uint8_t gm_chtdbvfshqk[10] __attribute__((aligned(1)));
extern const uint8_t gm_ci0nci0d48o[17] __attribute__((aligned(1)));
extern const uint8_t gm_ci1ht9d66f7[13] __attribute__((aligned(1)));
extern const uint8_t gm_ci2tuo30iht[15] __attribute__((aligned(1)));
extern const uint8_t gm_ci35univbia[11] __attribute__((aligned(1)));
extern const uint8_t gm_ci3hfk1d8nc[15] __attribute__((aligned(1)));
extern const uint8_t gm_ci4e7j6n0i7[12] __attribute__((aligned(1)));
extern const uint8_t gm_cic855avumj[10] __attribute__((aligned(1)));
extern const uint8_t gm_cidp6bvna6v[13] __attribute__((aligned(1)));
extern const uint8_t gm_cidpjvk509p[20] __attribute__((aligned(1)));
extern const uint8_t gm_cigro2gabfm[15] __attribute__((aligned(1)));
extern const uint8_t gm_cimqnecgjan[10] __attribute__((aligned(1)));
extern const uint8_t gm_cioaovfg8re[16] __attribute__((aligned(1)));
extern const uint8_t gm_ciob43b966s[14] __attribute__((aligned(1)));
extern const uint8_t gm_cip4fimiu8f[13] __attribute__((aligned(1)));
extern const uint8_t gm_civib0714u7[15] __attribute__((aligned(1)));
extern const uint8_t gm_cj1i109mdmq[13] __attribute__((aligned(1)));
extern const uint8_t gm_cj8f03j1n7t[16] __attribute__((aligned(1)));
extern const uint8_t gm_cj9g0vn8a7f[18] __attribute__((aligned(1)));
extern const uint8_t gm_cjboioh02l2[24] __attribute__((aligned(1)));
extern const uint8_t gm_cjg8nk4r49q[13] __attribute__((aligned(1)));
extern const uint8_t gm_cjhthcpnmka[8] __attribute__((aligned(1)));
extern const uint8_t gm_cjl0lrkaua1[16] __attribute__((aligned(1)));
extern const uint8_t gm_cjmk9kd1qrg[7] __attribute__((aligned(1)));
extern const uint8_t gm_cjpa2gg8r0i[14] __attribute__((aligned(1)));
extern const uint8_t gm_cjtolm9hub6[21] __attribute__((aligned(1)));
extern const uint8_t gm_cjuv27u3jp9[17] __attribute__((aligned(1)));
extern const uint8_t gm_ck4i64apghd[6] __attribute__((aligned(1)));
extern const uint8_t gm_ck4tba8fb12[87] __attribute__((aligned(1)));
extern const uint8_t gm_ck75htfib53[12] __attribute__((aligned(1)));
extern const uint8_t gm_ck9guh3vehm[13] __attribute__((aligned(1)));
extern const uint8_t gm_ckbflbrril1[1] __attribute__((aligned(1)));
extern const uint8_t gm_ckbgq4gi44g[10] __attribute__((aligned(1)));
extern const uint8_t gm_ckgr4rpprq1[20] __attribute__((aligned(1)));
extern const uint8_t gm_ckjekv9bp4m[14] __attribute__((aligned(1)));
extern const uint8_t gm_cklhup2lopm[13] __attribute__((aligned(1)));
extern const uint8_t gm_cks1a98ti3a[12] __attribute__((aligned(1)));
extern const uint8_t gm_cl05h1vh22d[5] __attribute__((aligned(1)));
extern const uint8_t gm_cl364uvp5om[12] __attribute__((aligned(1)));
extern const uint8_t gm_cl3r09p4fn1[16] __attribute__((aligned(1)));
extern const uint8_t gm_cl51bdac56n[11] __attribute__((aligned(1)));
extern const uint8_t gm_cl8fkvke7v0[12] __attribute__((aligned(1)));
extern const uint8_t gm_cla0c3sl9rh[14] __attribute__((aligned(1)));
extern const uint8_t gm_clasiqg8chs[15] __attribute__((aligned(1)));
extern const uint8_t gm_clb2b60g1qs[13] __attribute__((aligned(1)));
extern const uint8_t gm_clcb6o7ajb2[18] __attribute__((aligned(1)));
extern const uint8_t gm_cledilao9h4[5] __attribute__((aligned(1)));
extern const uint8_t gm_clgmtjo6cmo[7] __attribute__((aligned(1)));
extern const uint8_t gm_cljuqrcpall[13] __attribute__((aligned(1)));
extern const uint8_t gm_clkn9vqngrr[16] __attribute__((aligned(1)));
extern const uint8_t gm_clkpm5lhdjd[19] __attribute__((aligned(1)));
extern const uint8_t gm_cllbglgsvrh[13] __attribute__((aligned(1)));
extern const uint8_t gm_clqv8hlcq5a[13] __attribute__((aligned(1)));
extern const uint8_t gm_clu7uduumd4[15] __attribute__((aligned(1)));
extern const uint8_t gm_clv71vifqt0[16] __attribute__((aligned(1)));
extern const uint8_t gm_clvtlqou47b[17] __attribute__((aligned(1)));
extern const uint8_t gm_cm08a3eh32a[14] __attribute__((aligned(1)));
extern const uint8_t gm_cm0tqlqpkta[9] __attribute__((aligned(1)));
extern const uint8_t gm_cm1j3v8qjf2[6] __attribute__((aligned(1)));
extern const uint8_t gm_cm1p31vt865[13] __attribute__((aligned(1)));
extern const uint8_t gm_cm4hgfuql2k[15] __attribute__((aligned(1)));
extern const uint8_t gm_cm4m2qqn7sd[14] __attribute__((aligned(1)));
extern const uint8_t gm_cm8gajkonri[6] __attribute__((aligned(1)));
extern const uint8_t gm_cmajcjris4o[17] __attribute__((aligned(1)));
extern const uint8_t gm_cmdn2auba0p[14] __attribute__((aligned(1)));
extern const uint8_t gm_cmfv96v1t2i[15] __attribute__((aligned(1)));
extern const uint8_t gm_cmj44a33amu[16] __attribute__((aligned(1)));
extern const uint8_t gm_cmlmg81ufk6[12] __attribute__((aligned(1)));
extern const uint8_t gm_cmmfgv07nvh[15] __attribute__((aligned(1)));
extern const uint8_t gm_cmmh9mimju5[8] __attribute__((aligned(1)));
extern const uint8_t gm_cmnf52b6n7l[7] __attribute__((aligned(1)));
extern const uint8_t gm_cmp47cakhrq[9] __attribute__((aligned(1)));
extern const uint8_t gm_cmp5kevfcur[19] __attribute__((aligned(1)));
extern const uint8_t gm_cmro26k1gum[16] __attribute__((aligned(1)));
extern const uint8_t gm_cmrti6eh0u5[16] __attribute__((aligned(1)));
extern const uint8_t gm_cmuv872e3ai[11] __attribute__((aligned(1)));
extern const uint8_t gm_cn2vj5jfs90[11] __attribute__((aligned(1)));
extern const uint8_t gm_cn3jsrk3tdi[16] __attribute__((aligned(1)));
extern const uint8_t gm_cn3rr5hh6er[12] __attribute__((aligned(1)));
extern const uint8_t gm_cn8i8b20o00[13] __attribute__((aligned(1)));
extern const uint8_t gm_cna01a83brm[15] __attribute__((aligned(1)));
extern const uint8_t gm_cnaq4n07o3v[15] __attribute__((aligned(1)));
extern const uint8_t gm_cnatrn47tob[13] __attribute__((aligned(1)));
extern const uint8_t gm_cneg4mucg6o[23] __attribute__((aligned(1)));
extern const uint8_t gm_cnegp5ggnmp[14] __attribute__((aligned(1)));
extern const uint8_t gm_cnengceb3ih[13] __attribute__((aligned(1)));
extern const uint8_t gm_cnfj9as7s24[17] __attribute__((aligned(1)));
extern const uint8_t gm_cng71vnqdrr[11] __attribute__((aligned(1)));
extern const uint8_t gm_cng9kuhcln3[21] __attribute__((aligned(1)));
extern const uint8_t gm_cnghb5p4run[17] __attribute__((aligned(1)));
extern const uint8_t gm_cnhopvne1no[18] __attribute__((aligned(1)));
extern const uint8_t gm_cnjpds37f8q[12] __attribute__((aligned(1)));
extern const uint8_t gm_cnosng16g61[14] __attribute__((aligned(1)));
extern const uint8_t gm_cnp03lg5536[9] __attribute__((aligned(1)));
extern const uint8_t gm_cnp4kcnabp7[14] __attribute__((aligned(1)));
extern const uint8_t gm_cnpue80ibcf[10] __attribute__((aligned(1)));
extern const uint8_t gm_cnref67dbv2[8] __attribute__((aligned(1)));
extern const uint8_t gm_cntjgiv42f7[23] __attribute__((aligned(1)));
extern const uint8_t gm_cnupnqh8trb[18] __attribute__((aligned(1)));
extern const uint8_t gm_cnvhdl5vgfh[13] __attribute__((aligned(1)));
extern const uint8_t gm_co13si201g9[9] __attribute__((aligned(1)));
extern const uint8_t gm_co4ic684dgr[8] __attribute__((aligned(1)));
extern const uint8_t gm_co5f1mvnmma[14] __attribute__((aligned(1)));
extern const uint8_t gm_co73mg0v81o[8] __attribute__((aligned(1)));
extern const uint8_t gm_co987o3ird4[8] __attribute__((aligned(1)));
extern const uint8_t gm_co9ofocrq1o[7] __attribute__((aligned(1)));
extern const uint8_t gm_coa313h8c7m[16] __attribute__((aligned(1)));
extern const uint8_t gm_coah6iedotb[13] __attribute__((aligned(1)));
extern const uint8_t gm_cof2sm8ksfq[11] __attribute__((aligned(1)));
extern const uint8_t gm_cohnq6cav2f[16] __attribute__((aligned(1)));
extern const uint8_t gm_cojo3g8e2fa[18] __attribute__((aligned(1)));
extern const uint8_t gm_colfdkpbqus[11] __attribute__((aligned(1)));
extern const uint8_t gm_con3o6i9e6k[13] __attribute__((aligned(1)));
extern const uint8_t gm_conckl439mk[13] __attribute__((aligned(1)));
extern const uint8_t gm_confnus2i3r[10] __attribute__((aligned(1)));
extern const uint8_t gm_coo88pni4fe[14] __attribute__((aligned(1)));
extern const uint8_t gm_coppuptt326[9] __attribute__((aligned(1)));
extern const uint8_t gm_coqnkq1dkte[11] __attribute__((aligned(1)));
extern const uint8_t gm_cou2vujsk6k[17] __attribute__((aligned(1)));
extern const uint8_t gm_coup2j4bprq[11] __attribute__((aligned(1)));
extern const uint8_t gm_coutfvh0190[15] __attribute__((aligned(1)));
extern const uint8_t gm_cov0hln05kd[20] __attribute__((aligned(1)));
extern const uint8_t gm_cp1gm8ond7e[14] __attribute__((aligned(1)));
extern const uint8_t gm_cp7r26cvaso[12] __attribute__((aligned(1)));
extern const uint8_t gm_cpam833uen5[8] __attribute__((aligned(1)));
extern const uint8_t gm_cpcteqbo8vq[15] __attribute__((aligned(1)));
extern const uint8_t gm_cpfkttlflph[8] __attribute__((aligned(1)));
extern const uint8_t gm_cph21n2atfu[14] __attribute__((aligned(1)));
extern const uint8_t gm_cpjghchp45u[10] __attribute__((aligned(1)));
extern const uint8_t gm_cpkd7s1srcc[4933] __attribute__((aligned(1)));
extern const uint8_t gm_cpma9mav80s[3] __attribute__((aligned(1)));
extern const uint8_t gm_cpmi7qeq79s[24] __attribute__((aligned(1)));
extern const uint8_t gm_cpmmuhf69n6[18] __attribute__((aligned(1)));
extern const uint8_t gm_cpsim20ats3[19] __attribute__((aligned(1)));
extern const uint8_t gm_cq15sdrcboc[16] __attribute__((aligned(1)));
extern const uint8_t gm_cq2e9j3r01v[23] __attribute__((aligned(1)));
extern const uint8_t gm_cq3tn1ffruu[14] __attribute__((aligned(1)));
extern const uint8_t gm_cq40crj0vcu[12] __attribute__((aligned(1)));
extern const uint8_t gm_cq6ani5d561[17] __attribute__((aligned(1)));
extern const uint8_t gm_cq6g4f6ofka[9] __attribute__((aligned(1)));
extern const uint8_t gm_cq70hipc2mp[23] __attribute__((aligned(1)));
extern const uint8_t gm_cqdv6lub18h[16] __attribute__((aligned(1)));
extern const uint8_t gm_cqegpsr1dl5[12] __attribute__((aligned(1)));
extern const uint8_t gm_cqh64a3n1h9[11] __attribute__((aligned(1)));
extern const uint8_t gm_cql7k2m2e5l[10] __attribute__((aligned(1)));
extern const uint8_t gm_cqm6b26c54g[18] __attribute__((aligned(1)));
extern const uint8_t gm_cqooqlcujip[14] __attribute__((aligned(1)));
extern const uint8_t gm_cqqoqlt2mvi[17] __attribute__((aligned(1)));
extern const uint8_t gm_cqrj22lgvoj[18] __attribute__((aligned(1)));
extern const uint8_t gm_cqrm1u7at0s[14] __attribute__((aligned(1)));
extern const uint8_t gm_cqrs0mhtfvp[15] __attribute__((aligned(1)));
extern const uint8_t gm_cqspd1ftvss[19] __attribute__((aligned(1)));
extern const uint8_t gm_cr6blm46jt1[13] __attribute__((aligned(1)));
extern const uint8_t gm_cr83b1phb86[22] __attribute__((aligned(1)));
extern const uint8_t gm_crbcjdii0il[14] __attribute__((aligned(1)));
extern const uint8_t gm_crdf7htm1fu[14] __attribute__((aligned(1)));
extern const uint8_t gm_crfj6s225bt[8] __attribute__((aligned(1)));
extern const uint8_t gm_cri2dckkbh8[9] __attribute__((aligned(1)));
extern const uint8_t gm_crkp6mb80ed[7] __attribute__((aligned(1)));
extern const uint8_t gm_crltu8vo591[16] __attribute__((aligned(1)));
extern const uint8_t gm_cro5iein22p[14] __attribute__((aligned(1)));
extern const uint8_t gm_cros7ckdm2r[19] __attribute__((aligned(1)));
extern const uint8_t gm_crp1pksqo0a[11] __attribute__((aligned(1)));
extern const uint8_t gm_crq07uhajop[15] __attribute__((aligned(1)));
extern const uint8_t gm_crqav9jt6fp[9] __attribute__((aligned(1)));
extern const uint8_t gm_crskm1id259[16] __attribute__((aligned(1)));
extern const uint8_t gm_cs09v205qd8[16] __attribute__((aligned(1)));
extern const uint8_t gm_cs912jgdc3u[17] __attribute__((aligned(1)));
extern const uint8_t gm_csacb0favdl[17] __attribute__((aligned(1)));
extern const uint8_t gm_csd4b727ufq[16] __attribute__((aligned(1)));
extern const uint8_t gm_csd69sf3kmd[18] __attribute__((aligned(1)));
extern const uint8_t gm_csfa70snddh[7] __attribute__((aligned(1)));
extern const uint8_t gm_csgfiq8e8t7[17] __attribute__((aligned(1)));
extern const uint8_t gm_cshilok9cso[8] __attribute__((aligned(1)));
extern const gm_cshlke6jbah_t gm_cshlke6jbah[1] __attribute__((aligned(8)));
extern const uint8_t gm_csnl98vr1s0[16] __attribute__((aligned(1)));
extern const uint8_t gm_csnpgfpocb5[9] __attribute__((aligned(1)));
extern const uint8_t gm_csoghell5hp[15] __attribute__((aligned(1)));
extern const uint8_t gm_csp8t1dbqmf[13] __attribute__((aligned(1)));
extern const uint8_t gm_cst0bqc9vjm[10] __attribute__((aligned(1)));
extern const gm_csu9mkbsfpo_t gm_csu9mkbsfpo[1] __attribute__((aligned(8)));
extern const uint8_t gm_csum0b804vs[16] __attribute__((aligned(1)));
extern const uint8_t gm_csv90mq299g[231] __attribute__((aligned(1)));
extern const uint8_t gm_csvkj3mk95q[11] __attribute__((aligned(1)));
extern const uint8_t gm_ct04sva93t7[1292] __attribute__((aligned(1)));
extern const uint8_t gm_ct0uel4n11a[12] __attribute__((aligned(1)));
extern const uint8_t gm_ct1b0vqg7p5[23] __attribute__((aligned(1)));
extern const uint8_t gm_ct4rq6j8lku[13] __attribute__((aligned(1)));
extern const uint8_t gm_ct5bbnsspeg[22] __attribute__((aligned(1)));
extern const uint8_t gm_ct6ostchamm[18] __attribute__((aligned(1)));
extern const uint8_t gm_ct7qfcnshas[22] __attribute__((aligned(1)));
extern const uint8_t gm_ct8kt7n87mg[17] __attribute__((aligned(1)));
extern const uint8_t gm_ctcps3piti5[13] __attribute__((aligned(1)));
extern const uint8_t gm_ctg4om9t7gl[17] __attribute__((aligned(1)));
extern const uint8_t gm_cthifbjrqnr[12] __attribute__((aligned(1)));
extern const uint8_t gm_ctm5tttralb[15] __attribute__((aligned(1)));
extern const uint8_t gm_ctpk8nmfmk1[14] __attribute__((aligned(1)));
extern const uint8_t gm_ctr2js923o4[13] __attribute__((aligned(1)));
extern const uint8_t gm_ctrfodsrvtl[20] __attribute__((aligned(1)));
extern const uint8_t gm_ctuq6v70791[19] __attribute__((aligned(1)));
extern const uint8_t gm_ctv97u7bqnq[18] __attribute__((aligned(1)));
extern const uint8_t gm_cu0b9l65c0v[1] __attribute__((aligned(1)));
extern const uint8_t gm_cu1ak9nvo5l[13] __attribute__((aligned(1)));
extern const uint8_t gm_cu3vrinhlj2[18] __attribute__((aligned(1)));
extern const uint8_t gm_cu6pb2rap57[3] __attribute__((aligned(1)));
extern const uint8_t gm_cu89mt14e65[7] __attribute__((aligned(1)));
extern const uint8_t gm_cu8ff8rdqpp[15] __attribute__((aligned(1)));
extern const uint8_t gm_cu9n823noht[17] __attribute__((aligned(1)));
extern const uint8_t gm_cud3n2so8se[15] __attribute__((aligned(1)));
extern const uint8_t gm_cue9koeabqj[15] __attribute__((aligned(1)));
extern const uint8_t gm_cugsd2gfcho[12] __attribute__((aligned(1)));
extern const uint8_t gm_cupqerb74s8[18] __attribute__((aligned(1)));
extern const uint8_t gm_cuq0lb3rlva[18] __attribute__((aligned(1)));
extern const gm_cuqbj62gqhf_2_t gm_cuqbj62gqhf_2[1] __attribute__((aligned(8)));
extern const uint8_t gm_cur1t5irinl[15] __attribute__((aligned(1)));
extern const uint8_t gm_cura34ppir6[14] __attribute__((aligned(1)));
extern const uint8_t gm_curd51jdfu4[20] __attribute__((aligned(1)));
extern const uint8_t gm_curf2toqcel[15] __attribute__((aligned(1)));
extern const uint8_t gm_cusaqvvqdtl[11] __attribute__((aligned(1)));
extern const uint8_t gm_cuurmc9j8t0[20] __attribute__((aligned(1)));
extern const uint8_t gm_cuv1stcqlin[9] __attribute__((aligned(1)));
extern const uint8_t gm_cuve2qe701f[20] __attribute__((aligned(1)));
extern const uint8_t gm_cv031ab5433[18] __attribute__((aligned(1)));
extern const uint8_t gm_cv23ibr4d1q[20] __attribute__((aligned(1)));
extern const uint8_t gm_cv4dmn0bqjb[11] __attribute__((aligned(1)));
extern const uint8_t gm_cv5ugv9dqqh[7] __attribute__((aligned(1)));
extern const uint8_t gm_cvb3726geh8[3] __attribute__((aligned(1)));
extern const uint8_t gm_cvbogvgqjtt[12] __attribute__((aligned(1)));
extern const uint8_t gm_cvhr1nn6b2v[11] __attribute__((aligned(1)));
extern const uint8_t gm_cviivl15g4h[11] __attribute__((aligned(1)));
extern const uint8_t gm_cvl6ap9mp32[11] __attribute__((aligned(1)));
extern const uint8_t gm_cvoqsr8bhnl[9] __attribute__((aligned(1)));
extern const uint8_t gm_cvrn9unibsv[11] __attribute__((aligned(1)));
extern const uint8_t gm_cvu6io59uue[10] __attribute__((aligned(1)));
extern const uint8_t gm_cvu9vmtrekn[20] __attribute__((aligned(1)));
extern const uint8_t gm_cvuqifreo98[20] __attribute__((aligned(1)));
extern void *const gm_hdc8vom6of5j[];
extern void *const gm_hdi89od33hkv[];
extern void *const gm_hl25ftv88h4s_sso7d0d[];
extern void *const gm_hlbbqviaeeu5[];
extern void *const gm_hlcjdji44r3h[];
extern void *const gm_hlfhtq9vee81[];
extern void *const gm_hltts3assvi4[];
extern const gm_k4r4naur081_t gm_k4r4naur081[1] __attribute__((aligned(8)));
extern const gm_k6gtpnn5q8m_t gm_k6gtpnn5q8m[1] __attribute__((aligned(8)));
extern const gm_k77d1aiacq0_t gm_k77d1aiacq0[1] __attribute__((aligned(8)));
extern const gm_kdpqmkpiene_t gm_kdpqmkpiene[1] __attribute__((aligned(8)));
extern const gm_ke3mhat7da8_t gm_ke3mhat7da8[1] __attribute__((aligned(8)));
extern const gm_ki39jj5pj1o_t gm_ki39jj5pj1o[1] __attribute__((aligned(8)));
extern const gm_kivb8gh6mgo_t gm_kivb8gh6mgo[1] __attribute__((aligned(8)));
extern const gm_kjn1j0gvnde_t gm_kjn1j0gvnde[1] __attribute__((aligned(8)));
extern const gm_klsnit0dctq_t gm_klsnit0dctq[1] __attribute__((aligned(8)));
extern const gm_kpoqbp2trnu_t gm_kpoqbp2trnu[1] __attribute__((aligned(8)));
extern const gm_kq6te48ps2f_t gm_kq6te48ps2f[1] __attribute__((aligned(8)));
extern const gm_ks032128i75_t gm_ks032128i75[1] __attribute__((aligned(8)));
extern const gm_ks677q1halv_t gm_ks677q1halv[1] __attribute__((aligned(8)));
extern const gm_ksh8j8abt9c_t gm_ksh8j8abt9c[1] __attribute__((aligned(8)));
extern const gm_kt4cqvsqr1t_t gm_kt4cqvsqr1t[1] __attribute__((aligned(8)));
extern const gm_kvcs84tuhj5_t gm_kvcs84tuhj5[1] __attribute__((aligned(8)));
extern const uint8_t gm_s00989rdgst9u[20];
extern const uint8_t gm_s01ofvj3chukm[10];
extern const uint8_t gm_s02aodrl2fpra[12];
extern const uint8_t gm_s03c24qg7i06q[13];
extern const uint8_t gm_s04bpo8tqd50j[9];
extern const uint8_t gm_s04qus0luoga5[5];
extern const uint8_t gm_s05336tfii06a[18];
extern const uint8_t gm_s078u1763sqk3[11];
extern const uint8_t gm_s07kn8g6i6s3s[27];
extern const uint8_t gm_s07uhsrd798kj[9];
extern const uint8_t gm_s08dcqdp58r5f[3];
extern const uint8_t gm_s0adesbq24e9u[6];
extern const uint8_t gm_s0cpkv7s4ef85[24];
extern const uint8_t gm_s0doambt0iqhe[4];
extern const uint8_t gm_s0flic1r29j4i[14];
extern const uint8_t gm_s0ggo8ek7kfrt[34];
extern const uint8_t gm_s0ghv8aql4j5t[19];
extern const uint8_t gm_s0hpps7km4n5p[9];
extern const uint8_t gm_s0iditmthmvpu[21];
extern const uint8_t gm_s0j2j9kdc2obh[17];
extern const uint8_t gm_s0jtk73jm5ft9[16];
extern const uint8_t gm_s0l75mf1mte37[70];
extern const uint8_t gm_s0lp084d4a47p[13];
extern const uint8_t gm_s0lrfrtvffhu7[4];
extern const uint8_t gm_s0m0qaokk51g0[4];
extern const uint8_t gm_s0m9d22aen6f8[2];
extern const uint8_t gm_s0mph2pjoa3np[17];
extern const uint8_t gm_s0mvn6fq7f8va[13];
extern const uint8_t gm_s0odi4lbspe7f[25];
extern const uint8_t gm_s0pi0emdqd3vb[2];
extern const uint8_t gm_s0pkba3mf607h[69];
extern const uint8_t gm_s0qbjm15aot6s[11];
extern const uint8_t gm_s0rsc8ficqfcm[78];
extern const uint8_t gm_s0se3p14t5670[14];
extern const uint8_t gm_s0ugop4l95o1j[6];
extern const uint8_t gm_s108thc59vc7u[37];
extern const uint8_t gm_s11lbv9jc177b[4];
extern const uint8_t gm_s129prqlnb2kt[41];
extern const uint8_t gm_s148evlodt315[18];
extern const uint8_t gm_s15c9j2vv1d2a[39];
extern const uint8_t gm_s15p9kmrsfogp[2];
extern const uint8_t gm_s16mf4cvajh59[13];
extern const uint8_t gm_s1af5e7vkvjv9[8];
extern const uint8_t gm_s1alpdaq78k1g[5];
extern const uint8_t gm_s1asl1e1tvb0k[2];
extern const uint8_t gm_s1bpuqd44lur7[7];
extern const uint8_t gm_s1ctr86inn5iu[24];
extern const uint8_t gm_s1dc9boe5unhg[32];
extern const uint8_t gm_s1e7k26kdaoj3[31];
extern const uint8_t gm_s1fodcgvd7re1[20];
extern const uint8_t gm_s1gm43jp1jqr0[89];
extern const uint8_t gm_s1isj7vodtbvg[37];
extern const uint8_t gm_s1jdtclvlju06[9];
extern const uint8_t gm_s1k6vrpuaktdj[13];
extern const uint8_t gm_s1livc5021kui[9];
extern const uint8_t gm_s1lj31vo6lvqe[26];
extern const uint8_t gm_s1lnh4indnr62[4];
extern const uint8_t gm_s1smed2pig5ts[35];
extern const uint8_t gm_s1spbnihet3ou[25];
extern const uint8_t gm_s1suv7j29n0ea[21];
extern const uint8_t gm_s1tdqlhdsnu5l[14];
extern const uint8_t gm_s1tqe3mtj6vb1[8];
extern const uint8_t gm_s1u3jp3kbt7m6[81];
extern const uint8_t gm_s211k6darac91[10];
extern const uint8_t gm_s22tv9c5r20tl[4];
extern const uint8_t gm_s23t712hkqlmp[5];
extern const uint8_t gm_s25h5btu4ug6a[12];
extern const uint8_t gm_s26crtotu14pn[3];
extern const uint8_t gm_s2cartb32o2of[10];
extern const uint8_t gm_s2cuflhqkkuaq[2];
extern const uint8_t gm_s2hi6cc9n75l5[7];
extern const uint8_t gm_s2j8t1jqamft8[5];
extern const uint8_t gm_s2nf76g2su2k3[15];
extern const uint8_t gm_s2nn3moc8tfri[17];
extern const uint8_t gm_s2nq2i5ut1dni[13];
extern const uint8_t gm_s2of8ntot1on0[81];
extern const uint8_t gm_s2q18esn6v4q4[17];
extern const uint8_t gm_s2tnbv3fg2r22[13];
extern const uint8_t gm_s2u46tincrqmv[25];
extern const uint8_t gm_s2u5posfkbgnq[2];
extern const uint8_t gm_s2u7e0bju5qb8[28];
extern const uint8_t gm_s332n2u4obj9h[49];
extern const uint8_t gm_s33pl04oikskr[5];
extern const uint8_t gm_s34hhp1ucrags[12];
extern const uint8_t gm_s35u3nlsc2qa0[27];
extern const uint8_t gm_s38tgoanp9o78[66];
extern const uint8_t gm_s39mljh669qgl[2];
extern const uint8_t gm_s3bgun93e4bhc[29];
extern const uint8_t gm_s3c7ikv4cpqg1[13];
extern const uint8_t gm_s3e6r026sk2rt[11];
extern const uint8_t gm_s3e9133b3pasn[3];
extern const uint8_t gm_s3hb2q98sfsao[5];
extern const uint8_t gm_s3l29dojrpo6a[12];
extern const uint8_t gm_s3loluab89lqt[11];
extern const uint8_t gm_s3lovgpoph0mh[9];
extern const uint8_t gm_s3nhq46nogqdt[12];
extern const uint8_t gm_s3nnk6pd3d5c0[10];
extern const uint8_t gm_s3o8vm6p6efhi[21];
extern const uint8_t gm_s3on77ql0ndko[17];
extern const uint8_t gm_s3op5s1agh0ju[35];
extern const uint8_t gm_s3p0rbs9hc3lg[2];
extern const uint8_t gm_s3qu37je1jc8f[46];
extern const uint8_t gm_s3rph20cdvn0u[16];
extern const uint8_t gm_s3sb6rrf98gpi[20];
extern const uint8_t gm_s3t74pgkmdntv[35];
extern const uint8_t gm_s3v312rvfthpf[43];
extern const uint8_t gm_s437q2hupict9[17];
extern const uint8_t gm_s44ek1gecbajs[7];
extern const uint8_t gm_s46nbb0pg1qp3[36];
extern const uint8_t gm_s4769el4glhs1[4];
extern const uint8_t gm_s487q6bd4pfu3[50];
extern const uint8_t gm_s48iukd74s6c6[22];
extern const uint8_t gm_s4a4j4epvkeso[11];
extern const uint8_t gm_s4a980fahtblo[3];
extern const uint8_t gm_s4b8airp3rh69[50];
extern const uint8_t gm_s4chbmodjkinv[7];
extern const uint8_t gm_s4dg5a71bcfsh[24];
extern const uint8_t gm_s4ecdm0blb1vb[3];
extern const uint8_t gm_s4emnk8r9sirq[11];
extern const uint8_t gm_s4gh6uvc8i8um[24];
extern const uint8_t gm_s4gilalcmdvu3[8];
extern const uint8_t gm_s4hj0beu8p6ao[27];
extern const uint8_t gm_s4hjde7je8530[8];
extern const uint8_t gm_s4ifh5kc7nc0d[62];
extern const uint8_t gm_s4jh2uktkqkro[22];
extern const uint8_t gm_s4k57chtk2mkc[88];
extern const uint8_t gm_s4kt3mhlp0or9[11];
extern const uint8_t gm_s4m9nol66dh0a[25];
extern const uint8_t gm_s4nj79mj9jk57[21];
extern const uint8_t gm_s4o70d89183c2[4];
extern const uint8_t gm_s4odmq2thgja3[39];
extern const uint8_t gm_s4ou57tmjn6c7[39];
extern const uint8_t gm_s4r2qm241merr[12];
extern const uint8_t gm_s4rmlksbchusu[11];
extern const uint8_t gm_s4sak9mcv04d9[25];
extern const uint8_t gm_s4u2145rj38av[23];
extern const uint8_t gm_s4voqjf3cfb19[96];
extern const uint8_t gm_s50se4flik7p8[108];
extern const uint8_t gm_s512m3mlvu0cv[106];
extern const uint8_t gm_s519l85f26pmp[81];
extern const uint8_t gm_s51lfi73niqcd[62];
extern const uint8_t gm_s52n7ji3kulf2[29];
extern const uint8_t gm_s53c18pcajigs[51];
extern const uint8_t gm_s55edm0in8jpg[19];
extern const uint8_t gm_s588gr73ph5f5[45];
extern const uint8_t gm_s58b2tdsrfkg1[85];
extern const uint8_t gm_s58ndvsqjhesf[6];
extern const uint8_t gm_s59a022mrijic[9];
extern const uint8_t gm_s5aibq2lvbrkq[5];
extern const uint8_t gm_s5bq0p1ohhqqe[15];
extern const uint8_t gm_s5gbgbdradbg1[25];
extern const uint8_t gm_s5i05gtdgdefb[42];
extern const uint8_t gm_s5ivi0sts5foi[9];
extern const uint8_t gm_s5lnt4i227rfk[34];
extern const uint8_t gm_s5lqhiu2bn6of[8];
extern const uint8_t gm_s5n5e484glelv[5];
extern const uint8_t gm_s5q33up034m64[37];
extern const uint8_t gm_s5r5k5b2k7bru[20];
extern const uint8_t gm_s632oftf9nssu[43];
extern const uint8_t gm_s63o5blu3j46d[16];
extern const uint8_t gm_s65rai75evpi7[14];
extern const uint8_t gm_s66b184memqnd[4];
extern const uint8_t gm_s66fbu3uhl900[20];
extern const uint8_t gm_s66fk044n1n0k[9];
extern const uint8_t gm_s66ph0gfa95db[14];
extern const uint8_t gm_s68rktnu8slfa[25];
extern const uint8_t gm_s6clc0pmaeksj[18];
extern const uint8_t gm_s6d960pgtv3l9[26];
extern const uint8_t gm_s6db4pm3k5olv[3];
extern const uint8_t gm_s6jld2vf184ip[28];
extern const uint8_t gm_s6jlko9gsl7im[26];
extern const uint8_t gm_s6khfdbr5aof9[34];
extern const uint8_t gm_s6lod8rc3jv99[46];
extern const uint8_t gm_s6m55kvvtug5k[12];
extern const uint8_t gm_s6ocl6n3lno8m[8];
extern const uint8_t gm_s6potndd81isk[84];
extern const uint8_t gm_s6rivmf4qclvb[71];
extern const uint8_t gm_s6sv4vhunlp6l[9];
extern const uint8_t gm_s6t4r831mukdr[3];
extern const uint8_t gm_s6vmoui2ivq06[10];
extern const uint8_t gm_s70dhiaqijjg0[24];
extern const uint8_t gm_s721l5hj93rdl[50];
extern const uint8_t gm_s74v1q63ilf9i[122];
extern const uint8_t gm_s75m3dt9015lh[15];
extern const uint8_t gm_s76ovr591an92[4];
extern const uint8_t gm_s77fi68iu5q6n[5];
extern const uint8_t gm_s7826b3jmrqb0[10];
extern const uint8_t gm_s78hhb68gttgj[62];
extern const uint8_t gm_s794tb9qjlq1h[42];
extern const uint8_t gm_s79cv04ve2r0t[6];
extern const uint8_t gm_s7atji10aaq5k[7];
extern const uint8_t gm_s7b7j2m1f6fle[71];
extern const uint8_t gm_s7bj0jma5l2mg[39];
extern const uint8_t gm_s7euumoo24h31[3];
extern const uint8_t gm_s7f47bs0i7q74[21];
extern const uint8_t gm_s7i7uukpl183c[4];
extern const uint8_t gm_s7ilf06vf0fi1[22];
extern const uint8_t gm_s7ipvt5onv6ht[4];
extern const uint8_t gm_s7mmjn8cgbhv8[67];
extern const uint8_t gm_s7nnecs6i9eki[41];
extern const uint8_t gm_s7pnhdrn5iusl[53];
extern const uint8_t gm_s7rl9plavbrfo[17];
extern const uint8_t gm_s7s8viq00e4g2[15];
extern const uint8_t gm_s80t4sc5bf88n[82];
extern const uint8_t gm_s81trlqpvp2do[11];
extern const uint8_t gm_s8288s7ch1tvu[75];
extern const uint8_t gm_s83uh7m5068c7[14];
extern const uint8_t gm_s85m9c4pt0ikp[6];
extern const uint8_t gm_s872048h9ttis[26];
extern const uint8_t gm_s873vbpojuh8v[5];
extern const uint8_t gm_s87h4fof1n9ou[11];
extern const uint8_t gm_s87ihcal2vicq[10];
extern const uint8_t gm_s87isqt5t284q[9];
extern const uint8_t gm_s885vckaljhqv[3];
extern const uint8_t gm_s894fmp947sfb[22];
extern const uint8_t gm_s8952afsouaih[21];
extern const uint8_t gm_s8a7jvbqoerpn[21];
extern const uint8_t gm_s8b49h6svih4r[82];
extern const uint8_t gm_s8cu87lmd6ng8[17];
extern const uint8_t gm_s8kki44ucv73v[11];
extern const uint8_t gm_s8kr43nig4sns[8];
extern const uint8_t gm_s8m850dccae8f[88];
extern const uint8_t gm_s8m8lg034q48k[23];
extern const uint8_t gm_s8olahjn69at6[21];
extern const uint8_t gm_s8oln6mi5b5qr[46];
extern const uint8_t gm_s8om3gihgkru8[8];
extern const uint8_t gm_s8pt0g4bme9og[30];
extern const uint8_t gm_s8q575q0mjt4k[6];
extern const uint8_t gm_s8qn6r2vquv2d[24];
extern const uint8_t gm_s8srbeac8og16[29];
extern const uint8_t gm_s8vhc5kn5i8tv[38];
extern const uint8_t gm_s8vthjuk0el8j[63];
extern const uint8_t gm_s927f9s6klgc5[4];
extern const uint8_t gm_s962rkbeukuts[4];
extern const uint8_t gm_s966nqk7bt67q[19];
extern const uint8_t gm_s967vts9f19o3[11];
extern const uint8_t gm_s981alge1qqf2[31];
extern const uint8_t gm_s988kcbq5r7tp[14];
extern const uint8_t gm_s98a5ud3vqhvr[85];
extern const uint8_t gm_s9co2b6h6nhos[16];
extern const uint8_t gm_s9jmloct2mk5m[11];
extern const uint8_t gm_s9k2jkfctp1g5[72];
extern const uint8_t gm_s9kj8vgi6430a[6];
extern const uint8_t gm_s9mgt1mkhtf42[6];
extern const uint8_t gm_s9oqmmiu8qcsh[4];
extern const uint8_t gm_s9pcjvamrhbn7[25];
extern const uint8_t gm_s9po3krkcue72[4];
extern const uint8_t gm_s9pqiujjjjsta[55];
extern const uint8_t gm_s9rbgbg98k824[62];
extern const uint8_t gm_s9tdiht68h68o[4];
extern const uint8_t gm_s9tnrhv72lohp[8];
extern const uint8_t gm_s9vg8k4mbj38f[22];
extern const uint8_t gm_sa132smnv97ed[4];
extern const uint8_t gm_sa16a135q4am6[13];
extern const uint8_t gm_sa23fj423hlk4[6];
extern const uint8_t gm_sa5kad76tohle[3];
extern const uint8_t gm_sa7fm83sqt8aa[16];
extern const uint8_t gm_sa7gjgqof9s56[44];
extern const uint8_t gm_sa831sfid0hf3[2];
extern const uint8_t gm_sa98jv6l3j8el[6];
extern const uint8_t gm_sa9ehjurfkhlj[17];
extern const uint8_t gm_sag4ku07t2k8t[25];
extern const uint8_t gm_saiq60vdu8ckv[10];
extern const uint8_t gm_sajv8cd7k86pe[3];
extern const uint8_t gm_sakaoktvp5alh[52];
extern const uint8_t gm_samqd3pmlgqmg[14];
extern const uint8_t gm_sankagtb3ecgn[58];
extern const uint8_t gm_sao4mumvadoct[4];
extern const uint8_t gm_sao9h06bhkdja[26];
extern const uint8_t gm_saturamfhig5d[45];
extern const uint8_t gm_sauf6ibu7mnba[5];
extern const uint8_t gm_saufuk3rs2i2m[15];
extern const uint8_t gm_savnf0pcaokd0[24];
extern const uint8_t gm_sb0ri502n42ab[16];
extern const uint8_t gm_sb3o36rmuvj28[56];
extern const uint8_t gm_sb54ui2amic32[2];
extern const uint8_t gm_sb7e7uf3pvdko[26];
extern const uint8_t gm_sb7hastj3mkf0[36];
extern const uint8_t gm_sb8jvk2vbau9p[25];
extern const uint8_t gm_sba0715plrn4t[22];
extern const uint8_t gm_sbabklk1lp75f[30];
extern const uint8_t gm_sbbre965bpo5f[77];
extern const uint8_t gm_sbcpd47bv0ru9[63];
extern const uint8_t gm_sbet19mvij5ct[138];
extern const uint8_t gm_sbg03hl2obk72[10];
extern const uint8_t gm_sbg28ee7l5gjs[6];
extern const uint8_t gm_sbgdbpkf33nsc[30];
extern const uint8_t gm_sblodmj4vs4nd[24];
extern const uint8_t gm_sbmip2b8id5kt[4];
extern const uint8_t gm_sbnms71r2jqr5[7];
extern const uint8_t gm_sbp7rkf7ng8nb[33];
extern const uint8_t gm_sbtq9nj91tefv[10];
extern const uint8_t gm_sbu7knoujlojo[56];
extern const uint8_t gm_sbvhfd8f9rd2s[34];
extern const uint8_t gm_sc103nruhmor7[3];
extern const uint8_t gm_sc149ns1jm5on[9];
extern const uint8_t gm_sc21u906vi2gp[72];
extern const uint8_t gm_sc2qutubarto1[24];
extern const uint8_t gm_sc4r4l9k6f577[3];
extern const uint8_t gm_sc5bk1hdqs61j[22];
extern const uint8_t gm_sc7bkbe71it8c[10];
extern const uint8_t gm_sc90o4moufk96[41];
extern const uint8_t gm_scavc1uf2hs8l[7];
extern const uint8_t gm_scc8p0a9eachg[4];
extern const uint8_t gm_scch7vqldh7aj[13];
extern const uint8_t gm_scd7cqpmpn0p9[78];
extern const uint8_t gm_sci406m9tkvjp[32];
extern const uint8_t gm_sci97eob80e74[11];
extern const uint8_t gm_scitmdqfeod1m[6];
extern const uint8_t gm_scjfd9b9vg99c[12];
extern const uint8_t gm_scongfv16i8kh[21];
extern const uint8_t gm_scrnhm4ha22vj[18];
extern const uint8_t gm_scsac975qt8no[18];
extern const uint8_t gm_scstobchrdgiu[67];
extern const uint8_t gm_sctlci97unb16[36];
extern const uint8_t gm_scuaf7ud4smlt[123];
extern const uint8_t gm_sd1uj6gf5v8qh[8];
extern const uint8_t gm_sd2mrmucl6ngt[7];
extern const uint8_t gm_sd66vi8qjocp9[5];
extern const uint8_t gm_sd77rk00a5btd[9];
extern const uint8_t gm_sd80su3vlvhjt[27];
extern const uint8_t gm_sd9r0l17bbuoe[5];
extern const uint8_t gm_sd9ri1vmgds82[9];
extern const uint8_t gm_sd9rifcbfjeai[23];
extern const uint8_t gm_sdark9dtsgt1q[41];
extern const uint8_t gm_sdckdu8fe6iog[7];
extern const uint8_t gm_sdes3rh8ctb7v[21];
extern const uint8_t gm_sdgcpos3mblup[37];
extern const uint8_t gm_sdib10lkj65nm[45];
extern const uint8_t gm_sdl8mgtvebfcs[3];
extern const uint8_t gm_sdpkj0pb6qtc0[33];
extern const uint8_t gm_sdpl6uk3q4cch[6];
extern const uint8_t gm_sdstli6hlsa1e[7];
extern const uint8_t gm_se1krm9tn2oaa[3];
extern const uint8_t gm_se1pn0lpfg41k[18];
extern const uint8_t gm_se241kmu3fnpj[12];
extern const uint8_t gm_se39cci44d9rt[35];
extern const uint8_t gm_se47039ecu2b8[10];
extern const uint8_t gm_se62a9dc1ni8g[16];
extern const uint8_t gm_seb50ruktgoun[14];
extern const uint8_t gm_sebidnsgqg13d[45];
extern const uint8_t gm_sebojpbfjfgaf[3];
extern const uint8_t gm_seccpktgmrevt[2];
extern const uint8_t gm_secneq49c8dtf[36];
extern const uint8_t gm_secrjke11f3ph[13];
extern const uint8_t gm_seetp00i0e1ol[8];
extern const uint8_t gm_seh12nehvgmhj[12];
extern const uint8_t gm_sehko5bb96s6p[5];
extern const uint8_t gm_sehokd57s045g[11];
extern const uint8_t gm_seleu2adn5qnd[18];
extern const uint8_t gm_selmorb0539e5[5];
extern const uint8_t gm_sen562uavan8g[64];
extern const uint8_t gm_seoeuc6nik756[40];
extern const uint8_t gm_ses9qtp6kdd22[8];
extern const uint8_t gm_sesv28ieetg4r[32];
extern const uint8_t gm_setftr5leknrn[23];
extern const uint8_t gm_sf0p9o7g7fr6l[7];
extern const uint8_t gm_sf18e6o1dss49[6];
extern const uint8_t gm_sf46mekb18qm8[14];
extern const uint8_t gm_sf4qi8ut6u3p1[5];
extern const uint8_t gm_sf6kqtaji691r[38];
extern const uint8_t gm_sf7ldnukv79cp[24];
extern const uint8_t gm_sfa86erpod86s[4];
extern const uint8_t gm_sfc9avb7sceba[21];
extern const uint8_t gm_sfd2b9garkl9u[54];
extern const uint8_t gm_sfde9lsgge1ld[26];
extern const uint8_t gm_sfhcr4tad3e77[85];
extern const uint8_t gm_sfjrpo4i6b0at[24];
extern const uint8_t gm_sfltedqje18on[9];
extern const uint8_t gm_sfm9elkq6bn2e[2];
extern const uint8_t gm_sfn5aos9cps1h[13];
extern const uint8_t gm_sfnkt27fe183k[5];
extern const uint8_t gm_sfp78bn17ei97[60];
extern const uint8_t gm_sfpg6jsb3cfp6[23];
extern const uint8_t gm_sfr5j912vnips[8];
extern const uint8_t gm_sfss9c30cdmun[8];
extern const uint8_t gm_sfvc4ovr5hl6h[23];
extern const uint8_t gm_sg2vbd3ovv0d3[5];
extern const uint8_t gm_sg47f6qrh6jrs[32];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_sg5h7btla5ksa[29];
extern const uint8_t gm_sg7m7b9dq441u[28];
extern const uint8_t gm_sg90up8jjg51i[15];
extern const uint8_t gm_sgaj4glha8q4e[3];
extern const uint8_t gm_sgankvlme129s[3];
extern const uint8_t gm_sgdk0atob5av0[6];
extern const uint8_t gm_sgdrhdkbtd5gr[19];
extern const uint8_t gm_sgei68hmngev0[6];
extern const uint8_t gm_sgfbh9novfe35[7];
extern const uint8_t gm_sgfmudgd82uhr[24];
extern const uint8_t gm_sgfqei77bsia8[4];
extern const uint8_t gm_sgib96mf5meqv[11];
extern const uint8_t gm_sgj6i64633q0l[11];
extern const uint8_t gm_sglu5epjv38rl[92];
extern const uint8_t gm_sgmhc3klfmn46[5];
extern const uint8_t gm_sgniqritlkeqk[97];
extern const uint8_t gm_sgurqv8kb2rs7[32];
extern const uint8_t gm_sh0j2ggs1vvoa[2];
extern const uint8_t gm_sh1to1i0u67lu[9];
extern const uint8_t gm_sh2urbm3ndjnn[31];
extern const uint8_t gm_sh4sp5o4s4bj1[9];
extern const uint8_t gm_sh4ufq9bak51r[13];
extern const uint8_t gm_sh7nnj9mbol9t[6];
extern const uint8_t gm_sh8l62ma11hq5[70];
extern const uint8_t gm_sh92psivi881g[20];
extern const uint8_t gm_sh98n1rjca3dc[130];
extern const uint8_t gm_sha7302s2fme2[18];
extern const uint8_t gm_shaeg96fl01va[6];
extern const uint8_t gm_shakeh6dfb84i[17];
extern const uint8_t gm_shbfu7hj4uhkt[16];
extern const uint8_t gm_shbtdicfd8lcc[12];
extern const uint8_t gm_shde4bsckk9mt[4];
extern const uint8_t gm_shdies4nuf4tc[8];
extern const uint8_t gm_she92i1u1a4v5[30];
extern const uint8_t gm_shhugap3t1rkg[41];
extern const uint8_t gm_shi7nidbc64qf[4];
extern const uint8_t gm_shiueud3hvtif[49];
extern const uint8_t gm_shkq4botdoed7[6];
extern const uint8_t gm_shlk3g0tk7m4f[31];
extern const uint8_t gm_shmdne5cle16i[8];
extern const uint8_t gm_shnmjdmsj431f[17];
extern const uint8_t gm_shnpduonp99d0[12];
extern const uint8_t gm_sho5nuaja1vvf[5];
extern const uint8_t gm_shq89iblo3j6k[51];
extern const uint8_t gm_shrtuk3jka1au[16];
extern const uint8_t gm_shsifme8hcenm[17];
extern const uint8_t gm_shtrdthev5fjn[14];
extern const uint8_t gm_shtvnkmjp804q[23];
extern const uint8_t gm_shvak64vhokft[26];
extern const uint8_t gm_si0mnqg6j1eu8[19];
extern const uint8_t gm_si4grd8l1q18d[21];
extern const uint8_t gm_si63pu8a73i54[73];
extern const uint8_t gm_si6sr5gqkcui7[6];
extern const uint8_t gm_si7fe9i76cdgb[13];
extern const uint8_t gm_siamquc19uikr[2];
extern const uint8_t gm_siapf4ssb1jv4[5];
extern const uint8_t gm_sibmp9mck7osv[13];
extern const uint8_t gm_sicq1bvp13t5d[23];
extern const uint8_t gm_sicuqs9kpmqsn[14];
extern const uint8_t gm_sigac1ehmei1f[69];
extern const uint8_t gm_siiqktevj2s2h[25];
extern const uint8_t gm_sij2r6jhpquej[12];
extern const uint8_t gm_sikpqtja8pqpv[3];
extern const uint8_t gm_sikspprj7od7l[43];
extern const uint8_t gm_sildigrhtv45e[18];
extern const uint8_t gm_sio8t6i3tf974[11];
extern const uint8_t gm_siot2vlveunn8[18];
extern const uint8_t gm_sirg36m1q4cjm[55];
extern const uint8_t gm_siscc5ella8ma[4];
extern const uint8_t gm_siselrhsqskvi[6];
extern const uint8_t gm_sisp52otedii5[23];
extern const uint8_t gm_siv3d9he09v3r[44];
extern const uint8_t gm_sivuq9c7rjrh5[16];
extern const uint8_t gm_sj2tf1ift8sga[21];
extern const uint8_t gm_sj36eemfvep3a[56];
extern const uint8_t gm_sj3ehailc2pgo[52];
extern const uint8_t gm_sj486prdcn2go[14];
extern const uint8_t gm_sj7i3vhsq2ifl[38];
extern const uint8_t gm_sjdn5gs7lu39i[57];
extern const uint8_t gm_sjeor15vsb5a9[21];
extern const uint8_t gm_sjfdnh735o7f8[5];
extern const uint8_t gm_sjgjjqhek1h0r[17];
extern const uint8_t gm_sjh6cl9hs66k6[37];
extern const uint8_t gm_sjiqaj2pet9ol[65];
extern const uint8_t gm_sjjc564tiep5s[13];
extern const uint8_t gm_sjk23rfp9022d[14];
extern const uint8_t gm_sjkj5g78lejrj[4];
extern const uint8_t gm_sjlm3iqiuuhuo[7];
extern const uint8_t gm_sjm54r6h90i7e[63];
extern const uint8_t gm_sjnkguo0atpm5[3];
extern const uint8_t gm_sjnv3p8t49clu[9];
extern const uint8_t gm_sjqk113ohikfd[50];
extern const uint8_t gm_sjqs7q3ostqbm[4];
extern const uint8_t gm_sjrj6qdrion32[35];
extern const uint8_t gm_sjtmb379rteji[25];
extern const uint8_t gm_sju4s3ndpnsge[107];
extern const uint8_t gm_sk09uplg1v4qc[16];
extern const uint8_t gm_sk0h761p8pjoe[43];
extern const uint8_t gm_sk4u34fs8qq60[38];
extern const uint8_t gm_sk5b198l61a7j[42];
extern const uint8_t gm_sk5bng3h8n2g7[6];
extern const uint8_t gm_sk754mj3p1el6[2];
extern const uint8_t gm_sk88l68smd6kt[23];
extern const uint8_t gm_skbblqa84g6pp[57];
extern const uint8_t gm_skbmmrtbskpao[8];
extern const uint8_t gm_skem4050p6ec1[13];
extern const uint8_t gm_skhcthij717g7[11];
extern const uint8_t gm_skiv4voi8bqij[20];
extern const uint8_t gm_skkqaektdhkn1[29];
extern const uint8_t gm_skl3cimaihkgu[26];
extern const uint8_t gm_skl8iadfmm1va[44];
extern const uint8_t gm_skmg81d57fq1r[31];
extern const uint8_t gm_skmsgkj4jeo7n[6];
extern const uint8_t gm_skn9hk67h347k[8];
extern const uint8_t gm_skq2b15b87en9[63];
extern const uint8_t gm_skqd6sribr4qj[32];
extern const uint8_t gm_skqf89fdi6p8e[12];
extern const uint8_t gm_skr2kn3pd8es7[11];
extern const uint8_t gm_skrdl5pdcve8g[43];
extern const uint8_t gm_sktf16uersaon[9];
extern const uint8_t gm_skuscavdu74bi[28];
extern const uint8_t gm_skvak5nkmd757[5];
extern const uint8_t gm_skvqkn3gte5mk[11];
extern const uint8_t gm_sl23n0qkt3j4u[28];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_sl439hggqojfk[15];
extern const uint8_t gm_sl69n28ucapfg[21];
extern const uint8_t gm_sl7p035rs001b[27];
extern const uint8_t gm_sl8of2tnl835f[6];
extern const uint8_t gm_sla366gd7nphd[58];
extern const uint8_t gm_slbqo2q5mg776[107];
extern const uint8_t gm_slgmqgkioa4u6[3];
extern const uint8_t gm_sligbvojecf44[15];
extern const uint8_t gm_sliqgq722snd7[25];
extern const uint8_t gm_sljn8aau5qd4v[23];
extern const uint8_t gm_slp60pbhoot2j[15];
extern const uint8_t gm_slpjnnki5g0r0[25];
extern const uint8_t gm_slpo22sjs83b1[5];
extern const uint8_t gm_slq58vfha8k9h[2];
extern const uint8_t gm_slq91lj6mcb34[17];
extern const uint8_t gm_slrtg04n254p4[19];
extern const uint8_t gm_sltjg0sbhbo73[13];
extern const uint8_t gm_sluiboi2c0d5n[58];
extern const uint8_t gm_slvvpj912a5bg[4];
extern const uint8_t gm_sm2q5304t3pab[26];
extern const uint8_t gm_sm3pe8sptk65k[24];
extern const uint8_t gm_sm5be4659ulci[2];
extern const uint8_t gm_sm5orhlj9roj4[73];
extern const uint8_t gm_sm8m4kp0f7r62[13];
extern const uint8_t gm_sm8t3g6c72ol4[62];
extern const uint8_t gm_sma6ellkcmke6[26];
extern const uint8_t gm_smc854k364mj6[21];
extern const uint8_t gm_smf5jnr5ps1bl[5];
extern const uint8_t gm_smo0ade7fakou[8];
extern const uint8_t gm_smohsnbvmf059[10];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_smptjqchq7bt0[47];
extern const uint8_t gm_smq2niiusplb0[40];
extern const uint8_t gm_smu48daue2qai[6];
extern const uint8_t gm_sn0n6sp04joni[82];
extern const uint8_t gm_sn0peadng5i31[3];
extern const uint8_t gm_sn2gg3b98t635[21];
extern const uint8_t gm_sn5sdd3ulbsoo[13];
extern const uint8_t gm_sn5sjb95plsev[27];
extern const uint8_t gm_sn790bmojc3gl[33];
extern const uint8_t gm_sn7k3frnltojm[8];
extern const uint8_t gm_sn7tl9jolqoj1[3];
extern const uint8_t gm_sn8alsh9na9ne[12];
extern const uint8_t gm_sn9gq20tga4vu[35];
extern const uint8_t gm_snenkhfev166s[3];
extern const uint8_t gm_snf16gr70fhka[11];
extern const uint8_t gm_snh0sl2cdagdn[13];
extern const uint8_t gm_snh5ve0osdp08[7];
extern const uint8_t gm_snikjq3vkoue5[14];
extern const uint8_t gm_snivf25e5fme8[6];
extern const uint8_t gm_snja4gioias3h[19];
extern const uint8_t gm_snkldl7hr4htt[4];
extern const uint8_t gm_snmep73bl34j8[7];
extern const uint8_t gm_snmm68ee1rq48[41];
extern const uint8_t gm_sno069vrt5g9q[4];
extern const uint8_t gm_snp0oqa4m79hk[6];
extern const uint8_t gm_snp7ikulihr3k[4];
extern const uint8_t gm_snps96dj7ecq0[17];
extern const uint8_t gm_snqevmbeuqcmu[10];
extern const uint8_t gm_snr5o5tak6405[4];
extern const uint8_t gm_sns1hl83hdlcn[5];
extern const uint8_t gm_sns75reqq32d2[4];
extern const uint8_t gm_snsm8iph7dmmv[34];
extern const uint8_t gm_snukl6jqep6jf[4];
extern const uint8_t gm_snvdjaimbegbc[12];
extern const uint8_t gm_snvn3bog96650[22];
extern const uint8_t gm_snvodad5t43r7[11];
extern const uint8_t gm_so2sjlodq81qn[13];
extern const uint8_t gm_so4il7qv5abqc[18];
extern const uint8_t gm_so514oj5nbhcu[2];
extern const uint8_t gm_so5c2bcepn6c6[15];
extern const uint8_t gm_so5p8rnf116kd[34];
extern const uint8_t gm_so6e0kl9gkq21[46];
extern const uint8_t gm_so6pn4351gvl0[9];
extern const uint8_t gm_so77ks9ivg559[9];
extern const uint8_t gm_so9fi6r28770a[3];
extern const uint8_t gm_soa9mnl4ahjud[8];
extern const uint8_t gm_soaukr1udufqk[19];
extern const uint8_t gm_sodbre2f09jq7[10];
extern const uint8_t gm_sodq0gu838ini[139];
extern const uint8_t gm_sog9gpimub31i[7];
extern const uint8_t gm_soiad5r9c65ru[37];
extern const uint8_t gm_soimgd0jo62fr[28];
extern const uint8_t gm_sojts6dcvra33[35];
extern const uint8_t gm_som0q53jqvjh3[5];
extern const uint8_t gm_somon4mdq0gpj[24];
extern const uint8_t gm_son0j0k0t10ro[8];
extern const uint8_t gm_soo5q2bffam33[33];
extern const uint8_t gm_soqt3jnmovq5l[4];
extern const uint8_t gm_sov8mb7nclpkl[30];
extern const uint8_t gm_sovv48653dnju[40];
extern const uint8_t gm_sp02qqgucmpt7[3];
extern const uint8_t gm_sp0iqkuu2lvpl[14];
extern const uint8_t gm_sp33bek143l58[23];
extern const uint8_t gm_sp3k6emq42nh4[10];
extern const uint8_t gm_sp45k690j55rb[330];
extern const uint8_t gm_sp4acsbhsp3do[35];
extern const uint8_t gm_sp4nb7cm30kbc[36];
extern const uint8_t gm_sp4skfj2bn2ut[7];
extern const uint8_t gm_sp51dovg85ku9[40];
extern const uint8_t gm_sp598n426d61b[40];
extern const uint8_t gm_sp7cdd0n91vli[8];
extern const uint8_t gm_sp8o48ld4n4jq[24];
extern const uint8_t gm_sp9acfc9ddurj[10];
extern const uint8_t gm_spaa4sseck2fg[45];
extern const uint8_t gm_spahjd22mjgtd[27];
extern const uint8_t gm_spdm0kqdda6co[25];
extern const uint8_t gm_spdpobhso0dbc[10];
extern const uint8_t gm_speojrsjsem8a[50];
extern const uint8_t gm_spf5krhuq011v[11];
extern const uint8_t gm_spg6s3e4lci26[10];
extern const uint8_t gm_spgg3ntgofsmk[47];
extern const uint8_t gm_spgnoteg4vcil[11];
extern const uint8_t gm_spi29usah9aa9[106];
extern const uint8_t gm_spj0hqsg585et[14];
extern const uint8_t gm_spk7me42st6ce[44];
extern const uint8_t gm_spkcu8lv7g8jc[5];
extern const uint8_t gm_spmgsv94458ho[59];
extern const uint8_t gm_spmkn6krbjnjh[10];
extern const uint8_t gm_spni6j7splqto[8];
extern const uint8_t gm_spod3tmkh25up[2];
extern const uint8_t gm_sppi3p46qtdlg[16];
extern const uint8_t gm_sq05ai6ts8qlk[17];
extern const uint8_t gm_sq0h7jjc6dtk5[4];
extern const uint8_t gm_sq2ocipds96aa[19];
extern const uint8_t gm_sq2v6p3m3a5jn[26];
extern const uint8_t gm_sq3jr80otu7tj[3];
extern const uint8_t gm_sq4jcg2uujqmj[16];
extern const uint8_t gm_sq7ohh8h77bn7[26];
extern const uint8_t gm_sq9i3vfk7nqs8[10];
extern const uint8_t gm_sqa29afvhov50[6];
extern const uint8_t gm_sqbstqdssta1a[48];
extern const uint8_t gm_sqc2or5f1575b[31];
extern const uint8_t gm_sqdfr4k3vea5p[4];
extern const uint8_t gm_sqfe8a5cd6b60[7];
extern const uint8_t gm_sqh0568fl8oao[14];
extern const uint8_t gm_sqhe7365v82gi[16];
extern const uint8_t gm_sqhqlj2oc6h5k[20];
extern const uint8_t gm_sqkk84ckt4rm6[46];
extern const uint8_t gm_sqlk0h0kae56e[8];
extern const uint8_t gm_sqmr87iegdcns[7];
extern const uint8_t gm_sqn4031c223rk[13];
extern const uint8_t gm_sqne04cli71t5[30];
extern const uint8_t gm_sqnf6qh8bibsu[18];
extern const uint8_t gm_sqqfe3o1gh1ab[55];
extern const uint8_t gm_sqtojn396s09d[11];
extern const uint8_t gm_squ7ob8ltdkn4[20];
extern const uint8_t gm_sqvb27hiolbh8[11];
extern const uint8_t gm_sqvepl1893o5g[3];
extern const uint8_t gm_sr0u787bpqkqg[28];
extern const uint8_t gm_sr16qvb2o4056[53];
extern const uint8_t gm_sr1v242f7rml9[10];
extern const uint8_t gm_sr23o038u76nd[13];
extern const uint8_t gm_sr2ptnspelf8s[98];
extern const uint8_t gm_sr3s1oi48i6m6[16];
extern const uint8_t gm_sr4qbrk6tlgaa[1];
extern const uint8_t gm_sr5j1k0g236qh[68];
extern const uint8_t gm_sr5s632lvio16[62];
extern const uint8_t gm_sr7ga013iei9a[4];
extern const uint8_t gm_sr8dujibvqj2g[82];
extern const uint8_t gm_sr9i7j9bpmaec[11];
extern const uint8_t gm_sragmmlrm20js[3];
extern const uint8_t gm_srb0ps8mir4li[9];
extern const uint8_t gm_srbp7aar5n2sa[14];
extern const char gm_src0dtioet3p4f6[];
extern const uint8_t gm_src0qvon2jl38[28];
extern const char gm_src4hj0beu8p6ao[];
extern const char gm_src4mnsbede6fos[];
extern const char gm_src4rbevsr9gjng[];
extern const char gm_src5eu5l4a7gv6s[];
extern const char gm_src8rnfmstvlnko[];
extern const char gm_src9pvgnpibl2nm[];
extern const char gm_srca7ftmqbpnt8o[];
extern const char gm_srcb4m5qm2daehm[];
extern const char gm_srcbcu248l2blsh[];
extern const char gm_srcbq9k9kvdokbf[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srchimkvmtd6oqn[];
extern const char gm_srcjgd75f56q528[];
extern const char gm_srck5orfpjti60c[];
extern const uint8_t gm_srcl5693p5ru5[17];
extern const char gm_srcl8pn2pjtmj6k[];
extern const char gm_srclbrqcr0vjbu7[];
extern const char gm_srcm8m4ndqum1bp[];
extern const char gm_srcmhupam4se3h5[];
extern const char gm_srcmkeks49vtheo[];
extern const char gm_srcomg9rbqk7eqo[];
extern const char gm_srcvmmksi0829pa[];
extern const uint8_t gm_srefpimq1sas7[4];
extern const uint8_t gm_sreie3avjjb9l[64];
extern const uint8_t gm_srge6muj16eos[31];
extern const uint8_t gm_srge7749e05uu[16];
extern const uint8_t gm_srgf2amtue2e1[57];
extern const uint8_t gm_srhs1fn12neea[33];
extern const uint8_t gm_srhtnnu7r6ead[20];
extern const uint8_t gm_srkvn420e4huu[26];
extern const uint8_t gm_srm32inqe4h6s[10];
extern const uint8_t gm_srne5d503fcjg[5];
extern const uint8_t gm_srnn7fn5ngpbk[17];
extern const uint8_t gm_srrkjtivok8h4[9];
extern const uint8_t gm_srs1vrn2uaams[2];
extern const uint8_t gm_srtlfdmpif4qk[9];
extern const uint8_t gm_srucsf9466hv7[5];
extern const uint8_t gm_srv4dcfccuset[3];
extern const uint8_t gm_srv5rbhjb8ns5[15];
extern const uint8_t gm_ss1tfcodfeqeu[3];
extern const uint8_t gm_ss41pl5vtg7un[72];
extern const uint8_t gm_ss6dev5u7tl99[12];
extern const uint8_t gm_ss7iv2kssvf80[7];
extern const uint8_t gm_ss7r3ipjqt74o[62];
extern const uint8_t gm_ss9vj0o06n3e8[8];
extern const uint8_t gm_ssa0pabeurppq[20];
extern const uint8_t gm_ssd7gce6jed13[7];
extern const uint8_t gm_sse9dgkusbtnf[5];
extern const uint8_t gm_ssffver18si54[25];
extern const uint8_t gm_ssgeom7733jik[5];
extern const uint8_t gm_sshop8kf5qfhm[63];
extern const uint8_t gm_ssj1mfqvo884a[62];
extern const uint8_t gm_ssjhh9bdn23jf[17];
extern const uint8_t gm_ssqijaiieh11m[97];
extern const uint8_t gm_ssr6vk8erbj18[13];
extern const uint8_t gm_sss3bmvruos1t[9];
extern const uint8_t gm_sss60if2anvc8[5];
extern const uint8_t gm_sst2khrvr4nus[10];
extern const uint8_t gm_ssvvtpgta681j[19];
extern const uint8_t gm_st3ja0nqi37bv[2];
extern const uint8_t gm_st3m5olipe6ov[17];
extern const uint8_t gm_st3mnofi7dhrs[19];
extern const uint8_t gm_st547kc8a6rg5[16];
extern const uint8_t gm_st5bsv3b3beg9[22];
extern const uint8_t gm_st5ngsmk07040[8];
extern const uint8_t gm_st68urebqr4l9[8];
extern const uint8_t gm_st78509mboaa4[22];
extern const uint8_t gm_st943craifob3[31];
extern const uint8_t gm_statjrbfbnhar[11];
extern const uint8_t gm_stbjrsoqc456r[12];
extern const uint8_t gm_stddp43pjd9r1[51];
extern const uint8_t gm_stgdc102al061[15];
extern const uint8_t gm_stghmvb237pbc[68];
extern const uint8_t gm_stklgu6kchs7r[49];
extern const uint8_t gm_stm8v8ngvll3q[16];
extern const uint8_t gm_stmsadvf54k73[3];
extern const uint8_t gm_stobu0djed6ck[10];
extern const uint8_t gm_stou2bl2ross2[70];
extern const uint8_t gm_stpspajee50on[83];
extern const uint8_t gm_stqvtvp1hc371[12];
extern const uint8_t gm_str717877u0ac[70];
extern const uint8_t gm_strcbt1c3upss[4];
extern const uint8_t gm_stsvc1ssgs83i[62];
extern const uint8_t gm_sttasaa2bp05i[22];
extern const uint8_t gm_su4k3egqpe4el[24];
extern const uint8_t gm_su50gais1htu0[38];
extern const uint8_t gm_su5bsj1nioctr[22];
extern const uint8_t gm_su66bdcms0hot[28];
extern const uint8_t gm_su6ol10q7la3d[7];
extern const uint8_t gm_su7tg2occn1k0[15];
extern const uint8_t gm_su8mkvs9pi0v1[18];
extern const uint8_t gm_subcm6amchfvv[5];
extern const uint8_t gm_sucip17pohakb[22];
extern const uint8_t gm_sueo2nge7h013[14];
extern const uint8_t gm_sueu6j10ivm5f[41];
extern const uint8_t gm_sujipgkhb2fih[8];
extern const uint8_t gm_sujn2evt64i1c[5];
extern const uint8_t gm_sujs43rrijg57[102];
extern const uint8_t gm_sukriak12588g[5];
extern const uint8_t gm_suma2jmsqofqr[93];
extern const uint8_t gm_sunidvof1bsgr[33];
extern const uint8_t gm_sup5ecv5jiqbn[119];
extern const uint8_t gm_sup9bfr0np428[9];
extern const uint8_t gm_surmvto4bkupk[38];
extern const uint8_t gm_surt6bemh510v[31];
extern const uint8_t gm_suvmqfnqnlfkp[36];
extern const uint8_t gm_sv150rl18b4qa[4];
extern const uint8_t gm_sv3gqbo7rudsj[13];
extern const uint8_t gm_sv66c8ae6kvdq[19];
extern const uint8_t gm_sv732pptj1lih[10];
extern const uint8_t gm_sv7dgo8dqnob9[24];
extern const uint8_t gm_sv8h6uqv71uc1[13];
extern const uint8_t gm_svaaloo7n72id[9];
extern const uint8_t gm_svb4l7qho0a9o[16];
extern const uint8_t gm_svbftsm94r0bv[7];
extern const uint8_t gm_svc4683ihq7oh[7];
extern const uint8_t gm_svd9icup57bmm[27];
extern const uint8_t gm_svhavo13qha5k[4];
extern const uint8_t gm_svirf1u8t89n0[47];
extern const uint8_t gm_svk1fq3llqdta[10];
extern const uint8_t gm_svl5ddjf64ul7[18];
extern const uint8_t gm_svlbiokurll04[12];
extern const uint8_t gm_svnpflkpvd513[5];
extern const uint8_t gm_svsf0pu3t8u6m[7];
extern const uint8_t gm_svth7kg659g2i[13];
extern const uint8_t gm_svutc5hf6cgiv[2];
extern const gm_tmpl_piece gm_tpl005eoei82778_p[];
extern const gm_spec *const gm_tpl005eoei82778_s[];
extern const gm_tmpl gm_tpl00eps1l57c5a;
extern const uint32_t gm_tpl00eps1l57c5a_i[];
extern const gm_tmpl_piece gm_tpl00eps1l57c5a_p[];
extern const gm_spec *const gm_tpl00eps1l57c5a_s[];
extern const gm_tmpl_piece gm_tpl016q9eabhmjs_p[];
extern const uint32_t gm_tpl07mnbdjjl9l9_i[];
extern const gm_tmpl_piece gm_tpl083ga8282tol_p[];
extern const uint32_t gm_tpl086m1ajg247c_i[];
extern const gm_tmpl gm_tpl09i91qe7df8d;
extern const uint32_t gm_tpl09i91qe7df8d_i[];
extern const gm_tmpl_piece gm_tpl09i91qe7df8d_p[];
extern const gm_spec *const gm_tpl09i91qe7df8d_s[];
extern const uint32_t gm_tpl0gp8c85b2lf5_i[];
extern const gm_tmpl gm_tpl0j5i33et5u62;
extern const uint32_t gm_tpl0j5i33et5u62_i[];
extern const gm_tmpl_piece gm_tpl0j5i33et5u62_p[];
extern const gm_spec *const gm_tpl0j5i33et5u62_s[];
extern const gm_tmpl gm_tpl0rhldcdavmcg;
extern const uint32_t gm_tpl0rhldcdavmcg_i[];
extern const gm_tmpl_piece gm_tpl0rhldcdavmcg_p[];
extern const gm_spec *const gm_tpl0rhldcdavmcg_s[];
extern const gm_spec *const gm_tpl0scna75sco5f_s[];
extern const gm_tmpl gm_tpl0tljhf3n7k2p;
extern const uint32_t gm_tpl0tljhf3n7k2p_i[];
extern const gm_tmpl_piece gm_tpl0tljhf3n7k2p_p[];
extern const gm_spec *const gm_tpl0tljhf3n7k2p_s[];
extern const gm_spec *const gm_tpl0vock46lp3ec_s[];
extern const gm_tmpl_piece gm_tpl149k5asebpko_p[];
extern const gm_tmpl gm_tpl150n44984e0j;
extern const uint32_t gm_tpl150n44984e0j_i[];
extern const gm_tmpl_piece gm_tpl150n44984e0j_p[];
extern const gm_spec *const gm_tpl150n44984e0j_s[];
extern const uint32_t gm_tpl16elqfq3d1nr_i[];
extern const gm_spec *const gm_tpl16petnrgdcd0_s[];
extern const gm_tmpl gm_tpl17t0pmu1kh1u;
extern const uint32_t gm_tpl17t0pmu1kh1u_i[];
extern const gm_tmpl_piece gm_tpl17t0pmu1kh1u_p[];
extern const gm_spec *const gm_tpl17t0pmu1kh1u_s[];
extern const gm_tmpl gm_tpl1avjsgn54rqb;
extern const uint32_t gm_tpl1avjsgn54rqb_i[];
extern const gm_tmpl_piece gm_tpl1avjsgn54rqb_p[];
extern const gm_spec *const gm_tpl1avjsgn54rqb_s[];
extern const uint32_t gm_tpl1c0b1s109fa4_i[];
extern const gm_tmpl gm_tpl1c171lb88cdd;
extern const uint32_t gm_tpl1c171lb88cdd_i[];
extern const gm_tmpl_piece gm_tpl1c171lb88cdd_p[];
extern const gm_spec *const gm_tpl1c171lb88cdd_s[];
extern const gm_spec *const gm_tpl1dleoebfmvhp_s[];
extern const uint32_t gm_tpl1f7c1o805fpf_i[];
extern const gm_tmpl_piece gm_tpl1f7c1o805fpf_p[];
extern const gm_tmpl_piece gm_tpl1gtefnja08ps_p[];
extern const gm_tmpl_piece gm_tpl1jgrbdjt2sm3_p[];
extern const gm_tmpl_piece gm_tpl1o2hk14gjjj0_p[];
extern const gm_tmpl gm_tpl1oodsdaf08oj;
extern const uint32_t gm_tpl1oodsdaf08oj_i[];
extern const gm_tmpl_piece gm_tpl1oodsdaf08oj_p[];
extern const gm_spec *const gm_tpl1oodsdaf08oj_s[];
extern const uint32_t gm_tpl1pfe6dsac6dr_i[];
extern const gm_tmpl_piece gm_tpl1u3j3qlmtjj2_p[];
extern const gm_tmpl gm_tpl1uf3f46uq3oj;
extern const uint32_t gm_tpl1uf3f46uq3oj_i[];
extern const gm_tmpl_piece gm_tpl1uf3f46uq3oj_p[];
extern const gm_spec *const gm_tpl1uf3f46uq3oj_s[];
extern const gm_spec *const gm_tpl233lm3m83499_s[];
extern const uint32_t gm_tpl29spsi1atllj_i[];
extern const gm_tmpl gm_tpl2aca96qot4p8;
extern const uint32_t gm_tpl2aca96qot4p8_i[];
extern const gm_tmpl_piece gm_tpl2aca96qot4p8_p[];
extern const gm_spec *const gm_tpl2aca96qot4p8_s[];
extern const gm_tmpl gm_tpl2d7ij9b2sa2u;
extern const uint32_t gm_tpl2d7ij9b2sa2u_i[];
extern const gm_tmpl_piece gm_tpl2d7ij9b2sa2u_p[];
extern const gm_spec *const gm_tpl2d7ij9b2sa2u_s[];
extern const gm_spec *const gm_tpl2egb012obd94_s[];
extern const uint32_t gm_tpl2kgmgv2ueqo4_i[];
extern const uint32_t gm_tpl2lqr5lnbpsvm_i[];
extern const gm_spec *const gm_tpl2n8jqp2rhn52_s[];
extern const gm_tmpl_piece gm_tpl2qal2i0dmdum_p[];
extern const gm_spec *const gm_tpl2re1r0fre48m_s[];
extern const uint32_t gm_tpl2uf0gbqi8flv_i[];
extern const gm_tmpl_piece gm_tpl31lgghh3mal3_p[];
extern const uint32_t gm_tpl328oas8hh4jg_i[];
extern const gm_tmpl gm_tpl33em4maossan;
extern const uint32_t gm_tpl33em4maossan_i[];
extern const gm_tmpl_piece gm_tpl33em4maossan_p[];
extern const gm_spec *const gm_tpl33em4maossan_s[];
extern const uint32_t gm_tpl355ags9581ob_i[];
extern const gm_tmpl gm_tpl3cldid2v21cr;
extern const uint32_t gm_tpl3cldid2v21cr_i[];
extern const gm_tmpl_piece gm_tpl3cldid2v21cr_p[];
extern const gm_spec *const gm_tpl3cldid2v21cr_s[];
extern const gm_tmpl_piece gm_tpl3melp777ubs8_p[];
extern const gm_tmpl_piece gm_tpl3n4tjpl0d8tk_p[];
extern const uint32_t gm_tpl3t5edr01qp5c_i[];
extern const gm_spec *const gm_tpl3t5edr01qp5c_s[];
extern const gm_tmpl gm_tpl3tkekujl97kv;
extern const uint32_t gm_tpl3tkekujl97kv_i[];
extern const gm_tmpl_piece gm_tpl3tkekujl97kv_p[];
extern const gm_spec *const gm_tpl3tkekujl97kv_s[];
extern const gm_tmpl_piece gm_tpl3ttr7njhqa54_p[];
extern const uint32_t gm_tpl409di1gnsfit_i[];
extern const uint32_t gm_tpl44cjgoji4tlu_i[];
extern const gm_tmpl_piece gm_tpl44cjgoji4tlu_p[];
extern const gm_spec *const gm_tpl4524ekle00ud_s[];
extern const gm_tmpl_piece gm_tpl45q9srugpqts_p[];
extern const gm_tmpl gm_tpl470f2c4pe1su;
extern const uint32_t gm_tpl470f2c4pe1su_i[];
extern const gm_tmpl_piece gm_tpl470f2c4pe1su_p[];
extern const gm_spec *const gm_tpl470f2c4pe1su_s[];
extern const gm_spec *const gm_tpl48h8br68c917_s[];
extern const uint32_t gm_tpl499l2fj2qs8e_i[];
extern const uint32_t gm_tpl4bpbmadpmu1i_i[];
extern const gm_spec *const gm_tpl4c2mfb3cngak_s[];
extern const gm_spec *const gm_tpl4cku8gtc050h_s[];
extern const gm_spec *const gm_tpl4dkmnviaa508_s[];
extern const gm_spec *const gm_tpl4fm7lnhj31fn_s[];
extern const gm_spec *const gm_tpl4g6bpqlb10dt_s[];
extern const uint32_t gm_tpl4i05ieg4a32v_i[];
extern const uint32_t gm_tpl4js09etrrdbl_i[];
extern const gm_tmpl_piece gm_tpl4l75up1u8gpg_p[];
extern const gm_tmpl_piece gm_tpl4mli0f9rjihf_p[];
extern const gm_tmpl gm_tpl4q85bhnvebi6;
extern const uint32_t gm_tpl4q85bhnvebi6_i[];
extern const gm_tmpl_piece gm_tpl4q85bhnvebi6_p[];
extern const gm_spec *const gm_tpl4q85bhnvebi6_s[];
extern const gm_spec *const gm_tpl4r3nb3bvll23_s[];
extern const uint32_t gm_tpl4tk9leh8nue4_i[];
extern const gm_spec *const gm_tpl52qe1v3f7tr8_s[];
extern const gm_tmpl gm_tpl54tnh29jjfju;
extern const uint32_t gm_tpl54tnh29jjfju_i[];
extern const gm_tmpl_piece gm_tpl54tnh29jjfju_p[];
extern const gm_spec *const gm_tpl54tnh29jjfju_s[];
extern const gm_spec *const gm_tpl5a8og2hcltt3_s[];
extern const gm_tmpl_piece gm_tpl5cnv021ebod7_p[];
extern const gm_spec *const gm_tpl5cnv021ebod7_s[];
extern const gm_tmpl gm_tpl5hraomijgptv;
extern const uint32_t gm_tpl5hraomijgptv_i[];
extern const gm_tmpl_piece gm_tpl5hraomijgptv_p[];
extern const gm_spec *const gm_tpl5hraomijgptv_s[];
extern const gm_tmpl_piece gm_tpl5i8vi7ph4hfi_p[];
extern const gm_tmpl_piece gm_tpl5jb9rn2u95g6_p[];
extern const uint32_t gm_tpl5ncc9ksm4v9s_i[];
extern const gm_tmpl_piece gm_tpl5ncc9ksm4v9s_p[];
extern const uint32_t gm_tpl5pcqlvivvo1s_i[];
extern const uint32_t gm_tpl5q9oi9aqgs43_i[];
extern const gm_spec *const gm_tpl5r25bpo8hobt_s[];
extern const uint32_t gm_tpl5utcgga3g5km_i[];
extern const gm_tmpl_piece gm_tpl5vbp9fc0mpc1_p[];
extern const gm_tmpl gm_tpl642cf7k81lop;
extern const uint32_t gm_tpl642cf7k81lop_i[];
extern const gm_tmpl_piece gm_tpl642cf7k81lop_p[];
extern const gm_spec *const gm_tpl642cf7k81lop_s[];
extern const uint32_t gm_tpl64qrh372lslh_i[];
extern const gm_tmpl gm_tpl65nnuqtjd24o;
extern const uint32_t gm_tpl65nnuqtjd24o_i[];
extern const gm_tmpl_piece gm_tpl65nnuqtjd24o_p[];
extern const gm_spec *const gm_tpl65nnuqtjd24o_s[];
extern const uint32_t gm_tpl6boglt2rkmh4_i[];
extern const gm_tmpl_piece gm_tpl6fm59pne5ng7_p[];
extern const gm_spec *const gm_tpl6fm59pne5ng7_s[];
extern const gm_spec *const gm_tpl6ih523lg42o0_s[];
extern const gm_tmpl_piece gm_tpl6jo4mmkdq2l1_p[];
extern const gm_tmpl gm_tpl6md5hu7rmp82;
extern const uint32_t gm_tpl6md5hu7rmp82_i[];
extern const gm_tmpl_piece gm_tpl6md5hu7rmp82_p[];
extern const gm_spec *const gm_tpl6md5hu7rmp82_s[];
extern const gm_tmpl_piece gm_tpl6q4b2p6tude6_p[];
extern const gm_tmpl gm_tpl6qn0lh1bihvs;
extern const uint32_t gm_tpl6qn0lh1bihvs_i[];
extern const gm_tmpl_piece gm_tpl6qn0lh1bihvs_p[];
extern const gm_spec *const gm_tpl6qn0lh1bihvs_s[];
extern const gm_tmpl_piece gm_tpl6vfpiq020ehi_p[];
extern const gm_spec *const gm_tpl713oonjl3hb2_s[];
extern const uint32_t gm_tpl729pobd112ab_i[];
extern const gm_spec *const gm_tpl77hog51tnj6o_s[];
extern const gm_tmpl_piece gm_tpl79dl5q8ggblg_p[];
extern const gm_spec *const gm_tpl79dl5q8ggblg_s[];
extern const gm_tmpl_piece gm_tpl7b1ibjg22p4i_p[];
extern const gm_tmpl gm_tpl7bbfeces83t7;
extern const uint32_t gm_tpl7bbfeces83t7_i[];
extern const gm_tmpl_piece gm_tpl7bbfeces83t7_p[];
extern const gm_spec *const gm_tpl7bbfeces83t7_s[];
extern const gm_tmpl gm_tpl7ccc6t8gfo85;
extern const uint32_t gm_tpl7ccc6t8gfo85_i[];
extern const gm_tmpl_piece gm_tpl7ccc6t8gfo85_p[];
extern const gm_spec *const gm_tpl7ccc6t8gfo85_s[];
extern const gm_tmpl gm_tpl7fidi6dd68n3;
extern const uint32_t gm_tpl7fidi6dd68n3_i[];
extern const gm_tmpl_piece gm_tpl7fidi6dd68n3_p[];
extern const gm_spec *const gm_tpl7fidi6dd68n3_s[];
extern const gm_tmpl gm_tpl7hvv6i3t3o0k;
extern const uint32_t gm_tpl7hvv6i3t3o0k_i[];
extern const gm_tmpl_piece gm_tpl7hvv6i3t3o0k_p[];
extern const gm_spec *const gm_tpl7hvv6i3t3o0k_s[];
extern const gm_tmpl gm_tpl7jau285qbbrq;
extern const uint32_t gm_tpl7jau285qbbrq_i[];
extern const gm_tmpl_piece gm_tpl7jau285qbbrq_p[];
extern const gm_spec *const gm_tpl7jau285qbbrq_s[];
extern const gm_spec *const gm_tpl7jcipkfrf2s5_s[];
extern const gm_tmpl gm_tpl7kdhh1egc9gc;
extern const uint32_t gm_tpl7kdhh1egc9gc_i[];
extern const gm_tmpl_piece gm_tpl7kdhh1egc9gc_p[];
extern const gm_spec *const gm_tpl7kdhh1egc9gc_s[];
extern const gm_spec *const gm_tpl7qfg883s3b97_s[];
extern const gm_tmpl gm_tpl7ufg84gs1lc7;
extern const uint32_t gm_tpl7ufg84gs1lc7_i[];
extern const gm_tmpl_piece gm_tpl7ufg84gs1lc7_p[];
extern const gm_spec *const gm_tpl7ufg84gs1lc7_s[];
extern const gm_spec *const gm_tpl7ut0r685hcaa_s[];
extern const gm_tmpl_piece gm_tpl80avf3gokjno_p[];
extern const gm_tmpl gm_tpl81o4qt93bb5c;
extern const uint32_t gm_tpl81o4qt93bb5c_i[];
extern const gm_tmpl_piece gm_tpl81o4qt93bb5c_p[];
extern const gm_spec *const gm_tpl81o4qt93bb5c_s[];
extern const gm_tmpl gm_tpl82nt5tav1er7;
extern const uint32_t gm_tpl82nt5tav1er7_i[];
extern const gm_tmpl_piece gm_tpl82nt5tav1er7_p[];
extern const gm_spec *const gm_tpl82nt5tav1er7_s[];
extern const gm_spec *const gm_tpl84r77qupuujj_s[];
extern const gm_spec *const gm_tpl85p2q6ermgga_s[];
extern const gm_tmpl_piece gm_tpl86cip41cbf58_p[];
extern const gm_tmpl gm_tpl86pqqgq5ch0o;
extern const uint32_t gm_tpl86pqqgq5ch0o_i[];
extern const gm_tmpl_piece gm_tpl86pqqgq5ch0o_p[];
extern const gm_spec *const gm_tpl86pqqgq5ch0o_s[];
extern const gm_tmpl gm_tpl88ij4e6nvk4u;
extern const uint32_t gm_tpl88ij4e6nvk4u_i[];
extern const gm_tmpl_piece gm_tpl88ij4e6nvk4u_p[];
extern const gm_spec *const gm_tpl88ij4e6nvk4u_s[];
extern const gm_tmpl gm_tpl896mu4np77il;
extern const uint32_t gm_tpl896mu4np77il_i[];
extern const gm_tmpl_piece gm_tpl896mu4np77il_p[];
extern const gm_spec *const gm_tpl896mu4np77il_s[];
extern const gm_tmpl gm_tpl8bar0du85qu4;
extern const uint32_t gm_tpl8bar0du85qu4_i[];
extern const gm_tmpl_piece gm_tpl8bar0du85qu4_p[];
extern const gm_spec *const gm_tpl8bar0du85qu4_s[];
extern const gm_tmpl gm_tpl8c0nr5c8mas7;
extern const uint32_t gm_tpl8c0nr5c8mas7_i[];
extern const gm_tmpl_piece gm_tpl8c0nr5c8mas7_p[];
extern const gm_spec *const gm_tpl8c0nr5c8mas7_s[];
extern const gm_tmpl gm_tpl8eucsm7tjmm0;
extern const uint32_t gm_tpl8eucsm7tjmm0_i[];
extern const gm_tmpl_piece gm_tpl8eucsm7tjmm0_p[];
extern const gm_spec *const gm_tpl8eucsm7tjmm0_s[];
extern const gm_tmpl gm_tpl8in37qe3omcj;
extern const uint32_t gm_tpl8in37qe3omcj_i[];
extern const gm_tmpl_piece gm_tpl8in37qe3omcj_p[];
extern const gm_spec *const gm_tpl8in37qe3omcj_s[];
extern const gm_spec *const gm_tpl8oih2eq1r49d_s[];
extern const gm_spec *const gm_tpl8pvdc7qbgge6_s[];
extern const gm_spec *const gm_tpl8s8bnem30e1s_s[];
extern const gm_spec *const gm_tpl90il9jd672g8_s[];
extern const gm_tmpl_piece gm_tpl91b7sjgnmine_p[];
extern const gm_spec *const gm_tpl91bl78hu4igt_s[];
extern const gm_spec *const gm_tpl94ei7rae9si2_s[];
extern const uint32_t gm_tpl97n87h3pcva1_i[];
extern const uint32_t gm_tpl9900stiqclaj_i[];
extern const uint32_t gm_tpl9bim66fl3b37_i[];
extern const gm_tmpl_piece gm_tpl9d1siq0c9pir_p[];
extern const uint32_t gm_tpl9e18q8to9md2_i[];
extern const gm_spec *const gm_tpl9e7ektlc1vje_s[];
extern const gm_tmpl_piece gm_tpl9jpnn57fadge_p[];
extern const gm_spec *const gm_tpl9ladvghiqr2c_s[];
extern const gm_spec *const gm_tpl9qc9gsejh10d_s[];
extern const gm_tmpl_piece gm_tpl9s09hqjpb581_p[];
extern const gm_spec *const gm_tpl9uslg4i3oo2s_s[];
extern const gm_tmpl_piece gm_tpl9va1ubk8bean_p[];
extern const gm_tmpl gm_tpla0ldfomuin4r;
extern const uint32_t gm_tpla0ldfomuin4r_i[];
extern const gm_tmpl_piece gm_tpla0ldfomuin4r_p[];
extern const gm_spec *const gm_tpla0ldfomuin4r_s[];
extern const gm_spec *const gm_tpla1i8rr6vfju7_s[];
extern const gm_spec *const gm_tpla843kfhqtvit_s[];
extern const uint32_t gm_tpla8nvlakostko_i[];
extern const gm_tmpl gm_tplabkhlaogn35v;
extern const uint32_t gm_tplabkhlaogn35v_i[];
extern const gm_tmpl_piece gm_tplabkhlaogn35v_p[];
extern const gm_spec *const gm_tplabkhlaogn35v_s[];
extern const gm_spec *const gm_tplablvqji1bpu7_s[];
extern const uint32_t gm_tplacb81m1n6g9e_i[];
extern const uint32_t gm_tplad75mid9f0qe_i[];
extern const gm_tmpl gm_tplagt25ql42kpb;
extern const uint32_t gm_tplagt25ql42kpb_i[];
extern const gm_tmpl_piece gm_tplagt25ql42kpb_p[];
extern const gm_spec *const gm_tplagt25ql42kpb_s[];
extern const gm_tmpl gm_tplah312uj860uu;
extern const uint32_t gm_tplah312uj860uu_i[];
extern const gm_tmpl_piece gm_tplah312uj860uu_p[];
extern const gm_spec *const gm_tplah312uj860uu_s[];
extern const gm_spec *const gm_tplak7vr9q0b05e_s[];
extern const gm_spec *const gm_tplakqm038i3loo_s[];
extern const gm_tmpl_piece gm_tplaljstchd88ft_p[];
extern const gm_tmpl gm_tplao1juqpqjfv9;
extern const uint32_t gm_tplao1juqpqjfv9_i[];
extern const gm_tmpl_piece gm_tplao1juqpqjfv9_p[];
extern const gm_spec *const gm_tplao1juqpqjfv9_s[];
extern const gm_tmpl_piece gm_tplaoj5r4tauejk_p[];
extern const gm_tmpl gm_tplaop1mt2b87qp;
extern const uint32_t gm_tplaop1mt2b87qp_i[];
extern const gm_tmpl_piece gm_tplaop1mt2b87qp_p[];
extern const gm_spec *const gm_tplaop1mt2b87qp_s[];
extern const gm_tmpl_piece gm_tplarvc5ebbsegd_p[];
extern const gm_spec *const gm_tplarvc5ebbsegd_s[];
extern const gm_spec *const gm_tplauovau02a1mp_s[];
extern const uint32_t gm_tplav8bdvvt8rem_i[];
extern const gm_tmpl_piece gm_tplav8bdvvt8rem_p[];
extern const uint32_t gm_tplb05kqqtmbu7v_i[];
extern const gm_tmpl_piece gm_tplb65vbfi8ip90_p[];
extern const uint32_t gm_tplb86aokjj8d2b_i[];
extern const gm_tmpl gm_tplbdrnrpalngql;
extern const uint32_t gm_tplbdrnrpalngql_i[];
extern const gm_tmpl_piece gm_tplbdrnrpalngql_p[];
extern const gm_spec *const gm_tplbdrnrpalngql_s[];
extern const gm_tmpl gm_tplbgmktlahcqrn;
extern const uint32_t gm_tplbgmktlahcqrn_i[];
extern const gm_tmpl_piece gm_tplbgmktlahcqrn_p[];
extern const gm_spec *const gm_tplbgmktlahcqrn_s[];
extern const gm_spec *const gm_tplbh7305mc9stu_s[];
extern const gm_tmpl_piece gm_tplbk0b4mqvvcga_p[];
extern const gm_tmpl gm_tplbk128im3qlnl;
extern const uint32_t gm_tplbk128im3qlnl_i[];
extern const gm_tmpl_piece gm_tplbk128im3qlnl_p[];
extern const gm_spec *const gm_tplbk128im3qlnl_s[];
extern const gm_tmpl_piece gm_tplbmf4neusqbo5_p[];
extern const gm_tmpl_piece gm_tplbnt69qpq91i8_p[];
extern const uint32_t gm_tplbo073da84pkc_i[];
extern const uint32_t gm_tplbog2sc0rf3ot_i[];
extern const gm_tmpl gm_tplbr0fi0201tmv;
extern const uint32_t gm_tplbr0fi0201tmv_i[];
extern const gm_tmpl_piece gm_tplbr0fi0201tmv_p[];
extern const gm_spec *const gm_tplbr0fi0201tmv_s[];
extern const gm_tmpl gm_tplc0d2186db2jt;
extern const uint32_t gm_tplc0d2186db2jt_i[];
extern const gm_tmpl_piece gm_tplc0d2186db2jt_p[];
extern const gm_spec *const gm_tplc0d2186db2jt_s[];
extern const gm_tmpl_piece gm_tplc0jhs849b438_p[];
extern const gm_tmpl gm_tplc3kt858jk6jp;
extern const uint32_t gm_tplc3kt858jk6jp_i[];
extern const gm_tmpl_piece gm_tplc3kt858jk6jp_p[];
extern const gm_spec *const gm_tplc3kt858jk6jp_s[];
extern const gm_tmpl_piece gm_tplc5cre0uqposd_p[];
extern const gm_tmpl_piece gm_tplc6hhdd7vcmvk_p[];
extern const gm_spec *const gm_tplc9nrcb798jhl_s[];
extern const gm_tmpl_piece gm_tplc9tn3pkjdpf4_p[];
extern const uint32_t gm_tplcd4gbvjrie6h_i[];
extern const uint32_t gm_tplceemmmm7iuq6_i[];
extern const uint32_t gm_tplch6j1o92ejeu_i[];
extern const uint32_t gm_tplck20jih4okbk_i[];
extern const gm_tmpl_piece gm_tplckqdtjm5kt6s_p[];
extern const gm_spec *const gm_tplcn6kjl2krl42_s[];
extern const uint32_t gm_tplcpp8u5i709mj_i[];
extern const uint32_t gm_tplcpt7hf5iscqd_i[];
extern const gm_spec *const gm_tplcq107msa8ktd_s[];
extern const gm_tmpl gm_tplcsb5vnabjejk;
extern const uint32_t gm_tplcsb5vnabjejk_i[];
extern const gm_tmpl_piece gm_tplcsb5vnabjejk_p[];
extern const gm_spec *const gm_tplcsb5vnabjejk_s[];
extern const gm_tmpl gm_tplcssa18c20t1h;
extern const uint32_t gm_tplcssa18c20t1h_i[];
extern const gm_tmpl_piece gm_tplcssa18c20t1h_p[];
extern const gm_spec *const gm_tplcssa18c20t1h_s[];
extern const gm_tmpl_piece gm_tplctspgtksm35f_p[];
extern const gm_spec *const gm_tplcttkqubjcaqf_s[];
extern const gm_tmpl_piece gm_tplcudcaj1iluqd_p[];
extern const gm_tmpl gm_tpld6misug1qmlv;
extern const uint32_t gm_tpld6misug1qmlv_i[];
extern const gm_tmpl_piece gm_tpld6misug1qmlv_p[];
extern const gm_spec *const gm_tpld6misug1qmlv_s[];
extern const gm_tmpl gm_tpld8p6jllbv5ar;
extern const uint32_t gm_tpld8p6jllbv5ar_i[];
extern const gm_tmpl_piece gm_tpld8p6jllbv5ar_p[];
extern const gm_spec *const gm_tpld8p6jllbv5ar_s[];
extern const gm_tmpl_piece gm_tpldd3nb0v6hrk4_p[];
extern const uint32_t gm_tpldftt3jdrahlt_i[];
extern const uint32_t gm_tpldhmlf1n8qcdi_i[];
extern const gm_spec *const gm_tpldhmlf1n8qcdi_s[];
extern const gm_spec *const gm_tpldiv6dh0or1km_s[];
extern const gm_spec *const gm_tpldj14c3jgvlnb_s[];
extern const gm_tmpl_piece gm_tpldofkl5m8hqug_p[];
extern const gm_spec *const gm_tpldp3bk13rlc44_s[];
extern const gm_spec *const gm_tpldpi521pvp06p_s[];
extern const uint32_t gm_tpldrlq7uo0cbrm_i[];
extern const gm_spec *const gm_tpldsg332pn89g6_s[];
extern const gm_tmpl gm_tpldtecn6n5hb86;
extern const uint32_t gm_tpldtecn6n5hb86_i[];
extern const gm_tmpl_piece gm_tpldtecn6n5hb86_p[];
extern const gm_spec *const gm_tpldtecn6n5hb86_s[];
extern const uint32_t gm_tpldtv4ooqtkvgm_i[];
extern const gm_tmpl_piece gm_tpldvbj2judb6g5_p[];
extern const gm_spec *const gm_tple0332mlih7si_s[];
extern const gm_tmpl gm_tple2rp5rj93mkj;
extern const uint32_t gm_tple2rp5rj93mkj_i[];
extern const gm_tmpl_piece gm_tple2rp5rj93mkj_p[];
extern const gm_spec *const gm_tple2rp5rj93mkj_s[];
extern const uint32_t gm_tple6e96jcr39fk_i[];
extern const uint32_t gm_tple6jpca094i2j_i[];
extern const gm_tmpl_piece gm_tple7msnncsq0hr_p[];
extern const gm_tmpl_piece gm_tpleb7ph7fjnlbm_p[];
extern const gm_spec *const gm_tplebqthjijvqt0_s[];
extern const gm_tmpl gm_tpleeuqgcr11ngn;
extern const uint32_t gm_tpleeuqgcr11ngn_i[];
extern const gm_tmpl_piece gm_tpleeuqgcr11ngn_p[];
extern const gm_spec *const gm_tpleeuqgcr11ngn_s[];
extern const gm_tmpl gm_tpleie0q8nvjqch;
extern const uint32_t gm_tpleie0q8nvjqch_i[];
extern const gm_tmpl_piece gm_tpleie0q8nvjqch_p[];
extern const gm_spec *const gm_tpleie0q8nvjqch_s[];
extern const uint32_t gm_tpleiobdo4rm4hs_i[];
extern const gm_spec *const gm_tpleiobdo4rm4hs_s[];
extern const uint32_t gm_tpleiompgmn2730_i[];
extern const gm_tmpl_piece gm_tplel5vi27dtinh_p[];
extern const gm_tmpl gm_tplemb9urr8jmq6;
extern const uint32_t gm_tplemb9urr8jmq6_i[];
extern const gm_tmpl_piece gm_tplemb9urr8jmq6_p[];
extern const gm_spec *const gm_tplemb9urr8jmq6_s[];
extern const gm_tmpl gm_tplenatqap1hjoj;
extern const uint32_t gm_tplenatqap1hjoj_i[];
extern const gm_tmpl_piece gm_tplenatqap1hjoj_p[];
extern const gm_spec *const gm_tplenatqap1hjoj_s[];
extern const uint32_t gm_tplenfl394nrin3_i[];
extern const uint32_t gm_tpleo7934k1qvrc_i[];
extern const gm_spec *const gm_tplesgpqhoblugj_s[];
extern const gm_tmpl_piece gm_tplesi2enviniss_p[];
extern const gm_spec *const gm_tplet6obcbkjbht_s[];
extern const gm_spec *const gm_tpleth0e0pd50mr_s[];
extern const gm_spec *const gm_tplett0du8rhujl_s[];
extern const gm_spec *const gm_tpleugrd3m4ci89_s[];
extern const uint32_t gm_tplf2ivserdf4ic_i[];
extern const uint32_t gm_tplf3c2iulsht2e_i[];
extern const gm_spec *const gm_tplf4oacobin5qk_s[];
extern const gm_tmpl_piece gm_tplf9q60in6m019_p[];
extern const gm_tmpl gm_tplfb67h0nat3pe;
extern const uint32_t gm_tplfb67h0nat3pe_i[];
extern const gm_tmpl_piece gm_tplfb67h0nat3pe_p[];
extern const gm_spec *const gm_tplfb67h0nat3pe_s[];
extern const gm_tmpl gm_tplfc7pk3lpk6ih;
extern const uint32_t gm_tplfc7pk3lpk6ih_i[];
extern const gm_tmpl_piece gm_tplfc7pk3lpk6ih_p[];
extern const gm_spec *const gm_tplfc7pk3lpk6ih_s[];
extern const uint32_t gm_tplfe53mjoakni4_i[];
extern const uint32_t gm_tplff85tslj1ph5_i[];
extern const gm_tmpl gm_tplfjua3t6jsoe6;
extern const uint32_t gm_tplfjua3t6jsoe6_i[];
extern const gm_tmpl_piece gm_tplfjua3t6jsoe6_p[];
extern const gm_spec *const gm_tplfjua3t6jsoe6_s[];
extern const gm_spec *const gm_tplfm1jmgsrn2ua_s[];
extern const gm_tmpl gm_tplfm527r729efa;
extern const uint32_t gm_tplfm527r729efa_i[];
extern const gm_tmpl_piece gm_tplfm527r729efa_p[];
extern const gm_spec *const gm_tplfm527r729efa_s[];
extern const uint32_t gm_tplfr9bfp6t7vb7_i[];
extern const gm_tmpl gm_tplfsj0kbueolvv;
extern const uint32_t gm_tplfsj0kbueolvv_i[];
extern const gm_tmpl_piece gm_tplfsj0kbueolvv_p[];
extern const gm_spec *const gm_tplfsj0kbueolvv_s[];
extern const gm_tmpl gm_tplfsk62pc25cdb;
extern const uint32_t gm_tplfsk62pc25cdb_i[];
extern const gm_tmpl_piece gm_tplfsk62pc25cdb_p[];
extern const gm_spec *const gm_tplfsk62pc25cdb_s[];
extern const gm_spec *const gm_tplfsmasr3tgalo_s[];
extern const uint32_t gm_tplfsrd1mgov7nd_i[];
extern const gm_spec *const gm_tplfsrd1mgov7nd_s[];
extern const gm_tmpl_piece gm_tplfsstr25ojml5_p[];
extern const gm_tmpl_piece gm_tplftchh41b473r_p[];
extern const uint32_t gm_tplfv85d3oogq60_i[];
extern const gm_tmpl_piece gm_tplfv85d3oogq60_p[];
extern const gm_spec *const gm_tplfvv1qe6os0le_s[];
extern const uint32_t gm_tplg05c24rh8peq_i[];
extern const gm_spec *const gm_tplg24lfmv0pffq_s[];
extern const gm_spec *const gm_tplg91jq41nbbkt_s[];
extern const gm_spec *const gm_tplgclcdp539fpt_s[];
extern const gm_tmpl_piece gm_tplge7tbn4tc243_p[];
extern const gm_tmpl gm_tplgeqcgpvi6n7p;
extern const uint32_t gm_tplgeqcgpvi6n7p_i[];
extern const gm_tmpl_piece gm_tplgeqcgpvi6n7p_p[];
extern const gm_spec *const gm_tplgeqcgpvi6n7p_s[];
extern const gm_spec *const gm_tplgih8dfq5hun7_s[];
extern const gm_spec *const gm_tplgm9vv1vtdqi9_s[];
extern const gm_tmpl gm_tplgniq1bprrgpo;
extern const uint32_t gm_tplgniq1bprrgpo_i[];
extern const gm_tmpl_piece gm_tplgniq1bprrgpo_p[];
extern const gm_spec *const gm_tplgniq1bprrgpo_s[];
extern const gm_tmpl gm_tplgnp9u7qeb3h6;
extern const uint32_t gm_tplgnp9u7qeb3h6_i[];
extern const gm_tmpl_piece gm_tplgnp9u7qeb3h6_p[];
extern const gm_spec *const gm_tplgnp9u7qeb3h6_s[];
extern const uint32_t gm_tplgqr018o660ue_i[];
extern const gm_tmpl_piece gm_tplgqr018o660ue_p[];
extern const uint32_t gm_tplgrl6a3b983mi_i[];
extern const gm_tmpl_piece gm_tplgrl6a3b983mi_p[];
extern const gm_spec *const gm_tplgrl6a3b983mi_s[];
extern const uint32_t gm_tplgt6vkfjdh8cd_i[];
extern const gm_spec *const gm_tplgt8u7d5aku5b_s[];
extern const gm_spec *const gm_tplgv981r1ornoo_s[];
extern const gm_spec *const gm_tplh2em7r1dmffm_s[];
extern const gm_spec *const gm_tplh7ffbsfnitkh_s[];
extern const gm_tmpl gm_tplh8soes50a6ps;
extern const uint32_t gm_tplh8soes50a6ps_i[];
extern const gm_tmpl_piece gm_tplh8soes50a6ps_p[];
extern const gm_spec *const gm_tplh8soes50a6ps_s[];
extern const gm_spec *const gm_tplh99fh88dm5hg_s[];
extern const gm_spec *const gm_tplhkjcpttbsqt0_s[];
extern const gm_tmpl_piece gm_tplhksbien67lqe_p[];
extern const gm_tmpl gm_tplhon5g1o0vuqi;
extern const uint32_t gm_tplhon5g1o0vuqi_i[];
extern const gm_tmpl_piece gm_tplhon5g1o0vuqi_p[];
extern const gm_spec *const gm_tplhon5g1o0vuqi_s[];
extern const gm_tmpl gm_tplhp4k6h527j3k;
extern const uint32_t gm_tplhp4k6h527j3k_i[];
extern const gm_tmpl_piece gm_tplhp4k6h527j3k_p[];
extern const gm_spec *const gm_tplhp4k6h527j3k_s[];
extern const gm_tmpl_piece gm_tplhphg08jcb4qr_p[];
extern const gm_spec *const gm_tplhqn73lii80gt_s[];
extern const uint32_t gm_tplhrko1gs9n6tk_i[];
extern const gm_tmpl gm_tplhrqv5p3pfbh5;
extern const uint32_t gm_tplhrqv5p3pfbh5_i[];
extern const gm_tmpl_piece gm_tplhrqv5p3pfbh5_p[];
extern const gm_spec *const gm_tplhrqv5p3pfbh5_s[];
extern const gm_tmpl_piece gm_tplhtbs9350pjmq_p[];
extern const gm_spec *const gm_tplhtbs9350pjmq_s[];
extern const gm_tmpl gm_tplhu5cefj26aau;
extern const uint32_t gm_tplhu5cefj26aau_i[];
extern const gm_tmpl_piece gm_tplhu5cefj26aau_p[];
extern const gm_spec *const gm_tplhu5cefj26aau_s[];
extern const gm_tmpl_piece gm_tpli0tmonaamd45_p[];
extern const gm_tmpl gm_tpli2qk88n6tll4;
extern const uint32_t gm_tpli2qk88n6tll4_i[];
extern const gm_tmpl_piece gm_tpli2qk88n6tll4_p[];
extern const gm_spec *const gm_tpli2qk88n6tll4_s[];
extern const uint32_t gm_tpli824iv2hf4o6_i[];
extern const gm_tmpl gm_tplidajav2hoc6k;
extern const uint32_t gm_tplidajav2hoc6k_i[];
extern const gm_tmpl_piece gm_tplidajav2hoc6k_p[];
extern const gm_spec *const gm_tplidajav2hoc6k_s[];
extern const gm_tmpl gm_tplidcjkf79g8le;
extern const uint32_t gm_tplidcjkf79g8le_i[];
extern const gm_tmpl_piece gm_tplidcjkf79g8le_p[];
extern const gm_spec *const gm_tplidcjkf79g8le_s[];
extern const gm_tmpl gm_tplidl0tsmrpak6;
extern const uint32_t gm_tplidl0tsmrpak6_i[];
extern const gm_tmpl_piece gm_tplidl0tsmrpak6_p[];
extern const gm_spec *const gm_tplidl0tsmrpak6_s[];
extern const gm_spec *const gm_tpligtpf80arr7h_s[];
extern const gm_spec *const gm_tpliiq04jggp7ha_s[];
extern const gm_tmpl_piece gm_tplijibrlknrr0j_p[];
extern const gm_tmpl gm_tplims1qainr636;
extern const uint32_t gm_tplims1qainr636_i[];
extern const gm_tmpl_piece gm_tplims1qainr636_p[];
extern const gm_spec *const gm_tplims1qainr636_s[];
extern const gm_tmpl gm_tpliq0iop4ulk1g;
extern const uint32_t gm_tpliq0iop4ulk1g_i[];
extern const gm_tmpl_piece gm_tpliq0iop4ulk1g_p[];
extern const gm_spec *const gm_tpliq0iop4ulk1g_s[];
extern const gm_spec *const gm_tpliqop9b6n8puu_s[];
extern const uint32_t gm_tpliqpvgtpo05sn_i[];
extern const gm_tmpl_piece gm_tplir6i0jod9ogg_p[];
extern const gm_tmpl_piece gm_tplj0vaqlfn7orc_p[];
extern const gm_tmpl gm_tplj16n1o03849r;
extern const uint32_t gm_tplj16n1o03849r_i[];
extern const gm_tmpl_piece gm_tplj16n1o03849r_p[];
extern const gm_spec *const gm_tplj16n1o03849r_s[];
extern const gm_tmpl gm_tplj6ss1j7sgouf;
extern const uint32_t gm_tplj6ss1j7sgouf_i[];
extern const gm_tmpl_piece gm_tplj6ss1j7sgouf_p[];
extern const gm_spec *const gm_tplj6ss1j7sgouf_s[];
extern const gm_tmpl_piece gm_tplj8iadiucj6so_p[];
extern const gm_spec *const gm_tplj8iadiucj6so_s[];
extern const gm_spec *const gm_tpljbuiab632ij7_s[];
extern const uint32_t gm_tpljcgfng3gohsk_i[];
extern const uint32_t gm_tpljcso3h5g4o29_i[];
extern const gm_tmpl_piece gm_tpljdnrgbsps94k_p[];
extern const gm_spec *const gm_tpljicvo0ni8aba_s[];
extern const gm_spec *const gm_tpljkde9cibn2er_s[];
extern const gm_tmpl_piece gm_tpljm6mn1j3nrs6_p[];
extern const gm_spec *const gm_tpljqhtbatb6393_s[];
extern const gm_tmpl gm_tpljrnhpq6u2o61;
extern const uint32_t gm_tpljrnhpq6u2o61_i[];
extern const gm_tmpl_piece gm_tpljrnhpq6u2o61_p[];
extern const gm_spec *const gm_tpljrnhpq6u2o61_s[];
extern const gm_tmpl gm_tpljt2av4h7c132;
extern const uint32_t gm_tpljt2av4h7c132_i[];
extern const gm_tmpl_piece gm_tpljt2av4h7c132_p[];
extern const gm_spec *const gm_tpljt2av4h7c132_s[];
extern const gm_tmpl gm_tpljv32on6ui3vn;
extern const uint32_t gm_tpljv32on6ui3vn_i[];
extern const gm_tmpl_piece gm_tpljv32on6ui3vn_p[];
extern const gm_spec *const gm_tpljv32on6ui3vn_s[];
extern const uint32_t gm_tplk1keglepka61_i[];
extern const gm_tmpl gm_tplk3nkr2eh6don;
extern const uint32_t gm_tplk3nkr2eh6don_i[];
extern const gm_tmpl_piece gm_tplk3nkr2eh6don_p[];
extern const gm_spec *const gm_tplk3nkr2eh6don_s[];
extern const gm_tmpl gm_tplk83cf3bpuiqb;
extern const uint32_t gm_tplk83cf3bpuiqb_i[];
extern const gm_tmpl_piece gm_tplk83cf3bpuiqb_p[];
extern const gm_spec *const gm_tplk83cf3bpuiqb_s[];
extern const gm_tmpl_piece gm_tplkaran1m5lpqm_p[];
extern const gm_spec *const gm_tplkd4irlmplk3e_s[];
extern const gm_tmpl gm_tplkfag0fic60vv;
extern const uint32_t gm_tplkfag0fic60vv_i[];
extern const gm_tmpl_piece gm_tplkfag0fic60vv_p[];
extern const gm_spec *const gm_tplkfag0fic60vv_s[];
extern const gm_spec *const gm_tplkhnuvgfhr9v5_s[];
extern const uint32_t gm_tplkik9smkp1eb6_i[];
extern const gm_spec *const gm_tplkik9smkp1eb6_s[];
extern const gm_tmpl_piece gm_tplkp06s34ois53_p[];
extern const gm_tmpl_piece gm_tplkpmnsso79v4r_p[];
extern const uint32_t gm_tplkqb8bq1vg3ka_i[];
extern const uint32_t gm_tplkr4062p8a8bi_i[];
extern const gm_tmpl_piece gm_tplkte26oe5429d_p[];
extern const uint32_t gm_tplkun0h8smcrq9_i[];
extern const gm_tmpl_piece gm_tplkun0h8smcrq9_p[];
extern const gm_tmpl_piece gm_tplkvqpieru7v5v_p[];
extern const gm_spec *const gm_tpll1ot8bjie65s_s[];
extern const gm_spec *const gm_tpll1qgtsa3fmcg_s[];
extern const gm_spec *const gm_tpll487d6t52m4g_s[];
extern const uint32_t gm_tpllaurt6qemv8q_i[];
extern const gm_tmpl gm_tpllc6r78fq9cl8;
extern const uint32_t gm_tpllc6r78fq9cl8_i[];
extern const gm_tmpl_piece gm_tpllc6r78fq9cl8_p[];
extern const gm_spec *const gm_tpllc6r78fq9cl8_s[];
extern const uint32_t gm_tpllf7nufk7lvkm_i[];
extern const gm_spec *const gm_tpllfhth9mee4q8_s[];
extern const gm_spec *const gm_tpllhakq7glhf9r_s[];
extern const uint32_t gm_tpllihoeldkkkhv_i[];
extern const uint32_t gm_tpllinpkb0ktkcf_i[];
extern const gm_tmpl_piece gm_tpllinpkb0ktkcf_p[];
extern const gm_tmpl gm_tpllni7ogbav7ln;
extern const uint32_t gm_tpllni7ogbav7ln_i[];
extern const gm_tmpl_piece gm_tpllni7ogbav7ln_p[];
extern const gm_spec *const gm_tpllni7ogbav7ln_s[];
extern const gm_tmpl_piece gm_tpllovel7a2ips1_p[];
extern const gm_spec *const gm_tpllsre3itruefn_s[];
extern const gm_tmpl gm_tplm01msh3jahhc;
extern const uint32_t gm_tplm01msh3jahhc_i[];
extern const gm_tmpl_piece gm_tplm01msh3jahhc_p[];
extern const gm_spec *const gm_tplm01msh3jahhc_s[];
extern const uint32_t gm_tplm1fuloaqnfv4_i[];
extern const gm_tmpl_piece gm_tplm3qlt5n96af0_p[];
extern const gm_spec *const gm_tplm4g02ceml4qq_s[];
extern const gm_spec *const gm_tplm511o9lpn0tb_s[];
extern const gm_tmpl gm_tplm61d8mlvmepm;
extern const uint32_t gm_tplm61d8mlvmepm_i[];
extern const gm_tmpl_piece gm_tplm61d8mlvmepm_p[];
extern const gm_spec *const gm_tplm61d8mlvmepm_s[];
extern const gm_spec *const gm_tplm9t4pej720h2_s[];
extern const uint32_t gm_tplmdrqv39apuot_i[];
extern const uint32_t gm_tplmgfdkn914lr7_i[];
extern const gm_tmpl_piece gm_tplmghq7vvcvnvi_p[];
extern const gm_tmpl gm_tplmj3d4h2pi7q3;
extern const uint32_t gm_tplmj3d4h2pi7q3_i[];
extern const gm_tmpl_piece gm_tplmj3d4h2pi7q3_p[];
extern const gm_spec *const gm_tplmj3d4h2pi7q3_s[];
extern const gm_tmpl_piece gm_tplmrpf5m9qkka0_p[];
extern const uint32_t gm_tplmsb1klg4n6ap_i[];
extern const uint32_t gm_tplmueh9mdvaqub_i[];
extern const uint32_t gm_tpln2i759e19cgt_i[];
extern const gm_tmpl_piece gm_tpln2j7s58m8uan_p[];
extern const gm_spec *const gm_tpln2j7s58m8uan_s[];
extern const gm_tmpl gm_tpln54me92nbia5;
extern const uint32_t gm_tpln54me92nbia5_i[];
extern const gm_tmpl_piece gm_tpln54me92nbia5_p[];
extern const gm_spec *const gm_tpln54me92nbia5_s[];
extern const gm_tmpl gm_tpln6vfieiab6l5;
extern const uint32_t gm_tpln6vfieiab6l5_i[];
extern const gm_tmpl_piece gm_tpln6vfieiab6l5_p[];
extern const gm_spec *const gm_tpln6vfieiab6l5_s[];
extern const gm_tmpl_piece gm_tpln8ctpo9hror7_p[];
extern const gm_tmpl gm_tpln8ual3f7nvfq;
extern const uint32_t gm_tpln8ual3f7nvfq_i[];
extern const gm_tmpl_piece gm_tpln8ual3f7nvfq_p[];
extern const gm_spec *const gm_tpln8ual3f7nvfq_s[];
extern const gm_spec *const gm_tpln92q8vfbc4aq_s[];
extern const gm_spec *const gm_tplncm14tpa4cdg_s[];
extern const uint32_t gm_tplncn0njcasr6v_i[];
extern const gm_tmpl gm_tplne0l0lciidvr;
extern const uint32_t gm_tplne0l0lciidvr_i[];
extern const gm_tmpl_piece gm_tplne0l0lciidvr_p[];
extern const gm_spec *const gm_tplne0l0lciidvr_s[];
extern const gm_tmpl_piece gm_tplneb8585d50a4_p[];
extern const gm_tmpl gm_tplng1u8s5kl5ir;
extern const uint32_t gm_tplng1u8s5kl5ir_i[];
extern const gm_tmpl_piece gm_tplng1u8s5kl5ir_p[];
extern const gm_spec *const gm_tplng1u8s5kl5ir_s[];
extern const gm_tmpl_piece gm_tplnjctn3dh4uh8_p[];
extern const uint32_t gm_tplnmm43n0jmcod_i[];
extern const gm_tmpl gm_tplnokap11rv9jr;
extern const uint32_t gm_tplnokap11rv9jr_i[];
extern const gm_tmpl_piece gm_tplnokap11rv9jr_p[];
extern const gm_spec *const gm_tplnokap11rv9jr_s[];
extern const gm_tmpl_piece gm_tplnqad0r40bfej_p[];
extern const uint32_t gm_tplnr3ridveqobn_i[];
extern const gm_spec *const gm_tplnrfprs01gfmj_s[];
extern const gm_tmpl gm_tplns4e3al0r331;
extern const uint32_t gm_tplns4e3al0r331_i[];
extern const gm_tmpl_piece gm_tplns4e3al0r331_p[];
extern const gm_spec *const gm_tplns4e3al0r331_s[];
extern const gm_tmpl_piece gm_tplntci9ovg2hdj_p[];
extern const gm_tmpl_piece gm_tplnv17naljkeai_p[];
extern const gm_spec *const gm_tplnv6l3ecgreid_s[];
extern const gm_spec *const gm_tplo2fstigc8bcf_s[];
extern const gm_spec *const gm_tplo66949vs5pfo_s[];
extern const uint32_t gm_tplo8vr0jo68llo_i[];
extern const gm_tmpl_piece gm_tplo8vr0jo68llo_p[];
extern const uint32_t gm_tploc41q7b5gurn_i[];
extern const gm_tmpl gm_tploc8iqi9f2el1;
extern const uint32_t gm_tploc8iqi9f2el1_i[];
extern const gm_tmpl_piece gm_tploc8iqi9f2el1_p[];
extern const gm_spec *const gm_tploc8iqi9f2el1_s[];
extern const gm_tmpl_piece gm_tplod1bbc3c9s5j_p[];
extern const gm_spec *const gm_tplod1bbc3c9s5j_s[];
extern const gm_tmpl_piece gm_tplodcipjau6eqr_p[];
extern const gm_spec *const gm_tplodcipjau6eqr_s[];
extern const uint32_t gm_tploergi022fu92_i[];
extern const gm_tmpl_piece gm_tplof36cm9vqs8e_p[];
extern const gm_tmpl gm_tploh2305pu3svo;
extern const uint32_t gm_tploh2305pu3svo_i[];
extern const gm_tmpl_piece gm_tploh2305pu3svo_p[];
extern const gm_spec *const gm_tploh2305pu3svo_s[];
extern const gm_spec *const gm_tploj8vgi84m11i_s[];
extern const uint32_t gm_tplok9pv33vcsg0_i[];
extern const uint32_t gm_tplokoueqaolfmt_i[];
extern const uint32_t gm_tplomrgvu31uqof_i[];
extern const gm_tmpl gm_tplorj2ck0ovl7t;
extern const uint32_t gm_tplorj2ck0ovl7t_i[];
extern const gm_tmpl_piece gm_tplorj2ck0ovl7t_p[];
extern const gm_spec *const gm_tplorj2ck0ovl7t_s[];
extern const gm_tmpl gm_tplosjvq6nju6rc;
extern const uint32_t gm_tplosjvq6nju6rc_i[];
extern const gm_tmpl_piece gm_tplosjvq6nju6rc_p[];
extern const gm_spec *const gm_tplosjvq6nju6rc_s[];
extern const gm_tmpl gm_tplotost4gd8bha;
extern const uint32_t gm_tplotost4gd8bha_i[];
extern const gm_tmpl_piece gm_tplotost4gd8bha_p[];
extern const gm_spec *const gm_tplotost4gd8bha_s[];
extern const uint32_t gm_tplp21batijmilu_i[];
extern const gm_tmpl gm_tplp3ak0q2gramc;
extern const uint32_t gm_tplp3ak0q2gramc_i[];
extern const gm_tmpl_piece gm_tplp3ak0q2gramc_p[];
extern const gm_spec *const gm_tplp3ak0q2gramc_s[];
extern const uint32_t gm_tplp6jg18c6b0t9_i[];
extern const uint32_t gm_tplp7gdl2lerimh_i[];
extern const gm_tmpl gm_tplp7srseh4nakh;
extern const uint32_t gm_tplp7srseh4nakh_i[];
extern const gm_tmpl_piece gm_tplp7srseh4nakh_p[];
extern const gm_spec *const gm_tplp7srseh4nakh_s[];
extern const gm_tmpl gm_tplpf3jtoa0oclt;
extern const uint32_t gm_tplpf3jtoa0oclt_i[];
extern const gm_tmpl_piece gm_tplpf3jtoa0oclt_p[];
extern const gm_spec *const gm_tplpf3jtoa0oclt_s[];
extern const gm_tmpl_piece gm_tplpfavv7btb1m5_p[];
extern const gm_spec *const gm_tplpfavv7btb1m5_s[];
extern const gm_tmpl gm_tplph8v0nbmofpg;
extern const uint32_t gm_tplph8v0nbmofpg_i[];
extern const gm_tmpl_piece gm_tplph8v0nbmofpg_p[];
extern const gm_spec *const gm_tplph8v0nbmofpg_s[];
extern const gm_tmpl_piece gm_tplplkqcb01ocrd_p[];
extern const gm_tmpl_piece gm_tplpnk24geo6qd8_p[];
extern const gm_tmpl gm_tplpodff9060oeo;
extern const uint32_t gm_tplpodff9060oeo_i[];
extern const gm_tmpl_piece gm_tplpodff9060oeo_p[];
extern const gm_spec *const gm_tplpodff9060oeo_s[];
extern const gm_tmpl_piece gm_tplppejvmdhpinm_p[];
extern const gm_tmpl_piece gm_tplptgaia3s19c9_p[];
extern const uint32_t gm_tplptk7v9d6qojh_i[];
extern const gm_spec *const gm_tplpuv9c7er9lrc_s[];
extern const gm_tmpl gm_tplpvh6srii84sj;
extern const uint32_t gm_tplpvh6srii84sj_i[];
extern const gm_tmpl_piece gm_tplpvh6srii84sj_p[];
extern const gm_spec *const gm_tplpvh6srii84sj_s[];
extern const gm_tmpl gm_tplq74l4dgr0l9g;
extern const uint32_t gm_tplq74l4dgr0l9g_i[];
extern const gm_tmpl_piece gm_tplq74l4dgr0l9g_p[];
extern const gm_spec *const gm_tplq74l4dgr0l9g_s[];
extern const gm_tmpl_piece gm_tplq7kai16vns6p_p[];
extern const gm_spec *const gm_tplq7vstpm0lgda_s[];
extern const gm_tmpl_piece gm_tplqbm80mnhskta_p[];
extern const gm_tmpl gm_tplqf2cda88og0i;
extern const uint32_t gm_tplqf2cda88og0i_i[];
extern const gm_tmpl_piece gm_tplqf2cda88og0i_p[];
extern const gm_spec *const gm_tplqf2cda88og0i_s[];
extern const gm_spec *const gm_tplqgt00aqumuje_s[];
extern const gm_spec *const gm_tplqh3e2aojp71u_s[];
extern const gm_spec *const gm_tplqj931pe0994k_s[];
extern const gm_tmpl_piece gm_tplqjfk6t5rn06e_p[];
extern const gm_tmpl_piece gm_tplqqp2n2j62fgo_p[];
extern const gm_tmpl gm_tplqrah664loq9e;
extern const uint32_t gm_tplqrah664loq9e_i[];
extern const gm_tmpl_piece gm_tplqrah664loq9e_p[];
extern const gm_spec *const gm_tplqrah664loq9e_s[];
extern const gm_spec *const gm_tplqrbhvccemc9k_s[];
extern const gm_tmpl gm_tplqrfpl6ht82bm;
extern const uint32_t gm_tplqrfpl6ht82bm_i[];
extern const gm_tmpl_piece gm_tplqrfpl6ht82bm_p[];
extern const gm_spec *const gm_tplqrfpl6ht82bm_s[];
extern const gm_tmpl_piece gm_tplqtueduh1r3n9_p[];
extern const gm_spec *const gm_tplqtueduh1r3n9_s[];
extern const uint32_t gm_tplr2r8ntvc497l_i[];
extern const uint32_t gm_tplr56tn8lpufgs_i[];
extern const gm_tmpl gm_tplr8v2reffjkk5;
extern const uint32_t gm_tplr8v2reffjkk5_i[];
extern const gm_tmpl_piece gm_tplr8v2reffjkk5_p[];
extern const gm_spec *const gm_tplr8v2reffjkk5_s[];
extern const gm_tmpl gm_tplrcmh11f2ocju;
extern const uint32_t gm_tplrcmh11f2ocju_i[];
extern const gm_tmpl_piece gm_tplrcmh11f2ocju_p[];
extern const gm_spec *const gm_tplrcmh11f2ocju_s[];
extern const gm_tmpl gm_tplrcqo0t095bsv;
extern const uint32_t gm_tplrcqo0t095bsv_i[];
extern const gm_tmpl_piece gm_tplrcqo0t095bsv_p[];
extern const gm_spec *const gm_tplrcqo0t095bsv_s[];
extern const gm_tmpl gm_tplrd8stfk49gik;
extern const uint32_t gm_tplrd8stfk49gik_i[];
extern const gm_tmpl_piece gm_tplrd8stfk49gik_p[];
extern const gm_spec *const gm_tplrd8stfk49gik_s[];
extern const gm_tmpl gm_tplrfd6gt4ivckl;
extern const uint32_t gm_tplrfd6gt4ivckl_i[];
extern const gm_tmpl_piece gm_tplrfd6gt4ivckl_p[];
extern const gm_spec *const gm_tplrfd6gt4ivckl_s[];
extern const gm_spec *const gm_tplrffp652tkgo2_s[];
extern const gm_spec *const gm_tplrnntb2r7ns40_s[];
extern const gm_tmpl_piece gm_tplrp4haaemeqja_p[];
extern const uint32_t gm_tplrp7ukmgscavj_i[];
extern const uint32_t gm_tplrsu0pn6pbour_i[];
extern const uint32_t gm_tplru5t7oahrjah_i[];
extern const gm_tmpl gm_tplrumqd89erlgq;
extern const uint32_t gm_tplrumqd89erlgq_i[];
extern const gm_tmpl_piece gm_tplrumqd89erlgq_p[];
extern const gm_spec *const gm_tplrumqd89erlgq_s[];
extern const gm_tmpl_piece gm_tplrveq8m992ml7_p[];
extern const uint32_t gm_tpls4bcac20qnq6_i[];
extern const gm_spec *const gm_tpls4d1lh9jd2u8_s[];
extern const gm_tmpl gm_tpls4d220l28nlk;
extern const uint32_t gm_tpls4d220l28nlk_i[];
extern const gm_tmpl_piece gm_tpls4d220l28nlk_p[];
extern const gm_spec *const gm_tpls4d220l28nlk_s[];
extern const gm_tmpl gm_tpls5b11sf5gq9o;
extern const uint32_t gm_tpls5b11sf5gq9o_i[];
extern const gm_tmpl_piece gm_tpls5b11sf5gq9o_p[];
extern const gm_spec *const gm_tpls5b11sf5gq9o_s[];
extern const gm_spec *const gm_tpls7559askt562_s[];
extern const gm_tmpl_piece gm_tpls7s61lfbg9l6_p[];
extern const gm_tmpl gm_tplsbqgr9k4itq0;
extern const uint32_t gm_tplsbqgr9k4itq0_i[];
extern const gm_tmpl_piece gm_tplsbqgr9k4itq0_p[];
extern const gm_spec *const gm_tplsbqgr9k4itq0_s[];
extern const gm_tmpl gm_tplsdvt6aocmtuo;
extern const uint32_t gm_tplsdvt6aocmtuo_i[];
extern const gm_tmpl_piece gm_tplsdvt6aocmtuo_p[];
extern const gm_spec *const gm_tplsdvt6aocmtuo_s[];
extern const gm_tmpl gm_tplsg1jhb9vp948;
extern const uint32_t gm_tplsg1jhb9vp948_i[];
extern const gm_tmpl_piece gm_tplsg1jhb9vp948_p[];
extern const gm_spec *const gm_tplsg1jhb9vp948_s[];
extern const uint32_t gm_tplsgoark2bt8qs_i[];
extern const gm_tmpl gm_tplshqe0v39oc52;
extern const uint32_t gm_tplshqe0v39oc52_i[];
extern const gm_tmpl_piece gm_tplshqe0v39oc52_p[];
extern const gm_spec *const gm_tplshqe0v39oc52_s[];
extern const gm_tmpl gm_tplsiiifs0eedvi;
extern const uint32_t gm_tplsiiifs0eedvi_i[];
extern const gm_tmpl_piece gm_tplsiiifs0eedvi_p[];
extern const gm_spec *const gm_tplsiiifs0eedvi_s[];
extern const uint32_t gm_tplsleqso6g0tjq_i[];
extern const gm_tmpl gm_tplsnmu9a7htqov;
extern const uint32_t gm_tplsnmu9a7htqov_i[];
extern const gm_tmpl_piece gm_tplsnmu9a7htqov_p[];
extern const gm_spec *const gm_tplsnmu9a7htqov_s[];
extern const gm_tmpl gm_tplso3hs27fd4l4;
extern const uint32_t gm_tplso3hs27fd4l4_i[];
extern const gm_tmpl_piece gm_tplso3hs27fd4l4_p[];
extern const gm_spec *const gm_tplso3hs27fd4l4_s[];
extern const uint32_t gm_tplso413blsqnmm_i[];
extern const gm_tmpl_piece gm_tplsogg2sp0m9p9_p[];
extern const gm_tmpl_piece gm_tplspgpn4qu6rd4_p[];
extern const gm_tmpl_piece gm_tplss5b4q9est2j_p[];
extern const gm_tmpl_piece gm_tplt1lu36t604pk_p[];
extern const gm_tmpl_piece gm_tplt1qet9kkgdjv_p[];
extern const gm_tmpl_piece gm_tplt320ru9bfpdd_p[];
extern const gm_spec *const gm_tplt392n8hqfhn9_s[];
extern const gm_spec *const gm_tplt3d4sltsd44m_s[];
extern const gm_spec *const gm_tplt8hcvvk31bg7_s[];
extern const gm_spec *const gm_tpltb9h1t5060dp_s[];
extern const uint32_t gm_tpltev7cklsieaq_i[];
extern const gm_tmpl_piece gm_tplthb0oue219bq_p[];
extern const gm_spec *const gm_tplthg442mtbm34_s[];
extern const gm_tmpl_piece gm_tpltktipp7m43tk_p[];
extern const gm_spec *const gm_tpltktipp7m43tk_s[];
extern const uint32_t gm_tpltl0rfkesf8ms_i[];
extern const gm_tmpl_piece gm_tpltm9r5n97je13_p[];
extern const gm_tmpl gm_tplto3kksb9sot8;
extern const uint32_t gm_tplto3kksb9sot8_i[];
extern const gm_tmpl_piece gm_tplto3kksb9sot8_p[];
extern const gm_spec *const gm_tplto3kksb9sot8_s[];
extern const gm_tmpl_piece gm_tpltue438lnncbq_p[];
extern const gm_tmpl gm_tpltvrl7dp7h9m1;
extern const uint32_t gm_tpltvrl7dp7h9m1_i[];
extern const gm_tmpl_piece gm_tpltvrl7dp7h9m1_p[];
extern const gm_spec *const gm_tpltvrl7dp7h9m1_s[];
extern const gm_spec *const gm_tplu03n8r1ga123_s[];
extern const gm_tmpl gm_tplu0n2ra1s30o8;
extern const uint32_t gm_tplu0n2ra1s30o8_i[];
extern const gm_tmpl_piece gm_tplu0n2ra1s30o8_p[];
extern const gm_spec *const gm_tplu0n2ra1s30o8_s[];
extern const uint32_t gm_tplu3lqf0bugia3_i[];
extern const gm_tmpl_piece gm_tplu3lqf0bugia3_p[];
extern const uint32_t gm_tplu7gq2cm8aanh_i[];
extern const gm_tmpl_piece gm_tplubod389iot6h_p[];
extern const gm_tmpl gm_tpluc8r0n3peqad;
extern const uint32_t gm_tpluc8r0n3peqad_i[];
extern const gm_tmpl_piece gm_tpluc8r0n3peqad_p[];
extern const gm_spec *const gm_tpluc8r0n3peqad_s[];
extern const gm_tmpl_piece gm_tpluc9sbr66n218_p[];
extern const gm_tmpl gm_tpludgprff7jihr;
extern const uint32_t gm_tpludgprff7jihr_i[];
extern const gm_tmpl_piece gm_tpludgprff7jihr_p[];
extern const gm_spec *const gm_tpludgprff7jihr_s[];
extern const gm_tmpl_piece gm_tpludqpd0ngjfu6_p[];
extern const gm_tmpl_piece gm_tpluduaa40ad285_p[];
extern const uint32_t gm_tplue2kdcikgcof_i[];
extern const gm_spec *const gm_tplui184heavke2_s[];
extern const gm_spec *const gm_tplun02iesa1r5k_s[];
extern const gm_tmpl_piece gm_tplup0bf5d2eopf_p[];
extern const gm_tmpl gm_tplut4ib9ov72oe;
extern const uint32_t gm_tplut4ib9ov72oe_i[];
extern const gm_tmpl_piece gm_tplut4ib9ov72oe_p[];
extern const gm_spec *const gm_tplut4ib9ov72oe_s[];
extern const gm_spec *const gm_tplutkid6t0497p_s[];
extern const uint32_t gm_tplutqqv99j7af9_i[];
extern const gm_tmpl_piece gm_tplutqqv99j7af9_p[];
extern const uint32_t gm_tpluuj281d42vhc_i[];
extern const gm_spec *const gm_tpluuj281d42vhc_s[];
extern const gm_tmpl_piece gm_tplv1i7e9gejv6a_p[];
extern const uint32_t gm_tplv1shkj7l87mc_i[];
extern const uint32_t gm_tplv23k7silrvnp_i[];
extern const uint32_t gm_tplv3jh8gpmh6o5_i[];
extern const gm_spec *const gm_tplv8tr74mkc11s_s[];
extern const gm_tmpl gm_tplvdf3kbq8rjbi;
extern const uint32_t gm_tplvdf3kbq8rjbi_i[];
extern const gm_tmpl_piece gm_tplvdf3kbq8rjbi_p[];
extern const gm_spec *const gm_tplvdf3kbq8rjbi_s[];
extern const gm_tmpl gm_tplver5rcnpckae;
extern const uint32_t gm_tplver5rcnpckae_i[];
extern const gm_tmpl_piece gm_tplver5rcnpckae_p[];
extern const gm_spec *const gm_tplver5rcnpckae_s[];
extern const gm_tmpl_piece gm_tplvflfleui9qjm_p[];
extern const uint32_t gm_tplvftnuchaenfj_i[];
extern const gm_tmpl gm_tplvh6h6ohtn4gb;
extern const uint32_t gm_tplvh6h6ohtn4gb_i[];
extern const gm_tmpl_piece gm_tplvh6h6ohtn4gb_p[];
extern const gm_spec *const gm_tplvh6h6ohtn4gb_s[];
extern const gm_spec *const gm_tplvhp4k8a2f5k6_s[];
extern const gm_tmpl_piece gm_tplviqo6u6r0sr3_p[];
extern const gm_spec *const gm_tplvle6f1rmlmjh_s[];
extern const gm_spec *const gm_tplvlqrdo11rh5u_s[];
extern const gm_tmpl gm_tplvq03d5skib28;
extern const uint32_t gm_tplvq03d5skib28_i[];
extern const gm_tmpl_piece gm_tplvq03d5skib28_p[];
extern const gm_spec *const gm_tplvq03d5skib28_s[];
extern const gm_tmpl gm_tplvqa9kv7qt4oc;
extern const uint32_t gm_tplvqa9kv7qt4oc_i[];
extern const gm_tmpl_piece gm_tplvqa9kv7qt4oc_p[];
extern const gm_spec *const gm_tplvqa9kv7qt4oc_s[];
extern const gm_spec *const gm_tplvqpq1chrhvno_s[];
extern const gm_spec *const gm_tplvrmulr6rg858_s[];
extern const uint32_t gm_tplvtbp1lqj0h61_i[];
extern const gm_tmpl_piece gm_tplvuahs93lrft8_p[];
extern const gm_tmpl gm_tplvvic2bq8a97l;
extern const uint32_t gm_tplvvic2bq8a97l_i[];
extern const gm_tmpl_piece gm_tplvvic2bq8a97l_p[];
extern const gm_spec *const gm_tplvvic2bq8a97l_s[];
extern const gm_type gm_ty467d5cm1d5;
extern const gm_type gm_tybqb4gb1d92;
extern const gm_variant gm_tybqb4gb1d92_v[];
extern const gm_variant gm_tycmo75g2ssd_v[];
extern const gm_type gm_tylv5i3f25jk;
extern const gm_variant gm_tylv5i3f25jk_v[];
extern const gm_variant gm_tytje7cegoml_v[];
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_48j23nk(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_48j23nk F;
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
            void * t5 = (void *)((uint8_t *)&((struct gm_fr_for_body_rb4acgi *)((&F.h)->up))->l2);
            gm_b16_8 t6 = gm_l1;
            gm_b0_1 t7 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_srcbq9k9kvdokbf, 136, 9);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_for_body_qe1ttcc(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0) {
    struct gm_fr_for_body_qe1ttcc F;
    gm_b16_8 gm_l0; /* <item> */
    gm_b16_8 gm_l1; /* line */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 1 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            gm_b16_8 t4 = gm_l0;
            gm_l1 = t4;
            gm_b16_8 t5 = gm_l1;
            if (gm_pf1m4b8q4e78(cx, gm_som0q53jqvjh3, 4, gm_src4mnsbede6fos, 57, 36)) {
                goto gm_lad;
            }
            if ((GM_LD(uintptr_t, ((uint8_t *)&t5) + 8) != 0 && gm_pf1m4b8q4e78(cx, GM_LD(void *, ((uint8_t *)&t5)), GM_LD(uintptr_t, ((uint8_t *)&t5) + 8), gm_src4mnsbede6fos, 57, 36))) {
                goto gm_lad;
            }
            if (gm_pf1m4b8q4e78(cx, gm_so514oj5nbhcu, 1, gm_src4mnsbede6fos, 57, 36)) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        gm_trap("no match arm matched the scrutinee", gm_src4mnsbede6fos, 57, 5);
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
const char gm_src0dtioet3p4f6[] = "compiler/parse/expr.gm";
const char gm_src4hj0beu8p6ao[] = "compiler/lsp/supervisor.gm";
const char gm_src4rbevsr9gjng[] = "compiler/driver/rtcache.gm";
const char gm_src5eu5l4a7gv6s[] = "compiler/check/program.gm";
const char gm_src8rnfmstvlnko[] = "lib/std/toml/toml.gm";
const char gm_src9pvgnpibl2nm[] = "compiler/interp/num.gm";
const char gm_srca7ftmqbpnt8o[] = "compiler/cgen/lirc_split.gm";
const char gm_srcb4m5qm2daehm[] = "compiler/check/soa.gm";
const char gm_srcbcu248l2blsh[] = "compiler/lint/style.gm";
const char gm_srchimkvmtd6oqn[] = "compiler/check/dead_contract.gm";
const char gm_srcjgd75f56q528[] = "compiler/driver/run_cache.gm";
const char gm_srck5orfpjti60c[] = "compiler/types/vectors.gm";
const char gm_srcl8pn2pjtmj6k[] = "compiler/interp/builtins.gm";
const char gm_srclbrqcr0vjbu7[] = "compiler/check/sys_intrinsics.gm";
const char gm_srcm8m4ndqum1bp[] = "compiler/check/bindings.gm";
const char gm_srcmhupam4se3h5[] = "compiler/sema/fnsig.gm";
const char gm_srcmkeks49vtheo[] = "compiler/interp/vm_lir_ctrl.gm";
const char gm_srcomg9rbqk7eqo[] = "lib/std/fmt/float.gm";
const char gm_srcvmmksi0829pa[] = "compiler/syntax/lexer.gm";
const gm_c50isunhcrj_t gm_c50isunhcrj[1] __attribute__((aligned(8))) = {{(const void *)(gm_ct04sva93t7), {12,5,0,0,0,0,0,0}}};
const gm_cshlke6jbah_t gm_cshlke6jbah[1] __attribute__((aligned(8))) = {{(const void *)(gm_c4klkijsvbf), {14,0,0,0,0,0,0,0}, (const void *)(gm_c6u6b1dv33o), {12,0,0,0,0,0,0,0}, (const void *)(gm_clkn9vqngrr), {16,0,0,0,0,0,0,0}, (const void *)(gm_cmrti6eh0u5), {16,0,0,0,0,0,0,0}, (const void *)(gm_c1n7uha54hc), {15,0,0,0,0,0,0,0}, (const void *)(gm_csacb0favdl), {17,0,0,0,0,0,0,0}, (const void *)(gm_cmnf52b6n7l), {7,0,0,0,0,0,0,0}, (const void *)(gm_clkpm5lhdjd), {19,0,0,0,0,0,0,0}, (const void *)(gm_cojo3g8e2fa), {18,0,0,0,0,0,0,0}, (const void *)(gm_cc48u338rcm), {19,0,0,0,0,0,0,0}, (const void *)(gm_c0nit9nrasm), {16,0,0,0,0,0,0,0}, (const void *)(gm_cjboioh02l2), {24,0,0,0,0,0,0,0}, (const void *)(gm_c56gqg6j1pb), {24,0,0,0,0,0,0,0}, (const void *)(gm_cfaq6d74n0p), {23,0,0,0,0,0,0,0}, (const void *)(gm_cq70hipc2mp), {23,0,0,0,0,0,0,0}, (const void *)(gm_cfr407gohdm), {7,0,0,0,0,0,0,0}, (const void *)(gm_cvrn9unibsv), {11,0,0,0,0,0,0,0}, (const void *)(gm_c0dhrvorrg6), {12,0,0,0,0,0,0,0}, (const void *)(gm_ch3qbgr9crf), {12,0,0,0,0,0,0,0}, (const void *)(gm_cau2q1qvve5), {12,0,0,0,0,0,0,0}, (const void *)(gm_caf5tt0sfuh), {12,0,0,0,0,0,0,0}, (const void *)(gm_c18ua4bd81f), {8,0,0,0,0,0,0,0}, (const void *)(gm_cvbogvgqjtt), {12,0,0,0,0,0,0,0}, (const void *)(gm_c586sbkj9sh), {12,0,0,0,0,0,0,0}, (const void *)(gm_cledilao9h4), {5,0,0,0,0,0,0,0}, (const void *)(gm_c2eeq5utks9), {9,0,0,0,0,0,0,0}, (const void *)(gm_cm1j3v8qjf2), {6,0,0,0,0,0,0,0}, (const void *)(gm_c753tdsfpf2), {13,0,0,0,0,0,0,0}, (const void *)(gm_cviivl15g4h), {11,0,0,0,0,0,0,0}, (const void *)(gm_cvhr1nn6b2v), {11,0,0,0,0,0,0,0}, (const void *)(gm_coppuptt326), {9,0,0,0,0,0,0,0}, (const void *)(gm_cnp4kcnabp7), {14,0,0,0,0,0,0,0}, (const void *)(gm_cab9fndqmv9), {6,0,0,0,0,0,0,0}, (const void *)(gm_cq6g4f6ofka), {9,0,0,0,0,0,0,0}, (const void *)(gm_c6athmirksr), {12,0,0,0,0,0,0,0}, (const void *)(gm_c077e007ff9), {15,0,0,0,0,0,0,0}, (const void *)(gm_c333m1vappc), {12,0,0,0,0,0,0,0}, (const void *)(gm_cm08a3eh32a), {14,0,0,0,0,0,0,0}, (const void *)(gm_c8jhahgfu3u), {13,0,0,0,0,0,0,0}, (const void *)(gm_ccvuovumtol), {10,0,0,0,0,0,0,0}, (const void *)(gm_c2q4d0575bc), {13,0,0,0,0,0,0,0}, (const void *)(gm_crkp6mb80ed), {7,0,0,0,0,0,0,0}, (const void *)(gm_c6dopbv8dp1), {10,0,0,0,0,0,0,0}, (const void *)(gm_cnjpds37f8q), {12,0,0,0,0,0,0,0}, (const void *)(gm_ci2tuo30iht), {15,0,0,0,0,0,0,0}, (const void *)(gm_cn8i8b20o00), {13,0,0,0,0,0,0,0}, (const void *)(gm_con3o6i9e6k), {13,0,0,0,0,0,0,0}, (const void *)(gm_c9t8kuaf8rf), {10,0,0,0,0,0,0,0}, (const void *)(gm_cgc926jaogs), {13,0,0,0,0,0,0,0}, (const void *)(gm_c9ilskaaum8), {12,0,0,0,0,0,0,0}, (const void *)(gm_cbpqt7ff867), {7,0,0,0,0,0,0,0}, (const void *)(gm_c67i56g0ug6), {13,0,0,0,0,0,0,0}, (const void *)(gm_c73fls0kbpg), {14,0,0,0,0,0,0,0}, (const void *)(gm_c4a0583ic00), {11,0,0,0,0,0,0,0}, (const void *)(gm_cqegpsr1dl5), {12,0,0,0,0,0,0,0}, (const void *)(gm_cjhthcpnmka), {8,0,0,0,0,0,0,0}, (const void *)(gm_c3kfaoulskd), {8,0,0,0,0,0,0,0}, (const void *)(gm_c2acv6h2k7p), {6,0,0,0,0,0,0,0}, (const void *)(gm_c5aeeauv3ea), {10,0,0,0,0,0,0,0}, (const void *)(gm_c96gmdlj3ku), {7,0,0,0,0,0,0,0}, (const void *)(gm_ca7s8k9vmmq), {10,0,0,0,0,0,0,0}, (const void *)(gm_cl51bdac56n), {11,0,0,0,0,0,0,0}, (const void *)(gm_c291ui8degq), {10,0,0,0,0,0,0,0}, (const void *)(gm_ci4e7j6n0i7), {12,0,0,0,0,0,0,0}, (const void *)(gm_csd4b727ufq), {16,0,0,0,0,0,0,0}, (const void *)(gm_c7or9k4326h), {15,0,0,0,0,0,0,0}, (const void *)(gm_cmuv872e3ai), {11,0,0,0,0,0,0,0}, (const void *)(gm_cqrs0mhtfvp), {15,0,0,0,0,0,0,0}, (const void *)(gm_co4ic684dgr), {8,0,0,0,0,0,0,0}, (const void *)(gm_cng71vnqdrr), {11,0,0,0,0,0,0,0}, (const void *)(gm_c1bu2n50mn3), {15,0,0,0,0,0,0,0}, (const void *)(gm_cb3bc0fe4aq), {13,0,0,0,0,0,0,0}, (const void *)(gm_ciob43b966s), {14,0,0,0,0,0,0,0}, (const void *)(gm_crdf7htm1fu), {14,0,0,0,0,0,0,0}, (const void *)(gm_ctm5tttralb), {15,0,0,0,0,0,0,0}, (const void *)(gm_cbvl21ag1ma), {13,0,0,0,0,0,0,0}, (const void *)(gm_c9v3adfacqa), {12,0,0,0,0,0,0,0}, (const void *)(gm_cg6727raji4), {18,0,0,0,0,0,0,0}, (const void *)(gm_cip4fimiu8f), {13,0,0,0,0,0,0,0}, (const void *)(gm_cqm6b26c54g), {18,0,0,0,0,0,0,0}, (const void *)(gm_cdmbq43qcad), {15,0,0,0,0,0,0,0}, (const void *)(gm_cm1p31vt865), {13,0,0,0,0,0,0,0}, (const void *)(gm_c0hds7m296r), {18,0,0,0,0,0,0,0}, (const void *)(gm_c8dbmjlq5v8), {14,0,0,0,0,0,0,0}, (const void *)(gm_c5lg4v8tl6q), {15,0,0,0,0,0,0,0}, (const void *)(gm_cabgl7k4tfc), {8,0,0,0,0,0,0,0}, (const void *)(gm_ctpk8nmfmk1), {14,0,0,0,0,0,0,0}, (const void *)(gm_cf23t8abs4p), {7,0,0,0,0,0,0,0}, (const void *)(gm_c3c06k2l3ci), {13,0,0,0,0,0,0,0}, (const void *)(gm_caumhf07pte), {15,0,0,0,0,0,0,0}, (const void *)(gm_crbcjdii0il), {14,0,0,0,0,0,0,0}, (const void *)(gm_cpam833uen5), {8,0,0,0,0,0,0,0}, (const void *)(gm_c6facks9eg2), {9,0,0,0,0,0,0,0}, (const void *)(gm_ch2k3r4aekb), {13,0,0,0,0,0,0,0}, (const void *)(gm_cfskitdf86l), {12,0,0,0,0,0,0,0}, (const void *)(gm_c58l277pps8), {17,0,0,0,0,0,0,0}, (const void *)(gm_c8ml39ve5r4), {10,0,0,0,0,0,0,0}, (const void *)(gm_cimqnecgjan), {10,0,0,0,0,0,0,0}, (const void *)(gm_ckbgq4gi44g), {10,0,0,0,0,0,0,0}, (const void *)(gm_csnpgfpocb5), {9,0,0,0,0,0,0,0}, (const void *)(gm_cnegp5ggnmp), {14,0,0,0,0,0,0,0}, (const void *)(gm_co5f1mvnmma), {14,0,0,0,0,0,0,0}, (const void *)(gm_cpfkttlflph), {8,0,0,0,0,0,0,0}, (const void *)(gm_cnghb5p4run), {17,0,0,0,0,0,0,0}, (const void *)(gm_c0udbppofak), {17,0,0,0,0,0,0,0}, (const void *)(gm_c2nm8vl5t0r), {13,0,0,0,0,0,0,0}, (const void *)(gm_cbl92g1c07k), {15,0,0,0,0,0,0,0}, (const void *)(gm_c916ml9u6s6), {11,0,0,0,0,0,0,0}, (const void *)(gm_cc91u05dfgs), {15,0,0,0,0,0,0,0}, (const void *)(gm_cvoqsr8bhnl), {9,0,0,0,0,0,0,0}, (const void *)(gm_cek5qajm9vo), {11,0,0,0,0,0,0,0}, (const void *)(gm_ckjekv9bp4m), {14,0,0,0,0,0,0,0}, (const void *)(gm_cl3r09p4fn1), {16,0,0,0,0,0,0,0}, (const void *)(gm_cclvsncn4e5), {10,0,0,0,0,0,0,0}, (const void *)(gm_c1t3im14vln), {14,0,0,0,0,0,0,0}, (const void *)(gm_c0k1sb13c3j), {10,0,0,0,0,0,0,0}, (const void *)(gm_c0h8b9qbff5), {15,0,0,0,0,0,0,0}, (const void *)(gm_ch82pdplknk), {12,0,0,0,0,0,0,0}, (const void *)(gm_cb9u2ckhggg), {16,0,0,0,0,0,0,0}, (const void *)(gm_cf30iff8p5v), {12,0,0,0,0,0,0,0}, (const void *)(gm_cal94as1gir), {10,0,0,0,0,0,0,0}, (const void *)(gm_cqrm1u7at0s), {14,0,0,0,0,0,0,0}, (const void *)(gm_cpmmuhf69n6), {18,0,0,0,0,0,0,0}, (const void *)(gm_c319i0e3eqo), {10,0,0,0,0,0,0,0}, (const void *)(gm_cedq0pnflvq), {13,0,0,0,0,0,0,0}, (const void *)(gm_ceqiab03l59), {10,0,0,0,0,0,0,0}, (const void *)(gm_cro5iein22p), {14,0,0,0,0,0,0,0}, (const void *)(gm_ci35univbia), {11,0,0,0,0,0,0,0}, (const void *)(gm_c7pp13f04ul), {13,0,0,0,0,0,0,0}, (const void *)(gm_calj4fiackm), {13,0,0,0,0,0,0,0}, (const void *)(gm_c49nrpcj8tm), {9,0,0,0,0,0,0,0}, (const void *)(gm_confnus2i3r), {10,0,0,0,0,0,0,0}, (const void *)(gm_cavckuu4uap), {11,0,0,0,0,0,0,0}, (const void *)(gm_cl8fkvke7v0), {12,0,0,0,0,0,0,0}, (const void *)(gm_cql7k2m2e5l), {10,0,0,0,0,0,0,0}, (const void *)(gm_c3qjl6s7096), {9,0,0,0,0,0,0,0}, (const void *)(gm_cff9jmdn85r), {10,0,0,0,0,0,0,0}, (const void *)(gm_cuv1stcqlin), {9,0,0,0,0,0,0,0}, (const void *)(gm_crfj6s225bt), {8,0,0,0,0,0,0,0}, (const void *)(gm_cbeboq8k30e), {13,0,0,0,0,0,0,0}, (const void *)(gm_ck75htfib53), {12,0,0,0,0,0,0,0}, (const void *)(gm_c7dp09pcfpl), {15,0,0,0,0,0,0,0}, (const void *)(gm_c5kd4f3her5), {13,0,0,0,0,0,0,0}, (const void *)(gm_cu89mt14e65), {7,0,0,0,0,0,0,0}, (const void *)(gm_c1b7eidsdsi), {6,0,0,0,0,0,0,0}, (const void *)(gm_cavdg17bna3), {10,0,0,0,0,0,0,0}, (const void *)(gm_cv4dmn0bqjb), {11,0,0,0,0,0,0,0}, (const void *)(gm_cci9p0fn79e), {11,0,0,0,0,0,0,0}, (const void *)(gm_cagk6qrj4jm), {8,0,0,0,0,0,0,0}, (const void *)(gm_cv5ugv9dqqh), {7,0,0,0,0,0,0,0}, (const void *)(gm_c35vam8na8c), {8,0,0,0,0,0,0,0}, (const void *)(gm_c4if1fegf2m), {17,0,0,0,0,0,0,0}, (const void *)(gm_c5tsuagapqg), {11,0,0,0,0,0,0,0}, (const void *)(gm_c5iqs21r3fr), {12,0,0,0,0,0,0,0}, (const void *)(gm_cl364uvp5om), {12,0,0,0,0,0,0,0}, (const void *)(gm_c8iceo5dho4), {14,0,0,0,0,0,0,0}, (const void *)(gm_c7qbdfredom), {12,0,0,0,0,0,0,0}, (const void *)(gm_c33lusgqq6b), {8,0,0,0,0,0,0,0}, (const void *)(gm_ct0uel4n11a), {12,0,0,0,0,0,0,0}, (const void *)(gm_c5d1ii0g03l), {8,0,0,0,0,0,0,0}, (const void *)(gm_c6jjk6eb3t3), {13,0,0,0,0,0,0,0}, (const void *)(gm_cge9jq9epp9), {12,0,0,0,0,0,0,0}, (const void *)(gm_c2dlipulhub), {14,0,0,0,0,0,0,0}, (const void *)(gm_c0s8mrelpd1), {12,0,0,0,0,0,0,0}, (const void *)(gm_cof2sm8ksfq), {11,0,0,0,0,0,0,0}, (const void *)(gm_coah6iedotb), {13,0,0,0,0,0,0,0}, (const void *)(gm_cnfj9as7s24), {17,0,0,0,0,0,0,0}, (const void *)(gm_cho5v0f42jo), {11,0,0,0,0,0,0,0}, (const void *)(gm_coqnkq1dkte), {11,0,0,0,0,0,0,0}, (const void *)(gm_cusaqvvqdtl), {11,0,0,0,0,0,0,0}, (const void *)(gm_c4697ikirfc), {19,0,0,0,0,0,0,0}, (const void *)(gm_c5kga27gaq7), {15,0,0,0,0,0,0,0}, (const void *)(gm_cj1i109mdmq), {13,0,0,0,0,0,0,0}, (const void *)(gm_c6gdkqud376), {7,0,0,0,0,0,0,0}, (const void *)(gm_cnaq4n07o3v), {15,0,0,0,0,0,0,0}, (const void *)(gm_ck4i64apghd), {6,0,0,0,0,0,0,0}, (const void *)(gm_c8tb9qe6ovn), {12,0,0,0,0,0,0,0}, (const void *)(gm_cros7ckdm2r), {19,0,0,0,0,0,0,0}, (const void *)(gm_cpsim20ats3), {19,0,0,0,0,0,0,0}, (const void *)(gm_c3sn1t8p203), {14,0,0,0,0,0,0,0}, (const void *)(gm_c06gnpbn3ko), {7,0,0,0,0,0,0,0}, (const void *)(gm_c2tgildlaej), {12,0,0,0,0,0,0,0}, (const void *)(gm_c0a1q0esc3j), {7,0,0,0,0,0,0,0}, (const void *)(gm_crq07uhajop), {15,0,0,0,0,0,0,0}, (const void *)(gm_coup2j4bprq), {11,0,0,0,0,0,0,0}, (const void *)(gm_cjg8nk4r49q), {13,0,0,0,0,0,0,0}, (const void *)(gm_c9tgqru7geu), {9,0,0,0,0,0,0,0}, (const void *)(gm_cem4ikuk7hh), {14,0,0,0,0,0,0,0}, (const void *)(gm_cf7jqql4a1q), {7,0,0,0,0,0,0,0}, (const void *)(gm_cohnq6cav2f), {16,0,0,0,0,0,0,0}, (const void *)(gm_c6hc2vh27jk), {11,0,0,0,0,0,0,0}, (const void *)(gm_cmlmg81ufk6), {12,0,0,0,0,0,0,0}, (const void *)(gm_cura34ppir6), {14,0,0,0,0,0,0,0}, (const void *)(gm_cdtddk1cj74), {11,0,0,0,0,0,0,0}, (const void *)(gm_c60mtctk570), {12,0,0,0,0,0,0,0}, (const void *)(gm_cq15sdrcboc), {16,0,0,0,0,0,0,0}, (const void *)(gm_c05kra925r3), {16,0,0,0,0,0,0,0}, (const void *)(gm_c21ve8bua29), {12,0,0,0,0,0,0,0}, (const void *)(gm_cmj44a33amu), {16,0,0,0,0,0,0,0}, (const void *)(gm_c2cv2h8l1da), {13,0,0,0,0,0,0,0}, (const void *)(gm_csnl98vr1s0), {16,0,0,0,0,0,0,0}, (const void *)(gm_co73mg0v81o), {8,0,0,0,0,0,0,0}, (const void *)(gm_cfg8a059ui7), {14,0,0,0,0,0,0,0}, (const void *)(gm_cp7r26cvaso), {12,0,0,0,0,0,0,0}, (const void *)(gm_cpjghchp45u), {10,0,0,0,0,0,0,0}, (const void *)(gm_cgmt2mbv7qa), {10,0,0,0,0,0,0,0}, (const void *)(gm_cm0tqlqpkta), {9,0,0,0,0,0,0,0}, (const void *)(gm_ce2nc3fsnck), {6,0,0,0,0,0,0,0}, (const void *)(gm_coutfvh0190), {15,0,0,0,0,0,0,0}, (const void *)(gm_cklhup2lopm), {13,0,0,0,0,0,0,0}, (const void *)(gm_c4lk70gj5cj), {10,0,0,0,0,0,0,0}, (const void *)(gm_cnpue80ibcf), {10,0,0,0,0,0,0,0}, (const void *)(gm_cla0c3sl9rh), {14,0,0,0,0,0,0,0}, (const void *)(gm_cq6ani5d561), {17,0,0,0,0,0,0,0}, (const void *)(gm_cb9pmh8690s), {10,0,0,0,0,0,0,0}, (const void *)(gm_ck9guh3vehm), {13,0,0,0,0,0,0,0}, (const void *)(gm_cnp03lg5536), {9,0,0,0,0,0,0,0}, (const void *)(gm_c8c5uve6dfs), {12,0,0,0,0,0,0,0}, (const void *)(gm_c8ajvq6kuso), {13,0,0,0,0,0,0,0}, (const void *)(gm_cuve2qe701f), {20,0,0,0,0,0,0,0}, (const void *)(gm_c5g5vfqgq0c), {11,0,0,0,0,0,0,0}, (const void *)(gm_cqrj22lgvoj), {18,0,0,0,0,0,0,0}, (const void *)(gm_cg013sgvpgj), {21,0,0,0,0,0,0,0}, (const void *)(gm_csd69sf3kmd), {18,0,0,0,0,0,0,0}, (const void *)(gm_c64oc87tlm3), {17,0,0,0,0,0,0,0}, (const void *)(gm_csgfiq8e8t7), {17,0,0,0,0,0,0,0}, (const void *)(gm_cr83b1phb86), {22,0,0,0,0,0,0,0}, (const void *)(gm_ct1b0vqg7p5), {23,0,0,0,0,0,0,0}, (const void *)(gm_cfauo506lc2), {20,0,0,0,0,0,0,0}, (const void *)(gm_ca4v2upc70h), {24,0,0,0,0,0,0,0}, (const void *)(gm_cq2e9j3r01v), {23,0,0,0,0,0,0,0}, (const void *)(gm_cioaovfg8re), {16,0,0,0,0,0,0,0}, (const void *)(gm_cfm4dgo6ck9), {16,0,0,0,0,0,0,0}, (const void *)(gm_cna01a83brm), {15,0,0,0,0,0,0,0}, (const void *)(gm_c0crdf7lfsa), {17,0,0,0,0,0,0,0}, (const void *)(gm_c9fpkqj94g7), {13,0,0,0,0,0,0,0}, (const void *)(gm_c1gjpqla4he), {18,0,0,0,0,0,0,0}, (const void *)(gm_cnengceb3ih), {13,0,0,0,0,0,0,0}, (const void *)(gm_cov0hln05kd), {20,0,0,0,0,0,0,0}, (const void *)(gm_cv23ibr4d1q), {20,0,0,0,0,0,0,0}, (const void *)(gm_cjtolm9hub6), {21,0,0,0,0,0,0,0}, (const void *)(gm_cb447a23int), {20,0,0,0,0,0,0,0}, (const void *)(gm_c4dgujr5qms), {22,0,0,0,0,0,0,0}, (const void *)(gm_cgj6bvq7iim), {21,0,0,0,0,0,0,0}, (const void *)(gm_c41tqs1auhp), {21,0,0,0,0,0,0,0}, (const void *)(gm_cvuqifreo98), {20,0,0,0,0,0,0,0}, (const void *)(gm_civib0714u7), {15,0,0,0,0,0,0,0}, (const void *)(gm_cu3vrinhlj2), {18,0,0,0,0,0,0,0}, (const void *)(gm_ch84rinpa6u), {16,0,0,0,0,0,0,0}, (const void *)(gm_ctg4om9t7gl), {17,0,0,0,0,0,0,0}, (const void *)(gm_cev2ukp03me), {15,0,0,0,0,0,0,0}, (const void *)(gm_cneg4mucg6o), {23,0,0,0,0,0,0,0}, (const void *)(gm_c2buc0sd2vd), {15,0,0,0,0,0,0,0}, (const void *)(gm_c1u2jf2qkoq), {14,0,0,0,0,0,0,0}, (const void *)(gm_ct8kt7n87mg), {17,0,0,0,0,0,0,0}, (const void *)(gm_cjuv27u3jp9), {17,0,0,0,0,0,0,0}, (const void *)(gm_crskm1id259), {16,0,0,0,0,0,0,0}, (const void *)(gm_cuq0lb3rlva), {18,0,0,0,0,0,0,0}, (const void *)(gm_c5oedf9qvgl), {13,0,0,0,0,0,0,0}, (const void *)(gm_cbqr3u8lsid), {13,0,0,0,0,0,0,0}, (const void *)(gm_cgpmkquvlv8), {14,0,0,0,0,0,0,0}, (const void *)(gm_catgs16dglr), {18,0,0,0,0,0,0,0}, (const void *)(gm_ci0nci0d48o), {17,0,0,0,0,0,0,0}, (const void *)(gm_cud3n2so8se), {15,0,0,0,0,0,0,0}, (const void *)(gm_cn3jsrk3tdi), {16,0,0,0,0,0,0,0}, (const void *)(gm_cbio22690sa), {17,0,0,0,0,0,0,0}, (const void *)(gm_c1218if7scu), {15,0,0,0,0,0,0,0}, (const void *)(gm_c65qf183vbp), {18,0,0,0,0,0,0,0}, (const void *)(gm_cjl0lrkaua1), {16,0,0,0,0,0,0,0}, (const void *)(gm_cnupnqh8trb), {18,0,0,0,0,0,0,0}, (const void *)(gm_cmro26k1gum), {16,0,0,0,0,0,0,0}, (const void *)(gm_cvu9vmtrekn), {20,0,0,0,0,0,0,0}, (const void *)(gm_c0cqle30k74), {15,0,0,0,0,0,0,0}, (const void *)(gm_c5ip8tsiqa3), {17,0,0,0,0,0,0,0}, (const void *)(gm_ct5bbnsspeg), {22,0,0,0,0,0,0,0}, (const void *)(gm_cidpjvk509p), {20,0,0,0,0,0,0,0}, (const void *)(gm_cfqnl9a5ujp), {17,0,0,0,0,0,0,0}, (const void *)(gm_c2bdf2q22ct), {16,0,0,0,0,0,0,0}, (const void *)(gm_csum0b804vs), {16,0,0,0,0,0,0,0}, (const void *)(gm_coa313h8c7m), {16,0,0,0,0,0,0,0}, (const void *)(gm_c0p48u2sjhj), {16,0,0,0,0,0,0,0}, (const void *)(gm_c8sf4r5mnqm), {24,0,0,0,0,0,0,0}, (const void *)(gm_cpmi7qeq79s), {24,0,0,0,0,0,0,0}, (const void *)(gm_cp1gm8ond7e), {14,0,0,0,0,0,0,0}, (const void *)(gm_cfc68bitsbm), {18,0,0,0,0,0,0,0}, (const void *)(gm_cbn4j462ibt), {17,0,0,0,0,0,0,0}, (const void *)(gm_c19617mjl0s), {18,0,0,0,0,0,0,0}, (const void *)(gm_ct7qfcnshas), {22,0,0,0,0,0,0,0}, (const void *)(gm_c5c1arvjpc6), {20,0,0,0,0,0,0,0}, (const void *)(gm_ct6ostchamm), {18,0,0,0,0,0,0,0}, (const void *)(gm_c7l39nvil37), {18,0,0,0,0,0,0,0}, (const void *)(gm_cks1a98ti3a), {12,0,0,0,0,0,0,0}, (const void *)(gm_cdb6rpiprmb), {13,0,0,0,0,0,0,0}, (const void *)(gm_cq40crj0vcu), {12,0,0,0,0,0,0,0}, (const void *)(gm_clcb6o7ajb2), {18,0,0,0,0,0,0,0}, (const void *)(gm_ce0vtv8l8lh), {16,0,0,0,0,0,0,0}, (const void *)(gm_caee5vr5qrm), {15,0,0,0,0,0,0,0}, (const void *)(gm_caprvpmq0ui), {19,0,0,0,0,0,0,0}, (const void *)(gm_ca661kno1sl), {17,0,0,0,0,0,0,0}, (const void *)(gm_cr6blm46jt1), {13,0,0,0,0,0,0,0}, (const void *)(gm_cce5ki02oo9), {10,0,0,0,0,0,0,0}, (const void *)(gm_c9krj3tp19s), {16,0,0,0,0,0,0,0}, (const void *)(gm_cdep53ot69o), {15,0,0,0,0,0,0,0}, (const void *)(gm_c7jig9eqcc8), {14,0,0,0,0,0,0,0}, (const void *)(gm_cs912jgdc3u), {17,0,0,0,0,0,0,0}, (const void *)(gm_csoghell5hp), {15,0,0,0,0,0,0,0}, (const void *)(gm_c2i7374vg9p), {16,0,0,0,0,0,0,0}, (const void *)(gm_c0qimc7q6ks), {15,0,0,0,0,0,0,0}, (const void *)(gm_cqooqlcujip), {14,0,0,0,0,0,0,0}, (const void *)(gm_cph21n2atfu), {14,0,0,0,0,0,0,0}, (const void *)(gm_clasiqg8chs), {15,0,0,0,0,0,0,0}, (const void *)(gm_cljuqrcpall), {13,0,0,0,0,0,0,0}, (const void *)(gm_c1o9bsr61lt), {11,0,0,0,0,0,0,0}, (const void *)(gm_ccavtpq1c25), {12,0,0,0,0,0,0,0}, (const void *)(gm_curf2toqcel), {15,0,0,0,0,0,0,0}, (const void *)(gm_cf25m7gud5o), {16,0,0,0,0,0,0,0}, (const void *)(gm_cm4hgfuql2k), {15,0,0,0,0,0,0,0}, (const void *)(gm_cnhopvne1no), {18,0,0,0,0,0,0,0}, (const void *)(gm_c864aktiron), {18,0,0,0,0,0,0,0}, (const void *)(gm_c9j471hk14f), {17,0,0,0,0,0,0,0}, (const void *)(gm_ci3hfk1d8nc), {15,0,0,0,0,0,0,0}, (const void *)(gm_c4ob86d7fkl), {15,0,0,0,0,0,0,0}, (const void *)(gm_c0vgvklrr07), {23,0,0,0,0,0,0,0}, (const void *)(gm_cu8ff8rdqpp), {15,0,0,0,0,0,0,0}, (const void *)(gm_cdrt984cm9v), {16,0,0,0,0,0,0,0}, (const void *)(gm_ccmeos6q7lv), {15,0,0,0,0,0,0,0}, (const void *)(gm_cm4m2qqn7sd), {14,0,0,0,0,0,0,0}, (const void *)(gm_chsk2j6neh1), {15,0,0,0,0,0,0,0}, (const void *)(gm_c11ie7umuu2), {12,0,0,0,0,0,0,0}, (const void *)(gm_ctuq6v70791), {19,0,0,0,0,0,0,0}, (const void *)(gm_c54gepqa041), {12,0,0,0,0,0,0,0}, (const void *)(gm_c2t3qsdpl9g), {13,0,0,0,0,0,0,0}, (const void *)(gm_cugsd2gfcho), {12,0,0,0,0,0,0,0}, (const void *)(gm_cqqoqlt2mvi), {17,0,0,0,0,0,0,0}, (const void *)(gm_cupqerb74s8), {18,0,0,0,0,0,0,0}, (const void *)(gm_clvtlqou47b), {17,0,0,0,0,0,0,0}, (const void *)(gm_cmp5kevfcur), {19,0,0,0,0,0,0,0}, (const void *)(gm_c50v2vu12lv), {19,0,0,0,0,0,0,0}, (const void *)(gm_cqspd1ftvss), {19,0,0,0,0,0,0,0}, (const void *)(gm_cmajcjris4o), {17,0,0,0,0,0,0,0}, (const void *)(gm_c4ks66vtedj), {16,0,0,0,0,0,0,0}, (const void *)(gm_c98h7looa1b), {19,0,0,0,0,0,0,0}, (const void *)(gm_cou2vujsk6k), {17,0,0,0,0,0,0,0}, (const void *)(gm_c5h370s83b1), {15,0,0,0,0,0,0,0}, (const void *)(gm_cnatrn47tob), {13,0,0,0,0,0,0,0}, (const void *)(gm_cahff7pj1h9), {18,0,0,0,0,0,0,0}, (const void *)(gm_c1sfm13m9v9), {14,0,0,0,0,0,0,0}, (const void *)(gm_ctrfodsrvtl), {20,0,0,0,0,0,0,0}, (const void *)(gm_ctv97u7bqnq), {18,0,0,0,0,0,0,0}, (const void *)(gm_c70qgsgagq7), {16,0,0,0,0,0,0,0}, (const void *)(gm_c0mtn8g8345), {15,0,0,0,0,0,0,0}, (const void *)(gm_cj8f03j1n7t), {16,0,0,0,0,0,0,0}, (const void *)(gm_curd51jdfu4), {20,0,0,0,0,0,0,0}, (const void *)(gm_ckgr4rpprq1), {20,0,0,0,0,0,0,0}, (const void *)(gm_c8sbth0krhb), {15,0,0,0,0,0,0,0}, (const void *)(gm_c06pe7rbsuu), {12,0,0,0,0,0,0,0}, (const void *)(gm_cur1t5irinl), {15,0,0,0,0,0,0,0}, (const void *)(gm_c5l77n8ia9p), {15,0,0,0,0,0,0,0}, (const void *)(gm_c6bvd9mta0n), {17,0,0,0,0,0,0,0}, (const void *)(gm_c968lc1ievd), {16,0,0,0,0,0,0,0}, (const void *)(gm_c342ufvbja8), {16,0,0,0,0,0,0,0}, (const void *)(gm_crltu8vo591), {16,0,0,0,0,0,0,0}, (const void *)(gm_c932n0hdkmb), {14,0,0,0,0,0,0,0}, (const void *)(gm_conckl439mk), {13,0,0,0,0,0,0,0}, (const void *)(gm_c1ps05d84ln), {18,0,0,0,0,0,0,0}, (const void *)(gm_c22tcqmnt40), {22,0,0,0,0,0,0,0}, (const void *)(gm_cuurmc9j8t0), {20,0,0,0,0,0,0,0}, (const void *)(gm_c8nvj5abc37), {19,0,0,0,0,0,0,0}, (const void *)(gm_cng9kuhcln3), {21,0,0,0,0,0,0,0}, (const void *)(gm_cgpo0hj6dig), {20,0,0,0,0,0,0,0}, (const void *)(gm_c349i8h82d6), {15,0,0,0,0,0,0,0}, (const void *)(gm_cllbglgsvrh), {13,0,0,0,0,0,0,0}, (const void *)(gm_cidp6bvna6v), {13,0,0,0,0,0,0,0}, (const void *)(gm_ct4rq6j8lku), {13,0,0,0,0,0,0,0}, (const void *)(gm_cvu6io59uue), {10,0,0,0,0,0,0,0}, (const void *)(gm_cbiefj2bekl), {14,0,0,0,0,0,0,0}, (const void *)(gm_cd21bv3l35b), {15,0,0,0,0,0,0,0}, (const void *)(gm_cgo0j5mc2j5), {14,0,0,0,0,0,0,0}, (const void *)(gm_chi739291c7), {15,0,0,0,0,0,0,0}, (const void *)(gm_cd531t97bn7), {14,0,0,0,0,0,0,0}, (const void *)(gm_cl05h1vh22d), {5,0,0,0,0,0,0,0}, (const void *)(gm_cd8o4ne4cii), {10,0,0,0,0,0,0,0}, (const void *)(gm_cmmfgv07nvh), {15,0,0,0,0,0,0,0}, (const void *)(gm_cigro2gabfm), {15,0,0,0,0,0,0,0}, (const void *)(gm_cv031ab5433), {18,0,0,0,0,0,0,0}, (const void *)(gm_coo88pni4fe), {14,0,0,0,0,0,0,0}, (const void *)(gm_c7g6rm45e3m), {7,0,0,0,0,0,0,0}, (const void *)(gm_cbnu8vhl22c), {11,0,0,0,0,0,0,0}, (const void *)(gm_cqdv6lub18h), {16,0,0,0,0,0,0,0}, (const void *)(gm_cq3tn1ffruu), {14,0,0,0,0,0,0,0}, (const void *)(gm_c5ivnhj82tt), {11,0,0,0,0,0,0,0}, (const void *)(gm_csfa70snddh), {7,0,0,0,0,0,0,0}, (const void *)(gm_cbcr5uo76r3), {13,0,0,0,0,0,0,0}, (const void *)(gm_cdhcbogk6t1), {11,0,0,0,0,0,0,0}, (const void *)(gm_clv71vifqt0), {16,0,0,0,0,0,0,0}, (const void *)(gm_cb9un72cm8d), {11,0,0,0,0,0,0,0}, (const void *)(gm_chj4fkc3dl9), {11,0,0,0,0,0,0,0}, (const void *)(gm_crqav9jt6fp), {9,0,0,0,0,0,0,0}, (const void *)(gm_clqv8hlcq5a), {13,0,0,0,0,0,0,0}, (const void *)(gm_c5pk7964ku8), {7,0,0,0,0,0,0,0}, (const void *)(gm_caiikvph8oa), {11,0,0,0,0,0,0,0}, (const void *)(gm_c0m88mom5eg), {11,0,0,0,0,0,0,0}, (const void *)(gm_ci1ht9d66f7), {13,0,0,0,0,0,0,0}, (const void *)(gm_clgmtjo6cmo), {7,0,0,0,0,0,0,0}, (const void *)(gm_c2io533van3), {8,0,0,0,0,0,0,0}, (const void *)(gm_cmdn2auba0p), {14,0,0,0,0,0,0,0}, (const void *)(gm_c0eh55655hn), {17,0,0,0,0,0,0,0}, (const void *)(gm_caphopbsetr), {12,0,0,0,0,0,0,0}, (const void *)(gm_cmp47cakhrq), {9,0,0,0,0,0,0,0}, (const void *)(gm_cbua6nrv17a), {9,0,0,0,0,0,0,0}, (const void *)(gm_ce59tu9ppvh), {12,0,0,0,0,0,0,0}, (const void *)(gm_cc8d80liasq), {14,0,0,0,0,0,0,0}, (const void *)(gm_cbgk23h0g4s), {8,0,0,0,0,0,0,0}, (const void *)(gm_cdgfiohuolm), {11,0,0,0,0,0,0,0}, (const void *)(gm_c27v55kq1f4), {14,0,0,0,0,0,0,0}, (const void *)(gm_cvl6ap9mp32), {11,0,0,0,0,0,0,0}, (const void *)(gm_caa0mv15gtv), {12,0,0,0,0,0,0,0}, (const void *)(gm_cshilok9cso), {8,0,0,0,0,0,0,0}, (const void *)(gm_ccfo5q7spvl), {12,0,0,0,0,0,0,0}, (const void *)(gm_cfgriii757k), {12,0,0,0,0,0,0,0}, (const void *)(gm_cavi4po4spb), {13,0,0,0,0,0,0,0}, (const void *)(gm_c2jlecpqt4o), {12,0,0,0,0,0,0,0}, (const void *)(gm_ctr2js923o4), {13,0,0,0,0,0,0,0}, (const void *)(gm_co13si201g9), {9,0,0,0,0,0,0,0}, (const void *)(gm_cs09v205qd8), {16,0,0,0,0,0,0,0}, (const void *)(gm_c14bqmqp55k), {14,0,0,0,0,0,0,0}, (const void *)(gm_cgvm1okfml3), {14,0,0,0,0,0,0,0}, (const void *)(gm_cpcteqbo8vq), {15,0,0,0,0,0,0,0}, (const void *)(gm_cue9koeabqj), {15,0,0,0,0,0,0,0}, (const void *)(gm_c6bu0lb9l2j), {21,0,0,0,0,0,0,0}, (const void *)(gm_c3vavq0qghe), {14,0,0,0,0,0,0,0}, (const void *)(gm_c88qf4qe30u), {15,0,0,0,0,0,0,0}, (const void *)(gm_c60kfu7rhkd), {10,0,0,0,0,0,0,0}, (const void *)(gm_c59549cls24), {7,0,0,0,0,0,0,0}, (const void *)(gm_caqpkesnq5i), {13,0,0,0,0,0,0,0}, (const void *)(gm_cjmk9kd1qrg), {7,0,0,0,0,0,0,0}, (const void *)(gm_ctcps3piti5), {13,0,0,0,0,0,0,0}, (const void *)(gm_c9f2fbuqhe1), {17,0,0,0,0,0,0,0}, (const void *)(gm_c5f8gm8kg47), {13,0,0,0,0,0,0,0}, (const void *)(gm_cdei4l4pkfb), {13,0,0,0,0,0,0,0}, (const void *)(gm_cj9g0vn8a7f), {18,0,0,0,0,0,0,0}, (const void *)(gm_c44a75ig970), {11,0,0,0,0,0,0,0}, (const void *)(gm_c18tcil64bc), {13,0,0,0,0,0,0,0}, (const void *)(gm_cht9771nlgp), {13,0,0,0,0,0,0,0}, (const void *)(gm_c1c5tud0e9g), {14,0,0,0,0,0,0,0}, (const void *)(gm_c3a33rntckm), {7,0,0,0,0,0,0,0}, (const void *)(gm_cn2vj5jfs90), {11,0,0,0,0,0,0,0}, (const void *)(gm_c2dmph3g97f), {10,0,0,0,0,0,0,0}, (const void *)(gm_ce3b5ae1qva), {7,0,0,0,0,0,0,0}, (const void *)(gm_cb83nkmk3pj), {6,0,0,0,0,0,0,0}, (const void *)(gm_cdspu6rjhq5), {9,0,0,0,0,0,0,0}, (const void *)(gm_crp1pksqo0a), {11,0,0,0,0,0,0,0}, (const void *)(gm_cnosng16g61), {14,0,0,0,0,0,0,0}, (const void *)(gm_chlreqb05ro), {10,0,0,0,0,0,0,0}, (const void *)(gm_c05d7unl7j8), {6,0,0,0,0,0,0,0}, (const void *)(gm_cjpa2gg8r0i), {14,0,0,0,0,0,0,0}, (const void *)(gm_ccqq6v8rhoa), {11,0,0,0,0,0,0,0}, (const void *)(gm_colfdkpbqus), {11,0,0,0,0,0,0,0}, (const void *)(gm_cqh64a3n1h9), {11,0,0,0,0,0,0,0}, (const void *)(gm_cu1ak9nvo5l), {13,0,0,0,0,0,0,0}, (const void *)(gm_cnvhdl5vgfh), {13,0,0,0,0,0,0,0}, (const void *)(gm_c8cv88fgs77), {19,0,0,0,0,0,0,0}, (const void *)(gm_c4goc1ap55i), {14,0,0,0,0,0,0,0}, (const void *)(gm_c2o500njb9d), {16,0,0,0,0,0,0,0}, (const void *)(gm_cthifbjrqnr), {12,0,0,0,0,0,0,0}, (const void *)(gm_cu9n823noht), {17,0,0,0,0,0,0,0}, (const void *)(gm_clu7uduumd4), {15,0,0,0,0,0,0,0}, (const void *)(gm_c2an395kpsp), {14,0,0,0,0,0,0,0}, (const void *)(gm_co9ofocrq1o), {7,0,0,0,0,0,0,0}, (const void *)(gm_c6bpvuth02j), {7,0,0,0,0,0,0,0}, (const void *)(gm_c07i1bmbjcn), {14,0,0,0,0,0,0,0}, (const void *)(gm_cic855avumj), {10,0,0,0,0,0,0,0}, (const void *)(gm_c88ldc6uk33), {7,0,0,0,0,0,0,0}, (const void *)(gm_cer0tkli290), {14,0,0,0,0,0,0,0}, (const void *)(gm_cae4j0ec2bi), {11,0,0,0,0,0,0,0}, (const void *)(gm_c7alfqad0mp), {17,0,0,0,0,0,0,0}, (const void *)(gm_c56ifpo7bpr), {10,0,0,0,0,0,0,0}, (const void *)(gm_cn3rr5hh6er), {12,0,0,0,0,0,0,0}, (const void *)(gm_c4hlv308f25), {12,0,0,0,0,0,0,0}, (const void *)(gm_cst0bqc9vjm), {10,0,0,0,0,0,0,0}, (const void *)(gm_c4rj75ag7pv), {10,0,0,0,0,0,0,0}}};
const gm_csu9mkbsfpo_t gm_csu9mkbsfpo[1] __attribute__((aligned(8))) = {{(const void *)(gm_cfql7t1kn72), {14,0,0,0,0,0,0,0}}};
const gm_cuqbj62gqhf_2_t gm_cuqbj62gqhf_2[1] __attribute__((aligned(8))) = {{(const void *)(gm_cel6p901dc1), {0,0,0,0,0,0,0,0}}};
const gm_k4r4naur081_t gm_k4r4naur081[1] __attribute__((aligned(8))) = {{(const void *)(gm_s8m8lg034q48k), {22,0,0,0,0,0,0,0,173,0,0,0,24,0,0,0}, (const void *)(gm_se1pn0lpfg41k), {17,0,0,0,0,0,0,0}}};
const gm_k6gtpnn5q8m_t gm_k6gtpnn5q8m[1] __attribute__((aligned(8))) = {{(const void *)(gm_sb7e7uf3pvdko), {25,0,0,0,0,0,0,0,42,1,0,0,38,0,0,0}, (const void *)(gm_s0ugop4l95o1j), {5,0,0,0,0,0,0,0}}};
const gm_k77d1aiacq0_t gm_k77d1aiacq0[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4nj79mj9jk57), {20,0,0,0,0,0,0,0,204,1,0,0,41,0,0,0}, (const void *)(gm_sqvb27hiolbh8), {10,0,0,0,0,0,0,0}}};
const gm_kdpqmkpiene_t gm_kdpqmkpiene[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,35,1,0,0,68,0,0,0}, (const void *)(gm_s1alpdaq78k1g), {4,0,0,0,0,0,0,0}}};
const gm_ke3mhat7da8_t gm_ke3mhat7da8[1] __attribute__((aligned(8))) = {{(const void *)(gm_sfde9lsgge1ld), {25,0,0,0,0,0,0,0,177,1,0,0,20,0,0,0}, (const void *)(gm_sg90up8jjg51i), {14,0,0,0,0,0,0,0}}};
const gm_ki39jj5pj1o_t gm_ki39jj5pj1o[1] __attribute__((aligned(8))) = {{(const void *)(gm_sljn8aau5qd4v), {22,0,0,0,0,0,0,0,23,0,0,0,5,0,0,0}, (const void *)(gm_s1k6vrpuaktdj), {12,0,0,0,0,0,0,0}}};
const gm_kivb8gh6mgo_t gm_kivb8gh6mgo[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp33bek143l58), {22,0,0,0,0,0,0,0,236,2,0,0,24,0,0,0}, (const void *)(gm_s1livc5021kui), {8,0,0,0,0,0,0,0}}};
const gm_kjn1j0gvnde_t gm_kjn1j0gvnde[1] __attribute__((aligned(8))) = {{(const void *)(gm_s4hj0beu8p6ao), {26,0,0,0,0,0,0,0,111,1,0,0,25,0,0,0}, (const void *)(gm_skvak5nkmd757), {4,0,0,0,0,0,0,0}}};
const gm_klsnit0dctq_t gm_klsnit0dctq[1] __attribute__((aligned(8))) = {{(const void *)(gm_sc2qutubarto1), {23,0,0,0,0,0,0,0,225,0,0,0,5,0,0,0}, (const void *)(gm_s3nhq46nogqdt), {11,0,0,0,0,0,0,0}}};
const gm_kpoqbp2trnu_t gm_kpoqbp2trnu[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,253,0,0,0,37,0,0,0}, (const void *)(gm_srucsf9466hv7), {4,0,0,0,0,0,0,0}}};
const gm_kq6te48ps2f_t gm_kq6te48ps2f[1] __attribute__((aligned(8))) = {{(const void *)(gm_soimgd0jo62fr), {27,0,0,0,0,0,0,0,58,1,0,0,78,0,0,0}, (const void *)(gm_srnn7fn5ngpbk), {16,0,0,0,0,0,0,0}}};
const gm_ks032128i75_t gm_ks032128i75[1] __attribute__((aligned(8))) = {{(const void *)(gm_sq7ohh8h77bn7), {25,0,0,0,0,0,0,0,18,1,0,0,21,0,0,0}, (const void *)(gm_sujn2evt64i1c), {4,0,0,0,0,0,0,0}}};
const gm_ks677q1halv_t gm_ks677q1halv[1] __attribute__((aligned(8))) = {{(const void *)(gm_sfjrpo4i6b0at), {23,0,0,0,0,0,0,0,23,0,0,0,12,0,0,0}, (const void *)(gm_s11lbv9jc177b), {3,0,0,0,0,0,0,0}}};
const gm_ksh8j8abt9c_t gm_ksh8j8abt9c[1] __attribute__((aligned(8))) = {{(const void *)(gm_s9vg8k4mbj38f), {21,0,0,0,0,0,0,0,216,1,0,0,18,0,0,0}, (const void *)(gm_siapf4ssb1jv4), {4,0,0,0,0,0,0,0}}};
const gm_kt4cqvsqr1t_t gm_kt4cqvsqr1t[1] __attribute__((aligned(8))) = {{(const void *)(gm_ssffver18si54), {24,0,0,0,0,0,0,0,165,3,0,0,16,0,0,0}, (const void *)(gm_spg6s3e4lci26), {9,0,0,0,0,0,0,0}}};
const gm_kvcs84tuhj5_t gm_kvcs84tuhj5[1] __attribute__((aligned(8))) = {{(const void *)(gm_sp8o48ld4n4jq), {23,0,0,0,0,0,0,0,234,0,0,0,19,0,0,0}, (const void *)(gm_s0flic1r29j4i), {13,0,0,0,0,0,0,0}}};
const gm_spec *const gm_tpl005eoei82778_s[] = {NULL};
const gm_spec *const gm_tpl0scna75sco5f_s[] = {NULL, NULL};
const gm_spec *const gm_tpl0vock46lp3ec_s[] = {NULL, NULL};
const gm_spec *const gm_tpl16petnrgdcd0_s[] = {NULL};
const gm_spec *const gm_tpl1dleoebfmvhp_s[] = {NULL, NULL};
const gm_spec *const gm_tpl233lm3m83499_s[] = {NULL};
const gm_spec *const gm_tpl2egb012obd94_s[] = {NULL};
const gm_spec *const gm_tpl2n8jqp2rhn52_s[] = {NULL, NULL};
const gm_spec *const gm_tpl2re1r0fre48m_s[] = {NULL};
const gm_spec *const gm_tpl3t5edr01qp5c_s[] = {NULL, NULL};
const gm_spec *const gm_tpl4524ekle00ud_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl48h8br68c917_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl4c2mfb3cngak_s[] = {NULL};
const gm_spec *const gm_tpl4cku8gtc050h_s[] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl4dkmnviaa508_s[] = {NULL, NULL};
const gm_spec *const gm_tpl4fm7lnhj31fn_s[] = {NULL};
const gm_spec *const gm_tpl4g6bpqlb10dt_s[] = {NULL};
const gm_spec *const gm_tpl4r3nb3bvll23_s[] = {NULL};
const gm_spec *const gm_tpl52qe1v3f7tr8_s[] = {NULL, NULL};
const gm_spec *const gm_tpl5a8og2hcltt3_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpl5cnv021ebod7_s[] = {NULL};
const gm_spec *const gm_tpl5r25bpo8hobt_s[] = {NULL, NULL};
const gm_spec *const gm_tpl6fm59pne5ng7_s[] = {NULL};
const gm_spec *const gm_tpl6ih523lg42o0_s[] = {&(gm_spec){32, 0, 0, 0, 1, 2, 4u, -1}, &(gm_spec){32, 0, 0, 0, 1, 1, 2u, -1}};
const gm_spec *const gm_tpl713oonjl3hb2_s[] = {NULL};
const gm_spec *const gm_tpl77hog51tnj6o_s[] = {NULL};
const gm_spec *const gm_tpl79dl5q8ggblg_s[] = {NULL};
const gm_spec *const gm_tpl7jcipkfrf2s5_s[] = {NULL};
const gm_spec *const gm_tpl7qfg883s3b97_s[] = {NULL};
const gm_spec *const gm_tpl7ut0r685hcaa_s[] = {NULL};
const gm_spec *const gm_tpl84r77qupuujj_s[] = {NULL};
const gm_spec *const gm_tpl85p2q6ermgga_s[] = {NULL};
const gm_spec *const gm_tpl86pqqgq5ch0o_s[] = {NULL};
const gm_spec *const gm_tpl8oih2eq1r49d_s[] = {NULL, NULL};
const gm_spec *const gm_tpl8pvdc7qbgge6_s[] = {NULL};
const gm_spec *const gm_tpl8s8bnem30e1s_s[] = {NULL, NULL};
const gm_spec *const gm_tpl90il9jd672g8_s[] = {NULL};
const gm_spec *const gm_tpl91bl78hu4igt_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl94ei7rae9si2_s[] = {NULL};
const gm_spec *const gm_tpl9e7ektlc1vje_s[] = {NULL, NULL};
const gm_spec *const gm_tpl9ladvghiqr2c_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl9qc9gsejh10d_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpl9uslg4i3oo2s_s[] = {&(gm_spec){32, 0, 0, 1, 0, 1, 0u, -1}};
const gm_spec *const gm_tpla1i8rr6vfju7_s[] = {NULL};
const gm_spec *const gm_tpla843kfhqtvit_s[] = {NULL, NULL};
const gm_spec *const gm_tplablvqji1bpu7_s[] = {NULL};
const gm_spec *const gm_tplah312uj860uu_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplak7vr9q0b05e_s[] = {NULL};
const gm_spec *const gm_tplakqm038i3loo_s[] = {NULL, NULL};
const gm_spec *const gm_tplaop1mt2b87qp_s[] = {NULL};
const gm_spec *const gm_tplarvc5ebbsegd_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplauovau02a1mp_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplbh7305mc9stu_s[] = {NULL, NULL};
const gm_spec *const gm_tplc9nrcb798jhl_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplcn6kjl2krl42_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplcq107msa8ktd_s[] = {NULL};
const gm_spec *const gm_tplcttkqubjcaqf_s[] = {NULL};
const gm_spec *const gm_tpldhmlf1n8qcdi_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpldiv6dh0or1km_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpldj14c3jgvlnb_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpldp3bk13rlc44_s[] = {NULL};
const gm_spec *const gm_tpldpi521pvp06p_s[] = {NULL};
const gm_spec *const gm_tpldsg332pn89g6_s[] = {NULL};
const gm_spec *const gm_tple0332mlih7si_s[] = {NULL};
const gm_spec *const gm_tplebqthjijvqt0_s[] = {NULL, NULL};
const gm_spec *const gm_tpleiobdo4rm4hs_s[] = {NULL, NULL};
const gm_spec *const gm_tplesgpqhoblugj_s[] = {NULL, NULL};
const gm_spec *const gm_tplet6obcbkjbht_s[] = {NULL};
const gm_spec *const gm_tpleth0e0pd50mr_s[] = {NULL};
const gm_spec *const gm_tplett0du8rhujl_s[] = {NULL, NULL};
const gm_spec *const gm_tpleugrd3m4ci89_s[] = {NULL};
const gm_spec *const gm_tplf4oacobin5qk_s[] = {NULL};
const gm_spec *const gm_tplfm1jmgsrn2ua_s[] = {NULL, NULL};
const gm_spec *const gm_tplfsmasr3tgalo_s[] = {NULL, NULL};
const gm_spec *const gm_tplfsrd1mgov7nd_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplfvv1qe6os0le_s[] = {NULL};
const gm_spec *const gm_tplg24lfmv0pffq_s[] = {NULL, NULL};
const gm_spec *const gm_tplg91jq41nbbkt_s[] = {NULL, NULL};
const gm_spec *const gm_tplgclcdp539fpt_s[] = {NULL, NULL};
const gm_spec *const gm_tplgih8dfq5hun7_s[] = {NULL, NULL};
const gm_spec *const gm_tplgm9vv1vtdqi9_s[] = {NULL};
const gm_spec *const gm_tplgnp9u7qeb3h6_s[] = {NULL, NULL};
const gm_spec *const gm_tplgrl6a3b983mi_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplgt8u7d5aku5b_s[] = {NULL, NULL};
const gm_spec *const gm_tplgv981r1ornoo_s[] = {NULL};
const gm_spec *const gm_tplh2em7r1dmffm_s[] = {NULL};
const gm_spec *const gm_tplh7ffbsfnitkh_s[] = {NULL, NULL};
const gm_spec *const gm_tplh99fh88dm5hg_s[] = {NULL, NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplhkjcpttbsqt0_s[] = {NULL};
const gm_spec *const gm_tplhqn73lii80gt_s[] = {NULL};
const gm_spec *const gm_tplhtbs9350pjmq_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpligtpf80arr7h_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpliiq04jggp7ha_s[] = {NULL};
const gm_spec *const gm_tpliq0iop4ulk1g_s[] = {NULL, NULL};
const gm_spec *const gm_tpliqop9b6n8puu_s[] = {NULL};
const gm_spec *const gm_tplj8iadiucj6so_s[] = {NULL};
const gm_spec *const gm_tpljbuiab632ij7_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpljicvo0ni8aba_s[] = {NULL};
const gm_spec *const gm_tpljkde9cibn2er_s[] = {NULL, NULL};
const gm_spec *const gm_tpljqhtbatb6393_s[] = {NULL, NULL};
const gm_spec *const gm_tplkd4irlmplk3e_s[] = {NULL, NULL};
const gm_spec *const gm_tplkhnuvgfhr9v5_s[] = {NULL, NULL};
const gm_spec *const gm_tplkik9smkp1eb6_s[] = {NULL};
const gm_spec *const gm_tpll1ot8bjie65s_s[] = {NULL};
const gm_spec *const gm_tpll1qgtsa3fmcg_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpll487d6t52m4g_s[] = {NULL};
const gm_spec *const gm_tpllfhth9mee4q8_s[] = {NULL, NULL};
const gm_spec *const gm_tpllhakq7glhf9r_s[] = {NULL, NULL};
const gm_spec *const gm_tpllsre3itruefn_s[] = {NULL, NULL};
const gm_spec *const gm_tplm4g02ceml4qq_s[] = {NULL};
const gm_spec *const gm_tplm511o9lpn0tb_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplm9t4pej720h2_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tpln2j7s58m8uan_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tpln92q8vfbc4aq_s[] = {NULL};
const gm_spec *const gm_tplncm14tpa4cdg_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplnrfprs01gfmj_s[] = {NULL};
const gm_spec *const gm_tplnv6l3ecgreid_s[] = {NULL, NULL};
const gm_spec *const gm_tplo2fstigc8bcf_s[] = {NULL, NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplo66949vs5pfo_s[] = {NULL, NULL};
const gm_spec *const gm_tplod1bbc3c9s5j_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplodcipjau6eqr_s[] = {NULL, NULL};
const gm_spec *const gm_tploh2305pu3svo_s[] = {NULL};
const gm_spec *const gm_tploj8vgi84m11i_s[] = {NULL};
const gm_spec *const gm_tplpfavv7btb1m5_s[] = {NULL, NULL};
const gm_spec *const gm_tplpodff9060oeo_s[] = {NULL};
const gm_spec *const gm_tplpuv9c7er9lrc_s[] = {NULL, NULL};
const gm_spec *const gm_tplq7vstpm0lgda_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplqgt00aqumuje_s[] = {NULL, NULL};
const gm_spec *const gm_tplqh3e2aojp71u_s[] = {NULL};
const gm_spec *const gm_tplqj931pe0994k_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplqrbhvccemc9k_s[] = {NULL};
const gm_spec *const gm_tplqtueduh1r3n9_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplrffp652tkgo2_s[] = {NULL, NULL, NULL, NULL};
const gm_spec *const gm_tplrnntb2r7ns40_s[] = {NULL};
const gm_spec *const gm_tpls4d1lh9jd2u8_s[] = {NULL};
const gm_spec *const gm_tpls7559askt562_s[] = {NULL, NULL};
const gm_spec *const gm_tplsbqgr9k4itq0_s[] = {NULL};
const gm_spec *const gm_tplsdvt6aocmtuo_s[] = {NULL};
const gm_spec *const gm_tplsnmu9a7htqov_s[] = {NULL};
const gm_spec *const gm_tplt392n8hqfhn9_s[] = {&(gm_spec){32, 0, 0, 0, 0, 0, 0u, 1}};
const gm_spec *const gm_tplt3d4sltsd44m_s[] = {NULL, NULL};
const gm_spec *const gm_tplt8hcvvk31bg7_s[] = {NULL};
const gm_spec *const gm_tpltb9h1t5060dp_s[] = {NULL, NULL};
const gm_spec *const gm_tplthg442mtbm34_s[] = {NULL, NULL};
const gm_spec *const gm_tpltktipp7m43tk_s[] = {NULL, NULL, NULL};
const gm_spec *const gm_tplu03n8r1ga123_s[] = {NULL};
const gm_spec *const gm_tplui184heavke2_s[] = {NULL};
const gm_spec *const gm_tplun02iesa1r5k_s[] = {NULL};
const gm_spec *const gm_tplutkid6t0497p_s[] = {NULL};
const gm_spec *const gm_tpluuj281d42vhc_s[] = {NULL};
const gm_spec *const gm_tplv8tr74mkc11s_s[] = {NULL};
const gm_spec *const gm_tplvhp4k8a2f5k6_s[] = {NULL, NULL};
const gm_spec *const gm_tplvle6f1rmlmjh_s[] = {NULL};
const gm_spec *const gm_tplvlqrdo11rh5u_s[] = {NULL, NULL};
const gm_spec *const gm_tplvqpq1chrhvno_s[] = {NULL};
const gm_spec *const gm_tplvrmulr6rg858_s[] = {NULL};
const gm_tmpl gm_tpl00eps1l57c5a = {2u, gm_tpl00eps1l57c5a_p, gm_tpl00eps1l57c5a_i, gm_tpl00eps1l57c5a_s};
const gm_tmpl gm_tpl09i91qe7df8d = {4u, gm_tpl09i91qe7df8d_p, gm_tpl09i91qe7df8d_i, gm_tpl09i91qe7df8d_s};
const gm_tmpl gm_tpl0j5i33et5u62 = {1u, gm_tpl0j5i33et5u62_p, gm_tpl0j5i33et5u62_i, gm_tpl0j5i33et5u62_s};
const gm_tmpl gm_tpl0rhldcdavmcg = {2u, gm_tpl0rhldcdavmcg_p, gm_tpl0rhldcdavmcg_i, gm_tpl0rhldcdavmcg_s};
const gm_tmpl gm_tpl0tljhf3n7k2p = {3u, gm_tpl0tljhf3n7k2p_p, gm_tpl0tljhf3n7k2p_i, gm_tpl0tljhf3n7k2p_s};
const gm_tmpl gm_tpl150n44984e0j = {3u, gm_tpl150n44984e0j_p, gm_tpl150n44984e0j_i, gm_tpl150n44984e0j_s};
const gm_tmpl gm_tpl17t0pmu1kh1u = {3u, gm_tpl17t0pmu1kh1u_p, gm_tpl17t0pmu1kh1u_i, gm_tpl17t0pmu1kh1u_s};
const gm_tmpl gm_tpl1avjsgn54rqb = {1u, gm_tpl1avjsgn54rqb_p, gm_tpl1avjsgn54rqb_i, gm_tpl1avjsgn54rqb_s};
const gm_tmpl gm_tpl1c171lb88cdd = {2u, gm_tpl1c171lb88cdd_p, gm_tpl1c171lb88cdd_i, gm_tpl1c171lb88cdd_s};
const gm_tmpl gm_tpl1oodsdaf08oj = {2u, gm_tpl1oodsdaf08oj_p, gm_tpl1oodsdaf08oj_i, gm_tpl1oodsdaf08oj_s};
const gm_tmpl gm_tpl1uf3f46uq3oj = {1u, gm_tpl1uf3f46uq3oj_p, gm_tpl1uf3f46uq3oj_i, gm_tpl1uf3f46uq3oj_s};
const gm_tmpl gm_tpl2aca96qot4p8 = {1u, gm_tpl2aca96qot4p8_p, gm_tpl2aca96qot4p8_i, gm_tpl2aca96qot4p8_s};
const gm_tmpl gm_tpl2d7ij9b2sa2u = {1u, gm_tpl2d7ij9b2sa2u_p, gm_tpl2d7ij9b2sa2u_i, gm_tpl2d7ij9b2sa2u_s};
const gm_tmpl gm_tpl33em4maossan = {1u, gm_tpl33em4maossan_p, gm_tpl33em4maossan_i, gm_tpl33em4maossan_s};
const gm_tmpl gm_tpl3cldid2v21cr = {2u, gm_tpl3cldid2v21cr_p, gm_tpl3cldid2v21cr_i, gm_tpl3cldid2v21cr_s};
const gm_tmpl gm_tpl3tkekujl97kv = {1u, gm_tpl3tkekujl97kv_p, gm_tpl3tkekujl97kv_i, gm_tpl3tkekujl97kv_s};
const gm_tmpl gm_tpl470f2c4pe1su = {1u, gm_tpl470f2c4pe1su_p, gm_tpl470f2c4pe1su_i, gm_tpl470f2c4pe1su_s};
const gm_tmpl gm_tpl4q85bhnvebi6 = {4u, gm_tpl4q85bhnvebi6_p, gm_tpl4q85bhnvebi6_i, gm_tpl4q85bhnvebi6_s};
const gm_tmpl gm_tpl54tnh29jjfju = {3u, gm_tpl54tnh29jjfju_p, gm_tpl54tnh29jjfju_i, gm_tpl54tnh29jjfju_s};
const gm_tmpl gm_tpl5hraomijgptv = {1u, gm_tpl5hraomijgptv_p, gm_tpl5hraomijgptv_i, gm_tpl5hraomijgptv_s};
const gm_tmpl gm_tpl642cf7k81lop = {1u, gm_tpl642cf7k81lop_p, gm_tpl642cf7k81lop_i, gm_tpl642cf7k81lop_s};
const gm_tmpl gm_tpl65nnuqtjd24o = {1u, gm_tpl65nnuqtjd24o_p, gm_tpl65nnuqtjd24o_i, gm_tpl65nnuqtjd24o_s};
const gm_tmpl gm_tpl6md5hu7rmp82 = {1u, gm_tpl6md5hu7rmp82_p, gm_tpl6md5hu7rmp82_i, gm_tpl6md5hu7rmp82_s};
const gm_tmpl gm_tpl6qn0lh1bihvs = {3u, gm_tpl6qn0lh1bihvs_p, gm_tpl6qn0lh1bihvs_i, gm_tpl6qn0lh1bihvs_s};
const gm_tmpl gm_tpl7bbfeces83t7 = {5u, gm_tpl7bbfeces83t7_p, gm_tpl7bbfeces83t7_i, gm_tpl7bbfeces83t7_s};
const gm_tmpl gm_tpl7ccc6t8gfo85 = {3u, gm_tpl7ccc6t8gfo85_p, gm_tpl7ccc6t8gfo85_i, gm_tpl7ccc6t8gfo85_s};
const gm_tmpl gm_tpl7fidi6dd68n3 = {1u, gm_tpl7fidi6dd68n3_p, gm_tpl7fidi6dd68n3_i, gm_tpl7fidi6dd68n3_s};
const gm_tmpl gm_tpl7hvv6i3t3o0k = {2u, gm_tpl7hvv6i3t3o0k_p, gm_tpl7hvv6i3t3o0k_i, gm_tpl7hvv6i3t3o0k_s};
const gm_tmpl gm_tpl7jau285qbbrq = {2u, gm_tpl7jau285qbbrq_p, gm_tpl7jau285qbbrq_i, gm_tpl7jau285qbbrq_s};
const gm_tmpl gm_tpl7kdhh1egc9gc = {3u, gm_tpl7kdhh1egc9gc_p, gm_tpl7kdhh1egc9gc_i, gm_tpl7kdhh1egc9gc_s};
const gm_tmpl gm_tpl7ufg84gs1lc7 = {2u, gm_tpl7ufg84gs1lc7_p, gm_tpl7ufg84gs1lc7_i, gm_tpl7ufg84gs1lc7_s};
const gm_tmpl gm_tpl81o4qt93bb5c = {2u, gm_tpl81o4qt93bb5c_p, gm_tpl81o4qt93bb5c_i, gm_tpl81o4qt93bb5c_s};
const gm_tmpl gm_tpl82nt5tav1er7 = {1u, gm_tpl82nt5tav1er7_p, gm_tpl82nt5tav1er7_i, gm_tpl82nt5tav1er7_s};
const gm_tmpl gm_tpl86pqqgq5ch0o = {1u, gm_tpl86pqqgq5ch0o_p, gm_tpl86pqqgq5ch0o_i, gm_tpl86pqqgq5ch0o_s};
const gm_tmpl gm_tpl88ij4e6nvk4u = {1u, gm_tpl88ij4e6nvk4u_p, gm_tpl88ij4e6nvk4u_i, gm_tpl88ij4e6nvk4u_s};
const gm_tmpl gm_tpl896mu4np77il = {1u, gm_tpl896mu4np77il_p, gm_tpl896mu4np77il_i, gm_tpl896mu4np77il_s};
const gm_tmpl gm_tpl8bar0du85qu4 = {4u, gm_tpl8bar0du85qu4_p, gm_tpl8bar0du85qu4_i, gm_tpl8bar0du85qu4_s};
const gm_tmpl gm_tpl8c0nr5c8mas7 = {3u, gm_tpl8c0nr5c8mas7_p, gm_tpl8c0nr5c8mas7_i, gm_tpl8c0nr5c8mas7_s};
const gm_tmpl gm_tpl8eucsm7tjmm0 = {1u, gm_tpl8eucsm7tjmm0_p, gm_tpl8eucsm7tjmm0_i, gm_tpl8eucsm7tjmm0_s};
const gm_tmpl gm_tpl8in37qe3omcj = {1u, gm_tpl8in37qe3omcj_p, gm_tpl8in37qe3omcj_i, gm_tpl8in37qe3omcj_s};
const gm_tmpl gm_tpla0ldfomuin4r = {3u, gm_tpla0ldfomuin4r_p, gm_tpla0ldfomuin4r_i, gm_tpla0ldfomuin4r_s};
const gm_tmpl gm_tplabkhlaogn35v = {1u, gm_tplabkhlaogn35v_p, gm_tplabkhlaogn35v_i, gm_tplabkhlaogn35v_s};
const gm_tmpl gm_tplagt25ql42kpb = {2u, gm_tplagt25ql42kpb_p, gm_tplagt25ql42kpb_i, gm_tplagt25ql42kpb_s};
const gm_tmpl gm_tplah312uj860uu = {6u, gm_tplah312uj860uu_p, gm_tplah312uj860uu_i, gm_tplah312uj860uu_s};
const gm_tmpl gm_tplao1juqpqjfv9 = {1u, gm_tplao1juqpqjfv9_p, gm_tplao1juqpqjfv9_i, gm_tplao1juqpqjfv9_s};
const gm_tmpl gm_tplaop1mt2b87qp = {1u, gm_tplaop1mt2b87qp_p, gm_tplaop1mt2b87qp_i, gm_tplaop1mt2b87qp_s};
const gm_tmpl gm_tplbdrnrpalngql = {1u, gm_tplbdrnrpalngql_p, gm_tplbdrnrpalngql_i, gm_tplbdrnrpalngql_s};
const gm_tmpl gm_tplbgmktlahcqrn = {1u, gm_tplbgmktlahcqrn_p, gm_tplbgmktlahcqrn_i, gm_tplbgmktlahcqrn_s};
const gm_tmpl gm_tplbk128im3qlnl = {2u, gm_tplbk128im3qlnl_p, gm_tplbk128im3qlnl_i, gm_tplbk128im3qlnl_s};
const gm_tmpl gm_tplbr0fi0201tmv = {1u, gm_tplbr0fi0201tmv_p, gm_tplbr0fi0201tmv_i, gm_tplbr0fi0201tmv_s};
const gm_tmpl gm_tplc0d2186db2jt = {1u, gm_tplc0d2186db2jt_p, gm_tplc0d2186db2jt_i, gm_tplc0d2186db2jt_s};
const gm_tmpl gm_tplc3kt858jk6jp = {2u, gm_tplc3kt858jk6jp_p, gm_tplc3kt858jk6jp_i, gm_tplc3kt858jk6jp_s};
const gm_tmpl gm_tplcsb5vnabjejk = {1u, gm_tplcsb5vnabjejk_p, gm_tplcsb5vnabjejk_i, gm_tplcsb5vnabjejk_s};
const gm_tmpl gm_tplcssa18c20t1h = {2u, gm_tplcssa18c20t1h_p, gm_tplcssa18c20t1h_i, gm_tplcssa18c20t1h_s};
const gm_tmpl gm_tpld6misug1qmlv = {1u, gm_tpld6misug1qmlv_p, gm_tpld6misug1qmlv_i, gm_tpld6misug1qmlv_s};
const gm_tmpl gm_tpld8p6jllbv5ar = {2u, gm_tpld8p6jllbv5ar_p, gm_tpld8p6jllbv5ar_i, gm_tpld8p6jllbv5ar_s};
const gm_tmpl gm_tpldtecn6n5hb86 = {2u, gm_tpldtecn6n5hb86_p, gm_tpldtecn6n5hb86_i, gm_tpldtecn6n5hb86_s};
const gm_tmpl gm_tple2rp5rj93mkj = {1u, gm_tple2rp5rj93mkj_p, gm_tple2rp5rj93mkj_i, gm_tple2rp5rj93mkj_s};
const gm_tmpl gm_tpleeuqgcr11ngn = {3u, gm_tpleeuqgcr11ngn_p, gm_tpleeuqgcr11ngn_i, gm_tpleeuqgcr11ngn_s};
const gm_tmpl gm_tpleie0q8nvjqch = {1u, gm_tpleie0q8nvjqch_p, gm_tpleie0q8nvjqch_i, gm_tpleie0q8nvjqch_s};
const gm_tmpl gm_tplemb9urr8jmq6 = {2u, gm_tplemb9urr8jmq6_p, gm_tplemb9urr8jmq6_i, gm_tplemb9urr8jmq6_s};
const gm_tmpl gm_tplenatqap1hjoj = {1u, gm_tplenatqap1hjoj_p, gm_tplenatqap1hjoj_i, gm_tplenatqap1hjoj_s};
const gm_tmpl gm_tplfb67h0nat3pe = {1u, gm_tplfb67h0nat3pe_p, gm_tplfb67h0nat3pe_i, gm_tplfb67h0nat3pe_s};
const gm_tmpl gm_tplfc7pk3lpk6ih = {2u, gm_tplfc7pk3lpk6ih_p, gm_tplfc7pk3lpk6ih_i, gm_tplfc7pk3lpk6ih_s};
const gm_tmpl gm_tplfjua3t6jsoe6 = {1u, gm_tplfjua3t6jsoe6_p, gm_tplfjua3t6jsoe6_i, gm_tplfjua3t6jsoe6_s};
const gm_tmpl gm_tplfm527r729efa = {1u, gm_tplfm527r729efa_p, gm_tplfm527r729efa_i, gm_tplfm527r729efa_s};
const gm_tmpl gm_tplfsj0kbueolvv = {2u, gm_tplfsj0kbueolvv_p, gm_tplfsj0kbueolvv_i, gm_tplfsj0kbueolvv_s};
const gm_tmpl gm_tplfsk62pc25cdb = {1u, gm_tplfsk62pc25cdb_p, gm_tplfsk62pc25cdb_i, gm_tplfsk62pc25cdb_s};
const gm_tmpl gm_tplgeqcgpvi6n7p = {1u, gm_tplgeqcgpvi6n7p_p, gm_tplgeqcgpvi6n7p_i, gm_tplgeqcgpvi6n7p_s};
const gm_tmpl gm_tplgniq1bprrgpo = {3u, gm_tplgniq1bprrgpo_p, gm_tplgniq1bprrgpo_i, gm_tplgniq1bprrgpo_s};
const gm_tmpl gm_tplgnp9u7qeb3h6 = {2u, gm_tplgnp9u7qeb3h6_p, gm_tplgnp9u7qeb3h6_i, gm_tplgnp9u7qeb3h6_s};
const gm_tmpl gm_tplh8soes50a6ps = {2u, gm_tplh8soes50a6ps_p, gm_tplh8soes50a6ps_i, gm_tplh8soes50a6ps_s};
const gm_tmpl gm_tplhon5g1o0vuqi = {2u, gm_tplhon5g1o0vuqi_p, gm_tplhon5g1o0vuqi_i, gm_tplhon5g1o0vuqi_s};
const gm_tmpl gm_tplhp4k6h527j3k = {3u, gm_tplhp4k6h527j3k_p, gm_tplhp4k6h527j3k_i, gm_tplhp4k6h527j3k_s};
const gm_tmpl gm_tplhrqv5p3pfbh5 = {3u, gm_tplhrqv5p3pfbh5_p, gm_tplhrqv5p3pfbh5_i, gm_tplhrqv5p3pfbh5_s};
const gm_tmpl gm_tplhu5cefj26aau = {1u, gm_tplhu5cefj26aau_p, gm_tplhu5cefj26aau_i, gm_tplhu5cefj26aau_s};
const gm_tmpl gm_tpli2qk88n6tll4 = {1u, gm_tpli2qk88n6tll4_p, gm_tpli2qk88n6tll4_i, gm_tpli2qk88n6tll4_s};
const gm_tmpl gm_tplidajav2hoc6k = {3u, gm_tplidajav2hoc6k_p, gm_tplidajav2hoc6k_i, gm_tplidajav2hoc6k_s};
const gm_tmpl gm_tplidcjkf79g8le = {1u, gm_tplidcjkf79g8le_p, gm_tplidcjkf79g8le_i, gm_tplidcjkf79g8le_s};
const gm_tmpl gm_tplidl0tsmrpak6 = {1u, gm_tplidl0tsmrpak6_p, gm_tplidl0tsmrpak6_i, gm_tplidl0tsmrpak6_s};
const gm_tmpl gm_tplims1qainr636 = {1u, gm_tplims1qainr636_p, gm_tplims1qainr636_i, gm_tplims1qainr636_s};
const gm_tmpl gm_tpliq0iop4ulk1g = {2u, gm_tpliq0iop4ulk1g_p, gm_tpliq0iop4ulk1g_i, gm_tpliq0iop4ulk1g_s};
const gm_tmpl gm_tplj16n1o03849r = {3u, gm_tplj16n1o03849r_p, gm_tplj16n1o03849r_i, gm_tplj16n1o03849r_s};
const gm_tmpl gm_tplj6ss1j7sgouf = {1u, gm_tplj6ss1j7sgouf_p, gm_tplj6ss1j7sgouf_i, gm_tplj6ss1j7sgouf_s};
const gm_tmpl gm_tpljrnhpq6u2o61 = {2u, gm_tpljrnhpq6u2o61_p, gm_tpljrnhpq6u2o61_i, gm_tpljrnhpq6u2o61_s};
const gm_tmpl gm_tpljt2av4h7c132 = {1u, gm_tpljt2av4h7c132_p, gm_tpljt2av4h7c132_i, gm_tpljt2av4h7c132_s};
const gm_tmpl gm_tpljv32on6ui3vn = {3u, gm_tpljv32on6ui3vn_p, gm_tpljv32on6ui3vn_i, gm_tpljv32on6ui3vn_s};
const gm_tmpl gm_tplk3nkr2eh6don = {1u, gm_tplk3nkr2eh6don_p, gm_tplk3nkr2eh6don_i, gm_tplk3nkr2eh6don_s};
const gm_tmpl gm_tplk83cf3bpuiqb = {1u, gm_tplk83cf3bpuiqb_p, gm_tplk83cf3bpuiqb_i, gm_tplk83cf3bpuiqb_s};
const gm_tmpl gm_tplkfag0fic60vv = {1u, gm_tplkfag0fic60vv_p, gm_tplkfag0fic60vv_i, gm_tplkfag0fic60vv_s};
const gm_tmpl gm_tpllc6r78fq9cl8 = {8u, gm_tpllc6r78fq9cl8_p, gm_tpllc6r78fq9cl8_i, gm_tpllc6r78fq9cl8_s};
const gm_tmpl gm_tpllni7ogbav7ln = {7u, gm_tpllni7ogbav7ln_p, gm_tpllni7ogbav7ln_i, gm_tpllni7ogbav7ln_s};
const gm_tmpl gm_tplm01msh3jahhc = {1u, gm_tplm01msh3jahhc_p, gm_tplm01msh3jahhc_i, gm_tplm01msh3jahhc_s};
const gm_tmpl gm_tplm61d8mlvmepm = {1u, gm_tplm61d8mlvmepm_p, gm_tplm61d8mlvmepm_i, gm_tplm61d8mlvmepm_s};
const gm_tmpl gm_tplmj3d4h2pi7q3 = {4u, gm_tplmj3d4h2pi7q3_p, gm_tplmj3d4h2pi7q3_i, gm_tplmj3d4h2pi7q3_s};
const gm_tmpl gm_tpln54me92nbia5 = {1u, gm_tpln54me92nbia5_p, gm_tpln54me92nbia5_i, gm_tpln54me92nbia5_s};
const gm_tmpl gm_tpln6vfieiab6l5 = {1u, gm_tpln6vfieiab6l5_p, gm_tpln6vfieiab6l5_i, gm_tpln6vfieiab6l5_s};
const gm_tmpl gm_tpln8ual3f7nvfq = {1u, gm_tpln8ual3f7nvfq_p, gm_tpln8ual3f7nvfq_i, gm_tpln8ual3f7nvfq_s};
const gm_tmpl gm_tplne0l0lciidvr = {2u, gm_tplne0l0lciidvr_p, gm_tplne0l0lciidvr_i, gm_tplne0l0lciidvr_s};
const gm_tmpl gm_tplng1u8s5kl5ir = {1u, gm_tplng1u8s5kl5ir_p, gm_tplng1u8s5kl5ir_i, gm_tplng1u8s5kl5ir_s};
const gm_tmpl gm_tplnokap11rv9jr = {1u, gm_tplnokap11rv9jr_p, gm_tplnokap11rv9jr_i, gm_tplnokap11rv9jr_s};
const gm_tmpl gm_tplns4e3al0r331 = {1u, gm_tplns4e3al0r331_p, gm_tplns4e3al0r331_i, gm_tplns4e3al0r331_s};
const gm_tmpl gm_tploc8iqi9f2el1 = {3u, gm_tploc8iqi9f2el1_p, gm_tploc8iqi9f2el1_i, gm_tploc8iqi9f2el1_s};
const gm_tmpl gm_tploh2305pu3svo = {1u, gm_tploh2305pu3svo_p, gm_tploh2305pu3svo_i, gm_tploh2305pu3svo_s};
const gm_tmpl gm_tplorj2ck0ovl7t = {1u, gm_tplorj2ck0ovl7t_p, gm_tplorj2ck0ovl7t_i, gm_tplorj2ck0ovl7t_s};
const gm_tmpl gm_tplosjvq6nju6rc = {2u, gm_tplosjvq6nju6rc_p, gm_tplosjvq6nju6rc_i, gm_tplosjvq6nju6rc_s};
const gm_tmpl gm_tplotost4gd8bha = {2u, gm_tplotost4gd8bha_p, gm_tplotost4gd8bha_i, gm_tplotost4gd8bha_s};
const gm_tmpl gm_tplp3ak0q2gramc = {4u, gm_tplp3ak0q2gramc_p, gm_tplp3ak0q2gramc_i, gm_tplp3ak0q2gramc_s};
const gm_tmpl gm_tplp7srseh4nakh = {4u, gm_tplp7srseh4nakh_p, gm_tplp7srseh4nakh_i, gm_tplp7srseh4nakh_s};
const gm_tmpl gm_tplpf3jtoa0oclt = {2u, gm_tplpf3jtoa0oclt_p, gm_tplpf3jtoa0oclt_i, gm_tplpf3jtoa0oclt_s};
const gm_tmpl gm_tplph8v0nbmofpg = {4u, gm_tplph8v0nbmofpg_p, gm_tplph8v0nbmofpg_i, gm_tplph8v0nbmofpg_s};
const gm_tmpl gm_tplpodff9060oeo = {1u, gm_tplpodff9060oeo_p, gm_tplpodff9060oeo_i, gm_tplpodff9060oeo_s};
const gm_tmpl gm_tplpvh6srii84sj = {1u, gm_tplpvh6srii84sj_p, gm_tplpvh6srii84sj_i, gm_tplpvh6srii84sj_s};
const gm_tmpl gm_tplq74l4dgr0l9g = {1u, gm_tplq74l4dgr0l9g_p, gm_tplq74l4dgr0l9g_i, gm_tplq74l4dgr0l9g_s};
const gm_tmpl gm_tplqf2cda88og0i = {2u, gm_tplqf2cda88og0i_p, gm_tplqf2cda88og0i_i, gm_tplqf2cda88og0i_s};
const gm_tmpl gm_tplqrah664loq9e = {2u, gm_tplqrah664loq9e_p, gm_tplqrah664loq9e_i, gm_tplqrah664loq9e_s};
const gm_tmpl gm_tplqrfpl6ht82bm = {1u, gm_tplqrfpl6ht82bm_p, gm_tplqrfpl6ht82bm_i, gm_tplqrfpl6ht82bm_s};
const gm_tmpl gm_tplr8v2reffjkk5 = {1u, gm_tplr8v2reffjkk5_p, gm_tplr8v2reffjkk5_i, gm_tplr8v2reffjkk5_s};
const gm_tmpl gm_tplrcmh11f2ocju = {1u, gm_tplrcmh11f2ocju_p, gm_tplrcmh11f2ocju_i, gm_tplrcmh11f2ocju_s};
const gm_tmpl gm_tplrcqo0t095bsv = {2u, gm_tplrcqo0t095bsv_p, gm_tplrcqo0t095bsv_i, gm_tplrcqo0t095bsv_s};
const gm_tmpl gm_tplrd8stfk49gik = {1u, gm_tplrd8stfk49gik_p, gm_tplrd8stfk49gik_i, gm_tplrd8stfk49gik_s};
const gm_tmpl gm_tplrfd6gt4ivckl = {2u, gm_tplrfd6gt4ivckl_p, gm_tplrfd6gt4ivckl_i, gm_tplrfd6gt4ivckl_s};
const gm_tmpl gm_tplrumqd89erlgq = {2u, gm_tplrumqd89erlgq_p, gm_tplrumqd89erlgq_i, gm_tplrumqd89erlgq_s};
const gm_tmpl gm_tpls4d220l28nlk = {1u, gm_tpls4d220l28nlk_p, gm_tpls4d220l28nlk_i, gm_tpls4d220l28nlk_s};
const gm_tmpl gm_tpls5b11sf5gq9o = {1u, gm_tpls5b11sf5gq9o_p, gm_tpls5b11sf5gq9o_i, gm_tpls5b11sf5gq9o_s};
const gm_tmpl gm_tplsbqgr9k4itq0 = {1u, gm_tplsbqgr9k4itq0_p, gm_tplsbqgr9k4itq0_i, gm_tplsbqgr9k4itq0_s};
const gm_tmpl gm_tplsdvt6aocmtuo = {1u, gm_tplsdvt6aocmtuo_p, gm_tplsdvt6aocmtuo_i, gm_tplsdvt6aocmtuo_s};
const gm_tmpl gm_tplsg1jhb9vp948 = {2u, gm_tplsg1jhb9vp948_p, gm_tplsg1jhb9vp948_i, gm_tplsg1jhb9vp948_s};
const gm_tmpl gm_tplshqe0v39oc52 = {1u, gm_tplshqe0v39oc52_p, gm_tplshqe0v39oc52_i, gm_tplshqe0v39oc52_s};
const gm_tmpl gm_tplsiiifs0eedvi = {2u, gm_tplsiiifs0eedvi_p, gm_tplsiiifs0eedvi_i, gm_tplsiiifs0eedvi_s};
const gm_tmpl gm_tplsnmu9a7htqov = {1u, gm_tplsnmu9a7htqov_p, gm_tplsnmu9a7htqov_i, gm_tplsnmu9a7htqov_s};
const gm_tmpl gm_tplso3hs27fd4l4 = {5u, gm_tplso3hs27fd4l4_p, gm_tplso3hs27fd4l4_i, gm_tplso3hs27fd4l4_s};
const gm_tmpl gm_tplto3kksb9sot8 = {1u, gm_tplto3kksb9sot8_p, gm_tplto3kksb9sot8_i, gm_tplto3kksb9sot8_s};
const gm_tmpl gm_tpltvrl7dp7h9m1 = {3u, gm_tpltvrl7dp7h9m1_p, gm_tpltvrl7dp7h9m1_i, gm_tpltvrl7dp7h9m1_s};
const gm_tmpl gm_tplu0n2ra1s30o8 = {2u, gm_tplu0n2ra1s30o8_p, gm_tplu0n2ra1s30o8_i, gm_tplu0n2ra1s30o8_s};
const gm_tmpl gm_tpluc8r0n3peqad = {2u, gm_tpluc8r0n3peqad_p, gm_tpluc8r0n3peqad_i, gm_tpluc8r0n3peqad_s};
const gm_tmpl gm_tpludgprff7jihr = {1u, gm_tpludgprff7jihr_p, gm_tpludgprff7jihr_i, gm_tpludgprff7jihr_s};
const gm_tmpl gm_tplut4ib9ov72oe = {1u, gm_tplut4ib9ov72oe_p, gm_tplut4ib9ov72oe_i, gm_tplut4ib9ov72oe_s};
const gm_tmpl gm_tplvdf3kbq8rjbi = {2u, gm_tplvdf3kbq8rjbi_p, gm_tplvdf3kbq8rjbi_i, gm_tplvdf3kbq8rjbi_s};
const gm_tmpl gm_tplver5rcnpckae = {1u, gm_tplver5rcnpckae_p, gm_tplver5rcnpckae_i, gm_tplver5rcnpckae_s};
const gm_tmpl gm_tplvh6h6ohtn4gb = {1u, gm_tplvh6h6ohtn4gb_p, gm_tplvh6h6ohtn4gb_i, gm_tplvh6h6ohtn4gb_s};
const gm_tmpl gm_tplvq03d5skib28 = {1u, gm_tplvq03d5skib28_p, gm_tplvq03d5skib28_i, gm_tplvq03d5skib28_s};
const gm_tmpl gm_tplvqa9kv7qt4oc = {7u, gm_tplvqa9kv7qt4oc_p, gm_tplvqa9kv7qt4oc_i, gm_tplvqa9kv7qt4oc_s};
const gm_tmpl gm_tplvvic2bq8a97l = {2u, gm_tplvvic2bq8a97l_p, gm_tplvvic2bq8a97l_i, gm_tplvvic2bq8a97l_s};
const gm_tmpl_piece gm_tpl005eoei82778_p[] = {{gm_sluiboi2c0d5n, 57}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl016q9eabhmjs_p[] = {{gm_su66bdcms0hot, 27}, {gm_shtvnkmjp804q, 22}, {gm_s46nbb0pg1qp3, 35}, {gm_sqhqlj2oc6h5k, 19}, {gm_s2cartb32o2of, 9}, {gm_slp60pbhoot2j, 14}, {gm_s4odmq2thgja3, 38}, {gm_sg5gdnrith2i6, 2}, {gm_sgei68hmngev0, 5}};
const gm_tmpl_piece gm_tpl083ga8282tol_p[] = {{gm_svirf1u8t89n0, 46}, {gm_sp02qqgucmpt7, 2}, {gm_s6sv4vhunlp6l, 8}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl149k5asebpko_p[] = {{gm_skhcthij717g7, 10}, {gm_s5r5k5b2k7bru, 19}};
const gm_tmpl_piece gm_tpl1f7c1o805fpf_p[] = {{gm_smooaouqmm8dj, 1}, {gm_sgdk0atob5av0, 5}};
const gm_tmpl_piece gm_tpl1gtefnja08ps_p[] = {{gm_sc103nruhmor7, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl1jgrbdjt2sm3_p[] = {{gm_s80t4sc5bf88n, 81}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl1o2hk14gjjj0_p[] = {{gm_s0ghv8aql4j5t, 18}, {gm_s9co2b6h6nhos, 15}};
const gm_tmpl_piece gm_tpl1u3j3qlmtjj2_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s0pi0emdqd3vb, 1}, {gm_s0pi0emdqd3vb, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl2d7ij9b2sa2u_p[] = {{gm_s66fbu3uhl900, 19}, {gm_s3qu37je1jc8f, 45}};
const gm_tmpl_piece gm_tpl2qal2i0dmdum_p[] = {{gm_saiq60vdu8ckv, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl31lgghh3mal3_p[] = {{gm_s1bpuqd44lur7, 6}, {gm_sg5gdnrith2i6, 2}, {gm_s0m0qaokk51g0, 3}, {gm_snkldl7hr4htt, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpl3melp777ubs8_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sh0j2ggs1vvoa, 1}};
const gm_tmpl_piece gm_tpl3n4tjpl0d8tk_p[] = {{gm_ssqijaiieh11m, 96}, {gm_s2q18esn6v4q4, 16}};
const gm_tmpl_piece gm_tpl3tkekujl97kv_p[] = {{gm_s1tqe3mtj6vb1, 7}, {gm_s8kr43nig4sns, 7}};
const gm_tmpl_piece gm_tpl3ttr7njhqa54_p[] = {{gm_s7ipvt5onv6ht, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl44cjgoji4tlu_p[] = {{gm_sc21u906vi2gp, 71}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl45q9srugpqts_p[] = {{gm_sq2v6p3m3a5jn, 25}, {gm_s4u2145rj38av, 22}};
const gm_tmpl_piece gm_tpl4l75up1u8gpg_p[] = {{gm_skuscavdu74bi, 27}, {gm_spahjd22mjgtd, 26}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tpl4mli0f9rjihf_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_scrnhm4ha22vj, 17}, {gm_sq4jcg2uujqmj, 15}, {gm_sfm9elkq6bn2e, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5cnv021ebod7_p[] = {{gm_st943craifob3, 30}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpl5i8vi7ph4hfi_p[] = {{gm_s8a7jvbqoerpn, 20}, {gm_se47039ecu2b8, 9}, {gm_sikpqtja8pqpv, 2}};
const gm_tmpl_piece gm_tpl5jb9rn2u95g6_p[] = {{gm_siamquc19uikr, 1}, {gm_so77ks9ivg559, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpl5ncc9ksm4v9s_p[] = {{gm_s885vckaljhqv, 2}, {gm_sh7nnj9mbol9t, 5}};
const gm_tmpl_piece gm_tpl5vbp9fc0mpc1_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s7mmjn8cgbhv8, 66}};
const gm_tmpl_piece gm_tpl6fm59pne5ng7_p[] = {{gm_smooaouqmm8dj, 1}, {gm_se1krm9tn2oaa, 2}};
const gm_tmpl_piece gm_tpl6jo4mmkdq2l1_p[] = {{gm_sq9i3vfk7nqs8, 9}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpl6q4b2p6tude6_p[] = {{gm_shakeh6dfb84i, 16}, {gm_sf4qi8ut6u3p1, 4}};
const gm_tmpl_piece gm_tpl6vfpiq020ehi_p[] = {{gm_sf46mekb18qm8, 13}, {gm_s3rph20cdvn0u, 15}, {gm_sv150rl18b4qa, 3}};
const gm_tmpl_piece gm_tpl79dl5q8ggblg_p[] = {{gm_so5p8rnf116kd, 33}, {gm_s3e6r026sk2rt, 10}};
const gm_tmpl_piece gm_tpl7b1ibjg22p4i_p[] = {{gm_sltjg0sbhbo73, 12}, {gm_s4k57chtk2mkc, 87}};
const gm_tmpl_piece gm_tpl7ccc6t8gfo85_p[] = {{gm_s48iukd74s6c6, 21}, {gm_sk754mj3p1el6, 1}, {gm_s6jlko9gsl7im, 25}, {gm_skn9hk67h347k, 7}};
const gm_tmpl_piece gm_tpl7hvv6i3t3o0k_p[] = {{gm_s1e7k26kdaoj3, 30}, {gm_s23t712hkqlmp, 4}, {gm_sh8l62ma11hq5, 69}};
const gm_tmpl_piece gm_tpl80avf3gokjno_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s0j2j9kdc2obh, 16}, {gm_s0mph2pjoa3np, 16}, {gm_sjnkguo0atpm5, 2}};
const gm_tmpl_piece gm_tpl86cip41cbf58_p[] = {{gm_snh0sl2cdagdn, 12}, {gm_s1isj7vodtbvg, 36}};
const gm_tmpl_piece gm_tpl91b7sjgnmine_p[] = {{gm_sn5sjb95plsev, 26}, {gm_sh4ufq9bak51r, 12}, {gm_s9kj8vgi6430a, 5}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tpl9d1siq0c9pir_p[] = {{gm_s0doambt0iqhe, 3}, {gm_s2cuflhqkkuaq, 1}};
const gm_tmpl_piece gm_tpl9jpnn57fadge_p[] = {{gm_sq2ocipds96aa, 18}, {gm_snp7ikulihr3k, 3}, {gm_sqnf6qh8bibsu, 17}};
const gm_tmpl_piece gm_tpl9s09hqjpb581_p[] = {{gm_skbblqa84g6pp, 56}, {gm_s967vts9f19o3, 10}, {gm_stbjrsoqc456r, 11}, {gm_snvodad5t43r7, 10}, {gm_s967vts9f19o3, 10}, {gm_stbjrsoqc456r, 11}, {gm_si6sr5gqkcui7, 5}};
const gm_tmpl_piece gm_tpl9va1ubk8bean_p[] = {{gm_s4gh6uvc8i8um, 23}, {gm_s9tnrhv72lohp, 7}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplagt25ql42kpb_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sebojpbfjfgaf, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplaljstchd88ft_p[] = {{gm_suvmqfnqnlfkp, 35}, {gm_s0m0qaokk51g0, 3}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplaoj5r4tauejk_p[] = {{gm_s6clc0pmaeksj, 17}, {gm_s8m850dccae8f, 87}};
const gm_tmpl_piece gm_tplarvc5ebbsegd_p[] = {{gm_sjtmb379rteji, 24}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplav8bdvvt8rem_p[] = {{gm_s9pqiujjjjsta, 54}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplb65vbfi8ip90_p[] = {{gm_srge7749e05uu, 15}, {gm_sbmip2b8id5kt, 3}, {gm_s962rkbeukuts, 3}};
const gm_tmpl_piece gm_tplbk0b4mqvvcga_p[] = {{gm_snvn3bog96650, 21}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplbmf4neusqbo5_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s39mljh669qgl, 1}, {gm_slgmqgkioa4u6, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplbnt69qpq91i8_p[] = {{gm_s1tqe3mtj6vb1, 7}, {gm_skiv4voi8bqij, 19}};
const gm_tmpl_piece gm_tplc0jhs849b438_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_snqevmbeuqcmu, 9}};
const gm_tmpl_piece gm_tplc3kt858jk6jp_p[] = {{gm_srne5d503fcjg, 4}, {gm_s7atji10aaq5k, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplc5cre0uqposd_p[] = {{gm_s68rktnu8slfa, 24}, {gm_sg5gdnrith2i6, 2}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplc6hhdd7vcmvk_p[] = {{gm_sgmhc3klfmn46, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplc9tn3pkjdpf4_p[] = {{gm_st5bsv3b3beg9, 21}, {gm_sueo2nge7h013, 13}, {gm_subcm6amchfvv, 4}};
const gm_tmpl_piece gm_tplckqdtjm5kt6s_p[] = {{gm_sg2vbd3ovv0d3, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplctspgtksm35f_p[] = {{gm_s885vckaljhqv, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplcudcaj1iluqd_p[] = {{gm_smooaouqmm8dj, 1}, {gm_spmkn6krbjnjh, 9}, {gm_shnpduonp99d0, 11}};
const gm_tmpl_piece gm_tpldd3nb0v6hrk4_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_sgankvlme129s, 2}, {gm_so514oj5nbhcu, 1}};
const gm_tmpl_piece gm_tpldofkl5m8hqug_p[] = {{gm_slq58vfha8k9h, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpldvbj2judb6g5_p[] = {{gm_som0q53jqvjh3, 4}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tple7msnncsq0hr_p[] = {{gm_s03c24qg7i06q, 12}, {gm_sqdfr4k3vea5p, 3}, {gm_s00989rdgst9u, 19}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpleb7ph7fjnlbm_p[] = {{gm_sqc2or5f1575b, 30}, {gm_sg5gdnrith2i6, 2}, {gm_sqvepl1893o5g, 2}};
const gm_tmpl_piece gm_tplel5vi27dtinh_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s78hhb68gttgj, 61}, {gm_si4grd8l1q18d, 20}};
const gm_tmpl_piece gm_tplesi2enviniss_p[] = {{gm_sauf6ibu7mnba, 4}, {gm_s3e9133b3pasn, 2}, {gm_sp4skfj2bn2ut, 6}, {gm_sujipgkhb2fih, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplf9q60in6m019_p[] = {{gm_s16mf4cvajh59, 12}, {gm_s75m3dt9015lh, 14}, {gm_stddp43pjd9r1, 50}};
const gm_tmpl_piece gm_tplfjua3t6jsoe6_p[] = {{gm_sjkj5g78lejrj, 3}, {gm_s26crtotu14pn, 2}};
const gm_tmpl_piece gm_tplfsstr25ojml5_p[] = {{gm_s66fbu3uhl900, 19}, {gm_secneq49c8dtf, 35}};
const gm_tmpl_piece gm_tplftchh41b473r_p[] = {{gm_sd9ri1vmgds82, 8}, {gm_svth7kg659g2i, 12}, {gm_s6m55kvvtug5k, 11}, {gm_sg5gdnrith2i6, 2}, {gm_sbtq9nj91tefv, 9}, {gm_sgfqei77bsia8, 3}, {gm_s3loluab89lqt, 10}, {gm_snukl6jqep6jf, 3}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplfv85d3oogq60_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s4m9nol66dh0a, 24}};
const gm_tmpl_piece gm_tplge7tbn4tc243_p[] = {{gm_ss1tfcodfeqeu, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplgqr018o660ue_p[] = {{gm_s7ilf06vf0fi1, 21}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplgrl6a3b983mi_p[] = {{gm_secrjke11f3ph, 12}, {gm_sp45k690j55rb, 329}, {gm_s0l75mf1mte37, 69}, {gm_stghmvb237pbc, 67}, {gm_s07kn8g6i6s3s, 26}, {gm_sh98n1rjca3dc, 129}};
const gm_tmpl_piece gm_tplhksbien67lqe_p[] = {{gm_s1spbnihet3ou, 24}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplhphg08jcb4qr_p[] = {{gm_s1smed2pig5ts, 34}, {gm_sb7hastj3mkf0, 35}};
const gm_tmpl_piece gm_tplhtbs9350pjmq_p[] = {{gm_s1bpuqd44lur7, 6}, {gm_shtrdthev5fjn, 13}, {gm_s0m0qaokk51g0, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpli0tmonaamd45_p[] = {{gm_s0m9d22aen6f8, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplijibrlknrr0j_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sdib10lkj65nm, 44}};
const gm_tmpl_piece gm_tplir6i0jod9ogg_p[] = {{gm_s981alge1qqf2, 30}, {gm_st68urebqr4l9, 7}, {gm_s3e9133b3pasn, 2}, {gm_sp4skfj2bn2ut, 6}, {gm_sl3q52ep6aa53, 1}, {gm_sodbre2f09jq7, 9}};
const gm_tmpl_piece gm_tplj0vaqlfn7orc_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s4jh2uktkqkro, 21}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplj8iadiucj6so_p[] = {{gm_src0qvon2jl38, 27}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljdnrgbsps94k_p[] = {{gm_sdark9dtsgt1q, 40}, {gm_sog9gpimub31i, 6}, {gm_sr8dujibvqj2g, 81}};
const gm_tmpl_piece gm_tpljm6mn1j3nrs6_p[] = {{gm_sb54ui2amic32, 1}, {gm_sdpl6uk3q4cch, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpljrnhpq6u2o61_p[] = {{gm_s437q2hupict9, 16}, {gm_sh92psivi881g, 19}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplkaran1m5lpqm_p[] = {{gm_stm8v8ngvll3q, 15}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplkp06s34ois53_p[] = {{gm_sltjg0sbhbo73, 12}, {gm_skrdl5pdcve8g, 42}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplkpmnsso79v4r_p[] = {{gm_sc4r4l9k6f577, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplkte26oe5429d_p[] = {{gm_sgaj4glha8q4e, 2}, {gm_sm5be4659ulci, 1}};
const gm_tmpl_piece gm_tplkun0h8smcrq9_p[] = {{gm_sj3ehailc2pgo, 51}, {gm_sp3k6emq42nh4, 9}};
const gm_tmpl_piece gm_tplkvqpieru7v5v_p[] = {{gm_stmsadvf54k73, 2}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpllinpkb0ktkcf_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}, {gm_soiad5r9c65ru, 36}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tpllovel7a2ips1_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sfhcr4tad3e77, 84}, {gm_s512m3mlvu0cv, 105}};
const gm_tmpl_piece gm_tplm3qlt5n96af0_p[] = {{gm_svsf0pu3t8u6m, 6}, {gm_s3p0rbs9hc3lg, 1}, {gm_sp02qqgucmpt7, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplmghq7vvcvnvi_p[] = {{gm_srcl5693p5ru5, 16}, {gm_sma6ellkcmke6, 25}};
const gm_tmpl_piece gm_tplmrpf5m9qkka0_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_svutc5hf6cgiv, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpln2j7s58m8uan_p[] = {{gm_sktf16uersaon, 8}, {gm_s3p0rbs9hc3lg, 1}, {gm_sr4qbrk6tlgaa, 0}, {gm_srefpimq1sas7, 3}, {gm_sno069vrt5g9q, 3}, {gm_s6t4r831mukdr, 2}};
const gm_tmpl_piece gm_tpln8ctpo9hror7_p[] = {{gm_s1af5e7vkvjv9, 7}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplneb8585d50a4_p[] = {{gm_s51lfi73niqcd, 61}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplnjctn3dh4uh8_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s3p0rbs9hc3lg, 1}, {gm_sjfdnh735o7f8, 4}, {gm_srv4dcfccuset, 2}, {gm_s22tv9c5r20tl, 3}, {gm_sd77rk00a5btd, 8}, {gm_sao4mumvadoct, 3}, {gm_s66b184memqnd, 3}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplnqad0r40bfej_p[] = {{gm_s1bpuqd44lur7, 6}, {gm_sd2mrmucl6ngt, 6}};
const gm_tmpl_piece gm_tplntci9ovg2hdj_p[] = {{gm_svsf0pu3t8u6m, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplnv17naljkeai_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sjnv3p8t49clu, 8}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplo8vr0jo68llo_p[] = {{gm_sgfbh9novfe35, 6}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplod1bbc3c9s5j_p[] = {{gm_s03c24qg7i06q, 12}, {gm_sr23o038u76nd, 12}, {gm_sp7cdd0n91vli, 7}, {gm_spaa4sseck2fg, 44}};
const gm_tmpl_piece gm_tplodcipjau6eqr_p[] = {{gm_so9fi6r28770a, 2}, {gm_s08dcqdp58r5f, 2}, {gm_s6ocl6n3lno8m, 7}};
const gm_tmpl_piece gm_tplof36cm9vqs8e_p[] = {{gm_sk09uplg1v4qc, 15}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_sg5gdnrith2i6, 2}, {gm_s4a980fahtblo, 2}};
const gm_tmpl_piece gm_tplpfavv7btb1m5_p[] = {{gm_sns1hl83hdlcn, 4}, {gm_svnpflkpvd513, 4}, {gm_siscc5ella8ma, 3}};
const gm_tmpl_piece gm_tplplkqcb01ocrd_p[] = {{gm_s8kki44ucv73v, 10}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplpnk24geo6qd8_p[] = {{gm_si7fe9i76cdgb, 12}, {gm_sr4qbrk6tlgaa, 0}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplppejvmdhpinm_p[] = {{gm_som0q53jqvjh3, 4}, {gm_su4k3egqpe4el, 23}, {gm_sg5gdnrith2i6, 2}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplptgaia3s19c9_p[] = {{gm_sqa29afvhov50, 5}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplq7kai16vns6p_p[] = {{gm_s34hhp1ucrags, 11}, {gm_shi7nidbc64qf, 3}, {gm_sao4mumvadoct, 3}, {gm_spod3tmkh25up, 1}};
const gm_tmpl_piece gm_tplqbm80mnhskta_p[] = {{gm_som0q53jqvjh3, 4}, {gm_s87ihcal2vicq, 9}, {gm_smooaouqmm8dj, 1}, {gm_snr5o5tak6405, 3}};
const gm_tmpl_piece gm_tplqjfk6t5rn06e_p[] = {{gm_shmdne5cle16i, 7}, {gm_sl3q52ep6aa53, 1}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplqqp2n2j62fgo_p[] = {{gm_som0q53jqvjh3, 4}, {gm_smooaouqmm8dj, 1}, {gm_sqne04cli71t5, 29}};
const gm_tmpl_piece gm_tplqtueduh1r3n9_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_s8b49h6svih4r, 81}, {gm_skl3cimaihkgu, 25}, {gm_skl8iadfmm1va, 43}, {gm_sq05ai6ts8qlk, 16}};
const gm_tmpl_piece gm_tplrp4haaemeqja_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_s2u5posfkbgnq, 1}, {gm_s2u5posfkbgnq, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplrumqd89erlgq_p[] = {{gm_som0q53jqvjh3, 4}, {gm_sr1v242f7rml9, 9}, {gm_spgg3ntgofsmk, 46}};
const gm_tmpl_piece gm_tplrveq8m992ml7_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_snukl6jqep6jf, 3}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpls7s61lfbg9l6_p[] = {{gm_s5lqhiu2bn6of, 7}, {gm_sl23n0qkt3j4u, 27}};
const gm_tmpl_piece gm_tplsogg2sp0m9p9_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_st3ja0nqi37bv, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplspgpn4qu6rd4_p[] = {{gm_shbtdicfd8lcc, 11}, {gm_srhs1fn12neea, 32}};
const gm_tmpl_piece gm_tplss5b4q9est2j_p[] = {{gm_su66bdcms0hot, 27}, {gm_shtvnkmjp804q, 22}, {gm_sjh6cl9hs66k6, 36}, {gm_sqhqlj2oc6h5k, 19}, {gm_s2cartb32o2of, 9}, {gm_slp60pbhoot2j, 14}, {gm_svl5ddjf64ul7, 17}, {gm_s3hb2q98sfsao, 4}};
const gm_tmpl_piece gm_tplt1lu36t604pk_p[] = {{gm_s66ph0gfa95db, 13}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tplt1qet9kkgdjv_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_smooaouqmm8dj, 1}, {gm_sk754mj3p1el6, 1}, {gm_sa5kad76tohle, 2}};
const gm_tmpl_piece gm_tplt320ru9bfpdd_p[] = {{gm_shhugap3t1rkg, 40}, {gm_s87h4fof1n9ou, 10}};
const gm_tmpl_piece gm_tplthb0oue219bq_p[] = {{gm_sr4qbrk6tlgaa, 0}, {gm_seccpktgmrevt, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpltktipp7m43tk_p[] = {{gm_s1tdqlhdsnu5l, 13}, {gm_s8q575q0mjt4k, 5}, {gm_s3e9133b3pasn, 2}, {gm_s332n2u4obj9h, 48}};
const gm_tmpl_piece gm_tpltm9r5n97je13_p[] = {{gm_s6vmoui2ivq06, 9}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tpltue438lnncbq_p[] = {{gm_s0iditmthmvpu, 20}, {gm_sjm54r6h90i7e, 62}};
const gm_tmpl_piece gm_tplu3lqf0bugia3_p[] = {{gm_s02aodrl2fpra, 11}, {gm_s7nnecs6i9eki, 40}};
const gm_tmpl_piece gm_tplubod389iot6h_p[] = {{gm_sbu7knoujlojo, 55}, {gm_sfm9elkq6bn2e, 1}};
const gm_tmpl_piece gm_tpluc9sbr66n218_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_ssr6vk8erbj18, 12}, {gm_sv3gqbo7rudsj, 12}, {gm_s35u3nlsc2qa0, 26}};
const gm_tmpl_piece gm_tpludqpd0ngjfu6_p[] = {{gm_s1tqe3mtj6vb1, 7}, {gm_srefpimq1sas7, 3}, {gm_s77fi68iu5q6n, 4}};
const gm_tmpl_piece gm_tpluduaa40ad285_p[] = {{gm_siamquc19uikr, 1}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplup0bf5d2eopf_p[] = {{gm_st547kc8a6rg5, 15}, {gm_ssjhh9bdn23jf, 16}};
const gm_tmpl_piece gm_tplutqqv99j7af9_p[] = {{gm_sjgjjqhek1h0r, 16}, {gm_sg5gdnrith2i6, 2}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplv1i7e9gejv6a_p[] = {{gm_smooaouqmm8dj, 1}, {gm_svhavo13qha5k, 3}, {gm_s1asl1e1tvb0k, 1}, {gm_s9tdiht68h68o, 3}, {gm_s1asl1e1tvb0k, 1}};
const gm_tmpl_piece gm_tplvflfleui9qjm_p[] = {{gm_so9fi6r28770a, 2}, {gm_slvvpj912a5bg, 3}};
const gm_tmpl_piece gm_tplviqo6u6r0sr3_p[] = {{gm_smooaouqmm8dj, 1}, {gm_sq3jr80otu7tj, 2}, {gm_sr4qbrk6tlgaa, 0}};
const gm_tmpl_piece gm_tplvuahs93lrft8_p[] = {{gm_sfm9elkq6bn2e, 1}, {gm_sj36eemfvep3a, 55}, {gm_svbftsm94r0bv, 6}};
const gm_tmpl_piece gm_tplvvic2bq8a97l_p[] = {{gm_sicq1bvp13t5d, 22}, {gm_s58ndvsqjhesf, 5}, {gm_s98a5ud3vqhvr, 84}};
const gm_type gm_tybqb4gb1d92 = {.size = 2, .align = 1, .name = "BinOp", .kind = GM_K_UNION, .nvariants = 14, .variants = gm_tybqb4gb1d92_v, .tag_offset = 0, .payload_offset = 1, .tag_size = 1, .bits = 8, .tag_signed = false};
const gm_type gm_tybqb4gb1d92;
const gm_type gm_tylv5i3f25jk = {.size = 1, .align = 1, .name = "UnOp", .kind = GM_K_UNION, .nvariants = 3, .variants = gm_tylv5i3f25jk_v, .tag_offset = 0, .payload_offset = 0, .tag_size = 1, .bits = 8, .tag_signed = false};
const gm_type gm_tylv5i3f25jk;
const gm_variant gm_tycmo75g2ssd_v[] = {{"IntWiden", 0, NULL}, {"FloatWiden", 1, NULL}, {"WrapOptional", 2, NULL}, {"WrapOk", 3, NULL}, {"LiftErr", 4, &gm_ty467d5cm1d5}, {"Spread", 5, NULL}, {"SpreadErr", 6, NULL}, {"FromNever", 7, NULL}, {"PtrToPtr", 8, NULL}, {"ArrayPtrToSlice", 9, NULL}, {"TupleRename", 10, NULL}, {"FnToPtr", 11, NULL}, {"FnPtrWiden", 12, NULL}, {"InOptional", 13, NULL}, {"Unresolved", 14, NULL}};
const gm_variant gm_tytje7cegoml_v[] = {{"Read", 0, NULL}, {"ClockNow", 1, NULL}, {"ClockWall", 2, NULL}, {"Sleep", 3, NULL}, {"RandFill", 4, NULL}, {"FsOpen", 5, NULL}, {"FsClose", 6, NULL}, {"FsRead", 7, NULL}, {"FsWrite", 8, NULL}, {"FsSeek", 9, NULL}, {"FsStat", 10, NULL}, {"FsRemove", 11, NULL}, {"FsRename", 12, NULL}, {"FsMakeDir", 13, NULL}, {"FsRemoveDir", 14, NULL}, {"FsOpenDir", 15, NULL}, {"FsNextEntry", 16, NULL}, {"FsCloseDir", 17, NULL}, {"FsLstat", 18, NULL}, {"FsTruncate", 19, NULL}, {"FsSync", 20, NULL}, {"FsCwd", 21, NULL}, {"FsCanonical", 22, NULL}, {"FsReadLink", 23, NULL}, {"FsSymlink", 24, NULL}, {"FsSetMode", 25, NULL}, {"FsSetModified", 26, NULL}, {"NetConnect", 27, NULL}, {"NetListen", 28, NULL}, {"NetLocalPort", 29, NULL}, {"NetAccept", 30, NULL}, {"NetSend", 31, NULL}, {"NetRecv", 32, NULL}, {"NetClose", 33, NULL}, {"NetShutdown", 34, NULL}, {"NetSetTimeouts", 35, NULL}, {"NetPeer", 36, NULL}, {"ProcLaunch", 37, NULL}, {"ProcWriteIn", 38, NULL}, {"ProcCloseIn", 39, NULL}, {"ProcReadOut", 40, NULL}, {"ProcWait", 41, NULL}, {"ProcKill", 42, NULL}, {"ProcTryWait", 43, NULL}, {"EnvArgs", 44, NULL}, {"EnvVar", 45, NULL}, {"EnvExit", 46, NULL}, {"ThreadSpawn", 47, NULL}, {"ThreadJoin", 48, NULL}, {"ThreadDetach", 49, NULL}, {"ThreadYield", 50, NULL}, {"FutexWait", 51, NULL}, {"FutexWake", 52, NULL}, {"CpuCount", 53, NULL}, {"SysWrite", 54, NULL}, {"TermSize", 55, NULL}};
const uint32_t gm_tpl07mnbdjjl9l9_i[] = {0u, 1u};
const uint32_t gm_tpl086m1ajg247c_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl0gp8c85b2lf5_i[] = {0u};
const uint32_t gm_tpl150n44984e0j_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl16elqfq3d1nr_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl1c0b1s109fa4_i[] = {0u, 1u};
const uint32_t gm_tpl1f7c1o805fpf_i[] = {0u};
const uint32_t gm_tpl1pfe6dsac6dr_i[] = {0u};
const uint32_t gm_tpl29spsi1atllj_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl2kgmgv2ueqo4_i[] = {0u, 1u};
const uint32_t gm_tpl2lqr5lnbpsvm_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl2uf0gbqi8flv_i[] = {0u, 1u};
const uint32_t gm_tpl328oas8hh4jg_i[] = {0u, 1u};
const uint32_t gm_tpl355ags9581ob_i[] = {0u, 1u};
const uint32_t gm_tpl3t5edr01qp5c_i[] = {0u, 1u};
const uint32_t gm_tpl409di1gnsfit_i[] = {0u, 1u};
const uint32_t gm_tpl44cjgoji4tlu_i[] = {0u};
const uint32_t gm_tpl499l2fj2qs8e_i[] = {0u};
const uint32_t gm_tpl4bpbmadpmu1i_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl4i05ieg4a32v_i[] = {0u, 1u};
const uint32_t gm_tpl4js09etrrdbl_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl4tk9leh8nue4_i[] = {0u, 1u};
const uint32_t gm_tpl5ncc9ksm4v9s_i[] = {0u};
const uint32_t gm_tpl5pcqlvivvo1s_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl5q9oi9aqgs43_i[] = {0u};
const uint32_t gm_tpl5utcgga3g5km_i[] = {0u, 1u};
const uint32_t gm_tpl64qrh372lslh_i[] = {0u, 1u, 2u};
const uint32_t gm_tpl6boglt2rkmh4_i[] = {0u};
const uint32_t gm_tpl729pobd112ab_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpl7hvv6i3t3o0k_i[] = {0u, 1u};
const uint32_t gm_tpl88ij4e6nvk4u_i[] = {0u};
const uint32_t gm_tpl97n87h3pcva1_i[] = {0u};
const uint32_t gm_tpl9900stiqclaj_i[] = {0u};
const uint32_t gm_tpl9bim66fl3b37_i[] = {0u, 1u};
const uint32_t gm_tpl9e18q8to9md2_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpla8nvlakostko_i[] = {0u};
const uint32_t gm_tplacb81m1n6g9e_i[] = {0u, 1u};
const uint32_t gm_tplad75mid9f0qe_i[] = {0u};
const uint32_t gm_tplav8bdvvt8rem_i[] = {0u};
const uint32_t gm_tplb05kqqtmbu7v_i[] = {0u, 1u, 2u};
const uint32_t gm_tplb86aokjj8d2b_i[] = {0u};
const uint32_t gm_tplbo073da84pkc_i[] = {0u, 1u, 2u};
const uint32_t gm_tplbog2sc0rf3ot_i[] = {0u};
const uint32_t gm_tplcd4gbvjrie6h_i[] = {0u};
const uint32_t gm_tplceemmmm7iuq6_i[] = {0u, 1u};
const uint32_t gm_tplch6j1o92ejeu_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplck20jih4okbk_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u};
const uint32_t gm_tplcpp8u5i709mj_i[] = {0u, 1u, 2u};
const uint32_t gm_tplcpt7hf5iscqd_i[] = {0u};
const uint32_t gm_tplcsb5vnabjejk_i[] = {0u};
const uint32_t gm_tpldftt3jdrahlt_i[] = {0u, 1u};
const uint32_t gm_tpldhmlf1n8qcdi_i[] = {0u, 1u, 2u};
const uint32_t gm_tpldrlq7uo0cbrm_i[] = {0u};
const uint32_t gm_tpldtv4ooqtkvgm_i[] = {0u};
const uint32_t gm_tple6e96jcr39fk_i[] = {0u, 1u};
const uint32_t gm_tple6jpca094i2j_i[] = {0u, 1u};
const uint32_t gm_tpleiobdo4rm4hs_i[] = {0u, 1u};
const uint32_t gm_tpleiompgmn2730_i[] = {0u};
const uint32_t gm_tplenfl394nrin3_i[] = {0u, 1u};
const uint32_t gm_tpleo7934k1qvrc_i[] = {0u, 1u};
const uint32_t gm_tplf2ivserdf4ic_i[] = {0u, 1u};
const uint32_t gm_tplf3c2iulsht2e_i[] = {0u};
const uint32_t gm_tplfe53mjoakni4_i[] = {0u};
const uint32_t gm_tplff85tslj1ph5_i[] = {0u};
const uint32_t gm_tplfr9bfp6t7vb7_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 11u, 12u, 13u};
const uint32_t gm_tplfsrd1mgov7nd_i[] = {0u, 1u, 2u};
const uint32_t gm_tplfv85d3oogq60_i[] = {0u};
const uint32_t gm_tplg05c24rh8peq_i[] = {0u};
const uint32_t gm_tplgeqcgpvi6n7p_i[] = {0u};
const uint32_t gm_tplgqr018o660ue_i[] = {0u};
const uint32_t gm_tplgrl6a3b983mi_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tplgt6vkfjdh8cd_i[] = {0u};
const uint32_t gm_tplhrko1gs9n6tk_i[] = {0u};
const uint32_t gm_tpli824iv2hf4o6_i[] = {0u, 1u, 2u, 3u, 4u};
const uint32_t gm_tpliqpvgtpo05sn_i[] = {0u, 1u, 2u};
const uint32_t gm_tpljcgfng3gohsk_i[] = {0u, 1u};
const uint32_t gm_tpljcso3h5g4o29_i[] = {0u};
const uint32_t gm_tplk1keglepka61_i[] = {0u, 1u, 2u};
const uint32_t gm_tplkik9smkp1eb6_i[] = {0u};
const uint32_t gm_tplkqb8bq1vg3ka_i[] = {0u, 1u, 2u};
const uint32_t gm_tplkr4062p8a8bi_i[] = {0u, 1u, 2u};
const uint32_t gm_tplkun0h8smcrq9_i[] = {0u};
const uint32_t gm_tpllaurt6qemv8q_i[] = {0u};
const uint32_t gm_tpllf7nufk7lvkm_i[] = {0u, 1u};
const uint32_t gm_tpllihoeldkkkhv_i[] = {0u};
const uint32_t gm_tpllinpkb0ktkcf_i[] = {0u, 1u, 2u};
const uint32_t gm_tplm1fuloaqnfv4_i[] = {0u, 1u, 2u};
const uint32_t gm_tplmdrqv39apuot_i[] = {0u};
const uint32_t gm_tplmgfdkn914lr7_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplmsb1klg4n6ap_i[] = {0u};
const uint32_t gm_tplmueh9mdvaqub_i[] = {0u};
const uint32_t gm_tpln2i759e19cgt_i[] = {0u};
const uint32_t gm_tplncn0njcasr6v_i[] = {0u, 1u, 2u};
const uint32_t gm_tplnmm43n0jmcod_i[] = {0u};
const uint32_t gm_tplnr3ridveqobn_i[] = {0u};
const uint32_t gm_tplo8vr0jo68llo_i[] = {0u};
const uint32_t gm_tploc41q7b5gurn_i[] = {0u, 1u, 2u};
const uint32_t gm_tploergi022fu92_i[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
const uint32_t gm_tplok9pv33vcsg0_i[] = {0u};
const uint32_t gm_tplokoueqaolfmt_i[] = {0u};
const uint32_t gm_tplomrgvu31uqof_i[] = {0u};
const uint32_t gm_tplp21batijmilu_i[] = {0u, 1u, 2u};
const uint32_t gm_tplp6jg18c6b0t9_i[] = {0u, 1u, 2u};
const uint32_t gm_tplp7gdl2lerimh_i[] = {0u};
const uint32_t gm_tplptk7v9d6qojh_i[] = {0u};
const uint32_t gm_tplq74l4dgr0l9g_i[] = {0u};
const uint32_t gm_tplr2r8ntvc497l_i[] = {0u};
const uint32_t gm_tplr56tn8lpufgs_i[] = {0u, 1u};
const uint32_t gm_tplrcqo0t095bsv_i[] = {0u, 1u};
const uint32_t gm_tplrd8stfk49gik_i[] = {0u};
const uint32_t gm_tplrp7ukmgscavj_i[] = {0u, 1u, 2u};
const uint32_t gm_tplrsu0pn6pbour_i[] = {0u, 1u};
const uint32_t gm_tplru5t7oahrjah_i[] = {0u};
const uint32_t gm_tpls4bcac20qnq6_i[] = {0u};
const uint32_t gm_tplsgoark2bt8qs_i[] = {0u};
const uint32_t gm_tplshqe0v39oc52_i[] = {0u};
const uint32_t gm_tplsleqso6g0tjq_i[] = {0u};
const uint32_t gm_tplso413blsqnmm_i[] = {0u, 1u, 2u};
const uint32_t gm_tpltev7cklsieaq_i[] = {0u, 1u, 2u};
const uint32_t gm_tpltl0rfkesf8ms_i[] = {0u, 1u};
const uint32_t gm_tplu3lqf0bugia3_i[] = {0u};
const uint32_t gm_tplu7gq2cm8aanh_i[] = {0u};
const uint32_t gm_tpluc8r0n3peqad_i[] = {0u, 1u};
const uint32_t gm_tplue2kdcikgcof_i[] = {0u, 1u, 2u, 3u};
const uint32_t gm_tplutqqv99j7af9_i[] = {0u, 1u};
const uint32_t gm_tpluuj281d42vhc_i[] = {0u};
const uint32_t gm_tplv1shkj7l87mc_i[] = {0u};
const uint32_t gm_tplv23k7silrvnp_i[] = {0u};
const uint32_t gm_tplv3jh8gpmh6o5_i[] = {0u};
const uint32_t gm_tplvftnuchaenfj_i[] = {0u};
const uint32_t gm_tplvtbp1lqj0h61_i[] = {0u};
const uint8_t gm_c06gnpbn3ko[7] __attribute__((aligned(1))) = {103,109,95,112,97,116,104};
const uint8_t gm_c0a1q0esc3j[7] __attribute__((aligned(1))) = {103,109,95,112,100,105,114};
const uint8_t gm_c0udbppofak[17] __attribute__((aligned(1))) = {103,109,95,102,114,101,101,95,99,115,116,114,95,108,105,115,116};
const uint8_t gm_c11ie7umuu2[12] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,114,111,111,109};
const uint8_t gm_c18ctuf9q65[50] __attribute__((aligned(1))) = {97,32,112,97,114,97,109,101,116,101,114,32,111,102,32,97,32,102,117,110,99,116,105,111,110,32,116,104,97,116,32,105,116,115,32,98,111,100,121,32,110,101,118,101,114,32,117,115,101,115};
const uint8_t gm_c19scujv4gq[6] __attribute__((aligned(1))) = {115,105,103,110,101,100};
const uint8_t gm_c1gs1htr6f5[30] __attribute__((aligned(1))) = {99,97,115,116,32,99,111,110,118,101,114,116,32,99,111,110,118,101,114,115,105,111,110,32,99,111,101,114,99,101};
const uint8_t gm_c27votd01kk[82] __attribute__((aligned(1))) = {96,105,102,32,118,63,32,61,32,120,32,123,32,118,32,125,32,101,108,115,101,32,123,32,100,32,125,96,32,97,110,100,32,116,104,101,32,108,105,107,101,44,32,119,104,105,99,104,32,97,114,101,32,96,120,32,111,114,32,100,96,32,97,110,100,32,96,120,32,97,110,100,32,118,32,61,62,32,226,128,166,96};
const uint8_t gm_c2dmph3g97f[10] __attribute__((aligned(1))) = {103,109,95,117,54,52,95,100,101,99};
const uint8_t gm_c2nm8vl5t0r[13] __attribute__((aligned(1))) = {103,109,95,102,114,101,101,95,99,115,116,114,115};
const uint8_t gm_c319i0e3eqo[10] __attribute__((aligned(1))) = {103,109,95,102,115,95,115,116,97,116};
const uint8_t gm_c4goc1ap55i[14] __attribute__((aligned(1))) = {103,109,95,119,97,115,105,95,103,101,116,95,115,112};
const uint8_t gm_c4ks66vtedj[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,115,116,111,114,101,95,115,98};
const uint8_t gm_c4qfm55t8rc[3] __attribute__((aligned(1))) = {78,101,116};
const uint8_t gm_c52vg2uusgn[14] __attribute__((aligned(1))) = {101,113,117,97,108,32,101,113,117,97,108,105,116,121};
const uint8_t gm_c5iqs21r3fr[12] __attribute__((aligned(1))) = {103,109,95,108,111,97,100,95,117,105,110,116};
const uint8_t gm_c5jeaalp5hf[6] __attribute__((aligned(1))) = {101,102,102,101,99,116};
const uint8_t gm_c699d0m66pa[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_c6bvd9mta0n[17] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,116,114,97,112,95,110,117,108,108};
const uint8_t gm_c6fgtimd3il[8] __attribute__((aligned(1))) = {99,111,110,116,105,110,117,101};
const uint8_t gm_c6q5kcgglgv[31] __attribute__((aligned(1))) = {108,111,111,112,32,105,116,101,114,97,116,101,32,105,116,101,114,97,116,105,111,110,32,105,116,101,114,97,116,111,114};
const uint8_t gm_c7or9k4326h[15] __attribute__((aligned(1))) = {103,109,95,101,120,97,99,116,95,100,105,103,105,116,115};
const uint8_t gm_c7pp13f04ul[13] __attribute__((aligned(1))) = {103,109,95,102,117,116,101,120,95,119,97,105,116};
const uint8_t gm_c82i6abqvvu[4] __attribute__((aligned(1))) = {101,110,117,109};
const uint8_t gm_c83iqj9frv9[70] __attribute__((aligned(1))) = {97,32,118,97,114,105,97,98,108,101,32,100,101,99,108,97,114,101,100,32,119,105,116,104,32,96,58,61,96,32,116,104,97,116,32,105,115,32,110,101,118,101,114,32,97,115,115,105,103,110,101,100,44,32,115,111,32,96,58,58,96,32,119,111,117,108,100,32,100,111};
const uint8_t gm_c9tgqru7geu[9] __attribute__((aligned(1))) = {103,109,95,112,111,105,115,111,110};
const uint8_t gm_cap2pevs5d7[10] __attribute__((aligned(1))) = {116,101,115,116,32,98,101,110,99,104};
const uint8_t gm_cb2j9mv5q4d[19] __attribute__((aligned(1))) = {112,114,105,110,116,32,102,111,114,109,97,116,32,111,117,116,112,117,116};
const uint8_t gm_cbocru68uam[11] __attribute__((aligned(1))) = {114,111,116,97,116,101,95,108,101,102,116};
const uint8_t gm_ccr8bgokjsb[4] __attribute__((aligned(1))) = {102,105,108,101};
const uint8_t gm_cdh5qiilgrn[13] __attribute__((aligned(1))) = {103,108,111,98,97,108,32,115,116,97,116,105,99};
const uint8_t gm_cec1o7ctjqk[18] __attribute__((aligned(1))) = {99,111,110,115,116,97,110,116,45,99,111,110,100,105,116,105,111,110};
const uint8_t gm_cen8idnq6iv[6] __attribute__((aligned(1))) = {101,112,114,105,110,116};
const uint8_t gm_cepccru8ka8[6] __attribute__((aligned(1))) = {115,116,114,105,110,103};
const uint8_t gm_cer0tkli290[14] __attribute__((aligned(1))) = {103,109,95,119,105,116,104,95,99,108,97,117,115,101};
const uint8_t gm_cfgriii757k[12] __attribute__((aligned(1))) = {103,109,95,116,97,98,108,101,95,103,101,116};
const uint8_t gm_cfql7t1kn72[14] __attribute__((aligned(1))) = {115,116,97,116,105,99,32,105,110,108,105,110,101,32};
const uint8_t gm_cfslp7hoejg[3] __attribute__((aligned(1))) = {102,54,52};
const uint8_t gm_cg7qavecf9k[3] __attribute__((aligned(1))) = {116,114,121};
const uint8_t gm_cgnr7qvm21f[2] __attribute__((aligned(1))) = {105,56};
const uint8_t gm_cgo0j5mc2j5[14] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,120,115,95,108,101,110};
const uint8_t gm_cgsatlrqc4j[3] __attribute__((aligned(1))) = {103,101,116};
const uint8_t gm_ch84rinpa6u[16] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,104,101,99,107,95,102,110};
const uint8_t gm_chhaqbkq203[69] __attribute__((aligned(1))) = {96,105,102,32,99,32,123,32,116,114,117,101,32,125,32,101,108,115,101,32,123,32,102,97,108,115,101,32,125,96,32,97,110,100,32,116,104,101,32,108,105,107,101,44,32,119,104,105,99,104,32,97,114,101,32,96,99,96,32,111,114,32,96,110,111,116,32,99,96};
const uint8_t gm_chlreqb05ro[10] __attribute__((aligned(1))) = {103,109,95,118,97,114,105,97,110,116};
const uint8_t gm_chtdbvfshqk[10] __attribute__((aligned(1))) = {117,116,102,56,95,118,97,108,105,100};
const uint8_t gm_ck4tba8fb12[87] __attribute__((aligned(1))) = {114,117,110,32,60,110,62,32,116,101,115,116,115,32,97,116,32,97,32,116,105,109,101,32,40,100,101,102,97,117,108,116,32,49,59,32,48,58,32,111,110,101,32,112,101,114,32,112,114,111,99,101,115,115,111,114,59,10,116,104,101,32,111,117,116,112,117,116,32,105,115,32,115,116,105,108,108,32,105,110,32,111,114,100,101,114,41};
const uint8_t gm_ckbflbrril1[1] __attribute__((aligned(1))) = {0};
const uint8_t gm_cla0c3sl9rh[14] __attribute__((aligned(1))) = {103,109,95,114,116,95,97,114,103,115,95,99,97,112};
const uint8_t gm_clb2b60g1qs[13] __attribute__((aligned(1))) = {71,73,84,95,87,79,82,75,95,84,82,69,69};
const uint8_t gm_cm8gajkonri[6] __attribute__((aligned(1))) = {83,111,99,107,101,116};
const uint8_t gm_cmfv96v1t2i[15] __attribute__((aligned(1))) = {45,102,110,111,45,109,97,116,104,45,101,114,114,110,111};
const uint8_t gm_cmmh9mimju5[8] __attribute__((aligned(1))) = {99,32,105,110,116,101,114,112};
const uint8_t gm_cn3rr5hh6er[12] __attribute__((aligned(1))) = {103,109,95,119,114,105,116,101,95,101,114,114};
const uint8_t gm_cneg4mucg6o[23] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,99,104,101,99,107,95,115,116,114,95,115,108,105,99,101};
const uint8_t gm_cnghb5p4run[17] __attribute__((aligned(1))) = {103,109,95,102,114,97,109,101,95,111,118,101,114,102,108,111,119};
const uint8_t gm_cnref67dbv2[8] __attribute__((aligned(1))) = {72,97,110,100,108,101,114,115};
const uint8_t gm_cntjgiv42f7[23] __attribute__((aligned(1))) = {95,95,114,101,112,108,95,105,110,112,117,116,32,58,58,32,102,110,40,41,32,123,10};
const uint8_t gm_co4ic684dgr[8] __attribute__((aligned(1))) = {103,109,95,102,105,98,101,114};
const uint8_t gm_co5f1mvnmma[14] __attribute__((aligned(1))) = {103,109,95,102,111,114,109,97,116,95,118,105,101,119};
const uint8_t gm_co987o3ird4[8] __attribute__((aligned(1))) = {83,101,101,107,70,114,111,109};
const uint8_t gm_cpkd7s1srcc[4933] __attribute__((aligned(1))) = {10,35,100,101,102,105,110,101,32,71,77,95,78,79,73,78,76,73,78,69,32,95,95,97,116,116,114,105,98,117,116,101,95,95,40,40,110,111,105,110,108,105,110,101,41,41,10,47,42,32,84,104,101,32,115,116,101,112,32,111,102,32,116,104,101,32,115,116,114,117,99,116,117,114,97,108,32,104,97,115,104,58,32,116,104,101,32,115,116,97,116,101,32,97,110,100,32,116,104,101,32,119,111,114,100,44,32,109,117,108,116,105,112,108,105,101,100,32,98,121,32,97,110,32,111,100,100,32,99,111,110,115,116,97,110,116,10,32,32,32,116,111,32,49,50,56,32,98,105,116,115,44,32,119,104,111,115,101,32,104,97,108,118,101,115,32,97,114,101,32,102,111,108,100,101,100,32,116,111,103,101,116,104,101,114,44,32,115,111,32,116,104,97,116,32,101,118,101,114,121,32,98,105,116,32,111,102,32,116,104,101,32,114,101,115,117,108,116,32,100,101,112,101,110,100,115,10,32,32,32,111,110,32,101,118,101,114,121,32,98,105,116,32,111,102,32,98,111,116,104,46,32,42,47,10,115,116,97,116,105,99,32,105,110,108,105,110,101,32,117,105,110,116,54,52,95,116,32,103,109,95,109,105,120,54,52,40,117,105,110,116,54,52,95,116,32,104,44,32,117,105,110,116,54,52,95,116,32,120,41,32,123,10,32,32,32,32,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,109,32,61,32,40,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,41,40,104,32,94,32,120,41,32,42,32,48,120,57,69,51,55,55,57,66,57,55,70,52,65,55,67,49,53,85,76,76,59,10,32,32,32,32,114,101,116,117,114,110,32,40,117,105,110,116,54,52,95,116,41,109,32,94,32,40,117,105,110,116,54,52,95,116,41,40,109,32,62,62,32,54,52,41,59,10,125,10,115,116,97,116,105,99,32,105,110,108,105,110,101,32,117,105,110,116,54,52,95,116,32,103,109,95,109,105,120,49,50,56,40,117,105,110,116,54,52,95,116,32,104,44,32,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,120,41,32,123,10,32,32,32,32,114,101,116,117,114,110,32,103,109,95,109,105,120,54,52,40,103,109,95,109,105,120,54,52,40,104,44,32,40,117,105,110,116,54,52,95,116,41,120,41,44,32,40,117,105,110,116,54,52,95,116,41,40,120,32,62,62,32,54,52,41,41,59,10,125,10,115,116,97,116,105,99,32,105,110,108,105,110,101,32,117,105,110,116,54,52,95,116,32,103,109,95,109,105,120,95,102,108,111,97,116,40,117,105,110,116,54,52,95,116,32,104,44,32,100,111,117,98,108,101,32,120,41,32,123,10,32,32,32,32,117,105,110,116,54,52,95,116,32,98,105,116,115,59,10,32,32,32,32,105,102,32,40,120,32,61,61,32,48,41,32,120,32,61,32,48,59,10,32,32,32,32,109,101,109,99,112,121,40,38,98,105,116,115,44,32,38,120,44,32,56,41,59,10,32,32,32,32,114,101,116,117,114,110,32,103,109,95,109,105,120,54,52,40,104,44,32,98,105,116,115,41,59,10,125,10,47,42,32,77,105,120,101,115,32,110,32,98,121,116,101,115,32,97,115,32,108,105,116,116,108,101,45,101,110,100,105,97,110,32,119,111,114,100,115,32,111,102,32,101,105,103,104,116,44,32,116,104,101,32,108,97,115,116,32,111,110,101,32,111,102,32,116,104,101,32,98,121,116,101,115,32,116,104,97,116,32,97,114,101,32,108,101,102,116,46,32,42,47,10,115,116,97,116,105,99,32,117,105,110,116,54,52,95,116,32,103,109,95,109,105,120,95,98,121,116,101,115,40,117,105,110,116,54,52,95,116,32,104,44,32,99,111,110,115,116,32,117,105,110,116,56,95,116,32,42,112,44,32,117,105,110,116,54,52,95,116,32,110,41,32,123,10,32,32,32,32,102,111,114,32,40,59,32,110,32,62,61,32,56,59,32,112,32,43,61,32,56,44,32,110,32,45,61,32,56,41,32,123,10,32,32,32,32,32,32,32,32,117,105,110,116,54,52,95,116,32,119,59,10,32,32,32,32,32,32,32,32,109,101,109,99,112,121,40,38,119,44,32,112,44,32,56,41,59,10,35,105,102,32,100,101,102,105,110,101,100,40,95,95,66,89,84,69,95,79,82,68,69,82,95,95,41,32,38,38,32,95,95,66,89,84,69,95,79,82,68,69,82,95,95,32,61,61,32,95,95,79,82,68,69,82,95,66,73,71,95,69,78,68,73,65,78,95,95,10,32,32,32,32,32,32,32,32,119,32,61,32,95,95,98,117,105,108,116,105,110,95,98,115,119,97,112,54,52,40,119,41,59,10,35,101,110,100,105,102,10,32,32,32,32,32,32,32,32,104,32,61,32,103,109,95,109,105,120,54,52,40,104,44,32,119,41,59,10,32,32,32,32,125,10,32,32,32,32,105,102,32,40,110,32,62,32,48,41,32,123,10,32,32,32,32,32,32,32,32,117,105,110,116,54,52,95,116,32,119,32,61,32,48,59,10,32,32,32,32,32,32,32,32,102,111,114,32,40,117,105,110,116,54,52,95,116,32,105,32,61,32,48,59,32,105,32,60,32,110,59,32,105,43,43,41,32,119,32,124,61,32,40,117,105,110,116,54,52,95,116,41,112,91,105,93,32,60,60,32,40,56,32,42,32,105,41,59,10,32,32,32,32,32,32,32,32,104,32,61,32,103,109,95,109,105,120,54,52,40,104,44,32,119,41,59,10,32,32,32,32,125,10,32,32,32,32,114,101,116,117,114,110,32,104,59,10,125,10,115,116,97,116,105,99,32,100,111,117,98,108,101,32,103,109,95,102,109,105,110,40,100,111,117,98,108,101,32,120,44,32,100,111,117,98,108,101,32,121,41,32,123,10,32,32,32,32,105,102,32,40,120,32,33,61,32,120,41,32,114,101,116,117,114,110,32,121,59,10,32,32,32,32,105,102,32,40,121,32,33,61,32,121,41,32,114,101,116,117,114,110,32,120,59,10,32,32,32,32,105,102,32,40,120,32,61,61,32,48,32,38,38,32,121,32,61,61,32,48,41,32,114,101,116,117,114,110,32,95,95,98,117,105,108,116,105,110,95,115,105,103,110,98,105,116,40,120,41,32,63,32,120,32,58,32,121,59,10,32,32,32,32,114,101,116,117,114,110,32,120,32,60,32,121,32,63,32,120,32,58,32,121,59,10,125,10,115,116,97,116,105,99,32,100,111,117,98,108,101,32,103,109,95,102,109,97,120,40,100,111,117,98,108,101,32,120,44,32,100,111,117,98,108,101,32,121,41,32,123,10,32,32,32,32,105,102,32,40,120,32,33,61,32,120,41,32,114,101,116,117,114,110,32,121,59,10,32,32,32,32,105,102,32,40,121,32,33,61,32,121,41,32,114,101,116,117,114,110,32,120,59,10,32,32,32,32,105,102,32,40,120,32,61,61,32,48,32,38,38,32,121,32,61,61,32,48,41,32,114,101,116,117,114,110,32,95,95,98,117,105,108,116,105,110,95,115,105,103,110,98,105,116,40,120,41,32,63,32,121,32,58,32,120,59,10,32,32,32,32,114,101,116,117,114,110,32,120,32,62,32,121,32,63,32,120,32,58,32,121,59,10,125,10,47,42,32,98,97,115,101,32,94,32,101,32,98,121,32,114,101,112,101,97,116,101,100,32,115,113,117,97,114,105,110,103,44,32,119,114,97,112,112,105,110,103,32,97,116,32,116,104,101,32,119,105,100,116,104,32,111,102,32,84,59,32,42,111,32,105,115,32,115,101,116,32,119,104,101,110,32,97,32,112,114,111,100,117,99,116,32,116,104,97,116,10,32,42,32,99,111,110,116,114,105,98,117,116,101,115,32,116,111,32,116,104,101,32,114,101,115,117,108,116,32,111,118,101,114,102,108,111,119,101,100,32,84,32,40,115,111,32,116,104,101,32,116,114,117,101,32,114,101,115,117,108,116,32,100,111,101,115,32,110,111,116,32,102,105,116,32,84,41,46,32,42,47,10,35,100,101,102,105,110,101,32,71,77,95,80,79,87,95,70,78,40,110,97,109,101,44,32,84,41,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,92,10,32,32,32,32,115,116,97,116,105,99,32,84,32,110,97,109,101,40,84,32,98,44,32,117,105,110,116,54,52,95,116,32,101,44,32,98,111,111,108,32,42,111,41,32,123,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,92,10,32,32,32,32,32,32,32,32,84,32,114,32,61,32,49,59,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,92,10,32,32,32,32,32,32,32,32,102,111,114,32,40,59,59,41,32,123,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,92,10,32,32,32,32,32,32,32,32,32,32,32,32,105,102,32,40,40,101,32,38,32,49,41,32,38,38,32,95,95,98,117,105,108,116,105,110,95,109,117,108,95,111,118,101,114,102,108,111,119,40,114,44,32,98,44,32,38,114,41,41,32,42,111,32,61,32,116,114,117,101,59,32,32,32,32,32,32,32,32,92,10,32,32,32,32,32,32,32,32,32,32,32,32,101,32,62,62,61,32,49,59,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,92,10,32,32,32,32,32,32,32,32,32,32,32,32,105,102,32,40,33,101,41,32,114,101,116,117,114,110,32,114,59,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,92,10,32,32,32,32,32,32,32,32,32,32,32,32,105,102,32,40,95,95,98,117,105,108,116,105,110,95,109,117,108,95,111,118,101,114,102,108,111,119,40,98,44,32,98,44,32,38,98,41,41,32,42,111,32,61,32,116,114,117,101,59,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,92,10,32,32,32,32,32,32,32,32,125,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,32,92,10,32,32,32,32,125,10,71,77,95,80,79,87,95,70,78,40,103,109,95,112,111,119,95,117,56,44,32,117,105,110,116,56,95,116,41,10,71,77,95,80,79,87,95,70,78,40,103,109,95,112,111,119,95,105,56,44,32,105,110,116,56,95,116,41,10,71,77,95,80,79,87,95,70,78,40,103,109,95,112,111,119,95,117,49,54,44,32,117,105,110,116,49,54,95,116,41,10,71,77,95,80,79,87,95,70,78,40,103,109,95,112,111,119,95,105,49,54,44,32,105,110,116,49,54,95,116,41,10,71,77,95,80,79,87,95,70,78,40,103,109,95,112,111,119,95,117,51,50,44,32,117,105,110,116,51,50,95,116,41,10,71,77,95,80,79,87,95,70,78,40,103,109,95,112,111,119,95,105,51,50,44,32,105,110,116,51,50,95,116,41,10,71,77,95,80,79,87,95,70,78,40,103,109,95,112,111,119,95,117,54,52,44,32,117,105,110,116,54,52,95,116,41,10,71,77,95,80,79,87,95,70,78,40,103,109,95,112,111,119,95,105,54,52,44,32,105,110,116,54,52,95,116,41,10,71,77,95,80,79,87,95,70,78,40,103,109,95,112,111,119,95,117,49,50,56,44,32,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,41,10,115,116,97,116,105,99,32,95,95,105,110,116,49,50,56,32,103,109,95,112,111,119,95,105,49,50,56,40,95,95,105,110,116,49,50,56,32,98,44,32,117,105,110,116,54,52,95,116,32,101,44,32,98,111,111,108,32,42,111,41,32,123,10,32,32,32,32,95,95,105,110,116,49,50,56,32,114,32,61,32,49,59,10,32,32,32,32,102,111,114,32,40,59,59,41,32,123,10,32,32,32,32,32,32,32,32,105,102,32,40,40,101,32,38,32,49,41,32,38,38,32,103,109,95,109,117,108,95,111,118,102,95,105,49,50,56,40,114,44,32,98,44,32,38,114,41,41,32,42,111,32,61,32,116,114,117,101,59,10,32,32,32,32,32,32,32,32,101,32,62,62,61,32,49,59,10,32,32,32,32,32,32,32,32,105,102,32,40,33,101,41,32,114,101,116,117,114,110,32,114,59,10,32,32,32,32,32,32,32,32,105,102,32,40,103,109,95,109,117,108,95,111,118,102,95,105,49,50,56,40,98,44,32,98,44,32,38,98,41,41,32,42,111,32,61,32,116,114,117,101,59,10,32,32,32,32,125,10,125,10,47,42,32,66,105,116,32,99,111,117,110,116,115,32,111,102,32,116,104,101,32,108,111,119,32,96,98,105,116,115,96,32,98,105,116,115,32,111,102,32,120,32,40,116,104,101,32,99,97,108,108,101,114,32,109,97,115,107,115,32,116,104,101,32,114,101,115,116,41,46,32,42,47,10,115,116,97,116,105,99,32,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,103,109,95,99,108,122,40,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,120,44,32,105,110,116,32,98,105,116,115,41,32,123,10,32,32,32,32,117,105,110,116,54,52,95,116,32,104,105,32,61,32,40,117,105,110,116,54,52,95,116,41,40,120,32,62,62,32,54,52,41,44,32,108,111,32,61,32,40,117,105,110,116,54,52,95,116,41,120,59,10,32,32,32,32,105,110,116,32,110,32,61,32,104,105,32,63,32,95,95,98,117,105,108,116,105,110,95,99,108,122,108,108,40,104,105,41,32,58,32,108,111,32,63,32,54,52,32,43,32,95,95,98,117,105,108,116,105,110,95,99,108,122,108,108,40,108,111,41,32,58,32,49,50,56,59,10,32,32,32,32,114,101,116,117,114,110,32,110,32,45,32,40,49,50,56,32,45,32,98,105,116,115,41,59,10,125,10,115,116,97,116,105,99,32,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,103,109,95,99,116,122,40,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,120,44,32,105,110,116,32,98,105,116,115,41,32,123,10,32,32,32,32,117,105,110,116,54,52,95,116,32,104,105,32,61,32,40,117,105,110,116,54,52,95,116,41,40,120,32,62,62,32,54,52,41,44,32,108,111,32,61,32,40,117,105,110,116,54,52,95,116,41,120,59,10,32,32,32,32,105,110,116,32,110,32,61,32,108,111,32,63,32,95,95,98,117,105,108,116,105,110,95,99,116,122,108,108,40,108,111,41,32,58,32,104,105,32,63,32,54,52,32,43,32,95,95,98,117,105,108,116,105,110,95,99,116,122,108,108,40,104,105,41,32,58,32,49,50,56,59,10,32,32,32,32,114,101,116,117,114,110,32,110,32,60,32,98,105,116,115,32,63,32,110,32,58,32,98,105,116,115,59,10,125,10,115,116,97,116,105,99,32,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,103,109,95,112,111,112,99,111,117,110,116,40,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,120,41,32,123,10,32,32,32,32,114,101,116,117,114,110,32,95,95,98,117,105,108,116,105,110,95,112,111,112,99,111,117,110,116,108,108,40,40,117,105,110,116,54,52,95,116,41,120,41,32,43,32,95,95,98,117,105,108,116,105,110,95,112,111,112,99,111,117,110,116,108,108,40,40,117,105,110,116,54,52,95,116,41,40,120,32,62,62,32,54,52,41,41,59,10,125,10,115,116,97,116,105,99,32,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,103,109,95,98,115,119,97,112,40,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,120,44,32,105,110,116,32,98,105,116,115,41,32,123,10,32,32,32,32,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,114,32,61,32,40,40,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,41,95,95,98,117,105,108,116,105,110,95,98,115,119,97,112,54,52,40,40,117,105,110,116,54,52,95,116,41,120,41,32,60,60,32,54,52,41,32,124,32,95,95,98,117,105,108,116,105,110,95,98,115,119,97,112,54,52,40,40,117,105,110,116,54,52,95,116,41,40,120,32,62,62,32,54,52,41,41,59,10,32,32,32,32,114,101,116,117,114,110,32,114,32,62,62,32,40,49,50,56,32,45,32,98,105,116,115,41,59,10,125,10,115,116,97,116,105,99,32,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,103,109,95,98,105,116,114,101,118,101,114,115,101,40,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,120,44,32,105,110,116,32,98,105,116,115,41,32,123,10,32,32,32,32,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,114,32,61,32,48,59,10,32,32,32,32,102,111,114,32,40,105,110,116,32,105,32,61,32,48,59,32,105,32,60,32,52,59,32,105,43,43,41,32,123,10,32,32,32,32,32,32,32,32,117,105,110,116,51,50,95,116,32,119,32,61,32,40,117,105,110,116,51,50,95,116,41,40,120,32,62,62,32,40,51,50,32,42,32,105,41,41,59,10,32,32,32,32,32,32,32,32,119,32,61,32,40,40,119,32,62,62,32,49,41,32,38,32,48,120,53,53,53,53,53,53,53,53,117,41,32,124,32,40,40,119,32,38,32,48,120,53,53,53,53,53,53,53,53,117,41,32,60,60,32,49,41,59,10,32,32,32,32,32,32,32,32,119,32,61,32,40,40,119,32,62,62,32,50,41,32,38,32,48,120,51,51,51,51,51,51,51,51,117,41,32,124,32,40,40,119,32,38,32,48,120,51,51,51,51,51,51,51,51,117,41,32,60,60,32,50,41,59,10,32,32,32,32,32,32,32,32,119,32,61,32,40,40,119,32,62,62,32,52,41,32,38,32,48,120,48,102,48,102,48,102,48,102,117,41,32,124,32,40,40,119,32,38,32,48,120,48,102,48,102,48,102,48,102,117,41,32,60,60,32,52,41,59,10,32,32,32,32,32,32,32,32,119,32,61,32,95,95,98,117,105,108,116,105,110,95,98,115,119,97,112,51,50,40,119,41,59,10,32,32,32,32,32,32,32,32,114,32,124,61,32,40,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,41,119,32,60,60,32,40,51,50,32,42,32,40,51,32,45,32,105,41,41,59,10,32,32,32,32,125,10,32,32,32,32,114,101,116,117,114,110,32,114,32,62,62,32,40,49,50,56,32,45,32,98,105,116,115,41,59,10,125,10,47,42,32,82,111,116,97,116,101,115,32,116,104,101,32,108,111,119,32,96,98,105,116,115,96,32,98,105,116,115,32,111,102,32,120,32,108,101,102,116,32,98,121,32,107,32,40,116,97,107,101,110,32,109,111,100,117,108,111,32,98,105,116,115,41,46,32,42,47,10,115,116,97,116,105,99,32,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,103,109,95,114,111,116,108,40,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,120,44,32,117,105,110,116,54,52,95,116,32,107,44,32,105,110,116,32,98,105,116,115,41,32,123,10,32,32,32,32,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,32,109,97,115,107,32,61,32,98,105,116,115,32,61,61,32,49,50,56,32,63,32,126,40,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,41,48,32,58,32,40,40,40,117,110,115,105,103,110,101,100,32,95,95,105,110,116,49,50,56,41,49,32,60,60,32,98,105,116,115,41,32,45,32,49,41,59,10,32,32,32,32,120,32,38,61,32,109,97,115,107,59,10,32,32,32,32,107,32,37,61,32,40,117,105,110,116,54,52,95,116,41,98,105,116,115,59,10,32,32,32,32,105,102,32,40,107,32,61,61,32,48,41,32,114,101,116,117,114,110,32,120,59,10,32,32,32,32,114,101,116,117,114,110,32,40,40,120,32,60,60,32,107,41,32,124,32,40,120,32,62,62,32,40,40,117,105,110,116,54,52,95,116,41,98,105,116,115,32,45,32,107,41,41,41,32,38,32,109,97,115,107,59,10,125,10};
const uint8_t gm_cpma9mav80s[3] __attribute__((aligned(1))) = {109,105,110};
const uint8_t gm_cq2e9j3r01v[23] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,97,116,111,109,105,99,95,115,119,97,112,95,112,116,114};
const uint8_t gm_cq6g4f6ofka[9] __attribute__((aligned(1))) = {103,109,95,99,104,101,99,107,115};
const uint8_t gm_cqrs0mhtfvp[15] __attribute__((aligned(1))) = {103,109,95,102,100,95,97,98,111,118,101,95,115,116,100};
const uint8_t gm_cri2dckkbh8[9] __attribute__((aligned(1))) = {105,115,95,115,111,114,116,101,100};
const uint8_t gm_cs09v205qd8[16] __attribute__((aligned(1))) = {103,109,95,116,104,114,101,97,100,95,100,101,116,97,99,104};
const uint8_t gm_csp8t1dbqmf[13] __attribute__((aligned(1))) = {98,105,110,97,114,121,95,115,101,97,114,99,104};
const uint8_t gm_csv90mq299g[231] __attribute__((aligned(1))) = {117,115,97,103,101,58,32,103,97,109,109,97,32,112,114,105,109,101,114,10,10,80,114,105,110,116,115,32,116,104,101,32,99,111,109,112,97,99,116,32,71,97,109,109,97,32,114,101,102,101,114,101,110,99,101,32,102,111,114,32,99,111,100,105,110,103,32,97,103,101,110,116,115,58,32,114,117,108,101,115,32,116,104,97,116,32,100,105,102,102,101,114,32,102,114,111,109,32,111,116,104,101,114,10,108,97,110,103,117,97,103,101,115,44,32,116,121,112,101,47,101,102,102,101,99,116,47,109,101,109,111,114,121,32,99,104,101,97,116,32,115,104,101,101,116,115,44,32,115,116,100,108,105,98,32,109,97,112,44,32,97,110,100,32,116,111,111,108,32,99,111,109,109,97,110,100,115,46,32,82,117,108,101,115,32,99,105,116,101,100,32,97,115,10,194,167,78,46,77,32,97,114,101,32,112,114,105,110,116,101,100,32,98,121,32,103,97,109,109,97,32,115,112,101,99,32,78,46,77,46,10};
const uint8_t gm_csvkj3mk95q[11] __attribute__((aligned(1))) = {114,111,116,97,116,101,95,108,101,102,116};
const uint8_t gm_ct4rq6j8lku[13] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,120,110,111,100,101};
const uint8_t gm_ct6ostchamm[18] __attribute__((aligned(1))) = {103,109,95,115,97,102,101,95,105,110,116,95,116,111,95,112,116,114};
const uint8_t gm_cu0b9l65c0v[1] __attribute__((aligned(1))) = {70};
const uint8_t gm_cu6pb2rap57[3] __attribute__((aligned(1))) = {69,114,114};
const uint8_t gm_cvb3726geh8[3] __attribute__((aligned(1))) = {117,54,52};
const uint8_t gm_cvrn9unibsv[11] __attribute__((aligned(1))) = {103,109,95,97,116,97,103,95,99,97,112};
const uint8_t gm_s01ofvj3chukm[10] = " of `Env`";
const uint8_t gm_s04bpo8tqd50j[9] = "i{} * {}";
const uint8_t gm_s04qus0luoga5[5] = "NULL";
const uint8_t gm_s05336tfii06a[18] = " exceeds u64::MAX";
const uint8_t gm_s078u1763sqk3[11] = ") has none";
const uint8_t gm_s07uhsrd798kj[9] = "effects ";
const uint8_t gm_s0adesbq24e9u[6] = ")) { ";
const uint8_t gm_s0cpkv7s4ef85[24] = "bswap of a partial byte";
const uint8_t gm_s0ggo8ek7kfrt[34] = "a constant that was not evaluated";
const uint8_t gm_s0hpps7km4n5p[9] = "GM_CEIL(";
const uint8_t gm_s0jtk73jm5ft9[16] = "registerOptions";
const uint8_t gm_s0lp084d4a47p[13] = "GM_FLOOR({})";
const uint8_t gm_s0lrfrtvffhu7[4] = "NaN";
const uint8_t gm_s0mvn6fq7f8va[13] = "] != 0) != (";
const uint8_t gm_s0odi4lbspe7f[25] = "EOF while parsing a list";
const uint8_t gm_s0pkba3mf607h[69] = "`{}` has no member `{}` ({}): the {} `{}` is `@{}_value({})` (\302\2475.2)";
const uint8_t gm_s0qbjm15aot6s[11] = ", (void *)";
const uint8_t gm_s0rsc8ficqfcm[78] = "cannot rename `{}` to `{}`: `{}` is already declared in a scope that overlaps";
const uint8_t gm_s0se3p14t5670[14] = "lib/gamma/std";
const uint8_t gm_s108thc59vc7u[37] = "index {} out of bounds for length {}";
const uint8_t gm_s11lbv9jc177b[4] = "hex";
const uint8_t gm_s129prqlnb2kt[41] = "unexpected character {} while parsing {}";
const uint8_t gm_s148evlodt315[18] = ")` has no bound: ";
const uint8_t gm_s15c9j2vv1d2a[39] = "the fields of this `#bits` struct use ";
const uint8_t gm_s15p9kmrsfogp[2] = "p";
const uint8_t gm_s1ctr86inn5iu[24] = "the C compiler failed:\012";
const uint8_t gm_s1dc9boe5unhg[32] = "this `break` gives a `with` a `";
const uint8_t gm_s1fodcgvd7re1[20] = "this pointer atomic";
const uint8_t gm_s1gm43jp1jqr0[89] = " a;\012    GM_ST(void *, (uint8_t *)&a, (void *)(d));\012    GM_ST(uintptr_t, (uint8_t *)&a + ";
const uint8_t gm_s1jdtclvlju06[9] = "fn {} {}";
const uint8_t gm_s1livc5021kui[9] = "parse_if";
const uint8_t gm_s1lj31vo6lvqe[26] = "field `{}` is given twice";
const uint8_t gm_s1lnh4indnr62[4] = "{}.";
const uint8_t gm_s1suv7j29n0ea[21] = " at a place of type ";
const uint8_t gm_s1u3jp3kbt7m6[81] = "`: only an enum error type lifts (\302\24710.6); convert it with `or e => return !\342\200\246`";
const uint8_t gm_s211k6darac91[10] = "byte_text";
const uint8_t gm_s25h5btu4ug6a[12] = "{} {} = {};";
const uint8_t gm_s2hi6cc9n75l5[7] = "gm_lad";
const uint8_t gm_s2j8t1jqamft8[5] = "url+";
const uint8_t gm_s2nf76g2su2k3[15] = "builtin method";
const uint8_t gm_s2nn3moc8tfri[17] = "    gm_start();\012";
const uint8_t gm_s2nq2i5ut1dni[13] = "fmt_shortest";
const uint8_t gm_s2of8ntot1on0[81] = "a function with a rest parameter takes a spread only as its whole rest arguments";
const uint8_t gm_s2tnbv3fg2r22[13] = " tg = GM_LD(";
const uint8_t gm_s2u46tincrqmv[25] = "compiler/lsp/analysis.gm";
const uint8_t gm_s2u7e0bju5qb8[28] = " = __builtin_shufflevector(";
const uint8_t gm_s33pl04oikskr[5] = "<<|=";
const uint8_t gm_s38tgoanp9o78[66] = "bool evok{} = gm_env_var((const uint8_t *){}, {}, &ev{}, &evn{});";
const uint8_t gm_s3bgun93e4bhc[29] = "expected the end of the line";
const uint8_t gm_s3c7ikv4cpqg1[13] = "Slice { lo: ";
const uint8_t gm_s3l29dojrpo6a[12] = "write_table";
const uint8_t gm_s3lovgpoph0mh[9] = "prefetch";
const uint8_t gm_s3nnk6pd3d5c0[10] = "uint64_t ";
const uint8_t gm_s3o8vm6p6efhi[21] = "dependencies = [{}]\012";
const uint8_t gm_s3on77ql0ndko[17] = "a float, for `e`";
const uint8_t gm_s3op5s1agh0ju[35] = "`--run-test` needs a number, not `";
const uint8_t gm_s3sb6rrf98gpi[20] = " is not valid UTF-8";
const uint8_t gm_s3t74pgkmdntv[35] = "{ gm_buf mb = {0}; gm_sptr mp_s = ";
const uint8_t gm_s3v312rvfthpf[43] = "radix prefixes must be lowercase; write `0";
const uint8_t gm_s44ek1gecbajs[7] = "void *";
const uint8_t gm_s4769el4glhs1[4] = "end";
const uint8_t gm_s487q6bd4pfu3[50] = "`cast` converts between pointer types, not from `";
const uint8_t gm_s4a4j4epvkeso[11] = "nfields = ";
const uint8_t gm_s4b8airp3rh69[50] = "rest parameters and defaults of function literals";
const uint8_t gm_s4chbmodjkinv[7] = "--help";
const uint8_t gm_s4dg5a71bcfsh[24] = "GM_ST({}, {}->arg, {});";
const uint8_t gm_s4ecdm0blb1vb[3] = "mv";
const uint8_t gm_s4emnk8r9sirq[11] = "gm_x_{}_{}";
const uint8_t gm_s4gilalcmdvu3[8] = "NetRecv";
const uint8_t gm_s4hjde7je8530[8] = "lib/std";
const uint8_t gm_s4ifh5kc7nc0d[62] = "` goes directly before a `struct` or `union` literal (\302\24720.2)";
const uint8_t gm_s4kt3mhlp0or9[11] = "formatting";
const uint8_t gm_s4nj79mj9jk57[21] = "compiler/sema/soa.gm";
const uint8_t gm_s4o70d89183c2[4] = "add";
const uint8_t gm_s4ou57tmjn6c7[39] = "bool evok = gm_env_var(GM_LD(void *, &";
const uint8_t gm_s4r2qm241merr[12] = "const {}@{}";
const uint8_t gm_s4rmlksbchusu[11] = "### `{}`\012\012";
const uint8_t gm_s4sak9mcv04d9[25] = "        h = gm_mix64(h, ";
const uint8_t gm_s4voqjf3cfb19[96] = "    gm_sview d = gm_safe_mem_view(gm_safe_val_load_ptr(v.p, v.c, v.c_len, 0), gm_safe_bytes(n, ";
const uint8_t gm_s50se4flik7p8[108] = "` is an untagged `union`: it has no tag, so it cannot be matched; read one of its fields instead (\302\2475.11.1)";
const uint8_t gm_s519l85f26pmp[81] = "static void {}(gm_node *cx, {} a, const char *file, uint32_t line, uint32_t col)";
const uint8_t gm_s52n7ji3kulf2[29] = "` requires integer constants";
const uint8_t gm_s53c18pcajigs[51] = "`: integer types are at most 128 bits wide (\302\2475.2)";
const uint8_t gm_s55edm0in8jpg[19] = "connection refused";
const uint8_t gm_s588gr73ph5f5[45] = "internal error: an instruction needs a frame";
const uint8_t gm_s58b2tdsrfkg1[85] = "`{}` would have two methods named `{}`: a method call must find exactly one (\302\2477.10)";
const uint8_t gm_s59a022mrijic[9] = "net_recv";
const uint8_t gm_s5aibq2lvbrkq[5] = "fc_l";
const uint8_t gm_s5bq0p1ohhqqe[15] = "the builtin {}";
const uint8_t gm_s5gbgbdradbg1[25] = "bigint: division by zero";
const uint8_t gm_s5i05gtdgdefb[42] = "slice bounds {}..{} invalid for length {}";
const uint8_t gm_s5ivi0sts5foi[9] = "_v[] = {";
const uint8_t gm_s5lnt4i227rfk[34] = "`--seed` needs a number, not `{}`";
const uint8_t gm_s5n5e484glelv[5] = "Left";
const uint8_t gm_s5q33up034m64[37] = "the template writes value {}, but {}";
const uint8_t gm_s5r5k5b2k7bru[20] = "/share/wasi-sysroot";
const uint8_t gm_s632oftf9nssu[43] = "internal error: control flow left a thread";
const uint8_t gm_s63o5blu3j46d[16] = "__builtin_sqrtf";
const uint8_t gm_s65rai75evpi7[14] = "always_inline";
const uint8_t gm_s66fk044n1n0k[9] = "from_tag";
const uint8_t gm_s6d960pgtv3l9[26] = "`main` must be a function";
const uint8_t gm_s6db4pm3k5olv[3] = "&B";
const uint8_t gm_s6jld2vf184ip[28] = "constant `@asm` constraints";
const uint8_t gm_s6khfdbr5aof9[34] = "no handler installed for effect `";
const uint8_t gm_s6lod8rc3jv99[46] = ".from_tag(x)` is written as the conversion `\077";
const uint8_t gm_s6potndd81isk[84] = "expected `{{` after the condition, found `=`; to compare values, use `is` (\302\2477.6){}";
const uint8_t gm_s6rivmf4qclvb[71] = "cannot rename `{}` to `{}`: `{}` is already declared in the same scope";
const uint8_t gm_s70dhiaqijjg0[24] = "Operation not permitted";
const uint8_t gm_s721l5hj93rdl[50] = "a placeholder's value number has no leading zeros";
const uint8_t gm_s74v1q63ilf9i[122] = "static _Noreturn void gm_trap_hook_call(const uint8_t *msg, size_t len, const char *file, uint32_t line, uint32_t col) {\012";
const uint8_t gm_s76ovr591an92[4] = "_c(";
const uint8_t gm_s7826b3jmrqb0[10] = "_Alignas(";
const uint8_t gm_s794tb9qjlq1h[42] = " (a literal at `{}` needs `where {}({})`)";
const uint8_t gm_s79cv04ve2r0t[6] = "{}[0]";
const uint8_t gm_s7b7j2m1f6fle[71] = "this operation never returns to its caller: its result type is `never`";
const uint8_t gm_s7bj0jma5l2mg[39] = "gamma: cannot start the reader thread\012";
const uint8_t gm_s7euumoo24h31[3] = "]\012";
const uint8_t gm_s7f47bs0i7q74[21] = "Connection timed out";
const uint8_t gm_s7i7uukpl183c[4] = "br-";
const uint8_t gm_s7ipvt5onv6ht[4] = "gm_";
const uint8_t gm_s7pnhdrn5iusl[53] = "expected a handler, but no handler is declared for `";
const uint8_t gm_s7rl9plavbrfo[17] = "missing argument";
const uint8_t gm_s7s8viq00e4g2[15] = "expected value";
const uint8_t gm_s81trlqpvp2do[11] = "_overflow(";
const uint8_t gm_s8288s7ch1tvu[75] = "a pattern on the right of `is` cannot bind names; use `if pattern = value`";
const uint8_t gm_s83uh7m5068c7[14] = "for (size_t i";
const uint8_t gm_s85m9c4pt0ikp[6] = " len;";
const uint8_t gm_s872048h9ttis[26] = "` is given more than once";
const uint8_t gm_s873vbpojuh8v[5] = "Mul(";
const uint8_t gm_s87isqt5t284q[9] = "ull);\012}\012";
const uint8_t gm_s894fmp947sfb[22] = "((unsigned __int128)(";
const uint8_t gm_s8952afsouaih[21] = "local foreign blocks";
const uint8_t gm_s8cu87lmd6ng8[17] = "pass it on: `{}`";
const uint8_t gm_s8m850dccae8f[88] = "`: a path starts with `./`, `../`, `std/`, or a dependency listed in gamma.toml (\302\2473.2)";
const uint8_t gm_s8olahjn69at6[21] = "({})(({})0 - ({}){})";
const uint8_t gm_s8oln6mi5b5qr[46] = "`@black_box` takes one value: `@black_box(x)`";
const uint8_t gm_s8om3gihgkru8[8] = "lc_node";
const uint8_t gm_s8pt0g4bme9og[30] = "the `git` URL of dependency `";
const uint8_t gm_s8qn6r2vquv2d[24] = "to begin the union body";
const uint8_t gm_s8srbeac8og16[29] = "replace the `if` with `{}{}`";
const uint8_t gm_s8vhc5kn5i8tv[38] = "a field name or tuple index after `.`";
const uint8_t gm_s8vthjuk0el8j[63] = "`.to(F)` converts numeric lanes to `f32` or `f64` lanes, not `";
const uint8_t gm_s927f9s6klgc5[4] = "F.l";
const uint8_t gm_s962rkbeukuts[4] = "]);";
const uint8_t gm_s966nqk7bt67q[19] = " does not fit in `";
const uint8_t gm_s988kcbq5r7tp[14] = "call perform ";
const uint8_t gm_s9jmloct2mk5m[11] = "clone_expr";
const uint8_t gm_s9k2jkfctp1g5[72] = "`@hash` is defined only for types with `is`, and `{}` has none (\302\24716.8)";
const uint8_t gm_s9mgt1mkhtf42[6] = ".b + ";
const uint8_t gm_s9oqmmiu8qcsh[4] = "u16";
const uint8_t gm_s9pcjvamrhbn7[25] = "error: unknown command `";
const uint8_t gm_s9po3krkcue72[4] = "l{}";
const uint8_t gm_s9rbgbg98k824[62] = "    {} {}; memset(&{}, 0, sizeof {}); memcpy({}.b, &{}, {});\012";
const uint8_t gm_sa132smnv97ed[4] = " / ";
const uint8_t gm_sa16a135q4am6[13] = ", .result = ";
const uint8_t gm_sa23fj423hlk4[6] = "touch";
const uint8_t gm_sa7fm83sqt8aa[16] = "` is deprecated";
const uint8_t gm_sa7gjgqof9s56[44] = "a function type cannot have type parameters";
const uint8_t gm_sa831sfid0hf3[2] = "~";
const uint8_t gm_sa98jv6l3j8el[6] = "--fix";
const uint8_t gm_sa9ehjurfkhlj[17] = " __attribute__((";
const uint8_t gm_sag4ku07t2k8t[25] = "` has no element named `";
const uint8_t gm_saiq60vdu8ckv[10] = ".payload@";
const uint8_t gm_sajv8cd7k86pe[3] = "[j";
const uint8_t gm_sakaoktvp5alh[52] = "calls of functions whose bodies are not checked yet";
const uint8_t gm_samqd3pmlgqmg[14] = "tag_signed = ";
const uint8_t gm_sankagtb3ecgn[58] = "use only one of `--tag`, `--branch`, `--rev`, `--version`";
const uint8_t gm_sao9h06bhkdja[26] = "->cx = inst->fw->body_cx;";
const uint8_t gm_saturamfhig5d[45] = "__atomic_thread_fence(gm_ord[GM_LD(uint8_t, ";
const uint8_t gm_saufuk3rs2i2m[15] = "foreign-global";
const uint8_t gm_savnf0pcaokd0[24] = "a vector holds at most ";
const uint8_t gm_sb0ri502n42ab[16] = "reference = {}\012";
const uint8_t gm_sb3o36rmuvj28[56] = " levels deep, the limit of this implementation (\302\24723.5)";
const uint8_t gm_sb8jvk2vbau9p[25] = "this compile-time result";
const uint8_t gm_sba0715plrn4t[22] = "the function declares";
const uint8_t gm_sbabklk1lp75f[30] = "    for (uint64_t i = 0; i < ";
const uint8_t gm_sbbre965bpo5f[77] = "`{}` applies only to `#bits` structs whose fields are all `bool` or integers";
const uint8_t gm_sbcpd47bv0ru9[63] = "` is not a valid package name; use `--name` to choose another\012";
const uint8_t gm_sbet19mvij5ct[138] = "this value is the value of its block, but a deferred call of `{}` may free or move the memory it points into when the block ends (\302\24715.7)";
const uint8_t gm_sbg03hl2obk72[10] = "{}:{}: {}";
const uint8_t gm_sbg28ee7l5gjs[6] = "core/";
const uint8_t gm_sbgdbpkf33nsc[30] = " cannot be compared with `is`";
const uint8_t gm_sblodmj4vs4nd[24] = "a core library function";
const uint8_t gm_sbnms71r2jqr5[7] = "LaneLe";
const uint8_t gm_sbp7rkf7ng8nb[33] = "` would have two methods named `";
const uint8_t gm_sbvhfd8f9rd2s[34] = " (an untagged `union` has no tag)";
const uint8_t gm_sc149ns1jm5on[9] = "lib{}.{}";
const uint8_t gm_sc5bk1hdqs61j[22] = "exited with status {}";
const uint8_t gm_sc7bkbe71it8c[10] = "continue ";
const uint8_t gm_sc90o4moufk96[41] = "    {}(m, {});\012    __builtin_trap();\012}}\012";
const uint8_t gm_scavc1uf2hs8l[7] = "Cover(";
const uint8_t gm_scc8p0a9eachg[4] = "for";
const uint8_t gm_scch7vqldh7aj[13] = "the integer ";
const uint8_t gm_scd7cqpmpn0p9[78] = "this slice of a temporary array is returned, but the array ends with the call";
const uint8_t gm_sci406m9tkvjp[32] = "    return gm_unw.kind != 0;\012}\012";
const uint8_t gm_sci97eob80e74[11] = "write `or`";
const uint8_t gm_scitmdqfeod1m[6] = "ended";
const uint8_t gm_scjfd9b9vg99c[12] = " (os error ";
const uint8_t gm_scongfv16i8kh[21] = "slicing this pointer";
const uint8_t gm_scsac975qt8no[18] = "{}(*({} *){}.ptr)";
const uint8_t gm_scstobchrdgiu[67] = "` is also a name of the compiled program's runtime; choose another";
const uint8_t gm_sctlci97unb16[36] = "conflicting requirements for {}: {}";
const uint8_t gm_scuaf7ud4smlt[123] = "an element of a `#soa` has no address, since its fields are stored apart (\302\2475.6.4); take the address of a field: `&a[i].f`";
const uint8_t gm_sd1uj6gf5v8qh[8] = "inline ";
const uint8_t gm_sd66vi8qjocp9[5] = "{}: ";
const uint8_t gm_sd80su3vlvhjt[27] = "documentFormattingProvider";
const uint8_t gm_sd9r0l17bbuoe[5] = ": {}";
const uint8_t gm_sd9rifcbfjeai[23] = "gm_sview v, uint64_t h";
const uint8_t gm_sdark9dtsgt1q[41] = "the package contains the symbolic link `";
const uint8_t gm_sdckdu8fe6iog[7] = "label ";
const uint8_t gm_sdes3rh8ctb7v[21] = "#define GM_RUN_MAIN ";
const uint8_t gm_sdgcpos3mblup[37] = "no handler installed for effect `{}`";
const uint8_t gm_sdl8mgtvebfcs[3] = "on";
const uint8_t gm_sdpkj0pb6qtc0[33] = "the builtin `{}` at compile time";
const uint8_t gm_sdpl6uk3q4cch[6] = "\" in ";
const uint8_t gm_sdstli6hlsa1e[7] = "{}; {}";
const uint8_t gm_se241kmu3fnpj[12] = "` returns `";
const uint8_t gm_se39cci44d9rt[35] = "     Initialized a git repository\012";
const uint8_t gm_se62a9dc1ni8g[16] = "` must be ASCII";
const uint8_t gm_seb50ruktgoun[14] = "syntax_errors";
const uint8_t gm_sebidnsgqg13d[45] = "package `{}`: `rev` must be a full commit id";
const uint8_t gm_seetp00i0e1ol[8] = ")gm_fp)";
const uint8_t gm_seh12nehvgmhj[12] = "checksum = ";
const uint8_t gm_sehko5bb96s6p[5] = "true";
const uint8_t gm_sehokd57s045g[11] = "gamma-run-";
const uint8_t gm_seleu2adn5qnd[18] = "` at compile time";
const uint8_t gm_selmorb0539e5[5] = "(m, ";
const uint8_t gm_sen562uavan8g[64] = "write `.wrap`, which keeps the meaning `.trunc` had on integers";
const uint8_t gm_seoeuc6nik756[40] = "a tag value must be an integer constant";
const uint8_t gm_ses9qtp6kdd22[8] = "default";
const uint8_t gm_sesv28ieetg4r[32] = "to close the condition sequence";
const uint8_t gm_setftr5leknrn[23] = "unmatched closing `{}`";
const uint8_t gm_sf0p9o7g7fr6l[7] = "[] = {";
const uint8_t gm_sf18e6o1dss49[6] = "; };\012";
const uint8_t gm_sf6kqtaji691r[38] = "(void)gm_safe_local_begin(&F.fc_l{});";
const uint8_t gm_sf7ldnukv79cp[24] = "write it: `{}({}, \342\200\246)`";
const uint8_t gm_sfa86erpod86s[4] = "nan";
const uint8_t gm_sfc9avb7sceba[21] = "key must be a string";
const uint8_t gm_sfd2b9garkl9u[54] = "; a scalar is not spread over the lanes: use `V(..x)`";
const uint8_t gm_sfltedqje18on[9] = "({} < 0)";
const uint8_t gm_sfn5aos9cps1h[13] = "{}return {};";
const uint8_t gm_sfnkt27fe183k[5] = ", sn";
const uint8_t gm_sfp78bn17ei97[60] = "`---` requires a plain-data type, but `{}` is not (\302\2474.4){}";
const uint8_t gm_sfpg6jsb3cfp6[23] = "compiler/lsp/server.gm";
const uint8_t gm_sfr5j912vnips[8] = "gm_fa{}";
const uint8_t gm_sfss9c30cdmun[8] = "error: ";
const uint8_t gm_sfvc4ovr5hl6h[23] = "`@{}` takes one `bool`";
const uint8_t gm_sg47f6qrh6jrs[32] = "write it by name: `{}({}: \342\200\246)`";
const uint8_t gm_sg5h7btla5ksa[29] = "` is assigned but never read";
const uint8_t gm_sg7m7b9dq441u[28] = "static GM_TLS uint64_t {};\012";
const uint8_t gm_sgdrhdkbtd5gr[19] = ", .env = (void *)&";
const uint8_t gm_sgfmudgd82uhr[24] = "this kind of expression";
const uint8_t gm_sgib96mf5meqv[11] = "gamma.lock";
const uint8_t gm_sgj6i64633q0l[11] = "gm_fs{}_{}";
const uint8_t gm_sglu5epjv38rl[92] = "` has a calling convention other than C, so it cannot be a second-class `fn` value (\302\24719.2)";
const uint8_t gm_sgniqritlkeqk[97] = "`and` cannot chain a result with an optional; convert it first: `x or !e` (\302\24710.4); this is `{}`";
const uint8_t gm_sgurqv8kb2rs7[32] = "the receiver and argument of `.";
const uint8_t gm_sh1to1i0u67lu[9] = "lanes_lt";
const uint8_t gm_sh2urbm3ndjnn[31] = "cannot index a value of type `";
const uint8_t gm_sh4sp5o4s4bj1[9] = "generic ";
const uint8_t gm_sha7302s2fme2[18] = "GIT_INDEX_FILE={}";
const uint8_t gm_shaeg96fl01va[6] = "gm_ft";
const uint8_t gm_shbfu7hj4uhkt[16] = "` needs a value";
const uint8_t gm_shde4bsckk9mt[4] = " | ";
const uint8_t gm_shdies4nuf4tc[8] = "lc_with";
const uint8_t gm_she92i1u1a4v5[30] = " (there are no truthy values)";
const uint8_t gm_shiueud3hvtif[49] = "`; a generic type is applied to its arguments: `";
const uint8_t gm_shkq4botdoed7[6] = "First";
const uint8_t gm_shlk3g0tk7m4f[31] = "__attribute__((noreturn)) void";
const uint8_t gm_shnmjdmsj431f[17] = "`-` on this type";
const uint8_t gm_sho5nuaja1vvf[5] = "self";
const uint8_t gm_shq89iblo3j6k[51] = "this pattern has {} elements, but the value has {}";
const uint8_t gm_shrtuk3jka1au[16] = "    memcpy(gm_g";
const uint8_t gm_shsifme8hcenm[17] = "cannot download ";
const uint8_t gm_shvak64vhokft[26] = "#define GM_RT_SEPARATE 1\012";
const uint8_t gm_si0mnqg6j1eu8[19] = "__atomic_fetch_add";
const uint8_t gm_si63pu8a73i54[73] = "if (sn{} != 0) (void)gm_safe_check_r(sp{}, gm_safe_bytes(sn{}, {}), {});";
const uint8_t gm_sibmp9mck7osv[13] = ".len != 0) {";
const uint8_t gm_sicuqs9kpmqsn[14] = "default_alloc";
const uint8_t gm_sigac1ehmei1f[69] = "` names a type; a local type may not have the name of a type (\302\2474.6)";
const uint8_t gm_siiqktevj2s2h[25] = "gm_fmin(gm_fmax((double)";
const uint8_t gm_sij2r6jhpquej[12] = "LaneConvert";
const uint8_t gm_sikspprj7od7l[43] = "destructuring needs a tuple, but this is `";
const uint8_t gm_sildigrhtv45e[18] = "const gm_type *vd";
const uint8_t gm_sio8t6i3tf974[11] = "AtomicRmw(";
const uint8_t gm_siot2vlveunn8[18] = "{} run, {} failed";
const uint8_t gm_sirg36m1q4cjm[55] = "cannot rename `{}`: a use at {}:{} is not a plain name";
const uint8_t gm_siselrhsqskvi[6] = "<li>\012";
const uint8_t gm_sisp52otedii5[23] = "-endian machine, but `";
const uint8_t gm_siv3d9he09v3r[44] = "`) is unused; write `_ = \342\200\246` to discard it";
const uint8_t gm_sivuq9c7rjrh5[16] = "--deny-warnings";
const uint8_t gm_sj2tf1ift8sga[21] = "the directory name `";
const uint8_t gm_sj36eemfvep3a[56] = "` is a built-in method of slices and strings: write `s.";
const uint8_t gm_sj486prdcn2go[14] = "the match arm";
const uint8_t gm_sj7i3vhsq2ifl[38] = "a compound assignment takes one place";
const uint8_t gm_sjdn5gs7lu39i[57] = "a tuple type must be either fully named or fully unnamed";
const uint8_t gm_sjeor15vsb5a9[21] = "((uint8_t *)&{}.ptr)";
const uint8_t gm_sjiqaj2pet9ol[65] = "` are error types neither of which lifts into the other (\302\24710.6)";
const uint8_t gm_sjjc564tiep5s[13] = "else-capture";
const uint8_t gm_sjk23rfp9022d[14] = ", precision: ";
const uint8_t gm_sjlm3iqiuuhuo[7] = "` in `";
const uint8_t gm_sjnv3p8t49clu[9] = "` needs ";
const uint8_t gm_sjqk113ohikfd[50] = "an enum's tag type must be an integer type, not `";
const uint8_t gm_sjqs7q3ostqbm[4] = "pub";
const uint8_t gm_sjrj6qdrion32[35] = "a defer is not directly in a block";
const uint8_t gm_sju4s3ndpnsge[107] = "the `else` of a pattern binding must leave the block: `return`, `break`, `continue` or `trap(\342\200\246)` (\302\2474.5)";
const uint8_t gm_sk0h761p8pjoe[43] = "` needs an array variable, not a temporary";
const uint8_t gm_sk4u34fs8qq60[38] = "__asm__ volatile ({} : {} : {} : {});";
const uint8_t gm_sk5b198l61a7j[42] = "    gm_safe_refresh_out_ptr({}, {}, {});\012";
const uint8_t gm_sk5bng3h8n2g7[6] = "thumb";
const uint8_t gm_sk88l68smd6kt[23] = "gamma: no input file\012\012";
const uint8_t gm_skbmmrtbskpao[8] = "-static";
const uint8_t gm_skem4050p6ec1[13] = "#define gm_g";
const uint8_t gm_skkqaektdhkn1[29] = "` leaves the package (\302\2473.2)";
const uint8_t gm_skmg81d57fq1r[31] = "element `{}` is supplied twice";
const uint8_t gm_skmsgkj4jeo7n[6] = "ccx{}";
const uint8_t gm_skq2b15b87en9[63] = "cannot use the path {}: No such file or directory (os error 2)";
const uint8_t gm_skqd6sribr4qj[32] = "its limits depend on the target";
const uint8_t gm_skqf89fdi6p8e[12] = "u << 64) | ";
const uint8_t gm_skr2kn3pd8es7[11] = "extern {};";
const uint8_t gm_skvqkn3gte5mk[11] = "variant {}";
const uint8_t gm_sl439hggqojfk[15] = "pack_rest_args";
const uint8_t gm_sl69n28ucapfg[21] = "((void *)(uintptr_t)";
const uint8_t gm_sl7p035rs001b[27] = "+refs/heads/*:refs/heads/*";
const uint8_t gm_sl8of2tnl835f[6] = "gm_pf";
const uint8_t gm_sla366gd7nphd[58] = "this points into a field of a `#packed` struct, where a `";
const uint8_t gm_slbqo2q5mg776[107] = "when a member of an inline tuple of `in` is a pattern, every member must be a pattern or a literal (\302\2477.7)";
const uint8_t gm_sligbvojecf44[15] = "write {} table";
const uint8_t gm_sliqgq722snd7[25] = "    *({} *)gm_out = {};\012";
const uint8_t gm_slpjnnki5g0r0[25] = "gm_safe_atomic_load_ptr(";
const uint8_t gm_slpo22sjs83b1[5] = "when";
const uint8_t gm_slq91lj6mcb34[17] = "    {} {} = {};\012";
const uint8_t gm_slrtg04n254p4[19] = " (already exists)\012";
const uint8_t gm_sm2q5304t3pab[26] = "`--toc` takes one section";
const uint8_t gm_sm3pe8sptk65k[24] = "` does not convert to `";
const uint8_t gm_sm5orhlj9roj4[73] = "`{}` is used after the temporary array it points into has ended (\302\24715.6)";
const uint8_t gm_sm8m4kp0f7r62[13] = "the builtin ";
const uint8_t gm_sm8t3g6c72ol4[62] = "the parameter `{}` must appear in the type the handler is for";
const uint8_t gm_smc854k364mj6[21] = " is a `usize`, but `";
const uint8_t gm_smf5jnr5ps1bl[5] = "gm_b";
const uint8_t gm_smo0ade7fakou[8] = "gm_cap_";
const uint8_t gm_smohsnbvmf059[10] = "heap_free";
const uint8_t gm_smptjqchq7bt0[47] = "((gm_closure){{(void *){}, (void *)&F.h, {}}})";
const uint8_t gm_smq2niiusplb0[40] = "void *{} = gm_resume(inst->fw, {}, {});";
const uint8_t gm_smu48daue2qai[6] = "using";
const uint8_t gm_sn0n6sp04joni[82] = "`or` binds more loosely than `..`; parenthesize the bound: `lo..(x or d)` (\302\2477.3)";
const uint8_t gm_sn0peadng5i31[3] = "-g";
const uint8_t gm_sn2gg3b98t635[21] = "gm_bt_top = B.prev; ";
const uint8_t gm_sn5sdd3ulbsoo[13] = "` is not one";
const uint8_t gm_sn790bmojc3gl[33] = "`{}` has no parameter named `{}`";
const uint8_t gm_sn7k3frnltojm[8] = "`@hash`";
const uint8_t gm_sn7tl9jolqoj1[3] = ".*";
const uint8_t gm_sn8alsh9na9ne[12] = "this atomic";
const uint8_t gm_sn9gq20tga4vu[35] = "{} {}; memcpy(&{}, {}, sizeof {});";
const uint8_t gm_snenkhfev166s[3] = "..";
const uint8_t gm_snf16gr70fhka[11] = "this guard";
const uint8_t gm_snh5ve0osdp08[7] = "`@asm`";
const uint8_t gm_snikjq3vkoue5[14] = "static_assert";
const uint8_t gm_snivf25e5fme8[6] = "first";
const uint8_t gm_snja4gioias3h[19] = "` is not an effect";
const uint8_t gm_snmep73bl34j8[7] = "</li>\012";
const uint8_t gm_snmm68ee1rq48[41] = " (the existing gamma.toml is unchanged)\012";
const uint8_t gm_snp0oqa4m79hk[6] = ":load";
const uint8_t gm_snp7ikulihr3k[4] = ": `";
const uint8_t gm_snps96dj7ecq0[17] = "the archive of `";
const uint8_t gm_sns75reqq32d2[4] = "inf";
const uint8_t gm_snsm8iph7dmmv[34] = "    int gm_en = gm_safe_enter();\012";
const uint8_t gm_snvdjaimbegbc[12] = "gm_sview vp";
const uint8_t gm_so2sjlodq81qn[13] = "NetLocalPort";
const uint8_t gm_so4il7qv5abqc[18] = ", (const void *)(";
const uint8_t gm_so5c2bcepn6c6[15] = "XDG_CACHE_HOME";
const uint8_t gm_so6e0kl9gkq21[46] = "use only one of `--path`, `--git` and `--url`";
const uint8_t gm_so6pn4351gvl0[9] = ".ptr, sn";
const uint8_t gm_so9fi6r28770a[3] = "((";
const uint8_t gm_soa9mnl4ahjud[8] = "static ";
const uint8_t gm_soaukr1udufqk[19] = "` has no method `.";
const uint8_t gm_sodq0gu838ini[139] = "`{}(x)` would be a conversion to a type parameter, which is not lossless for every type; use `x.trunc({})`, `x.sat({})` or `x.checked({})`";
const uint8_t gm_sog9gpimub31i[7] = "` -> `";
const uint8_t gm_sojts6dcvra33[35] = "` takes one value per element, so ";
const uint8_t gm_somon4mdq0gpj[24] = ", cx->env, cx->hctx, cx";
const uint8_t gm_son0j0k0t10ro[8] = "sha256:";
const uint8_t gm_soo5q2bffam33[33] = "unknown attribute `#{}` (\302\24720.2)";
const uint8_t gm_soqt3jnmovq5l[4] = "...";
const uint8_t gm_sov8mb7nclpkl[30] = " = gm_safe_stack_push(&gm_fc_";
const uint8_t gm_sovv48653dnju[40] = " must be parenthesized in this position";
const uint8_t gm_sp0iqkuu2lvpl[14] = "{}; otherwise";
const uint8_t gm_sp4acsbhsp3do[35] = "{} run, {} failed, {} filtered out";
const uint8_t gm_sp4nb7cm30kbc[36] = "    print(\"{}\");\012    eprint(\"{}\");\012";
const uint8_t gm_sp51dovg85ku9[40] = "empty string, expected a semver version";
const uint8_t gm_sp598n426d61b[40] = "` is already declared in the same scope";
const uint8_t gm_sp9acfc9ddurj[10] = "(void){};";
const uint8_t gm_spdm0kqdda6co[25] = "`; its dependencies are ";
const uint8_t gm_spdpobhso0dbc[10] = "GM_RESUME";
const uint8_t gm_speojrsjsem8a[50] = "internal error: formatted output does not lex: {}";
const uint8_t gm_spf5krhuq011v[11] = "`, not by ";
const uint8_t gm_spgnoteg4vcil[11] = "{}{} {}{};";
const uint8_t gm_spi29usah9aa9[106] = "`{}` is a value: is a `,` missing after the previous arm's body\077 A line break does not end an arm (\302\2472.8)";
const uint8_t gm_spj0hqsg585et[14] = "integer lanes";
const uint8_t gm_spk7me42st6ce[44] = "gm_mix64(h, (uint64_t)GM_LD(uintptr_t, {}))";
const uint8_t gm_spkcu8lv7g8jc[5] = "pn{}";
const uint8_t gm_spmgsv94458ho[59] = "memcpy((uint8_t *)&{} + {}, (uint8_t *)&{} + {} * {}, {});";
const uint8_t gm_spni6j7splqto[8] = " takes ";
const uint8_t gm_sppi3p46qtdlg[16] = "borrowed_params";
const uint8_t gm_sq0h7jjc6dtk5[4] = " lo";
const uint8_t gm_sq7ohh8h77bn7[26] = "compiler/interp/memory.gm";
const uint8_t gm_sqbstqdssta1a[48] = "an install is not in the install list of a with";
const uint8_t gm_sqfe8a5cd6b60[7] = "needs ";
const uint8_t gm_sqh0568fl8oao[14] = "this coercion";
const uint8_t gm_sqhe7365v82gi[16] = "this assignment";
const uint8_t gm_sqkk84ckt4rm6[46] = "`@prefetch` takes one pointer: `@prefetch(p)`";
const uint8_t gm_sqlk0h0kae56e[8] = "NetSend";
const uint8_t gm_sqmr87iegdcns[7] = "naming";
const uint8_t gm_sqn4031c223rk[13] = "; size_t evn";
const uint8_t gm_sqqfe3o1gh1ab[55] = "foreign function `{}` cannot be called at compile time";
const uint8_t gm_sqtojn396s09d[11] = "copy_elems";
const uint8_t gm_squ7ob8ltdkn4[20] = "`git {}` failed: {}";
const uint8_t gm_sqvb27hiolbh8[11] = "soa_expand";
const uint8_t gm_sr0u787bpqkqg[28] = "`@fiber` with this function";
const uint8_t gm_sr16qvb2o4056[53] = "{{ typedef char {} __attribute__((vector_size(16)));";
const uint8_t gm_sr2ptnspelf8s[98] = "dependency cycle: `{}` is constructed while the default of one of its fields is evaluated (\302\2473.4)";
const uint8_t gm_sr3s1oi48i6m6[16] = "%{} = wrap {}{}";
const uint8_t gm_sr5j1k0g236qh[68] = "`.round` converts to an integer; for the nearest `{}` use `.to({})`";
const uint8_t gm_sr5s632lvio16[62] = "`{}` is a function, which is not a value to format (\302\24721.6.1)";
const uint8_t gm_sr7ga013iei9a[4] = "))(";
const uint8_t gm_sr9i7j9bpmaec[11] = "` (\302\24714.6)";
const uint8_t gm_sragmmlrm20js[3] = "}`";
const uint8_t gm_srb0ps8mir4li[9] = "();\012    ";
const uint8_t gm_srbp7aar5n2sa[14] = "replace_alloc";
const uint8_t gm_sreie3avjjb9l[64] = "        gm_buf b = {0};\012        gm_buf_push(&b, \"error: \", 7);\012";
const uint8_t gm_srge6muj16eos[31] = "typedef struct{} {{ {} }} {};\012";
const uint8_t gm_srgf2amtue2e1[57] = "        {{&{}, (const void *)({}), {}, {}, {}ULL, {}}},\012";
const uint8_t gm_srhtnnu7r6ead[20] = "check_import_cycles";
const uint8_t gm_srkvn420e4huu[26] = "this is nested more than ";
const uint8_t gm_srm32inqe4h6s[10] = "  import ";
const uint8_t gm_srrkjtivok8h4[9] = " literal";
const uint8_t gm_srs1vrn2uaams[2] = "^";
const uint8_t gm_srtlfdmpif4qk[9] = "quickfix";
const uint8_t gm_srv5rbhjb8ns5[15] = "{{{}, {}, {}}}";
const uint8_t gm_ss41pl5vtg7un[72] = "    if (gm_unw.kind == GM_RESUME) { gm_unw.kind = GM_NONE; gm_with_go(&";
const uint8_t gm_ss6dev5u7tl99[12] = "ThreadYield";
const uint8_t gm_ss7iv2kssvf80[7] = "rev = ";
const uint8_t gm_ss7r3ipjqt74o[62] = "    uintptr_t na = {}, nb = {};\012    gm_sview va = a, vb = b;\012";
const uint8_t gm_ss9vj0o06n3e8[8] = "--proto";
const uint8_t gm_ssa0pabeurppq[20] = "static {}int {}({})";
const uint8_t gm_ssd7gce6jed13[7] = " -> {}";
const uint8_t gm_sse9dgkusbtnf[5] = "Last";
const uint8_t gm_ssgeom7733jik[5] = "Wrap";
const uint8_t gm_sshop8kf5qfhm[63] = "the fields of this `#bits` struct use {} bits, but `{}` has {}";
const uint8_t gm_ssj1mfqvo884a[62] = "this address of `{}` is returned, but `{}` ends with the call";
const uint8_t gm_ssr6vk8erbj18[13] = "` has type `";
const uint8_t gm_sss3bmvruos1t[9] = "  {} :: ";
const uint8_t gm_sss60if2anvc8[5] = "PATH";
const uint8_t gm_sst2khrvr4nus[10] = "argument ";
const uint8_t gm_ssvvtpgta681j[19] = "<h3 id=\"{}\"><code>";
const uint8_t gm_st3m5olipe6ov[17] = "missing element ";
const uint8_t gm_st3mnofi7dhrs[19] = "includeDeclaration";
const uint8_t gm_st5ngsmk07040[8] = "->arg[k";
const uint8_t gm_st78509mboaa4[22] = "gm_bitreverse({}, {})";
const uint8_t gm_statjrbfbnhar[11] = "(({}){}LL)";
const uint8_t gm_stgdc102al061[15] = ", (uint32_t)ts";
const uint8_t gm_stklgu6kchs7r[49] = ")` needs an enum without payloads, but variant `";
const uint8_t gm_stobu0djed6ck[10] = " elements";
const uint8_t gm_stou2bl2ross2[70] = "this slice of a temporary array is stored where it outlives the array";
const uint8_t gm_stpspajee50on[83] = "`{}` needs a `bool`, an optional or a result on its left, but this is `{}` (\302\2477.8)";
const uint8_t gm_stqvtvp1hc371[12] = "\012  package ";
const uint8_t gm_str717877u0ac[70] = "(void) { return (gm_sptr){(uintptr_t)&errno, GM_SAFE_FOREIGN_CAP}; }\012";
const uint8_t gm_strcbt1c3upss[4] = "../";
const uint8_t gm_stsvc1ssgs83i[62] = "assigning to {} places needs a tuple of {} elements, not `{}`";
const uint8_t gm_sttasaa2bp05i[22] = "signatureHelpProvider";
const uint8_t gm_su50gais1htu0[38] = "` is not a C-compatible type (\302\24719.1)";
const uint8_t gm_su5bsj1nioctr[22] = "`#soa` cannot store `";
const uint8_t gm_su66bdcms0hot[28] = "static GM_TLS uint8_t gm_gi";
const uint8_t gm_su6ol10q7la3d[7] = "; use ";
const uint8_t gm_su7tg2occn1k0[15] = "install decls ";
const uint8_t gm_su8mkvs9pi0v1[18] = "unknown name `{}`";
const uint8_t gm_sucip17pohakb[22] = "{}{} {}({}) {{ {} }}\012";
const uint8_t gm_sueu6j10ivm5f[41] = "    if ({}[{}] != {}[{}]) return false;\012";
const uint8_t gm_sujs43rrijg57[102] = "static bool {}(void *code, void *env, gm_node *cx, const gm_type *t, const void *v, const gm_spec *s)";
const uint8_t gm_sukriak12588g[5] = "ev{}";
const uint8_t gm_suma2jmsqofqr[93] = "`{}` is used after a call of `{}`, which may free or move the memory it points into (\302\24715.7)";
const uint8_t gm_sunidvof1bsgr[33] = "`return` needs a value of type `";
const uint8_t gm_sup5ecv5jiqbn[119] = "    uintptr_t m = na < nb \077 na : nb;\012    int c = m == 0 \077 0 : memcmp(pa, pb, m);\012    return c != 0 \077 c < 0 : na < nb;\012";
const uint8_t gm_sup9bfr0np428[9] = "{} in {}";
const uint8_t gm_surmvto4bkupk[38] = "    gm_safe_init_statics(gm_sd, {});\012";
const uint8_t gm_surt6bemh510v[31] = "`{}` needs {} type argument(s)";
const uint8_t gm_sv66c8ae6kvdq[19] = "(*(const {} *)a{})";
const uint8_t gm_sv732pptj1lih[10] = "item_json";
const uint8_t gm_sv7dgo8dqnob9[24] = "`return ()` is `return`";
const uint8_t gm_sv8h6uqv71uc1[13] = "make_aligned";
const uint8_t gm_svaaloo7n72id[9] = "{} = {}\012";
const uint8_t gm_svb4l7qho0a9o[16] = " is not a local";
const uint8_t gm_svc4683ihq7oh[7] = ") / 8;";
const uint8_t gm_svd9icup57bmm[27] = "lane {} does not exist: {}";
const uint8_t gm_svk1fq3llqdta[10] = "refs/tags";
const uint8_t gm_svlbiokurll04[12] = "parameter `";
void *const gm_hdc8vom6of5j[] = {(void *)gm_dtc8vom6of5j_0, (void *)gm_dtc8vom6of5j_1};
void *const gm_hdi89od33hkv[] = {(void *)gm_dti89od33hkv_0};
void *const gm_hl25ftv88h4s_sso7d0d[] = {(void *)gm_f_for_body_qto78er_sso7d0d};
void *const gm_hlbbqviaeeu5[] = {(void *)gm_f_for_body_rlj6k0d};
void *const gm_hlcjdji44r3h[] = {(void *)gm_f_for_body_qe1ttcc};
void *const gm_hlfhtq9vee81[] = {(void *)gm_f_for_body_48j23nk};
void *const gm_hltts3assvi4[] = {(void *)gm_f_for_body_ivv15ad};
