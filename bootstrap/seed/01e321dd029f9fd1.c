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
GM_API gm_sptr gm_safe_heap_part(gm_sptr p, size_t size, const char *file, uint32_t line, uint32_t col);
GM_API void gm_safe_heap_part_end(gm_sptr p, const char *file, uint32_t line, uint32_t col);
GM_API void gm_safe_heap_parts_end(gm_sptr whole, const char *file, uint32_t line, uint32_t col);
GM_API gm_sptr gm_safe_heap_remap(gm_sptr p, size_t old_sz, size_t new_sz, size_t align);

static inline gm_sptr gm_safe_ptr_add(gm_sptr p, uintptr_t n) { return (gm_sptr){p.ptr + n, p.cap}; }
static inline gm_sptr gm_safe_ptr_tag(gm_sptr p) { return (gm_sptr){p.ptr | GM_PTR_TAG_BIT, p.cap}; }
static inline gm_sptr gm_safe_ptr_untag(gm_sptr p) { return (gm_sptr){p.ptr & ~GM_PTR_TAG_BIT, p.cap}; }
static inline bool gm_safe_ptr_tagged(gm_sptr p) { return (p.ptr & GM_PTR_TAG_BIT) != 0; }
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
GM_API_VAR GM_TLS gm_safe_thread gm_safe_me;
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
    uintptr_t addr = p.ptr & ~GM_PTR_TAG_BIT;
    if (__builtin_expect(addr != (c->lo & ~GM_PTR_TAG_BIT), 0))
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
typedef struct { const void *f0; uint8_t f1[8]; } gm_c6mgd0fj5ak_t;
typedef struct gm_cs6mnftt383dnt { void * f0; void * f1; } gm_cs6mnftt383dnt;
typedef struct { uint64_t f0; uint64_t f1; } gm_t2lqu8jsj511d;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint64_t v0; } f1; } gm_t8c5h7u09n10a;
typedef struct { uint64_t a[1]; } gm_ti32ikugr0asu;
typedef struct { uint8_t a[64]; } gm_tsn02dhhitgs4;
_Static_assert(sizeof(gm_cs6mnftt383dnt) == 16 && _Alignof(gm_cs6mnftt383dnt) == 8 && offsetof(gm_cs6mnftt383dnt, f0) == 0 && offsetof(gm_cs6mnftt383dnt, f1) == 8, "layout of `Allocator`");
typedef struct gm_cssufuop7ld70p { gm_cs6mnftt383dnt f0; } gm_cssufuop7ld70p;
typedef struct { gm_t3mf58gv9kf3n f0; } gm_t2cmv53p8kr8d;
_Static_assert(sizeof(gm_t2lqu8jsj511d) == 16 && _Alignof(gm_t2lqu8jsj511d) == 8 && offsetof(gm_t2lqu8jsj511d, f0) == 0 && offsetof(gm_t2lqu8jsj511d, f1) == 8, "layout of `(u64, u64)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t8c5h7u09n10a) == 16 && _Alignof(gm_t8c5h7u09n10a) == 8 && offsetof(gm_t8c5h7u09n10a, f0) == 0 && offsetof(gm_t8c5h7u09n10a, f1) == 8, "layout of `ParseError`");
_Static_assert(sizeof(gm_ti32ikugr0asu) == 8 && _Alignof(gm_ti32ikugr0asu) == 8 && offsetof(gm_ti32ikugr0asu, a) == 0, "layout of `[1]u64`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_tsn02dhhitgs4) == 64 && _Alignof(gm_tsn02dhhitgs4) == 1 && offsetof(gm_tsn02dhhitgs4, a) == 0, "layout of `[64]u8`");
_Static_assert(sizeof(gm_cssufuop7ld70p) == 16 && _Alignof(gm_cssufuop7ld70p) == 8 && offsetof(gm_cssufuop7ld70p, f0) == 0, "layout of `Trapping`");
_Static_assert(sizeof(gm_t2cmv53p8kr8d) == 16 && _Alignof(gm_t2cmv53p8kr8d) == 8 && offsetof(gm_t2cmv53p8kr8d, f0) == 0, "layout of `Trapping`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
typedef struct { uint64_t f0; uint64_t f1; gm_trqfvmjtt4sij f2; } gm_tpaa0fuaosc70;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
_Static_assert(sizeof(gm_tpaa0fuaosc70) == 56 && _Alignof(gm_tpaa0fuaosc70) == 8 && offsetof(gm_tpaa0fuaosc70, f0) == 0 && offsetof(gm_tpaa0fuaosc70, f1) == 8 && offsetof(gm_tpaa0fuaosc70, f2) == 16, "layout of `Powers`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t8c5h7u09n10a v0; gm_tbci5ospk5nnn v1; } f1; } gm_tpu6cltiv9ifc;
_Static_assert(sizeof(gm_tpu6cltiv9ifc) == 56 && _Alignof(gm_tpu6cltiv9ifc) == 8 && offsetof(gm_tpu6cltiv9ifc, f0) == 0 && offsetof(gm_tpu6cltiv9ifc, f1) == 8, "layout of `ParseError!Int`");
struct gm_fr_add_rukn8ev {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_allocator_2ivv0j1 {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_chunk_ed2cq73 {
    gm_frame h;
    gm_t2lqu8jsj511d ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_current_pun0isb {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_a9uq16m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_bmj0um5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_powers_hr8r6np {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_r70pji5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_v2ik7pl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_digit_value_oeauguv {
    gm_frame h;
    uint32_t ret;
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
struct gm_fr_empty_slice_c8h0sd2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_from_digits_jlb6pd5 {
    gm_frame h;
    gm_tbci5ospk5nnn l5; /* z */
    gm_tbci5ospk5nnn l6; /* lo */
    gm_tbci5ospk5nnn l7; /* z */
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
struct gm_fr_list_ghuba9i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_parse_len0glb {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* digits */
    gm_tpaa0fuaosc70 l7; /* p */
    gm_tbci5ospk5nnn l8; /* z */
    gm_tpu6cltiv9ifc ret;
};
struct gm_fr_power_uiv65j0 {
    gm_frame h;
    gm_tbci5ospk5nnn l2; /* next */
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_powers_8t4oijk {
    gm_frame h;
    gm_tpaa0fuaosc70 ret;
    gm_trqfvmjtt4sij w0;
};
struct gm_fr_push_33sq608 {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_7o6oubd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_digits_dpepm9q {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_t83rg2m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3cp9o8d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hvk9f35 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_trq7lbp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reserve_d1qo8mf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_reserve_nfvqel3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_trapping_6oah7tu {
    gm_frame h;
    gm_t2cmv53p8kr8d ret;
};
struct gm_fr_write_mag_hv1r537 {
    gm_frame h;
    gm_tbci5ospk5nnn l6; /* lo */
    gm_trqfvmjtt4sij l8; /* parts */
    gm_tsn02dhhitgs4 l16; /* digits */
    gm_b0_1 ret;
};
struct gm_fr_write_oagjfvs {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tpaa0fuaosc70 l3; /* p */
    gm_tbci5ospk5nnn l4; /* work */
    gm_b0_1 ret;
};
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_cs6mnftt383dnt gm_f_allocator_2ivv0j1(void * a0);
__attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_chunk_ed2cq73(uint32_t a0);
__attribute__((aligned(4))) void gm_f_clone_miu4phj(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_clone_miu4phj_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_clone_miu4phj_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_clone_miu4phj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pun0isb(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0);
inline __attribute__((aligned(4))) void gm_f_deinit_a9uq16m(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
__attribute__((aligned(4))) void gm_f_deinit_powers_hr8r6np(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_r70pji5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
__attribute__((aligned(4))) uint32_t gm_f_digit_value_oeauguv(uint8_t a0);
__attribute__((aligned(4))) uint64_t gm_f_div_limb_4qvm6h9(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_div_rem_dg65a5k(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_div_rem_dg65a5k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_empty_req518t(void *gm_out, gm_cs6mnftt383dnt a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c8h0sd2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) void gm_f_from_digits_jlb6pd5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_from_digits_jlb6pd5_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_from_digits_jlb6pd5_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_from_digits_jlb6pd5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_list_ghuba9i_sj8os3n(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sj8os3n(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mag_add_aj3v12j_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mul_limb_di92u1u(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mul_limb_di92u1u_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mul_limb_di92u1u_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mul_limb_di92u1u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mul_nvid5c7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mul_nvid5c7_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mul_nvid5c7_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mul_nvid5c7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_norm_2c73j8u(void * a0);
__attribute__((aligned(4))) void gm_f_parse_len0glb(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_parse_len0glb_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_parse_len0glb_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_parse_len0glb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1);
__attribute__((aligned(4))) void gm_f_power_uiv65j0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_power_uiv65j0_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_power_uiv65j0_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_power_uiv65j0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_powers_8t4oijk(void *gm_out, uint32_t a0, gm_cs6mnftt383dnt a1);
__attribute__((aligned(4))) gm_tpaa0fuaosc70 gm_f_powers_8t4oijk_c(uint32_t a0, gm_cs6mnftt383dnt a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_33sq608(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_33sq608_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_33sq608_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_33sq608_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_digits_dpepm9q(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_digits_dpepm9q_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_digits_dpepm9q_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_digits_dpepm9q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_trq7lbp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_trq7lbp_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_trq7lbp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_trq7lbp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_nfvqel3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
inline __attribute__((aligned(4))) gm_cssufuop7ld70p gm_f_trapping_6oah7tu(gm_cs6mnftt383dnt a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_mag_hv1r537(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, void * a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_mag_hv1r537_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, void * a3, uint64_t a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
extern const gm_c6mgd0fj5ak_t gm_c6mgd0fj5ak[1] __attribute__((aligned(8)));
extern void *const gm_hd3vv13rje3f[];
extern const uint8_t gm_s9na1al6msa27[27];
extern const char gm_srcdlo4gvcun8an[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcrgc9bkquf6nr[];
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
    struct gm_fr_current_3k4dvai F;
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_s8bq5vr(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
    struct gm_fr_current_3k4dvai F;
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0) {
    struct gm_fr_current_3k4dvai F;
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
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_pun0isb(void *env, gm_node *cx, gm_node *inst, gm_t2cmv53p8kr8d a0) {
    struct gm_fr_current_pun0isb F;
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
inline __attribute__((aligned(4))) void gm_f_deinit_a9uq16m(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_a9uq16m F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)48ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)8ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_c8h0sd2();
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
inline __attribute__((aligned(4))) void gm_f_deinit_r70pji5(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_r70pji5 F;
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
        uint64_t r15; bool o16 = __builtin_mul_overflow(((uint64_t)1ULL), t14, &r15);
        if (o16) gm_trap("integer overflow in `*`", gm_srcrgc9bkquf6nr, 162, 64);
        uint64_t t17 = r15;
        void * t18 = t7;
        gm_b0_1 t19;
        ((void (*)(void *, void *, uint64_t, uint64_t))t18)(t9, t12, t17, ((uint64_t)1ULL));
    }
    void * t20 = gm_l0;
    gm_b16_8 t21 = gm_f_empty_slice_ijtp9lo();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c8h0sd2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_c8h0sd2 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_tbci5ospk5nnn t2;
        gm_f_new_20tfatq((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    unsigned __int128 t4 = gm_l0;
    gm_b0_1 t5 = gm_f_set_magnitude_5v6iov4((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_tbci5ospk5nnn t2;
        gm_f_new_20tfatq_s3ehn79((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    unsigned __int128 t4 = gm_l0;
    gm_b0_1 t5 = gm_f_set_magnitude_5v6iov4_s3ehn79((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_tbci5ospk5nnn t2;
        gm_f_new_20tfatq_s8bq5vr((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    unsigned __int128 t4 = gm_l0;
    gm_b0_1 t5 = gm_f_set_magnitude_5v6iov4_s8bq5vr((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_tbci5ospk5nnn t2;
        gm_f_new_20tfatq_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    unsigned __int128 t4 = gm_l0;
    gm_b0_1 t5 = gm_f_set_magnitude_5v6iov4_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l1), 48);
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
inline __attribute__((aligned(4))) void gm_f_list_ghuba9i_sj8os3n(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ghuba9i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_c8h0sd2();
    gm_t3mf58gv9kf3n t3 = gm_f_current_pun0isb(NULL, cx->hctx, cx, GM_LD(gm_t2cmv53p8kr8d, cx->env));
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
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
    gm_t3mf58gv9kf3n t3 = gm_f_current_pun0isb(NULL, cx->hctx, cx, GM_LD(gm_t2cmv53p8kr8d, cx->env));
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
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_uvfu1k1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ijtp9lo();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_33sq608(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_33sq608 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_c8h0sd2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_trq7lbp((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)&F.l1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_33sq608_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_33sq608 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_c8h0sd2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_trq7lbp_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)&F.l1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_33sq608_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_33sq608 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_c8h0sd2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_trq7lbp_s8bq5vr((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)&F.l1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_33sq608_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_33sq608 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_c8h0sd2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_trq7lbp_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)&F.l1), 48);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_t83rg2m_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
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
        gm_b0_1 t11 = gm_f_regrow_3cp9o8d_s3ehn79((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3cp9o8d_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)1ULL), ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_trq7lbp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_trq7lbp F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_trq7lbp_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_trq7lbp F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s3ehn79((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_trq7lbp_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_trq7lbp F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_s8bq5vr((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_trq7lbp_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_trq7lbp F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_reserve_d1qo8mf_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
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
    gm_b0_1 t17 = gm_f_regrow_3cp9o8d_s3ehn79((void *)NULL, cx, NULL, t13, t14, t16);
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
inline __attribute__((aligned(4))) gm_t2lqu8jsj511d gm_f_chunk_ed2cq73(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_chunk_ed2cq73 F;
    uint32_t gm_l0; /* base */
    unsigned __int128 gm_l1; /* p */
    uint64_t gm_l2; /* k */
    GM_STACK_CHECK_SHALLOW(&F, 265u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t t5 = gm_l0;
    unsigned __int128 t6 = (unsigned __int128)t5;
    gm_l1 = t6;
    gm_l2 = ((uint64_t)1ULL);
    {
        for (;;) {
            unsigned __int128 t7 = gm_l1;
            uint32_t t8 = gm_l0;
            unsigned __int128 t9 = (unsigned __int128)t8;
            unsigned __int128 r10; bool o11 = __builtin_mul_overflow(t7, t9, &r10);
            if (o11) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 13, 11);
            unsigned __int128 t12 = r10;
            unsigned __int128 t13 = (unsigned __int128)((uint64_t)18446744073709551615ULL);
            uint8_t t14 = (t12 <= t13);
            if (!t14) {
                goto gm_lb1;
            }
            {
                unsigned __int128 t15 = gm_l1;
                uint32_t t16 = gm_l0;
                unsigned __int128 t17 = (unsigned __int128)t16;
                unsigned __int128 r18; bool o19 = __builtin_mul_overflow(t15, t17, &r18);
                if (o19) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 14, 9);
                unsigned __int128 t20 = r18;
                gm_l1 = t20;
                uint64_t t21 = gm_l2;
                uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
                if (o23) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 15, 9);
                uint64_t t24 = r22;
                gm_l2 = t24;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    unsigned __int128 t25 = gm_l1;
    uint64_t t26 = (uint64_t)t25;
    uint64_t t27 = gm_l2;
    gm_t2lqu8jsj511d t28;
    GM_ST(uint64_t, ((uint8_t *)&t28 + 0), t26);
    GM_ST(uint64_t, ((uint8_t *)&t28 + 8), t27);
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_deinit_powers_hr8r6np(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_powers_hr8r6np F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    uint64_t gm_l3; /* i */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = ((uint64_t)0ULL);
    void * t7 = gm_l0;
    uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t7) + 16) + 8));
    gm_l1 = t8;
    {
        for (;;) {
            uint64_t t9 = gm_l2;
            uint64_t t10 = gm_l1;
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t12 = gm_l2;
                        gm_l3 = t12;
                        void * t13 = gm_l0;
                        void * t14 = GM_LD(void *, (((uint8_t *)t13) + 16));
                        uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 16) + 8));
                        uint64_t t16 = gm_l3;
                        if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srcdlo4gvcun8an, 41, 31);
                        void * t17 = (void *)(((uint8_t *)t14) + (uintptr_t)t16 * 48);
                        gm_f_deinit_bmj0um5(t17);
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcdlo4gvcun8an, 41, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t18 = gm_l2;
            uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t19;
        }
    }
gm_lb1:;
    void * t20 = gm_l0;
    void * t21 = (void *)(((uint8_t *)t20) + 16);
    gm_f_deinit_a9uq16m(t21);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint32_t gm_f_digit_value_oeauguv(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_digit_value_oeauguv F;
    uint8_t gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 47u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            uint8_t t8 = gm_l0;
            uint8_t t9 = (t8 >= ((uint8_t)48ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint8_t t10 = gm_l0;
            uint8_t t11 = (t10 <= ((uint8_t)57ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint8_t t12 = gm_l0;
            uint8_t x15 = t12;
            uint8_t r13 = (uint8_t)(x15 - ((uint8_t)48ULL)); bool o14 = r13 > x15;
            if (o14) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 131, 43);
            uint8_t t16 = r13;
            uint32_t t17 = (uint32_t)t16;
            F.ret = t17;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t18 = gm_l0;
            uint8_t t19 = (t18 >= ((uint8_t)97ULL));
            if (!t19) {
                goto gm_lb4;
            }
            uint8_t t20 = gm_l0;
            uint8_t t21 = (t20 <= ((uint8_t)122ULL));
            if (!t21) {
                goto gm_lb4;
            }
            uint8_t t22 = gm_l0;
            uint8_t x25 = t22;
            uint8_t r23 = (uint8_t)(x25 - ((uint8_t)97ULL)); bool o24 = r23 > x25;
            if (o24) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 132, 43);
            uint8_t t26 = r23;
            uint32_t t27 = (uint32_t)t26;
            uint32_t r28; bool o29 = __builtin_add_overflow(t27, ((uint32_t)10ULL), &r28);
            if (o29) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 132, 39);
            uint32_t t30 = r28;
            F.ret = t30;
            goto gm_fret;
        }
gm_lb4:;
    }
gm_lb3:;
    {
        {
            uint8_t t31 = gm_l0;
            uint8_t t32 = (t31 >= ((uint8_t)65ULL));
            if (!t32) {
                goto gm_lb6;
            }
            uint8_t t33 = gm_l0;
            uint8_t t34 = (t33 <= ((uint8_t)90ULL));
            if (!t34) {
                goto gm_lb6;
            }
            uint8_t t35 = gm_l0;
            uint8_t x38 = t35;
            uint8_t r36 = (uint8_t)(x38 - ((uint8_t)65ULL)); bool o37 = r36 > x38;
            if (o37) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 133, 43);
            uint8_t t39 = r36;
            uint32_t t40 = (uint32_t)t39;
            uint32_t r41; bool o42 = __builtin_add_overflow(t40, ((uint32_t)10ULL), &r41);
            if (o42) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 133, 39);
            uint32_t t43 = r41;
            F.ret = t43;
            goto gm_fret;
        }
gm_lb6:;
    }
gm_lb5:;
    F.ret = ((uint32_t)99ULL);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_from_digits_jlb6pd5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, void * a2) {
    struct gm_fr_from_digits_jlb6pd5 F;
    gm_b16_8 gm_l0; /* d */
    uint32_t gm_l1; /* base */
    void * gm_l2; /* p */
    uint64_t gm_l3; /* k */
    uint64_t gm_l4; /* cut */
    uint64_t gm_l8; /* acc */
    uint64_t gm_l9; /* mult */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    GM_STACK_CHECK(&F, 874u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    void * t12 = gm_l2;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 8));
    uint64_t r14; bool o15 = __builtin_mul_overflow(t13, ((uint64_t)40ULL), &r14);
    if (o15) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 175, 16);
    uint64_t t16 = r14;
    uint8_t t17 = (t11 > t16);
    if (t17) {
        {
            gm_l3 = ((uint64_t)0ULL);
            {
                for (;;) {
                    void * t19 = gm_l2;
                    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t19) + 8));
                    uint64_t t21 = gm_l3;
                    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
                    if (o23) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 178, 28);
                    uint64_t t24 = r22;
                    unsigned __int128 n25 = (unsigned __int128)t24;
                    if (n25 >= 64) gm_trap_shift((uint64_t)n25, "usize", gm_srcdlo4gvcun8an, 178, 15);
                    uint64_t r26 = (uint64_t)((uint64_t)t20 << (int)n25);
                    bool o27 = (uint64_t)(r26 >> (int)n25) != t20;
                    if (o27) gm_trap("integer overflow in `<<`", gm_srcdlo4gvcun8an, 178, 15);
                    uint64_t t28 = r26;
                    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 178, 38);
                    uint64_t t30 = (uint64_t)(t29 / ((uint64_t)2ULL));
                    uint8_t t31 = (t28 <= t30);
                    if (!t31) {
                        goto gm_lb2;
                    }
                    {
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 178, 50);
                        uint64_t t35 = r33;
                        gm_l3 = t35;
                    }
gm_lb4:;
                }
            }
gm_lb2:;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            void * t37 = gm_l2;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 8));
            uint64_t t39 = gm_l3;
            unsigned __int128 n40 = (unsigned __int128)t39;
            if (n40 >= 64) gm_trap_shift((uint64_t)n40, "usize", gm_srcdlo4gvcun8an, 179, 25);
            uint64_t r41 = (uint64_t)((uint64_t)t38 << (int)n40);
            bool o42 = (uint64_t)(r41 >> (int)n40) != t38;
            if (o42) gm_trap("integer overflow in `<<`", gm_srcdlo4gvcun8an, 179, 25);
            uint64_t t43 = r41;
            uint64_t x46 = t36;
            uint64_t r44 = (uint64_t)(x46 - t43); bool o45 = r44 > x46;
            if (o45) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 179, 16);
            uint64_t t47 = r44;
            gm_l4 = t47;
            {
                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t50 = gm_l4;
                uint64_t t51 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t52 = (uintptr_t)t50;
                if (t51 > t52 || t52 > (uintptr_t)t49) gm_trap_slice(t51, t52, t49, gm_srcdlo4gvcun8an, 180, 26);
                uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t54;
                GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t48 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
                uint32_t t55 = gm_l1;
                void * t56 = gm_l2;
                gm_tbci5ospk5nnn t57;
                gm_f_from_digits_jlb6pd5((void *)&t57, (void *)NULL, cx, NULL, t54, t55, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t57;
            }
            {
                void * t58 = (void *)((uint8_t *)&F.l5);
                void * t59 = gm_l2;
                uint64_t t60 = gm_l3;
                gm_tbci5ospk5nnn t61;
                gm_f_power_uiv65j0((void *)&t61, (void *)NULL, cx, NULL, t59, t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t62 = gm_f_mul_nvid5c7((void *)NULL, cx, NULL, t58, &t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t63 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t65 = gm_l4;
                uint64_t t66 = (uintptr_t)t65;
                uint64_t t67 = (uintptr_t)t64;
                if (t66 > t67 || t67 > (uintptr_t)t64) gm_trap_slice(t66, t67, t64, gm_srcdlo4gvcun8an, 182, 27);
                uint64_t t68 = ((uintptr_t)t64) - (uintptr_t)t65;
                gm_b16_8 t69;
                GM_ST(void *, (uint8_t *)&t69, (void *)(((uint8_t *)t63 + (uintptr_t)t65 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(t68));
                uint32_t t70 = gm_l1;
                void * t71 = gm_l2;
                gm_tbci5ospk5nnn t72;
                gm_f_from_digits_jlb6pd5((void *)&t72, (void *)NULL, cx, NULL, t69, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l6 = t72;
            }
            {
                void * t73 = (void *)((uint8_t *)&F.l5);
                gm_b0_1 t74 = gm_f_add_rukn8ev((void *)NULL, cx, NULL, t73, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l6)));
                if (gm_unw.kind) {
                    goto gm_ld18_1;
                }
            }
            {
                memmove(&F.ret, ((uint8_t *)&F.l5), 48);
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                goto gm_ld18_1;
            }
        }
        {
            void * t76 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_bmj0um5(t76);
        }
        goto gm_ls77;
gm_ld18_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t79 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_bmj0um5(t79);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls77:;
gm_lb1:;
    }
    {
        gm_tbci5ospk5nnn t80;
        gm_f_new_20tfatq((void *)&t80, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t80;
    }
    gm_l8 = ((uint64_t)0ULL);
    gm_l9 = ((uint64_t)1ULL);
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l10 = t81;
    {
        for (;;) {
            uint64_t t82 = gm_l11;
            uint64_t t83 = gm_l10;
            uint8_t t84 = (t82 < t83);
            if (!t84) {
                goto gm_lb5;
            }
            {
                {
                    {
                        uint64_t t85 = gm_l11;
                        gm_l12 = t85;
                        uint64_t t86 = gm_l8;
                        uint32_t t87 = gm_l1;
                        uint64_t t88 = (uint64_t)t87;
                        uint64_t r89; bool o90 = __builtin_mul_overflow(t86, t88, &r89);
                        if (o90) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 192, 15);
                        uint64_t t91 = r89;
                        void * t92 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t94 = gm_l12;
                        uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)t92) + (uintptr_t)t94 * 1));
                        uint64_t t96 = (uint64_t)t95;
                        uint64_t r97; bool o98 = __builtin_add_overflow(t91, t96, &r97);
                        if (o98) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 192, 15);
                        uint64_t t99 = r97;
                        gm_l8 = t99;
                        uint64_t t100 = gm_l9;
                        uint32_t t101 = gm_l1;
                        uint64_t t102 = (uint64_t)t101;
                        uint64_t r103; bool o104 = __builtin_mul_overflow(t100, t102, &r103);
                        if (o104) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 193, 9);
                        uint64_t t105 = r103;
                        gm_l9 = t105;
                        uint64_t t106 = gm_l12;
                        uint64_t r107; bool o108 = __builtin_add_overflow(t106, ((uint64_t)1ULL), &r107);
                        if (o108) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 194, 13);
                        uint64_t t109 = r107;
                        void * t110 = gm_l2;
                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)t110) + 8));
                        if (t111 == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 194, 12);
                        uint64_t t112 = (uint64_t)(t109 % t111);
                        uint8_t t113 = ((t112 == ((uint64_t)0ULL)));
                        if (t113) {
                            void * t114 = (void *)((uint8_t *)&F.l7);
                            uint64_t t115 = gm_l9;
                            uint64_t t116 = gm_l8;
                            gm_b0_1 t117 = gm_f_push_digits_dpepm9q((void *)NULL, cx, NULL, t114, t115, t116);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l8 = ((uint64_t)0ULL);
                            gm_l9 = ((uint64_t)1ULL);
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srcdlo4gvcun8an, 191, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t118 = gm_l11;
            uint64_t t119 = (uint64_t)((uint64_t)t118 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t119;
        }
    }
gm_lb5:;
    uint64_t t120 = gm_l9;
    uint8_t t121 = (t120 > ((uint64_t)1ULL));
    if (t121) {
        void * t122 = (void *)((uint8_t *)&F.l7);
        uint64_t t123 = gm_l9;
        uint64_t t124 = gm_l8;
        gm_b0_1 t125 = gm_f_push_digits_dpepm9q((void *)NULL, cx, NULL, t122, t123, t124);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l7), 48);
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
__attribute__((aligned(4))) void gm_f_from_digits_jlb6pd5_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, void * a2) {
    struct gm_fr_from_digits_jlb6pd5 F;
    gm_b16_8 gm_l0; /* d */
    uint32_t gm_l1; /* base */
    void * gm_l2; /* p */
    uint64_t gm_l3; /* k */
    uint64_t gm_l4; /* cut */
    uint64_t gm_l8; /* acc */
    uint64_t gm_l9; /* mult */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    GM_STACK_CHECK(&F, 874u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    void * t12 = gm_l2;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 8));
    uint64_t r14; bool o15 = __builtin_mul_overflow(t13, ((uint64_t)40ULL), &r14);
    if (o15) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 175, 16);
    uint64_t t16 = r14;
    uint8_t t17 = (t11 > t16);
    if (t17) {
        {
            gm_l3 = ((uint64_t)0ULL);
            {
                for (;;) {
                    void * t19 = gm_l2;
                    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t19) + 8));
                    uint64_t t21 = gm_l3;
                    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
                    if (o23) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 178, 28);
                    uint64_t t24 = r22;
                    unsigned __int128 n25 = (unsigned __int128)t24;
                    if (n25 >= 64) gm_trap_shift((uint64_t)n25, "usize", gm_srcdlo4gvcun8an, 178, 15);
                    uint64_t r26 = (uint64_t)((uint64_t)t20 << (int)n25);
                    bool o27 = (uint64_t)(r26 >> (int)n25) != t20;
                    if (o27) gm_trap("integer overflow in `<<`", gm_srcdlo4gvcun8an, 178, 15);
                    uint64_t t28 = r26;
                    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 178, 38);
                    uint64_t t30 = (uint64_t)(t29 / ((uint64_t)2ULL));
                    uint8_t t31 = (t28 <= t30);
                    if (!t31) {
                        goto gm_lb2;
                    }
                    {
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 178, 50);
                        uint64_t t35 = r33;
                        gm_l3 = t35;
                    }
gm_lb4:;
                }
            }
gm_lb2:;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            void * t37 = gm_l2;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 8));
            uint64_t t39 = gm_l3;
            unsigned __int128 n40 = (unsigned __int128)t39;
            if (n40 >= 64) gm_trap_shift((uint64_t)n40, "usize", gm_srcdlo4gvcun8an, 179, 25);
            uint64_t r41 = (uint64_t)((uint64_t)t38 << (int)n40);
            bool o42 = (uint64_t)(r41 >> (int)n40) != t38;
            if (o42) gm_trap("integer overflow in `<<`", gm_srcdlo4gvcun8an, 179, 25);
            uint64_t t43 = r41;
            uint64_t x46 = t36;
            uint64_t r44 = (uint64_t)(x46 - t43); bool o45 = r44 > x46;
            if (o45) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 179, 16);
            uint64_t t47 = r44;
            gm_l4 = t47;
            {
                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t50 = gm_l4;
                uint64_t t51 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t52 = (uintptr_t)t50;
                if (t51 > t52 || t52 > (uintptr_t)t49) gm_trap_slice(t51, t52, t49, gm_srcdlo4gvcun8an, 180, 26);
                uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t54;
                GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t48 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
                uint32_t t55 = gm_l1;
                void * t56 = gm_l2;
                gm_tbci5ospk5nnn t57;
                gm_f_from_digits_jlb6pd5_s3ehn79((void *)&t57, (void *)NULL, cx, NULL, t54, t55, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t57;
            }
            {
                void * t58 = (void *)((uint8_t *)&F.l5);
                void * t59 = gm_l2;
                uint64_t t60 = gm_l3;
                gm_tbci5ospk5nnn t61;
                gm_f_power_uiv65j0_s3ehn79((void *)&t61, (void *)NULL, cx, NULL, t59, t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t62 = gm_f_mul_nvid5c7_s3ehn79((void *)NULL, cx, NULL, t58, &t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t63 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t65 = gm_l4;
                uint64_t t66 = (uintptr_t)t65;
                uint64_t t67 = (uintptr_t)t64;
                if (t66 > t67 || t67 > (uintptr_t)t64) gm_trap_slice(t66, t67, t64, gm_srcdlo4gvcun8an, 182, 27);
                uint64_t t68 = ((uintptr_t)t64) - (uintptr_t)t65;
                gm_b16_8 t69;
                GM_ST(void *, (uint8_t *)&t69, (void *)(((uint8_t *)t63 + (uintptr_t)t65 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(t68));
                uint32_t t70 = gm_l1;
                void * t71 = gm_l2;
                gm_tbci5ospk5nnn t72;
                gm_f_from_digits_jlb6pd5_s3ehn79((void *)&t72, (void *)NULL, cx, NULL, t69, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l6 = t72;
            }
            {
                void * t73 = (void *)((uint8_t *)&F.l5);
                gm_b0_1 t74 = gm_f_add_rukn8ev_s3ehn79((void *)NULL, cx, NULL, t73, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l6)));
                if (gm_unw.kind) {
                    goto gm_ld18_1;
                }
            }
            {
                memmove(&F.ret, ((uint8_t *)&F.l5), 48);
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                goto gm_ld18_1;
            }
        }
        {
            void * t76 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_bmj0um5(t76);
        }
        goto gm_ls77;
gm_ld18_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t79 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_bmj0um5(t79);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls77:;
gm_lb1:;
    }
    {
        gm_tbci5ospk5nnn t80;
        gm_f_new_20tfatq_s3ehn79((void *)&t80, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t80;
    }
    gm_l8 = ((uint64_t)0ULL);
    gm_l9 = ((uint64_t)1ULL);
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l10 = t81;
    {
        for (;;) {
            uint64_t t82 = gm_l11;
            uint64_t t83 = gm_l10;
            uint8_t t84 = (t82 < t83);
            if (!t84) {
                goto gm_lb5;
            }
            {
                {
                    {
                        uint64_t t85 = gm_l11;
                        gm_l12 = t85;
                        uint64_t t86 = gm_l8;
                        uint32_t t87 = gm_l1;
                        uint64_t t88 = (uint64_t)t87;
                        uint64_t r89; bool o90 = __builtin_mul_overflow(t86, t88, &r89);
                        if (o90) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 192, 15);
                        uint64_t t91 = r89;
                        void * t92 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t94 = gm_l12;
                        uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)t92) + (uintptr_t)t94 * 1));
                        uint64_t t96 = (uint64_t)t95;
                        uint64_t r97; bool o98 = __builtin_add_overflow(t91, t96, &r97);
                        if (o98) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 192, 15);
                        uint64_t t99 = r97;
                        gm_l8 = t99;
                        uint64_t t100 = gm_l9;
                        uint32_t t101 = gm_l1;
                        uint64_t t102 = (uint64_t)t101;
                        uint64_t r103; bool o104 = __builtin_mul_overflow(t100, t102, &r103);
                        if (o104) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 193, 9);
                        uint64_t t105 = r103;
                        gm_l9 = t105;
                        uint64_t t106 = gm_l12;
                        uint64_t r107; bool o108 = __builtin_add_overflow(t106, ((uint64_t)1ULL), &r107);
                        if (o108) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 194, 13);
                        uint64_t t109 = r107;
                        void * t110 = gm_l2;
                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)t110) + 8));
                        if (t111 == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 194, 12);
                        uint64_t t112 = (uint64_t)(t109 % t111);
                        uint8_t t113 = ((t112 == ((uint64_t)0ULL)));
                        if (t113) {
                            void * t114 = (void *)((uint8_t *)&F.l7);
                            uint64_t t115 = gm_l9;
                            uint64_t t116 = gm_l8;
                            gm_b0_1 t117 = gm_f_push_digits_dpepm9q_s3ehn79((void *)NULL, cx, NULL, t114, t115, t116);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l8 = ((uint64_t)0ULL);
                            gm_l9 = ((uint64_t)1ULL);
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srcdlo4gvcun8an, 191, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t118 = gm_l11;
            uint64_t t119 = (uint64_t)((uint64_t)t118 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t119;
        }
    }
gm_lb5:;
    uint64_t t120 = gm_l9;
    uint8_t t121 = (t120 > ((uint64_t)1ULL));
    if (t121) {
        void * t122 = (void *)((uint8_t *)&F.l7);
        uint64_t t123 = gm_l9;
        uint64_t t124 = gm_l8;
        gm_b0_1 t125 = gm_f_push_digits_dpepm9q_s3ehn79((void *)NULL, cx, NULL, t122, t123, t124);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l7), 48);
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
__attribute__((aligned(4))) void gm_f_from_digits_jlb6pd5_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, void * a2) {
    struct gm_fr_from_digits_jlb6pd5 F;
    gm_b16_8 gm_l0; /* d */
    uint32_t gm_l1; /* base */
    void * gm_l2; /* p */
    uint64_t gm_l3; /* k */
    uint64_t gm_l4; /* cut */
    uint64_t gm_l8; /* acc */
    uint64_t gm_l9; /* mult */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    GM_STACK_CHECK(&F, 874u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    void * t12 = gm_l2;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 8));
    uint64_t r14; bool o15 = __builtin_mul_overflow(t13, ((uint64_t)40ULL), &r14);
    if (o15) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 175, 16);
    uint64_t t16 = r14;
    uint8_t t17 = (t11 > t16);
    if (t17) {
        {
            gm_l3 = ((uint64_t)0ULL);
            {
                for (;;) {
                    void * t19 = gm_l2;
                    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t19) + 8));
                    uint64_t t21 = gm_l3;
                    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
                    if (o23) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 178, 28);
                    uint64_t t24 = r22;
                    unsigned __int128 n25 = (unsigned __int128)t24;
                    if (n25 >= 64) gm_trap_shift((uint64_t)n25, "usize", gm_srcdlo4gvcun8an, 178, 15);
                    uint64_t r26 = (uint64_t)((uint64_t)t20 << (int)n25);
                    bool o27 = (uint64_t)(r26 >> (int)n25) != t20;
                    if (o27) gm_trap("integer overflow in `<<`", gm_srcdlo4gvcun8an, 178, 15);
                    uint64_t t28 = r26;
                    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 178, 38);
                    uint64_t t30 = (uint64_t)(t29 / ((uint64_t)2ULL));
                    uint8_t t31 = (t28 <= t30);
                    if (!t31) {
                        goto gm_lb2;
                    }
                    {
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 178, 50);
                        uint64_t t35 = r33;
                        gm_l3 = t35;
                    }
gm_lb4:;
                }
            }
gm_lb2:;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            void * t37 = gm_l2;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 8));
            uint64_t t39 = gm_l3;
            unsigned __int128 n40 = (unsigned __int128)t39;
            if (n40 >= 64) gm_trap_shift((uint64_t)n40, "usize", gm_srcdlo4gvcun8an, 179, 25);
            uint64_t r41 = (uint64_t)((uint64_t)t38 << (int)n40);
            bool o42 = (uint64_t)(r41 >> (int)n40) != t38;
            if (o42) gm_trap("integer overflow in `<<`", gm_srcdlo4gvcun8an, 179, 25);
            uint64_t t43 = r41;
            uint64_t x46 = t36;
            uint64_t r44 = (uint64_t)(x46 - t43); bool o45 = r44 > x46;
            if (o45) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 179, 16);
            uint64_t t47 = r44;
            gm_l4 = t47;
            {
                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t50 = gm_l4;
                uint64_t t51 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t52 = (uintptr_t)t50;
                if (t51 > t52 || t52 > (uintptr_t)t49) gm_trap_slice(t51, t52, t49, gm_srcdlo4gvcun8an, 180, 26);
                uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t54;
                GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t48 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
                uint32_t t55 = gm_l1;
                void * t56 = gm_l2;
                gm_tbci5ospk5nnn t57;
                gm_f_from_digits_jlb6pd5_s8bq5vr((void *)&t57, (void *)NULL, cx, NULL, t54, t55, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t57;
            }
            {
                void * t58 = (void *)((uint8_t *)&F.l5);
                void * t59 = gm_l2;
                uint64_t t60 = gm_l3;
                gm_tbci5ospk5nnn t61;
                gm_f_power_uiv65j0_s8bq5vr((void *)&t61, (void *)NULL, cx, NULL, t59, t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t62 = gm_f_mul_nvid5c7_s8bq5vr((void *)NULL, cx, NULL, t58, &t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t63 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t65 = gm_l4;
                uint64_t t66 = (uintptr_t)t65;
                uint64_t t67 = (uintptr_t)t64;
                if (t66 > t67 || t67 > (uintptr_t)t64) gm_trap_slice(t66, t67, t64, gm_srcdlo4gvcun8an, 182, 27);
                uint64_t t68 = ((uintptr_t)t64) - (uintptr_t)t65;
                gm_b16_8 t69;
                GM_ST(void *, (uint8_t *)&t69, (void *)(((uint8_t *)t63 + (uintptr_t)t65 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(t68));
                uint32_t t70 = gm_l1;
                void * t71 = gm_l2;
                gm_tbci5ospk5nnn t72;
                gm_f_from_digits_jlb6pd5_s8bq5vr((void *)&t72, (void *)NULL, cx, NULL, t69, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l6 = t72;
            }
            {
                void * t73 = (void *)((uint8_t *)&F.l5);
                gm_b0_1 t74 = gm_f_add_rukn8ev_s8bq5vr((void *)NULL, cx, NULL, t73, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l6)));
                if (gm_unw.kind) {
                    goto gm_ld18_1;
                }
            }
            {
                memmove(&F.ret, ((uint8_t *)&F.l5), 48);
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                goto gm_ld18_1;
            }
        }
        {
            void * t76 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_bmj0um5(t76);
        }
        goto gm_ls77;
gm_ld18_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t79 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_bmj0um5(t79);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls77:;
gm_lb1:;
    }
    {
        gm_tbci5ospk5nnn t80;
        gm_f_new_20tfatq_s8bq5vr((void *)&t80, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t80;
    }
    gm_l8 = ((uint64_t)0ULL);
    gm_l9 = ((uint64_t)1ULL);
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l10 = t81;
    {
        for (;;) {
            uint64_t t82 = gm_l11;
            uint64_t t83 = gm_l10;
            uint8_t t84 = (t82 < t83);
            if (!t84) {
                goto gm_lb5;
            }
            {
                {
                    {
                        uint64_t t85 = gm_l11;
                        gm_l12 = t85;
                        uint64_t t86 = gm_l8;
                        uint32_t t87 = gm_l1;
                        uint64_t t88 = (uint64_t)t87;
                        uint64_t r89; bool o90 = __builtin_mul_overflow(t86, t88, &r89);
                        if (o90) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 192, 15);
                        uint64_t t91 = r89;
                        void * t92 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t94 = gm_l12;
                        uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)t92) + (uintptr_t)t94 * 1));
                        uint64_t t96 = (uint64_t)t95;
                        uint64_t r97; bool o98 = __builtin_add_overflow(t91, t96, &r97);
                        if (o98) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 192, 15);
                        uint64_t t99 = r97;
                        gm_l8 = t99;
                        uint64_t t100 = gm_l9;
                        uint32_t t101 = gm_l1;
                        uint64_t t102 = (uint64_t)t101;
                        uint64_t r103; bool o104 = __builtin_mul_overflow(t100, t102, &r103);
                        if (o104) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 193, 9);
                        uint64_t t105 = r103;
                        gm_l9 = t105;
                        uint64_t t106 = gm_l12;
                        uint64_t r107; bool o108 = __builtin_add_overflow(t106, ((uint64_t)1ULL), &r107);
                        if (o108) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 194, 13);
                        uint64_t t109 = r107;
                        void * t110 = gm_l2;
                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)t110) + 8));
                        if (t111 == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 194, 12);
                        uint64_t t112 = (uint64_t)(t109 % t111);
                        uint8_t t113 = ((t112 == ((uint64_t)0ULL)));
                        if (t113) {
                            void * t114 = (void *)((uint8_t *)&F.l7);
                            uint64_t t115 = gm_l9;
                            uint64_t t116 = gm_l8;
                            gm_b0_1 t117 = gm_f_push_digits_dpepm9q_s8bq5vr((void *)NULL, cx, NULL, t114, t115, t116);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l8 = ((uint64_t)0ULL);
                            gm_l9 = ((uint64_t)1ULL);
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srcdlo4gvcun8an, 191, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t118 = gm_l11;
            uint64_t t119 = (uint64_t)((uint64_t)t118 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t119;
        }
    }
gm_lb5:;
    uint64_t t120 = gm_l9;
    uint8_t t121 = (t120 > ((uint64_t)1ULL));
    if (t121) {
        void * t122 = (void *)((uint8_t *)&F.l7);
        uint64_t t123 = gm_l9;
        uint64_t t124 = gm_l8;
        gm_b0_1 t125 = gm_f_push_digits_dpepm9q_s8bq5vr((void *)NULL, cx, NULL, t122, t123, t124);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l7), 48);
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
__attribute__((aligned(4))) void gm_f_from_digits_jlb6pd5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1, void * a2) {
    struct gm_fr_from_digits_jlb6pd5 F;
    gm_b16_8 gm_l0; /* d */
    uint32_t gm_l1; /* base */
    void * gm_l2; /* p */
    uint64_t gm_l3; /* k */
    uint64_t gm_l4; /* cut */
    uint64_t gm_l8; /* acc */
    uint64_t gm_l9; /* mult */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    GM_STACK_CHECK(&F, 874u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    void * t12 = gm_l2;
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)t12) + 8));
    uint64_t r14; bool o15 = __builtin_mul_overflow(t13, ((uint64_t)40ULL), &r14);
    if (o15) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 175, 16);
    uint64_t t16 = r14;
    uint8_t t17 = (t11 > t16);
    if (t17) {
        {
            gm_l3 = ((uint64_t)0ULL);
            {
                for (;;) {
                    void * t19 = gm_l2;
                    uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t19) + 8));
                    uint64_t t21 = gm_l3;
                    uint64_t r22; bool o23 = __builtin_add_overflow(t21, ((uint64_t)1ULL), &r22);
                    if (o23) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 178, 28);
                    uint64_t t24 = r22;
                    unsigned __int128 n25 = (unsigned __int128)t24;
                    if (n25 >= 64) gm_trap_shift((uint64_t)n25, "usize", gm_srcdlo4gvcun8an, 178, 15);
                    uint64_t r26 = (uint64_t)((uint64_t)t20 << (int)n25);
                    bool o27 = (uint64_t)(r26 >> (int)n25) != t20;
                    if (o27) gm_trap("integer overflow in `<<`", gm_srcdlo4gvcun8an, 178, 15);
                    uint64_t t28 = r26;
                    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    if (((uint64_t)2ULL) == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 178, 38);
                    uint64_t t30 = (uint64_t)(t29 / ((uint64_t)2ULL));
                    uint8_t t31 = (t28 <= t30);
                    if (!t31) {
                        goto gm_lb2;
                    }
                    {
                        uint64_t t32 = gm_l3;
                        uint64_t r33; bool o34 = __builtin_add_overflow(t32, ((uint64_t)1ULL), &r33);
                        if (o34) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 178, 50);
                        uint64_t t35 = r33;
                        gm_l3 = t35;
                    }
gm_lb4:;
                }
            }
gm_lb2:;
            uint64_t t36 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            void * t37 = gm_l2;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)t37) + 8));
            uint64_t t39 = gm_l3;
            unsigned __int128 n40 = (unsigned __int128)t39;
            if (n40 >= 64) gm_trap_shift((uint64_t)n40, "usize", gm_srcdlo4gvcun8an, 179, 25);
            uint64_t r41 = (uint64_t)((uint64_t)t38 << (int)n40);
            bool o42 = (uint64_t)(r41 >> (int)n40) != t38;
            if (o42) gm_trap("integer overflow in `<<`", gm_srcdlo4gvcun8an, 179, 25);
            uint64_t t43 = r41;
            uint64_t x46 = t36;
            uint64_t r44 = (uint64_t)(x46 - t43); bool o45 = r44 > x46;
            if (o45) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 179, 16);
            uint64_t t47 = r44;
            gm_l4 = t47;
            {
                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t50 = gm_l4;
                uint64_t t51 = (uintptr_t)((uint64_t)0ULL);
                uint64_t t52 = (uintptr_t)t50;
                if (t51 > t52 || t52 > (uintptr_t)t49) gm_trap_slice(t51, t52, t49, gm_srcdlo4gvcun8an, 180, 26);
                uint64_t t53 = ((uintptr_t)t50) - (uintptr_t)((uint64_t)0ULL);
                gm_b16_8 t54;
                GM_ST(void *, (uint8_t *)&t54, (void *)(((uint8_t *)t48 + (uintptr_t)((uint64_t)0ULL) * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(t53));
                uint32_t t55 = gm_l1;
                void * t56 = gm_l2;
                gm_tbci5ospk5nnn t57;
                gm_f_from_digits_jlb6pd5_sso7d0d((void *)&t57, (void *)NULL, cx, NULL, t54, t55, t56);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l5 = t57;
            }
            {
                void * t58 = (void *)((uint8_t *)&F.l5);
                void * t59 = gm_l2;
                uint64_t t60 = gm_l3;
                gm_tbci5ospk5nnn t61;
                gm_f_power_uiv65j0_sso7d0d((void *)&t61, (void *)NULL, cx, NULL, t59, t60);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t62 = gm_f_mul_nvid5c7_sso7d0d((void *)NULL, cx, NULL, t58, &t61);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t63 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t64 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint64_t t65 = gm_l4;
                uint64_t t66 = (uintptr_t)t65;
                uint64_t t67 = (uintptr_t)t64;
                if (t66 > t67 || t67 > (uintptr_t)t64) gm_trap_slice(t66, t67, t64, gm_srcdlo4gvcun8an, 182, 27);
                uint64_t t68 = ((uintptr_t)t64) - (uintptr_t)t65;
                gm_b16_8 t69;
                GM_ST(void *, (uint8_t *)&t69, (void *)(((uint8_t *)t63 + (uintptr_t)t65 * 1)));
                GM_ST(uintptr_t, (uint8_t *)&t69 + 8, (uintptr_t)(t68));
                uint32_t t70 = gm_l1;
                void * t71 = gm_l2;
                gm_tbci5ospk5nnn t72;
                gm_f_from_digits_jlb6pd5_sso7d0d((void *)&t72, (void *)NULL, cx, NULL, t69, t70, t71);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l6 = t72;
            }
            {
                void * t73 = (void *)((uint8_t *)&F.l5);
                gm_b0_1 t74 = gm_f_add_rukn8ev_sso7d0d((void *)NULL, cx, NULL, t73, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l6)));
                if (gm_unw.kind) {
                    goto gm_ld18_1;
                }
            }
            {
                memmove(&F.ret, ((uint8_t *)&F.l5), 48);
                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                goto gm_ld18_1;
            }
        }
        {
            void * t76 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_bmj0um5(t76);
        }
        goto gm_ls77;
gm_ld18_1:;
        {
            gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
            void * t79 = (void *)((uint8_t *)&F.l6);
            gm_f_deinit_bmj0um5(t79);
            gm_unw = gm_saved;
        }
        goto gm_lad;
gm_ls77:;
gm_lb1:;
    }
    {
        gm_tbci5ospk5nnn t80;
        gm_f_new_20tfatq_sso7d0d((void *)&t80, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t80;
    }
    gm_l8 = ((uint64_t)0ULL);
    gm_l9 = ((uint64_t)1ULL);
    gm_l11 = ((uint64_t)0ULL);
    uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l10 = t81;
    {
        for (;;) {
            uint64_t t82 = gm_l11;
            uint64_t t83 = gm_l10;
            uint8_t t84 = (t82 < t83);
            if (!t84) {
                goto gm_lb5;
            }
            {
                {
                    {
                        uint64_t t85 = gm_l11;
                        gm_l12 = t85;
                        uint64_t t86 = gm_l8;
                        uint32_t t87 = gm_l1;
                        uint64_t t88 = (uint64_t)t87;
                        uint64_t r89; bool o90 = __builtin_mul_overflow(t86, t88, &r89);
                        if (o90) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 192, 15);
                        uint64_t t91 = r89;
                        void * t92 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t94 = gm_l12;
                        uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)t92) + (uintptr_t)t94 * 1));
                        uint64_t t96 = (uint64_t)t95;
                        uint64_t r97; bool o98 = __builtin_add_overflow(t91, t96, &r97);
                        if (o98) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 192, 15);
                        uint64_t t99 = r97;
                        gm_l8 = t99;
                        uint64_t t100 = gm_l9;
                        uint32_t t101 = gm_l1;
                        uint64_t t102 = (uint64_t)t101;
                        uint64_t r103; bool o104 = __builtin_mul_overflow(t100, t102, &r103);
                        if (o104) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 193, 9);
                        uint64_t t105 = r103;
                        gm_l9 = t105;
                        uint64_t t106 = gm_l12;
                        uint64_t r107; bool o108 = __builtin_add_overflow(t106, ((uint64_t)1ULL), &r107);
                        if (o108) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 194, 13);
                        uint64_t t109 = r107;
                        void * t110 = gm_l2;
                        uint64_t t111 = GM_LD(uint64_t, (((uint8_t *)t110) + 8));
                        if (t111 == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 194, 12);
                        uint64_t t112 = (uint64_t)(t109 % t111);
                        uint8_t t113 = ((t112 == ((uint64_t)0ULL)));
                        if (t113) {
                            void * t114 = (void *)((uint8_t *)&F.l7);
                            uint64_t t115 = gm_l9;
                            uint64_t t116 = gm_l8;
                            gm_b0_1 t117 = gm_f_push_digits_dpepm9q_sso7d0d((void *)NULL, cx, NULL, t114, t115, t116);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l8 = ((uint64_t)0ULL);
                            gm_l9 = ((uint64_t)1ULL);
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srcdlo4gvcun8an, 191, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t118 = gm_l11;
            uint64_t t119 = (uint64_t)((uint64_t)t118 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t119;
        }
    }
gm_lb5:;
    uint64_t t120 = gm_l9;
    uint8_t t121 = (t120 > ((uint64_t)1ULL));
    if (t121) {
        void * t122 = (void *)((uint8_t *)&F.l7);
        uint64_t t123 = gm_l9;
        uint64_t t124 = gm_l8;
        gm_b0_1 t125 = gm_f_push_digits_dpepm9q_sso7d0d((void *)NULL, cx, NULL, t122, t123, t124);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l7), 48);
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
__attribute__((aligned(4))) void gm_f_parse_len0glb(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_parse_len0glb F;
    gm_b16_8 gm_l0; /* text */
    uint32_t gm_l1; /* base */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* negative */
    uint8_t gm_l5; /* ch */
    uint32_t gm_l6; /* d */
    GM_STACK_CHECK(&F, 776u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbci5ospk5nnn gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    {
        uint32_t t9 = gm_l1;
        uint8_t t10 = (t9 < ((uint32_t)2ULL));
        if (t10) {
            gm_l10 = ((uint8_t)1);
        } else {
            uint32_t t11 = gm_l1;
            uint8_t t12 = (t11 > ((uint32_t)36ULL));
            gm_l10 = t12;
        }
        uint8_t t13 = gm_l10;
        if (t13) {
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_s9na1al6msa27));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(26));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t14)), GM_LD(uintptr_t, ((uint8_t *)&t14) + 8), gm_srcdlo4gvcun8an, 141, 32);
        }
        gm_l2 = ((uint64_t)0ULL);
        gm_l3 = ((uint8_t)0);
        {
            {
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t16 = (t15 > ((uint64_t)0ULL));
                if (!t16) {
                    goto gm_lb3;
                }
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t20 = ((t19 == ((uint8_t)43ULL)));
                if (t20) {
                    gm_l11 = ((uint8_t)1);
                } else {
                    void * t21 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t24 = ((t23 == ((uint8_t)45ULL)));
                    gm_l11 = t24;
                }
                uint8_t t25 = gm_l11;
                if (!t25) {
                    goto gm_lb3;
                }
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t29 = ((t28 == ((uint8_t)45ULL)));
                gm_l3 = t29;
                gm_l2 = ((uint64_t)1ULL);
                goto gm_lb2;
            }
gm_lb3:;
        }
gm_lb2:;
        uint64_t t30 = gm_l2;
        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t32 = (t30 >= t31);
        if (t32) {
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            gm_t8c5h7u09n10a t34;
            GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
            GM_ST(uint64_t, ((uint8_t *)&t34 + 8), t33);
            memset(&(*(gm_tpu6cltiv9ifc *)gm_out), 0, sizeof (*(gm_tpu6cltiv9ifc *)gm_out));
            ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out))[0] = 1;
            GM_ST(gm_t8c5h7u09n10a, ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 8), t34);
            goto gm_fdone;
        }
        {
            gm_trqfvmjtt4sij t35;
            gm_f_list_uvfu1k1((void *)&t35, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l4 = t35;
        }
        void * t36 = (void *)((uint8_t *)&F.l4);
        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t38 = gm_l2;
        uint64_t x41 = t37;
        uint64_t r39 = (uint64_t)(x41 - t38); bool o40 = r39 > x41;
        if (o40) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 152, 20);
        uint64_t t42 = r39;
        gm_b0_1 t43 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t36, t42);
        if (gm_unw.kind) {
            goto gm_ld8_1;
        }
        {
            for (;;) {
                uint64_t t44 = gm_l2;
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t46 = (t44 < t45);
                if (!t46) {
                    goto gm_lb4;
                }
                {
                    void * t47 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t49 = gm_l2;
                    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t47) + (uintptr_t)t49 * 1));
                    gm_l5 = t50;
                    uint8_t t51 = gm_l5;
                    uint8_t t52 = ((t51 == ((uint8_t)95ULL)));
                    if (t52) {
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                        uint8_t t54 = ((t53 == ((uint64_t)0ULL)));
                        if (t54) {
                            gm_l13 = ((uint8_t)1);
                        } else {
                            uint64_t t55 = gm_l2;
                            uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
                            if (o57) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 156, 35);
                            uint64_t t58 = r56;
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t60 = (t58 >= t59);
                            gm_l13 = t60;
                        }
                        uint8_t t61 = gm_l13;
                        if (t61) {
                            gm_l12 = ((uint8_t)1);
                        } else {
                            void * t62 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t64 = gm_l2;
                            uint64_t r65; bool o66 = __builtin_add_overflow(t64, ((uint64_t)1ULL), &r65);
                            if (o66) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 156, 73);
                            uint64_t t67 = r65;
                            if ((uintptr_t)t67 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t67, t63, gm_srcdlo4gvcun8an, 156, 68);
                            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t62) + (uintptr_t)t67 * 1));
                            uint32_t t69 = gm_f_digit_value_oeauguv(t68);
                            uint32_t t70 = gm_l1;
                            uint8_t t71 = (t69 >= t70);
                            gm_l12 = t71;
                        }
                        uint8_t t72 = gm_l12;
                        if (t72) {
                            uint64_t t73 = gm_l2;
                            gm_t8c5h7u09n10a t74;
                            GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)0ULL));
                            GM_ST(uint64_t, ((uint8_t *)&t74 + 8), t73);
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_t8c5h7u09n10a, ((uint8_t *)&F.ret + 8), t74);
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld8_1;
                        }
                        uint64_t t75 = gm_l2;
                        uint64_t r76; bool o77 = __builtin_add_overflow(t75, ((uint64_t)1ULL), &r76);
                        if (o77) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 157, 13);
                        uint64_t t78 = r76;
                        gm_l2 = t78;
                        goto gm_lb6;
                    }
                    uint8_t t79 = gm_l5;
                    uint32_t t80 = gm_f_digit_value_oeauguv(t79);
                    gm_l6 = t80;
                    uint32_t t81 = gm_l6;
                    uint32_t t82 = gm_l1;
                    uint8_t t83 = (t81 >= t82);
                    if (t83) {
                        uint64_t t84 = gm_l2;
                        gm_t8c5h7u09n10a t85;
                        GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t85 + 8), t84);
                        memset(&F.ret, 0, sizeof F.ret);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_t8c5h7u09n10a, ((uint8_t *)&F.ret + 8), t85);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld8_1;
                    }
                    void * t86 = (void *)((uint8_t *)&F.l4);
                    uint32_t t87 = gm_l6;
                    uint8_t t88 = (uint8_t)t87;
                    gm_b0_1 t89 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t86, t88);
                    if (gm_unw.kind) {
                        goto gm_ld8_1;
                    }
                    uint64_t t90 = gm_l2;
                    uint64_t r91; bool o92 = __builtin_add_overflow(t90, ((uint64_t)1ULL), &r91);
                    if (o92) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 163, 9);
                    uint64_t t93 = r91;
                    gm_l2 = t93;
                }
gm_lb6:;
            }
        }
gm_lb4:;
        {
            uint32_t t94 = gm_l1;
            gm_node *pn95 = gm_find(cx, 587034433);
            if (!pn95) gm_trap("no handler installed for effect `Alloc`", gm_srcdlo4gvcun8an, 165, 23);
            gm_t3mf58gv9kf3n t96;
            t96 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn95->clauses[0])(pn95->env, pn95->hctx, pn95);
            if (gm_unw.kind) {
                goto gm_ld8_1;
            }
            gm_tpaa0fuaosc70 t97;
            gm_f_powers_8t4oijk((void *)&t97, t94, GM_CONV(gm_cs6mnftt383dnt, t96));
            F.l7 = t97;
        }
        {
            gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&t98));
            uint32_t t100 = gm_l1;
            void * t101 = (void *)((uint8_t *)&F.l7);
            gm_tbci5ospk5nnn t102;
            gm_f_from_digits_jlb6pd5((void *)&t102, (void *)NULL, cx, NULL, t99, t100, t101);
            if (gm_unw.kind) {
                goto gm_ld8_2;
            }
            F.l8 = t102;
        }
        uint8_t t103 = gm_l3;
        GM_ST(uint8_t, ((uint8_t *)&F.l8), t103);
        void * t104 = (void *)((uint8_t *)&F.l8);
        gm_f_norm_2c73j8u(t104);
        {
            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&F.l8), 48);
        }
    }
    {
        void * t106 = (void *)((uint8_t *)&F.l7);
        gm_f_deinit_powers_hr8r6np(t106);
    }
    {
        void * t108 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_r70pji5(t108);
    }
    goto gm_ls109;
gm_ld8_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t111 = (void *)((uint8_t *)&F.l7);
        gm_f_deinit_powers_hr8r6np(t111);
        gm_unw = gm_saved;
    }
gm_ld8_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t113 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_r70pji5(t113);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls109:;
gm_lb1:;
    {
        gm_tbci5ospk5nnn t114 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&gm_l9));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out))[0] = 0;
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 8), t114);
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
__attribute__((aligned(4))) void gm_f_parse_len0glb_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_parse_len0glb F;
    gm_b16_8 gm_l0; /* text */
    uint32_t gm_l1; /* base */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* negative */
    uint8_t gm_l5; /* ch */
    uint32_t gm_l6; /* d */
    GM_STACK_CHECK(&F, 776u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbci5ospk5nnn gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    {
        uint32_t t9 = gm_l1;
        uint8_t t10 = (t9 < ((uint32_t)2ULL));
        if (t10) {
            gm_l10 = ((uint8_t)1);
        } else {
            uint32_t t11 = gm_l1;
            uint8_t t12 = (t11 > ((uint32_t)36ULL));
            gm_l10 = t12;
        }
        uint8_t t13 = gm_l10;
        if (t13) {
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_s9na1al6msa27));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(26));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t14)), GM_LD(uintptr_t, ((uint8_t *)&t14) + 8), gm_srcdlo4gvcun8an, 141, 32);
        }
        gm_l2 = ((uint64_t)0ULL);
        gm_l3 = ((uint8_t)0);
        {
            {
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t16 = (t15 > ((uint64_t)0ULL));
                if (!t16) {
                    goto gm_lb3;
                }
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t20 = ((t19 == ((uint8_t)43ULL)));
                if (t20) {
                    gm_l11 = ((uint8_t)1);
                } else {
                    void * t21 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t24 = ((t23 == ((uint8_t)45ULL)));
                    gm_l11 = t24;
                }
                uint8_t t25 = gm_l11;
                if (!t25) {
                    goto gm_lb3;
                }
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t29 = ((t28 == ((uint8_t)45ULL)));
                gm_l3 = t29;
                gm_l2 = ((uint64_t)1ULL);
                goto gm_lb2;
            }
gm_lb3:;
        }
gm_lb2:;
        uint64_t t30 = gm_l2;
        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t32 = (t30 >= t31);
        if (t32) {
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            gm_t8c5h7u09n10a t34;
            GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
            GM_ST(uint64_t, ((uint8_t *)&t34 + 8), t33);
            memset(&(*(gm_tpu6cltiv9ifc *)gm_out), 0, sizeof (*(gm_tpu6cltiv9ifc *)gm_out));
            ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out))[0] = 1;
            GM_ST(gm_t8c5h7u09n10a, ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 8), t34);
            goto gm_fdone;
        }
        {
            gm_trqfvmjtt4sij t35;
            gm_f_list_uvfu1k1_s3ehn79((void *)&t35, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l4 = t35;
        }
        void * t36 = (void *)((uint8_t *)&F.l4);
        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t38 = gm_l2;
        uint64_t x41 = t37;
        uint64_t r39 = (uint64_t)(x41 - t38); bool o40 = r39 > x41;
        if (o40) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 152, 20);
        uint64_t t42 = r39;
        gm_b0_1 t43 = gm_f_reserve_d1qo8mf_s3ehn79((void *)NULL, cx, NULL, t36, t42);
        if (gm_unw.kind) {
            goto gm_ld8_1;
        }
        {
            for (;;) {
                uint64_t t44 = gm_l2;
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t46 = (t44 < t45);
                if (!t46) {
                    goto gm_lb4;
                }
                {
                    void * t47 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t49 = gm_l2;
                    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t47) + (uintptr_t)t49 * 1));
                    gm_l5 = t50;
                    uint8_t t51 = gm_l5;
                    uint8_t t52 = ((t51 == ((uint8_t)95ULL)));
                    if (t52) {
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                        uint8_t t54 = ((t53 == ((uint64_t)0ULL)));
                        if (t54) {
                            gm_l13 = ((uint8_t)1);
                        } else {
                            uint64_t t55 = gm_l2;
                            uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
                            if (o57) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 156, 35);
                            uint64_t t58 = r56;
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t60 = (t58 >= t59);
                            gm_l13 = t60;
                        }
                        uint8_t t61 = gm_l13;
                        if (t61) {
                            gm_l12 = ((uint8_t)1);
                        } else {
                            void * t62 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t64 = gm_l2;
                            uint64_t r65; bool o66 = __builtin_add_overflow(t64, ((uint64_t)1ULL), &r65);
                            if (o66) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 156, 73);
                            uint64_t t67 = r65;
                            if ((uintptr_t)t67 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t67, t63, gm_srcdlo4gvcun8an, 156, 68);
                            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t62) + (uintptr_t)t67 * 1));
                            uint32_t t69 = gm_f_digit_value_oeauguv(t68);
                            uint32_t t70 = gm_l1;
                            uint8_t t71 = (t69 >= t70);
                            gm_l12 = t71;
                        }
                        uint8_t t72 = gm_l12;
                        if (t72) {
                            uint64_t t73 = gm_l2;
                            gm_t8c5h7u09n10a t74;
                            GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)0ULL));
                            GM_ST(uint64_t, ((uint8_t *)&t74 + 8), t73);
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_t8c5h7u09n10a, ((uint8_t *)&F.ret + 8), t74);
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld8_1;
                        }
                        uint64_t t75 = gm_l2;
                        uint64_t r76; bool o77 = __builtin_add_overflow(t75, ((uint64_t)1ULL), &r76);
                        if (o77) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 157, 13);
                        uint64_t t78 = r76;
                        gm_l2 = t78;
                        goto gm_lb6;
                    }
                    uint8_t t79 = gm_l5;
                    uint32_t t80 = gm_f_digit_value_oeauguv(t79);
                    gm_l6 = t80;
                    uint32_t t81 = gm_l6;
                    uint32_t t82 = gm_l1;
                    uint8_t t83 = (t81 >= t82);
                    if (t83) {
                        uint64_t t84 = gm_l2;
                        gm_t8c5h7u09n10a t85;
                        GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t85 + 8), t84);
                        memset(&F.ret, 0, sizeof F.ret);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_t8c5h7u09n10a, ((uint8_t *)&F.ret + 8), t85);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld8_1;
                    }
                    void * t86 = (void *)((uint8_t *)&F.l4);
                    uint32_t t87 = gm_l6;
                    uint8_t t88 = (uint8_t)t87;
                    gm_b0_1 t89 = gm_f_push_t83rg2m_s3ehn79((void *)NULL, cx, NULL, t86, t88);
                    if (gm_unw.kind) {
                        goto gm_ld8_1;
                    }
                    uint64_t t90 = gm_l2;
                    uint64_t r91; bool o92 = __builtin_add_overflow(t90, ((uint64_t)1ULL), &r91);
                    if (o92) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 163, 9);
                    uint64_t t93 = r91;
                    gm_l2 = t93;
                }
gm_lb6:;
            }
        }
gm_lb4:;
        {
            uint32_t t94 = gm_l1;
            gm_t3mf58gv9kf3n t95 = gm_f_current_3k4dvai_s8bq5vr(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
            gm_tpaa0fuaosc70 t96;
            gm_f_powers_8t4oijk((void *)&t96, t94, GM_CONV(gm_cs6mnftt383dnt, t95));
            F.l7 = t96;
        }
        {
            gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
            uint32_t t99 = gm_l1;
            void * t100 = (void *)((uint8_t *)&F.l7);
            gm_tbci5ospk5nnn t101;
            gm_f_from_digits_jlb6pd5_s3ehn79((void *)&t101, (void *)NULL, cx, NULL, t98, t99, t100);
            if (gm_unw.kind) {
                goto gm_ld8_2;
            }
            F.l8 = t101;
        }
        uint8_t t102 = gm_l3;
        GM_ST(uint8_t, ((uint8_t *)&F.l8), t102);
        void * t103 = (void *)((uint8_t *)&F.l8);
        gm_f_norm_2c73j8u(t103);
        {
            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&F.l8), 48);
        }
    }
    {
        void * t105 = (void *)((uint8_t *)&F.l7);
        gm_f_deinit_powers_hr8r6np(t105);
    }
    {
        void * t107 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_r70pji5(t107);
    }
    goto gm_ls108;
gm_ld8_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t110 = (void *)((uint8_t *)&F.l7);
        gm_f_deinit_powers_hr8r6np(t110);
        gm_unw = gm_saved;
    }
gm_ld8_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t112 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_r70pji5(t112);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls108:;
gm_lb1:;
    {
        gm_tbci5ospk5nnn t113 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&gm_l9));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out))[0] = 0;
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 8), t113);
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
__attribute__((aligned(4))) void gm_f_parse_len0glb_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_parse_len0glb F;
    gm_b16_8 gm_l0; /* text */
    uint32_t gm_l1; /* base */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* negative */
    uint8_t gm_l5; /* ch */
    uint32_t gm_l6; /* d */
    GM_STACK_CHECK(&F, 776u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbci5ospk5nnn gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    {
        uint32_t t9 = gm_l1;
        uint8_t t10 = (t9 < ((uint32_t)2ULL));
        if (t10) {
            gm_l10 = ((uint8_t)1);
        } else {
            uint32_t t11 = gm_l1;
            uint8_t t12 = (t11 > ((uint32_t)36ULL));
            gm_l10 = t12;
        }
        uint8_t t13 = gm_l10;
        if (t13) {
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_s9na1al6msa27));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(26));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t14)), GM_LD(uintptr_t, ((uint8_t *)&t14) + 8), gm_srcdlo4gvcun8an, 141, 32);
        }
        gm_l2 = ((uint64_t)0ULL);
        gm_l3 = ((uint8_t)0);
        {
            {
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t16 = (t15 > ((uint64_t)0ULL));
                if (!t16) {
                    goto gm_lb3;
                }
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t20 = ((t19 == ((uint8_t)43ULL)));
                if (t20) {
                    gm_l11 = ((uint8_t)1);
                } else {
                    void * t21 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t24 = ((t23 == ((uint8_t)45ULL)));
                    gm_l11 = t24;
                }
                uint8_t t25 = gm_l11;
                if (!t25) {
                    goto gm_lb3;
                }
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t29 = ((t28 == ((uint8_t)45ULL)));
                gm_l3 = t29;
                gm_l2 = ((uint64_t)1ULL);
                goto gm_lb2;
            }
gm_lb3:;
        }
gm_lb2:;
        uint64_t t30 = gm_l2;
        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t32 = (t30 >= t31);
        if (t32) {
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            gm_t8c5h7u09n10a t34;
            GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
            GM_ST(uint64_t, ((uint8_t *)&t34 + 8), t33);
            memset(&(*(gm_tpu6cltiv9ifc *)gm_out), 0, sizeof (*(gm_tpu6cltiv9ifc *)gm_out));
            ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out))[0] = 1;
            GM_ST(gm_t8c5h7u09n10a, ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 8), t34);
            goto gm_fdone;
        }
        {
            gm_trqfvmjtt4sij t35;
            gm_f_list_uvfu1k1_s8bq5vr((void *)&t35, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l4 = t35;
        }
        void * t36 = (void *)((uint8_t *)&F.l4);
        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t38 = gm_l2;
        uint64_t x41 = t37;
        uint64_t r39 = (uint64_t)(x41 - t38); bool o40 = r39 > x41;
        if (o40) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 152, 20);
        uint64_t t42 = r39;
        gm_b0_1 t43 = gm_f_reserve_d1qo8mf_s8bq5vr((void *)NULL, cx, NULL, t36, t42);
        if (gm_unw.kind) {
            goto gm_ld8_1;
        }
        {
            for (;;) {
                uint64_t t44 = gm_l2;
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t46 = (t44 < t45);
                if (!t46) {
                    goto gm_lb4;
                }
                {
                    void * t47 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t49 = gm_l2;
                    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t47) + (uintptr_t)t49 * 1));
                    gm_l5 = t50;
                    uint8_t t51 = gm_l5;
                    uint8_t t52 = ((t51 == ((uint8_t)95ULL)));
                    if (t52) {
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                        uint8_t t54 = ((t53 == ((uint64_t)0ULL)));
                        if (t54) {
                            gm_l13 = ((uint8_t)1);
                        } else {
                            uint64_t t55 = gm_l2;
                            uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
                            if (o57) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 156, 35);
                            uint64_t t58 = r56;
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t60 = (t58 >= t59);
                            gm_l13 = t60;
                        }
                        uint8_t t61 = gm_l13;
                        if (t61) {
                            gm_l12 = ((uint8_t)1);
                        } else {
                            void * t62 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t64 = gm_l2;
                            uint64_t r65; bool o66 = __builtin_add_overflow(t64, ((uint64_t)1ULL), &r65);
                            if (o66) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 156, 73);
                            uint64_t t67 = r65;
                            if ((uintptr_t)t67 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t67, t63, gm_srcdlo4gvcun8an, 156, 68);
                            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t62) + (uintptr_t)t67 * 1));
                            uint32_t t69 = gm_f_digit_value_oeauguv(t68);
                            uint32_t t70 = gm_l1;
                            uint8_t t71 = (t69 >= t70);
                            gm_l12 = t71;
                        }
                        uint8_t t72 = gm_l12;
                        if (t72) {
                            uint64_t t73 = gm_l2;
                            gm_t8c5h7u09n10a t74;
                            GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)0ULL));
                            GM_ST(uint64_t, ((uint8_t *)&t74 + 8), t73);
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_t8c5h7u09n10a, ((uint8_t *)&F.ret + 8), t74);
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld8_1;
                        }
                        uint64_t t75 = gm_l2;
                        uint64_t r76; bool o77 = __builtin_add_overflow(t75, ((uint64_t)1ULL), &r76);
                        if (o77) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 157, 13);
                        uint64_t t78 = r76;
                        gm_l2 = t78;
                        goto gm_lb6;
                    }
                    uint8_t t79 = gm_l5;
                    uint32_t t80 = gm_f_digit_value_oeauguv(t79);
                    gm_l6 = t80;
                    uint32_t t81 = gm_l6;
                    uint32_t t82 = gm_l1;
                    uint8_t t83 = (t81 >= t82);
                    if (t83) {
                        uint64_t t84 = gm_l2;
                        gm_t8c5h7u09n10a t85;
                        GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t85 + 8), t84);
                        memset(&F.ret, 0, sizeof F.ret);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_t8c5h7u09n10a, ((uint8_t *)&F.ret + 8), t85);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld8_1;
                    }
                    void * t86 = (void *)((uint8_t *)&F.l4);
                    uint32_t t87 = gm_l6;
                    uint8_t t88 = (uint8_t)t87;
                    gm_b0_1 t89 = gm_f_push_t83rg2m_s8bq5vr((void *)NULL, cx, NULL, t86, t88);
                    if (gm_unw.kind) {
                        goto gm_ld8_1;
                    }
                    uint64_t t90 = gm_l2;
                    uint64_t r91; bool o92 = __builtin_add_overflow(t90, ((uint64_t)1ULL), &r91);
                    if (o92) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 163, 9);
                    uint64_t t93 = r91;
                    gm_l2 = t93;
                }
gm_lb6:;
            }
        }
gm_lb4:;
        {
            uint32_t t94 = gm_l1;
            gm_t3mf58gv9kf3n t95 = gm_f_current_3k4dvai_sso7d0d(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
            gm_tpaa0fuaosc70 t96;
            gm_f_powers_8t4oijk((void *)&t96, t94, GM_CONV(gm_cs6mnftt383dnt, t95));
            F.l7 = t96;
        }
        {
            gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
            uint32_t t99 = gm_l1;
            void * t100 = (void *)((uint8_t *)&F.l7);
            gm_tbci5ospk5nnn t101;
            gm_f_from_digits_jlb6pd5_s8bq5vr((void *)&t101, (void *)NULL, cx, NULL, t98, t99, t100);
            if (gm_unw.kind) {
                goto gm_ld8_2;
            }
            F.l8 = t101;
        }
        uint8_t t102 = gm_l3;
        GM_ST(uint8_t, ((uint8_t *)&F.l8), t102);
        void * t103 = (void *)((uint8_t *)&F.l8);
        gm_f_norm_2c73j8u(t103);
        {
            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&F.l8), 48);
        }
    }
    {
        void * t105 = (void *)((uint8_t *)&F.l7);
        gm_f_deinit_powers_hr8r6np(t105);
    }
    {
        void * t107 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_r70pji5(t107);
    }
    goto gm_ls108;
gm_ld8_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t110 = (void *)((uint8_t *)&F.l7);
        gm_f_deinit_powers_hr8r6np(t110);
        gm_unw = gm_saved;
    }
gm_ld8_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t112 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_r70pji5(t112);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls108:;
gm_lb1:;
    {
        gm_tbci5ospk5nnn t113 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&gm_l9));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out))[0] = 0;
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 8), t113);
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
__attribute__((aligned(4))) void gm_f_parse_len0glb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint32_t a1) {
    struct gm_fr_parse_len0glb F;
    gm_b16_8 gm_l0; /* text */
    uint32_t gm_l1; /* base */
    uint64_t gm_l2; /* i */
    uint8_t gm_l3; /* negative */
    uint8_t gm_l5; /* ch */
    uint32_t gm_l6; /* d */
    GM_STACK_CHECK(&F, 776u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tbci5ospk5nnn gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    {
        uint32_t t9 = gm_l1;
        uint8_t t10 = (t9 < ((uint32_t)2ULL));
        if (t10) {
            gm_l10 = ((uint8_t)1);
        } else {
            uint32_t t11 = gm_l1;
            uint8_t t12 = (t11 > ((uint32_t)36ULL));
            gm_l10 = t12;
        }
        uint8_t t13 = gm_l10;
        if (t13) {
            gm_b16_8 t14;
            GM_ST(void *, (uint8_t *)&t14, (void *)(gm_s9na1al6msa27));
            GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(26));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t14)), GM_LD(uintptr_t, ((uint8_t *)&t14) + 8), gm_srcdlo4gvcun8an, 141, 32);
        }
        gm_l2 = ((uint64_t)0ULL);
        gm_l3 = ((uint8_t)0);
        {
            {
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t16 = (t15 > ((uint64_t)0ULL));
                if (!t16) {
                    goto gm_lb3;
                }
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t17) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t20 = ((t19 == ((uint8_t)43ULL)));
                if (t20) {
                    gm_l11 = ((uint8_t)1);
                } else {
                    void * t21 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)((uint64_t)0ULL) * 1));
                    uint8_t t24 = ((t23 == ((uint8_t)45ULL)));
                    gm_l11 = t24;
                }
                uint8_t t25 = gm_l11;
                if (!t25) {
                    goto gm_lb3;
                }
                void * t26 = GM_LD(void *, ((uint8_t *)&gm_l0));
                uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)((uint64_t)0ULL) * 1));
                uint8_t t29 = ((t28 == ((uint8_t)45ULL)));
                gm_l3 = t29;
                gm_l2 = ((uint64_t)1ULL);
                goto gm_lb2;
            }
gm_lb3:;
        }
gm_lb2:;
        uint64_t t30 = gm_l2;
        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint8_t t32 = (t30 >= t31);
        if (t32) {
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
            gm_t8c5h7u09n10a t34;
            GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t34 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)0ULL));
            GM_ST(uint64_t, ((uint8_t *)&t34 + 8), t33);
            memset(&(*(gm_tpu6cltiv9ifc *)gm_out), 0, sizeof (*(gm_tpu6cltiv9ifc *)gm_out));
            ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out))[0] = 1;
            GM_ST(gm_t8c5h7u09n10a, ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 8), t34);
            goto gm_fdone;
        }
        {
            gm_trqfvmjtt4sij t35;
            gm_f_list_uvfu1k1_sso7d0d((void *)&t35, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l4 = t35;
        }
        void * t36 = (void *)((uint8_t *)&F.l4);
        uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
        uint64_t t38 = gm_l2;
        uint64_t x41 = t37;
        uint64_t r39 = (uint64_t)(x41 - t38); bool o40 = r39 > x41;
        if (o40) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 152, 20);
        uint64_t t42 = r39;
        gm_b0_1 t43 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t36, t42);
        if (gm_unw.kind) {
            goto gm_ld8_1;
        }
        {
            for (;;) {
                uint64_t t44 = gm_l2;
                uint64_t t45 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                uint8_t t46 = (t44 < t45);
                if (!t46) {
                    goto gm_lb4;
                }
                {
                    void * t47 = GM_LD(void *, ((uint8_t *)&gm_l0));
                    uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                    uint64_t t49 = gm_l2;
                    uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)t47) + (uintptr_t)t49 * 1));
                    gm_l5 = t50;
                    uint8_t t51 = gm_l5;
                    uint8_t t52 = ((t51 == ((uint8_t)95ULL)));
                    if (t52) {
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                        uint8_t t54 = ((t53 == ((uint64_t)0ULL)));
                        if (t54) {
                            gm_l13 = ((uint8_t)1);
                        } else {
                            uint64_t t55 = gm_l2;
                            uint64_t r56; bool o57 = __builtin_add_overflow(t55, ((uint64_t)1ULL), &r56);
                            if (o57) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 156, 35);
                            uint64_t t58 = r56;
                            uint64_t t59 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint8_t t60 = (t58 >= t59);
                            gm_l13 = t60;
                        }
                        uint8_t t61 = gm_l13;
                        if (t61) {
                            gm_l12 = ((uint8_t)1);
                        } else {
                            void * t62 = GM_LD(void *, ((uint8_t *)&gm_l0));
                            uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                            uint64_t t64 = gm_l2;
                            uint64_t r65; bool o66 = __builtin_add_overflow(t64, ((uint64_t)1ULL), &r65);
                            if (o66) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 156, 73);
                            uint64_t t67 = r65;
                            if ((uintptr_t)t67 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t67, t63, gm_srcdlo4gvcun8an, 156, 68);
                            uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)t62) + (uintptr_t)t67 * 1));
                            uint32_t t69 = gm_f_digit_value_oeauguv(t68);
                            uint32_t t70 = gm_l1;
                            uint8_t t71 = (t69 >= t70);
                            gm_l12 = t71;
                        }
                        uint8_t t72 = gm_l12;
                        if (t72) {
                            uint64_t t73 = gm_l2;
                            gm_t8c5h7u09n10a t74;
                            GM_ST(uint8_t, (uint8_t *)&t74 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t74 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t74 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t74 + 0), ((uint8_t)0ULL));
                            GM_ST(uint64_t, ((uint8_t *)&t74 + 8), t73);
                            memset(&F.ret, 0, sizeof F.ret);
                            ((uint8_t *)&F.ret)[0] = 1;
                            GM_ST(gm_t8c5h7u09n10a, ((uint8_t *)&F.ret + 8), t74);
                            gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                            goto gm_ld8_1;
                        }
                        uint64_t t75 = gm_l2;
                        uint64_t r76; bool o77 = __builtin_add_overflow(t75, ((uint64_t)1ULL), &r76);
                        if (o77) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 157, 13);
                        uint64_t t78 = r76;
                        gm_l2 = t78;
                        goto gm_lb6;
                    }
                    uint8_t t79 = gm_l5;
                    uint32_t t80 = gm_f_digit_value_oeauguv(t79);
                    gm_l6 = t80;
                    uint32_t t81 = gm_l6;
                    uint32_t t82 = gm_l1;
                    uint8_t t83 = (t81 >= t82);
                    if (t83) {
                        uint64_t t84 = gm_l2;
                        gm_t8c5h7u09n10a t85;
                        GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t85 + 8), t84);
                        memset(&F.ret, 0, sizeof F.ret);
                        ((uint8_t *)&F.ret)[0] = 1;
                        GM_ST(gm_t8c5h7u09n10a, ((uint8_t *)&F.ret + 8), t85);
                        gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = ((((uint8_t *)&F.ret))[0] != 0);
                        goto gm_ld8_1;
                    }
                    void * t86 = (void *)((uint8_t *)&F.l4);
                    uint32_t t87 = gm_l6;
                    uint8_t t88 = (uint8_t)t87;
                    gm_b0_1 t89 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t86, t88);
                    if (gm_unw.kind) {
                        goto gm_ld8_1;
                    }
                    uint64_t t90 = gm_l2;
                    uint64_t r91; bool o92 = __builtin_add_overflow(t90, ((uint64_t)1ULL), &r91);
                    if (o92) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 163, 9);
                    uint64_t t93 = r91;
                    gm_l2 = t93;
                }
gm_lb6:;
            }
        }
gm_lb4:;
        {
            uint32_t t94 = gm_l1;
            gm_t3mf58gv9kf3n t95 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
            gm_tpaa0fuaosc70 t96;
            gm_f_powers_8t4oijk((void *)&t96, t94, GM_CONV(gm_cs6mnftt383dnt, t95));
            F.l7 = t96;
        }
        {
            gm_b16_8 t97 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&t97));
            uint32_t t99 = gm_l1;
            void * t100 = (void *)((uint8_t *)&F.l7);
            gm_tbci5ospk5nnn t101;
            gm_f_from_digits_jlb6pd5_sso7d0d((void *)&t101, (void *)NULL, cx, NULL, t98, t99, t100);
            if (gm_unw.kind) {
                goto gm_ld8_2;
            }
            F.l8 = t101;
        }
        uint8_t t102 = gm_l3;
        GM_ST(uint8_t, ((uint8_t *)&F.l8), t102);
        void * t103 = (void *)((uint8_t *)&F.l8);
        gm_f_norm_2c73j8u(t103);
        {
            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&F.l8), 48);
        }
    }
    {
        void * t105 = (void *)((uint8_t *)&F.l7);
        gm_f_deinit_powers_hr8r6np(t105);
    }
    {
        void * t107 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_r70pji5(t107);
    }
    goto gm_ls108;
gm_ld8_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t110 = (void *)((uint8_t *)&F.l7);
        gm_f_deinit_powers_hr8r6np(t110);
        gm_unw = gm_saved;
    }
gm_ld8_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t112 = (void *)((uint8_t *)&F.l4);
        gm_f_deinit_r70pji5(t112);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls108:;
gm_lb1:;
    {
        gm_tbci5ospk5nnn t113 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&gm_l9));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 4, 0);
        ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out))[0] = 0;
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tpu6cltiv9ifc *)gm_out) + 8), t113);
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
inline __attribute__((aligned(4))) void gm_f_power_uiv65j0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_power_uiv65j0 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* k */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 16) + 8));
    uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
    if (t7) {
        void * t8 = gm_l0;
        void * t9 = (void *)(((uint8_t *)t8) + 16);
        void * t10 = gm_l0;
        uint64_t t11 = GM_LD(uint64_t, ((uint8_t *)t10));
        gm_tbci5ospk5nnn t12;
        gm_f_from_u64_6b0rbab((void *)&t12, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t13 = gm_f_push_33sq608((void *)NULL, cx, NULL, t9, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t14 = gm_l0;
            uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 16) + 8));
            uint64_t t16 = gm_l1;
            uint8_t t17 = (t15 <= t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                {
                    void * t18 = gm_l0;
                    void * t19 = GM_LD(void *, (((uint8_t *)t18) + 16));
                    uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t18) + 16) + 8));
                    void * t21 = gm_l0;
                    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 16) + 8));
                    uint64_t x25 = t22;
                    uint64_t r23 = (uint64_t)(x25 - ((uint64_t)1ULL)); bool o24 = r23 > x25;
                    if (o24) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 50, 31);
                    uint64_t t26 = r23;
                    if ((uintptr_t)t26 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t26, t20, gm_srcdlo4gvcun8an, 50, 23);
                    gm_tbci5ospk5nnn t27;
                    gm_f_clone_miu4phj((void *)&t27, (void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)(((uint8_t *)t19) + (uintptr_t)t26 * 48)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l2 = t27;
                }
                {
                    void * t28 = (void *)((uint8_t *)&F.l2);
                    void * t29 = gm_l0;
                    void * t30 = GM_LD(void *, (((uint8_t *)t29) + 16));
                    uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t29) + 16) + 8));
                    void * t32 = gm_l0;
                    uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t32) + 16) + 8));
                    uint64_t x36 = t33;
                    uint64_t r34 = (uint64_t)(x36 - ((uint64_t)1ULL)); bool o35 = r34 > x36;
                    if (o35) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 51, 26);
                    uint64_t t37 = r34;
                    if ((uintptr_t)t37 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t37, t31, gm_srcdlo4gvcun8an, 51, 18);
                    gm_b0_1 t38 = gm_f_mul_nvid5c7((void *)NULL, cx, NULL, t28, &(*(gm_tbci5ospk5nnn *)(((uint8_t *)t30) + (uintptr_t)t37 * 48)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t39 = gm_l0;
                    void * t40 = (void *)(((uint8_t *)t39) + 16);
                    gm_b0_1 t41 = gm_f_push_33sq608((void *)NULL, cx, NULL, t40, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l2)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t42 = gm_l0;
    void * t43 = GM_LD(void *, (((uint8_t *)t42) + 16));
    uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 16) + 8));
    uint64_t t45 = gm_l1;
    if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srcdlo4gvcun8an, 54, 5);
    memmove(gm_out, (((uint8_t *)t43) + (uintptr_t)t45 * 48), 48);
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
inline __attribute__((aligned(4))) void gm_f_power_uiv65j0_s3ehn79(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_power_uiv65j0 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* k */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 16) + 8));
    uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
    if (t7) {
        void * t8 = gm_l0;
        void * t9 = (void *)(((uint8_t *)t8) + 16);
        void * t10 = gm_l0;
        uint64_t t11 = GM_LD(uint64_t, ((uint8_t *)t10));
        gm_tbci5ospk5nnn t12;
        gm_f_from_u64_6b0rbab_s3ehn79((void *)&t12, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t13 = gm_f_push_33sq608_s3ehn79((void *)NULL, cx, NULL, t9, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t14 = gm_l0;
            uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 16) + 8));
            uint64_t t16 = gm_l1;
            uint8_t t17 = (t15 <= t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                {
                    void * t18 = gm_l0;
                    void * t19 = GM_LD(void *, (((uint8_t *)t18) + 16));
                    uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t18) + 16) + 8));
                    void * t21 = gm_l0;
                    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 16) + 8));
                    uint64_t x25 = t22;
                    uint64_t r23 = (uint64_t)(x25 - ((uint64_t)1ULL)); bool o24 = r23 > x25;
                    if (o24) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 50, 31);
                    uint64_t t26 = r23;
                    if ((uintptr_t)t26 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t26, t20, gm_srcdlo4gvcun8an, 50, 23);
                    gm_tbci5ospk5nnn t27;
                    gm_f_clone_miu4phj_s3ehn79((void *)&t27, (void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)(((uint8_t *)t19) + (uintptr_t)t26 * 48)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l2 = t27;
                }
                {
                    void * t28 = (void *)((uint8_t *)&F.l2);
                    void * t29 = gm_l0;
                    void * t30 = GM_LD(void *, (((uint8_t *)t29) + 16));
                    uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t29) + 16) + 8));
                    void * t32 = gm_l0;
                    uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t32) + 16) + 8));
                    uint64_t x36 = t33;
                    uint64_t r34 = (uint64_t)(x36 - ((uint64_t)1ULL)); bool o35 = r34 > x36;
                    if (o35) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 51, 26);
                    uint64_t t37 = r34;
                    if ((uintptr_t)t37 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t37, t31, gm_srcdlo4gvcun8an, 51, 18);
                    gm_b0_1 t38 = gm_f_mul_nvid5c7_s3ehn79((void *)NULL, cx, NULL, t28, &(*(gm_tbci5ospk5nnn *)(((uint8_t *)t30) + (uintptr_t)t37 * 48)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t39 = gm_l0;
                    void * t40 = (void *)(((uint8_t *)t39) + 16);
                    gm_b0_1 t41 = gm_f_push_33sq608_s3ehn79((void *)NULL, cx, NULL, t40, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l2)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t42 = gm_l0;
    void * t43 = GM_LD(void *, (((uint8_t *)t42) + 16));
    uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 16) + 8));
    uint64_t t45 = gm_l1;
    if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srcdlo4gvcun8an, 54, 5);
    memmove(gm_out, (((uint8_t *)t43) + (uintptr_t)t45 * 48), 48);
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
inline __attribute__((aligned(4))) void gm_f_power_uiv65j0_s8bq5vr(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_power_uiv65j0 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* k */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 16) + 8));
    uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
    if (t7) {
        void * t8 = gm_l0;
        void * t9 = (void *)(((uint8_t *)t8) + 16);
        void * t10 = gm_l0;
        uint64_t t11 = GM_LD(uint64_t, ((uint8_t *)t10));
        gm_tbci5ospk5nnn t12;
        gm_f_from_u64_6b0rbab_s8bq5vr((void *)&t12, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t13 = gm_f_push_33sq608_s8bq5vr((void *)NULL, cx, NULL, t9, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t14 = gm_l0;
            uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 16) + 8));
            uint64_t t16 = gm_l1;
            uint8_t t17 = (t15 <= t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                {
                    void * t18 = gm_l0;
                    void * t19 = GM_LD(void *, (((uint8_t *)t18) + 16));
                    uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t18) + 16) + 8));
                    void * t21 = gm_l0;
                    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 16) + 8));
                    uint64_t x25 = t22;
                    uint64_t r23 = (uint64_t)(x25 - ((uint64_t)1ULL)); bool o24 = r23 > x25;
                    if (o24) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 50, 31);
                    uint64_t t26 = r23;
                    if ((uintptr_t)t26 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t26, t20, gm_srcdlo4gvcun8an, 50, 23);
                    gm_tbci5ospk5nnn t27;
                    gm_f_clone_miu4phj_s8bq5vr((void *)&t27, (void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)(((uint8_t *)t19) + (uintptr_t)t26 * 48)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l2 = t27;
                }
                {
                    void * t28 = (void *)((uint8_t *)&F.l2);
                    void * t29 = gm_l0;
                    void * t30 = GM_LD(void *, (((uint8_t *)t29) + 16));
                    uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t29) + 16) + 8));
                    void * t32 = gm_l0;
                    uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t32) + 16) + 8));
                    uint64_t x36 = t33;
                    uint64_t r34 = (uint64_t)(x36 - ((uint64_t)1ULL)); bool o35 = r34 > x36;
                    if (o35) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 51, 26);
                    uint64_t t37 = r34;
                    if ((uintptr_t)t37 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t37, t31, gm_srcdlo4gvcun8an, 51, 18);
                    gm_b0_1 t38 = gm_f_mul_nvid5c7_s8bq5vr((void *)NULL, cx, NULL, t28, &(*(gm_tbci5ospk5nnn *)(((uint8_t *)t30) + (uintptr_t)t37 * 48)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t39 = gm_l0;
                    void * t40 = (void *)(((uint8_t *)t39) + 16);
                    gm_b0_1 t41 = gm_f_push_33sq608_s8bq5vr((void *)NULL, cx, NULL, t40, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l2)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t42 = gm_l0;
    void * t43 = GM_LD(void *, (((uint8_t *)t42) + 16));
    uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 16) + 8));
    uint64_t t45 = gm_l1;
    if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srcdlo4gvcun8an, 54, 5);
    memmove(gm_out, (((uint8_t *)t43) + (uintptr_t)t45 * 48), 48);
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
inline __attribute__((aligned(4))) void gm_f_power_uiv65j0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_power_uiv65j0 F;
    void * gm_l0; /* p */
    uint64_t gm_l1; /* k */
    GM_STACK_CHECK(&F, 338u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 16) + 8));
    uint8_t t7 = ((t6 == ((uint64_t)0ULL)));
    if (t7) {
        void * t8 = gm_l0;
        void * t9 = (void *)(((uint8_t *)t8) + 16);
        void * t10 = gm_l0;
        uint64_t t11 = GM_LD(uint64_t, ((uint8_t *)t10));
        gm_tbci5ospk5nnn t12;
        gm_f_from_u64_6b0rbab_sso7d0d((void *)&t12, (void *)NULL, cx, NULL, t11);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b0_1 t13 = gm_f_push_33sq608_sso7d0d((void *)NULL, cx, NULL, t9, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        for (;;) {
            void * t14 = gm_l0;
            uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 16) + 8));
            uint64_t t16 = gm_l1;
            uint8_t t17 = (t15 <= t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                {
                    void * t18 = gm_l0;
                    void * t19 = GM_LD(void *, (((uint8_t *)t18) + 16));
                    uint64_t t20 = GM_LD(uint64_t, ((((uint8_t *)t18) + 16) + 8));
                    void * t21 = gm_l0;
                    uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t21) + 16) + 8));
                    uint64_t x25 = t22;
                    uint64_t r23 = (uint64_t)(x25 - ((uint64_t)1ULL)); bool o24 = r23 > x25;
                    if (o24) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 50, 31);
                    uint64_t t26 = r23;
                    if ((uintptr_t)t26 >= (uintptr_t)(t20)) gm_trap_index((uintptr_t)t26, t20, gm_srcdlo4gvcun8an, 50, 23);
                    gm_tbci5ospk5nnn t27;
                    gm_f_clone_miu4phj_sso7d0d((void *)&t27, (void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)(((uint8_t *)t19) + (uintptr_t)t26 * 48)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l2 = t27;
                }
                {
                    void * t28 = (void *)((uint8_t *)&F.l2);
                    void * t29 = gm_l0;
                    void * t30 = GM_LD(void *, (((uint8_t *)t29) + 16));
                    uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t29) + 16) + 8));
                    void * t32 = gm_l0;
                    uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t32) + 16) + 8));
                    uint64_t x36 = t33;
                    uint64_t r34 = (uint64_t)(x36 - ((uint64_t)1ULL)); bool o35 = r34 > x36;
                    if (o35) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 51, 26);
                    uint64_t t37 = r34;
                    if ((uintptr_t)t37 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t37, t31, gm_srcdlo4gvcun8an, 51, 18);
                    gm_b0_1 t38 = gm_f_mul_nvid5c7_sso7d0d((void *)NULL, cx, NULL, t28, &(*(gm_tbci5ospk5nnn *)(((uint8_t *)t30) + (uintptr_t)t37 * 48)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t39 = gm_l0;
                    void * t40 = (void *)(((uint8_t *)t39) + 16);
                    gm_b0_1 t41 = gm_f_push_33sq608_sso7d0d((void *)NULL, cx, NULL, t40, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l2)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t42 = gm_l0;
    void * t43 = GM_LD(void *, (((uint8_t *)t42) + 16));
    uint64_t t44 = GM_LD(uint64_t, ((((uint8_t *)t42) + 16) + 8));
    uint64_t t45 = gm_l1;
    if ((uintptr_t)t45 >= (uintptr_t)(t44)) gm_trap_index((uintptr_t)t45, t44, gm_srcdlo4gvcun8an, 54, 5);
    memmove(gm_out, (((uint8_t *)t43) + (uintptr_t)t45 * 48), 48);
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
inline __attribute__((aligned(4))) void gm_f_powers_8t4oijk(void *gm_out, uint32_t a0, gm_cs6mnftt383dnt a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_powers_8t4oijk F;
    uint32_t gm_l0; /* base */
    gm_t3mf58gv9kf3n gm_l1; /* a */
    gm_t2lqu8jsj511d gm_l2; /* c */
    GM_STACK_CHECK(&F, 200u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t3mf58gv9kf3n, a1);
    gm_trqfvmjtt4sij gm_l3;
    uint32_t t3 = gm_l0;
    gm_t2lqu8jsj511d t4 = gm_f_chunk_ed2cq73(t3);
    gm_l2 = t4;
    {
        uint64_t t5 = GM_LD(uint64_t, ((uint8_t *)&gm_l2));
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        {
            gm_t3mf58gv9kf3n t7 = gm_l1;
            gm_t2cmv53p8kr8d t8 = GM_CONV(gm_t2cmv53p8kr8d, gm_f_trapping_6oah7tu(GM_CONV(gm_cs6mnftt383dnt, t7)));
            gm_t2cmv53p8kr8d t9 = t8;
            gm_node wn10 = {.eff = 587034433, .kind = GM_DECL, .clauses = gm_hd3vv13rje3f, .env = (void *)&t9, .hctx = cx, .with_frame = &F.h, .with_label = 0, .result = (void *)&F.w0, .fw = NULL, .next = cx};
            gm_f_list_ghuba9i_sj8os3n((void *)&gm_l3, (void *)NULL, (&wn10), NULL);
        }
gm_lb1:;
        F.w0 = gm_l3;
we11:;
        gm_l3 = F.w0;
        gm_trqfvmjtt4sij t13 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&gm_l3));
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_tpaa0fuaosc70 *)gm_out) + 0), t5);
        GM_ST(uint64_t, ((uint8_t *)&(*(gm_tpaa0fuaosc70 *)gm_out) + 8), t6);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tpaa0fuaosc70 *)gm_out) + 16), t13);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_tpaa0fuaosc70 gm_f_powers_8t4oijk_c(uint32_t a0, gm_cs6mnftt383dnt a1) { gm_tpaa0fuaosc70 gm_r; gm_f_powers_8t4oijk(&gm_r, a0, a1); return gm_r; }
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_digits_dpepm9q(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_push_digits_dpepm9q F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* mult */
    uint64_t gm_l2; /* value */
    gm_ti32ikugr0asu gm_l3; /* one */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_b0_1 t4 = gm_f_mul_limb_di92u1u((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = gm_l2;
    gm_ti32ikugr0asu t6;
    GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t5);
    gm_l3 = t6;
    uint64_t t7 = gm_l2;
    uint8_t t8 = (t7 > ((uint64_t)0ULL));
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = (void *)((uint8_t *)&gm_l3);
        uint64_t t11 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(((uint8_t *)t10 + (uintptr_t)((uint64_t)0ULL) * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(t11));
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
        gm_b0_1 t14 = gm_f_mag_add_aj3v12j((void *)NULL, cx, NULL, t9, t13);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_digits_dpepm9q_s3ehn79(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_push_digits_dpepm9q F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* mult */
    uint64_t gm_l2; /* value */
    gm_ti32ikugr0asu gm_l3; /* one */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_b0_1 t4 = gm_f_mul_limb_di92u1u_s3ehn79((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = gm_l2;
    gm_ti32ikugr0asu t6;
    GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t5);
    gm_l3 = t6;
    uint64_t t7 = gm_l2;
    uint8_t t8 = (t7 > ((uint64_t)0ULL));
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = (void *)((uint8_t *)&gm_l3);
        uint64_t t11 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(((uint8_t *)t10 + (uintptr_t)((uint64_t)0ULL) * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(t11));
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
        gm_b0_1 t14 = gm_f_mag_add_aj3v12j_s3ehn79((void *)NULL, cx, NULL, t9, t13);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_digits_dpepm9q_s8bq5vr(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_push_digits_dpepm9q F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* mult */
    uint64_t gm_l2; /* value */
    gm_ti32ikugr0asu gm_l3; /* one */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_b0_1 t4 = gm_f_mul_limb_di92u1u_s8bq5vr((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = gm_l2;
    gm_ti32ikugr0asu t6;
    GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t5);
    gm_l3 = t6;
    uint64_t t7 = gm_l2;
    uint8_t t8 = (t7 > ((uint64_t)0ULL));
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = (void *)((uint8_t *)&gm_l3);
        uint64_t t11 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(((uint8_t *)t10 + (uintptr_t)((uint64_t)0ULL) * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(t11));
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
        gm_b0_1 t14 = gm_f_mag_add_aj3v12j_s8bq5vr((void *)NULL, cx, NULL, t9, t13);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_push_digits_dpepm9q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, uint64_t a2) {
    struct gm_fr_push_digits_dpepm9q F;
    void * gm_l0; /* z */
    uint64_t gm_l1; /* mult */
    uint64_t gm_l2; /* value */
    gm_ti32ikugr0asu gm_l3; /* one */
    GM_STACK_CHECK(&F, 129u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint64_t t3 = gm_l1;
    gm_b0_1 t4 = gm_f_mul_limb_di92u1u_sso7d0d((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = gm_l2;
    gm_ti32ikugr0asu t6;
    GM_ST(uint64_t, ((uint8_t *)&t6 + 0), t5);
    gm_l3 = t6;
    uint64_t t7 = gm_l2;
    uint8_t t8 = (t7 > ((uint64_t)0ULL));
    if (t8) {
        void * t9 = gm_l0;
        void * t10 = (void *)((uint8_t *)&gm_l3);
        uint64_t t11 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t12;
        GM_ST(void *, (uint8_t *)&t12, (void *)(((uint8_t *)t10 + (uintptr_t)((uint64_t)0ULL) * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t12 + 8, (uintptr_t)(t11));
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)&t12));
        gm_b0_1 t14 = gm_f_mag_add_aj3v12j_sso7d0d((void *)NULL, cx, NULL, t9, t13);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_mag_hv1r537(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, void * a3, uint64_t a4) {
    struct gm_fr_write_mag_hv1r537 F;
    void * gm_l0; /* x */
    void * gm_l1; /* out */
    uint32_t gm_l2; /* base */
    void * gm_l3; /* p */
    uint64_t gm_l4; /* width */
    uint64_t gm_l5; /* k */
    uint64_t gm_l7; /* low_digits */
    uint64_t gm_l9; /* first */
    uint64_t gm_l10; /* v */
    uint64_t gm_l11; /* n */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    uint64_t gm_l15; /* v */
    uint64_t gm_l17; /* m */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    GM_STACK_CHECK(&F, 1407u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tbci5ospk5nnn gm_l20;
    gm_trqfvmjtt4sij gm_l21;
    gm_b16_8 gm_l22;
    uint64_t gm_l23;
    {
        void * t32 = gm_l0;
        uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t32) + 8) + 8));
        uint8_t t34 = (t33 > ((uint64_t)40ULL));
        if (t34) {
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    {
                        void * t35 = gm_l3;
                        uint64_t t36 = gm_l5;
                        uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
                        if (o38) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 76, 24);
                        uint64_t t39 = r37;
                        gm_f_power_uiv65j0((void *)&gm_l20, (void *)NULL, cx, NULL, t35, t39);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memmove(((uint8_t *)&gm_l21), (((uint8_t *)&gm_l20) + 8), 40);
                    }
                    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                    gm_l22 = t40;
                    uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint64_t r42; bool o43 = __builtin_mul_overflow(t41, ((uint64_t)2ULL), &r42);
                    if (o43) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 76, 15);
                    uint64_t t44 = r42;
                    void * t45 = gm_l0;
                    uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 8) + 8));
                    uint8_t t47 = (t44 <= t46);
                    if (!t47) {
                        goto gm_lb2;
                    }
                    {
                        uint64_t t48 = gm_l5;
                        uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                        if (o50) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 76, 62);
                        uint64_t t51 = r49;
                        gm_l5 = t51;
                    }
gm_lb4:;
                }
            }
gm_lb2:;
            {
                gm_tbci5ospk5nnn t52;
                gm_f_new_20tfatq((void *)&t52, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l6 = t52;
            }
            {
                void * t53 = gm_l0;
                void * t54 = gm_l3;
                uint64_t t55 = gm_l5;
                gm_tbci5ospk5nnn t56;
                gm_f_power_uiv65j0((void *)&t56, (void *)NULL, cx, NULL, t54, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t57 = (void *)((uint8_t *)&F.l6);
                gm_b0_1 t58 = gm_f_div_rem_dg65a5k((void *)NULL, cx, NULL, t53, &t56, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t59 = gm_l3;
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)t59) + 8));
            uint64_t t61 = gm_l5;
            unsigned __int128 n62 = (unsigned __int128)t61;
            if (n62 >= 64) gm_trap_shift((uint64_t)n62, "usize", gm_srcdlo4gvcun8an, 79, 23);
            uint64_t r63 = (uint64_t)((uint64_t)t60 << (int)n62);
            bool o64 = (uint64_t)(r63 >> (int)n62) != t60;
            if (o64) gm_trap("integer overflow in `<<`", gm_srcdlo4gvcun8an, 79, 23);
            uint64_t t65 = r63;
            gm_l7 = t65;
            void * t66 = gm_l0;
            void * t67 = gm_l1;
            uint32_t t68 = gm_l2;
            void * t69 = gm_l3;
            uint64_t t70 = gm_l4;
            uint64_t t71 = gm_l7;
            uint8_t t72 = (t70 > t71);
            if (t72) {
                uint64_t t73 = gm_l4;
                uint64_t t74 = gm_l7;
                uint64_t x77 = t73;
                uint64_t r75 = (uint64_t)(x77 - t74); bool o76 = r75 > x77;
                if (o76) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 80, 61);
                uint64_t t78 = r75;
                gm_l23 = t78;
            } else {
                gm_l23 = ((uint64_t)0ULL);
            }
            uint64_t t79 = gm_l23;
            gm_b0_1 t80 = gm_f_write_mag_hv1r537((void *)NULL, cx, NULL, t66, t67, t68, t69, t79);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t81 = (void *)((uint8_t *)&F.l6);
            void * t82 = gm_l1;
            uint32_t t83 = gm_l2;
            void * t84 = gm_l3;
            uint64_t t85 = gm_l7;
            gm_b0_1 t86 = gm_f_write_mag_hv1r537((void *)NULL, cx, NULL, t81, t82, t83, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t87 = gm_l0;
        void * t88 = (void *)(((uint8_t *)t87) + 8);
        gm_t3mf58gv9kf3n t89 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t88));
        gm_trqfvmjtt4sij t90;
        gm_f_empty_req518t((void *)&t90, GM_CONV(gm_cs6mnftt383dnt, t89));
        F.l8 = t90;
        void * t91 = (void *)((uint8_t *)&F.l8);
        void * t92 = gm_l0;
        uint64_t t93 = GM_LD(uint64_t, ((((uint8_t *)t92) + 8) + 8));
        uint64_t r94; bool o95 = __builtin_mul_overflow(t93, ((uint64_t)64ULL), &r94);
        if (o95) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 88, 19);
        uint64_t t96 = r94;
        void * t97 = gm_l3;
        uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)t97) + 8));
        if (t98 == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 88, 19);
        uint64_t t99 = (uint64_t)(t96 / t98);
        uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)1ULL), &r100);
        if (o101) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 88, 19);
        uint64_t t102 = r100;
        gm_b0_1 t103 = gm_f_reserve_nfvqel3((void *)NULL, cx, NULL, t91, t102);
        if (gm_unw.kind) {
            goto gm_ld31_2;
        }
        {
            for (;;) {
                void * t104 = gm_l0;
                uint64_t t105 = GM_LD(uint64_t, ((((uint8_t *)t104) + 8) + 8));
                uint8_t t106 = (t105 > ((uint64_t)0ULL));
                if (!t106) {
                    goto gm_lb5;
                }
                {
                    void * t107 = (void *)((uint8_t *)&F.l8);
                    void * t108 = gm_l0;
                    void * t109 = gm_l3;
                    uint64_t t110 = GM_LD(uint64_t, ((uint8_t *)t109));
                    uint64_t t111 = gm_f_div_limb_4qvm6h9(t108, t110);
                    gm_b0_1 t112 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t107, t111);
                    if (gm_unw.kind) {
                        goto gm_ld31_2;
                    }
                }
gm_lb7:;
            }
        }
gm_lb5:;
        gm_l9 = ((uint64_t)0ULL);
        uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
        uint8_t t114 = (t113 > ((uint64_t)0ULL));
        if (t114) {
            void * t115 = GM_LD(void *, ((uint8_t *)&F.l8));
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
            uint64_t x120 = t117;
            uint64_t r118 = (uint64_t)(x120 - ((uint64_t)1ULL)); bool o119 = r118 > x120;
            if (o119) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 93, 20);
            uint64_t t121 = r118;
            if ((uintptr_t)t121 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t121, t116, gm_srcdlo4gvcun8an, 93, 14);
            uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)t115) + (uintptr_t)t121 * 8));
            gm_l10 = t122;
            {
                for (;;) {
                    uint64_t t123 = gm_l10;
                    uint8_t t124 = (t123 > ((uint64_t)0ULL));
                    if (!t124) {
                        goto gm_lb8;
                    }
                    {
                        uint64_t t125 = gm_l10;
                        uint32_t t126 = gm_l2;
                        uint64_t t127 = (uint64_t)t126;
                        if (t127 == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 95, 13);
                        uint64_t t128 = (uint64_t)(t125 / t127);
                        gm_l10 = t128;
                        uint64_t t129 = gm_l9;
                        uint64_t r130; bool o131 = __builtin_add_overflow(t129, ((uint64_t)1ULL), &r130);
                        if (o131) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 96, 13);
                        uint64_t t132 = r130;
                        gm_l9 = t132;
                    }
gm_lb10:;
                }
            }
gm_lb8:;
        }
        uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
        uint8_t t134 = ((t133 == ((uint64_t)0ULL)));
        if (t134) {
            gm_l11 = ((uint64_t)0ULL);
        } else {
            uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
            uint64_t x138 = t135;
            uint64_t r136 = (uint64_t)(x138 - ((uint64_t)1ULL)); bool o137 = r136 > x138;
            if (o137) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 99, 39);
            uint64_t t139 = r136;
            void * t140 = gm_l3;
            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t140) + 8));
            uint64_t r142; bool o143 = __builtin_mul_overflow(t139, t141, &r142);
            if (o143) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 99, 38);
            uint64_t t144 = r142;
            uint64_t t145 = gm_l9;
            uint64_t r146; bool o147 = __builtin_add_overflow(t144, t145, &r146);
            if (o147) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 99, 38);
            uint64_t t148 = r146;
            gm_l11 = t148;
        }
        void * t149 = gm_l1;
        uint64_t t150 = gm_l4;
        uint64_t t151 = gm_l11;
        uint64_t t152 = (t150 > t151 ? t150 : t151);
        gm_b0_1 t153 = gm_f_reserve_d1qo8mf((void *)NULL, cx, NULL, t149, t152);
        if (gm_unw.kind) {
            goto gm_ld31_2;
        }
        uint64_t t154 = gm_l11;
        gm_l13 = t154;
        uint64_t t155 = gm_l4;
        gm_l12 = t155;
        {
            for (;;) {
                uint64_t t156 = gm_l13;
                uint64_t t157 = gm_l12;
                uint8_t t158 = (t156 < t157);
                if (!t158) {
                    goto gm_lb11;
                }
                {
                    {
                        {
                            void * t159 = gm_l1;
                            gm_b0_1 t160 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t159, ((uint8_t)48ULL));
                            if (gm_unw.kind) {
                                goto gm_ld31_2;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdlo4gvcun8an, 101, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t161 = gm_l13;
                uint64_t t162 = (uint64_t)((uint64_t)t161 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t162;
            }
        }
gm_lb11:;
        uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
        gm_l14 = t163;
        {
            for (;;) {
                uint64_t t164 = gm_l14;
                uint8_t t165 = (t164 > ((uint64_t)0ULL));
                if (!t165) {
                    goto gm_lb16;
                }
                {
                    uint64_t t166 = gm_l14;
                    uint64_t x169 = t166;
                    uint64_t r167 = (uint64_t)(x169 - ((uint64_t)1ULL)); bool o168 = r167 > x169;
                    if (o168) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 104, 9);
                    uint64_t t170 = r167;
                    gm_l14 = t170;
                    void * t171 = GM_LD(void *, ((uint8_t *)&F.l8));
                    uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                    uint64_t t173 = gm_l14;
                    if ((uintptr_t)t173 >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)t173, t172, gm_srcdlo4gvcun8an, 105, 14);
                    uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)t171) + (uintptr_t)t173 * 8));
                    gm_l15 = t174;
                    gm_l17 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t175 = gm_l15;
                            uint8_t t176 = (t175 > ((uint64_t)0ULL));
                            if (!t176) {
                                goto gm_lb19;
                            }
                            {
                                uint64_t t177 = gm_l17;
                                if ((uintptr_t)t177 >= (uintptr_t)(((uint64_t)64ULL))) gm_trap_index((uintptr_t)t177, ((uint64_t)64ULL), gm_srcdlo4gvcun8an, 109, 13);
                                void * t178 = GM_LD(void *, ((uint8_t *)gm_c6mgd0fj5ak));
                                uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)gm_c6mgd0fj5ak) + 8));
                                uint64_t t180 = gm_l15;
                                uint32_t t181 = gm_l2;
                                uint64_t t182 = (uint64_t)t181;
                                if (t182 == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 109, 32);
                                uint64_t t183 = (uint64_t)(t180 % t182);
                                if ((uintptr_t)t183 >= (uintptr_t)(t179)) gm_trap_index((uintptr_t)t183, t179, gm_srcdlo4gvcun8an, 109, 25);
                                uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)t178) + (uintptr_t)t183 * 1));
                                GM_ST(uint8_t, (((uint8_t *)&F.l16) + (uintptr_t)t177 * 1), t184);
                                uint64_t t185 = gm_l15;
                                uint32_t t186 = gm_l2;
                                uint64_t t187 = (uint64_t)t186;
                                if (t187 == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 110, 13);
                                uint64_t t188 = (uint64_t)(t185 / t187);
                                gm_l15 = t188;
                                uint64_t t189 = gm_l17;
                                uint64_t r190; bool o191 = __builtin_add_overflow(t189, ((uint64_t)1ULL), &r190);
                                if (o191) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 111, 13);
                                uint64_t t192 = r190;
                                gm_l17 = t192;
                            }
gm_lb21:;
                        }
                    }
gm_lb19:;
                    uint64_t t193 = gm_l14;
                    uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                    uint64_t x197 = t194;
                    uint64_t r195 = (uint64_t)(x197 - ((uint64_t)1ULL)); bool o196 = r195 > x197;
                    if (o196) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 113, 16);
                    uint64_t t198 = r195;
                    uint8_t t199 = (t193 < t198);
                    if (t199) {
                        uint64_t t200 = gm_l17;
                        gm_l19 = t200;
                        void * t201 = gm_l3;
                        uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)t201) + 8));
                        gm_l18 = t202;
                        {
                            for (;;) {
                                uint64_t t203 = gm_l19;
                                uint64_t t204 = gm_l18;
                                uint8_t t205 = (t203 < t204);
                                if (!t205) {
                                    goto gm_lb22;
                                }
                                {
                                    {
                                        {
                                            void * t206 = gm_l1;
                                            gm_b0_1 t207 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t206, ((uint8_t)48ULL));
                                            if (gm_unw.kind) {
                                                goto gm_ld31_2;
                                            }
                                            goto gm_lb25;
                                        }
gm_lb26:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcdlo4gvcun8an, 114, 13);
                                    }
gm_lb25:;
                                }
gm_lb24:;
                                uint64_t t208 = gm_l19;
                                uint64_t t209 = (uint64_t)((uint64_t)t208 + (uint64_t)((uint64_t)1ULL));
                                gm_l19 = t209;
                            }
                        }
gm_lb22:;
                    }
                    {
                        for (;;) {
                            uint64_t t210 = gm_l17;
                            uint8_t t211 = (t210 > ((uint64_t)0ULL));
                            if (!t211) {
                                goto gm_lb27;
                            }
                            {
                                uint64_t t212 = gm_l17;
                                uint64_t x215 = t212;
                                uint64_t r213 = (uint64_t)(x215 - ((uint64_t)1ULL)); bool o214 = r213 > x215;
                                if (o214) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 117, 13);
                                uint64_t t216 = r213;
                                gm_l17 = t216;
                                void * t217 = gm_l1;
                                uint64_t t218 = gm_l17;
                                if ((uintptr_t)t218 >= (uintptr_t)(((uint64_t)64ULL))) gm_trap_index((uintptr_t)t218, ((uint64_t)64ULL), gm_srcdlo4gvcun8an, 118, 22);
                                uint8_t t219 = GM_LD(uint8_t, (((uint8_t *)&F.l16) + (uintptr_t)t218 * 1));
                                gm_b0_1 t220 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t217, t219);
                                if (gm_unw.kind) {
                                    goto gm_ld31_2;
                                }
                            }
gm_lb29:;
                        }
                    }
gm_lb27:;
                }
gm_lb18:;
            }
        }
gm_lb16:;
    }
    {
        void * t222 = (void *)((uint8_t *)&F.l8);
        gm_f_deinit_v2ik7pl(t222);
    }
    {
        void * t224 = gm_l0;
        gm_f_deinit_bmj0um5(t224);
    }
    goto gm_ls225;
gm_ld31_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t227 = (void *)((uint8_t *)&F.l8);
        gm_f_deinit_v2ik7pl(t227);
        gm_unw = gm_saved;
    }
gm_ld31_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t229 = gm_l0;
        gm_f_deinit_bmj0um5(t229);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls225:;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_write_mag_hv1r537_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint32_t a2, void * a3, uint64_t a4) {
    struct gm_fr_write_mag_hv1r537 F;
    void * gm_l0; /* x */
    void * gm_l1; /* out */
    uint32_t gm_l2; /* base */
    void * gm_l3; /* p */
    uint64_t gm_l4; /* width */
    uint64_t gm_l5; /* k */
    uint64_t gm_l7; /* low_digits */
    uint64_t gm_l9; /* first */
    uint64_t gm_l10; /* v */
    uint64_t gm_l11; /* n */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    uint64_t gm_l15; /* v */
    uint64_t gm_l17; /* m */
    uint64_t gm_l18; /* <tmp> */
    uint64_t gm_l19; /* <tmp> */
    GM_STACK_CHECK(&F, 1407u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_tbci5ospk5nnn gm_l20;
    gm_trqfvmjtt4sij gm_l21;
    gm_b16_8 gm_l22;
    uint64_t gm_l23;
    {
        void * t32 = gm_l0;
        uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t32) + 8) + 8));
        uint8_t t34 = (t33 > ((uint64_t)40ULL));
        if (t34) {
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    {
                        void * t35 = gm_l3;
                        uint64_t t36 = gm_l5;
                        uint64_t r37; bool o38 = __builtin_add_overflow(t36, ((uint64_t)1ULL), &r37);
                        if (o38) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 76, 24);
                        uint64_t t39 = r37;
                        gm_f_power_uiv65j0_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t35, t39);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        memmove(((uint8_t *)&gm_l21), (((uint8_t *)&gm_l20) + 8), 40);
                    }
                    gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l21));
                    gm_l22 = t40;
                    uint64_t t41 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint64_t r42; bool o43 = __builtin_mul_overflow(t41, ((uint64_t)2ULL), &r42);
                    if (o43) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 76, 15);
                    uint64_t t44 = r42;
                    void * t45 = gm_l0;
                    uint64_t t46 = GM_LD(uint64_t, ((((uint8_t *)t45) + 8) + 8));
                    uint8_t t47 = (t44 <= t46);
                    if (!t47) {
                        goto gm_lb2;
                    }
                    {
                        uint64_t t48 = gm_l5;
                        uint64_t r49; bool o50 = __builtin_add_overflow(t48, ((uint64_t)1ULL), &r49);
                        if (o50) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 76, 62);
                        uint64_t t51 = r49;
                        gm_l5 = t51;
                    }
gm_lb4:;
                }
            }
gm_lb2:;
            {
                gm_tbci5ospk5nnn t52;
                gm_f_new_20tfatq_sso7d0d((void *)&t52, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l6 = t52;
            }
            {
                void * t53 = gm_l0;
                void * t54 = gm_l3;
                uint64_t t55 = gm_l5;
                gm_tbci5ospk5nnn t56;
                gm_f_power_uiv65j0_sso7d0d((void *)&t56, (void *)NULL, cx, NULL, t54, t55);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t57 = (void *)((uint8_t *)&F.l6);
                gm_b0_1 t58 = gm_f_div_rem_dg65a5k_sso7d0d((void *)NULL, cx, NULL, t53, &t56, t57);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            void * t59 = gm_l3;
            uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)t59) + 8));
            uint64_t t61 = gm_l5;
            unsigned __int128 n62 = (unsigned __int128)t61;
            if (n62 >= 64) gm_trap_shift((uint64_t)n62, "usize", gm_srcdlo4gvcun8an, 79, 23);
            uint64_t r63 = (uint64_t)((uint64_t)t60 << (int)n62);
            bool o64 = (uint64_t)(r63 >> (int)n62) != t60;
            if (o64) gm_trap("integer overflow in `<<`", gm_srcdlo4gvcun8an, 79, 23);
            uint64_t t65 = r63;
            gm_l7 = t65;
            void * t66 = gm_l0;
            void * t67 = gm_l1;
            uint32_t t68 = gm_l2;
            void * t69 = gm_l3;
            uint64_t t70 = gm_l4;
            uint64_t t71 = gm_l7;
            uint8_t t72 = (t70 > t71);
            if (t72) {
                uint64_t t73 = gm_l4;
                uint64_t t74 = gm_l7;
                uint64_t x77 = t73;
                uint64_t r75 = (uint64_t)(x77 - t74); bool o76 = r75 > x77;
                if (o76) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 80, 61);
                uint64_t t78 = r75;
                gm_l23 = t78;
            } else {
                gm_l23 = ((uint64_t)0ULL);
            }
            uint64_t t79 = gm_l23;
            gm_b0_1 t80 = gm_f_write_mag_hv1r537_sso7d0d((void *)NULL, cx, NULL, t66, t67, t68, t69, t79);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t81 = (void *)((uint8_t *)&F.l6);
            void * t82 = gm_l1;
            uint32_t t83 = gm_l2;
            void * t84 = gm_l3;
            uint64_t t85 = gm_l7;
            gm_b0_1 t86 = gm_f_write_mag_hv1r537_sso7d0d((void *)NULL, cx, NULL, t81, t82, t83, t84, t85);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        void * t87 = gm_l0;
        void * t88 = (void *)(((uint8_t *)t87) + 8);
        gm_t3mf58gv9kf3n t89 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t88));
        gm_trqfvmjtt4sij t90;
        gm_f_empty_req518t((void *)&t90, GM_CONV(gm_cs6mnftt383dnt, t89));
        F.l8 = t90;
        void * t91 = (void *)((uint8_t *)&F.l8);
        void * t92 = gm_l0;
        uint64_t t93 = GM_LD(uint64_t, ((((uint8_t *)t92) + 8) + 8));
        uint64_t r94; bool o95 = __builtin_mul_overflow(t93, ((uint64_t)64ULL), &r94);
        if (o95) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 88, 19);
        uint64_t t96 = r94;
        void * t97 = gm_l3;
        uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)t97) + 8));
        if (t98 == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 88, 19);
        uint64_t t99 = (uint64_t)(t96 / t98);
        uint64_t r100; bool o101 = __builtin_add_overflow(t99, ((uint64_t)1ULL), &r100);
        if (o101) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 88, 19);
        uint64_t t102 = r100;
        gm_b0_1 t103 = gm_f_reserve_nfvqel3_sso7d0d((void *)NULL, cx, NULL, t91, t102);
        if (gm_unw.kind) {
            goto gm_ld31_2;
        }
        {
            for (;;) {
                void * t104 = gm_l0;
                uint64_t t105 = GM_LD(uint64_t, ((((uint8_t *)t104) + 8) + 8));
                uint8_t t106 = (t105 > ((uint64_t)0ULL));
                if (!t106) {
                    goto gm_lb5;
                }
                {
                    void * t107 = (void *)((uint8_t *)&F.l8);
                    void * t108 = gm_l0;
                    void * t109 = gm_l3;
                    uint64_t t110 = GM_LD(uint64_t, ((uint8_t *)t109));
                    uint64_t t111 = gm_f_div_limb_4qvm6h9(t108, t110);
                    gm_b0_1 t112 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t107, t111);
                    if (gm_unw.kind) {
                        goto gm_ld31_2;
                    }
                }
gm_lb7:;
            }
        }
gm_lb5:;
        gm_l9 = ((uint64_t)0ULL);
        uint64_t t113 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
        uint8_t t114 = (t113 > ((uint64_t)0ULL));
        if (t114) {
            void * t115 = GM_LD(void *, ((uint8_t *)&F.l8));
            uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
            uint64_t t117 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
            uint64_t x120 = t117;
            uint64_t r118 = (uint64_t)(x120 - ((uint64_t)1ULL)); bool o119 = r118 > x120;
            if (o119) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 93, 20);
            uint64_t t121 = r118;
            if ((uintptr_t)t121 >= (uintptr_t)(t116)) gm_trap_index((uintptr_t)t121, t116, gm_srcdlo4gvcun8an, 93, 14);
            uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)t115) + (uintptr_t)t121 * 8));
            gm_l10 = t122;
            {
                for (;;) {
                    uint64_t t123 = gm_l10;
                    uint8_t t124 = (t123 > ((uint64_t)0ULL));
                    if (!t124) {
                        goto gm_lb8;
                    }
                    {
                        uint64_t t125 = gm_l10;
                        uint32_t t126 = gm_l2;
                        uint64_t t127 = (uint64_t)t126;
                        if (t127 == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 95, 13);
                        uint64_t t128 = (uint64_t)(t125 / t127);
                        gm_l10 = t128;
                        uint64_t t129 = gm_l9;
                        uint64_t r130; bool o131 = __builtin_add_overflow(t129, ((uint64_t)1ULL), &r130);
                        if (o131) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 96, 13);
                        uint64_t t132 = r130;
                        gm_l9 = t132;
                    }
gm_lb10:;
                }
            }
gm_lb8:;
        }
        uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
        uint8_t t134 = ((t133 == ((uint64_t)0ULL)));
        if (t134) {
            gm_l11 = ((uint64_t)0ULL);
        } else {
            uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
            uint64_t x138 = t135;
            uint64_t r136 = (uint64_t)(x138 - ((uint64_t)1ULL)); bool o137 = r136 > x138;
            if (o137) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 99, 39);
            uint64_t t139 = r136;
            void * t140 = gm_l3;
            uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)t140) + 8));
            uint64_t r142; bool o143 = __builtin_mul_overflow(t139, t141, &r142);
            if (o143) gm_trap("integer overflow in `*`", gm_srcdlo4gvcun8an, 99, 38);
            uint64_t t144 = r142;
            uint64_t t145 = gm_l9;
            uint64_t r146; bool o147 = __builtin_add_overflow(t144, t145, &r146);
            if (o147) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 99, 38);
            uint64_t t148 = r146;
            gm_l11 = t148;
        }
        void * t149 = gm_l1;
        uint64_t t150 = gm_l4;
        uint64_t t151 = gm_l11;
        uint64_t t152 = (t150 > t151 ? t150 : t151);
        gm_b0_1 t153 = gm_f_reserve_d1qo8mf_sso7d0d((void *)NULL, cx, NULL, t149, t152);
        if (gm_unw.kind) {
            goto gm_ld31_2;
        }
        uint64_t t154 = gm_l11;
        gm_l13 = t154;
        uint64_t t155 = gm_l4;
        gm_l12 = t155;
        {
            for (;;) {
                uint64_t t156 = gm_l13;
                uint64_t t157 = gm_l12;
                uint8_t t158 = (t156 < t157);
                if (!t158) {
                    goto gm_lb11;
                }
                {
                    {
                        {
                            void * t159 = gm_l1;
                            gm_b0_1 t160 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t159, ((uint8_t)48ULL));
                            if (gm_unw.kind) {
                                goto gm_ld31_2;
                            }
                            goto gm_lb14;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_srcdlo4gvcun8an, 101, 5);
                    }
gm_lb14:;
                }
gm_lb13:;
                uint64_t t161 = gm_l13;
                uint64_t t162 = (uint64_t)((uint64_t)t161 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t162;
            }
        }
gm_lb11:;
        uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
        gm_l14 = t163;
        {
            for (;;) {
                uint64_t t164 = gm_l14;
                uint8_t t165 = (t164 > ((uint64_t)0ULL));
                if (!t165) {
                    goto gm_lb16;
                }
                {
                    uint64_t t166 = gm_l14;
                    uint64_t x169 = t166;
                    uint64_t r167 = (uint64_t)(x169 - ((uint64_t)1ULL)); bool o168 = r167 > x169;
                    if (o168) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 104, 9);
                    uint64_t t170 = r167;
                    gm_l14 = t170;
                    void * t171 = GM_LD(void *, ((uint8_t *)&F.l8));
                    uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                    uint64_t t173 = gm_l14;
                    if ((uintptr_t)t173 >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)t173, t172, gm_srcdlo4gvcun8an, 105, 14);
                    uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)t171) + (uintptr_t)t173 * 8));
                    gm_l15 = t174;
                    gm_l17 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t175 = gm_l15;
                            uint8_t t176 = (t175 > ((uint64_t)0ULL));
                            if (!t176) {
                                goto gm_lb19;
                            }
                            {
                                uint64_t t177 = gm_l17;
                                if ((uintptr_t)t177 >= (uintptr_t)(((uint64_t)64ULL))) gm_trap_index((uintptr_t)t177, ((uint64_t)64ULL), gm_srcdlo4gvcun8an, 109, 13);
                                void * t178 = GM_LD(void *, ((uint8_t *)gm_c6mgd0fj5ak));
                                uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)gm_c6mgd0fj5ak) + 8));
                                uint64_t t180 = gm_l15;
                                uint32_t t181 = gm_l2;
                                uint64_t t182 = (uint64_t)t181;
                                if (t182 == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 109, 32);
                                uint64_t t183 = (uint64_t)(t180 % t182);
                                if ((uintptr_t)t183 >= (uintptr_t)(t179)) gm_trap_index((uintptr_t)t183, t179, gm_srcdlo4gvcun8an, 109, 25);
                                uint8_t t184 = GM_LD(uint8_t, (((uint8_t *)t178) + (uintptr_t)t183 * 1));
                                GM_ST(uint8_t, (((uint8_t *)&F.l16) + (uintptr_t)t177 * 1), t184);
                                uint64_t t185 = gm_l15;
                                uint32_t t186 = gm_l2;
                                uint64_t t187 = (uint64_t)t186;
                                if (t187 == 0) gm_trap("division by zero", gm_srcdlo4gvcun8an, 110, 13);
                                uint64_t t188 = (uint64_t)(t185 / t187);
                                gm_l15 = t188;
                                uint64_t t189 = gm_l17;
                                uint64_t r190; bool o191 = __builtin_add_overflow(t189, ((uint64_t)1ULL), &r190);
                                if (o191) gm_trap("integer overflow in `+`", gm_srcdlo4gvcun8an, 111, 13);
                                uint64_t t192 = r190;
                                gm_l17 = t192;
                            }
gm_lb21:;
                        }
                    }
gm_lb19:;
                    uint64_t t193 = gm_l14;
                    uint64_t t194 = GM_LD(uint64_t, (((uint8_t *)&F.l8) + 8));
                    uint64_t x197 = t194;
                    uint64_t r195 = (uint64_t)(x197 - ((uint64_t)1ULL)); bool o196 = r195 > x197;
                    if (o196) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 113, 16);
                    uint64_t t198 = r195;
                    uint8_t t199 = (t193 < t198);
                    if (t199) {
                        uint64_t t200 = gm_l17;
                        gm_l19 = t200;
                        void * t201 = gm_l3;
                        uint64_t t202 = GM_LD(uint64_t, (((uint8_t *)t201) + 8));
                        gm_l18 = t202;
                        {
                            for (;;) {
                                uint64_t t203 = gm_l19;
                                uint64_t t204 = gm_l18;
                                uint8_t t205 = (t203 < t204);
                                if (!t205) {
                                    goto gm_lb22;
                                }
                                {
                                    {
                                        {
                                            void * t206 = gm_l1;
                                            gm_b0_1 t207 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t206, ((uint8_t)48ULL));
                                            if (gm_unw.kind) {
                                                goto gm_ld31_2;
                                            }
                                            goto gm_lb25;
                                        }
gm_lb26:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcdlo4gvcun8an, 114, 13);
                                    }
gm_lb25:;
                                }
gm_lb24:;
                                uint64_t t208 = gm_l19;
                                uint64_t t209 = (uint64_t)((uint64_t)t208 + (uint64_t)((uint64_t)1ULL));
                                gm_l19 = t209;
                            }
                        }
gm_lb22:;
                    }
                    {
                        for (;;) {
                            uint64_t t210 = gm_l17;
                            uint8_t t211 = (t210 > ((uint64_t)0ULL));
                            if (!t211) {
                                goto gm_lb27;
                            }
                            {
                                uint64_t t212 = gm_l17;
                                uint64_t x215 = t212;
                                uint64_t r213 = (uint64_t)(x215 - ((uint64_t)1ULL)); bool o214 = r213 > x215;
                                if (o214) gm_trap("integer overflow in `-`", gm_srcdlo4gvcun8an, 117, 13);
                                uint64_t t216 = r213;
                                gm_l17 = t216;
                                void * t217 = gm_l1;
                                uint64_t t218 = gm_l17;
                                if ((uintptr_t)t218 >= (uintptr_t)(((uint64_t)64ULL))) gm_trap_index((uintptr_t)t218, ((uint64_t)64ULL), gm_srcdlo4gvcun8an, 118, 22);
                                uint8_t t219 = GM_LD(uint8_t, (((uint8_t *)&F.l16) + (uintptr_t)t218 * 1));
                                gm_b0_1 t220 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t217, t219);
                                if (gm_unw.kind) {
                                    goto gm_ld31_2;
                                }
                            }
gm_lb29:;
                        }
                    }
gm_lb27:;
                }
gm_lb18:;
            }
        }
gm_lb16:;
    }
    {
        void * t222 = (void *)((uint8_t *)&F.l8);
        gm_f_deinit_v2ik7pl(t222);
    }
    {
        void * t224 = gm_l0;
        gm_f_deinit_bmj0um5(t224);
    }
    goto gm_ls225;
gm_ld31_2:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t227 = (void *)((uint8_t *)&F.l8);
        gm_f_deinit_v2ik7pl(t227);
        gm_unw = gm_saved;
    }
gm_ld31_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t229 = gm_l0;
        gm_f_deinit_bmj0um5(t229);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls225:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2) {
    struct gm_fr_write_oagjfvs F;
    void * gm_l1; /* out */
    uint32_t gm_l2; /* base */
    GM_STACK_CHECK(&F, 242u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l5;
    {
        uint32_t t4 = gm_l2;
        uint8_t t5 = (t4 < ((uint32_t)2ULL));
        if (t5) {
            gm_l5 = ((uint8_t)1);
        } else {
            uint32_t t6 = gm_l2;
            uint8_t t7 = (t6 > ((uint32_t)36ULL));
            gm_l5 = t7;
        }
        uint8_t t8 = gm_l5;
        if (t8) {
            gm_b16_8 t9;
            GM_ST(void *, (uint8_t *)&t9, (void *)(gm_s9na1al6msa27));
            GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(26));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t9)), GM_LD(uintptr_t, ((uint8_t *)&t9) + 8), gm_srcdlo4gvcun8an, 60, 32);
        }
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)&F.l0) + 8) + 8));
        uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
        if (t11) {
            void * t12 = gm_l1;
            gm_b0_1 t13 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t12, ((uint8_t)48ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint8_t t14 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        if (t14) {
            void * t15 = gm_l1;
            gm_b0_1 t16 = gm_f_push_t83rg2m((void *)NULL, cx, NULL, t15, ((uint8_t)45ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            uint32_t t17 = gm_l2;
            void * t18 = (void *)(((uint8_t *)&F.l0) + 8);
            gm_t3mf58gv9kf3n t19 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t18));
            gm_tpaa0fuaosc70 t20;
            gm_f_powers_8t4oijk((void *)&t20, t17, GM_CONV(gm_cs6mnftt383dnt, t19));
            F.l3 = t20;
        }
        {
            gm_tbci5ospk5nnn t21;
            gm_f_clone_miu4phj((void *)&t21, (void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)));
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
            F.l4 = t21;
        }
        GM_ST(uint8_t, ((uint8_t *)&F.l4), ((uint8_t)0));
        void * t22 = (void *)((uint8_t *)&F.l4);
        void * t23 = gm_l1;
        uint32_t t24 = gm_l2;
        void * t25 = (void *)((uint8_t *)&F.l3);
        gm_b0_1 t26 = gm_f_write_mag_hv1r537((void *)NULL, cx, NULL, t22, t23, t24, t25, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
    }
    {
        void * t28 = (void *)((uint8_t *)&F.l3);
        gm_f_deinit_powers_hr8r6np(t28);
    }
    goto gm_ls29;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t31 = (void *)((uint8_t *)&F.l3);
        gm_f_deinit_powers_hr8r6np(t31);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls29:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2) {
    struct gm_fr_write_oagjfvs F;
    void * gm_l1; /* out */
    uint32_t gm_l2; /* base */
    GM_STACK_CHECK(&F, 242u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l5;
    {
        uint32_t t4 = gm_l2;
        uint8_t t5 = (t4 < ((uint32_t)2ULL));
        if (t5) {
            gm_l5 = ((uint8_t)1);
        } else {
            uint32_t t6 = gm_l2;
            uint8_t t7 = (t6 > ((uint32_t)36ULL));
            gm_l5 = t7;
        }
        uint8_t t8 = gm_l5;
        if (t8) {
            gm_b16_8 t9;
            GM_ST(void *, (uint8_t *)&t9, (void *)(gm_s9na1al6msa27));
            GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(26));
            gm_trap_bytes(GM_LD(void *, ((uint8_t *)&t9)), GM_LD(uintptr_t, ((uint8_t *)&t9) + 8), gm_srcdlo4gvcun8an, 60, 32);
        }
        uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)&F.l0) + 8) + 8));
        uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
        if (t11) {
            void * t12 = gm_l1;
            gm_b0_1 t13 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t12, ((uint8_t)48ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
        uint8_t t14 = GM_LD(uint8_t, ((uint8_t *)&F.l0));
        if (t14) {
            void * t15 = gm_l1;
            gm_b0_1 t16 = gm_f_push_t83rg2m_sso7d0d((void *)NULL, cx, NULL, t15, ((uint8_t)45ULL));
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            uint32_t t17 = gm_l2;
            void * t18 = (void *)(((uint8_t *)&F.l0) + 8);
            gm_t3mf58gv9kf3n t19 = GM_CONV(gm_t3mf58gv9kf3n, gm_f_allocator_2ivv0j1(t18));
            gm_tpaa0fuaosc70 t20;
            gm_f_powers_8t4oijk((void *)&t20, t17, GM_CONV(gm_cs6mnftt383dnt, t19));
            F.l3 = t20;
        }
        {
            gm_tbci5ospk5nnn t21;
            gm_f_clone_miu4phj_sso7d0d((void *)&t21, (void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)));
            if (gm_unw.kind) {
                goto gm_ld3_1;
            }
            F.l4 = t21;
        }
        GM_ST(uint8_t, ((uint8_t *)&F.l4), ((uint8_t)0));
        void * t22 = (void *)((uint8_t *)&F.l4);
        void * t23 = gm_l1;
        uint32_t t24 = gm_l2;
        void * t25 = (void *)((uint8_t *)&F.l3);
        gm_b0_1 t26 = gm_f_write_mag_hv1r537_sso7d0d((void *)NULL, cx, NULL, t22, t23, t24, t25, ((uint64_t)0ULL));
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
    }
    {
        void * t28 = (void *)((uint8_t *)&F.l3);
        gm_f_deinit_powers_hr8r6np(t28);
    }
    goto gm_ls29;
gm_ld3_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t31 = (void *)((uint8_t *)&F.l3);
        gm_f_deinit_powers_hr8r6np(t31);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls29:;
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
