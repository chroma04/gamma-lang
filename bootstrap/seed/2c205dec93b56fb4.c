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

GM_SAFE_ACCESS gm_cap *gm_safe_check_r(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) {
    uint64_t h = p.cap;
    if (__builtin_expect(h == 0, 0)) gm_safe_trap_null(p.ptr, file, line, col);
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = GM_CAP_AT(idx);
    uint64_t gf = c->gen_flags;
    if (__builtin_expect(((gf ^ (h & GM_CAP_GEN_MASK)) & (GM_CAP_GEN_MASK | GM_CAP_STACK | GM_CAP_TLS)) != 0, 0)) {
        if (((gf ^ h) & GM_CAP_GEN_MASK) != 0) gm_safe_trap_uaf(p, len, false, file, line, col);
        GM_SAFE_SHARE(c, gf, p, len, false, file, line, col);
    }
    uintptr_t off = p.ptr - c->lo;
    size_t sz = c->r_size;
    if (__builtin_expect(off > sz || len > sz - off || (len == 0 && (gf & (GM_CAP_FREED | GM_CAP_FUNC)) != 0), 0) && !GM_SAFE_UNLENT(c, gf, p, len))
        gm_safe_trap_oob(p, c, len, false, file, line, col);
    return c;
}

GM_SAFE_ACCESS gm_cap *gm_safe_check_w(gm_sptr p, size_t len, const char *file, uint32_t line, uint32_t col) {
    uint64_t h = p.cap;
    if (__builtin_expect(h == 0, 0)) gm_safe_trap_null(p.ptr, file, line, col);
    uint32_t idx = (uint32_t)(h & GM_CAP_IDX_MASK);
    gm_cap *c = GM_CAP_AT(idx);
    uint64_t gf = c->gen_flags;
    if (__builtin_expect(((gf ^ (h & GM_CAP_GEN_MASK)) & (GM_CAP_GEN_MASK | GM_CAP_STACK | GM_CAP_TLS)) != 0, 0)) {
        if (((gf ^ h) & GM_CAP_GEN_MASK) != 0) gm_safe_trap_uaf(p, len, true, file, line, col);
        GM_SAFE_SHARE(c, gf, p, len, true, file, line, col);
    }
    uintptr_t off = p.ptr - c->lo;
    size_t sz = c->w_size;
    if (__builtin_expect(off > sz || len > sz - off || (len == 0 && (gf & (GM_CAP_FREED | GM_CAP_FUNC | GM_CAP_READONLY)) != 0), 0) && !GM_SAFE_UNLENT(c, gf, p, len))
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

#define GM_CAP_NO_VIEW (GM_CAP_FOREIGN | GM_CAP_IN_C | GM_CAP_LENT)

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
typedef struct { const void *f0; uint8_t f1[8]; } gm_ch3g3buh6cp_t;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k7p6vulaq45_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k9lrk3munne_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kabmfeaip4o_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_keqkvqk13jo_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kh0l7tmcc0l_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km5ch4e1ot0_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kslsh94l2c8_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kv2p70uk2vo_t;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t p5[4]; void * f5; } gm_t04llc5uen0qo;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; void * f3; } gm_t08gccnt508jo;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; void * f4; } gm_t0m68qtp7uj1u;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint64_t f4; uint32_t f5; uint32_t f6; void * f7; } gm_t1lvkimu9u0hv;
typedef struct { uint32_t f0; uint8_t f1; uint8_t p2[3]; void * f2; } gm_t3hcdie243ee3;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; } gm_t4h1llua034m2;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; uint32_t f2; uint32_t f3; } gm_t51d05oujnurh;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; void * f2; } gm_t5r2drn9pjqkt;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t f3; uint8_t p4[3]; void * f4; } gm_t6cngq8lhim84;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint32_t f0; uint8_t p1[4]; uint64_t f1; } gm_tb31k5l794t7p;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t f5; uint8_t f6; uint8_t p7[2]; uint64_t f7; void * f8; } gm_td7fbab3thbb2;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; uint64_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_tdi0t3ilv4peg;
typedef struct { uint32_t f0; uint32_t f1; uint64_t f2; uint32_t f3; uint32_t f4; uint32_t f5; uint8_t p6[4]; void * f6; } gm_tdqpbd1b4j0lu;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[1]; uint32_t f3; uint32_t f4; uint32_t f5; uint32_t f6; uint8_t p7[4]; void * f7; } gm_te4o1hd8337m3;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t p3[4]; uint64_t f3; uint32_t f4; uint32_t f5; uint32_t f6; uint8_t p7[4]; void * f7; } gm_thbsr19fadfjo;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; } gm_thpdbp3q7rdrc;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; uint8_t p3[1]; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_ti4ei62u4i1d9;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; uint32_t v1; } f1; } gm_tj2m9dbh1ekv6;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_tn3qmqcq7vsk9;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; uint8_t f3; uint8_t p4[3]; uint32_t f4; } gm_tnv4vgg19jsld;
typedef struct { uint32_t f0; uint32_t f1; void * f2; } gm_to8e1ootf3q7f;
typedef struct { uint8_t f0; uint8_t p1[7]; uint64_t f1; } gm_tphtgnn9vgkcv;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
_Static_assert(sizeof(gm_t04llc5uen0qo) == 32 && _Alignof(gm_t04llc5uen0qo) == 8 && offsetof(gm_t04llc5uen0qo, f0) == 0 && offsetof(gm_t04llc5uen0qo, f1) == 4 && offsetof(gm_t04llc5uen0qo, f2) == 8 && offsetof(gm_t04llc5uen0qo, f3) == 12 && offsetof(gm_t04llc5uen0qo, f4) == 16 && offsetof(gm_t04llc5uen0qo, f5) == 24, "layout of `(base: u32, off: u32, size: u32, align: u32, v: u32, n: ^Node)`");
_Static_assert(sizeof(gm_t08gccnt508jo) == 24 && _Alignof(gm_t08gccnt508jo) == 8 && offsetof(gm_t08gccnt508jo, f0) == 0 && offsetof(gm_t08gccnt508jo, f1) == 4 && offsetof(gm_t08gccnt508jo, f2) == 8 && offsetof(gm_t08gccnt508jo, f3) == 16, "layout of `(r: u32, levels: u32, local: u32, n: ^Node)`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; } gm_t0am46iohlpol;
_Static_assert(sizeof(gm_t0m68qtp7uj1u) == 24 && _Alignof(gm_t0m68qtp7uj1u) == 8 && offsetof(gm_t0m68qtp7uj1u, f0) == 0 && offsetof(gm_t0m68qtp7uj1u, f1) == 4 && offsetof(gm_t0m68qtp7uj1u, f2) == 8 && offsetof(gm_t0m68qtp7uj1u, f3) == 12 && offsetof(gm_t0m68qtp7uj1u, f4) == 16, "layout of `(local: u32, off: u32, size: u32, r: u32, n: ^Node)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t1lvkimu9u0hv) == 40 && _Alignof(gm_t1lvkimu9u0hv) == 8 && offsetof(gm_t1lvkimu9u0hv, f0) == 0 && offsetof(gm_t1lvkimu9u0hv, f1) == 4 && offsetof(gm_t1lvkimu9u0hv, f2) == 8 && offsetof(gm_t1lvkimu9u0hv, f3) == 12 && offsetof(gm_t1lvkimu9u0hv, f4) == 16 && offsetof(gm_t1lvkimu9u0hv, f5) == 24 && offsetof(gm_t1lvkimu9u0hv, f6) == 28 && offsetof(gm_t1lvkimu9u0hv, f7) == 32, "layout of `(r: u32, p: u32, len: u32, i: u32, esz: u64, size: u32, align: u32, n: ^Node)`");
typedef struct { gm_tnv4vgg19jsld f0; uint8_t f1; uint8_t pe[3]; } gm_t2eqm3cil0dll;
_Static_assert(sizeof(gm_t3hcdie243ee3) == 16 && _Alignof(gm_t3hcdie243ee3) == 8 && offsetof(gm_t3hcdie243ee3, f0) == 0 && offsetof(gm_t3hcdie243ee3, f1) == 4 && offsetof(gm_t3hcdie243ee3, f2) == 8, "layout of `(at: u32, has_msg: bool, n: ^Node)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_tj2m9dbh1ekv6 f0; uint8_t f1; uint8_t pe[3]; } gm_t46lmulm8gaj3;
_Static_assert(sizeof(gm_t4h1llua034m2) == 16 && _Alignof(gm_t4h1llua034m2) == 8 && offsetof(gm_t4h1llua034m2, f0) == 0 && offsetof(gm_t4h1llua034m2, f1) == 4 && offsetof(gm_t4h1llua034m2, f2) == 8, "layout of `(p: u32, i: u32, esz: u64)`");
typedef struct { gm_ttovhfee8mf28 f0; uint32_t f1; uint32_t f2; } gm_t4t5k7ie8q2ib;
_Static_assert(sizeof(gm_t51d05oujnurh) == 16 && _Alignof(gm_t51d05oujnurh) == 4 && offsetof(gm_t51d05oujnurh, f0) == 0 && offsetof(gm_t51d05oujnurh, f1) == 4 && offsetof(gm_t51d05oujnurh, f2) == 8 && offsetof(gm_t51d05oujnurh, f3) == 12, "layout of `Move`");
_Static_assert(sizeof(gm_t5r2drn9pjqkt) == 24 && _Alignof(gm_t5r2drn9pjqkt) == 8 && offsetof(gm_t5r2drn9pjqkt, f0) == 0 && offsetof(gm_t5r2drn9pjqkt, f1) == 8 && offsetof(gm_t5r2drn9pjqkt, f2) == 16, "layout of `PendingBody`");
_Static_assert(sizeof(gm_t6cngq8lhim84) == 24 && _Alignof(gm_t6cngq8lhim84) == 8 && offsetof(gm_t6cngq8lhim84, f0) == 0 && offsetof(gm_t6cngq8lhim84, f1) == 4 && offsetof(gm_t6cngq8lhim84, f2) == 8 && offsetof(gm_t6cngq8lhim84, f3) == 12 && offsetof(gm_t6cngq8lhim84, f4) == 16, "layout of `(lo: u32, hi: u32, len: u32, inclusive: bool, n: ^Node)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint8_t f2; uint8_t p3[7]; uint64_t f3; gm_b16_8 f4; void * f5; gm_b16_8 f6; uint32_t f7; uint8_t p8[4]; uint64_t f8; uint64_t f9; gm_b16_8 f10; gm_b16_8 f11; gm_b16_8 f12; uint8_t f13; uint8_t pe[7]; } gm_t6dju0a5d2j73;
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; void * f2; } gm_t6f9getr6gcpr;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tn68el8d14vku v0; gm_tn68el8d14vku v1; gm_tf5srh4mp4b3i v2; uint8_t v3; void * v4; uint32_t v5; } f1; } gm_t76123gfet73g;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_t96noogrpespd;
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; gm_b16_8 f2; gm_tj2m9dbh1ekv6 f3; void * f4; } gm_t9ka92sj5labh;
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; } f1; } gm_t9rfq1ocel0om;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t f1; } gm_taari1s0m51a7;
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; uint32_t f3; uint8_t pe[4]; } gm_taohonfcrgrgb;
typedef struct { uint8_t f0; uint8_t f1; uint8_t p2[2]; gm_ttovhfee8mf28 f2; } gm_tb2ddmnht4nfu;
_Static_assert(sizeof(gm_tb31k5l794t7p) == 16 && _Alignof(gm_tb31k5l794t7p) == 8 && offsetof(gm_tb31k5l794t7p, f0) == 0 && offsetof(gm_tb31k5l794t7p, f1) == 8, "layout of `Char`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { gm_b16_8 f0; gm_tj2m9dbh1ekv6 f1; void * f2; } gm_tbeu0qv6bbs2s;
typedef struct { gm_tmn7n0n9raou5 f0; uint8_t f1; uint8_t pe[3]; } gm_tbgiuvo2j5vcs;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; gm_ttovhfee8mf28 f1; gm_ttovhfee8mf28 f2; } gm_td3v5o1fjd2dj;
_Static_assert(sizeof(gm_td7fbab3thbb2) == 40 && _Alignof(gm_td7fbab3thbb2) == 8 && offsetof(gm_td7fbab3thbb2, f0) == 0 && offsetof(gm_td7fbab3thbb2, f1) == 4 && offsetof(gm_td7fbab3thbb2, f2) == 8 && offsetof(gm_td7fbab3thbb2, f3) == 12 && offsetof(gm_td7fbab3thbb2, f4) == 16 && offsetof(gm_td7fbab3thbb2, f5) == 20 && offsetof(gm_td7fbab3thbb2, f6) == 21 && offsetof(gm_td7fbab3thbb2, f7) == 24 && offsetof(gm_td7fbab3thbb2, f8) == 32, "layout of `(at: u32, p: u32, len: u32, lo: u32, hi: u32, has_len: bool, inclusive: bool, esz: u64, n: ^Node)`");
_Static_assert(sizeof(gm_tdi0t3ilv4peg) == 40 && _Alignof(gm_tdi0t3ilv4peg) == 8 && offsetof(gm_tdi0t3ilv4peg, f0) == 0 && offsetof(gm_tdi0t3ilv4peg, f1) == 4 && offsetof(gm_tdi0t3ilv4peg, f2) == 8 && offsetof(gm_tdi0t3ilv4peg, f3) == 16 && offsetof(gm_tdi0t3ilv4peg, f4) == 24 && offsetof(gm_tdi0t3ilv4peg, f5) == 28 && offsetof(gm_tdi0t3ilv4peg, f6) == 32, "layout of `(r: u32, p: u32, i: u32, esz: u64, size: u32, align: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tdqpbd1b4j0lu) == 40 && _Alignof(gm_tdqpbd1b4j0lu) == 8 && offsetof(gm_tdqpbd1b4j0lu, f0) == 0 && offsetof(gm_tdqpbd1b4j0lu, f1) == 4 && offsetof(gm_tdqpbd1b4j0lu, f2) == 8 && offsetof(gm_tdqpbd1b4j0lu, f3) == 16 && offsetof(gm_tdqpbd1b4j0lu, f4) == 20 && offsetof(gm_tdqpbd1b4j0lu, f5) == 24 && offsetof(gm_tdqpbd1b4j0lu, f6) == 32, "layout of `(p: u32, i: u32, esz: u64, size: u32, align: u32, v: u32, n: ^Node)`");
_Static_assert(sizeof(gm_te4o1hd8337m3) == 32 && _Alignof(gm_te4o1hd8337m3) == 8 && offsetof(gm_te4o1hd8337m3, f0) == 0 && offsetof(gm_te4o1hd8337m3, f1) == 1 && offsetof(gm_te4o1hd8337m3, f2) == 2 && offsetof(gm_te4o1hd8337m3, f3) == 4 && offsetof(gm_te4o1hd8337m3, f4) == 8 && offsetof(gm_te4o1hd8337m3, f5) == 12 && offsetof(gm_te4o1hd8337m3, f6) == 16 && offsetof(gm_te4o1hd8337m3, f7) == 24, "layout of `(op: u8, signed: bool, wrap: bool, bits: u32, r: u32, a: u32, b: u32, n: ^Node)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_ttovhfee8mf28 f0; uint8_t f1; uint8_t pe[3]; } gm_tg5lql6itufk7;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tj2m9dbh1ekv6 f2; void * f3; } gm_thaddei6om6bp;
_Static_assert(sizeof(gm_thbsr19fadfjo) == 48 && _Alignof(gm_thbsr19fadfjo) == 8 && offsetof(gm_thbsr19fadfjo, f0) == 0 && offsetof(gm_thbsr19fadfjo, f1) == 4 && offsetof(gm_thbsr19fadfjo, f2) == 8 && offsetof(gm_thbsr19fadfjo, f3) == 16 && offsetof(gm_thbsr19fadfjo, f4) == 24 && offsetof(gm_thbsr19fadfjo, f5) == 28 && offsetof(gm_thbsr19fadfjo, f6) == 32 && offsetof(gm_thbsr19fadfjo, f7) == 40, "layout of `(p: u32, len: u32, i: u32, esz: u64, size: u32, align: u32, v: u32, n: ^Node)`");
typedef struct { gm_ttovhfee8mf28 f0; gm_ttovhfee8mf28 f1; uint8_t f2; uint8_t p3[3]; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_thji9nptko1bl;
_Static_assert(sizeof(gm_thpdbp3q7rdrc) == 16 && _Alignof(gm_thpdbp3q7rdrc) == 4 && offsetof(gm_thpdbp3q7rdrc, f0) == 0 && offsetof(gm_thpdbp3q7rdrc, f1) == 4 && offsetof(gm_thpdbp3q7rdrc, f2) == 8 && offsetof(gm_thpdbp3q7rdrc, f3) == 12, "layout of `(u32, u32, u32, u32)`");
_Static_assert(sizeof(gm_ti4ei62u4i1d9) == 24 && _Alignof(gm_ti4ei62u4i1d9) == 8 && offsetof(gm_ti4ei62u4i1d9, f0) == 0 && offsetof(gm_ti4ei62u4i1d9, f1) == 1 && offsetof(gm_ti4ei62u4i1d9, f2) == 2 && offsetof(gm_ti4ei62u4i1d9, f3) == 4 && offsetof(gm_ti4ei62u4i1d9, f4) == 8 && offsetof(gm_ti4ei62u4i1d9, f5) == 12 && offsetof(gm_ti4ei62u4i1d9, f6) == 16, "layout of `(op: u8, signed: bool, wrap: bool, r: u32, a: u32, b: u32, n: ^Node)`");
typedef struct { gm_ttovhfee8mf28 f0; gm_ttovhfee8mf28 f1; uint32_t f2; uint32_t f3; uint32_t f4; uint8_t p5[4]; void * f5; } gm_tiag95i83438g;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tj2m9dbh1ekv6) == 8 && _Alignof(gm_tj2m9dbh1ekv6) == 4 && offsetof(gm_tj2m9dbh1ekv6, f0) == 0 && offsetof(gm_tj2m9dbh1ekv6, f1) == 4, "layout of `IntSuffix`");
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[12]; unsigned __int128 f1; } gm_tl5jbgvjjt15g;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { gm_tmn7n0n9raou5 f0; gm_t88rcucg1b7uk f1; } gm_tm7p68clol9c3;
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn3qmqcq7vsk9) == 32 && _Alignof(gm_tn3qmqcq7vsk9) == 8 && offsetof(gm_tn3qmqcq7vsk9, f0) == 0 && offsetof(gm_tn3qmqcq7vsk9, f1) == 4 && offsetof(gm_tn3qmqcq7vsk9, f2) == 8 && offsetof(gm_tn3qmqcq7vsk9, f3) == 12 && offsetof(gm_tn3qmqcq7vsk9, f4) == 16 && offsetof(gm_tn3qmqcq7vsk9, f5) == 20 && offsetof(gm_tn3qmqcq7vsk9, f6) == 24, "layout of `(r: u32, levels: u32, local: u32, rel: u32, size: u32, align: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { gm_tmn7n0n9raou5 f0; gm_tmn7n0n9raou5 f1; gm_tmn7n0n9raou5 f2; } gm_tnj2fm376v8gd;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_tnv4vgg19jsld) == 20 && _Alignof(gm_tnv4vgg19jsld) == 4 && offsetof(gm_tnv4vgg19jsld, f0) == 0 && offsetof(gm_tnv4vgg19jsld, f1) == 4 && offsetof(gm_tnv4vgg19jsld, f2) == 8 && offsetof(gm_tnv4vgg19jsld, f3) == 12 && offsetof(gm_tnv4vgg19jsld, f4) == 16, "layout of `LcScope`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_ttovhfee8mf28 f1; uint32_t f2; uint32_t f3; uint8_t p4[4]; void * f4; } gm_to7n9gnqtgp47;
_Static_assert(sizeof(gm_to8e1ootf3q7f) == 16 && _Alignof(gm_to8e1ootf3q7f) == 8 && offsetof(gm_to8e1ootf3q7f, f0) == 0 && offsetof(gm_to8e1ootf3q7f, f1) == 4 && offsetof(gm_to8e1ootf3q7f, f2) == 8, "layout of `(i: u32, len: u32, n: ^Node)`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t p3[7]; void * f3; } gm_tpbd74u9dfumj;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; } gm_tpfol4ocdvoij;
_Static_assert(sizeof(gm_tphtgnn9vgkcv) == 16 && _Alignof(gm_tphtgnn9vgkcv) == 8 && offsetof(gm_tphtgnn9vgkcv, f0) == 0 && offsetof(gm_tphtgnn9vgkcv, f1) == 8, "layout of `(found: bool, at: usize)`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tpicomcddikd3;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; } gm_tplpbqf3duvn3;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(signed: bool, bits: u32)`");
typedef struct { gm_tmn7n0n9raou5 f0; uint8_t f1; uint8_t p2[3]; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tufm7evi61pnh;
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[2]; gm_ttovhfee8mf28 f1; gm_ttovhfee8mf28 f2; uint32_t f3; uint32_t f4; uint32_t f5; void * f6; } gm_t06kd2nmcgb3u;
_Static_assert(sizeof(gm_t0am46iohlpol) == 2 && _Alignof(gm_t0am46iohlpol) == 1 && offsetof(gm_t0am46iohlpol, f0) == 0 && offsetof(gm_t0am46iohlpol, f1) == 1, "layout of `(Command, Command)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
_Static_assert(sizeof(gm_t2eqm3cil0dll) == 24 && _Alignof(gm_t2eqm3cil0dll) == 4 && offsetof(gm_t2eqm3cil0dll, f0) == 0 && offsetof(gm_t2eqm3cil0dll, f1) == 20, "layout of `?LcScope`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t46lmulm8gaj3) == 12 && _Alignof(gm_t46lmulm8gaj3) == 4 && offsetof(gm_t46lmulm8gaj3, f0) == 0 && offsetof(gm_t46lmulm8gaj3, f1) == 8, "layout of `?IntSuffix`");
_Static_assert(sizeof(gm_t4t5k7ie8q2ib) == 16 && _Alignof(gm_t4t5k7ie8q2ib) == 4 && offsetof(gm_t4t5k7ie8q2ib, f0) == 0 && offsetof(gm_t4t5k7ie8q2ib, f1) == 8 && offsetof(gm_t4t5k7ie8q2ib, f2) == 12, "layout of `(from: IntW, r: u32, a: u32)`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[2]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_t5gklsu2t6jdp;
_Static_assert(sizeof(gm_t6dju0a5d2j73) == 168 && _Alignof(gm_t6dju0a5d2j73) == 8 && offsetof(gm_t6dju0a5d2j73, f0) == 0 && offsetof(gm_t6dju0a5d2j73, f1) == 16 && offsetof(gm_t6dju0a5d2j73, f2) == 32 && offsetof(gm_t6dju0a5d2j73, f3) == 40 && offsetof(gm_t6dju0a5d2j73, f4) == 48 && offsetof(gm_t6dju0a5d2j73, f5) == 64 && offsetof(gm_t6dju0a5d2j73, f6) == 72 && offsetof(gm_t6dju0a5d2j73, f7) == 88 && offsetof(gm_t6dju0a5d2j73, f8) == 96 && offsetof(gm_t6dju0a5d2j73, f9) == 104 && offsetof(gm_t6dju0a5d2j73, f10) == 112 && offsetof(gm_t6dju0a5d2j73, f11) == 128 && offsetof(gm_t6dju0a5d2j73, f12) == 144 && offsetof(gm_t6dju0a5d2j73, f13) == 160, "layout of `Code`");
_Static_assert(sizeof(gm_t6f9getr6gcpr) == 24 && _Alignof(gm_t6f9getr6gcpr) == 8 && offsetof(gm_t6f9getr6gcpr, f0) == 0 && offsetof(gm_t6f9getr6gcpr, f1) == 4 && offsetof(gm_t6f9getr6gcpr, f2) == 16, "layout of `Prechecked`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t76123gfet73g) == 24 && _Alignof(gm_t76123gfet73g) == 8 && offsetof(gm_t76123gfet73g, f0) == 0 && offsetof(gm_t76123gfet73g, f1) == 8, "layout of `Flow`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tfbnciphf3261 v1; gm_tl5jbgvjjt15g v2; gm_t88rcucg1b7uk v3; gm_t88rcucg1b7uk v4; } f1; } gm_t7b7esi3n9r90;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_te9hrk0u35rev v0; gm_te9hrk0u35rev v1; uint32_t v2; } f1; } gm_t7pnmbsgd9mnq;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t76123gfet73g v0; uint64_t v1; } f1; } gm_t833u93mr4iob;
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_t96noogrpespd) == 12 && _Alignof(gm_t96noogrpespd) == 4 && offsetof(gm_t96noogrpespd, f0) == 0 && offsetof(gm_t96noogrpespd, f1) == 4 && offsetof(gm_t96noogrpespd, f2) == 8, "layout of `(negated: bool, elem: Ty, container: Ty)`");
typedef struct { gm_td3v5o1fjd2dj f0; uint8_t f1; uint8_t pe[3]; } gm_t99cgm9i6kk0v;
_Static_assert(sizeof(gm_t9ka92sj5labh) == 48 && _Alignof(gm_t9ka92sj5labh) == 8 && offsetof(gm_t9ka92sj5labh, f0) == 0 && offsetof(gm_t9ka92sj5labh, f1) == 8 && offsetof(gm_t9ka92sj5labh, f2) == 16 && offsetof(gm_t9ka92sj5labh, f3) == 32 && offsetof(gm_t9ka92sj5labh, f4) == 40, "layout of `(at: u32, callee: ^Node, args: []Arg, dst: Dest, node: ^Node)`");
_Static_assert(sizeof(gm_t9rfq1ocel0om) == 12 && _Alignof(gm_t9rfq1ocel0om) == 4 && offsetof(gm_t9rfq1ocel0om, f0) == 0 && offsetof(gm_t9rfq1ocel0om, f1) == 4, "layout of `Arg`");
_Static_assert(sizeof(gm_taari1s0m51a7) == 2 && _Alignof(gm_taari1s0m51a7) == 1 && offsetof(gm_taari1s0m51a7, f0) == 0 && offsetof(gm_taari1s0m51a7, f1) == 1, "layout of `?UnOp`");
_Static_assert(sizeof(gm_taohonfcrgrgb) == 32 && _Alignof(gm_taohonfcrgrgb) == 8 && offsetof(gm_taohonfcrgrgb, f0) == 0 && offsetof(gm_taohonfcrgrgb, f1) == 16 && offsetof(gm_taohonfcrgrgb, f2) == 20 && offsetof(gm_taohonfcrgrgb, f3) == 24, "layout of `(decls: []const u32, at: u32, size: u32, label: u32)`");
typedef struct { gm_t15hmfia7l7vj f0; gm_t15hmfia7l7vj f1; } gm_tb272fuhtlf5u;
_Static_assert(sizeof(gm_tb2ddmnht4nfu) == 12 && _Alignof(gm_tb2ddmnht4nfu) == 4 && offsetof(gm_tb2ddmnht4nfu, f0) == 0 && offsetof(gm_tb2ddmnht4nfu, f1) == 1 && offsetof(gm_tb2ddmnht4nfu, f2) == 4, "layout of `(op: u8, wrap: bool, t: IntW)`");
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
_Static_assert(sizeof(gm_tbeu0qv6bbs2s) == 32 && _Alignof(gm_tbeu0qv6bbs2s) == 8 && offsetof(gm_tbeu0qv6bbs2s, f0) == 0 && offsetof(gm_tbeu0qv6bbs2s, f1) == 16 && offsetof(gm_tbeu0qv6bbs2s, f2) == 24, "layout of `(args: []Arg, dst: Dest, node: ^Node)`");
_Static_assert(sizeof(gm_tbgiuvo2j5vcs) == 12 && _Alignof(gm_tbgiuvo2j5vcs) == 4 && offsetof(gm_tbgiuvo2j5vcs, f0) == 0 && offsetof(gm_tbgiuvo2j5vcs, f1) == 8, "layout of `?Coercion`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
_Static_assert(sizeof(gm_td3v5o1fjd2dj) == 20 && _Alignof(gm_td3v5o1fjd2dj) == 4 && offsetof(gm_td3v5o1fjd2dj, f0) == 0 && offsetof(gm_td3v5o1fjd2dj, f1) == 4 && offsetof(gm_td3v5o1fjd2dj, f2) == 12, "layout of `(same: bool, from: IntW, to: IntW)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
typedef struct { gm_t15hmfia7l7vj f0; gm_t15hmfia7l7vj f1; gm_t15hmfia7l7vj f2; gm_t15hmfia7l7vj f3; gm_t15hmfia7l7vj f4; } gm_tdgmc36nbsser;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_t15hmfia7l7vj f0; gm_t15hmfia7l7vj f1; gm_t15hmfia7l7vj f2; gm_t15hmfia7l7vj f3; } gm_tevprjd259evk;
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t p2[4]; gm_b16_8 f2; } gm_tf4r0415i49d1;
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t f1; uint8_t p2[1]; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tfd1kqjeh4les;
_Static_assert(sizeof(gm_tg5lql6itufk7) == 12 && _Alignof(gm_tg5lql6itufk7) == 4 && offsetof(gm_tg5lql6itufk7, f0) == 0 && offsetof(gm_tg5lql6itufk7, f1) == 8, "layout of `?(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thaddei6om6bp) == 40 && _Alignof(gm_thaddei6om6bp) == 8 && offsetof(gm_thaddei6om6bp, f0) == 0 && offsetof(gm_thaddei6om6bp, f1) == 8 && offsetof(gm_thaddei6om6bp, f2) == 24 && offsetof(gm_thaddei6om6bp, f3) == 32, "layout of `(f: u32, args: []Arg, dst: Dest, node: ^Node)`");
_Static_assert(sizeof(gm_thji9nptko1bl) == 40 && _Alignof(gm_thji9nptko1bl) == 8 && offsetof(gm_thji9nptko1bl, f0) == 0 && offsetof(gm_thji9nptko1bl, f1) == 8 && offsetof(gm_thji9nptko1bl, f2) == 16 && offsetof(gm_thji9nptko1bl, f3) == 20 && offsetof(gm_thji9nptko1bl, f4) == 24 && offsetof(gm_thji9nptko1bl, f5) == 28 && offsetof(gm_thji9nptko1bl, f6) == 32, "layout of `(t: IntW, shift: IntW, wrap: bool, r: u32, a: u32, b: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tiag95i83438g) == 40 && _Alignof(gm_tiag95i83438g) == 8 && offsetof(gm_tiag95i83438g, f0) == 0 && offsetof(gm_tiag95i83438g, f1) == 8 && offsetof(gm_tiag95i83438g, f2) == 16 && offsetof(gm_tiag95i83438g, f3) == 20 && offsetof(gm_tiag95i83438g, f4) == 24 && offsetof(gm_tiag95i83438g, f5) == 32, "layout of `(t: IntW, shift: IntW, r: u32, a: u32, b: u32, n: ^Node)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_t15hmfia7l7vj f0; gm_ttovhfee8mf28 f1; gm_ttovhfee8mf28 f2; uint32_t f3; uint32_t f4; } gm_tknqtkodnrrqf;
_Static_assert(sizeof(gm_tl5jbgvjjt15g) == 32 && _Alignof(gm_tl5jbgvjjt15g) == 16 && offsetof(gm_tl5jbgvjjt15g, f0) == 0 && offsetof(gm_tl5jbgvjjt15g, f1) == 16, "layout of `(ty: Ty, bits: u128)`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
typedef struct { gm_t9rfq1ocel0om f0; uint8_t f1; uint8_t pe[3]; } gm_tljrakdfgqaqk;
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tm7p68clol9c3) == 12 && _Alignof(gm_tm7p68clol9c3) == 4 && offsetof(gm_tm7p68clol9c3, f0) == 0 && offsetof(gm_tm7p68clol9c3, f1) == 8, "layout of `Step`");
_Static_assert(sizeof(gm_tnj2fm376v8gd) == 24 && _Alignof(gm_tnj2fm376v8gd) == 4 && offsetof(gm_tnj2fm376v8gd, f0) == 0 && offsetof(gm_tnj2fm376v8gd, f1) == 8 && offsetof(gm_tnj2fm376v8gd, f2) == 16, "layout of `(Coercion, Coercion, Coercion)`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[2]; gm_tmn7n0n9raou5 f1; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tnkql1rjn1vbj;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_to7n9gnqtgp47) == 32 && _Alignof(gm_to7n9gnqtgp47) == 8 && offsetof(gm_to7n9gnqtgp47, f0) == 0 && offsetof(gm_to7n9gnqtgp47, f1) == 4 && offsetof(gm_to7n9gnqtgp47, f2) == 12 && offsetof(gm_to7n9gnqtgp47, f3) == 16 && offsetof(gm_to7n9gnqtgp47, f4) == 24, "layout of `(op: UnOp, t: IntW, r: u32, a: u32, n: ^Node)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
_Static_assert(sizeof(gm_tpbd74u9dfumj) == 24 && _Alignof(gm_tpbd74u9dfumj) == 8 && offsetof(gm_tpbd74u9dfumj, f0) == 0 && offsetof(gm_tpbd74u9dfumj, f1) == 4 && offsetof(gm_tpbd74u9dfumj, f2) == 8 && offsetof(gm_tpbd74u9dfumj, f3) == 16, "layout of `(at: u32, ty: Ty, is_result: bool, n: ^Node)`");
typedef struct { gm_t15hmfia7l7vj f0; gm_t15hmfia7l7vj f1; gm_t15hmfia7l7vj f2; } gm_tpcq2l820ldrv;
_Static_assert(sizeof(gm_tpfol4ocdvoij) == 32 && _Alignof(gm_tpfol4ocdvoij) == 8 && offsetof(gm_tpfol4ocdvoij, f0) == 0 && offsetof(gm_tpfol4ocdvoij, f1) == 16 && offsetof(gm_tpfol4ocdvoij, f2) == 28, "layout of `(name: string, span: Span, ty: Ty)`");
_Static_assert(sizeof(gm_tpicomcddikd3) == 8 && _Alignof(gm_tpicomcddikd3) == 4 && offsetof(gm_tpicomcddikd3, f0) == 0 && offsetof(gm_tpicomcddikd3, f1) == 4, "layout of `(op: UnOp, t: Ty)`");
_Static_assert(sizeof(gm_tplpbqf3duvn3) == 8 && _Alignof(gm_tplpbqf3duvn3) == 4 && offsetof(gm_tplpbqf3duvn3, f0) == 0 && offsetof(gm_tplpbqf3duvn3, f1) == 4, "layout of `WithSlot`");
typedef struct { gm_tiilmfd16v3fc f0; uint8_t f1; uint8_t pe[7]; } gm_tqu3m2l3n8mnc;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tb2ddmnht4nfu v0; gm_ttovhfee8mf28 v1; gm_tmn7n0n9raou5 v2; uint8_t v3; } f1; } gm_ts9v2d95l5o0u;
typedef struct { gm_t15hmfia7l7vj f0; gm_ttovhfee8mf28 f1; uint32_t f2; uint32_t f3; uint32_t f4; } gm_tsgq22mtkrem9;
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_tcc1rq4n1avb2 v1; uint64_t v2; gm_tpfol4ocdvoij v3; uint32_t v4; } f1; } gm_tu78tssgij60g;
_Static_assert(sizeof(gm_tufm7evi61pnh) == 24 && _Alignof(gm_tufm7evi61pnh) == 4 && offsetof(gm_tufm7evi61pnh, f0) == 0 && offsetof(gm_tufm7evi61pnh, f1) == 8 && offsetof(gm_tufm7evi61pnh, f2) == 12 && offsetof(gm_tufm7evi61pnh, f3) == 16 && offsetof(gm_tufm7evi61pnh, f4) == 20, "layout of `(how: WordCmp, negated: bool, r: u32, a: u32, b: u32)`");
typedef struct { gm_ts9v2d95l5o0u f0; uint8_t f1; uint8_t pe[3]; } gm_t0257tk6e3t7h;
_Static_assert(sizeof(gm_t06kd2nmcgb3u) == 40 && _Alignof(gm_t06kd2nmcgb3u) == 8 && offsetof(gm_t06kd2nmcgb3u, f0) == 0 && offsetof(gm_t06kd2nmcgb3u, f1) == 4 && offsetof(gm_t06kd2nmcgb3u, f2) == 12 && offsetof(gm_t06kd2nmcgb3u, f3) == 20 && offsetof(gm_t06kd2nmcgb3u, f4) == 24 && offsetof(gm_t06kd2nmcgb3u, f5) == 28 && offsetof(gm_t06kd2nmcgb3u, f6) == 32, "layout of `(op: BinOp, t: IntW, shift: IntW, r: u32, a: u32, b: u32, n: ^Node)`");
typedef struct { gm_t7b7esi3n9r90 a[3]; } gm_t2shmkc4heak4;
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { gm_t7b7esi3n9r90 f0; uint64_t f1; uint8_t pe[8]; } gm_t592joge1j4uv;
_Static_assert(sizeof(gm_t5gklsu2t6jdp) == 12 && _Alignof(gm_t5gklsu2t6jdp) == 4 && offsetof(gm_t5gklsu2t6jdp, f0) == 0 && offsetof(gm_t5gklsu2t6jdp, f1) == 4 && offsetof(gm_t5gklsu2t6jdp, f2) == 8, "layout of `(op: BinOp, lt: Ty, rt: Ty)`");
_Static_assert(sizeof(gm_t7b7esi3n9r90) == 48 && _Alignof(gm_t7b7esi3n9r90) == 16 && offsetof(gm_t7b7esi3n9r90, f0) == 0 && offsetof(gm_t7b7esi3n9r90, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_t7pnmbsgd9mnq) == 16 && _Alignof(gm_t7pnmbsgd9mnq) == 4 && offsetof(gm_t7pnmbsgd9mnq, f0) == 0 && offsetof(gm_t7pnmbsgd9mnq, f1) == 4, "layout of `Exit`");
_Static_assert(sizeof(gm_t833u93mr4iob) == 32 && _Alignof(gm_t833u93mr4iob) == 8 && offsetof(gm_t833u93mr4iob, f0) == 0 && offsetof(gm_t833u93mr4iob, f1) == 8, "layout of `Flow!u64`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t99cgm9i6kk0v) == 24 && _Alignof(gm_t99cgm9i6kk0v) == 4 && offsetof(gm_t99cgm9i6kk0v, f0) == 0 && offsetof(gm_t99cgm9i6kk0v, f1) == 20, "layout of `?(same: bool, from: IntW, to: IntW)`");
typedef struct { gm_t7b7esi3n9r90 a[2]; } gm_t9ht437qjakp3;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t419mo45g7j0a v0; gm_t7b7esi3n9r90 v1; } f1; } gm_t9i04n6j2d1gi;
_Static_assert(sizeof(gm_tb272fuhtlf5u) == 24 && _Alignof(gm_tb272fuhtlf5u) == 4 && offsetof(gm_tb272fuhtlf5u, f0) == 0 && offsetof(gm_tb272fuhtlf5u, f1) == 12, "layout of `(Builtin, Builtin)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; gm_t419mo45g7j0a v1; } f1; } gm_tcgnlqgmuvh2q;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdgmc36nbsser) == 60 && _Alignof(gm_tdgmc36nbsser) == 4 && offsetof(gm_tdgmc36nbsser, f0) == 0 && offsetof(gm_tdgmc36nbsser, f1) == 12 && offsetof(gm_tdgmc36nbsser, f2) == 24 && offsetof(gm_tdgmc36nbsser, f3) == 36 && offsetof(gm_tdgmc36nbsser, f4) == 48, "layout of `(Builtin, Builtin, Builtin, Builtin, Builtin)`");
_Static_assert(sizeof(gm_tevprjd259evk) == 48 && _Alignof(gm_tevprjd259evk) == 4 && offsetof(gm_tevprjd259evk, f0) == 0 && offsetof(gm_tevprjd259evk, f1) == 12 && offsetof(gm_tevprjd259evk, f2) == 24 && offsetof(gm_tevprjd259evk, f3) == 36, "layout of `(Builtin, Builtin, Builtin, Builtin)`");
typedef struct { uint32_t f0; uint8_t p1[12]; gm_t7b7esi3n9r90 f1; } gm_tf4lk4crue8vt;
_Static_assert(sizeof(gm_tf4r0415i49d1) == 48 && _Alignof(gm_tf4r0415i49d1) == 8 && offsetof(gm_tf4r0415i49d1, f0) == 0 && offsetof(gm_tf4r0415i49d1, f1) == 24 && offsetof(gm_tf4r0415i49d1, f2) == 32, "layout of `(effect_: EffectRef, op: u32, args: []^Node)`");
typedef struct { gm_t7b7esi3n9r90 f0; uint8_t f1; uint8_t pe[15]; } gm_tf8kfhcnval78;
_Static_assert(sizeof(gm_tfd1kqjeh4les) == 16 && _Alignof(gm_tfd1kqjeh4les) == 4 && offsetof(gm_tfd1kqjeh4les, f0) == 0 && offsetof(gm_tfd1kqjeh4les, f1) == 2 && offsetof(gm_tfd1kqjeh4les, f2) == 4 && offsetof(gm_tfd1kqjeh4les, f3) == 8 && offsetof(gm_tfd1kqjeh4les, f4) == 12, "layout of `(op: BinOp, wide: bool, r: u32, a: u32, b: u32)`");
typedef struct { uint64_t f0; uint8_t p1[8]; gm_t7b7esi3n9r90 f1; } gm_thivo2lj047sa;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tb31k5l794t7p v0; gm_thpdbp3q7rdrc v1; gm_t0m68qtp7uj1u v2; gm_tl874t2atnlh3 v3; gm_tl874t2atnlh3 v4; gm_tn3qmqcq7vsk9 v5; gm_thpdbp3q7rdrc v6; gm_thpdbp3q7rdrc v7; gm_t51d05oujnurh v8; gm_tiag95i83438g v9; gm_thji9nptko1bl v10; gm_tn3qmqcq7vsk9 v11; gm_t04llc5uen0qo v12; gm_t04llc5uen0qo v13; gm_t1lvkimu9u0hv v14; gm_thbsr19fadfjo v15; gm_tdi0t3ilv4peg v16; gm_tdqpbd1b4j0lu v17; gm_t4h1llua034m2 v18; gm_tb31k5l794t7p v19; gm_t06kd2nmcgb3u v20; gm_ti4ei62u4i1d9 v21; gm_te4o1hd8337m3 v22; gm_to8e1ootf3q7f v23; gm_tnkql1rjn1vbj v24; gm_tufm7evi61pnh v25; gm_tnkql1rjn1vbj v26; gm_tufm7evi61pnh v27; gm_tcc1rq4n1avb2 v28; gm_to7n9gnqtgp47 v29; gm_tknqtkodnrrqf v30; gm_t4t5k7ie8q2ib v31; gm_tsgq22mtkrem9 v32; gm_tfd1kqjeh4les v33; uint32_t v34; gm_tcc1rq4n1avb2 v35; gm_tcc1rq4n1avb2 v36; gm_t04llc5uen0qo v37; gm_t04llc5uen0qo v38; gm_t5r2drn9pjqkt v39; void * v40; void * v41; void * v42; void * v43; gm_tgtub0v94d5u5 v44; gm_thpdbp3q7rdrc v45; gm_thpdbp3q7rdrc v46; gm_tn3qmqcq7vsk9 v47; gm_tn3qmqcq7vsk9 v48; gm_t08gccnt508jo v49; gm_t6cngq8lhim84 v50; gm_t5r2drn9pjqkt v51; gm_t6f9getr6gcpr v52; gm_tpbd74u9dfumj v53; gm_tbeu0qv6bbs2s v54; gm_ttggq7ng4kp3p v55; gm_thaddei6om6bp v56; gm_t9ka92sj5labh v57; gm_t3hcdie243ee3 v58; gm_tbeu0qv6bbs2s v59; gm_tl874t2atnlh3 v60; gm_tl874t2atnlh3 v61; gm_tl874t2atnlh3 v62; gm_tiilmfd16v3fc v63; gm_tcc1rq4n1avb2 v64; gm_td7fbab3thbb2 v65; gm_to8e1ootf3q7f v66; gm_tcc1rq4n1avb2 v67; uint32_t v68; uint32_t v69; void * v70; uint32_t v71; gm_tcc1rq4n1avb2 v72; uint32_t v73; uint32_t v74; uint32_t v75; gm_tl874t2atnlh3 v76; gm_taohonfcrgrgb v77; gm_tcc1rq4n1avb2 v78; } f1; } gm_ti9ju7p1cvp3v;
_Static_assert(sizeof(gm_tknqtkodnrrqf) == 36 && _Alignof(gm_tknqtkodnrrqf) == 4 && offsetof(gm_tknqtkodnrrqf, f0) == 0 && offsetof(gm_tknqtkodnrrqf, f1) == 12 && offsetof(gm_tknqtkodnrrqf, f2) == 20 && offsetof(gm_tknqtkodnrrqf, f3) == 28 && offsetof(gm_tknqtkodnrrqf, f4) == 32, "layout of `(op: Builtin, from: IntW, to: IntW, r: u32, a: u32)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
typedef struct { gm_tu78tssgij60g f0; gm_b16_8 f1; } gm_tlg23kb3oj23s;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tljrakdfgqaqk) == 16 && _Alignof(gm_tljrakdfgqaqk) == 4 && offsetof(gm_tljrakdfgqaqk, f0) == 0 && offsetof(gm_tljrakdfgqaqk, f1) == 12, "layout of `?Arg`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_t7b7esi3n9r90 v1; gm_t419mo45g7j0a v2; } f1; } gm_tllthq21h2f0k;
typedef struct { gm_t7pnmbsgd9mnq f0; gm_tljrakdfgqaqk f1; gm_t88rcucg1b7uk f2; gm_tl874t2atnlh3 f3; } gm_tmkrta74bdadr;
typedef struct { gm_b16_8 f0; gm_t7b7esi3n9r90 f1; } gm_tmvmieab1acso;
_Static_assert(sizeof(gm_tnkql1rjn1vbj) == 24 && _Alignof(gm_tnkql1rjn1vbj) == 4 && offsetof(gm_tnkql1rjn1vbj, f0) == 0 && offsetof(gm_tnkql1rjn1vbj, f1) == 4 && offsetof(gm_tnkql1rjn1vbj, f2) == 12 && offsetof(gm_tnkql1rjn1vbj, f3) == 16 && offsetof(gm_tnkql1rjn1vbj, f4) == 20, "layout of `(op: BinOp, how: WordCmp, r: u32, a: u32, b: u32)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tljc3t68rn7vt v0; gm_tf4r0415i49d1 v1; gm_b16_8 v2; gm_b16_8 v3; } f1; } gm_tonfvq9tuagj7;
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tpcq2l820ldrv) == 36 && _Alignof(gm_tpcq2l820ldrv) == 4 && offsetof(gm_tpcq2l820ldrv, f0) == 0 && offsetof(gm_tpcq2l820ldrv, f1) == 12 && offsetof(gm_tpcq2l820ldrv, f2) == 24, "layout of `(Builtin, Builtin, Builtin)`");
_Static_assert(sizeof(gm_tqu3m2l3n8mnc) == 32 && _Alignof(gm_tqu3m2l3n8mnc) == 8 && offsetof(gm_tqu3m2l3n8mnc, f0) == 0 && offsetof(gm_tqu3m2l3n8mnc, f1) == 24, "layout of `?FnInstance`");
typedef struct { gm_t7b7esi3n9r90 a[1]; } gm_ts1so7r5q9o16;
_Static_assert(sizeof(gm_ts9v2d95l5o0u) == 16 && _Alignof(gm_ts9v2d95l5o0u) == 4 && offsetof(gm_ts9v2d95l5o0u, f0) == 0 && offsetof(gm_ts9v2d95l5o0u, f1) == 4, "layout of `LirBin`");
_Static_assert(sizeof(gm_tsgq22mtkrem9) == 32 && _Alignof(gm_tsgq22mtkrem9) == 4 && offsetof(gm_tsgq22mtkrem9, f0) == 0 && offsetof(gm_tsgq22mtkrem9, f1) == 12 && offsetof(gm_tsgq22mtkrem9, f2) == 20 && offsetof(gm_tsgq22mtkrem9, f3) == 24 && offsetof(gm_tsgq22mtkrem9, f4) == 28, "layout of `(op: Builtin, t: IntW, r: u32, a: u32, b: u32)`");
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; } gm_tthvfhsvm2g0s;
_Static_assert(sizeof(gm_tu78tssgij60g) == 40 && _Alignof(gm_tu78tssgij60g) == 8 && offsetof(gm_tu78tssgij60g, f0) == 0 && offsetof(gm_tu78tssgij60g, f1) == 8, "layout of `Base`");
_Static_assert(sizeof(gm_t0257tk6e3t7h) == 20 && _Alignof(gm_t0257tk6e3t7h) == 4 && offsetof(gm_t0257tk6e3t7h, f0) == 0 && offsetof(gm_t0257tk6e3t7h, f1) == 16, "layout of `?LirBin`");
_Static_assert(sizeof(gm_t2shmkc4heak4) == 144 && _Alignof(gm_t2shmkc4heak4) == 16 && offsetof(gm_t2shmkc4heak4, a) == 0, "layout of `[3]Value`");
_Static_assert(sizeof(gm_t592joge1j4uv) == 64 && _Alignof(gm_t592joge1j4uv) == 16 && offsetof(gm_t592joge1j4uv, f0) == 0 && offsetof(gm_t592joge1j4uv, f1) == 48, "layout of `(index: Value, size: u64)`");
typedef struct { gm_t7b7esi3n9r90 f0; gm_tlg23kb3oj23s f1; uint8_t f2; uint8_t pe[7]; } gm_t6j9ipvj0d6k5;
typedef struct { gm_tonfvq9tuagj7 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; uint64_t f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t899u3lua3tvr;
_Static_assert(sizeof(gm_t9ht437qjakp3) == 96 && _Alignof(gm_t9ht437qjakp3) == 16 && offsetof(gm_t9ht437qjakp3, a) == 0, "layout of `[2]Value`");
_Static_assert(sizeof(gm_t9i04n6j2d1gi) == 64 && _Alignof(gm_t9i04n6j2d1gi) == 16 && offsetof(gm_t9i04n6j2d1gi, f0) == 0 && offsetof(gm_t9i04n6j2d1gi, f1) == 16, "layout of `Sink`");
_Static_assert(sizeof(gm_tcgnlqgmuvh2q) == 40 && _Alignof(gm_tcgnlqgmuvh2q) == 8 && offsetof(gm_tcgnlqgmuvh2q, f0) == 0 && offsetof(gm_tcgnlqgmuvh2q, f1) == 8, "layout of `GenSink`");
_Static_assert(sizeof(gm_tf4lk4crue8vt) == 64 && _Alignof(gm_tf4lk4crue8vt) == 16 && offsetof(gm_tf4lk4crue8vt, f0) == 0 && offsetof(gm_tf4lk4crue8vt, f1) == 16, "layout of `(dst: u32, v: Value)`");
_Static_assert(sizeof(gm_tf8kfhcnval78) == 64 && _Alignof(gm_tf8kfhcnval78) == 16 && offsetof(gm_tf8kfhcnval78, f0) == 0 && offsetof(gm_tf8kfhcnval78, f1) == 48, "layout of `?Value`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tb31k5l794t7p v0; gm_t592joge1j4uv v1; gm_t592joge1j4uv v2; gm_tlcm4lvu3g1a8 v3; } f1; } gm_tfqmtuprvunod;
typedef struct { gm_tcgnlqgmuvh2q f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; uint8_t f4; uint8_t pe[7]; } gm_th85ofcroahr1;
_Static_assert(sizeof(gm_thivo2lj047sa) == 64 && _Alignof(gm_thivo2lj047sa) == 16 && offsetof(gm_thivo2lj047sa, f0) == 0 && offsetof(gm_thivo2lj047sa, f1) == 16, "layout of `(usize, Value)`");
typedef struct { gm_t7b7esi3n9r90 f0; gm_t7b7esi3n9r90 f1; gm_tf8kfhcnval78 f2; uint8_t f3; uint8_t pe[15]; } gm_thvv7nb91atip;
_Static_assert(sizeof(gm_ti9ju7p1cvp3v) == 56 && _Alignof(gm_ti9ju7p1cvp3v) == 8 && offsetof(gm_ti9ju7p1cvp3v, f0) == 0 && offsetof(gm_ti9ju7p1cvp3v, f1) == 8, "layout of `Ins`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { uint32_t v0; gm_tf4lk4crue8vt v1; gm_tmvmieab1acso v2; } f1; } gm_tkgci6o4gktbf;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tlg23kb3oj23s) == 56 && _Alignof(gm_tlg23kb3oj23s) == 8 && offsetof(gm_tlg23kb3oj23s, f0) == 0 && offsetof(gm_tlg23kb3oj23s, f1) == 40, "layout of `Place`");
_Static_assert(sizeof(gm_tllthq21h2f0k) == 64 && _Alignof(gm_tllthq21h2f0k) == 16 && offsetof(gm_tllthq21h2f0k, f0) == 0 && offsetof(gm_tllthq21h2f0k, f1) == 16, "layout of `Callee`");
_Static_assert(sizeof(gm_tmkrta74bdadr) == 48 && _Alignof(gm_tmkrta74bdadr) == 4 && offsetof(gm_tmkrta74bdadr, f0) == 0 && offsetof(gm_tmkrta74bdadr, f1) == 16 && offsetof(gm_tmkrta74bdadr, f2) == 32 && offsetof(gm_tmkrta74bdadr, f3) == 36, "layout of `ExitIns`");
_Static_assert(sizeof(gm_tmvmieab1acso) == 64 && _Alignof(gm_tmvmieab1acso) == 16 && offsetof(gm_tmvmieab1acso, f0) == 0 && offsetof(gm_tmvmieab1acso, f1) == 16, "layout of `(decls: []u32, v: Value)`");
_Static_assert(sizeof(gm_tonfvq9tuagj7) == 56 && _Alignof(gm_tonfvq9tuagj7) == 8 && offsetof(gm_tonfvq9tuagj7, f0) == 0 && offsetof(gm_tonfvq9tuagj7, f1) == 8, "layout of `Op`");
_Static_assert(sizeof(gm_ts1so7r5q9o16) == 48 && _Alignof(gm_ts1so7r5q9o16) == 16 && offsetof(gm_ts1so7r5q9o16, a) == 0, "layout of `[1]Value`");
_Static_assert(sizeof(gm_tthvfhsvm2g0s) == 96 && _Alignof(gm_tthvfhsvm2g0s) == 16 && offsetof(gm_tthvfhsvm2g0s, f0) == 0 && offsetof(gm_tthvfhsvm2g0s, f1) == 48, "layout of `(index: Value, len: Value)`");
_Static_assert(sizeof(gm_t6j9ipvj0d6k5) == 112 && _Alignof(gm_t6j9ipvj0d6k5) == 16 && offsetof(gm_t6j9ipvj0d6k5, f0) == 0 && offsetof(gm_t6j9ipvj0d6k5, f1) == 48 && offsetof(gm_t6j9ipvj0d6k5, f2) == 104, "layout of `(present: Value, place: Place, result: bool)`");
_Static_assert(sizeof(gm_t899u3lua3tvr) == 88 && _Alignof(gm_t899u3lua3tvr) == 8 && offsetof(gm_t899u3lua3tvr, f0) == 0 && offsetof(gm_t899u3lua3tvr, f1) == 56 && offsetof(gm_t899u3lua3tvr, f2) == 64 && offsetof(gm_t899u3lua3tvr, f3) == 72, "layout of `Node`");
_Static_assert(sizeof(gm_tfqmtuprvunod) == 80 && _Alignof(gm_tfqmtuprvunod) == 16 && offsetof(gm_tfqmtuprvunod, f0) == 0 && offsetof(gm_tfqmtuprvunod, f1) == 16, "layout of `Proj`");
_Static_assert(sizeof(gm_th85ofcroahr1) == 96 && _Alignof(gm_th85ofcroahr1) == 8 && offsetof(gm_th85ofcroahr1, f0) == 0 && offsetof(gm_th85ofcroahr1, f1) == 40 && offsetof(gm_th85ofcroahr1, f2) == 56 && offsetof(gm_th85ofcroahr1, f3) == 72 && offsetof(gm_th85ofcroahr1, f4) == 88, "layout of `(sink: GenSink, pieces: []const string, specs: []const FmtSpec, tys: []Ty, table: bool)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5gklsu2t6jdp v0; gm_tpicomcddikd3 v1; gm_tbngattl1fo51 v2; gm_t96noogrpespd v3; gm_tm7p68clol9c3 v4; gm_b16_8 v5; gm_tplpbqf3duvn3 v6; gm_tplpbqf3duvn3 v7; uint64_t v8; uint8_t v9; gm_th2lqbo77pvsc v10; gm_t9qkh0rsooc8d v11; uint32_t v12; gm_tphtgnn9vgkcv v13; gm_tqs5p4n2tq19v v14; gm_tplpbqf3duvn3 v15; gm_b16_8 v16; gm_b16_8 v17; gm_th85ofcroahr1 v18; uint32_t v19; gm_t88rcucg1b7uk v20; } f1; } gm_thhc5dhmsi8pk;
_Static_assert(sizeof(gm_thvv7nb91atip) == 176 && _Alignof(gm_thvv7nb91atip) == 16 && offsetof(gm_thvv7nb91atip, f0) == 0 && offsetof(gm_thvv7nb91atip, f1) == 48 && offsetof(gm_thvv7nb91atip, f2) == 96 && offsetof(gm_thvv7nb91atip, f3) == 160, "layout of `(lo: Value, hi: Value, len: ?Value, inclusive: bool)`");
_Static_assert(sizeof(gm_tkgci6o4gktbf) == 80 && _Alignof(gm_tkgci6o4gktbf) == 16 && offsetof(gm_tkgci6o4gktbf, f0) == 0 && offsetof(gm_tkgci6o4gktbf, f1) == 16, "layout of `Handler`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_tthvfhsvm2g0s v0; gm_thvv7nb91atip v1; gm_t6j9ipvj0d6k5 v2; } f1; } gm_tkj0hg83g38nr;
_Static_assert(sizeof(gm_thhc5dhmsi8pk) == 104 && _Alignof(gm_thhc5dhmsi8pk) == 8 && offsetof(gm_thhc5dhmsi8pk, f0) == 0 && offsetof(gm_thhc5dhmsi8pk, f1) == 8, "layout of `GenOp`");
typedef struct { gm_thhc5dhmsi8pk f0; gm_b16_8 f1; gm_tj2m9dbh1ekv6 f2; gm_t88rcucg1b7uk f3; gm_tl874t2atnlh3 f4; } gm_ti7365ovsfuf6;
_Static_assert(sizeof(gm_tkj0hg83g38nr) == 192 && _Alignof(gm_tkj0hg83g38nr) == 16 && offsetof(gm_tkj0hg83g38nr, f0) == 0 && offsetof(gm_tkj0hg83g38nr, f1) == 16, "layout of `Check`");
_Static_assert(sizeof(gm_ti7365ovsfuf6) == 144 && _Alignof(gm_ti7365ovsfuf6) == 8 && offsetof(gm_ti7365ovsfuf6, f0) == 0 && offsetof(gm_ti7365ovsfuf6, f1) == 104 && offsetof(gm_ti7365ovsfuf6, f2) == 120 && offsetof(gm_ti7365ovsfuf6, f3) == 128 && offsetof(gm_ti7365ovsfuf6, f4) == 132, "layout of `GenIns`");
struct gm_fr_arg_at_q821du9 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_bool_ty_pn2p277 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_73gbl6u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8nfeia6 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dg6bggq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dheabhi {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dt40a1a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fa4sjvq_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_j41rrvu {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_m2f8gtr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_n5v5lop {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_pcpf10s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_q3rmnr0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_qmfcuqk_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fast_23em7sv {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_addr_odbbf6a {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_get_bjkgton {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_is_packed_8fhislp {
    gm_frame h;
    gm_tpautr4br7h3l l3; /* def */
    uint8_t ret;
};
struct gm_fr_kind_htv6093 {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_lc_agg_offsets_s9i7a77 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* out */
    gm_b16_8 ret;
};
struct gm_fr_lc_aggregate_isjdjq0 {
    gm_frame h;
    gm_t7b7esi3n9r90 l14; /* v */
    gm_b0_1 ret;
};
struct gm_fr_lc_alloc_82anfem {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_lc_arg_b9sli5p {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* v */
    gm_t9rfq1ocel0om ret;
};
struct gm_fr_lc_args_nt5nnkk {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_t7b7esi3n9r90 l5; /* v */
    gm_b16_8 ret;
};
struct gm_fr_lc_args_of_m1908ir {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_lc_builtin_c96sclp {
    gm_frame h;
    gm_trqfvmjtt4sij l39; /* out */
    gm_t7b7esi3n9r90 l42; /* v */
    gm_b0_1 ret;
};
struct gm_fr_lc_call_arg_fmohgpk {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* v */
    gm_t9rfq1ocel0om ret;
};
struct gm_fr_lc_call_dest_ad3eac5 {
    gm_frame h;
    gm_tj2m9dbh1ekv6 ret;
};
struct gm_fr_lc_def_pf256n7 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_lc_dest_9ninpck {
    gm_frame h;
    gm_t46lmulm8gaj3 ret;
};
struct gm_fr_lc_die_6l2pbch {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lc_emit_nu86r7d {
    gm_frame h;
    gm_ti9ju7p1cvp3v l1; /* i */
    gm_b0_1 ret;
};
struct gm_fr_lc_end_9c1i3j2 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_lc_frame_reg_g0uudbl {
    gm_frame h;
    gm_tfqmtuprvunod l7; /* x */
    gm_t9805qtonbsag ret;
};
struct gm_fr_lc_gen_jm9tnpn {
    gm_frame h;
    gm_thhc5dhmsi8pk l1; /* op */
    gm_b0_1 ret;
};
struct gm_fr_lc_generic_4ek642l {
    gm_frame h;
    gm_thhc5dhmsi8pk l1; /* op */
    gm_b0_1 ret;
};
struct gm_fr_lc_give_380a4h8 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lc_here_ncattc7 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_lc_in_reg_decu7kf {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* v */
    uint8_t ret;
};
struct gm_fr_lc_in_sub_stea626 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_lc_inst_t10upan {
    gm_frame h;
    void * l0; /* c */
    gm_b16_8 l1; /* insts */
    uint64_t l2; /* i */
    void * l3; /* inst */
    uint32_t l4; /* p */
    void * l5; /* next */
    gm_tl874t2atnlh3 l6; /* span */
    void * l7; /* m */
    uint64_t l8; /* taken */
    uint32_t l9; /* d */
    gm_t7b7esi3n9r90 l10; /* v */
    gm_t9805qtonbsag l11; /* r */
    uint32_t l12; /* t */
    gm_t88rcucg1b7uk l13; /* ty */
    uint64_t l14; /* bits */
    gm_t88rcucg1b7uk l15; /* t */
    gm_t9rfq1ocel0om l16; /* a */
    uint32_t l17; /* at */
    uint32_t l18; /* n */
    uint32_t l19; /* d */
    gm_tlg23kb3oj23s l20; /* pl */
    gm_t88rcucg1b7uk l21; /* t */
    uint32_t l22; /* l */
    uint32_t l23; /* lr */
    gm_t9805qtonbsag l24; /* r */
    gm_tlg23kb3oj23s l25; /* pl */
    gm_t7b7esi3n9r90 l26; /* v */
    gm_t88rcucg1b7uk l27; /* t */
    uint64_t l28; /* n */
    uint32_t l29; /* l */
    gm_t9rfq1ocel0om l30; /* a */
    uint32_t l31; /* d */
    gm_tlg23kb3oj23s l32; /* pl */
    gm_t9805qtonbsag l33; /* r */
    uint32_t l34; /* d */
    gm_ts6oqppjh0ba3 l35; /* op */
    gm_t7b7esi3n9r90 l36; /* a */
    gm_t7b7esi3n9r90 l37; /* b */
    gm_t88rcucg1b7uk l38; /* t */
    gm_t9ht437qjakp3 l39; /* <temporary array> */
    gm_ts9v2d95l5o0u l40; /* kind */
    uint32_t l41; /* ra */
    uint32_t l42; /* rb */
    gm_tmn7n0n9raou5 l43; /* how */
    void * l44; /* nx */
    gm_t9805qtonbsag l45; /* r */
    void * l46; /* n */
    uint8_t l47; /* k */
    uint8_t l48; /* wrap */
    gm_ttovhfee8mf28 l49; /* w */
    gm_ttovhfee8mf28 l50; /* w */
    gm_ttovhfee8mf28 l51; /* sw */
    gm_t9qkh0rsooc8d l52; /* fl */
    gm_tmn7n0n9raou5 l53; /* how */
    uint8_t l54; /* wide */
    uint32_t l55; /* d */
    gm_t9qkh0rsooc8d l56; /* op */
    gm_t7b7esi3n9r90 l57; /* a */
    gm_t88rcucg1b7uk l58; /* t */
    uint8_t l59; /* word */
    gm_ts1so7r5q9o16 l60; /* <temporary array> */
    uint32_t l61; /* ra */
    gm_t9805qtonbsag l62; /* r */
    gm_ttovhfee8mf28 l63; /* w */
    uint32_t l64; /* d */
    uint8_t l65; /* negated */
    gm_t7b7esi3n9r90 l66; /* a */
    gm_t7b7esi3n9r90 l67; /* b */
    gm_t88rcucg1b7uk l68; /* t */
    gm_t9ht437qjakp3 l69; /* <temporary array> */
    gm_tmn7n0n9raou5 l70; /* how */
    uint32_t l71; /* ra */
    uint32_t l72; /* rb */
    void * l73; /* nx */
    gm_t9805qtonbsag l74; /* r */
    uint32_t l75; /* d */
    gm_tmn7n0n9raou5 l76; /* kind */
    gm_t7b7esi3n9r90 l77; /* v */
    gm_t88rcucg1b7uk l78; /* from */
    gm_taari1s0m51a7 l79; /* wk */
    gm_t9qkh0rsooc8d l80; /* w */
    gm_ts1so7r5q9o16 l81; /* <temporary array> */
    gm_t9rfq1ocel0om l82; /* a */
    gm_t88rcucg1b7uk l83; /* pt */
    uint64_t l84; /* n */
    uint32_t l85; /* at */
    uint32_t l86; /* pb */
    gm_ts1so7r5q9o16 l87; /* <temporary array> */
    gm_td3v5o1fjd2dj l88; /* k */
    uint32_t l89; /* rv */
    gm_t9805qtonbsag l90; /* r */
    gm_t9805qtonbsag l91; /* d */
    gm_t15hmfia7l7vj l92; /* b */
    gm_b16_8 l93; /* args */
    gm_t9805qtonbsag l94; /* d */
    gm_tllthq21h2f0k l95; /* callee */
    gm_b16_8 l96; /* args */
    gm_t88rcucg1b7uk l97; /* t */
    uint32_t l98; /* x */
    uint32_t l99; /* f */
    gm_trqfvmjtt4sij l100; /* out */
    gm_b16_8 l101; /* <tmp> */
    uint64_t l102; /* <tmp> */
    gm_t7b7esi3n9r90 l103; /* v */
    gm_tj2m9dbh1ekv6 l104; /* dst */
    gm_t7b7esi3n9r90 l105; /* fv */
    uint32_t l106; /* at */
    gm_trqfvmjtt4sij l107; /* out */
    gm_b16_8 l108; /* <tmp> */
    uint64_t l109; /* <tmp> */
    gm_t7b7esi3n9r90 l110; /* v */
    gm_tj2m9dbh1ekv6 l111; /* dst */
    gm_tiilmfd16v3fc l112; /* eff */
    uint32_t l113; /* op */
    gm_trqfvmjtt4sij l114; /* out */
    gm_b16_8 l115; /* <tmp> */
    uint64_t l116; /* <tmp> */
    gm_t7b7esi3n9r90 l117; /* v */
    gm_tj2m9dbh1ekv6 l118; /* dst */
    void * l119; /* n */
    uint32_t l120; /* d */
    gm_b16_8 l121; /* items */
    uint32_t l122; /* d */
    gm_b16_8 l123; /* bytes */
    uint8_t l124; /* cstr */
    gm_t88rcucg1b7uk l125; /* t */
    uint64_t l126; /* n */
    gm_tonfvq9tuagj7 l127; /* op */
    gm_tf5srh4mp4b3i l128; /* addr */
    uint64_t l129; /* a */
    gm_b16_8 l130; /* b */
    uint64_t l131; /* a */
    gm_t9805qtonbsag l132; /* r */
    gm_t9805qtonbsag l133; /* r */
    uint32_t l134; /* d */
    gm_t7b7esi3n9r90 l135; /* v */
    gm_t88rcucg1b7uk l136; /* t */
    uint64_t l137; /* n */
    uint64_t l138; /* k */
    gm_ts1so7r5q9o16 l139; /* <temporary array> */
    uint32_t l140; /* d */
    gm_t7b7esi3n9r90 l141; /* ptr */
    gm_t7b7esi3n9r90 l142; /* lo */
    gm_t7b7esi3n9r90 l143; /* hi */
    uint8_t l144; /* inclusive */
    uint64_t l145; /* esz */
    gm_t2shmkc4heak4 l146; /* <temporary array> */
    gm_t9i04n6j2d1gi l147; /* sink */
    gm_b16_8 l148; /* pieces */
    gm_b16_8 l149; /* specs */
    gm_b16_8 l150; /* args */
    gm_tf8kfhcnval78 l151; /* table */
    gm_trqfvmjtt4sij l152; /* all */
    gm_tcgnlqgmuvh2q l153; /* gs */
    gm_tiilmfd16v3fc l154; /* eff */
    uint32_t l155; /* op */
    gm_t7b7esi3n9r90 l156; /* v */
    gm_t7b7esi3n9r90 l157; /* t */
    gm_trqfvmjtt4sij l158; /* tys */
    gm_b16_8 l159; /* <tmp> */
    uint64_t l160; /* <tmp> */
    gm_t7b7esi3n9r90 l161; /* v */
    uint32_t l162; /* d */
    uint32_t l163; /* variant */
    gm_tf8kfhcnval78 l164; /* payload */
    gm_t7b7esi3n9r90 l165; /* v */
    gm_ts1so7r5q9o16 l166; /* <temporary array> */
    gm_b16_8 l167; /* args */
    uint32_t l168; /* d */
    gm_t9qkh0rsooc8d l169; /* kind */
    gm_tf8kfhcnval78 l170; /* v */
    gm_t88rcucg1b7uk l171; /* t */
    gm_t9805qtonbsag l172; /* r */
    gm_t7b7esi3n9r90 l173; /* x */
    gm_ts1so7r5q9o16 l174; /* <temporary array> */
    gm_b16_8 l175; /* args */
    uint32_t l176; /* d */
    uint32_t l177; /* f */
    uint8_t l178; /* second */
    gm_t9805qtonbsag l179; /* r */
    uint32_t l180; /* d */
    uint32_t l181; /* f */
    uint32_t l182; /* d */
    gm_t46lmulm8gaj3 l183; /* dst */
    uint32_t l184; /* d */
    void * l185; /* t */
    gm_t9805qtonbsag l186; /* r */
    uint32_t l187; /* d */
    gm_tlg23kb3oj23s l188; /* pl */
    gm_t88rcucg1b7uk l189; /* t */
    gm_t9805qtonbsag l190; /* r */
    gm_t88rcucg1b7uk l191; /* inner */
    uint32_t l192; /* w */
    uint32_t l193; /* w */
    uint32_t l194; /* d */
    gm_tlg23kb3oj23s l195; /* pl */
    uint32_t l196; /* variant */
    gm_t88rcucg1b7uk l197; /* t */
    gm_tiilmfd16v3fc l198; /* tg */
    gm_t9805qtonbsag l199; /* r */
    uint32_t l200; /* w */
    uint32_t l201; /* at */
    uint32_t l202; /* d */
    uint8_t l203; /* negated */
    gm_t7b7esi3n9r90 l204; /* a */
    gm_t7b7esi3n9r90 l205; /* b */
    gm_t9ht437qjakp3 l206; /* <temporary array> */
    uint32_t l207; /* d */
    gm_t7b7esi3n9r90 l208; /* v */
    uint32_t l209; /* index */
    gm_ts1so7r5q9o16 l210; /* <temporary array> */
    uint32_t l211; /* d */
    gm_t7b7esi3n9r90 l212; /* w */
    uint32_t l213; /* index */
    gm_t7b7esi3n9r90 l214; /* v */
    gm_t9ht437qjakp3 l215; /* <temporary array> */
    gm_tkj0hg83g38nr l216; /* ch */
    gm_t7b7esi3n9r90 l217; /* i_ */
    gm_t7b7esi3n9r90 l218; /* len */
    gm_ttovhfee8mf28 l219; /* w */
    uint8_t l220; /* idx_word */
    gm_t9ht437qjakp3 l221; /* <temporary array> */
    uint64_t l222; /* k */
    gm_t7b7esi3n9r90 l223; /* lo */
    gm_t7b7esi3n9r90 l224; /* hi */
    gm_tf8kfhcnval78 l225; /* len */
    uint8_t l226; /* inclusive */
    void * l227; /* nx */
    uint32_t l228; /* d */
    gm_t7b7esi3n9r90 l229; /* ptr */
    gm_t7b7esi3n9r90 l230; /* lo2 */
    gm_t7b7esi3n9r90 l231; /* hi2 */
    uint8_t l232; /* incl2 */
    uint64_t l233; /* esz */
    uint32_t l234; /* q */
    gm_t7b7esi3n9r90 l235; /* x */
    gm_t7b7esi3n9r90 l236; /* x */
    uint32_t l237; /* lr */
    gm_trqfvmjtt4sij l238; /* vs */
    gm_t7b7esi3n9r90 l239; /* x */
    gm_t7b7esi3n9r90 l240; /* present */
    gm_tlg23kb3oj23s l241; /* pl */
    uint8_t l242; /* result */
    gm_t88rcucg1b7uk l243; /* t */
    uint32_t l244; /* j */
    uint32_t l245; /* at */
    uint32_t l246; /* l */
    gm_b16_8 l247; /* body */
    uint32_t l248; /* end */
    uint32_t l249; /* l */
    gm_b16_8 l250; /* body */
    uint32_t l251; /* start */
    uint32_t l252; /* end */
    gm_t7b7esi3n9r90 l253; /* cond */
    gm_b16_8 l254; /* then */
    gm_b16_8 l255; /* else_ */
    uint32_t l256; /* l */
    uint32_t l257; /* at */
    uint32_t l258; /* j */
    uint32_t l259; /* end */
    uint32_t l260; /* l */
    gm_t7b7esi3n9r90 l261; /* cond */
    uint8_t l262; /* negated */
    uint32_t l263; /* l */
    uint32_t l264; /* rc */
    uint32_t l265; /* skip */
    uint32_t l266; /* at */
    gm_tf8kfhcnval78 l267; /* v */
    gm_t7b7esi3n9r90 l268; /* x */
    gm_tljrakdfgqaqk l269; /* val */
    gm_t9rfq1ocel0om l270; /* a */
    uint32_t l271; /* at */
    uint32_t l272; /* n */
    uint8_t l273; /* is_err */
    gm_b16_8 l274; /* body */
    void * l275; /* sub */
    uint32_t l276; /* end */
    gm_t7b7esi3n9r90 l277; /* v */
    gm_ts1so7r5q9o16 l278; /* <temporary array> */
    gm_tf8kfhcnval78 l279; /* v */
    gm_t7b7esi3n9r90 l280; /* x */
    gm_b16_8 l281; /* body */
    uint32_t l282; /* n */
    uint32_t l283; /* <tmp> */
    uint32_t l284; /* <tmp> */
    uint32_t l285; /* k */
    uint32_t l286; /* end */
    uint32_t l287; /* l */
    uint32_t l288; /* tl */
    gm_b16_8 l289; /* install */
    gm_tf8kfhcnval78 l290; /* on */
    gm_b16_8 l291; /* body */
    gm_t7b7esi3n9r90 l292; /* x */
    gm_tljrakdfgqaqk l293; /* stack */
    uint32_t l294; /* end */
    gm_tkgci6o4gktbf l295; /* h */
    uint32_t l296; /* tl */
    gm_b16_8 l297; /* <tmp> */
    uint64_t l298; /* <tmp> */
    gm_tnv4vgg19jsld l299; /* s */
    uint32_t l300; /* id */
    uint32_t l301; /* id */
    gm_t7b7esi3n9r90 l302; /* v */
    gm_b16_8 l303; /* decls */
    gm_t7b7esi3n9r90 l304; /* v */
    gm_t9rfq1ocel0om l305; /* a */
    uint32_t l306; /* k */
    uint32_t l307; /* n */
    gm_t7pnmbsgd9mnq l308; /* kind */
    gm_tf8kfhcnval78 l309; /* v */
    gm_tljrakdfgqaqk l310; /* val */
    gm_t88rcucg1b7uk l311; /* t */
    gm_t7b7esi3n9r90 l312; /* x */
    gm_t7b7esi3n9r90 l313; /* k */
    gm_t7b7esi3n9r90 l314; /* v */
    gm_t9ht437qjakp3 l315; /* <temporary array> */
    gm_t7b7esi3n9r90 l316; /* k */
    gm_ts1so7r5q9o16 l317; /* <temporary array> */
    gm_t9805qtonbsag l318;
    uint8_t l319;
    gm_t0257tk6e3t7h l320;
    uint8_t l321;
    uint8_t l322;
    gm_tg5lql6itufk7 l323;
    uint8_t l324;
    uint8_t l325;
    gm_tg5lql6itufk7 l326;
    gm_tg5lql6itufk7 l327;
    gm_tbgiuvo2j5vcs l328;
    uint8_t l329;
    gm_t99cgm9i6kk0v l330;
    gm_tlehlk3mrhb8h l331;
    gm_tlehlk3mrhb8h l332;
    uint32_t l333;
    gm_t9805qtonbsag l334;
    gm_t833u93mr4iob l335;
    gm_tlehlk3mrhb8h l336;
    uint8_t l337;
    gm_t7b7esi3n9r90 l338;
    gm_tkn42u7na3t81 l339;
    gm_tlehlk3mrhb8h l340;
    uint32_t l341;
    gm_t9805qtonbsag l342;
    gm_b16_8 l343;
    gm_b16_8 l344;
    gm_tkn42u7na3t81 l345;
    gm_tqu3m2l3n8mnc l346;
    uint32_t l347;
    gm_t9805qtonbsag l348;
    gm_tg5lql6itufk7 l349;
    uint8_t l350;
    gm_tf5srh4mp4b3i l351;
    uint8_t l352;
    gm_t7b7esi3n9r90 l353;
    gm_t7b7esi3n9r90 l354;
    uint8_t l355;
    uint8_t l356;
    gm_tkn42u7na3t81 l357;
    uint8_t l358;
    uint8_t l359;
    uint64_t ret;
};
struct gm_fr_lc_jump_uiil7sq {
    gm_frame h;
    gm_ti9ju7p1cvp3v l1; /* i */
    uint32_t ret;
};
struct gm_fr_lc_list_23jf0oo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lc_local_reg_73rusr0 {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_lc_node_mb0pcd1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_lc_op_node_pdmklio {
    gm_frame h;
    gm_tonfvq9tuagj7 l1; /* op */
    void * ret;
};
struct gm_fr_lc_patch_j7grjv5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lc_scratch_38h6rev {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_lc_skip_fused_1pg0bqt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_lc_slot_3qjtefo {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_lc_sub_s33dsse {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* saved_ins */
    gm_trqfvmjtt4sij l3; /* saved_pending */
    gm_trqfvmjtt4sij l4; /* saved_loops */
    void * ret;
};
struct gm_fr_lc_type_nodes_ulgejq1 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_t7b7esi3n9r90 l6; /* v */
    gm_b16_8 ret;
};
struct gm_fr_lc_unstored_5cgvieo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_lc_val_v92e8mn {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* v */
    uint32_t ret;
};
struct gm_fr_lc_word_bytes_9co1bu3 {
    gm_frame h;
    gm_t9rfq1ocel0om ret;
};
struct gm_fr_lc_word_shnd764 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_lc_wrap_knn3rjb {
    gm_frame h;
    gm_t7b7esi3n9r90 l3; /* v */
    uint8_t ret;
};
struct gm_fr_let_overlap_t71j8s3 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_list_0202sdh {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_6oos54v_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_b3cfnn8 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_bf8dj7f {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_m6i5ef0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_sjspm77 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mask64_vvoc1f6 {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_offsets_qpt7c30 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_pop_0k64l3p {
    gm_frame h;
    gm_t2eqm3cil0dll ret;
};
struct gm_fr_pop_570g79n {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_push_0pgacsj {
    gm_frame h;
    gm_t7b7esi3n9r90 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_65fk5re {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_7g6eqp6 {
    gm_frame h;
    gm_ti9ju7p1cvp3v l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_7jse7dj {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_7o6oubd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_hmr5a2t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_jis5lhu_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k19nvn9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_uehemid {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_08uc6h5_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_5atc3l6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_80s6ctu {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ddqa9t6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hvk9f35 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_nd6prsl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_qo3vetp {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_t6l4aak {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_tlni7r4 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_uninit_word_mahth3v {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_us_cuv01fp {
    gm_frame h;
    uint64_t ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_word_bits_28rat0h {
    gm_frame h;
    uint64_t ret;
};
GM_NOINLINE int gm_c_lc_inst_t10upan_2023(struct gm_fr_lc_inst_t10upan *gm_Fp, void *env, gm_node *cx, gm_node *inst);
inline bool gm_eq0lfe1s2pin(const uint8_t *a, const uint8_t *b);
inline bool gm_eq1ak5vhpqj4(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq4eaomn9908(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqasplg81cl8(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b);
inline bool gm_eqcmo75g2ssd(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline bool gm_eqg63o53ar52(const uint8_t *a, const uint8_t *b);
inline bool gm_eqj2mcl127i2(const uint8_t *a, const uint8_t *b);
inline bool gm_eqj8klfba0p4(const uint8_t *a, const uint8_t *b);
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b);
inline bool gm_eqov4e3mbi0f(const uint8_t *a, const uint8_t *b);
inline bool gm_eqtje7cegoml(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void * gm_f_adt_of_8k5vqud(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint32_t gm_f_arg_at_q821du9(gm_t9rfq1ocel0om a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_struct_ty_22ue20s(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_c_union_fields_btdvc8b(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73gbl6u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8nfeia6(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dg6bggq(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dt40a1a(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fa4sjvq_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_j41rrvu(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_m2f8gtr(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n5v5lop(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_pcpf10s(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_q3rmnr0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_qmfcuqk_2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fast_23em7sv(void * a0);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_field_type_ph14klv(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_fi5pe57(void * a0, void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_fn_addr_odbbf6a(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_bjkgton(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_tg5lql6itufk7 gm_f_int_info_ulcevdv(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_tg5lql6itufk7 gm_f_int_w_a8oe7le(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_nullable_pointer_nkie06s(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_packed_8fhislp(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_htv6093(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_addr_vu86l1m(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_lc_agg_offsets_s9i7a77(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_aggregate_isjdjq0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint32_t a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5, void * a6);
__attribute__((aligned(4))) uint32_t gm_f_lc_alloc_82anfem(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_t9rfq1ocel0om gm_f_lc_arg_b9sli5p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_lc_args_nt5nnkk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lc_args_of_m1908ir(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9rfq1ocel0om a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_block_ggqd9or(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_br_6utttb3(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint8_t gm_f_lc_br_needs_5jajlk0(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_branch_cmp_775e26t(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_ts6oqppjh0ba3 a2, gm_tmn7n0n9raou5 a3, uint32_t a4, uint32_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_branch_eq_n73tc39(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tmn7n0n9raou5 a2, uint8_t a3, uint32_t a4, uint32_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_builtin_c96sclp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_t9805qtonbsag a3, gm_t15hmfia7l7vj a4, gm_b16_8 a5, gm_tl874t2atnlh3 a6, void * a7);
__attribute__((aligned(4))) gm_t9rfq1ocel0om gm_f_lc_call_arg_fmohgpk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lc_call_dest_ad3eac5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1, void * a2, void * a3);
inline __attribute__((aligned(4))) uint32_t gm_f_lc_def_pf256n7(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_lc_dest_9ninpck(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_die_6l2pbch(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_emit_nu86r7d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint64_t gm_f_lc_end_9c1i3j2(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_lc_frame_reg_g0uudbl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_lc_fuses_djir0s1(void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_gen_jm9tnpn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, gm_tj2m9dbh1ekv6 a3, gm_t88rcucg1b7uk a4, gm_tl874t2atnlh3 a5, uint8_t a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_generic_4ek642l(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, uint64_t a3, uint32_t a4, gm_b16_8 a5, gm_tl874t2atnlh3 a6, void * a7);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_get_puerdfi(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint64_t a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_give_380a4h8(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) uint32_t gm_f_lc_here_ncattc7(void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_if_body_nv3uvpd(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) uint8_t gm_f_lc_in_reg_decu7kf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_lc_in_sub_stea626(void * a0);
__attribute__((aligned(4))) uint64_t gm_f_lc_inst_t10upan(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_lc_jump_uiil7sq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_list_23jf0oo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_load_at_dvvec6c(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, uint64_t a3, uint64_t a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_load_ubk8r15(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_lc_local_reg_73rusr0(void * a0, uint32_t a1);
__attribute__((aligned(4))) void * gm_f_lc_node_mb0pcd1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) void * gm_f_lc_op_node_pdmklio(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_lc_patch_j7grjv5(void * a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_put_6s63lt6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint32_t a2, uint64_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint32_t gm_f_lc_scratch_38h6rev(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_skip_fused_1pg0bqt(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lc_slice_access_8kecke7(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, const void * a3, const void * a4);
inline __attribute__((aligned(4))) uint32_t gm_f_lc_slot_3qjtefo(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_store_p508g39(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_lc_sub_s33dsse(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_lc_target_nuog83m(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_lc_type_nodes_ulgejq1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) uint8_t gm_f_lc_unstored_5cgvieo(void * a0, uint32_t a1, uint32_t a2, uint32_t a3);
__attribute__((aligned(4))) uint32_t gm_f_lc_val_v92e8mn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_with_5qekbej(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, gm_b16_8 a3, gm_tljrakdfgqaqk a4, gm_b16_8 a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) gm_t9rfq1ocel0om gm_f_lc_word_bytes_9co1bu3(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2);
inline __attribute__((aligned(4))) uint8_t gm_f_lc_word_shnd764(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_lc_wrap_knn3rjb(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t9qkh0rsooc8d a2, const void * a3, void * a4, void * a5);
__attribute__((aligned(4))) uint8_t gm_f_let_overlap_t71j8s3(gm_tljrakdfgqaqk a0, uint32_t a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_lir_bin_vdmrrg1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, gm_ts6oqppjh0ba3 a3);
__attribute__((aligned(4))) void gm_f_lir_coerce_t7sb5ak(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tmn7n0n9raou5 a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) uint32_t gm_f_lir_list_positions_gndlngu(gm_b16_8 a0);
__attribute__((aligned(4))) void gm_f_lir_tag_hspeung(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_lir_wrap_word_flag_t4ajfts(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6oos54v_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_b3cfnn8(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_bf8dj7f(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_m6i5ef0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_sjspm77(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_make_fill_jpvm0kc(void *env, gm_node *cx, gm_node *inst, uint64_t a0, uint8_t a1, const void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_mask64_vvoc1f6(uint32_t a0);
__attribute__((aligned(4))) void * gm_f_new_gd5785g(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_her8si0(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_rqsivcd(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_uiusob6(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_qpt7c30(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_place_type_5jm3hnm(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_0k64l3p(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) uint64_t gm_f_ptr_align_lavuopj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_65fk5re(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7jse7dj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hmr5a2t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jis5lhu_2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9rfq1ocel0om a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k19nvn9(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_uehemid(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_put_slice_ko14loi(void * a0, gm_b16_8 a1, uint64_t a2, uint64_t a3);
__attribute__((aligned(4))) void gm_f_put_uint_cddin99(void * a0, gm_b16_8 a1, unsigned __int128 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_08uc6h5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5atc3l6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_80s6ctu(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_nd6prsl(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qo3vetp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t6l4aak(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tlni7r4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint64_t gm_f_size_hr4b76n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_string_literal_337m6cd(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2, uint8_t a3);
inline __attribute__((aligned(4))) uint64_t gm_f_uninit_word_mahth3v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_us_cuv01fp(uint64_t a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_value_type_p69quvj(void * a0, const void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_word_bits_28rat0h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2);
__attribute__((aligned(4))) gm_tbgiuvo2j5vcs gm_f_word_cmp_s2rbdbn(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const gm_ch3g3buh6cp_t gm_ch3g3buh6cp[1] __attribute__((aligned(8)));
extern const gm_k7p6vulaq45_t gm_k7p6vulaq45[1] __attribute__((aligned(8)));
extern const gm_k9lrk3munne_t gm_k9lrk3munne[1] __attribute__((aligned(8)));
extern const gm_kabmfeaip4o_t gm_kabmfeaip4o[1] __attribute__((aligned(8)));
extern const gm_keqkvqk13jo_t gm_keqkvqk13jo[1] __attribute__((aligned(8)));
extern const uint8_t gm_kgpjjm31s7h[20] __attribute__((aligned(4)));
extern const gm_kh0l7tmcc0l_t gm_kh0l7tmcc0l[1] __attribute__((aligned(8)));
extern const gm_km5ch4e1ot0_t gm_km5ch4e1ot0[1] __attribute__((aligned(8)));
extern const gm_kslsh94l2c8_t gm_kslsh94l2c8[1] __attribute__((aligned(8)));
extern const gm_kv2p70uk2vo_t gm_kv2p70uk2vo[1] __attribute__((aligned(8)));
extern const uint8_t gm_sd3b7a2bnmpef[25];
extern const uint8_t gm_sheokv0g7eanf[50];
extern const uint8_t gm_snh5ve0osdp08[7];
extern const uint8_t gm_spic5gjomd7lu[62];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src6hq50r4rk7e6[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srch12rfrebvus5[];
extern const char gm_srcib2fud1eu3hn[];
extern const char gm_srcmkeks49vtheo[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srct8vis9r8b4d9[];
inline bool gm_eq0lfe1s2pin(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    return true;
}
inline bool gm_eq1ak5vhpqj4(const uint8_t *a, const uint8_t *b) {
    return GM_LD(unsigned __int128, a) == GM_LD(unsigned __int128, b);
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq4eaomn9908(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq9m6mvtmgde(a + 0, b + 0)) return false;
    if (!gm_eqb2nno7n67r(a + 8, b + 8)) return false;
    return true;
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqasplg81cl8(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqb2nno7n67r(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eqcmo75g2ssd(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)4) return gm_eq467d5cm1d5(a + 4, b + 4);
    return true;
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqg63o53ar52(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)22) return gm_eqehhdtpeti1(a + 4, b + 4);
    if (ta == (uint8_t)59) return gm_eqasplg81cl8(a + 4, b + 4);
    if (ta == (uint8_t)60) return gm_eqjmccqdb90f(a + 4, b + 4);
    if (ta == (uint8_t)72) return gm_eqov4e3mbi0f(a + 4, b + 4);
    if (ta == (uint8_t)76) return gm_eqtje7cegoml(a + 4, b + 4);
    if (ta == (uint8_t)87) return gm_eq0lfe1s2pin(a + 4, b + 4);
    if (ta == (uint8_t)88) return gm_eq467d5cm1d5(a + 4, b + 4);
    if (ta == (uint8_t)89) return gm_eq467d5cm1d5(a + 4, b + 4);
    if (ta == (uint8_t)90) return gm_eq467d5cm1d5(a + 4, b + 4);
    return true;
}
inline bool gm_eqj2mcl127i2(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq9m6mvtmgde(a + 0, b + 0)) return false;
    if (!gm_eq1ak5vhpqj4(a + 16, b + 16)) return false;
    return true;
}
inline bool gm_eqj8klfba0p4(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eq467d5cm1d5(a + 16, b + 16);
    if (ta == (uint8_t)1) return gm_eq4eaomn9908(a + 16, b + 16);
    if (ta == (uint8_t)2) return gm_eqj2mcl127i2(a + 16, b + 16);
    if (ta == (uint8_t)3) return gm_eq9m6mvtmgde(a + 16, b + 16);
    if (ta == (uint8_t)4) return gm_eq9m6mvtmgde(a + 16, b + 16);
    return true;
}
inline bool gm_eqjmccqdb90f(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint8_t, a) == GM_LD(uint8_t, b);
}
inline bool gm_eqov4e3mbi0f(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqtje7cegoml(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_bool_ty_pn2p277(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_bool_ty_pn2p277 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)4ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73gbl6u(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_73gbl6u F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8nfeia6(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8nfeia6 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dg6bggq(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dg6bggq F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 136)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dheabhi F;
    void * gm_l0; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 97u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    void * gm_l1;
    void * t2 = GM_INT_TO_PTR(((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dt40a1a(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dt40a1a F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fa4sjvq_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fa4sjvq_2 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 56)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_m2f8gtr(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_m2f8gtr F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_n5v5lop(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_n5v5lop F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_pcpf10s(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_pcpf10s F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_q3rmnr0(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_q3rmnr0 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_rcd2jln F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_qmfcuqk_2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_qmfcuqk_2 F;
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
        gm_b0_1 t16 = gm_f_regrow_ddqa9t6((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 48)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 48);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 48)));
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
inline __attribute__((aligned(4))) uint64_t gm_f_fn_addr_odbbf6a(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_addr_odbbf6a F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* f */
    GM_STACK_CHECK_SHALLOW(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    uint64_t r4; bool o5 = __builtin_mul_overflow(((uint64_t)16ULL), t3, &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_src6hq50r4rk7e6, 5, 64);
    uint64_t t6 = r4;
    uint64_t r7; bool o8 = __builtin_add_overflow(((uint64_t)4096ULL), t6, &r7);
    if (o8) gm_trap("integer overflow in `+`", gm_src6hq50r4rk7e6, 5, 52);
    uint64_t t9 = r7;
    F.ret = t9;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_bjkgton(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_bjkgton F;
    void * gm_l0; /* m */
    uint64_t gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 149u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_fi5pe57(t2, t3);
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
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srcbsc23is03ttm, 145, 12);
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 16) + 12));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_packed_8fhislp(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_packed_8fhislp F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    void * gm_l2; /* a */
    GM_STACK_CHECK_SHALLOW(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    void * gm_l4;
    uint8_t gm_l5;
    void * t4 = gm_l0;
    gm_t88rcucg1b7uk t5 = gm_l1;
    void * t6 = gm_f_adt_of_8k5vqud(t4, GM_CONV(gm_csguankko4lmhd, t5));
    gm_l4 = t6;
    uint8_t t7 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (t7) {
        void * t8 = GM_LD(void *, ((uint8_t *)&gm_l4));
        gm_l2 = t8;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            void * t9 = gm_l2;
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 24) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l3), ((((uint8_t *)t9) + 24) + 8), 48);
            uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 16));
            gm_l5 = t12;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l5 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t13 = gm_l5;
    F.ret = t13;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lc_args_of_m1908ir(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9rfq1ocel0om a1) {
    struct gm_fr_lc_args_of_m1908ir F;
    void * gm_l0; /* c */
    gm_t9rfq1ocel0om gm_l1; /* a */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t2;
    gm_f_list_6oos54v_2((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t2;
    void * t3 = (void *)((uint8_t *)&F.l2);
    gm_t9rfq1ocel0om t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_jis5lhu_2((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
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
inline __attribute__((aligned(4))) uint32_t gm_f_lc_def_pf256n7(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_lc_def_pf256n7 F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* t */
    uint32_t gm_l2; /* r */
    GM_STACK_CHECK_SHALLOW(&F, 100u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = gm_f_lc_alloc_82anfem((void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t3;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 64));
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 64) + 8));
    uint32_t t7 = gm_l1;
    if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srct8vis9r8b4d9, 48, 5);
    uint32_t t8 = gm_l2;
    GM_ST(uint32_t, (((uint8_t *)t5) + (uintptr_t)t7 * 4), t8);
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 104));
    uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 104) + 8));
    uint32_t t12 = gm_l1;
    if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srct8vis9r8b4d9, 49, 5);
    GM_ST(uint8_t, (((uint8_t *)t10) + (uintptr_t)t12 * 1), ((uint8_t)1));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_emit_nu86r7d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_lc_emit_nu86r7d F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 24u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 24);
    gm_b0_1 t4 = gm_f_push_7g6eqp6((void *)NULL, cx, NULL, t3, &(*(gm_ti9ju7p1cvp3v *)((uint8_t *)&F.l1)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_give_380a4h8(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_lc_give_380a4h8 F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* r */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 152);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t3, t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_lc_here_ncattc7(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lc_here_ncattc7 F;
    void * gm_l0; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((((uint8_t *)t2) + 24) + 8));
    if (!((uint64_t)(t3) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 11, 39);
    uint32_t t4 = (uint32_t)t3;
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_lc_jump_uiil7sq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_lc_jump_uiil7sq F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 24);
    gm_b0_1 t4 = gm_f_push_7g6eqp6((void *)NULL, cx, NULL, t3, &(*(gm_ti9ju7p1cvp3v *)((uint8_t *)&F.l1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t5 = gm_l0;
    uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t5) + 24) + 8));
    uint64_t x9 = t6;
    uint64_t r7 = (uint64_t)(x9 - ((uint64_t)1ULL)); bool o8 = r7 > x9;
    if (o8) gm_trap("integer overflow in `-`", gm_srct8vis9r8b4d9, 15, 6);
    uint64_t t10 = r7;
    if (!((uint64_t)(t10) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 15, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_list_23jf0oo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_list_23jf0oo F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t5 = gm_l2;
            uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t7 = (t5 < t6);
            if (!t7) {
                goto gm_lb1;
            }
            {
                uint64_t t8 = gm_l2;
                void * t9 = gm_l0;
                gm_b16_8 t10 = gm_l1;
                uint64_t t11 = gm_l2;
                uint64_t t12 = gm_f_lc_inst_t10upan((void *)NULL, cx, NULL, t9, t10, t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t r13; bool o14 = __builtin_add_overflow(t8, t12, &r13);
                if (o14) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 277, 9);
                uint64_t t15 = r13;
                gm_l2 = t15;
            }
gm_lb3:;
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
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_skip_fused_1pg0bqt(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lc_skip_fused_1pg0bqt F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint32_t t4 = GM_LD(uint32_t, (((uint8_t *)t3) + 296));
    gm_b0_1 t5 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = gm_l0;
    void * t7 = gm_l0;
    uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)t7) + 296));
    uint32_t r9; bool o10 = __builtin_add_overflow(t8, ((uint32_t)1ULL), &r9);
    if (o10) gm_trap("integer overflow in `+`", gm_srcmkeks49vtheo, 196, 5);
    uint32_t t11 = r9;
    GM_ST(uint32_t, (((uint8_t *)t6) + 296), t11);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint32_t gm_f_lc_slot_3qjtefo(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lc_slot_3qjtefo F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 304));
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 144));
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 288));
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 288) + 8));
    uint32_t t8 = gm_l1;
    if ((uintptr_t)t8 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t8, t7, gm_srct8vis9r8b4d9, 77, 57);
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t6) + (uintptr_t)t8 * 4));
    uint32_t r10; bool o11 = __builtin_add_overflow(t3, t9, &r10);
    if (o11) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 77, 47);
    uint32_t t12 = r10;
    F.ret = t12;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_lc_word_shnd764(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_lc_word_shnd764 F;
    void * gm_l0; /* c */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    GM_STACK_CHECK(&F, 70u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l3;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l2 = t5;
    uint64_t t6 = gm_l2;
    uint8_t t7 = (t6 > ((uint64_t)0ULL));
    if (t7) {
        uint64_t t8 = gm_l2;
        uint8_t t9 = (t8 <= ((uint64_t)8ULL));
        gm_l3 = t9;
    } else {
        gm_l3 = ((uint8_t)0);
    }
    uint8_t t10 = gm_l3;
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
inline __attribute__((aligned(4))) void gm_f_list_0202sdh(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi();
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
inline __attribute__((aligned(4))) void gm_f_list_6oos54v_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6oos54v_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fa4sjvq_2();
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
inline __attribute__((aligned(4))) void gm_f_list_b3cfnn8(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_b3cfnn8 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dt40a1a();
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
inline __attribute__((aligned(4))) void gm_f_list_bf8dj7f(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_bf8dj7f F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_m2f8gtr();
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
inline __attribute__((aligned(4))) void gm_f_list_m6i5ef0(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_m6i5ef0 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_j41rrvu();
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
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nof7vfj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rcd2jln();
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
inline __attribute__((aligned(4))) void gm_f_list_sjspm77(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_sjspm77 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73gbl6u();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline uint64_t gm_f_mask64_vvoc1f6(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mask64_vvoc1f6 F;
    uint32_t gm_l0; /* bits */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t gm_l1;
    uint32_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint32_t)64ULL));
    if (t3) {
        uint64_t t4 = (uint64_t)~((uint64_t)0ULL);
        gm_l1 = t4;
    } else {
        uint32_t t5 = gm_l0;
        uint64_t t6 = (uint64_t)t5;
        unsigned __int128 n7 = (unsigned __int128)t6;
        if (n7 >= 64) gm_trap_shift((uint64_t)n7, "u64", gm_srch12rfrebvus5, 7, 66);
        uint64_t t8 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n7);
        uint64_t t9 = (uint64_t)((uint64_t)t8 - (uint64_t)((uint64_t)1ULL));
        gm_l1 = t9;
    }
    uint64_t t10 = gm_l1;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_offsets_qpt7c30(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_offsets_qpt7c30 F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 112u);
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
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l2) + 16));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_0k64l3p(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_0k64l3p F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_tnv4vgg19jsld gm_l2; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l1 = t3;
    uint64_t t4 = gm_l1;
    uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
    if (t5) {
        memset(&(*(gm_t2eqm3cil0dll *)gm_out), 0, sizeof (*(gm_t2eqm3cil0dll *)gm_out));
        goto gm_fdone;
    }
    {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, ((uint8_t *)t6));
        uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)t6) + 8));
        uint64_t t9 = gm_l1;
        uint64_t x12 = t9;
        uint64_t r10 = (uint64_t)(x12 - ((uint64_t)1ULL)); bool o11 = r10 > x12;
        if (o11) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
        uint64_t t13 = r10;
        if ((uintptr_t)t13 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t13, t8, gm_srcrgc9bkquf6nr, 148, 10);
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)t7) + (uintptr_t)t13 * 20), 20);
    }
    void * t14 = gm_l0;
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, ((uint8_t *)t15));
    uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)t15) + 8));
    uint64_t t18 = gm_l1;
    uint64_t x21 = t18;
    uint64_t r19 = (uint64_t)(x21 - ((uint64_t)1ULL)); bool o20 = r19 > x21;
    if (o20) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t22 = r19;
    uint64_t t23 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t24 = (uintptr_t)t22;
    if (t23 > t24 || t24 > (uintptr_t)t17) gm_trap_slice(t23, t24, t17, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t25 = ((uintptr_t)t22) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 20)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_tnv4vgg19jsld t27 = GM_LD(gm_tnv4vgg19jsld, ((uint8_t *)&gm_l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t2eqm3cil0dll *)gm_out) + 21, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t2eqm3cil0dll *)gm_out) + 22, 0);
        GM_ST(gm_tnv4vgg19jsld, ((uint8_t *)&(*(gm_t2eqm3cil0dll *)gm_out)), t27);
        ((uint8_t *)&(*(gm_t2eqm3cil0dll *)gm_out))[20] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_570g79n F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    uint32_t gm_l2; /* x */
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)t2) + 8));
    gm_l1 = t3;
    uint64_t t4 = gm_l1;
    uint8_t t5 = ((t4 == ((uint64_t)0ULL)));
    if (t5) {
        gm_t9805qtonbsag t6;
        memset(&t6, 0, sizeof t6);
        F.ret = t6;
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint64_t t10 = gm_l1;
    uint64_t x13 = t10;
    uint64_t r11 = (uint64_t)(x13 - ((uint64_t)1ULL)); bool o12 = r11 > x13;
    if (o12) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 148, 18);
    uint64_t t14 = r11;
    if ((uintptr_t)t14 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t14, t9, gm_srcrgc9bkquf6nr, 148, 10);
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t8) + (uintptr_t)t14 * 4));
    gm_l2 = t15;
    void * t16 = gm_l0;
    void * t17 = gm_l0;
    void * t18 = GM_LD(void *, ((uint8_t *)t17));
    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)t17) + 8));
    uint64_t t20 = gm_l1;
    uint64_t x23 = t20;
    uint64_t r21 = (uint64_t)(x23 - ((uint64_t)1ULL)); bool o22 = r21 > x23;
    if (o22) gm_trap("integer overflow in `-`", gm_srcrgc9bkquf6nr, 149, 26);
    uint64_t t24 = r21;
    uint64_t t25 = (uintptr_t)((uint64_t)0ULL);
    uint64_t t26 = (uintptr_t)t24;
    if (t25 > t26 || t26 > (uintptr_t)t19) gm_trap_slice(t25, t26, t19, gm_srcrgc9bkquf6nr, 149, 15);
    uint64_t t27 = ((uintptr_t)t24) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t28;
    GM_ST(void *, (uint8_t *)&t28, (void *)(((uint8_t *)t18 + (uintptr_t)((uint64_t)0ULL) * 4)));
    GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(t27));
    GM_ST(gm_b16_8, ((uint8_t *)t16), t28);
    uint32_t t29 = gm_l2;
    gm_t9805qtonbsag t30;
    GM_ST(uint8_t, (uint8_t *)&t30 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t30 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t30), t29);
    ((uint8_t *)&t30)[4] = 1;
    F.ret = t30;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_65fk5re(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_65fk5re F;
    void * gm_l0; /* l */
    gm_tnv4vgg19jsld gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_n5v5lop();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_tlni7r4((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7g6eqp6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_7g6eqp6 F;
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
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 56), ((uint8_t *)&F.l1), 56);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 56)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7jse7dj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_7jse7dj F;
    void * gm_l0; /* l */
    void * gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_q3rmnr0();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_qo3vetp((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    void * t15 = gm_l1;
    GM_ST(void *, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_hmr5a2t(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_push_hmr5a2t F;
    void * gm_l0; /* l */
    gm_tcc1rq4n1avb2 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_dt40a1a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_t6l4aak((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tcc1rq4n1avb2 t15 = gm_l1;
    GM_ST(gm_tcc1rq4n1avb2, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jis5lhu_2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9rfq1ocel0om a1) {
    struct gm_fr_push_jis5lhu_2 F;
    void * gm_l0; /* l */
    gm_t9rfq1ocel0om gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_fa4sjvq_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_08uc6h5_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t9rfq1ocel0om t15 = gm_l1;
    GM_ST(gm_t9rfq1ocel0om, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k19nvn9(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_k19nvn9 F;
    void * gm_l0; /* l */
    void * gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_pcpf10s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_5atc3l6((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    void * t15 = gm_l1;
    GM_ST(void *, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_push_k3l9nic F;
    void * gm_l0; /* l */
    gm_t88rcucg1b7uk gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_rcd2jln();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j4iu2lk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = gm_l1;
    GM_ST(gm_t88rcucg1b7uk, (((uint8_t *)t13) + (uintptr_t)t14 * 4), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_uehemid(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_uehemid F;
    void * gm_l0; /* l */
    void * gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_73gbl6u();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_nd6prsl((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    void * t15 = gm_l1;
    GM_ST(void *, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_08uc6h5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_08uc6h5_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_5atc3l6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_5atc3l6 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j4iu2lk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_nd6prsl(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_nd6prsl F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_qo3vetp(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_qo3vetp F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t6l4aak(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_t6l4aak F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_tlni7r4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_tlni7r4 F;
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
inline __attribute__((aligned(4))) uint64_t gm_f_uninit_word_mahth3v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_uninit_word_mahth3v F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t9qkh0rsooc8d t3 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t2) + 16));
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
    uint8_t t5 = (uint8_t)(!(t4 == ((uint8_t)0ULL)));
    gm_t9qkh0rsooc8d t6;
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
    if (t5) {
        F.ret = ((uint64_t)0ULL);
        goto gm_fret;
    }
    void * t7 = gm_l0;
    gm_t88rcucg1b7uk t8 = gm_l1;
    uint64_t t9 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t7, t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t r10; bool o11 = __builtin_mul_overflow(((uint64_t)8ULL), t9, &r10);
    if (o11) gm_trap("integer overflow in `*`", gm_srcib2fud1eu3hn, 363, 37);
    uint64_t t12 = r10;
    uint64_t t13 = (t12 < ((uint64_t)64ULL) ? t12 : ((uint64_t)64ULL));
    uint32_t t14 = (uint32_t)t13;
    uint64_t t15 = gm_f_mask64_vvoc1f6(t14);
    uint64_t t16 = (uint64_t)(((uint64_t)12297829382473034410ULL) & t15);
    F.ret = t16;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_unit_2age34u F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 180u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_b16_8 t3 = gm_f_empty_slice_rcd2jln();
    gm_b16_8 t4 = GM_LD(gm_b16_8, ((uint8_t *)&t3));
    gm_b16_8 t5 = gm_f_empty_slice_5nn7ph0();
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_t6j6smj7qoctu t7;
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 0), t4);
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 16), t6);
    gm_tlehlk3mrhb8h t8;
    GM_ST(uint8_t, (uint8_t *)&t8 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t8 + 2, 0);
    GM_ST(uint32_t, (uint8_t *)&t8 + 4, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 40, 0);
    GM_ST(uint64_t, (uint8_t *)&t8 + 48, 0);
    GM_ST(uint8_t, ((uint8_t *)&t8 + 0), ((uint8_t)12ULL));
    GM_ST(gm_t6j6smj7qoctu, ((uint8_t *)&t8 + 8), t7);
    gm_t88rcucg1b7uk t9 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t8);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t9;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_usize_ty_qnrd30f F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)1ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) uint64_t gm_f_word_bits_28rat0h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2) {
    struct gm_fr_word_bits_28rat0h F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* bits */
    GM_STACK_CHECK(&F, 100u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t2 = gm_l2;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_l1;
    uint64_t t5 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t r6; bool o7 = __builtin_mul_overflow(((uint64_t)8ULL), t5, &r6);
    if (o7) gm_trap("integer overflow in `*`", gm_srcib2fud1eu3hn, 357, 85);
    uint64_t t8 = r6;
    uint64_t t9 = (t8 < ((uint64_t)64ULL) ? t8 : ((uint64_t)64ULL));
    uint32_t t10 = (uint32_t)t9;
    uint64_t t11 = gm_f_mask64_vvoc1f6(t10);
    uint64_t t12 = (uint64_t)(t2 & t11);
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
GM_NOINLINE int gm_c_lc_inst_t10upan_2023(struct gm_fr_lc_inst_t10upan *gm_Fp, void *env, gm_node *cx, gm_node *inst) {
#define F (*gm_Fp)
    {
        uint8_t t2024 = GM_LD(uint8_t, (((uint8_t *)&F.l216) + 0));
        uint8_t t2025 = (uint8_t)(t2024 == ((uint8_t)0ULL));
        if (!t2025) {
            goto gm_lb148;
        }
        {
            memmove(((uint8_t *)&F.l217), (((uint8_t *)&F.l216) + 16), 48);
        }
        {
            memmove(((uint8_t *)&F.l218), ((((uint8_t *)&F.l216) + 16) + 48), 48);
        }
        {
            {
                void * t2026 = F.l7;
                void * t2027 = F.l0;
                void * t2028 = GM_LD(void *, (((uint8_t *)t2027) + 16));
                gm_t88rcucg1b7uk t2029 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t2028, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l217))));
                gm_tg5lql6itufk7 t2030 = gm_f_int_w_a8oe7le((void *)NULL, cx, NULL, t2026, t2029);
                if (gm_unw.kind) {
                    return 1;
                }
                F.l349 = t2030;
                uint8_t t2031 = (uint8_t)((((uint8_t *)&F.l349))[8] != 0);
                if (!t2031) {
                    goto gm_lb150;
                }
                gm_ttovhfee8mf28 t2032 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&F.l349));
                F.l219 = t2032;
                uint8_t t2033 = GM_LD(uint8_t, ((uint8_t *)&F.l219));
                uint8_t t2034 = (uint8_t)!t2033;
                F.l220 = t2034;
                goto gm_lb149;
            }
gm_lb150:;
            F.l220 = ((uint8_t)0);
        }
gm_lb149:;
        uint8_t t2035 = F.l220;
        uint8_t t2036 = (uint8_t)!t2035;
        if (t2036) {
            void * t2037 = F.l0;
            void * t2038 = F.l0;
            gm_t7b7esi3n9r90 t2039 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l217));
            gm_t7b7esi3n9r90 t2040 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l218));
            gm_t9ht437qjakp3 t2041;
            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t2041 + 0), t2039);
            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t2041 + 48), t2040);
            gm_thhc5dhmsi8pk t2042;
            memset(&t2042, 0, sizeof t2042);
            GM_ST(uint8_t, ((uint8_t *)&t2042 + 0), ((uint8_t)15ULL));
            F.l221 = t2041;
            void * t2043 = (void *)((uint8_t *)&F.l221);
            uint64_t t2044 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t2045;
            GM_ST(void *, (uint8_t *)&t2045, (void *)(((uint8_t *)t2043 + (uintptr_t)((uint64_t)0ULL) * 48)));
            GM_ST(uintptr_t, (uint8_t *)&t2045 + 8, (uintptr_t)(t2044));
            gm_b16_8 t2046 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t2038, t2045);
            if (gm_unw.kind) {
                return 1;
            }
            void * t2047 = F.l7;
            void * t2048 = GM_LD(void *, (((uint8_t *)t2047) + 8));
            void * t2049 = (void *)(((uint8_t *)t2048) + 8);
            gm_tj2m9dbh1ekv6 t2050;
            GM_ST(uint8_t, (uint8_t *)&t2050 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t2050 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t2050 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t2050 + 0), ((uint8_t)0ULL));
            gm_t88rcucg1b7uk t2051 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t2049);
            if (gm_unw.kind) {
                return 1;
            }
            gm_tl874t2atnlh3 t2052 = F.l6;
            gm_b0_1 t2053 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t2037, &t2042, t2046, t2050, t2051, t2052, ((uint8_t)0));
            if (gm_unw.kind) {
                return 1;
            }
        } else {
            {
                {
                    uint8_t t2054 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l5)) != 0);
                    if (t2054) {
                        goto gm_lb152;
                    }
                    F.l350 = ((uint8_t)0);
                    goto gm_lb151;
                }
gm_lb152:;
                {
                    F.l350 = ((uint8_t)1);
                    goto gm_lb151;
                }
gm_lb153:;
                gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 661, 24);
            }
gm_lb151:;
            uint8_t t2055 = F.l350;
            if (t2055) {
                {
                    {
                        {
                            void * t2056 = F.l0;
                            gm_b16_8 t2057 = F.l1;
                            uint64_t t2058 = F.l2;
                            gm_tf5srh4mp4b3i t2059 = gm_f_lc_slice_access_8kecke7((void *)NULL, cx, NULL, t2056, t2057, t2058, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l217)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l218)));
                            if (gm_unw.kind) {
                                return 1;
                            }
                            F.l351 = t2059;
                        }
                        uint8_t t2060 = (uint8_t)((((uint8_t *)&F.l351))[8] != 0);
                        if (!t2060) {
                            goto gm_lb155;
                        }
                        uint64_t t2061 = GM_LD(uint64_t, ((uint8_t *)&F.l351));
                        F.l222 = t2061;
                        void * t2062 = F.l0;
                        uint32_t t2063 = F.l4;
                        gm_b0_1 t2064 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2062, t2063);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        uint64_t t2065 = F.l222;
                        F.ret = t2065;
                        return 2;
                    }
gm_lb155:;
                }
gm_lb154:;
            }
            {
                void * t2066 = F.l0;
                void * t2067 = F.l0;
                uint32_t t2068 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2067, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l217)));
                if (gm_unw.kind) {
                    return 1;
                }
                void * t2069 = F.l0;
                uint32_t t2070 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2069, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l218)));
                if (gm_unw.kind) {
                    return 1;
                }
                void * t2071 = F.l0;
                void * t2072 = F.l7;
                void * t2073 = GM_LD(void *, (((uint8_t *)t2072) + 8));
                void * t2074 = (void *)(((uint8_t *)t2073) + 8);
                gm_t88rcucg1b7uk t2075 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t2074);
                if (gm_unw.kind) {
                    return 1;
                }
                gm_tl874t2atnlh3 t2076 = F.l6;
                void * t2077 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t2071, t2075, t2076);
                if (gm_unw.kind) {
                    return 1;
                }
                gm_to8e1ootf3q7f t2078;
                GM_ST(uint32_t, ((uint8_t *)&t2078 + 0), t2068);
                GM_ST(uint32_t, ((uint8_t *)&t2078 + 4), t2070);
                GM_ST(void *, ((uint8_t *)&t2078 + 8), t2077);
                gm_ti9ju7p1cvp3v t2079;
                memset(&t2079, 0, sizeof t2079);
                GM_ST(uint8_t, ((uint8_t *)&t2079 + 0), ((uint8_t)23ULL));
                GM_ST(gm_to8e1ootf3q7f, ((uint8_t *)&t2079 + 8), t2078);
                gm_b0_1 t2080 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2066, &t2079);
                if (gm_unw.kind) {
                    return 1;
                }
            }
        }
        return 3;
    }
gm_lb148:;
    {
        {
            uint8_t t2081 = GM_LD(uint8_t, (((uint8_t *)&F.l216) + 0));
            uint8_t t2082 = (uint8_t)(t2081 == ((uint8_t)1ULL));
            if (!t2082) {
                goto gm_lb156;
            }
            memmove(((uint8_t *)&F.l223), (((uint8_t *)&F.l216) + 16), 48);
            memmove(((uint8_t *)&F.l224), ((((uint8_t *)&F.l216) + 16) + 48), 48);
            memmove(((uint8_t *)&F.l225), ((((uint8_t *)&F.l216) + 16) + 96), 64);
            uint8_t t2083 = GM_LD(uint8_t, ((((uint8_t *)&F.l216) + 16) + 160));
            F.l226 = t2083;
            {
                {
                    uint8_t t2084 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l5)) != 0);
                    if (!t2084) {
                        goto gm_lb158;
                    }
                    void * t2085 = GM_LD(void *, ((uint8_t *)&F.l5));
                    F.l227 = t2085;
                    {
                        {
                            uint8_t t2086 = (uint8_t)((((uint8_t *)&F.l225))[48] != 0);
                            if (t2086) {
                                goto gm_lb160;
                            }
                            F.l352 = ((uint8_t)0);
                            goto gm_lb159;
                        }
gm_lb160:;
                        {
                            F.l352 = ((uint8_t)1);
                            goto gm_lb159;
                        }
gm_lb161:;
                        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 672, 35);
                    }
gm_lb159:;
                    uint8_t t2087 = F.l352;
                    if (!t2087) {
                        goto gm_lb158;
                    }
                    {
                        {
                            {
                                void * t2088 = F.l227;
                                uint8_t t2089 = GM_LD(uint8_t, (((uint8_t *)t2088) + 0));
                                uint8_t t2090 = (uint8_t)(t2089 == ((uint8_t)12ULL));
                                if (!t2090) {
                                    goto gm_lb163;
                                }
                                uint32_t t2091 = GM_LD(uint32_t, (((uint8_t *)t2088) + 16));
                                F.l228 = t2091;
                                memmove(((uint8_t *)&F.l229), ((((uint8_t *)t2088) + 16) + 16), 48);
                                memmove(((uint8_t *)&F.l230), ((((uint8_t *)t2088) + 16) + 64), 48);
                                memmove(((uint8_t *)&F.l231), ((((uint8_t *)t2088) + 16) + 112), 48);
                                uint8_t t2092 = GM_LD(uint8_t, ((((uint8_t *)t2088) + 16) + 160));
                                F.l232 = t2092;
                                uint64_t t2093 = GM_LD(uint64_t, ((((uint8_t *)t2088) + 16) + 168));
                                F.l233 = t2093;
                            }
                            {
                                gm_t7b7esi3n9r90 t2094 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l230));
                                gm_t7b7esi3n9r90 t2095 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l223));
                                uint8_t t2096 = (gm_eqj8klfba0p4(((uint8_t *)&t2094), ((uint8_t *)&t2095)));
                                if (!t2096) {
                                    goto gm_lb163;
                                }
                            }
                            {
                                gm_t7b7esi3n9r90 t2097 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l231));
                                gm_t7b7esi3n9r90 t2098 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l224));
                                uint8_t t2099 = (gm_eqj8klfba0p4(((uint8_t *)&t2097), ((uint8_t *)&t2098)));
                                if (!t2099) {
                                    goto gm_lb163;
                                }
                            }
                            uint8_t t2100 = F.l232;
                            uint8_t t2101 = F.l226;
                            uint8_t t2102 = ((t2100 == t2101));
                            if (!t2102) {
                                goto gm_lb163;
                            }
                            void * t2103 = F.l7;
                            void * t2104 = F.l0;
                            void * t2105 = GM_LD(void *, (((uint8_t *)t2104) + 16));
                            void * t2106 = GM_LD(void *, (((uint8_t *)t2105) + 24));
                            uint64_t t2107 = GM_LD(uint64_t, ((((uint8_t *)t2105) + 24) + 8));
                            uint32_t t2108 = F.l228;
                            if ((uintptr_t)t2108 >= (uintptr_t)(t2107)) gm_trap_index((uintptr_t)t2108, t2107, gm_srct8vis9r8b4d9, 673, 135);
                            gm_t88rcucg1b7uk t2109 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t2106) + (uintptr_t)t2108 * 4));
                            uint64_t t2110 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t2103, t2109);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            uint8_t t2111 = (t2110 > ((uint64_t)8ULL));
                            if (!t2111) {
                                goto gm_lb163;
                            }
                            {
                                void * t2112 = F.l0;
                                uint8_t t2113 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t2112, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l229)));
                                if (gm_unw.kind) {
                                    return 1;
                                }
                                if (!t2113) {
                                    goto gm_lb163;
                                }
                            }
                            {
                                void * t2114 = F.l0;
                                uint8_t t2115 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t2114, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l223)));
                                if (gm_unw.kind) {
                                    return 1;
                                }
                                if (!t2115) {
                                    goto gm_lb163;
                                }
                            }
                            {
                                void * t2116 = F.l0;
                                uint8_t t2117 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t2116, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l224)));
                                if (gm_unw.kind) {
                                    return 1;
                                }
                                if (!t2117) {
                                    goto gm_lb163;
                                }
                            }
                            {
                                void * t2118 = F.l0;
                                uint8_t t2119 = (uint8_t)((((uint8_t *)&F.l225))[48] != 0);
                                if (t2119) {
                                    memmove(((uint8_t *)&F.l353), ((uint8_t *)&F.l225), 48);
                                } else {
                                    memmove(((uint8_t *)&F.l353), ((uint8_t *)&F.l223), 48);
                                }
                                uint8_t t2120 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t2118, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l353)));
                                if (gm_unw.kind) {
                                    return 1;
                                }
                                if (!t2120) {
                                    goto gm_lb163;
                                }
                            }
                            void * t2121 = F.l0;
                            uint32_t t2122 = GM_LD(uint32_t, (((uint8_t *)t2121) + 296));
                            F.l234 = t2122;
                            void * t2123 = F.l0;
                            void * t2124 = F.l0;
                            uint32_t t2125 = GM_LD(uint32_t, (((uint8_t *)t2124) + 296));
                            uint32_t r2126; bool o2127 = __builtin_add_overflow(t2125, ((uint32_t)1ULL), &r2126);
                            if (o2127) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 675, 25);
                            uint32_t t2128 = r2126;
                            GM_ST(uint32_t, (((uint8_t *)t2123) + 296), t2128);
                            void * t2129 = F.l0;
                            uint32_t t2130 = F.l234;
                            GM_ST(uint32_t, (((uint8_t *)t2129) + 308), t2130);
                            {
                                void * t2131 = F.l0;
                                void * t2132 = F.l0;
                                uint32_t t2133 = F.l228;
                                uint32_t t2134 = gm_f_lc_slot_3qjtefo(t2132, t2133);
                                void * t2135 = F.l0;
                                uint32_t t2136 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2135, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l229)));
                                if (gm_unw.kind) {
                                    return 1;
                                }
                                void * t2137 = F.l0;
                                uint8_t t2138 = (uint8_t)((((uint8_t *)&F.l225))[48] != 0);
                                if (t2138) {
                                    memmove(((uint8_t *)&F.l354), ((uint8_t *)&F.l225), 48);
                                } else {
                                    memmove(((uint8_t *)&F.l354), ((uint8_t *)&F.l223), 48);
                                }
                                uint32_t t2139 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2137, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l354)));
                                if (gm_unw.kind) {
                                    return 1;
                                }
                                void * t2140 = F.l0;
                                uint32_t t2141 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2140, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l223)));
                                if (gm_unw.kind) {
                                    return 1;
                                }
                                void * t2142 = F.l0;
                                uint32_t t2143 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2142, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l224)));
                                if (gm_unw.kind) {
                                    return 1;
                                }
                                uint8_t t2144 = F.l226;
                                uint64_t t2145 = F.l233;
                                void * t2146 = F.l0;
                                void * t2147 = F.l0;
                                void * t2148 = GM_LD(void *, (((uint8_t *)t2147) + 16));
                                void * t2149 = GM_LD(void *, (((uint8_t *)t2148) + 24));
                                uint64_t t2150 = GM_LD(uint64_t, ((((uint8_t *)t2148) + 24) + 8));
                                uint32_t t2151 = F.l228;
                                if ((uintptr_t)t2151 >= (uintptr_t)(t2150)) gm_trap_index((uintptr_t)t2151, t2150, gm_srct8vis9r8b4d9, 677, 156);
                                gm_t88rcucg1b7uk t2152 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t2149) + (uintptr_t)t2151 * 4));
                                void * t2153 = F.l227;
                                gm_tl874t2atnlh3 t2154 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t2153) + 208));
                                void * t2155 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t2146, t2152, t2154);
                                if (gm_unw.kind) {
                                    return 1;
                                }
                                gm_td7fbab3thbb2 t2156;
                                GM_ST(uint16_t, (uint8_t *)&t2156 + 22, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t2156 + 0), t2134);
                                GM_ST(uint32_t, ((uint8_t *)&t2156 + 4), t2136);
                                GM_ST(uint32_t, ((uint8_t *)&t2156 + 8), t2139);
                                GM_ST(uint32_t, ((uint8_t *)&t2156 + 12), t2141);
                                GM_ST(uint32_t, ((uint8_t *)&t2156 + 16), t2143);
                                GM_ST(uint8_t, ((uint8_t *)&t2156 + 20), ((uint8_t)1));
                                GM_ST(uint8_t, ((uint8_t *)&t2156 + 21), t2144);
                                GM_ST(uint64_t, ((uint8_t *)&t2156 + 24), t2145);
                                GM_ST(void *, ((uint8_t *)&t2156 + 32), t2155);
                                gm_ti9ju7p1cvp3v t2157;
                                GM_ST(uint8_t, (uint8_t *)&t2157 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t2157 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t2157 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t2157 + 48, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t2157 + 0), ((uint8_t)65ULL));
                                GM_ST(gm_td7fbab3thbb2, ((uint8_t *)&t2157 + 8), t2156);
                                gm_b0_1 t2158 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2131, &t2157);
                                if (gm_unw.kind) {
                                    return 1;
                                }
                            }
                            void * t2159 = F.l0;
                            uint32_t t2160 = F.l4;
                            gm_b0_1 t2161 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2159, t2160);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t2162 = F.l0;
                            uint32_t t2163 = F.l234;
                            gm_b0_1 t2164 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2162, t2163);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            F.ret = ((uint64_t)2ULL);
                            return 2;
                        }
gm_lb163:;
                    }
gm_lb162:;
                    goto gm_lb157;
                }
gm_lb158:;
            }
gm_lb157:;
        }
        {
            {
                {
                    {
                        void * t2165 = F.l0;
                        uint8_t t2166 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t2165, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l223)));
                        if (gm_unw.kind) {
                            return 1;
                        }
                        if (!t2166) {
                            goto gm_lb165;
                        }
                    }
                    {
                        void * t2167 = F.l0;
                        uint8_t t2168 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t2167, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l224)));
                        if (gm_unw.kind) {
                            return 1;
                        }
                        if (!t2168) {
                            goto gm_lb165;
                        }
                    }
                    {
                        {
                            uint8_t t2169 = (uint8_t)((((uint8_t *)&F.l225))[48] != 0);
                            if (!t2169) {
                                goto gm_lb167;
                            }
                            {
                                memmove(((uint8_t *)&F.l235), ((uint8_t *)&F.l225), 48);
                            }
                            {
                                void * t2170 = F.l0;
                                uint8_t t2171 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t2170, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l235)));
                                if (gm_unw.kind) {
                                    return 1;
                                }
                                F.l355 = t2171;
                            }
                            goto gm_lb166;
                        }
gm_lb167:;
                        F.l355 = ((uint8_t)1);
                    }
gm_lb166:;
                    uint8_t t2172 = F.l355;
                    if (!t2172) {
                        goto gm_lb165;
                    }
                    {
                        {
                            uint8_t t2173 = (uint8_t)((((uint8_t *)&F.l225))[48] != 0);
                            if (!t2173) {
                                goto gm_lb169;
                            }
                            {
                                memmove(((uint8_t *)&F.l236), ((uint8_t *)&F.l225), 48);
                            }
                            {
                                void * t2174 = F.l0;
                                uint32_t t2175 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2174, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l236)));
                                if (gm_unw.kind) {
                                    return 1;
                                }
                                F.l237 = t2175;
                            }
                            goto gm_lb168;
                        }
gm_lb169:;
                        F.l237 = ((uint32_t)4294967295ULL);
                    }
gm_lb168:;
                    {
                        void * t2176 = F.l0;
                        void * t2177 = F.l0;
                        uint32_t t2178 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2177, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l223)));
                        if (gm_unw.kind) {
                            return 1;
                        }
                        void * t2179 = F.l0;
                        uint32_t t2180 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2179, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l224)));
                        if (gm_unw.kind) {
                            return 1;
                        }
                        uint32_t t2181 = F.l237;
                        uint8_t t2182 = F.l226;
                        void * t2183 = F.l0;
                        void * t2184 = F.l7;
                        void * t2185 = GM_LD(void *, (((uint8_t *)t2184) + 8));
                        void * t2186 = (void *)(((uint8_t *)t2185) + 8);
                        gm_t88rcucg1b7uk t2187 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t2186);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        gm_tl874t2atnlh3 t2188 = F.l6;
                        void * t2189 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t2183, t2187, t2188);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        gm_t6cngq8lhim84 t2190;
                        GM_ST(uint8_t, (uint8_t *)&t2190 + 13, 0);
                        GM_ST(uint16_t, (uint8_t *)&t2190 + 14, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t2190 + 0), t2178);
                        GM_ST(uint32_t, ((uint8_t *)&t2190 + 4), t2180);
                        GM_ST(uint32_t, ((uint8_t *)&t2190 + 8), t2181);
                        GM_ST(uint8_t, ((uint8_t *)&t2190 + 12), t2182);
                        GM_ST(void *, ((uint8_t *)&t2190 + 16), t2189);
                        gm_ti9ju7p1cvp3v t2191;
                        GM_ST(uint8_t, (uint8_t *)&t2191 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t2191 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t2191 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t2191 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t2191 + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&t2191 + 48, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t2191 + 0), ((uint8_t)50ULL));
                        GM_ST(gm_t6cngq8lhim84, ((uint8_t *)&t2191 + 8), t2190);
                        gm_b0_1 t2192 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2176, &t2191);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    void * t2193 = F.l0;
                    uint32_t t2194 = F.l4;
                    uint64_t t2195 = F.l8;
                    uint64_t t2196 = gm_f_lc_end_9c1i3j2((void *)NULL, cx, NULL, t2193, t2194, t2195);
                    if (gm_unw.kind) {
                        return 1;
                    }
                    F.ret = t2196;
                    return 2;
                }
gm_lb165:;
            }
gm_lb164:;
            gm_trqfvmjtt4sij t2197;
            gm_f_list_0202sdh((void *)&t2197, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                return 1;
            }
            F.l238 = t2197;
        }
        {
            void * t2198 = (void *)((uint8_t *)&F.l238);
            gm_b0_1 t2199 = gm_f_push_0pgacsj((void *)NULL, cx, NULL, t2198, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l223)));
            if (gm_unw.kind) {
                return 1;
            }
            void * t2200 = (void *)((uint8_t *)&F.l238);
            gm_b0_1 t2201 = gm_f_push_0pgacsj((void *)NULL, cx, NULL, t2200, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l224)));
            if (gm_unw.kind) {
                return 1;
            }
            {
                {
                    uint8_t t2202 = (uint8_t)((((uint8_t *)&F.l225))[48] != 0);
                    if (!t2202) {
                        goto gm_lb171;
                    }
                    {
                        memmove(((uint8_t *)&F.l239), ((uint8_t *)&F.l225), 48);
                    }
                    {
                        void * t2203 = (void *)((uint8_t *)&F.l238);
                        gm_b0_1 t2204 = gm_f_push_0pgacsj((void *)NULL, cx, NULL, t2203, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l239)));
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    goto gm_lb170;
                }
gm_lb171:;
            }
gm_lb170:;
            void * t2205 = F.l0;
            uint8_t t2206 = F.l226;
            {
                {
                    uint8_t t2207 = (uint8_t)((((uint8_t *)&F.l225))[48] != 0);
                    if (t2207) {
                        goto gm_lb173;
                    }
                    F.l356 = ((uint8_t)0);
                    goto gm_lb172;
                }
gm_lb173:;
                {
                    F.l356 = ((uint8_t)1);
                    goto gm_lb172;
                }
gm_lb174:;
                gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 692, 44);
            }
gm_lb172:;
            uint8_t t2208 = F.l356;
            gm_tqs5p4n2tq19v t2209;
            GM_ST(uint8_t, ((uint8_t *)&t2209 + 0), t2206);
            GM_ST(uint8_t, ((uint8_t *)&t2209 + 1), t2208);
            void * t2210 = F.l0;
            gm_b16_8 t2211 = GM_LD(gm_b16_8, ((uint8_t *)&F.l238));
            gm_b16_8 t2212 = GM_LD(gm_b16_8, ((uint8_t *)&t2211));
            gm_thhc5dhmsi8pk t2213;
            memset(&t2213, 0, sizeof t2213);
            GM_ST(uint8_t, ((uint8_t *)&t2213 + 0), ((uint8_t)14ULL));
            GM_ST(gm_tqs5p4n2tq19v, ((uint8_t *)&t2213 + 8), t2209);
            gm_b16_8 t2214 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t2210, t2212);
            if (gm_unw.kind) {
                return 1;
            }
            void * t2215 = F.l7;
            void * t2216 = GM_LD(void *, (((uint8_t *)t2215) + 8));
            void * t2217 = (void *)(((uint8_t *)t2216) + 8);
            gm_tj2m9dbh1ekv6 t2218;
            GM_ST(uint8_t, (uint8_t *)&t2218 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t2218 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t2218 + 4, 0);
            GM_ST(uint8_t, ((uint8_t *)&t2218 + 0), ((uint8_t)0ULL));
            gm_t88rcucg1b7uk t2219 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t2217);
            if (gm_unw.kind) {
                return 1;
            }
            gm_tl874t2atnlh3 t2220 = F.l6;
            gm_b0_1 t2221 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t2205, &t2213, t2214, t2218, t2219, t2220, ((uint8_t)0));
            if (gm_unw.kind) {
                return 1;
            }
            return 3;
        }
    }
gm_lb156:;
    {
        uint8_t t2222 = GM_LD(uint8_t, (((uint8_t *)&F.l216) + 0));
        uint8_t t2223 = (uint8_t)(t2222 == ((uint8_t)2ULL));
        if (!t2223) {
            goto gm_lb175;
        }
        {
            memmove(((uint8_t *)&F.l240), (((uint8_t *)&F.l216) + 16), 48);
        }
        {
            memmove(((uint8_t *)&F.l241), ((((uint8_t *)&F.l216) + 16) + 48), 56);
        }
        uint8_t t2224 = GM_LD(uint8_t, ((((uint8_t *)&F.l216) + 16) + 104));
        F.l242 = t2224;
        void * t2225 = F.l7;
        uint8_t t2226 = gm_f_fast_23em7sv(t2225);
        uint8_t t2227 = (uint8_t)!t2226;
        if (t2227) {
            void * t2228 = F.l7;
            void * t2229 = GM_LD(void *, (((uint8_t *)t2228) + 8));
            void * t2230 = F.l0;
            void * t2231 = GM_LD(void *, (((uint8_t *)t2230) + 16));
            void * t2232 = (void *)((uint8_t *)&F.l241);
            gm_tkn42u7na3t81 t2233 = gm_f_place_type_5jm3hnm((void *)NULL, cx, NULL, t2229, t2231, t2232);
            if (gm_unw.kind) {
                return 1;
            }
            F.l357 = t2233;
            uint8_t t2234 = (uint8_t)((((uint8_t *)&F.l357))[4] != 0);
            if (t2234) {
                gm_t88rcucg1b7uk t2235 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l357));
                F.l243 = t2235;
            } else {
                void * t2236 = F.l0;
                gm_b16_8 t2237;
                GM_ST(void *, (uint8_t *)&t2237, (void *)(gm_sheokv0g7eanf));
                GM_ST(uintptr_t, (uint8_t *)&t2237 + 8, (uintptr_t)(49));
                gm_thhc5dhmsi8pk t2238;
                memset(&t2238, 0, sizeof t2238);
                GM_ST(uint8_t, ((uint8_t *)&t2238 + 0), ((uint8_t)18ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t2238 + 8), t2237);
                gm_b16_8 t2239 = gm_f_empty_slice_fa4sjvq_2();
                void * t2240 = F.l7;
                void * t2241 = GM_LD(void *, (((uint8_t *)t2240) + 8));
                void * t2242 = (void *)(((uint8_t *)t2241) + 8);
                gm_tj2m9dbh1ekv6 t2243;
                GM_ST(uint8_t, (uint8_t *)&t2243 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t2243 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t2243 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t2243 + 0), ((uint8_t)0ULL));
                gm_t88rcucg1b7uk t2244 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t2242);
                if (gm_unw.kind) {
                    return 1;
                }
                gm_tl874t2atnlh3 t2245 = F.l6;
                gm_b0_1 t2246 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t2236, &t2238, t2239, t2243, t2244, t2245, ((uint8_t)0));
                if (gm_unw.kind) {
                    return 1;
                }
                void * t2247 = F.l0;
                uint32_t t2248 = F.l4;
                uint64_t t2249 = F.l8;
                uint64_t t2250 = gm_f_lc_end_9c1i3j2((void *)NULL, cx, NULL, t2247, t2248, t2249);
                if (gm_unw.kind) {
                    return 1;
                }
                F.ret = t2250;
                return 2;
            }
            {
                void * t2251 = F.l0;
                void * t2252 = F.l0;
                uint32_t t2253 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2252, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l240)));
                if (gm_unw.kind) {
                    return 1;
                }
                gm_tcc1rq4n1avb2 t2254;
                GM_ST(uint32_t, ((uint8_t *)&t2254 + 0), t2253);
                GM_ST(uint32_t, ((uint8_t *)&t2254 + 4), ((uint32_t)0ULL));
                gm_ti9ju7p1cvp3v t2255;
                memset(&t2255, 0, sizeof t2255);
                GM_ST(uint8_t, ((uint8_t *)&t2255 + 0), ((uint8_t)36ULL));
                GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t2255 + 8), t2254);
                uint32_t t2256 = gm_f_lc_jump_uiil7sq((void *)NULL, cx, NULL, t2251, &t2255);
                if (gm_unw.kind) {
                    return 1;
                }
                F.l244 = t2256;
            }
            void * t2257 = F.l0;
            void * t2258 = F.l7;
            gm_t88rcucg1b7uk t2259 = F.l243;
            uint64_t t2260 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t2258, t2259);
            if (gm_unw.kind) {
                return 1;
            }
            uint32_t t2261 = gm_f_lc_scratch_38h6rev(t2257, t2260);
            F.l245 = t2261;
            {
                void * t2262 = F.l0;
                uint32_t t2263 = F.l245;
                void * t2264 = F.l7;
                gm_t88rcucg1b7uk t2265 = F.l243;
                gm_tlg23kb3oj23s t2266 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l241));
                uint64_t t2267 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t2264, t2265);
                if (gm_unw.kind) {
                    return 1;
                }
                gm_tl874t2atnlh3 t2268 = F.l6;
                gm_b0_1 t2269 = gm_f_lc_get_puerdfi((void *)NULL, cx, NULL, t2262, t2263, &t2266, t2267, t2268);
                if (gm_unw.kind) {
                    return 1;
                }
            }
            {
                void * t2270 = F.l0;
                uint32_t t2271 = F.l245;
                gm_t88rcucg1b7uk t2272 = F.l243;
                uint8_t t2273 = F.l242;
                void * t2274 = F.l0;
                gm_t88rcucg1b7uk t2275 = F.l243;
                gm_tl874t2atnlh3 t2276 = F.l6;
                void * t2277 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t2274, t2275, t2276);
                if (gm_unw.kind) {
                    return 1;
                }
                gm_tpbd74u9dfumj t2278;
                GM_ST(uint8_t, (uint8_t *)&t2278 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t2278 + 10, 0);
                GM_ST(uint32_t, (uint8_t *)&t2278 + 12, 0);
                GM_ST(uint32_t, ((uint8_t *)&t2278 + 0), t2271);
                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t2278 + 4), t2272);
                GM_ST(uint8_t, ((uint8_t *)&t2278 + 8), t2273);
                GM_ST(void *, ((uint8_t *)&t2278 + 16), t2277);
                gm_ti9ju7p1cvp3v t2279;
                GM_ST(uint8_t, (uint8_t *)&t2279 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t2279 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t2279 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t2279 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t2279 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t2279 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t2279 + 0), ((uint8_t)53ULL));
                GM_ST(gm_tpbd74u9dfumj, ((uint8_t *)&t2279 + 8), t2278);
                gm_b0_1 t2280 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2270, &t2279);
                if (gm_unw.kind) {
                    return 1;
                }
            }
            void * t2281 = F.l0;
            uint32_t t2282 = F.l244;
            void * t2283 = F.l0;
            uint32_t t2284 = gm_f_lc_here_ncattc7(t2283);
            gm_f_lc_patch_j7grjv5(t2281, t2282, t2284);
        }
        return 3;
    }
gm_lb175:;
    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 655, 23);
    return 0;
#undef F
}
inline __attribute__((aligned(4))) uint32_t gm_f_arg_at_q821du9(gm_t9rfq1ocel0om a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_arg_at_q821du9 F;
    gm_t9rfq1ocel0om gm_l0; /* a */
    uint32_t gm_l1; /* at */
    uint32_t gm_l2; /* r */
    GM_STACK_CHECK_SHALLOW(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint32_t gm_l3;
    {
        {
            uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)1ULL));
            if (!t6) {
                goto gm_lb2;
            }
            uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
            gm_l1 = t7;
            uint32_t t8 = gm_l1;
            gm_l3 = t8;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l0) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb3;
            }
            uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)&gm_l0) + 4));
            gm_l2 = t11;
            uint32_t t12 = gm_l2;
            uint32_t r13; bool o14 = __builtin_mul_overflow(t12, ((uint32_t)8ULL), &r13);
            if (o14) gm_trap("integer overflow in `*`", gm_srct8vis9r8b4d9, 148, 16);
            uint32_t t15 = r13;
            gm_l3 = t15;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 146, 32);
    }
gm_lb1:;
    uint32_t t16 = gm_l3;
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_lc_agg_offsets_s9i7a77(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint64_t a2) {
    struct gm_fr_lc_agg_offsets_s9i7a77 F;
    void * gm_l0; /* c */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint64_t gm_l2; /* n */
    void * gm_l3; /* m */
    gm_t88rcucg1b7uk gm_l5; /* elem */
    uint64_t gm_l6; /* esz */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* k */
    uint64_t gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_b16_8 gm_l12; /* offs */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* k */
    GM_STACK_CHECK(&F, 685u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l16;
    uint8_t gm_l17;
    gm_th2lqbo77pvsc gm_l18;
    uint64_t gm_l19;
    void * t23 = gm_l0;
    void * t24 = GM_LD(void *, ((uint8_t *)t23));
    gm_l3 = t24;
    {
        gm_trqfvmjtt4sij t25;
        gm_f_list_kl0t9m0((void *)&t25, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t25;
    }
    {
        void * t26 = gm_l3;
        gm_t88rcucg1b7uk t27 = gm_l1;
        gm_f_kind_htv6093((void *)&gm_l16, t26, GM_CONV(gm_csguankko4lmhd, t27));
    }
    {
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)11ULL));
            if (!t29) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t30 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l16) + 8) + 8));
            gm_l5 = t30;
            void * t31 = gm_l3;
            gm_t88rcucg1b7uk t32 = gm_l5;
            uint64_t t33 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t31, t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t33;
            gm_l8 = ((uint64_t)0ULL);
            uint64_t t34 = gm_l2;
            gm_l7 = t34;
            {
                for (;;) {
                    uint64_t t35 = gm_l8;
                    uint64_t t36 = gm_l7;
                    uint8_t t37 = (t35 < t36);
                    if (!t37) {
                        goto gm_lb3;
                    }
                    {
                        {
                            {
                                uint64_t t38 = gm_l8;
                                gm_l9 = t38;
                                void * t39 = (void *)((uint8_t *)&F.l4);
                                uint64_t t40 = gm_l9;
                                uint64_t t41 = (uint64_t)t40;
                                uint64_t t42 = gm_l6;
                                uint64_t r43; bool o44 = __builtin_mul_overflow(t41, t42, &r43);
                                if (o44) gm_trap("integer overflow in `*`", gm_srct8vis9r8b4d9, 1078, 38);
                                uint64_t t45 = r43;
                                gm_b0_1 t46 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t39, t45);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 1078, 13);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t47 = gm_l8;
                    uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
                    gm_l8 = t48;
                }
            }
gm_lb3:;
            gm_b16_8 t49 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
            F.ret = t49;
            goto gm_fret;
        }
gm_lb2:;
        {
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 1075, 5);
    }
gm_lb1:;
    {
        void * t50 = gm_l3;
        void * t51 = GM_LD(void *, (((uint8_t *)t50) + 8));
        gm_t88rcucg1b7uk t52 = gm_l1;
        gm_f_c_union_fields_btdvc8b((void *)&gm_l18, t51, GM_CONV(gm_csguankko4lmhd, t52));
    }
    {
        {
            uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l18))[16] != 0);
            if (t53) {
                goto gm_lb10;
            }
            gm_l17 = ((uint8_t)0);
            goto gm_lb9;
        }
gm_lb10:;
        {
            gm_l17 = ((uint8_t)1);
            goto gm_lb9;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 1083, 8);
    }
gm_lb9:;
    uint8_t t54 = gm_l17;
    if (t54) {
        gm_l11 = ((uint64_t)0ULL);
        uint64_t t55 = gm_l2;
        gm_l10 = t55;
        {
            for (;;) {
                uint64_t t56 = gm_l11;
                uint64_t t57 = gm_l10;
                uint8_t t58 = (t56 < t57);
                if (!t58) {
                    goto gm_lb12;
                }
                {
                    {
                        {
                            void * t59 = (void *)((uint8_t *)&F.l4);
                            gm_b0_1 t60 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t59, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb15;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 1084, 9);
                    }
gm_lb15:;
                }
gm_lb14:;
                uint64_t t61 = gm_l11;
                uint64_t t62 = (uint64_t)((uint64_t)t61 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t62;
            }
        }
gm_lb12:;
        gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
        F.ret = t63;
        goto gm_fret;
    }
    void * t64 = gm_l3;
    gm_t88rcucg1b7uk t65 = gm_l1;
    gm_b16_8 t66 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t64, t65);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = t66;
    gm_l14 = ((uint64_t)0ULL);
    uint64_t t67 = gm_l2;
    gm_l13 = t67;
    {
        for (;;) {
            uint64_t t68 = gm_l14;
            uint64_t t69 = gm_l13;
            uint8_t t70 = (t68 < t69);
            if (!t70) {
                goto gm_lb17;
            }
            {
                {
                    {
                        uint64_t t71 = gm_l14;
                        gm_l15 = t71;
                        void * t72 = (void *)((uint8_t *)&F.l4);
                        uint64_t t73 = gm_l15;
                        uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                        uint8_t t75 = (t73 < t74);
                        if (t75) {
                            void * t76 = GM_LD(void *, ((uint8_t *)&gm_l12));
                            uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            uint64_t t78 = gm_l15;
                            uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)t76) + (uintptr_t)t78 * 8));
                            gm_l19 = t79;
                        } else {
                            gm_l19 = ((uint64_t)0ULL);
                        }
                        uint64_t t80 = gm_l19;
                        gm_b0_1 t81 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t72, t80);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb20;
                    }
gm_lb21:;
                    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 1088, 5);
                }
gm_lb20:;
            }
gm_lb19:;
            uint64_t t82 = gm_l14;
            uint64_t t83 = (uint64_t)((uint64_t)t82 + (uint64_t)((uint64_t)1ULL));
            gm_l14 = t83;
        }
    }
gm_lb17:;
    gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
    F.ret = t84;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_aggregate_isjdjq0(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, uint32_t a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5, void * a6) {
    struct gm_fr_lc_aggregate_isjdjq0 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* i */
    uint32_t gm_l3; /* d */
    gm_b16_8 gm_l4; /* items */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* taken */
    void * gm_l7; /* m */
    gm_t88rcucg1b7uk gm_l8; /* t */
    gm_b16_8 gm_l9; /* offs */
    uint32_t gm_l10; /* at */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* k */
    uint32_t gm_l15; /* o */
    uint32_t gm_l16; /* n */
    gm_t9rfq1ocel0om gm_l17; /* a */
    GM_STACK_CHECK(&F, 1070u);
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
    uint8_t gm_l18;
    uint8_t gm_l19;
    gm_tkn42u7na3t81 gm_l20;
    gm_thivo2lj047sa gm_l21;
    void * t10 = gm_l0;
    void * t11 = GM_LD(void *, ((uint8_t *)t10));
    gm_l7 = t11;
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, (((uint8_t *)t12) + 16));
    void * t14 = GM_LD(void *, (((uint8_t *)t13) + 24));
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t13) + 24) + 8));
    uint32_t t16 = gm_l3;
    if ((uintptr_t)t16 >= (uintptr_t)(t15)) gm_trap_index((uintptr_t)t16, t15, gm_srct8vis9r8b4d9, 1050, 10);
    gm_t88rcucg1b7uk t17 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t14) + (uintptr_t)t16 * 4));
    gm_l8 = t17;
    void * t18 = gm_l7;
    gm_t88rcucg1b7uk t19 = gm_l8;
    uint64_t t20 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t18, t19);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t21 = ((t20 == ((uint64_t)0ULL)));
    if (t21) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t22 = gm_l0;
    gm_t88rcucg1b7uk t23 = gm_l8;
    uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
    gm_b16_8 t25 = gm_f_lc_agg_offsets_s9i7a77((void *)NULL, cx, NULL, t22, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t25;
    void * t26 = gm_l7;
    gm_t88rcucg1b7uk t27 = gm_l8;
    uint64_t t28 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t26, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint8_t t29 = (t28 <= ((uint64_t)8ULL));
    if (t29) {
        gm_l18 = ((uint8_t)1);
    } else {
        void * t30 = gm_l7;
        gm_t88rcucg1b7uk t31 = gm_l8;
        gm_tkn42u7na3t81 t32 = gm_f_bits_struct_ty_22ue20s(t30, GM_CONV(gm_csguankko4lmhd, t31));
        gm_l20 = t32;
        {
            {
                uint8_t t33 = (uint8_t)((((uint8_t *)&gm_l20))[4] != 0);
                if (t33) {
                    goto gm_lb2;
                }
                gm_l19 = ((uint8_t)0);
                goto gm_lb1;
            }
gm_lb2:;
            {
                gm_l19 = ((uint8_t)1);
                goto gm_lb1;
            }
gm_lb3:;
            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 1053, 26);
        }
gm_lb1:;
        uint8_t t34 = gm_l19;
        gm_l18 = t34;
    }
    uint8_t t35 = gm_l18;
    if (t35) {
        void * t36 = gm_l0;
        gm_b16_8 t37 = gm_l9;
        gm_b16_8 t38 = gm_l1;
        uint64_t t39 = gm_l2;
        uint32_t t40 = gm_l3;
        void * t41 = gm_l0;
        gm_b16_8 t42 = gm_l4;
        gm_thhc5dhmsi8pk t43;
        memset(&t43, 0, sizeof t43);
        GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)5ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t43 + 8), t37);
        gm_b16_8 t44 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t41, t42);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t45 = gm_l5;
        void * t46 = gm_l6;
        gm_b0_1 t47 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t36, &t43, t38, t39, t40, t44, t45, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    void * t48 = gm_l0;
    uint32_t t49 = gm_l3;
    uint32_t t50 = gm_f_lc_slot_3qjtefo(t48, t49);
    gm_l10 = t50;
    gm_b16_8 t51 = gm_l4;
    gm_l11 = t51;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t52 = gm_l12;
            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t54 = (t52 < t53);
            if (!t54) {
                goto gm_lb4;
            }
            {
                {
                    uint64_t t55 = gm_l12;
                    void * t56 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t58 = gm_l12;
                    gm_t7b7esi3n9r90 t59 = GM_LD(gm_t7b7esi3n9r90, (((uint8_t *)t56) + (uintptr_t)t58 * 48));
                    GM_ST(uint64_t, (uint8_t *)&gm_l21 + 8, 0);
                    GM_ST(uint64_t, ((uint8_t *)&gm_l21 + 0), t55);
                    GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&gm_l21 + 16), t59);
                }
                {
                    {
                        uint64_t t60 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                        gm_l13 = t60;
                        {
                            memmove(((uint8_t *)&F.l14), (((uint8_t *)&gm_l21) + 16), 48);
                        }
                        uint32_t t61 = gm_l10;
                        void * t62 = GM_LD(void *, ((uint8_t *)&gm_l9));
                        uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                        uint64_t t64 = gm_l13;
                        if ((uintptr_t)t64 >= (uintptr_t)(t63)) gm_trap_index((uintptr_t)t64, t63, gm_srct8vis9r8b4d9, 1059, 19);
                        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)t62) + (uintptr_t)t64 * 8));
                        if (!((uint64_t)(t65) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 1059, 19);
                        uint32_t t66 = (uint32_t)t65;
                        uint32_t r67; bool o68 = __builtin_add_overflow(t61, t66, &r67);
                        if (o68) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 1059, 14);
                        uint32_t t69 = r67;
                        gm_l15 = t69;
                        {
                            void * t70 = gm_l7;
                            void * t71 = gm_l0;
                            void * t72 = GM_LD(void *, (((uint8_t *)t71) + 16));
                            gm_t88rcucg1b7uk t73 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t72, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l14))));
                            uint64_t t74 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t70, t73);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (!((uint64_t)(t74) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 1060, 14);
                            uint32_t t75 = (uint32_t)t74;
                            gm_l16 = t75;
                        }
                        uint32_t t76 = gm_l16;
                        uint8_t t77 = ((t76 == ((uint32_t)0ULL)));
                        if (t77) {
                            goto gm_lb6;
                        }
                        {
                            void * t78 = gm_l0;
                            uint8_t t79 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t78, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l14)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (t79) {
                                void * t80 = gm_l0;
                                uint32_t t81 = gm_l15;
                                uint32_t t82 = gm_l16;
                                void * t83 = gm_l0;
                                uint32_t t84 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t83, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l14)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t85;
                                GM_ST(uint32_t, ((uint8_t *)&t85 + 0), t81);
                                GM_ST(uint32_t, ((uint8_t *)&t85 + 4), t82);
                                GM_ST(uint32_t, ((uint8_t *)&t85 + 8), t84);
                                gm_ti9ju7p1cvp3v t86;
                                memset(&t86, 0, sizeof t86);
                                GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)62ULL));
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t86 + 8), t85);
                                gm_b0_1 t87 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t80, &t86);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                {
                                    void * t88 = gm_l0;
                                    gm_t9rfq1ocel0om t89 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t88, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l14)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l17 = t89;
                                }
                                {
                                    void * t90 = gm_l0;
                                    uint32_t t91 = gm_l15;
                                    gm_t9rfq1ocel0om t92 = gm_l17;
                                    uint32_t t93 = gm_f_arg_at_q821du9(t92);
                                    uint32_t t94 = gm_l16;
                                    gm_tl874t2atnlh3 t95;
                                    GM_ST(uint32_t, ((uint8_t *)&t95 + 0), t91);
                                    GM_ST(uint32_t, ((uint8_t *)&t95 + 4), t93);
                                    GM_ST(uint32_t, ((uint8_t *)&t95 + 8), t94);
                                    gm_ti9ju7p1cvp3v t96;
                                    memset(&t96, 0, sizeof t96);
                                    GM_ST(uint8_t, ((uint8_t *)&t96 + 0), ((uint8_t)60ULL));
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t96 + 8), t95);
                                    gm_b0_1 t97 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t90, &t96);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                            }
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 1058, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t98 = gm_l12;
            uint64_t t99 = (uint64_t)((uint64_t)t98 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t99;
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
inline __attribute__((aligned(4))) uint32_t gm_f_lc_alloc_82anfem(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_lc_alloc_82anfem F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* r */
    uint32_t gm_l2; /* r */
    GM_STACK_CHECK_SHALLOW(&F, 150u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9805qtonbsag gm_l3;
    {
        {
            void * t4 = gm_l0;
            void * t5 = (void *)(((uint8_t *)t4) + 152);
            gm_t9805qtonbsag t6 = gm_f_pop_570g79n(t5);
            gm_l3 = t6;
            uint8_t t7 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
            gm_l1 = t8;
            uint32_t t9 = gm_l1;
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t10 = gm_l0;
    uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)t10) + 192));
    gm_l2 = t11;
    void * t12 = gm_l0;
    void * t13 = gm_l0;
    uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)t13) + 192));
    uint32_t r15; bool o16 = __builtin_add_overflow(t14, ((uint32_t)1ULL), &r15);
    if (o16) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 36, 5);
    uint32_t t17 = r15;
    GM_ST(uint32_t, (((uint8_t *)t12) + 192), t17);
    void * t18 = gm_l0;
    uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t18) + 192));
    void * t20 = gm_l0;
    uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t20) + 196));
    uint8_t t22 = (t19 > t21);
    if (t22) {
        void * t23 = gm_l0;
        void * t24 = gm_l0;
        uint32_t t25 = GM_LD(uint32_t, (((uint8_t *)t24) + 192));
        GM_ST(uint32_t, (((uint8_t *)t23) + 196), t25);
    }
    uint32_t t26 = gm_l2;
    F.ret = t26;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9rfq1ocel0om gm_f_lc_arg_b9sli5p(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_lc_arg_b9sli5p F;
    void * gm_l0; /* c */
    void * gm_l2; /* m */
    uint32_t gm_l3; /* t */
    uint64_t gm_l4; /* n */
    gm_t88rcucg1b7uk gm_l5; /* ty */
    gm_t88rcucg1b7uk gm_l6; /* ty */
    uint64_t gm_l7; /* n */
    uint32_t gm_l8; /* at */
    gm_t88rcucg1b7uk gm_l9; /* ty */
    unsigned __int128 gm_l10; /* bits */
    uint64_t gm_l11; /* n */
    uint32_t gm_l12; /* at */
    gm_b16_8 gm_l13; /* b */
    GM_STACK_CHECK(&F, 1043u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_t9rfq1ocel0om gm_l14;
    uint8_t gm_l15;
    void * t8 = gm_l0;
    void * t9 = GM_LD(void *, ((uint8_t *)t8));
    gm_l2 = t9;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
            gm_l3 = t12;
            void * t13 = gm_l2;
            void * t14 = gm_l0;
            void * t15 = GM_LD(void *, (((uint8_t *)t14) + 16));
            void * t16 = GM_LD(void *, (((uint8_t *)t15) + 24));
            uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 24) + 8));
            uint32_t t18 = gm_l3;
            if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srct8vis9r8b4d9, 92, 25);
            gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
            uint64_t t20 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t13, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t20;
            uint64_t t21 = gm_l4;
            uint8_t t22 = ((t21 == ((uint64_t)0ULL)));
            if (t22) {
                gm_tcc1rq4n1avb2 t23;
                GM_ST(uint32_t, ((uint8_t *)&t23 + 0), ((uint32_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t23 + 4), ((uint32_t)0ULL));
                gm_t9rfq1ocel0om t24;
                GM_ST(uint8_t, (uint8_t *)&t24 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t24 + 2, 0);
                GM_ST(uint8_t, ((uint8_t *)&t24 + 0), ((uint8_t)1ULL));
                GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t24 + 4), t23);
                F.ret = t24;
                goto gm_fret;
            }
            uint64_t t25 = gm_l4;
            uint8_t t26 = (t25 <= ((uint64_t)8ULL));
            if (t26) {
                void * t27 = gm_l0;
                void * t28 = gm_l0;
                void * t29 = GM_LD(void *, (((uint8_t *)t28) + 64));
                uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 64) + 8));
                uint32_t t31 = gm_l3;
                if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srct8vis9r8b4d9, 94, 48);
                uint32_t t32 = GM_LD(uint32_t, (((uint8_t *)t29) + (uintptr_t)t31 * 4));
                uint64_t t33 = gm_l4;
                gm_t9rfq1ocel0om t34 = gm_f_lc_word_bytes_9co1bu3((void *)NULL, cx, NULL, t27, t32, t33);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t34;
                goto gm_fret;
            }
            void * t35 = gm_l0;
            uint32_t t36 = gm_l3;
            uint32_t t37 = gm_f_lc_slot_3qjtefo(t35, t36);
            uint64_t t38 = gm_l4;
            if (!((uint64_t)(t38) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 95, 33);
            uint32_t t39 = (uint32_t)t38;
            gm_tcc1rq4n1avb2 t40;
            GM_ST(uint32_t, ((uint8_t *)&t40 + 0), t37);
            GM_ST(uint32_t, ((uint8_t *)&t40 + 4), t39);
            gm_t9rfq1ocel0om t41;
            GM_ST(uint8_t, (uint8_t *)&t41 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t41 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t41 + 4), t40);
            gm_l14 = t41;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)1ULL));
            if (!t43) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t44 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l1) + 16));
            gm_l5 = t44;
            void * t45 = gm_l0;
            void * t46 = gm_l0;
            uint32_t t47 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t46, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l1)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t48 = gm_l2;
            gm_t88rcucg1b7uk t49 = gm_l5;
            uint64_t t50 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t48, t49);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9rfq1ocel0om t51 = gm_f_lc_word_bytes_9co1bu3((void *)NULL, cx, NULL, t45, t47, t50);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l14 = t51;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)3ULL));
            if (!t53) {
                goto gm_lb4;
            }
            gm_tcc1rq4n1avb2 t54;
            GM_ST(uint32_t, ((uint8_t *)&t54 + 0), ((uint32_t)0ULL));
            GM_ST(uint32_t, ((uint8_t *)&t54 + 4), ((uint32_t)0ULL));
            gm_t9rfq1ocel0om t55;
            GM_ST(uint8_t, (uint8_t *)&t55 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t55 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t55 + 4), t54);
            gm_l14 = t55;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)4ULL));
            if (!t57) {
                goto gm_lb5;
            }
            gm_t88rcucg1b7uk t58 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l1) + 16));
            gm_l6 = t58;
            void * t59 = gm_l2;
            gm_t88rcucg1b7uk t60 = gm_l6;
            uint64_t t61 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t59, t60);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t61;
            uint64_t t62 = gm_l7;
            uint8_t t63 = (t62 <= ((uint64_t)8ULL));
            if (t63) {
                void * t64 = gm_l0;
                void * t65 = gm_l0;
                uint32_t t66 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t65, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint64_t t67 = gm_l7;
                gm_t9rfq1ocel0om t68 = gm_f_lc_word_bytes_9co1bu3((void *)NULL, cx, NULL, t64, t66, t67);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t68;
                goto gm_fret;
            }
            void * t69 = gm_l0;
            uint64_t t70 = gm_l7;
            uint32_t t71 = gm_f_lc_scratch_38h6rev(t69, t70);
            gm_l8 = t71;
            void * t72 = gm_l0;
            void * t73 = gm_l2;
            gm_t9qkh0rsooc8d t74 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t73) + 16));
            uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&t74) + 0));
            uint8_t t76 = (uint8_t)((t75 == ((uint8_t)0ULL)));
            gm_t9qkh0rsooc8d t77;
            GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)0ULL));
            if (t76) {
                gm_l15 = ((uint8_t)170ULL);
            } else {
                gm_l15 = ((uint8_t)0ULL);
            }
            uint8_t t78 = gm_l15;
            gm_thhc5dhmsi8pk t79;
            memset(&t79, 0, sizeof t79);
            GM_ST(uint8_t, ((uint8_t *)&t79 + 0), ((uint8_t)9ULL));
            GM_ST(uint8_t, ((uint8_t *)&t79 + 8), t78);
            gm_b16_8 t80 = gm_f_empty_slice_fa4sjvq_2();
            uint32_t t81 = gm_l8;
            gm_t88rcucg1b7uk t82 = gm_l6;
            gm_tl874t2atnlh3 t83 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
            gm_tj2m9dbh1ekv6 t84;
            GM_ST(uint8_t, (uint8_t *)&t84 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t84 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)2ULL));
            GM_ST(uint32_t, ((uint8_t *)&t84 + 4), t81);
            gm_b0_1 t85 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t72, &t79, t80, t84, t82, t83, ((uint8_t)0));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t86 = gm_l8;
            uint64_t t87 = gm_l7;
            if (!((uint64_t)(t87) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 104, 23);
            uint32_t t88 = (uint32_t)t87;
            gm_tcc1rq4n1avb2 t89;
            GM_ST(uint32_t, ((uint8_t *)&t89 + 0), t86);
            GM_ST(uint32_t, ((uint8_t *)&t89 + 4), t88);
            gm_t9rfq1ocel0om t90;
            GM_ST(uint8_t, (uint8_t *)&t90 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t90 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t90 + 4), t89);
            gm_l14 = t90;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t92 = (uint8_t)(t91 == ((uint8_t)2ULL));
            if (!t92) {
                goto gm_lb6;
            }
            gm_t88rcucg1b7uk t93 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l1) + 16));
            gm_l9 = t93;
            unsigned __int128 t94 = GM_LD(unsigned __int128, ((((uint8_t *)&F.l1) + 16) + 16));
            gm_l10 = t94;
            void * t95 = gm_l2;
            gm_t88rcucg1b7uk t96 = gm_l9;
            uint64_t t97 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t95, t96);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t97;
            void * t98 = gm_l0;
            uint64_t t99 = gm_l11;
            uint32_t t100 = gm_f_lc_scratch_38h6rev(t98, t99);
            gm_l12 = t100;
            {
                uint64_t t101 = gm_l11;
                uint64_t t102 = gm_f_us_cuv01fp(t101);
                gm_b16_8 t103 = gm_f_make_fill_jpvm0kc((void *)NULL, cx, NULL, t102, ((uint8_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kslsh94l2c8)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t103;
            }
            void * t104 = gm_l2;
            gm_b16_8 t105 = gm_l13;
            unsigned __int128 t106 = gm_l10;
            gm_f_put_uint_cddin99(t104, t105, t106);
            {
                void * t107 = gm_l0;
                uint32_t t108 = gm_l12;
                gm_b16_8 t109 = gm_l13;
                gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                gm_tiilmfd16v3fc t111;
                GM_ST(uint32_t, (uint8_t *)&t111 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t111 + 0), t108);
                GM_ST(gm_b16_8, ((uint8_t *)&t111 + 8), t110);
                gm_ti9ju7p1cvp3v t112;
                GM_ST(uint8_t, (uint8_t *)&t112 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t112 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t112 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t112 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t112 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t112 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t112 + 0), ((uint8_t)63ULL));
                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t112 + 8), t111);
                gm_b0_1 t113 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t107, &t112);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint32_t t114 = gm_l12;
            uint64_t t115 = gm_l11;
            if (!((uint64_t)(t115) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 112, 23);
            uint32_t t116 = (uint32_t)t115;
            gm_tcc1rq4n1avb2 t117;
            GM_ST(uint32_t, ((uint8_t *)&t117 + 0), t114);
            GM_ST(uint32_t, ((uint8_t *)&t117 + 4), t116);
            gm_t9rfq1ocel0om t118;
            GM_ST(uint8_t, (uint8_t *)&t118 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t118 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)1ULL));
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t118 + 4), t117);
            gm_l14 = t118;
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 90, 5);
    }
gm_lb1:;
    gm_t9rfq1ocel0om t119 = gm_l14;
    F.ret = t119;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lc_args_nt5nnkk(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_args_nt5nnkk F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* vs */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 237u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t7;
    gm_f_list_6oos54v_2((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t7;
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
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t12) + (uintptr_t)t14 * 48), 48);
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l2);
                            void * t16 = gm_l0;
                            gm_t9rfq1ocel0om t17 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t16, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t18 = gm_f_push_jis5lhu_2((void *)NULL, cx, NULL, t15, t17);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 134, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t19 = gm_l4;
            uint64_t t20 = (uint64_t)((uint64_t)t19 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t20;
        }
    }
gm_lb1:;
    gm_b16_8 t21 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
    F.ret = t21;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b16_8 gm_f_lc_args_of_m1908ir(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9rfq1ocel0om a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lc_builtin_c96sclp(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2, gm_t9805qtonbsag a3, gm_t15hmfia7l7vj a4, gm_b16_8 a5, gm_tl874t2atnlh3 a6, void * a7) {
    struct gm_fr_lc_builtin_c96sclp F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* insts */
    uint64_t gm_l2; /* i */
    gm_t9805qtonbsag gm_l3; /* d */
    gm_t15hmfia7l7vj gm_l4; /* b */
    gm_b16_8 gm_l5; /* args */
    gm_tl874t2atnlh3 gm_l6; /* span */
    void * gm_l7; /* taken */
    void * gm_l8; /* m */
    void * gm_l9; /* next */
    uint32_t gm_l10; /* x */
    gm_t88rcucg1b7uk gm_l11; /* rt */
    gm_tj2m9dbh1ekv6 gm_l12; /* dst */
    uint32_t gm_l13; /* dt */
    uint32_t gm_l14; /* rv */
    gm_t9805qtonbsag gm_l15; /* r */
    uint64_t gm_l16; /* al */
    gm_ttovhfee8mf28 gm_l17; /* info */
    gm_t9rfq1ocel0om gm_l18; /* a */
    gm_t9805qtonbsag gm_l19; /* r */
    gm_tg5lql6itufk7 gm_l20; /* t0 */
    gm_tg5lql6itufk7 gm_l21; /* to */
    gm_ttovhfee8mf28 gm_l22; /* from */
    gm_ttovhfee8mf28 gm_l23; /* tw */
    uint32_t gm_l24; /* rv */
    gm_t9805qtonbsag gm_l25; /* r */
    gm_ttovhfee8mf28 gm_l26; /* from */
    uint32_t gm_l27; /* rv */
    gm_t9805qtonbsag gm_l28; /* r */
    uint8_t gm_l29; /* rot */
    gm_ttovhfee8mf28 gm_l30; /* s */
    uint8_t gm_l31; /* hash */
    gm_ttovhfee8mf28 gm_l32; /* t */
    uint32_t gm_l33; /* ra */
    uint32_t gm_l34; /* rb */
    gm_t9805qtonbsag gm_l35; /* r */
    gm_ttovhfee8mf28 gm_l36; /* t */
    uint32_t gm_l37; /* ra */
    gm_t9805qtonbsag gm_l38; /* r */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    gm_tj2m9dbh1ekv6 gm_l43; /* dst */
    void * gm_l44; /* n */
    GM_STACK_CHECK(&F, 4172u);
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
    gm_l7 = a7;
    uint8_t gm_l45;
    gm_tg5lql6itufk7 gm_l46;
    gm_tg5lql6itufk7 gm_l47;
    uint8_t gm_l48;
    uint8_t gm_l49;
    uint8_t gm_l50;
    uint8_t gm_l51;
    uint8_t gm_l52;
    uint8_t gm_l53;
    uint8_t gm_l54;
    uint8_t gm_l55;
    gm_tg5lql6itufk7 gm_l56;
    uint8_t gm_l57;
    {
        void * t56 = gm_l0;
        void * t57 = GM_LD(void *, ((uint8_t *)t56));
        gm_l8 = t57;
        uint64_t t58 = gm_l2;
        uint64_t r59; bool o60 = __builtin_add_overflow(t58, ((uint64_t)1ULL), &r59);
        if (o60) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 953, 33);
        uint64_t t61 = r59;
        uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
        uint8_t t63 = (t61 < t62);
        if (t63) {
            void * t64 = GM_LD(void *, ((uint8_t *)&gm_l1));
            uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint64_t t66 = gm_l2;
            uint64_t r67; bool o68 = __builtin_add_overflow(t66, ((uint64_t)1ULL), &r67);
            if (o68) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 953, 61);
            uint64_t t69 = r67;
            if ((uintptr_t)t69 >= (uintptr_t)(t65)) gm_trap_index((uintptr_t)t69, t65, gm_srct8vis9r8b4d9, 953, 55);
            void * t70 = (void *)(((uint8_t *)t64) + (uintptr_t)t69 * 224);
            gm_l9 = t70;
        } else {
            gm_l9 = ((void *)0);
        }
        {
            {
                uint8_t t71 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
                if (!t71) {
                    goto gm_lb2;
                }
                uint32_t t72 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                gm_l10 = t72;
                void * t73 = gm_l0;
                void * t74 = GM_LD(void *, (((uint8_t *)t73) + 16));
                void * t75 = GM_LD(void *, (((uint8_t *)t74) + 24));
                uint64_t t76 = GM_LD(uint64_t, ((((uint8_t *)t74) + 24) + 8));
                uint32_t t77 = gm_l10;
                if ((uintptr_t)t77 >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)t77, t76, gm_srct8vis9r8b4d9, 954, 27);
                gm_t88rcucg1b7uk t78 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t75) + (uintptr_t)t77 * 4));
                gm_l11 = t78;
                goto gm_lb1;
            }
gm_lb2:;
            void * t79 = gm_l8;
            void * t80 = GM_LD(void *, (((uint8_t *)t79) + 8));
            void * t81 = (void *)(((uint8_t *)t80) + 8);
            gm_t88rcucg1b7uk t82 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t81);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l11 = t82;
        }
gm_lb1:;
        {
            {
                {
                    {
                        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                        uint8_t t84 = (uint8_t)(t83 == ((uint8_t)90ULL));
                        if (!t84) {
                            goto gm_lb6;
                        }
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                        uint8_t t86 = (uint8_t)(t85 == ((uint8_t)88ULL));
                        if (!t86) {
                            goto gm_lb7;
                        }
                        goto gm_lb5;
                    }
gm_lb7:;
                    {
                        uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                        uint8_t t88 = (uint8_t)(t87 == ((uint8_t)89ULL));
                        if (!t88) {
                            goto gm_lb8;
                        }
                        goto gm_lb5;
                    }
gm_lb8:;
                    goto gm_lb4;
                }
gm_lb5:;
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb4:;
            {
                uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                uint8_t t90 = (uint8_t)(t89 == ((uint8_t)67ULL));
                if (!t90) {
                    goto gm_lb9;
                }
                void * t91 = gm_l0;
                gm_b16_8 t92;
                GM_ST(void *, (uint8_t *)&t92, (void *)(gm_sd3b7a2bnmpef));
                GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(24));
                gm_thhc5dhmsi8pk t93;
                memset(&t93, 0, sizeof t93);
                GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)18ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t93 + 8), t92);
                gm_b16_8 t94 = gm_f_empty_slice_fa4sjvq_2();
                gm_t88rcucg1b7uk t95 = gm_l11;
                gm_tl874t2atnlh3 t96 = gm_l6;
                gm_tj2m9dbh1ekv6 t97;
                GM_ST(uint8_t, (uint8_t *)&t97 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t97 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t97 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)0ULL));
                gm_b0_1 t98 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t91, &t93, t94, t97, t95, t96, ((uint8_t)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb9:;
            {
                uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                uint8_t t100 = (uint8_t)(t99 == ((uint8_t)87ULL));
                if (!t100) {
                    goto gm_lb10;
                }
                void * t101 = gm_l0;
                gm_b16_8 t102;
                GM_ST(void *, (uint8_t *)&t102, (void *)(gm_snh5ve0osdp08));
                GM_ST(uintptr_t, (uint8_t *)&t102 + 8, (uintptr_t)(6));
                gm_thhc5dhmsi8pk t103;
                memset(&t103, 0, sizeof t103);
                GM_ST(uint8_t, ((uint8_t *)&t103 + 0), ((uint8_t)19ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t103 + 8), t102);
                gm_b16_8 t104 = gm_f_empty_slice_fa4sjvq_2();
                gm_t88rcucg1b7uk t105 = gm_l11;
                gm_tl874t2atnlh3 t106 = gm_l6;
                gm_tj2m9dbh1ekv6 t107;
                GM_ST(uint8_t, (uint8_t *)&t107 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t107 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t107 + 4, 0);
                GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)0ULL));
                gm_b0_1 t108 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t101, &t103, t104, t107, t105, t106, ((uint8_t)0));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb10:;
            {
                uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                uint8_t t110 = (uint8_t)(t109 == ((uint8_t)77ULL));
                if (!t110) {
                    goto gm_lb11;
                }
                void * t111 = gm_l0;
                gm_t9805qtonbsag t112 = gm_l3;
                void * t113 = gm_l9;
                void * t114 = gm_l7;
                gm_tj2m9dbh1ekv6 t115 = gm_f_lc_call_dest_ad3eac5((void *)NULL, cx, NULL, t111, t112, t113, t114);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l12 = t115;
                {
                    void * t116 = gm_l0;
                    void * t117 = gm_l0;
                    void * t118 = GM_LD(void *, (((uint8_t *)t117) + 16));
                    void * t119 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t120 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t120)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t120, gm_srct8vis9r8b4d9, 967, 49);
                    gm_t88rcucg1b7uk t121 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t118, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t119) + (uintptr_t)((uint64_t)0ULL) * 48))));
                    void * t122 = gm_l0;
                    gm_b16_8 t123 = gm_l5;
                    gm_thhc5dhmsi8pk t124;
                    memset(&t124, 0, sizeof t124);
                    GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)23ULL));
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t124 + 8), t121);
                    gm_b16_8 t125 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t122, t123);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tj2m9dbh1ekv6 t126 = gm_l12;
                    gm_t88rcucg1b7uk t127 = gm_l11;
                    gm_tl874t2atnlh3 t128 = gm_l6;
                    gm_b0_1 t129 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t116, &t124, t125, t126, t127, t128, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                F.ret = GM_ZERO(gm_b0_1);
                goto gm_fret;
            }
gm_lb11:;
            {
                goto gm_lb3;
            }
gm_lb12:;
            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 955, 5);
        }
gm_lb3:;
    }
    {
        {
            {
                {
                    uint8_t t130 = (uint8_t)((((uint8_t *)&gm_l3))[4] != 0);
                    if (!t130) {
                        goto gm_lb14;
                    }
                    uint32_t t131 = GM_LD(uint32_t, ((uint8_t *)&gm_l3));
                    gm_l13 = t131;
                    {
                        {
                            {
                                gm_t15hmfia7l7vj t132 = gm_l4;
                                gm_t15hmfia7l7vj t133;
                                GM_ST(uint8_t, (uint8_t *)&t133 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t133 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t133 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t133 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t133 + 0), ((uint8_t)9ULL));
                                gm_t15hmfia7l7vj t134;
                                GM_ST(uint8_t, (uint8_t *)&t134 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t134 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t134 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t134 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t134 + 0), ((uint8_t)10ULL));
                                gm_t15hmfia7l7vj t135;
                                GM_ST(uint8_t, (uint8_t *)&t135 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t135 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t135 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t135 + 0), ((uint8_t)14ULL));
                                gm_t15hmfia7l7vj t136;
                                GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t136 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)36ULL));
                                gm_tevprjd259evk t137;
                                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t137 + 0), t133);
                                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t137 + 12), t134);
                                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t137 + 24), t135);
                                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t137 + 36), t136);
                                uint8_t t138 = 0;
                                if (gm_eqg63o53ar52(((uint8_t *)&t137) + 0, ((uint8_t *)&t132))) t138 = 1;
                                if (gm_eqg63o53ar52(((uint8_t *)&t137) + 12, ((uint8_t *)&t132))) t138 = 1;
                                if (gm_eqg63o53ar52(((uint8_t *)&t137) + 24, ((uint8_t *)&t132))) t138 = 1;
                                if (gm_eqg63o53ar52(((uint8_t *)&t137) + 36, ((uint8_t *)&t132))) t138 = 1;
                                uint8_t t139 = (uint8_t)(t138);
                                if (!t139) {
                                    goto gm_lb16;
                                }
                            }
                            uint64_t t140 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint8_t t141 = ((t140 == ((uint64_t)1ULL)));
                            if (!t141) {
                                goto gm_lb16;
                            }
                            {
                                void * t142 = gm_l0;
                                void * t143 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t144)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t144, gm_srct8vis9r8b4d9, 975, 85);
                                uint8_t t145 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t142, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t143) + (uintptr_t)((uint64_t)0ULL) * 48)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (!t145) {
                                    goto gm_lb16;
                                }
                            }
                            {
                                void * t146 = gm_l8;
                                void * t147 = gm_l0;
                                void * t148 = GM_LD(void *, (((uint8_t *)t147) + 16));
                                void * t149 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t150 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t150)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t150, gm_srct8vis9r8b4d9, 975, 125);
                                gm_t88rcucg1b7uk t151 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t148, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t149) + (uintptr_t)((uint64_t)0ULL) * 48))));
                                uint64_t t152 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t146, t151);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t153 = gm_l8;
                                gm_t88rcucg1b7uk t154 = gm_l11;
                                uint64_t t155 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t153, t154);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t156 = ((t152 == t155));
                                if (!t156) {
                                    goto gm_lb16;
                                }
                            }
                            void * t157 = gm_l0;
                            gm_t88rcucg1b7uk t158 = gm_l11;
                            uint8_t t159 = gm_f_lc_word_shnd764((void *)NULL, cx, NULL, t157, t158);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (!t159) {
                                goto gm_lb16;
                            }
                            {
                                void * t160 = gm_l0;
                                void * t161 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t162 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t162)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t162, gm_srct8vis9r8b4d9, 976, 28);
                                uint32_t t163 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t160, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t161) + (uintptr_t)((uint64_t)0ULL) * 48)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l14 = t163;
                            }
                            void * t164 = gm_l0;
                            uint32_t t165 = gm_l13;
                            void * t166 = gm_l9;
                            gm_t9805qtonbsag t167 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t164, t165, t166);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l15 = t167;
                            uint8_t t168 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 4));
                            if (t168) {
                                void * t169 = gm_l7;
                                GM_ST(uint64_t, ((uint8_t *)t169), ((uint64_t)2ULL));
                            }
                            uint32_t t170 = gm_l14;
                            uint32_t t171 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
                            uint8_t t172 = (!(t170 == t171));
                            if (t172) {
                                void * t173 = gm_l0;
                                uint32_t t174 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
                                uint32_t t175 = gm_l14;
                                gm_tcc1rq4n1avb2 t176;
                                GM_ST(uint32_t, ((uint8_t *)&t176 + 0), t174);
                                GM_ST(uint32_t, ((uint8_t *)&t176 + 4), t175);
                                gm_ti9ju7p1cvp3v t177;
                                memset(&t177, 0, sizeof t177);
                                GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)67ULL));
                                GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t177 + 8), t176);
                                gm_b0_1 t178 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t173, &t177);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                {
                                    gm_t15hmfia7l7vj t179 = gm_l4;
                                    uint8_t t180 = GM_LD(uint8_t, (((uint8_t *)&t179) + 0));
                                    uint8_t t181 = (uint8_t)((t180 == ((uint8_t)9ULL)));
                                    if (!t181) {
                                        goto gm_lb18;
                                    }
                                    void * t182 = gm_l8;
                                    gm_t15hmfia7l7vj t183;
                                    GM_ST(uint8_t, (uint8_t *)&t183 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t183 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t183 + 4, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t183 + 8, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t183 + 0), ((uint8_t)9ULL));
                                    uint8_t t184 = gm_f_fast_23em7sv(t182);
                                    uint8_t t185 = (uint8_t)!t184;
                                    if (!t185) {
                                        goto gm_lb18;
                                    }
                                    void * t186 = gm_l8;
                                    gm_t88rcucg1b7uk t187 = gm_l11;
                                    uint64_t t188 = gm_f_ptr_align_lavuopj((void *)NULL, cx, NULL, t186, t187);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l16 = t188;
                                    {
                                        {
                                            uint64_t t189 = gm_l16;
                                            uint8_t t190 = (t189 > ((uint64_t)1ULL));
                                            if (!t190) {
                                                goto gm_lb20;
                                            }
                                            {
                                                void * t191 = gm_l8;
                                                void * t192 = gm_l0;
                                                void * t193 = GM_LD(void *, (((uint8_t *)t192) + 16));
                                                void * t194 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                                uint64_t t195 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t195)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t195, gm_srct8vis9r8b4d9, 983, 63);
                                                gm_t88rcucg1b7uk t196 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t193, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t194) + (uintptr_t)((uint64_t)0ULL) * 48))));
                                                uint64_t t197 = gm_f_ptr_align_lavuopj((void *)NULL, cx, NULL, t191, t196);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                uint64_t t198 = gm_l16;
                                                uint8_t t199 = (t197 < t198);
                                                if (!t199) {
                                                    goto gm_lb20;
                                                }
                                            }
                                            {
                                                void * t200 = gm_l0;
                                                uint32_t t201 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
                                                uint64_t t202 = gm_l16;
                                                void * t203 = gm_l0;
                                                gm_t88rcucg1b7uk t204 = gm_l11;
                                                gm_tl874t2atnlh3 t205 = gm_l6;
                                                void * t206 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t203, t204, t205);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t5r2drn9pjqkt t207;
                                                GM_ST(uint32_t, (uint8_t *)&t207 + 4, 0);
                                                GM_ST(uint32_t, ((uint8_t *)&t207 + 0), t201);
                                                GM_ST(uint64_t, ((uint8_t *)&t207 + 8), t202);
                                                GM_ST(void *, ((uint8_t *)&t207 + 16), t206);
                                                gm_ti9ju7p1cvp3v t208;
                                                GM_ST(uint8_t, (uint8_t *)&t208 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t208 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t208 + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t208 + 32, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t208 + 40, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t208 + 48, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t208 + 0), ((uint8_t)39ULL));
                                                GM_ST(gm_t5r2drn9pjqkt, ((uint8_t *)&t208 + 8), t207);
                                                gm_b0_1 t209 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t200, &t208);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb19;
                                        }
gm_lb20:;
                                    }
gm_lb19:;
                                    goto gm_lb17;
                                }
gm_lb18:;
                            }
gm_lb17:;
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
gm_lb16:;
                    }
gm_lb15:;
                }
                {
                    {
                        {
                            gm_t15hmfia7l7vj t210 = gm_l4;
                            uint8_t t211 = GM_LD(uint8_t, (((uint8_t *)&t210) + 0));
                            uint8_t t212 = (uint8_t)((t211 == ((uint8_t)1ULL)));
                            if (!t212) {
                                goto gm_lb22;
                            }
                            uint64_t t213 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint8_t t214 = ((t213 == ((uint64_t)1ULL)));
                            if (!t214) {
                                goto gm_lb22;
                            }
                            void * t215 = gm_l8;
                            gm_t88rcucg1b7uk t216 = gm_l11;
                            gm_t15hmfia7l7vj t217;
                            GM_ST(uint8_t, (uint8_t *)&t217 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t217 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t217 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t217 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t217 + 0), ((uint8_t)1ULL));
                            gm_tg5lql6itufk7 t218 = gm_f_int_w_a8oe7le((void *)NULL, cx, NULL, t215, t216);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l46 = t218;
                            {
                                {
                                    uint8_t t219 = (uint8_t)((((uint8_t *)&gm_l46))[8] != 0);
                                    if (t219) {
                                        goto gm_lb24;
                                    }
                                    gm_l45 = ((uint8_t)0);
                                    goto gm_lb23;
                                }
gm_lb24:;
                                {
                                    gm_l45 = ((uint8_t)1);
                                    goto gm_lb23;
                                }
gm_lb25:;
                                gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 988, 46);
                            }
gm_lb23:;
                            uint8_t t220 = gm_l45;
                            if (!t220) {
                                goto gm_lb22;
                            }
                            void * t221 = gm_l8;
                            uint8_t t222 = GM_LD(uint8_t, (((uint8_t *)t221) + 18));
                            if (!t222) {
                                goto gm_lb22;
                            }
                            {
                                {
                                    {
                                        void * t223 = gm_l8;
                                        void * t224 = gm_l0;
                                        void * t225 = GM_LD(void *, (((uint8_t *)t224) + 16));
                                        void * t226 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t227 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t227)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t227, gm_srct8vis9r8b4d9, 989, 55);
                                        gm_t88rcucg1b7uk t228 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t225, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t226) + (uintptr_t)((uint64_t)0ULL) * 48))));
                                        gm_tg5lql6itufk7 t229 = gm_f_int_info_ulcevdv(t223, GM_CONV(gm_csguankko4lmhd, t228));
                                        gm_l47 = t229;
                                    }
                                    uint8_t t230 = (uint8_t)((((uint8_t *)&gm_l47))[8] != 0);
                                    if (!t230) {
                                        goto gm_lb27;
                                    }
                                    gm_ttovhfee8mf28 t231 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l47));
                                    gm_l17 = t231;
                                    uint32_t t232 = GM_LD(uint32_t, (((uint8_t *)&gm_l17) + 4));
                                    uint8_t t233 = ((t232 == ((uint32_t)128ULL)));
                                    if (!t233) {
                                        goto gm_lb27;
                                    }
                                    {
                                        void * t234 = gm_l0;
                                        void * t235 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t236)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t236, gm_srct8vis9r8b4d9, 990, 31);
                                        gm_t9rfq1ocel0om t237 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t234, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t235) + (uintptr_t)((uint64_t)0ULL) * 48)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l18 = t237;
                                    }
                                    void * t238 = gm_l0;
                                    uint32_t t239 = gm_l13;
                                    void * t240 = gm_l9;
                                    gm_t9805qtonbsag t241 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t238, t239, t240);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l19 = t241;
                                    uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)&gm_l19) + 4));
                                    if (t242) {
                                        void * t243 = gm_l7;
                                        GM_ST(uint64_t, ((uint8_t *)t243), ((uint64_t)2ULL));
                                    }
                                    {
                                        void * t244 = gm_l0;
                                        uint32_t t245 = GM_LD(uint32_t, ((uint8_t *)&gm_l19));
                                        gm_t9rfq1ocel0om t246 = gm_l18;
                                        uint32_t t247 = gm_f_arg_at_q821du9(t246);
                                        void * t248 = gm_l8;
                                        gm_t88rcucg1b7uk t249 = gm_l11;
                                        uint64_t t250 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t248, t249);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        if (!((uint64_t)(t250) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 993, 52);
                                        uint32_t t251 = (uint32_t)t250;
                                        gm_tl874t2atnlh3 t252;
                                        GM_ST(uint32_t, ((uint8_t *)&t252 + 0), t245);
                                        GM_ST(uint32_t, ((uint8_t *)&t252 + 4), t247);
                                        GM_ST(uint32_t, ((uint8_t *)&t252 + 8), t251);
                                        gm_ti9ju7p1cvp3v t253;
                                        memset(&t253, 0, sizeof t253);
                                        GM_ST(uint8_t, ((uint8_t *)&t253 + 0), ((uint8_t)61ULL));
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t253 + 8), t252);
                                        gm_b0_1 t254 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t244, &t253);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
gm_lb27:;
                            }
gm_lb26:;
                            goto gm_lb21;
                        }
gm_lb22:;
                    }
gm_lb21:;
                }
                {
                    uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint8_t t256 = (t255 > ((uint64_t)0ULL));
                    if (t256) {
                        void * t257 = gm_l8;
                        void * t258 = gm_l0;
                        void * t259 = GM_LD(void *, (((uint8_t *)t258) + 16));
                        void * t260 = GM_LD(void *, ((uint8_t *)&gm_l5));
                        uint64_t t261 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        gm_t88rcucg1b7uk t262 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t259, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t260) + (uintptr_t)((uint64_t)0ULL) * 48))));
                        gm_tg5lql6itufk7 t263 = gm_f_int_w_a8oe7le((void *)NULL, cx, NULL, t257, t262);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l20 = t263;
                    } else {
                        gm_tg5lql6itufk7 t264;
                        memset(&t264, 0, sizeof t264);
                        gm_l20 = t264;
                    }
                    void * t265 = gm_l8;
                    gm_t88rcucg1b7uk t266 = gm_l11;
                    gm_tg5lql6itufk7 t267 = gm_f_int_w_a8oe7le((void *)NULL, cx, NULL, t265, t266);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l21 = t267;
                    {
                        {
                            gm_t15hmfia7l7vj t268 = gm_l4;
                            gm_t15hmfia7l7vj t269;
                            GM_ST(uint8_t, (uint8_t *)&t269 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t269 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t269 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t269 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t269 + 0), ((uint8_t)0ULL));
                            gm_t15hmfia7l7vj t270;
                            GM_ST(uint8_t, (uint8_t *)&t270 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t270 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t270 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t270 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t270 + 0), ((uint8_t)1ULL));
                            gm_t15hmfia7l7vj t271;
                            GM_ST(uint8_t, (uint8_t *)&t271 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t271 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t271 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t271 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t271 + 0), ((uint8_t)7ULL));
                            gm_tpcq2l820ldrv t272;
                            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t272 + 0), t269);
                            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t272 + 12), t270);
                            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t272 + 24), t271);
                            uint8_t t273 = 0;
                            if (gm_eqg63o53ar52(((uint8_t *)&t272) + 0, ((uint8_t *)&t268))) t273 = 1;
                            if (gm_eqg63o53ar52(((uint8_t *)&t272) + 12, ((uint8_t *)&t268))) t273 = 1;
                            if (gm_eqg63o53ar52(((uint8_t *)&t272) + 24, ((uint8_t *)&t268))) t273 = 1;
                            uint8_t t274 = (uint8_t)(t273);
                            if (!t274) {
                                goto gm_lb29;
                            }
                            uint64_t t275 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint8_t t276 = ((t275 == ((uint64_t)1ULL)));
                            if (!t276) {
                                goto gm_lb29;
                            }
                            {
                                {
                                    uint8_t t277 = (uint8_t)((((uint8_t *)&gm_l20))[8] != 0);
                                    if (!t277) {
                                        goto gm_lb31;
                                    }
                                    gm_ttovhfee8mf28 t278 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l20));
                                    gm_l22 = t278;
                                    uint8_t t279 = (uint8_t)((((uint8_t *)&gm_l21))[8] != 0);
                                    if (!t279) {
                                        goto gm_lb31;
                                    }
                                    gm_ttovhfee8mf28 t280 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l21));
                                    gm_l23 = t280;
                                    {
                                        void * t281 = gm_l0;
                                        void * t282 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t283)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t283, gm_srct8vis9r8b4d9, 1001, 32);
                                        uint32_t t284 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t281, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t282) + (uintptr_t)((uint64_t)0ULL) * 48)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l24 = t284;
                                    }
                                    void * t285 = gm_l0;
                                    uint32_t t286 = gm_l13;
                                    void * t287 = gm_l9;
                                    gm_t9805qtonbsag t288 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t285, t286, t287);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l25 = t288;
                                    uint8_t t289 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 4));
                                    if (t289) {
                                        void * t290 = gm_l7;
                                        GM_ST(uint64_t, ((uint8_t *)t290), ((uint64_t)2ULL));
                                    }
                                    {
                                        void * t291 = gm_l0;
                                        gm_t15hmfia7l7vj t292 = gm_l4;
                                        gm_ttovhfee8mf28 t293 = gm_l22;
                                        gm_ttovhfee8mf28 t294 = gm_l23;
                                        uint32_t t295 = GM_LD(uint32_t, ((uint8_t *)&gm_l25));
                                        uint32_t t296 = gm_l24;
                                        gm_tknqtkodnrrqf t297;
                                        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t297 + 0), t292);
                                        GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t297 + 12), t293);
                                        GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t297 + 20), t294);
                                        GM_ST(uint32_t, ((uint8_t *)&t297 + 28), t295);
                                        GM_ST(uint32_t, ((uint8_t *)&t297 + 32), t296);
                                        gm_ti9ju7p1cvp3v t298;
                                        GM_ST(uint8_t, (uint8_t *)&t298 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t298 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t298 + 4, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t298 + 44, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t298 + 48, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t298 + 0), ((uint8_t)30ULL));
                                        GM_ST(gm_tknqtkodnrrqf, ((uint8_t *)&t298 + 8), t297);
                                        gm_b0_1 t299 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t291, &t298);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
gm_lb31:;
                            }
gm_lb30:;
                            goto gm_lb28;
                        }
gm_lb29:;
                    }
gm_lb28:;
                }
                {
                    {
                        {
                            {
                                gm_t15hmfia7l7vj t300 = gm_l4;
                                gm_t15hmfia7l7vj t301;
                                GM_ST(uint8_t, (uint8_t *)&t301 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t301 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t301 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t301 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t301 + 0), ((uint8_t)0ULL));
                                gm_t15hmfia7l7vj t302;
                                GM_ST(uint8_t, (uint8_t *)&t302 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t302 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t302 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t302 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t302 + 0), ((uint8_t)2ULL));
                                gm_t15hmfia7l7vj t303;
                                GM_ST(uint8_t, (uint8_t *)&t303 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t303 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t303 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t303 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t303 + 0), ((uint8_t)3ULL));
                                gm_tpcq2l820ldrv t304;
                                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t304 + 0), t301);
                                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t304 + 12), t302);
                                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t304 + 24), t303);
                                uint8_t t305 = 0;
                                if (gm_eqg63o53ar52(((uint8_t *)&t304) + 0, ((uint8_t *)&t300))) t305 = 1;
                                if (gm_eqg63o53ar52(((uint8_t *)&t304) + 12, ((uint8_t *)&t300))) t305 = 1;
                                if (gm_eqg63o53ar52(((uint8_t *)&t304) + 24, ((uint8_t *)&t300))) t305 = 1;
                                uint8_t t306 = (uint8_t)(t305);
                                if (!t306) {
                                    goto gm_lb33;
                                }
                            }
                            uint64_t t307 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint8_t t308 = ((t307 == ((uint64_t)1ULL)));
                            if (!t308) {
                                goto gm_lb33;
                            }
                            {
                                void * t309 = gm_l8;
                                gm_t88rcucg1b7uk t310 = gm_l11;
                                gm_tlehlk3mrhb8h t311;
                                gm_f_kind_htv6093((void *)&t311, t309, GM_CONV(gm_csguankko4lmhd, t310));
                                uint8_t t312 = GM_LD(uint8_t, (((uint8_t *)&t311) + 0));
                                uint8_t t313 = (uint8_t)(t312 == ((uint8_t)3ULL));
                                if (t313) {
                                    uint16_t t314 = GM_LD(uint16_t, (((uint8_t *)&t311) + 8));
                                    t313 = (uint8_t)(t314 == ((uint16_t)64ULL));
                                }
                                uint8_t t315 = (uint8_t)(t313);
                                if (!t315) {
                                    goto gm_lb33;
                                }
                            }
                            {
                                {
                                    uint8_t t316 = (uint8_t)((((uint8_t *)&gm_l20))[8] != 0);
                                    if (!t316) {
                                        goto gm_lb35;
                                    }
                                    gm_ttovhfee8mf28 t317 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l20));
                                    gm_l26 = t317;
                                    uint32_t t318 = GM_LD(uint32_t, (((uint8_t *)&gm_l26) + 4));
                                    gm_thpdbp3q7rdrc t319;
                                    GM_ST(uint32_t, ((uint8_t *)&t319 + 0), ((uint32_t)8ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t319 + 4), ((uint32_t)16ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t319 + 8), ((uint32_t)32ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t319 + 12), ((uint32_t)64ULL));
                                    uint8_t t320 = 0;
                                    if (gm_eq467d5cm1d5(((uint8_t *)&t319) + 0, ((uint8_t *)&t318))) t320 = 1;
                                    if (gm_eq467d5cm1d5(((uint8_t *)&t319) + 4, ((uint8_t *)&t318))) t320 = 1;
                                    if (gm_eq467d5cm1d5(((uint8_t *)&t319) + 8, ((uint8_t *)&t318))) t320 = 1;
                                    if (gm_eq467d5cm1d5(((uint8_t *)&t319) + 12, ((uint8_t *)&t318))) t320 = 1;
                                    uint8_t t321 = (uint8_t)(t320);
                                    if (!t321) {
                                        goto gm_lb35;
                                    }
                                    {
                                        void * t322 = gm_l0;
                                        void * t323 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t324 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t324)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t324, gm_srct8vis9r8b4d9, 1011, 32);
                                        uint32_t t325 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t322, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t323) + (uintptr_t)((uint64_t)0ULL) * 48)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l27 = t325;
                                    }
                                    void * t326 = gm_l0;
                                    uint32_t t327 = gm_l13;
                                    void * t328 = gm_l9;
                                    gm_t9805qtonbsag t329 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t326, t327, t328);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l28 = t329;
                                    uint8_t t330 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 4));
                                    if (t330) {
                                        void * t331 = gm_l7;
                                        GM_ST(uint64_t, ((uint8_t *)t331), ((uint64_t)2ULL));
                                    }
                                    {
                                        void * t332 = gm_l0;
                                        gm_ttovhfee8mf28 t333 = gm_l26;
                                        uint32_t t334 = GM_LD(uint32_t, ((uint8_t *)&gm_l28));
                                        uint32_t t335 = gm_l27;
                                        gm_t4t5k7ie8q2ib t336;
                                        GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t336 + 0), t333);
                                        GM_ST(uint32_t, ((uint8_t *)&t336 + 8), t334);
                                        GM_ST(uint32_t, ((uint8_t *)&t336 + 12), t335);
                                        gm_ti9ju7p1cvp3v t337;
                                        memset(&t337, 0, sizeof t337);
                                        GM_ST(uint8_t, ((uint8_t *)&t337 + 0), ((uint8_t)31ULL));
                                        GM_ST(gm_t4t5k7ie8q2ib, ((uint8_t *)&t337 + 8), t336);
                                        gm_b0_1 t338 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t332, &t337);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
gm_lb35:;
                            }
gm_lb34:;
                            goto gm_lb32;
                        }
gm_lb33:;
                    }
gm_lb32:;
                    gm_t15hmfia7l7vj t339 = gm_l4;
                    gm_t15hmfia7l7vj t340;
                    GM_ST(uint8_t, (uint8_t *)&t340 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t340 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t340 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t340 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t340 + 0), ((uint8_t)33ULL));
                    gm_t15hmfia7l7vj t341;
                    GM_ST(uint8_t, (uint8_t *)&t341 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t341 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t341 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t341 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t341 + 0), ((uint8_t)34ULL));
                    gm_tb272fuhtlf5u t342;
                    GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t342 + 0), t340);
                    GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t342 + 12), t341);
                    uint8_t t343 = 0;
                    if (gm_eqg63o53ar52(((uint8_t *)&t342) + 0, ((uint8_t *)&t339))) t343 = 1;
                    if (gm_eqg63o53ar52(((uint8_t *)&t342) + 12, ((uint8_t *)&t339))) t343 = 1;
                    uint8_t t344 = (uint8_t)(t343);
                    if (t344) {
                        uint64_t t345 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint8_t t346 = ((t345 == ((uint64_t)2ULL)));
                        gm_l49 = t346;
                    } else {
                        gm_l49 = ((uint8_t)0);
                    }
                }
                {
                    uint8_t t347 = gm_l49;
                    if (t347) {
                        {
                            {
                                uint8_t t348 = (uint8_t)((((uint8_t *)&gm_l20))[8] != 0);
                                if (t348) {
                                    goto gm_lb37;
                                }
                                gm_l50 = ((uint8_t)0);
                                goto gm_lb36;
                            }
gm_lb37:;
                            {
                                gm_l50 = ((uint8_t)1);
                                goto gm_lb36;
                            }
gm_lb38:;
                            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 1018, 58);
                        }
gm_lb36:;
                        uint8_t t349 = gm_l50;
                        gm_l48 = t349;
                    } else {
                        gm_l48 = ((uint8_t)0);
                    }
                    uint8_t t350 = gm_l48;
                    gm_l29 = t350;
                    gm_t15hmfia7l7vj t351 = gm_l4;
                    uint8_t t352 = GM_LD(uint8_t, (((uint8_t *)&t351) + 0));
                    uint8_t t353 = (uint8_t)((t352 == ((uint8_t)66ULL)));
                    gm_t15hmfia7l7vj t354;
                    GM_ST(uint8_t, (uint8_t *)&t354 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t354 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t354 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t354 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t354 + 0), ((uint8_t)66ULL));
                    if (t353) {
                        uint64_t t355 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                        uint8_t t356 = ((t355 == ((uint64_t)2ULL)));
                        gm_l53 = t356;
                    } else {
                        gm_l53 = ((uint8_t)0);
                    }
                    uint8_t t357 = gm_l53;
                    if (t357) {
                        {
                            {
                                uint8_t t358 = (uint8_t)((((uint8_t *)&gm_l20))[8] != 0);
                                if (t358) {
                                    goto gm_lb40;
                                }
                                gm_l54 = ((uint8_t)0);
                                goto gm_lb39;
                            }
gm_lb40:;
                            {
                                gm_l54 = ((uint8_t)1);
                                goto gm_lb39;
                            }
gm_lb41:;
                            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 1019, 50);
                        }
gm_lb39:;
                        uint8_t t359 = gm_l54;
                        gm_l52 = t359;
                    } else {
                        gm_l52 = ((uint8_t)0);
                    }
                    uint8_t t360 = gm_l52;
                    if (t360) {
                        {
                            {
                                void * t361 = gm_l8;
                                void * t362 = gm_l0;
                                void * t363 = GM_LD(void *, (((uint8_t *)t362) + 16));
                                void * t364 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t365 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t365)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t365, gm_srct8vis9r8b4d9, 1019, 107);
                                gm_t88rcucg1b7uk t366 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t363, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t364) + (uintptr_t)((uint64_t)1ULL) * 48))));
                                gm_tg5lql6itufk7 t367 = gm_f_int_w_a8oe7le((void *)NULL, cx, NULL, t361, t366);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l56 = t367;
                                uint8_t t368 = (uint8_t)((((uint8_t *)&gm_l56))[8] != 0);
                                if (!t368) {
                                    goto gm_lb43;
                                }
                                gm_ttovhfee8mf28 t369 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l56));
                                gm_l30 = t369;
                                uint8_t t370 = GM_LD(uint8_t, ((uint8_t *)&gm_l30));
                                uint8_t t371 = (uint8_t)!t370;
                                gm_l55 = t371;
                                goto gm_lb42;
                            }
gm_lb43:;
                            gm_l55 = ((uint8_t)0);
                        }
gm_lb42:;
                        uint8_t t372 = gm_l55;
                        gm_l51 = t372;
                    } else {
                        gm_l51 = ((uint8_t)0);
                    }
                }
                {
                    uint8_t t373 = gm_l51;
                    gm_l31 = t373;
                    {
                        {
                            uint8_t t374 = gm_l29;
                            if (t374) {
                                gm_l57 = ((uint8_t)1);
                            } else {
                                uint8_t t375 = gm_l31;
                                gm_l57 = t375;
                            }
                            uint8_t t376 = gm_l57;
                            if (!t376) {
                                goto gm_lb45;
                            }
                            {
                                void * t377 = gm_l0;
                                void * t378 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t379 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t379)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t379, gm_srct8vis9r8b4d9, 1020, 42);
                                uint8_t t380 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t377, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t378) + (uintptr_t)((uint64_t)1ULL) * 48)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (!t380) {
                                    goto gm_lb45;
                                }
                            }
                            uint8_t t381 = (uint8_t)((((uint8_t *)&gm_l20))[8] != 0);
                            if (t381) {
                                gm_ttovhfee8mf28 t382 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l20));
                                gm_l32 = t382;
                            } else {
                                gm_trap("reached `@unreachable()`", gm_srct8vis9r8b4d9, 1021, 24);
                            }
                            {
                                void * t383 = gm_l0;
                                void * t384 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t385 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t385)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t385, gm_srct8vis9r8b4d9, 1022, 28);
                                uint32_t t386 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t383, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t384) + (uintptr_t)((uint64_t)0ULL) * 48)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l33 = t386;
                            }
                            {
                                void * t387 = gm_l0;
                                void * t388 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                uint64_t t389 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t389)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t389, gm_srct8vis9r8b4d9, 1023, 28);
                                uint32_t t390 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t387, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t388) + (uintptr_t)((uint64_t)1ULL) * 48)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l34 = t390;
                            }
                            void * t391 = gm_l0;
                            uint32_t t392 = gm_l13;
                            void * t393 = gm_l9;
                            gm_t9805qtonbsag t394 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t391, t392, t393);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l35 = t394;
                            uint8_t t395 = GM_LD(uint8_t, (((uint8_t *)&gm_l35) + 4));
                            if (t395) {
                                void * t396 = gm_l7;
                                GM_ST(uint64_t, ((uint8_t *)t396), ((uint64_t)2ULL));
                            }
                            {
                                void * t397 = gm_l0;
                                gm_t15hmfia7l7vj t398 = gm_l4;
                                gm_ttovhfee8mf28 t399 = gm_l32;
                                uint32_t t400 = GM_LD(uint32_t, ((uint8_t *)&gm_l35));
                                uint32_t t401 = gm_l33;
                                uint32_t t402 = gm_l34;
                                gm_tsgq22mtkrem9 t403;
                                GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t403 + 0), t398);
                                GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t403 + 12), t399);
                                GM_ST(uint32_t, ((uint8_t *)&t403 + 20), t400);
                                GM_ST(uint32_t, ((uint8_t *)&t403 + 24), t401);
                                GM_ST(uint32_t, ((uint8_t *)&t403 + 28), t402);
                                gm_ti9ju7p1cvp3v t404;
                                GM_ST(uint8_t, (uint8_t *)&t404 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t404 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t404 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t404 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t404 + 48, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t404 + 0), ((uint8_t)32ULL));
                                GM_ST(gm_tsgq22mtkrem9, ((uint8_t *)&t404 + 8), t403);
                                gm_b0_1 t405 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t397, &t404);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            F.ret = GM_ZERO(gm_b0_1);
                            goto gm_fret;
                        }
gm_lb45:;
                    }
gm_lb44:;
                    {
                        {
                            gm_t15hmfia7l7vj t406 = gm_l4;
                            gm_t15hmfia7l7vj t407;
                            GM_ST(uint8_t, (uint8_t *)&t407 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t407 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t407 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t407 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t407 + 0), ((uint8_t)29ULL));
                            gm_t15hmfia7l7vj t408;
                            GM_ST(uint8_t, (uint8_t *)&t408 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t408 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t408 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t408 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t408 + 0), ((uint8_t)30ULL));
                            gm_t15hmfia7l7vj t409;
                            GM_ST(uint8_t, (uint8_t *)&t409 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t409 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t409 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t409 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t409 + 0), ((uint8_t)31ULL));
                            gm_t15hmfia7l7vj t410;
                            GM_ST(uint8_t, (uint8_t *)&t410 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t410 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t410 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t410 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t410 + 0), ((uint8_t)32ULL));
                            gm_t15hmfia7l7vj t411;
                            GM_ST(uint8_t, (uint8_t *)&t411 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t411 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t411 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t411 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t411 + 0), ((uint8_t)35ULL));
                            gm_tdgmc36nbsser t412;
                            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t412 + 0), t407);
                            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t412 + 12), t408);
                            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t412 + 24), t409);
                            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t412 + 36), t410);
                            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t412 + 48), t411);
                            uint8_t t413 = 0;
                            if (gm_eqg63o53ar52(((uint8_t *)&t412) + 0, ((uint8_t *)&t406))) t413 = 1;
                            if (gm_eqg63o53ar52(((uint8_t *)&t412) + 12, ((uint8_t *)&t406))) t413 = 1;
                            if (gm_eqg63o53ar52(((uint8_t *)&t412) + 24, ((uint8_t *)&t406))) t413 = 1;
                            if (gm_eqg63o53ar52(((uint8_t *)&t412) + 36, ((uint8_t *)&t406))) t413 = 1;
                            if (gm_eqg63o53ar52(((uint8_t *)&t412) + 48, ((uint8_t *)&t406))) t413 = 1;
                            uint8_t t414 = (uint8_t)(t413);
                            if (!t414) {
                                goto gm_lb47;
                            }
                            uint64_t t415 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                            uint8_t t416 = ((t415 == ((uint64_t)1ULL)));
                            if (!t416) {
                                goto gm_lb47;
                            }
                            {
                                {
                                    uint8_t t417 = (uint8_t)((((uint8_t *)&gm_l20))[8] != 0);
                                    if (!t417) {
                                        goto gm_lb49;
                                    }
                                    gm_ttovhfee8mf28 t418 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&gm_l20));
                                    gm_l36 = t418;
                                    {
                                        void * t419 = gm_l0;
                                        void * t420 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                        uint64_t t421 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t421)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t421, gm_srct8vis9r8b4d9, 1031, 32);
                                        uint32_t t422 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t419, &(*(gm_t7b7esi3n9r90 *)(((uint8_t *)t420) + (uintptr_t)((uint64_t)0ULL) * 48)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l37 = t422;
                                    }
                                    void * t423 = gm_l0;
                                    uint32_t t424 = gm_l13;
                                    void * t425 = gm_l9;
                                    gm_t9805qtonbsag t426 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t423, t424, t425);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l38 = t426;
                                    uint8_t t427 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 4));
                                    if (t427) {
                                        void * t428 = gm_l7;
                                        GM_ST(uint64_t, ((uint8_t *)t428), ((uint64_t)2ULL));
                                    }
                                    {
                                        void * t429 = gm_l0;
                                        gm_t15hmfia7l7vj t430 = gm_l4;
                                        gm_ttovhfee8mf28 t431 = gm_l36;
                                        uint32_t t432 = GM_LD(uint32_t, ((uint8_t *)&gm_l38));
                                        uint32_t t433 = gm_l37;
                                        uint32_t t434 = gm_l37;
                                        gm_tsgq22mtkrem9 t435;
                                        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t435 + 0), t430);
                                        GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t435 + 12), t431);
                                        GM_ST(uint32_t, ((uint8_t *)&t435 + 20), t432);
                                        GM_ST(uint32_t, ((uint8_t *)&t435 + 24), t433);
                                        GM_ST(uint32_t, ((uint8_t *)&t435 + 28), t434);
                                        gm_ti9ju7p1cvp3v t436;
                                        GM_ST(uint8_t, (uint8_t *)&t436 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t436 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t436 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t436 + 40, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t436 + 48, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t436 + 0), ((uint8_t)32ULL));
                                        GM_ST(gm_tsgq22mtkrem9, ((uint8_t *)&t436 + 8), t435);
                                        gm_b0_1 t437 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t429, &t436);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    F.ret = GM_ZERO(gm_b0_1);
                                    goto gm_fret;
                                }
gm_lb49:;
                            }
gm_lb48:;
                            goto gm_lb46;
                        }
gm_lb47:;
                    }
gm_lb46:;
                }
                {
                    goto gm_lb13;
                }
            }
gm_lb14:;
        }
gm_lb13:;
    }
    {
        gm_trqfvmjtt4sij t438;
        gm_f_list_6oos54v_2((void *)&t438, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l39 = t438;
        gm_b16_8 t439 = gm_l5;
        gm_l40 = t439;
        gm_l41 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t440 = gm_l41;
                uint64_t t441 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                uint8_t t442 = (t440 < t441);
                if (!t442) {
                    goto gm_lb50;
                }
                {
                    void * t443 = GM_LD(void *, ((uint8_t *)&gm_l40));
                    uint64_t t444 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                    uint64_t t445 = gm_l41;
                    {
                        {
                            {
                                memmove(((uint8_t *)&F.l42), (((uint8_t *)t443) + (uintptr_t)t445 * 48), 48);
                            }
                            {
                                void * t446 = (void *)((uint8_t *)&F.l39);
                                void * t447 = gm_l0;
                                gm_t9rfq1ocel0om t448 = gm_f_lc_call_arg_fmohgpk((void *)NULL, cx, NULL, t447, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l42)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t449 = gm_f_push_jis5lhu_2((void *)NULL, cx, NULL, t446, t448);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb53;
                        }
gm_lb54:;
                        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 1040, 5);
                    }
gm_lb53:;
                }
gm_lb52:;
                uint64_t t450 = gm_l41;
                uint64_t t451 = (uint64_t)((uint64_t)t450 + (uint64_t)((uint64_t)1ULL));
                gm_l41 = t451;
            }
        }
gm_lb50:;
        void * t452 = gm_l0;
        gm_t9805qtonbsag t453 = gm_l3;
        void * t454 = gm_l9;
        void * t455 = gm_l7;
        gm_tj2m9dbh1ekv6 t456 = gm_f_lc_call_dest_ad3eac5((void *)NULL, cx, NULL, t452, t453, t454, t455);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l43 = t456;
        void * t457 = gm_l0;
        gm_t15hmfia7l7vj t458 = gm_l4;
        void * t459 = gm_l0;
        gm_b16_8 t460 = gm_l5;
        gm_tl874t2atnlh3 t461 = gm_l6;
        gm_b16_8 t462 = gm_f_lc_type_nodes_ulgejq1((void *)NULL, cx, NULL, t459, t460, t461);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tljc3t68rn7vt t463;
        GM_ST(uint32_t, (uint8_t *)&t463 + 12, 0);
        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t463 + 0), t458);
        GM_ST(gm_b16_8, ((uint8_t *)&t463 + 16), t462);
        gm_t88rcucg1b7uk t464 = gm_l11;
        gm_tl874t2atnlh3 t465 = gm_l6;
        gm_tonfvq9tuagj7 t466;
        GM_ST(uint8_t, (uint8_t *)&t466 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t466 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t466 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t466 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t466 + 48, 0);
        GM_ST(uint8_t, ((uint8_t *)&t466 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t466 + 8), t463);
        void * t467 = gm_f_lc_op_node_pdmklio((void *)NULL, cx, NULL, t457, &t466, t464, t465);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l44 = t467;
        void * t468 = gm_l0;
        gm_b16_8 t469 = GM_LD(gm_b16_8, ((uint8_t *)&F.l39));
        gm_tj2m9dbh1ekv6 t470 = gm_l43;
        void * t471 = gm_l44;
        gm_tbeu0qv6bbs2s t472;
        GM_ST(gm_b16_8, ((uint8_t *)&t472 + 0), t469);
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t472 + 16), t470);
        GM_ST(void *, ((uint8_t *)&t472 + 24), t471);
        gm_ti9ju7p1cvp3v t473;
        GM_ST(uint8_t, (uint8_t *)&t473 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t473 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t473 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t473 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t473 + 48, 0);
        GM_ST(uint8_t, ((uint8_t *)&t473 + 0), ((uint8_t)54ULL));
        GM_ST(gm_tbeu0qv6bbs2s, ((uint8_t *)&t473 + 8), t472);
        gm_b0_1 t474 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t468, &t473);
        if (gm_unw.kind) {
            goto gm_lad;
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
inline __attribute__((aligned(4))) gm_t9rfq1ocel0om gm_f_lc_call_arg_fmohgpk(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_lc_call_arg_fmohgpk F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 90u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l2;
    {
        {
            {
                void * t7 = gm_l0;
                uint8_t t8 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t7, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)a1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                if (!t8) {
                    goto gm_lb2;
                }
            }
            {
                {
                    uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)a1) + 0));
                    uint8_t t10 = (uint8_t)(t9 == ((uint8_t)3ULL));
                    if (!t10) {
                        goto gm_lb4;
                    }
                    gm_l2 = ((uint8_t)1);
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l2 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb5:;
                gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 128, 32);
            }
gm_lb3:;
            uint8_t t11 = gm_l2;
            uint8_t t12 = (uint8_t)!t11;
            if (!t12) {
                goto gm_lb2;
            }
            {
                void * t13 = gm_l0;
                uint32_t t14 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t13, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)a1)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t9rfq1ocel0om t15;
                GM_ST(uint8_t, (uint8_t *)&t15 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t15 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t15 + 8, 0);
                GM_ST(uint8_t, ((uint8_t *)&t15 + 0), ((uint8_t)0ULL));
                GM_ST(uint32_t, ((uint8_t *)&t15 + 4), t14);
                F.ret = t15;
                goto gm_fret;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    void * t16 = gm_l0;
    gm_t9rfq1ocel0om t17 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t16, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t17;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tj2m9dbh1ekv6 gm_f_lc_call_dest_ad3eac5(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9805qtonbsag a1, void * a2, void * a3) {
    struct gm_fr_lc_call_dest_ad3eac5 F;
    void * gm_l0; /* c */
    gm_t9805qtonbsag gm_l1; /* d */
    void * gm_l2; /* next */
    void * gm_l3; /* taken */
    uint32_t gm_l4; /* x */
    gm_t46lmulm8gaj3 gm_l5; /* dst */
    GM_STACK_CHECK(&F, 126u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t t2 = (uint8_t)((((uint8_t *)&gm_l1))[4] != 0);
    if (t2) {
        uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&gm_l1));
        gm_l4 = t3;
    } else {
        gm_tj2m9dbh1ekv6 t4;
        GM_ST(uint8_t, (uint8_t *)&t4 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t4 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t4 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t4 + 0), ((uint8_t)0ULL));
        F.ret = t4;
        goto gm_fret;
    }
    void * t5 = gm_l0;
    uint32_t t6 = gm_l4;
    void * t7 = gm_l2;
    gm_t46lmulm8gaj3 t8 = gm_f_lc_dest_9ninpck((void *)NULL, cx, NULL, t5, t6, t7);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l5 = t8;
    uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 8));
    if (t9) {
        void * t10 = gm_l3;
        GM_ST(uint64_t, ((uint8_t *)t10), ((uint64_t)2ULL));
    }
    gm_tj2m9dbh1ekv6 t11 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l5));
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
extern __attribute__((aligned(4))) uint32_t gm_f_lc_def_pf256n7(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_t46lmulm8gaj3 gm_f_lc_dest_9ninpck(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_lc_dest_9ninpck F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* d */
    void * gm_l2; /* next */
    uint64_t gm_l3; /* n */
    gm_t9805qtonbsag gm_l4; /* r */
    GM_STACK_CHECK(&F, 251u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 16));
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 24));
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 24) + 8));
    uint32_t t8 = gm_l1;
    if ((uintptr_t)t8 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t8, t7, gm_srct8vis9r8b4d9, 153, 19);
    gm_t88rcucg1b7uk t9 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t6) + (uintptr_t)t8 * 4));
    uint64_t t10 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t3, t9);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t10;
    uint64_t t11 = gm_l3;
    uint8_t t12 = ((t11 == ((uint64_t)0ULL)));
    if (t12) {
        gm_tj2m9dbh1ekv6 t13;
        GM_ST(uint8_t, (uint8_t *)&t13 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t13 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t13 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t13 + 0), ((uint8_t)0ULL));
        gm_t46lmulm8gaj3 t14;
        GM_ST(uint8_t, (uint8_t *)&t14 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t14 + 10, 0);
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t14 + 0), t13);
        GM_ST(uint8_t, ((uint8_t *)&t14 + 8), ((uint8_t)0));
        F.ret = t14;
        goto gm_fret;
    }
    uint64_t t15 = gm_l3;
    uint8_t t16 = (t15 > ((uint64_t)8ULL));
    if (t16) {
        void * t17 = gm_l0;
        uint32_t t18 = gm_l1;
        uint32_t t19 = gm_f_lc_slot_3qjtefo(t17, t18);
        gm_tj2m9dbh1ekv6 t20;
        GM_ST(uint8_t, (uint8_t *)&t20 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t20 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t20 + 0), ((uint8_t)2ULL));
        GM_ST(uint32_t, ((uint8_t *)&t20 + 4), t19);
        gm_t46lmulm8gaj3 t21;
        GM_ST(uint8_t, (uint8_t *)&t21 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t21 + 10, 0);
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t21 + 0), t20);
        GM_ST(uint8_t, ((uint8_t *)&t21 + 8), ((uint8_t)0));
        F.ret = t21;
        goto gm_fret;
    }
    void * t22 = gm_l0;
    uint32_t t23 = gm_l1;
    void * t24 = gm_l2;
    gm_t9805qtonbsag t25 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t22, t23, t24);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l4 = t25;
    uint32_t t26 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 4));
    gm_tj2m9dbh1ekv6 t28;
    GM_ST(uint8_t, (uint8_t *)&t28 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t28 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t28 + 0), ((uint8_t)1ULL));
    GM_ST(uint32_t, ((uint8_t *)&t28 + 4), t26);
    gm_t46lmulm8gaj3 t29;
    GM_ST(uint8_t, (uint8_t *)&t29 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t29 + 10, 0);
    GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t29 + 0), t28);
    GM_ST(uint8_t, ((uint8_t *)&t29 + 8), t27);
    F.ret = t29;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_die_6l2pbch(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1) {
    struct gm_fr_lc_die_6l2pbch F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* p */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    uint32_t gm_l4; /* t */
    GM_STACK_CHECK(&F, 250u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, (((uint8_t *)t7) + 144));
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 160));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 160) + 8));
    uint32_t t11 = gm_l1;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_srct8vis9r8b4d9, 162, 14);
    gm_b16_8 t12 = GM_LD(gm_b16_8, (((uint8_t *)t9) + (uintptr_t)t11 * 40));
    gm_l2 = t12;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t13 = gm_l3;
            uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t15 = (t13 < t14);
            if (!t15) {
                goto gm_lb1;
            }
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t18 = gm_l3;
                {
                    {
                        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
                        gm_l4 = t19;
                        void * t20 = gm_l0;
                        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 104));
                        uint64_t t22 = GM_LD(uint64_t, ((((uint8_t *)t20) + 104) + 8));
                        uint32_t t23 = gm_l4;
                        if ((uintptr_t)t23 >= (uintptr_t)(t22)) gm_trap_index((uintptr_t)t23, t22, gm_srct8vis9r8b4d9, 163, 12);
                        uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)t21) + (uintptr_t)t23 * 1));
                        if (t24) {
                            void * t25 = gm_l0;
                            void * t26 = GM_LD(void *, (((uint8_t *)t25) + 104));
                            uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 104) + 8));
                            uint32_t t28 = gm_l4;
                            if ((uintptr_t)t28 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t28, t27, gm_srct8vis9r8b4d9, 164, 13);
                            GM_ST(uint8_t, (((uint8_t *)t26) + (uintptr_t)t28 * 1), ((uint8_t)0));
                            void * t29 = gm_l0;
                            void * t30 = gm_l0;
                            void * t31 = GM_LD(void *, (((uint8_t *)t30) + 64));
                            uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 64) + 8));
                            uint32_t t33 = gm_l4;
                            if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srct8vis9r8b4d9, 165, 23);
                            uint32_t t34 = GM_LD(uint32_t, (((uint8_t *)t31) + (uintptr_t)t33 * 4));
                            gm_b0_1 t35 = gm_f_lc_give_380a4h8((void *)NULL, cx, NULL, t29, t34);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 162, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t36 = gm_l3;
            uint64_t t37 = (uint64_t)((uint64_t)t36 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t37;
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
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_lc_emit_nu86r7d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint64_t gm_f_lc_end_9c1i3j2(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_lc_end_9c1i3j2 F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* p */
    uint64_t gm_l2; /* taken */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    uint32_t t3 = gm_l1;
    gm_b0_1 t4 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint64_t t5 = gm_l2;
    uint8_t t6 = ((t5 == ((uint64_t)2ULL)));
    if (t6) {
        void * t7 = gm_l0;
        void * t8 = gm_l0;
        uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 296));
        uint32_t r10; bool o11 = __builtin_add_overflow(t9, ((uint32_t)1ULL), &r10);
        if (o11) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 854, 9);
        uint32_t t12 = r10;
        GM_ST(uint32_t, (((uint8_t *)t7) + 296), t12);
        void * t13 = gm_l0;
        uint32_t t14 = gm_l1;
        uint32_t r15; bool o16 = __builtin_add_overflow(t14, ((uint32_t)1ULL), &r15);
        if (o16) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 855, 18);
        uint32_t t17 = r15;
        gm_b0_1 t18 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t13, t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint64_t t19 = gm_l2;
    F.ret = t19;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_lc_frame_reg_g0uudbl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_lc_frame_reg_g0uudbl F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* l */
    void * gm_l2; /* pl */
    uint64_t gm_l3; /* off */
    gm_tkn42u7na3t81 gm_l4; /* ty */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    gm_t88rcucg1b7uk gm_l8; /* t */
    uint32_t gm_l9; /* index */
    uint64_t gm_l10; /* o */
    uint64_t gm_l11; /* bits */
    uint64_t gm_l12; /* size */
    gm_t88rcucg1b7uk gm_l13; /* elem */
    uint64_t gm_l14; /* o */
    gm_t88rcucg1b7uk gm_l15; /* pt */
    gm_t88rcucg1b7uk gm_l16; /* t */
    GM_STACK_CHECK(&F, 840u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    uint8_t gm_l19;
    void * t14 = gm_l2;
    uint64_t t15 = GM_LD(uint64_t, ((((uint8_t *)t14) + 40) + 8));
    uint8_t t16 = ((t15 == ((uint64_t)0ULL)));
    if (t16) {
        void * t17 = gm_l0;
        uint32_t t18 = gm_l1;
        gm_t9805qtonbsag t19 = gm_f_lc_local_reg_73rusr0(t17, t18);
        F.ret = t19;
        goto gm_fret;
    }
    void * t20 = gm_l0;
    void * t21 = GM_LD(void *, ((uint8_t *)t20));
    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)t21) + 18));
    uint8_t t23 = (uint8_t)!t22;
    if (t23) {
        gm_l17 = ((uint8_t)1);
    } else {
        void * t24 = gm_l0;
        void * t25 = GM_LD(void *, (((uint8_t *)t24) + 8));
        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 112));
        uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 112) + 8));
        uint32_t t28 = gm_l1;
        if ((uintptr_t)t28 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t28, t27, gm_srct8vis9r8b4d9, 197, 31);
        uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)t26) + (uintptr_t)t28 * 1));
        gm_l17 = t29;
    }
    uint8_t t30 = gm_l17;
    if (t30) {
        gm_t9805qtonbsag t31;
        memset(&t31, 0, sizeof t31);
        F.ret = t31;
        goto gm_fret;
    }
    void * t32 = gm_l0;
    void * t33 = GM_LD(void *, (((uint8_t *)t32) + 8));
    void * t34 = GM_LD(void *, (((uint8_t *)t33) + 64));
    uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 64) + 8));
    uint32_t t36 = gm_l1;
    if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srct8vis9r8b4d9, 198, 12);
    uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)t34) + (uintptr_t)t36 * 8));
    gm_l3 = t37;
    void * t38 = gm_l0;
    void * t39 = GM_LD(void *, (((uint8_t *)t38) + 16));
    void * t40 = GM_LD(void *, (((uint8_t *)t39) + 8));
    uint64_t t41 = GM_LD(uint64_t, ((((uint8_t *)t39) + 8) + 8));
    uint32_t t42 = gm_l1;
    if ((uintptr_t)t42 >= (uintptr_t)(t41)) gm_trap_index((uintptr_t)t42, t41, gm_srct8vis9r8b4d9, 199, 15);
    gm_t88rcucg1b7uk t43 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t40) + (uintptr_t)t42 * 32));
    gm_tkn42u7na3t81 t44;
    GM_ST(uint8_t, (uint8_t *)&t44 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t44 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t44), t43);
    ((uint8_t *)&t44)[4] = 1;
    gm_l4 = t44;
    void * t45 = gm_l2;
    gm_b16_8 t46 = GM_LD(gm_b16_8, (((uint8_t *)t45) + 40));
    gm_l5 = t46;
    gm_l6 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t47 = gm_l6;
            uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t49 = (t47 < t48);
            if (!t49) {
                goto gm_lb1;
            }
            {
                void * t50 = GM_LD(void *, ((uint8_t *)&gm_l5));
                uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint64_t t52 = gm_l6;
                {
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)t50) + (uintptr_t)t52 * 80), 80);
                        uint8_t t53 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
                        if (t53) {
                            gm_t88rcucg1b7uk t54 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l4));
                            gm_l8 = t54;
                        } else {
                            gm_t9805qtonbsag t55;
                            memset(&t55, 0, sizeof t55);
                            F.ret = t55;
                            goto gm_fret;
                        }
                        {
                            {
                                uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                uint8_t t57 = (uint8_t)(t56 == ((uint8_t)0ULL));
                                if (!t57) {
                                    goto gm_lb7;
                                }
                                uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&F.l7) + 16));
                                gm_l9 = t58;
                                uint64_t t59 = GM_LD(uint64_t, ((((uint8_t *)&F.l7) + 16) + 8));
                                gm_l10 = t59;
                                void * t60 = gm_l0;
                                void * t61 = GM_LD(void *, ((uint8_t *)t60));
                                gm_t88rcucg1b7uk t62 = gm_l8;
                                uint8_t t63 = gm_f_is_packed_8fhislp(t61, GM_CONV(gm_csguankko4lmhd, t62));
                                if (t63) {
                                    gm_t9805qtonbsag t64;
                                    memset(&t64, 0, sizeof t64);
                                    F.ret = t64;
                                    goto gm_fret;
                                }
                                uint64_t t65 = gm_l3;
                                uint64_t t66 = gm_l10;
                                uint64_t r67; bool o68 = __builtin_add_overflow(t65, t66, &r67);
                                if (o68) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 205, 17);
                                uint64_t t69 = r67;
                                gm_l3 = t69;
                                void * t70 = gm_l0;
                                void * t71 = GM_LD(void *, ((uint8_t *)t70));
                                void * t72 = GM_LD(void *, (((uint8_t *)t71) + 8));
                                gm_t88rcucg1b7uk t73 = gm_l8;
                                uint32_t t74 = gm_l9;
                                gm_tkn42u7na3t81 t75 = gm_f_field_type_ph14klv((void *)NULL, cx, NULL, t72, t73, t74);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l4 = t75;
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t76 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                uint8_t t77 = (uint8_t)(t76 == ((uint8_t)1ULL));
                                if (!t77) {
                                    goto gm_lb8;
                                }
                                uint8_t t78 = GM_LD(uint8_t, ((((uint8_t *)&F.l7) + 16) + 0));
                                uint8_t t79 = (uint8_t)(t78 == ((uint8_t)1ULL));
                                if (!t79) {
                                    goto gm_lb8;
                                }
                                uint64_t t80 = GM_LD(uint64_t, (((((uint8_t *)&F.l7) + 16) + 16) + 8));
                                gm_l11 = t80;
                                uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)&F.l7) + 16) + 48));
                                gm_l12 = t81;
                                {
                                    {
                                        void * t82 = gm_l0;
                                        void * t83 = GM_LD(void *, ((uint8_t *)t82));
                                        gm_t88rcucg1b7uk t84 = gm_l8;
                                        gm_f_kind_htv6093((void *)&gm_l18, t83, GM_CONV(gm_csguankko4lmhd, t84));
                                        uint8_t t85 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                                        uint8_t t86 = (uint8_t)(t85 == ((uint8_t)11ULL));
                                        if (!t86) {
                                            goto gm_lb10;
                                        }
                                        gm_t88rcucg1b7uk t87 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l18) + 8) + 8));
                                        gm_l13 = t87;
                                        uint64_t t88 = gm_l3;
                                        uint64_t t89 = gm_l11;
                                        uint64_t t90 = gm_l12;
                                        uint64_t t91 = (uint64_t)((uint64_t)t89 * (uint64_t)t90);
                                        uint64_t r92; bool o93 = __builtin_add_overflow(t88, t91, &r92);
                                        if (o93) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 210, 17);
                                        uint64_t t94 = r92;
                                        gm_l3 = t94;
                                        gm_t88rcucg1b7uk t95 = gm_l13;
                                        gm_tkn42u7na3t81 t96;
                                        GM_ST(uint8_t, (uint8_t *)&t96 + 5, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t96 + 6, 0);
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t96), t95);
                                        ((uint8_t *)&t96)[4] = 1;
                                        gm_l4 = t96;
                                        goto gm_lb9;
                                    }
gm_lb10:;
                                    gm_t9805qtonbsag t97;
                                    memset(&t97, 0, sizeof t97);
                                    F.ret = t97;
                                    goto gm_fret;
                                }
gm_lb9:;
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&F.l7) + 0));
                                uint8_t t99 = (uint8_t)(t98 == ((uint8_t)4ULL));
                                if (!t99) {
                                    goto gm_lb11;
                                }
                                uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 16));
                                gm_l14 = t100;
                                gm_t88rcucg1b7uk t101 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l7) + 16) + 8));
                                gm_l15 = t101;
                                uint64_t t102 = gm_l3;
                                uint64_t t103 = gm_l14;
                                uint64_t r104; bool o105 = __builtin_add_overflow(t102, t103, &r104);
                                if (o105) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 214, 17);
                                uint64_t t106 = r104;
                                gm_l3 = t106;
                                gm_t88rcucg1b7uk t107 = gm_l15;
                                gm_tkn42u7na3t81 t108;
                                GM_ST(uint8_t, (uint8_t *)&t108 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t108 + 6, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t108), t107);
                                ((uint8_t *)&t108)[4] = 1;
                                gm_l4 = t108;
                                goto gm_lb6;
                            }
gm_lb11:;
                            {
                                gm_t9805qtonbsag t109;
                                memset(&t109, 0, sizeof t109);
                                F.ret = t109;
                                goto gm_fret;
                            }
gm_lb12:;
                            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 202, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 200, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t110 = gm_l6;
            uint64_t t111 = (uint64_t)((uint64_t)t110 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t111;
        }
    }
gm_lb1:;
    uint8_t t112 = (uint8_t)((((uint8_t *)&gm_l4))[4] != 0);
    if (t112) {
        gm_t88rcucg1b7uk t113 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l4));
        gm_l16 = t113;
    } else {
        gm_t9805qtonbsag t114;
        memset(&t114, 0, sizeof t114);
        F.ret = t114;
        goto gm_fret;
    }
    uint64_t t115 = gm_l3;
    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srct8vis9r8b4d9, 221, 8);
    uint64_t t116 = (uint64_t)(t115 % ((uint64_t)8ULL));
    uint8_t t117 = (!(t116 == ((uint64_t)0ULL)));
    if (t117) {
        gm_l19 = ((uint8_t)1);
    } else {
        void * t118 = gm_l0;
        void * t119 = GM_LD(void *, ((uint8_t *)t118));
        gm_t88rcucg1b7uk t120 = gm_l16;
        uint64_t t121 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t119, t120);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t122 = (!(t121 == ((uint64_t)8ULL)));
        gm_l19 = t122;
    }
    uint8_t t123 = gm_l19;
    if (t123) {
        gm_t9805qtonbsag t124;
        memset(&t124, 0, sizeof t124);
        F.ret = t124;
        goto gm_fret;
    }
    uint64_t t125 = gm_l3;
    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srct8vis9r8b4d9, 222, 6);
    uint64_t t126 = (uint64_t)(t125 / ((uint64_t)8ULL));
    if (!((uint64_t)(t126) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 222, 5);
    uint32_t t127 = (uint32_t)t126;
    gm_t9805qtonbsag t128;
    GM_ST(uint8_t, (uint8_t *)&t128 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t128 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t128), t127);
    ((uint8_t *)&t128)[4] = 1;
    F.ret = t128;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_gen_jm9tnpn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, gm_tj2m9dbh1ekv6 a3, gm_t88rcucg1b7uk a4, gm_tl874t2atnlh3 a5, uint8_t a6) {
    struct gm_fr_lc_gen_jm9tnpn F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l2; /* args */
    gm_tj2m9dbh1ekv6 gm_l3; /* dst */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_tl874t2atnlh3 gm_l5; /* span */
    uint8_t gm_l6; /* framed */
    void * gm_l7; /* g */
    GM_STACK_CHECK(&F, 434u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_ti9ju7p1cvp3v gm_l8;
    {
        gm_b16_8 t2 = gm_l2;
        gm_tj2m9dbh1ekv6 t3 = gm_l3;
        gm_t88rcucg1b7uk t4 = gm_l4;
        gm_tl874t2atnlh3 t5 = gm_l5;
        gm_thhc5dhmsi8pk t6 = GM_LD(gm_thhc5dhmsi8pk, ((uint8_t *)&F.l1));
        gm_ti7365ovsfuf6 t7;
        GM_ST(gm_thhc5dhmsi8pk, ((uint8_t *)&t7 + 0), t6);
        GM_ST(gm_b16_8, ((uint8_t *)&t7 + 104), t2);
        GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t7 + 120), t3);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t7 + 128), t4);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t7 + 132), t5);
        void * t8 = gm_f_new_gd5785g((void *)NULL, cx, NULL, &t7, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kv2p70uk2vo)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t8;
    }
    {
        void * t9 = gm_l0;
        uint8_t t10 = gm_l6;
        if (t10) {
            void * t11 = gm_l7;
            memset(&gm_l8, 0, sizeof gm_l8);
            GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)41ULL));
            GM_ST(void *, ((uint8_t *)&gm_l8 + 8), t11);
        } else {
            void * t12 = gm_l7;
            memset(&gm_l8, 0, sizeof gm_l8);
            GM_ST(uint8_t, ((uint8_t *)&gm_l8 + 0), ((uint8_t)40ULL));
            GM_ST(void *, ((uint8_t *)&gm_l8 + 8), t12);
        }
        gm_b0_1 t13 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t9, &(*(gm_ti9ju7p1cvp3v *)((uint8_t *)&gm_l8)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lc_generic_4ek642l(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_b16_8 a2, uint64_t a3, uint32_t a4, gm_b16_8 a5, gm_tl874t2atnlh3 a6, void * a7) {
    struct gm_fr_lc_generic_4ek642l F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l2; /* insts */
    uint64_t gm_l3; /* i */
    uint32_t gm_l4; /* d */
    gm_b16_8 gm_l5; /* args */
    gm_tl874t2atnlh3 gm_l6; /* span */
    void * gm_l7; /* taken */
    void * gm_l8; /* next */
    gm_t46lmulm8gaj3 gm_l9; /* dst */
    GM_STACK_CHECK(&F, 282u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_l7 = a7;
    uint64_t t2 = gm_l3;
    uint64_t r3; bool o4 = __builtin_add_overflow(t2, ((uint64_t)1ULL), &r3);
    if (o4) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 935, 33);
    uint64_t t5 = r3;
    uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
    uint8_t t7 = (t5 < t6);
    if (t7) {
        void * t8 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint64_t t10 = gm_l3;
        uint64_t r11; bool o12 = __builtin_add_overflow(t10, ((uint64_t)1ULL), &r11);
        if (o12) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 935, 61);
        uint64_t t13 = r11;
        if ((uintptr_t)t13 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t13, t9, gm_srct8vis9r8b4d9, 935, 55);
        void * t14 = (void *)(((uint8_t *)t8) + (uintptr_t)t13 * 224);
        gm_l8 = t14;
    } else {
        gm_l8 = ((void *)0);
    }
    void * t15 = gm_l0;
    uint32_t t16 = gm_l4;
    void * t17 = gm_l8;
    gm_t46lmulm8gaj3 t18 = gm_f_lc_dest_9ninpck((void *)NULL, cx, NULL, t15, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l9 = t18;
    uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 8));
    if (t19) {
        void * t20 = gm_l7;
        GM_ST(uint64_t, ((uint8_t *)t20), ((uint64_t)2ULL));
    }
    void * t21 = gm_l0;
    gm_b16_8 t22 = gm_l5;
    gm_tj2m9dbh1ekv6 t23 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&gm_l9));
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, (((uint8_t *)t24) + 16));
    void * t26 = GM_LD(void *, (((uint8_t *)t25) + 24));
    uint64_t t27 = GM_LD(uint64_t, ((((uint8_t *)t25) + 24) + 8));
    uint32_t t28 = gm_l4;
    if ((uintptr_t)t28 >= (uintptr_t)(t27)) gm_trap_index((uintptr_t)t28, t27, gm_srct8vis9r8b4d9, 938, 33);
    gm_t88rcucg1b7uk t29 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t26) + (uintptr_t)t28 * 4));
    gm_tl874t2atnlh3 t30 = gm_l6;
    gm_b0_1 t31 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t21, &(*(gm_thhc5dhmsi8pk *)((uint8_t *)&F.l1)), t22, t23, t29, t30, ((uint8_t)0));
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
extern __attribute__((aligned(4))) gm_b0_1 gm_f_lc_give_380a4h8(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
extern __attribute__((aligned(4))) uint32_t gm_f_lc_here_ncattc7(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_lc_in_reg_decu7kf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_lc_in_reg_decu7kf F;
    void * gm_l0; /* c */
    uint32_t gm_l2; /* t */
    gm_t88rcucg1b7uk gm_l3; /* t */
    GM_STACK_CHECK(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    uint8_t gm_l4;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)0ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
            gm_l2 = t12;
            void * t13 = gm_l0;
            void * t14 = gm_l0;
            void * t15 = GM_LD(void *, (((uint8_t *)t14) + 16));
            void * t16 = GM_LD(void *, (((uint8_t *)t15) + 24));
            uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 24) + 8));
            uint32_t t18 = gm_l2;
            if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srct8vis9r8b4d9, 61, 27);
            gm_t88rcucg1b7uk t19 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t16) + (uintptr_t)t18 * 4));
            uint8_t t20 = gm_f_lc_word_shnd764((void *)NULL, cx, NULL, t13, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t20;
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)1ULL));
                    if (!t22) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)3ULL));
                    if (!t24) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                goto gm_lb3;
            }
gm_lb4:;
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)4ULL));
            if (!t26) {
                goto gm_lb7;
            }
            gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l1) + 16));
            gm_l3 = t27;
            void * t28 = gm_l0;
            void * t29 = GM_LD(void *, ((uint8_t *)t28));
            gm_t88rcucg1b7uk t30 = gm_l3;
            uint64_t t31 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t29, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t32 = (t31 <= ((uint64_t)8ULL));
            gm_l4 = t32;
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)2ULL));
            if (!t34) {
                goto gm_lb8;
            }
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 60, 68);
    }
gm_lb1:;
    uint8_t t35 = gm_l4;
    F.ret = t35;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_lc_in_sub_stea626(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lc_in_sub_stea626 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* <tmp> */
    uint64_t gm_l2; /* <tmp> */
    gm_tnv4vgg19jsld gm_l3; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t7 = gm_l0;
    gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)t7) + 320));
    gm_l1 = t8;
    gm_l2 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l2;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                uint64_t t14 = gm_l2;
                {
                    {
                        memmove(((uint8_t *)&gm_l3), (((uint8_t *)t12) + (uintptr_t)t14 * 20), 20);
                        uint8_t t15 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 12));
                        if (t15) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 241, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t16 = gm_l2;
            uint64_t t17 = (uint64_t)((uint64_t)t16 + (uint64_t)((uint64_t)1ULL));
            gm_l2 = t17;
        }
    }
gm_lb1:;
    F.ret = ((uint8_t)0);
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint64_t gm_f_lc_inst_t10upan(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, uint64_t a2) {
    struct gm_fr_lc_inst_t10upan F;
    GM_STACK_CHECK(&F, 25626u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    void * gm_h227;
    {
        void * t228 = GM_LD(void *, ((uint8_t *)&F.l1));
        uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
        uint64_t t230 = F.l2;
        if ((uintptr_t)t230 >= (uintptr_t)(t229)) gm_trap_index((uintptr_t)t230, t229, gm_srct8vis9r8b4d9, 284, 14);
        void * t231 = (void *)(((uint8_t *)t228) + (uintptr_t)t230 * 224);
        F.l3 = t231;
        void * t232 = F.l0;
        uint32_t t233 = GM_LD(uint32_t, (((uint8_t *)t232) + 296));
        F.l4 = t233;
        void * t234 = F.l0;
        void * t235 = F.l0;
        uint32_t t236 = GM_LD(uint32_t, (((uint8_t *)t235) + 296));
        uint32_t r237; bool o238 = __builtin_add_overflow(t236, ((uint32_t)1ULL), &r237);
        if (o238) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 286, 5);
        uint32_t t239 = r237;
        GM_ST(uint32_t, (((uint8_t *)t234) + 296), t239);
        void * t240 = F.l0;
        uint32_t t241 = F.l4;
        GM_ST(uint32_t, (((uint8_t *)t240) + 308), t241);
        void * t242 = F.l0;
        GM_ST(uint32_t, (((uint8_t *)t242) + 312), ((uint32_t)0ULL));
        uint64_t t243 = F.l2;
        uint64_t r244; bool o245 = __builtin_add_overflow(t243, ((uint64_t)1ULL), &r244);
        if (o245) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 289, 33);
        uint64_t t246 = r244;
        uint64_t t247 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
        uint8_t t248 = (t246 < t247);
        if (t248) {
            void * t249 = GM_LD(void *, ((uint8_t *)&F.l1));
            uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&F.l1) + 8));
            uint64_t t251 = F.l2;
            uint64_t r252; bool o253 = __builtin_add_overflow(t251, ((uint64_t)1ULL), &r252);
            if (o253) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 289, 61);
            uint64_t t254 = r252;
            if ((uintptr_t)t254 >= (uintptr_t)(t250)) gm_trap_index((uintptr_t)t254, t250, gm_srct8vis9r8b4d9, 289, 55);
            void * t255 = (void *)(((uint8_t *)t249) + (uintptr_t)t254 * 224);
            F.l5 = t255;
        } else {
            F.l5 = ((void *)0);
        }
        void * t256 = F.l3;
        gm_tl874t2atnlh3 t257 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t256) + 208));
        F.l6 = t257;
        void * t258 = F.l0;
        void * t259 = GM_LD(void *, ((uint8_t *)t258));
        F.l7 = t259;
        F.l8 = ((uint64_t)1ULL);
        void * t260 = F.l3;
        gm_h227 = t260;
    }
    {
        {
            {
                {
                    uint8_t t261 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t262 = (uint8_t)(t261 == ((uint8_t)0ULL));
                    if (!t262) {
                        goto gm_lb2;
                    }
                    uint32_t t263 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l9 = t263;
                    memmove(((uint8_t *)&F.l10), ((((uint8_t *)gm_h227) + 16) + 16), 48);
                    void * t264 = F.l0;
                    void * t265 = F.l0;
                    void * t266 = GM_LD(void *, (((uint8_t *)t265) + 16));
                    void * t267 = GM_LD(void *, (((uint8_t *)t266) + 24));
                    uint64_t t268 = GM_LD(uint64_t, ((((uint8_t *)t266) + 24) + 8));
                    uint32_t t269 = F.l9;
                    if ((uintptr_t)t269 >= (uintptr_t)(t268)) gm_trap_index((uintptr_t)t269, t268, gm_srct8vis9r8b4d9, 295, 26);
                    gm_t88rcucg1b7uk t270 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t267) + (uintptr_t)t269 * 4));
                    uint8_t t271 = gm_f_lc_word_shnd764((void *)NULL, cx, NULL, t264, t270);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t271) {
                        void * t272 = F.l0;
                        uint32_t t273 = F.l9;
                        void * t274 = F.l5;
                        gm_t9805qtonbsag t275 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t272, t273, t274);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l11 = t275;
                        uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 4));
                        if (t276) {
                            F.l8 = ((uint64_t)2ULL);
                        }
                        {
                            {
                                uint8_t t277 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                uint8_t t278 = (uint8_t)(t277 == ((uint8_t)0ULL));
                                if (!t278) {
                                    goto gm_lb4;
                                }
                                uint32_t t279 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                                F.l12 = t279;
                                void * t280 = F.l0;
                                uint32_t t281 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t280, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint32_t t282 = GM_LD(uint32_t, ((uint8_t *)&F.l11));
                                uint8_t t283 = (!(t281 == t282));
                                if (t283) {
                                    void * t284 = F.l0;
                                    uint32_t t285 = GM_LD(uint32_t, ((uint8_t *)&F.l11));
                                    void * t286 = F.l0;
                                    void * t287 = GM_LD(void *, (((uint8_t *)t286) + 64));
                                    uint64_t t288 = GM_LD(uint64_t, ((((uint8_t *)t286) + 64) + 8));
                                    uint32_t t289 = F.l12;
                                    if ((uintptr_t)t289 >= (uintptr_t)(t288)) gm_trap_index((uintptr_t)t289, t288, gm_srct8vis9r8b4d9, 299, 85);
                                    uint32_t t290 = GM_LD(uint32_t, (((uint8_t *)t287) + (uintptr_t)t289 * 4));
                                    gm_tcc1rq4n1avb2 t291;
                                    GM_ST(uint32_t, ((uint8_t *)&t291 + 0), t285);
                                    GM_ST(uint32_t, ((uint8_t *)&t291 + 4), t290);
                                    gm_ti9ju7p1cvp3v t292;
                                    memset(&t292, 0, sizeof t292);
                                    GM_ST(uint8_t, ((uint8_t *)&t292 + 0), ((uint8_t)67ULL));
                                    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t292 + 8), t291);
                                    gm_b0_1 t293 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t284, &t292);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb3;
                            }
gm_lb4:;
                            {
                                uint8_t t294 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                uint8_t t295 = (uint8_t)(t294 == ((uint8_t)1ULL));
                                if (!t295) {
                                    goto gm_lb5;
                                }
                                gm_t88rcucg1b7uk t296 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                F.l13 = t296;
                                uint64_t t297 = GM_LD(uint64_t, ((((uint8_t *)&F.l10) + 16) + 8));
                                F.l14 = t297;
                                void * t298 = F.l0;
                                uint32_t t299 = GM_LD(uint32_t, ((uint8_t *)&F.l11));
                                void * t300 = F.l7;
                                gm_t88rcucg1b7uk t301 = F.l13;
                                uint64_t t302 = F.l14;
                                uint64_t t303 = gm_f_word_bits_28rat0h((void *)NULL, cx, NULL, t300, t301, t302);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tb31k5l794t7p t304;
                                GM_ST(uint32_t, (uint8_t *)&t304 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t304 + 0), t299);
                                GM_ST(uint64_t, ((uint8_t *)&t304 + 8), t303);
                                gm_ti9ju7p1cvp3v t305;
                                memset(&t305, 0, sizeof t305);
                                GM_ST(uint8_t, ((uint8_t *)&t305 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t305 + 8), t304);
                                gm_b0_1 t306 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t298, &t305);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb3;
                            }
gm_lb5:;
                            {
                                uint8_t t307 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                uint8_t t308 = (uint8_t)(t307 == ((uint8_t)4ULL));
                                if (!t308) {
                                    goto gm_lb6;
                                }
                                gm_t88rcucg1b7uk t309 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l10) + 16));
                                F.l15 = t309;
                                void * t310 = F.l0;
                                uint32_t t311 = GM_LD(uint32_t, ((uint8_t *)&F.l11));
                                void * t312 = F.l7;
                                gm_t88rcucg1b7uk t313 = F.l15;
                                uint64_t t314 = gm_f_uninit_word_mahth3v((void *)NULL, cx, NULL, t312, t313);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tb31k5l794t7p t315;
                                GM_ST(uint32_t, (uint8_t *)&t315 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t315 + 0), t311);
                                GM_ST(uint64_t, ((uint8_t *)&t315 + 8), t314);
                                gm_ti9ju7p1cvp3v t316;
                                memset(&t316, 0, sizeof t316);
                                GM_ST(uint8_t, ((uint8_t *)&t316 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t316 + 8), t315);
                                gm_b0_1 t317 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t310, &t316);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb3;
                            }
gm_lb6:;
                            {
                                void * t318 = F.l0;
                                uint32_t t319 = GM_LD(uint32_t, ((uint8_t *)&F.l11));
                                gm_tb31k5l794t7p t320;
                                GM_ST(uint32_t, (uint8_t *)&t320 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t320 + 0), t319);
                                GM_ST(uint64_t, ((uint8_t *)&t320 + 8), ((uint64_t)0ULL));
                                gm_ti9ju7p1cvp3v t321;
                                memset(&t321, 0, sizeof t321);
                                GM_ST(uint8_t, ((uint8_t *)&t321 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t321 + 8), t320);
                                gm_b0_1 t322 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t318, &t321);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb3;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 298, 17);
                        }
gm_lb3:;
                    } else {
                        void * t323 = F.l7;
                        void * t324 = F.l0;
                        void * t325 = GM_LD(void *, (((uint8_t *)t324) + 16));
                        void * t326 = GM_LD(void *, (((uint8_t *)t325) + 24));
                        uint64_t t327 = GM_LD(uint64_t, ((((uint8_t *)t325) + 24) + 8));
                        uint32_t t328 = F.l9;
                        if ((uintptr_t)t328 >= (uintptr_t)(t327)) gm_trap_index((uintptr_t)t328, t327, gm_srct8vis9r8b4d9, 304, 30);
                        gm_t88rcucg1b7uk t329 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t326) + (uintptr_t)t328 * 4));
                        uint64_t t330 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t323, t329);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t331 = (t330 > ((uint64_t)8ULL));
                        if (t331) {
                            void * t332 = F.l0;
                            gm_t9rfq1ocel0om t333 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t332, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l10)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l16 = t333;
                            {
                                {
                                    uint8_t t334 = GM_LD(uint8_t, (((uint8_t *)&F.l16) + 0));
                                    uint8_t t335 = (uint8_t)(t334 == ((uint8_t)1ULL));
                                    if (!t335) {
                                        goto gm_lb9;
                                    }
                                    uint32_t t336 = GM_LD(uint32_t, (((uint8_t *)&F.l16) + 4));
                                    F.l17 = t336;
                                    uint32_t t337 = GM_LD(uint32_t, ((((uint8_t *)&F.l16) + 4) + 4));
                                    F.l18 = t337;
                                    void * t338 = F.l0;
                                    void * t339 = F.l0;
                                    uint32_t t340 = F.l9;
                                    uint32_t t341 = gm_f_lc_slot_3qjtefo(t339, t340);
                                    uint32_t t342 = F.l17;
                                    uint32_t t343 = F.l18;
                                    gm_tl874t2atnlh3 t344;
                                    GM_ST(uint32_t, ((uint8_t *)&t344 + 0), t341);
                                    GM_ST(uint32_t, ((uint8_t *)&t344 + 4), t342);
                                    GM_ST(uint32_t, ((uint8_t *)&t344 + 8), t343);
                                    gm_ti9ju7p1cvp3v t345;
                                    memset(&t345, 0, sizeof t345);
                                    GM_ST(uint8_t, ((uint8_t *)&t345 + 0), ((uint8_t)60ULL));
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t345 + 8), t344);
                                    gm_b0_1 t346 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t338, &t345);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb8;
                                }
gm_lb9:;
                            }
gm_lb8:;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t347 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t348 = (uint8_t)(t347 == ((uint8_t)1ULL));
                    if (!t348) {
                        goto gm_lb10;
                    }
                    uint32_t t349 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l19 = t349;
                    memmove(((uint8_t *)&F.l20), ((((uint8_t *)gm_h227) + 16) + 8), 56);
                    void * t350 = F.l0;
                    void * t351 = GM_LD(void *, (((uint8_t *)t350) + 16));
                    void * t352 = GM_LD(void *, (((uint8_t *)t351) + 24));
                    uint64_t t353 = GM_LD(uint64_t, ((((uint8_t *)t351) + 24) + 8));
                    uint32_t t354 = F.l19;
                    if ((uintptr_t)t354 >= (uintptr_t)(t353)) gm_trap_index((uintptr_t)t354, t353, gm_srct8vis9r8b4d9, 310, 18);
                    gm_t88rcucg1b7uk t355 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t352) + (uintptr_t)t354 * 4));
                    F.l21 = t355;
                    void * t356 = F.l0;
                    gm_t88rcucg1b7uk t357 = F.l21;
                    uint8_t t358 = gm_f_lc_word_shnd764((void *)NULL, cx, NULL, t356, t357);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (t358) {
                        {
                            {
                                uint8_t t359 = GM_LD(uint8_t, (((uint8_t *)&F.l20) + 0));
                                uint8_t t360 = (uint8_t)(t359 == ((uint8_t)0ULL));
                                if (!t360) {
                                    goto gm_lb12;
                                }
                                uint32_t t361 = GM_LD(uint32_t, (((uint8_t *)&F.l20) + 8));
                                F.l22 = t361;
                                void * t362 = F.l0;
                                void * t363 = GM_LD(void *, (((uint8_t *)t362) + 16));
                                void * t364 = GM_LD(void *, (((uint8_t *)t363) + 8));
                                uint64_t t365 = GM_LD(uint64_t, ((((uint8_t *)t363) + 8) + 8));
                                uint32_t t366 = F.l22;
                                if ((uintptr_t)t366 >= (uintptr_t)(t365)) gm_trap_index((uintptr_t)t366, t365, gm_srct8vis9r8b4d9, 314, 48);
                                uint8_t t367 = GM_LD(uint8_t, ((((uint8_t *)t364) + (uintptr_t)t366 * 32) + 26));
                                uint8_t t368 = (uint8_t)!t367;
                                if (!t368) {
                                    goto gm_lb12;
                                }
                                {
                                    {
                                        void * t369 = F.l0;
                                        uint32_t t370 = F.l22;
                                        void * t371 = (void *)((uint8_t *)&F.l20);
                                        gm_t9805qtonbsag t372 = gm_f_lc_frame_reg_g0uudbl((void *)NULL, cx, NULL, t369, t370, t371);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l318 = t372;
                                        uint8_t t373 = (uint8_t)((((uint8_t *)&F.l318))[4] != 0);
                                        if (!t373) {
                                            goto gm_lb14;
                                        }
                                        uint32_t t374 = GM_LD(uint32_t, ((uint8_t *)&F.l318));
                                        F.l23 = t374;
                                        void * t375 = F.l0;
                                        uint32_t t376 = F.l22;
                                        uint32_t t377 = F.l4;
                                        void * t378 = F.l0;
                                        void * t379 = GM_LD(void *, (((uint8_t *)t378) + 144));
                                        void * t380 = GM_LD(void *, (((uint8_t *)t379) + 120));
                                        uint64_t t381 = GM_LD(uint64_t, ((((uint8_t *)t379) + 120) + 8));
                                        uint32_t t382 = F.l19;
                                        if ((uintptr_t)t382 >= (uintptr_t)(t381)) gm_trap_index((uintptr_t)t382, t381, gm_srct8vis9r8b4d9, 316, 48);
                                        uint32_t t383 = GM_LD(uint32_t, (((uint8_t *)t380) + (uintptr_t)t382 * 4));
                                        uint8_t t384 = gm_f_lc_unstored_5cgvieo(t375, t376, t377, t383);
                                        if (t384) {
                                            void * t385 = F.l0;
                                            void * t386 = GM_LD(void *, (((uint8_t *)t385) + 64));
                                            uint64_t t387 = GM_LD(uint64_t, ((((uint8_t *)t385) + 64) + 8));
                                            uint32_t t388 = F.l19;
                                            if ((uintptr_t)t388 >= (uintptr_t)(t387)) gm_trap_index((uintptr_t)t388, t387, gm_srct8vis9r8b4d9, 317, 29);
                                            uint32_t t389 = F.l23;
                                            GM_ST(uint32_t, (((uint8_t *)t386) + (uintptr_t)t388 * 4), t389);
                                            void * t390 = F.l0;
                                            uint32_t t391 = F.l4;
                                            gm_b0_1 t392 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t390, t391);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = ((uint64_t)1ULL);
                                            goto gm_fret;
                                        }
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                }
gm_lb13:;
                                goto gm_lb11;
                            }
gm_lb12:;
                        }
gm_lb11:;
                        void * t393 = F.l0;
                        uint32_t t394 = F.l19;
                        void * t395 = F.l5;
                        gm_t9805qtonbsag t396 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t393, t394, t395);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l24 = t396;
                        uint8_t t397 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 4));
                        if (t397) {
                            F.l8 = ((uint64_t)2ULL);
                        }
                        void * t398 = F.l0;
                        uint32_t t399 = GM_LD(uint32_t, ((uint8_t *)&F.l24));
                        gm_t88rcucg1b7uk t400 = F.l21;
                        gm_tl874t2atnlh3 t401 = F.l6;
                        gm_b0_1 t402 = gm_f_lc_load_ubk8r15((void *)NULL, cx, NULL, t398, t399, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l20)), t400, t401);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        void * t403 = F.l0;
                        void * t404 = F.l0;
                        uint32_t t405 = F.l19;
                        uint32_t t406 = gm_f_lc_slot_3qjtefo(t404, t405);
                        void * t407 = F.l7;
                        gm_t88rcucg1b7uk t408 = F.l21;
                        gm_tlg23kb3oj23s t409 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l20));
                        uint64_t t410 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t407, t408);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t411 = F.l6;
                        gm_b0_1 t412 = gm_f_lc_get_puerdfi((void *)NULL, cx, NULL, t403, t406, &t409, t410, t411);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb10:;
                {
                    uint8_t t413 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t414 = (uint8_t)(t413 == ((uint8_t)25ULL));
                    if (!t414) {
                        goto gm_lb15;
                    }
                    {
                        memmove(((uint8_t *)&F.l25), (((uint8_t *)gm_h227) + 16), 56);
                    }
                    {
                        memmove(((uint8_t *)&F.l26), ((((uint8_t *)gm_h227) + 16) + 64), 48);
                    }
                    {
                        void * t415 = F.l0;
                        void * t416 = GM_LD(void *, (((uint8_t *)t415) + 16));
                        gm_t88rcucg1b7uk t417 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t416, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l26))));
                        F.l27 = t417;
                    }
                    void * t418 = F.l7;
                    gm_t88rcucg1b7uk t419 = F.l27;
                    uint64_t t420 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t418, t419);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l28 = t420;
                    uint64_t t421 = F.l28;
                    uint8_t t422 = (t421 > ((uint64_t)0ULL));
                    if (t422) {
                        void * t423 = F.l0;
                        uint8_t t424 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t423, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l26)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        if (t424) {
                            void * t425 = F.l0;
                            gm_tl874t2atnlh3 t426 = F.l6;
                            gm_b0_1 t427 = gm_f_lc_store_p508g39((void *)NULL, cx, NULL, t425, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l25)), &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l26)), t426);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            {
                                {
                                    uint8_t t428 = GM_LD(uint8_t, (((uint8_t *)&F.l26) + 0));
                                    uint8_t t429 = (uint8_t)(t428 == ((uint8_t)4ULL));
                                    if (!t429) {
                                        goto gm_lb17;
                                    }
                                    uint64_t t430 = GM_LD(uint64_t, ((((uint8_t *)&F.l25) + 40) + 8));
                                    uint8_t t431 = ((t430 == ((uint64_t)0ULL)));
                                    if (!t431) {
                                        goto gm_lb17;
                                    }
                                    uint8_t t432 = GM_LD(uint8_t, (((uint8_t *)&F.l25) + 0));
                                    uint8_t t433 = (uint8_t)(t432 == ((uint8_t)0ULL));
                                    if (!t433) {
                                        goto gm_lb17;
                                    }
                                    uint32_t t434 = GM_LD(uint32_t, (((uint8_t *)&F.l25) + 8));
                                    F.l29 = t434;
                                    void * t435 = F.l0;
                                    void * t436 = GM_LD(void *, (((uint8_t *)t435) + 8));
                                    void * t437 = GM_LD(void *, (((uint8_t *)t436) + 112));
                                    uint64_t t438 = GM_LD(uint64_t, ((((uint8_t *)t436) + 112) + 8));
                                    uint32_t t439 = F.l29;
                                    if ((uintptr_t)t439 >= (uintptr_t)(t438)) gm_trap_index((uintptr_t)t439, t438, gm_srct8vis9r8b4d9, 336, 95);
                                    uint8_t t440 = GM_LD(uint8_t, (((uint8_t *)t437) + (uintptr_t)t439 * 1));
                                    uint8_t t441 = (uint8_t)!t440;
                                    if (!t441) {
                                        goto gm_lb17;
                                    }
                                    void * t442 = F.l0;
                                    void * t443 = F.l7;
                                    gm_t9qkh0rsooc8d t444 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)t443) + 16));
                                    uint8_t t445 = GM_LD(uint8_t, (((uint8_t *)&t444) + 0));
                                    uint8_t t446 = (uint8_t)((t445 == ((uint8_t)0ULL)));
                                    gm_t9qkh0rsooc8d t447;
                                    GM_ST(uint8_t, ((uint8_t *)&t447 + 0), ((uint8_t)0ULL));
                                    if (t446) {
                                        F.l319 = ((uint8_t)170ULL);
                                    } else {
                                        F.l319 = ((uint8_t)0ULL);
                                    }
                                    uint8_t t448 = F.l319;
                                    gm_thhc5dhmsi8pk t449;
                                    memset(&t449, 0, sizeof t449);
                                    GM_ST(uint8_t, ((uint8_t *)&t449 + 0), ((uint8_t)9ULL));
                                    GM_ST(uint8_t, ((uint8_t *)&t449 + 8), t448);
                                    gm_b16_8 t450 = gm_f_empty_slice_fa4sjvq_2();
                                    void * t451 = F.l0;
                                    void * t452 = GM_LD(void *, (((uint8_t *)t451) + 8));
                                    void * t453 = GM_LD(void *, (((uint8_t *)t452) + 64));
                                    uint64_t t454 = GM_LD(uint64_t, ((((uint8_t *)t452) + 64) + 8));
                                    uint32_t t455 = F.l29;
                                    if ((uintptr_t)t455 >= (uintptr_t)(t454)) gm_trap_index((uintptr_t)t455, t454, gm_srct8vis9r8b4d9, 338, 98);
                                    uint64_t t456 = GM_LD(uint64_t, (((uint8_t *)t453) + (uintptr_t)t455 * 8));
                                    uint32_t t457 = (uint32_t)t456;
                                    gm_t88rcucg1b7uk t458 = F.l27;
                                    gm_tl874t2atnlh3 t459 = F.l6;
                                    gm_tj2m9dbh1ekv6 t460;
                                    GM_ST(uint8_t, (uint8_t *)&t460 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t460 + 2, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t460 + 0), ((uint8_t)2ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t460 + 4), t457);
                                    gm_b0_1 t461 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t442, &t449, t450, t460, t458, t459, ((uint8_t)0));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb16;
                                }
gm_lb17:;
                                {
                                    void * t462 = F.l0;
                                    gm_t9rfq1ocel0om t463 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t462, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l26)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l30 = t463;
                                }
                                {
                                    void * t464 = F.l0;
                                    gm_t9rfq1ocel0om t465 = F.l30;
                                    gm_tlg23kb3oj23s t466 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l25));
                                    uint32_t t467 = gm_f_arg_at_q821du9(t465);
                                    uint64_t t468 = F.l28;
                                    gm_tl874t2atnlh3 t469 = F.l6;
                                    gm_b0_1 t470 = gm_f_lc_put_6s63lt6((void *)NULL, cx, NULL, t464, &t466, t467, t468, t469);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                            }
gm_lb16:;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t471 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t472 = (uint8_t)(t471 == ((uint8_t)2ULL));
                    if (!t472) {
                        goto gm_lb18;
                    }
                    uint32_t t473 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l31 = t473;
                    {
                        memmove(((uint8_t *)&F.l32), ((((uint8_t *)gm_h227) + 16) + 8), 56);
                    }
                    void * t474 = F.l0;
                    uint32_t t475 = F.l31;
                    void * t476 = F.l5;
                    gm_t9805qtonbsag t477 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t474, t475, t476);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l33 = t477;
                    uint8_t t478 = GM_LD(uint8_t, (((uint8_t *)&F.l33) + 4));
                    if (t478) {
                        F.l8 = ((uint64_t)2ULL);
                    }
                    {
                        void * t479 = F.l0;
                        uint32_t t480 = GM_LD(uint32_t, ((uint8_t *)&F.l33));
                        gm_tl874t2atnlh3 t481 = F.l6;
                        gm_b0_1 t482 = gm_f_lc_addr_vu86l1m((void *)NULL, cx, NULL, t479, t480, &(*(gm_tlg23kb3oj23s *)((uint8_t *)&F.l32)), t481);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    {
                        uint8_t t483 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                        uint8_t t484 = (uint8_t)(t483 == ((uint8_t)3ULL));
                        if (!t484) {
                            goto gm_lb19;
                        }
                        uint32_t t485 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                        F.l34 = t485;
                        gm_ts6oqppjh0ba3 t486 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)gm_h227) + 16) + 4));
                        F.l35 = t486;
                        memmove(((uint8_t *)&F.l36), ((((uint8_t *)gm_h227) + 16) + 16), 48);
                        memmove(((uint8_t *)&F.l37), ((((uint8_t *)gm_h227) + 16) + 64), 48);
                        void * t487 = F.l0;
                        void * t488 = GM_LD(void *, (((uint8_t *)t487) + 16));
                        gm_t88rcucg1b7uk t489 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t488, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l36))));
                        F.l38 = t489;
                        void * t490 = F.l7;
                        gm_t88rcucg1b7uk t491 = F.l38;
                        void * t492 = F.l0;
                        void * t493 = GM_LD(void *, (((uint8_t *)t492) + 16));
                        void * t494 = GM_LD(void *, (((uint8_t *)t493) + 24));
                        uint64_t t495 = GM_LD(uint64_t, ((((uint8_t *)t493) + 24) + 8));
                        uint32_t t496 = F.l34;
                        if ((uintptr_t)t496 >= (uintptr_t)(t495)) gm_trap_index((uintptr_t)t496, t495, gm_srct8vis9r8b4d9, 352, 34);
                        gm_t88rcucg1b7uk t497 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t494) + (uintptr_t)t496 * 4));
                        gm_ts6oqppjh0ba3 t498 = F.l35;
                        gm_f_lir_bin_vdmrrg1((void *)&F.l320, (void *)NULL, cx, NULL, t490, t491, t497, t498);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t499 = (uint8_t)((((uint8_t *)&F.l320))[16] != 0);
                        if (t499) {
                            gm_ts9v2d95l5o0u t500 = GM_LD(gm_ts9v2d95l5o0u, ((uint8_t *)&F.l320));
                            F.l40 = t500;
                        } else {
                            {
                                void * t501 = F.l0;
                                gm_ts6oqppjh0ba3 t502 = F.l35;
                                gm_t88rcucg1b7uk t503 = F.l38;
                                void * t504 = F.l0;
                                void * t505 = GM_LD(void *, (((uint8_t *)t504) + 16));
                                gm_t88rcucg1b7uk t506 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t505, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l37))));
                                gm_t5gklsu2t6jdp t507;
                                GM_ST(uint16_t, (uint8_t *)&t507 + 2, 0);
                                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t507 + 0), t502);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t507 + 4), t503);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t507 + 8), t506);
                                gm_b16_8 t508 = F.l1;
                                uint64_t t509 = F.l2;
                                uint32_t t510 = F.l34;
                                void * t511 = F.l0;
                                gm_t7b7esi3n9r90 t512 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l36));
                                gm_t7b7esi3n9r90 t513 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l37));
                                gm_t9ht437qjakp3 t514;
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t514 + 0), t512);
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t514 + 48), t513);
                                gm_thhc5dhmsi8pk t515;
                                memset(&t515, 0, sizeof t515);
                                GM_ST(uint8_t, ((uint8_t *)&t515 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_t5gklsu2t6jdp, ((uint8_t *)&t515 + 8), t507);
                                F.l39 = t514;
                                void * t516 = (void *)((uint8_t *)&F.l39);
                                uint64_t t517 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t518;
                                GM_ST(void *, (uint8_t *)&t518, (void *)(((uint8_t *)t516 + (uintptr_t)((uint64_t)0ULL) * 48)));
                                GM_ST(uintptr_t, (uint8_t *)&t518 + 8, (uintptr_t)(t517));
                                gm_b16_8 t519 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t511, t518);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t520 = F.l6;
                                void * t521 = (void *)((uint8_t *)&F.l8);
                                gm_b0_1 t522 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t501, &t515, t508, t509, t510, t519, t520, t521);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t523 = F.l0;
                            uint32_t t524 = F.l4;
                            uint64_t t525 = F.l8;
                            uint64_t t526 = gm_f_lc_end_9c1i3j2((void *)NULL, cx, NULL, t523, t524, t525);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t526;
                            goto gm_fret;
                        }
                        void * t527 = F.l0;
                        uint32_t t528 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t527, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l36)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l41 = t528;
                        void * t529 = F.l0;
                        uint32_t t530 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t529, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l37)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l42 = t530;
                        {
                            {
                                {
                                    {
                                        uint8_t t531 = GM_LD(uint8_t, (((uint8_t *)&F.l40) + 0));
                                        uint8_t t532 = (uint8_t)(t531 == ((uint8_t)2ULL));
                                        if (!t532) {
                                            goto gm_lb23;
                                        }
                                        F.l321 = ((uint8_t)1);
                                        goto gm_lb22;
                                    }
gm_lb23:;
                                    {
                                        F.l321 = ((uint8_t)0);
                                        goto gm_lb22;
                                    }
gm_lb24:;
                                    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 359, 16);
                                }
gm_lb22:;
                                uint8_t t533 = F.l321;
                                if (!t533) {
                                    goto gm_lb21;
                                }
                                void * t534 = F.l0;
                                uint32_t t535 = F.l34;
                                void * t536 = F.l5;
                                uint8_t t537 = gm_f_lc_fuses_djir0s1(t534, t535, t536);
                                if (!t537) {
                                    goto gm_lb21;
                                }
                                {
                                    {
                                        uint8_t t538 = GM_LD(uint8_t, (((uint8_t *)&F.l40) + 0));
                                        uint8_t t539 = (uint8_t)(t538 == ((uint8_t)2ULL));
                                        if (!t539) {
                                            goto gm_lb26;
                                        }
                                        gm_tmn7n0n9raou5 t540 = GM_LD(gm_tmn7n0n9raou5, (((uint8_t *)&F.l40) + 4));
                                        F.l43 = t540;
                                        uint8_t t541 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l5)) != 0);
                                        if (t541) {
                                            void * t542 = GM_LD(void *, ((uint8_t *)&F.l5));
                                            F.l44 = t542;
                                        } else {
                                            gm_trap("reached `@unreachable()`", gm_srct8vis9r8b4d9, 361, 31);
                                        }
                                        void * t543 = F.l0;
                                        uint32_t t544 = F.l4;
                                        gm_b0_1 t545 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t543, t544);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t546 = F.l44;
                                        {
                                            {
                                                uint8_t t547 = GM_LD(uint8_t, (((uint8_t *)t546) + 0));
                                                uint8_t t548 = (uint8_t)(t547 == ((uint8_t)29ULL));
                                                if (!t548) {
                                                    goto gm_lb28;
                                                }
                                                F.l322 = ((uint8_t)1);
                                                goto gm_lb27;
                                            }
gm_lb28:;
                                            {
                                                F.l322 = ((uint8_t)0);
                                                goto gm_lb27;
                                            }
gm_lb29:;
                                            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 363, 20);
                                        }
gm_lb27:;
                                        uint8_t t549 = F.l322;
                                        if (t549) {
                                            void * t550 = F.l0;
                                            void * t551 = F.l0;
                                            uint32_t t552 = GM_LD(uint32_t, (((uint8_t *)t551) + 296));
                                            gm_b0_1 t553 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t550, t552);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t554 = F.l0;
                                            void * t555 = F.l0;
                                            uint32_t t556 = GM_LD(uint32_t, (((uint8_t *)t555) + 296));
                                            uint32_t r557; bool o558 = __builtin_add_overflow(t556, ((uint32_t)1ULL), &r557);
                                            if (o558) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 366, 21);
                                            uint32_t t559 = r557;
                                            GM_ST(uint32_t, (((uint8_t *)t554) + 296), t559);
                                        }
                                        void * t560 = F.l0;
                                        void * t561 = F.l44;
                                        gm_ts6oqppjh0ba3 t562 = F.l35;
                                        gm_tmn7n0n9raou5 t563 = F.l43;
                                        uint32_t t564 = F.l41;
                                        uint32_t t565 = F.l42;
                                        gm_b0_1 t566 = gm_f_lc_branch_cmp_775e26t((void *)NULL, cx, NULL, t560, t561, t562, t563, t564, t565);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t567 = F.l0;
                                        gm_b0_1 t568 = gm_f_lc_skip_fused_1pg0bqt((void *)NULL, cx, NULL, t567);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = ((uint64_t)2ULL);
                                        goto gm_fret;
                                    }
gm_lb26:;
                                    gm_trap("reached `@unreachable()`", gm_srct8vis9r8b4d9, 360, 39);
                                }
gm_lb25:;
                            }
gm_lb21:;
                        }
gm_lb20:;
                        void * t569 = F.l0;
                        uint32_t t570 = F.l34;
                        void * t571 = F.l5;
                        gm_t9805qtonbsag t572 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t569, t570, t571);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l45 = t572;
                        uint8_t t573 = GM_LD(uint8_t, (((uint8_t *)&F.l45) + 4));
                        if (t573) {
                            F.l8 = ((uint64_t)2ULL);
                        }
                        void * t574 = F.l0;
                        void * t575 = F.l0;
                        void * t576 = GM_LD(void *, (((uint8_t *)t575) + 16));
                        void * t577 = GM_LD(void *, (((uint8_t *)t576) + 24));
                        uint64_t t578 = GM_LD(uint64_t, ((((uint8_t *)t576) + 24) + 8));
                        uint32_t t579 = F.l34;
                        if ((uintptr_t)t579 >= (uintptr_t)(t578)) gm_trap_index((uintptr_t)t579, t578, gm_srct8vis9r8b4d9, 374, 28);
                        gm_t88rcucg1b7uk t580 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t577) + (uintptr_t)t579 * 4));
                        gm_tl874t2atnlh3 t581 = F.l6;
                        void * t582 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t574, t580, t581);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l46 = t582;
                        {
                            {
                                uint8_t t583 = GM_LD(uint8_t, (((uint8_t *)&F.l40) + 0));
                                uint8_t t584 = (uint8_t)(t583 == ((uint8_t)0ULL));
                                if (!t584) {
                                    goto gm_lb31;
                                }
                                uint8_t t585 = GM_LD(uint8_t, (((uint8_t *)&F.l40) + 4));
                                F.l47 = t585;
                                uint8_t t586 = GM_LD(uint8_t, ((((uint8_t *)&F.l40) + 4) + 1));
                                F.l48 = t586;
                                gm_ttovhfee8mf28 t587 = GM_LD(gm_ttovhfee8mf28, ((((uint8_t *)&F.l40) + 4) + 4));
                                F.l49 = t587;
                                uint32_t t588 = GM_LD(uint32_t, (((uint8_t *)&F.l49) + 4));
                                uint8_t t589 = ((t588 == ((uint32_t)64ULL)));
                                if (t589) {
                                    void * t590 = F.l0;
                                    uint8_t t591 = F.l47;
                                    uint8_t t592 = GM_LD(uint8_t, ((uint8_t *)&F.l49));
                                    uint8_t t593 = F.l48;
                                    uint32_t t594 = GM_LD(uint32_t, ((uint8_t *)&F.l45));
                                    uint32_t t595 = F.l41;
                                    uint32_t t596 = F.l42;
                                    void * t597 = F.l46;
                                    gm_ti4ei62u4i1d9 t598;
                                    GM_ST(uint8_t, (uint8_t *)&t598 + 3, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t598 + 0), t591);
                                    GM_ST(uint8_t, ((uint8_t *)&t598 + 1), t592);
                                    GM_ST(uint8_t, ((uint8_t *)&t598 + 2), t593);
                                    GM_ST(uint32_t, ((uint8_t *)&t598 + 4), t594);
                                    GM_ST(uint32_t, ((uint8_t *)&t598 + 8), t595);
                                    GM_ST(uint32_t, ((uint8_t *)&t598 + 12), t596);
                                    GM_ST(void *, ((uint8_t *)&t598 + 16), t597);
                                    gm_ti9ju7p1cvp3v t599;
                                    GM_ST(uint8_t, (uint8_t *)&t599 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t599 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t599 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t599 + 32, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t599 + 40, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t599 + 48, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t599 + 0), ((uint8_t)21ULL));
                                    GM_ST(gm_ti4ei62u4i1d9, ((uint8_t *)&t599 + 8), t598);
                                    gm_b0_1 t600 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t590, &t599);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                } else {
                                    void * t601 = F.l0;
                                    uint8_t t602 = F.l47;
                                    uint8_t t603 = GM_LD(uint8_t, ((uint8_t *)&F.l49));
                                    uint8_t t604 = F.l48;
                                    uint32_t t605 = GM_LD(uint32_t, (((uint8_t *)&F.l49) + 4));
                                    uint32_t t606 = GM_LD(uint32_t, ((uint8_t *)&F.l45));
                                    uint32_t t607 = F.l41;
                                    uint32_t t608 = F.l42;
                                    void * t609 = F.l46;
                                    gm_te4o1hd8337m3 t610;
                                    GM_ST(uint8_t, (uint8_t *)&t610 + 3, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t610 + 20, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t610 + 0), t602);
                                    GM_ST(uint8_t, ((uint8_t *)&t610 + 1), t603);
                                    GM_ST(uint8_t, ((uint8_t *)&t610 + 2), t604);
                                    GM_ST(uint32_t, ((uint8_t *)&t610 + 4), t605);
                                    GM_ST(uint32_t, ((uint8_t *)&t610 + 8), t606);
                                    GM_ST(uint32_t, ((uint8_t *)&t610 + 12), t607);
                                    GM_ST(uint32_t, ((uint8_t *)&t610 + 16), t608);
                                    GM_ST(void *, ((uint8_t *)&t610 + 24), t609);
                                    gm_ti9ju7p1cvp3v t611;
                                    GM_ST(uint8_t, (uint8_t *)&t611 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t611 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t611 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t611 + 40, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t611 + 48, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t611 + 0), ((uint8_t)22ULL));
                                    GM_ST(gm_te4o1hd8337m3, ((uint8_t *)&t611 + 8), t610);
                                    gm_b0_1 t612 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t601, &t611);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb30;
                            }
gm_lb31:;
                            {
                                uint8_t t613 = GM_LD(uint8_t, (((uint8_t *)&F.l40) + 0));
                                uint8_t t614 = (uint8_t)(t613 == ((uint8_t)1ULL));
                                if (!t614) {
                                    goto gm_lb32;
                                }
                                gm_ttovhfee8mf28 t615 = GM_LD(gm_ttovhfee8mf28, (((uint8_t *)&F.l40) + 4));
                                F.l50 = t615;
                                void * t616 = F.l7;
                                void * t617 = F.l0;
                                void * t618 = GM_LD(void *, (((uint8_t *)t617) + 16));
                                gm_t88rcucg1b7uk t619 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t618, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l37))));
                                gm_tg5lql6itufk7 t620 = gm_f_int_w_a8oe7le((void *)NULL, cx, NULL, t616, t619);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l323 = t620;
                                uint8_t t621 = (uint8_t)((((uint8_t *)&F.l323))[8] != 0);
                                if (t621) {
                                    gm_ttovhfee8mf28 t622 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&F.l323));
                                    F.l51 = t622;
                                } else {
                                    gm_ttovhfee8mf28 t623 = F.l50;
                                    F.l51 = t623;
                                }
                                {
                                    {
                                        uint8_t t624 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                                        uint8_t t625 = (uint8_t)(t624 == ((uint8_t)7ULL));
                                        if (!t625) {
                                            goto gm_lb34;
                                        }
                                        void * t626 = F.l0;
                                        uint32_t t627 = GM_LD(uint32_t, ((uint8_t *)&F.l45));
                                        uint32_t t628 = F.l41;
                                        uint32_t t629 = F.l42;
                                        gm_t51d05oujnurh t630;
                                        GM_ST(uint8_t, (uint8_t *)&t630 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t630 + 2, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t630 + 0), ((uint8_t)0ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t630 + 4), t627);
                                        GM_ST(uint32_t, ((uint8_t *)&t630 + 8), t628);
                                        GM_ST(uint32_t, ((uint8_t *)&t630 + 12), t629);
                                        gm_ti9ju7p1cvp3v t631;
                                        memset(&t631, 0, sizeof t631);
                                        GM_ST(uint8_t, ((uint8_t *)&t631 + 0), ((uint8_t)8ULL));
                                        GM_ST(gm_t51d05oujnurh, ((uint8_t *)&t631 + 8), t630);
                                        gm_b0_1 t632 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t626, &t631);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb33;
                                    }
gm_lb34:;
                                    {
                                        uint8_t t633 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                                        uint8_t t634 = (uint8_t)(t633 == ((uint8_t)8ULL));
                                        if (!t634) {
                                            goto gm_lb35;
                                        }
                                        void * t635 = F.l0;
                                        uint32_t t636 = GM_LD(uint32_t, ((uint8_t *)&F.l45));
                                        uint32_t t637 = F.l41;
                                        uint32_t t638 = F.l42;
                                        gm_t51d05oujnurh t639;
                                        GM_ST(uint8_t, (uint8_t *)&t639 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t639 + 2, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t639 + 0), ((uint8_t)1ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t639 + 4), t636);
                                        GM_ST(uint32_t, ((uint8_t *)&t639 + 8), t637);
                                        GM_ST(uint32_t, ((uint8_t *)&t639 + 12), t638);
                                        gm_ti9ju7p1cvp3v t640;
                                        memset(&t640, 0, sizeof t640);
                                        GM_ST(uint8_t, ((uint8_t *)&t640 + 0), ((uint8_t)8ULL));
                                        GM_ST(gm_t51d05oujnurh, ((uint8_t *)&t640 + 8), t639);
                                        gm_b0_1 t641 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t635, &t640);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb33;
                                    }
gm_lb35:;
                                    {
                                        uint8_t t642 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                                        uint8_t t643 = (uint8_t)(t642 == ((uint8_t)9ULL));
                                        if (!t643) {
                                            goto gm_lb36;
                                        }
                                        void * t644 = F.l0;
                                        uint32_t t645 = GM_LD(uint32_t, ((uint8_t *)&F.l45));
                                        uint32_t t646 = F.l41;
                                        uint32_t t647 = F.l42;
                                        gm_t51d05oujnurh t648;
                                        GM_ST(uint8_t, (uint8_t *)&t648 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t648 + 2, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t648 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint32_t, ((uint8_t *)&t648 + 4), t645);
                                        GM_ST(uint32_t, ((uint8_t *)&t648 + 8), t646);
                                        GM_ST(uint32_t, ((uint8_t *)&t648 + 12), t647);
                                        gm_ti9ju7p1cvp3v t649;
                                        memset(&t649, 0, sizeof t649);
                                        GM_ST(uint8_t, ((uint8_t *)&t649 + 0), ((uint8_t)8ULL));
                                        GM_ST(gm_t51d05oujnurh, ((uint8_t *)&t649 + 8), t648);
                                        gm_b0_1 t650 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t644, &t649);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb33;
                                    }
gm_lb36:;
                                    {
                                        uint8_t t651 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                                        uint8_t t652 = (uint8_t)(t651 == ((uint8_t)6ULL));
                                        if (!t652) {
                                            goto gm_lb37;
                                        }
                                        {
                                            void * t653 = F.l0;
                                            gm_ttovhfee8mf28 t654 = F.l50;
                                            gm_ttovhfee8mf28 t655 = F.l51;
                                            uint32_t t656 = GM_LD(uint32_t, ((uint8_t *)&F.l45));
                                            uint32_t t657 = F.l41;
                                            uint32_t t658 = F.l42;
                                            void * t659 = F.l46;
                                            gm_tiag95i83438g t660;
                                            GM_ST(uint32_t, (uint8_t *)&t660 + 28, 0);
                                            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t660 + 0), t654);
                                            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t660 + 8), t655);
                                            GM_ST(uint32_t, ((uint8_t *)&t660 + 16), t656);
                                            GM_ST(uint32_t, ((uint8_t *)&t660 + 20), t657);
                                            GM_ST(uint32_t, ((uint8_t *)&t660 + 24), t658);
                                            GM_ST(void *, ((uint8_t *)&t660 + 32), t659);
                                            gm_ti9ju7p1cvp3v t661;
                                            GM_ST(uint8_t, (uint8_t *)&t661 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t661 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t661 + 4, 0);
                                            GM_ST(uint64_t, (uint8_t *)&t661 + 48, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t661 + 0), ((uint8_t)9ULL));
                                            GM_ST(gm_tiag95i83438g, ((uint8_t *)&t661 + 8), t660);
                                            gm_b0_1 t662 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t653, &t661);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb33;
                                    }
gm_lb37:;
                                    {
                                        uint8_t t663 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                                        uint8_t t664 = (uint8_t)(t663 == ((uint8_t)3ULL));
                                        if (!t664) {
                                            goto gm_lb38;
                                        }
                                        gm_t9qkh0rsooc8d t665 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l35) + 1));
                                        F.l52 = t665;
                                        gm_t9qkh0rsooc8d t666 = F.l52;
                                        gm_t9qkh0rsooc8d t667;
                                        GM_ST(uint8_t, ((uint8_t *)&t667 + 0), ((uint8_t)0ULL));
                                        gm_t9qkh0rsooc8d t668;
                                        GM_ST(uint8_t, ((uint8_t *)&t668 + 0), ((uint8_t)1ULL));
                                        gm_t0am46iohlpol t669;
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t669 + 0), t667);
                                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t669 + 1), t668);
                                        uint8_t t670 = 0;
                                        if (gm_eqehhdtpeti1(((uint8_t *)&t669) + 0, ((uint8_t *)&t666))) t670 = 1;
                                        if (gm_eqehhdtpeti1(((uint8_t *)&t669) + 1, ((uint8_t *)&t666))) t670 = 1;
                                        uint8_t t671 = (uint8_t)(t670);
                                        if (t671) {
                                            void * t672 = F.l0;
                                            gm_ttovhfee8mf28 t673 = F.l50;
                                            gm_ttovhfee8mf28 t674 = F.l51;
                                            gm_t9qkh0rsooc8d t675 = F.l52;
                                            uint8_t t676 = GM_LD(uint8_t, (((uint8_t *)&t675) + 0));
                                            uint8_t t677 = (uint8_t)((t676 == ((uint8_t)1ULL)));
                                            uint32_t t678 = GM_LD(uint32_t, ((uint8_t *)&F.l45));
                                            uint32_t t679 = F.l41;
                                            uint32_t t680 = F.l42;
                                            void * t681 = F.l46;
                                            gm_thji9nptko1bl t682;
                                            GM_ST(uint8_t, (uint8_t *)&t682 + 17, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t682 + 18, 0);
                                            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t682 + 0), t673);
                                            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t682 + 8), t674);
                                            GM_ST(uint8_t, ((uint8_t *)&t682 + 16), t677);
                                            GM_ST(uint32_t, ((uint8_t *)&t682 + 20), t678);
                                            GM_ST(uint32_t, ((uint8_t *)&t682 + 24), t679);
                                            GM_ST(uint32_t, ((uint8_t *)&t682 + 28), t680);
                                            GM_ST(void *, ((uint8_t *)&t682 + 32), t681);
                                            gm_t9qkh0rsooc8d t683;
                                            GM_ST(uint8_t, ((uint8_t *)&t683 + 0), ((uint8_t)1ULL));
                                            gm_ti9ju7p1cvp3v t684;
                                            GM_ST(uint8_t, (uint8_t *)&t684 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t684 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t684 + 4, 0);
                                            GM_ST(uint64_t, (uint8_t *)&t684 + 48, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t684 + 0), ((uint8_t)10ULL));
                                            GM_ST(gm_thji9nptko1bl, ((uint8_t *)&t684 + 8), t682);
                                            gm_b0_1 t685 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t672, &t684);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        } else {
                                            void * t686 = F.l0;
                                            gm_ts6oqppjh0ba3 t687 = F.l35;
                                            gm_ttovhfee8mf28 t688 = F.l50;
                                            gm_ttovhfee8mf28 t689 = F.l51;
                                            uint32_t t690 = GM_LD(uint32_t, ((uint8_t *)&F.l45));
                                            uint32_t t691 = F.l41;
                                            uint32_t t692 = F.l42;
                                            void * t693 = F.l46;
                                            gm_t06kd2nmcgb3u t694;
                                            GM_ST(uint16_t, (uint8_t *)&t694 + 2, 0);
                                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t694 + 0), t687);
                                            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t694 + 4), t688);
                                            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t694 + 12), t689);
                                            GM_ST(uint32_t, ((uint8_t *)&t694 + 20), t690);
                                            GM_ST(uint32_t, ((uint8_t *)&t694 + 24), t691);
                                            GM_ST(uint32_t, ((uint8_t *)&t694 + 28), t692);
                                            GM_ST(void *, ((uint8_t *)&t694 + 32), t693);
                                            gm_ti9ju7p1cvp3v t695;
                                            GM_ST(uint8_t, (uint8_t *)&t695 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t695 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t695 + 4, 0);
                                            GM_ST(uint64_t, (uint8_t *)&t695 + 48, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t695 + 0), ((uint8_t)20ULL));
                                            GM_ST(gm_t06kd2nmcgb3u, ((uint8_t *)&t695 + 8), t694);
                                            gm_b0_1 t696 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t686, &t695);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb33;
                                    }
gm_lb38:;
                                    {
                                        {
                                            void * t697 = F.l0;
                                            gm_ts6oqppjh0ba3 t698 = F.l35;
                                            gm_ttovhfee8mf28 t699 = F.l50;
                                            gm_ttovhfee8mf28 t700 = F.l51;
                                            uint32_t t701 = GM_LD(uint32_t, ((uint8_t *)&F.l45));
                                            uint32_t t702 = F.l41;
                                            uint32_t t703 = F.l42;
                                            void * t704 = F.l46;
                                            gm_t06kd2nmcgb3u t705;
                                            GM_ST(uint16_t, (uint8_t *)&t705 + 2, 0);
                                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t705 + 0), t698);
                                            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t705 + 4), t699);
                                            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t705 + 12), t700);
                                            GM_ST(uint32_t, ((uint8_t *)&t705 + 20), t701);
                                            GM_ST(uint32_t, ((uint8_t *)&t705 + 24), t702);
                                            GM_ST(uint32_t, ((uint8_t *)&t705 + 28), t703);
                                            GM_ST(void *, ((uint8_t *)&t705 + 32), t704);
                                            gm_ti9ju7p1cvp3v t706;
                                            GM_ST(uint8_t, (uint8_t *)&t706 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t706 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t706 + 4, 0);
                                            GM_ST(uint64_t, (uint8_t *)&t706 + 48, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t706 + 0), ((uint8_t)20ULL));
                                            GM_ST(gm_t06kd2nmcgb3u, ((uint8_t *)&t706 + 8), t705);
                                            gm_b0_1 t707 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t697, &t706);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb33;
                                    }
gm_lb39:;
                                    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 385, 21);
                                }
gm_lb33:;
                                goto gm_lb30;
                            }
gm_lb32:;
                            {
                                uint8_t t708 = GM_LD(uint8_t, (((uint8_t *)&F.l40) + 0));
                                uint8_t t709 = (uint8_t)(t708 == ((uint8_t)2ULL));
                                if (!t709) {
                                    goto gm_lb40;
                                }
                                gm_tmn7n0n9raou5 t710 = GM_LD(gm_tmn7n0n9raou5, (((uint8_t *)&F.l40) + 4));
                                F.l53 = t710;
                                {
                                    void * t711 = F.l0;
                                    gm_ts6oqppjh0ba3 t712 = F.l35;
                                    gm_tmn7n0n9raou5 t713 = F.l53;
                                    uint32_t t714 = GM_LD(uint32_t, ((uint8_t *)&F.l45));
                                    uint32_t t715 = F.l41;
                                    uint32_t t716 = F.l42;
                                    gm_tnkql1rjn1vbj t717;
                                    GM_ST(uint16_t, (uint8_t *)&t717 + 2, 0);
                                    GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t717 + 0), t712);
                                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t717 + 4), t713);
                                    GM_ST(uint32_t, ((uint8_t *)&t717 + 12), t714);
                                    GM_ST(uint32_t, ((uint8_t *)&t717 + 16), t715);
                                    GM_ST(uint32_t, ((uint8_t *)&t717 + 20), t716);
                                    gm_ti9ju7p1cvp3v t718;
                                    GM_ST(uint8_t, (uint8_t *)&t718 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t718 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t718 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t718 + 32, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t718 + 40, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t718 + 48, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t718 + 0), ((uint8_t)26ULL));
                                    GM_ST(gm_tnkql1rjn1vbj, ((uint8_t *)&t718 + 8), t717);
                                    gm_b0_1 t719 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t711, &t718);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb30;
                            }
gm_lb40:;
                            {
                                uint8_t t720 = GM_LD(uint8_t, (((uint8_t *)&F.l40) + 0));
                                uint8_t t721 = (uint8_t)(t720 == ((uint8_t)3ULL));
                                if (!t721) {
                                    goto gm_lb41;
                                }
                                uint8_t t722 = GM_LD(uint8_t, (((uint8_t *)&F.l40) + 4));
                                F.l54 = t722;
                                void * t723 = F.l0;
                                gm_ts6oqppjh0ba3 t724 = F.l35;
                                uint8_t t725 = F.l54;
                                uint32_t t726 = GM_LD(uint32_t, ((uint8_t *)&F.l45));
                                uint32_t t727 = F.l41;
                                uint32_t t728 = F.l42;
                                gm_tfd1kqjeh4les t729;
                                GM_ST(uint8_t, (uint8_t *)&t729 + 3, 0);
                                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t729 + 0), t724);
                                GM_ST(uint8_t, ((uint8_t *)&t729 + 2), t725);
                                GM_ST(uint32_t, ((uint8_t *)&t729 + 4), t726);
                                GM_ST(uint32_t, ((uint8_t *)&t729 + 8), t727);
                                GM_ST(uint32_t, ((uint8_t *)&t729 + 12), t728);
                                gm_ti9ju7p1cvp3v t730;
                                memset(&t730, 0, sizeof t730);
                                GM_ST(uint8_t, ((uint8_t *)&t730 + 0), ((uint8_t)33ULL));
                                GM_ST(gm_tfd1kqjeh4les, ((uint8_t *)&t730 + 8), t729);
                                gm_b0_1 t731 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t723, &t730);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb30;
                            }
gm_lb41:;
                            {
                                uint8_t t732 = GM_LD(uint8_t, (((uint8_t *)&F.l40) + 0));
                                uint8_t t733 = (uint8_t)(t732 == ((uint8_t)4ULL));
                                if (!t733) {
                                    goto gm_lb42;
                                }
                                void * t734 = F.l0;
                                {
                                    {
                                        uint8_t t735 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                                        uint8_t t736 = (uint8_t)(t735 == ((uint8_t)7ULL));
                                        if (!t736) {
                                            goto gm_lb44;
                                        }
                                        F.l324 = ((uint8_t)0ULL);
                                        goto gm_lb43;
                                    }
gm_lb44:;
                                    {
                                        uint8_t t737 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                                        uint8_t t738 = (uint8_t)(t737 == ((uint8_t)8ULL));
                                        if (!t738) {
                                            goto gm_lb45;
                                        }
                                        F.l324 = ((uint8_t)1ULL);
                                        goto gm_lb43;
                                    }
gm_lb45:;
                                    {
                                        F.l324 = ((uint8_t)2ULL);
                                        goto gm_lb43;
                                    }
gm_lb46:;
                                    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 400, 40);
                                }
gm_lb43:;
                                uint8_t t739 = F.l324;
                                uint32_t t740 = GM_LD(uint32_t, ((uint8_t *)&F.l45));
                                uint32_t t741 = F.l41;
                                uint32_t t742 = F.l42;
                                gm_t51d05oujnurh t743;
                                GM_ST(uint8_t, (uint8_t *)&t743 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t743 + 2, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t743 + 0), t739);
                                GM_ST(uint32_t, ((uint8_t *)&t743 + 4), t740);
                                GM_ST(uint32_t, ((uint8_t *)&t743 + 8), t741);
                                GM_ST(uint32_t, ((uint8_t *)&t743 + 12), t742);
                                gm_ti9ju7p1cvp3v t744;
                                memset(&t744, 0, sizeof t744);
                                GM_ST(uint8_t, ((uint8_t *)&t744 + 0), ((uint8_t)8ULL));
                                GM_ST(gm_t51d05oujnurh, ((uint8_t *)&t744 + 8), t743);
                                gm_b0_1 t745 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t734, &t744);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb30;
                            }
gm_lb42:;
                            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 375, 13);
                        }
gm_lb30:;
                        goto gm_lb1;
                    }
                }
gm_lb19:;
            }
            {
                {
                    uint8_t t746 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t747 = (uint8_t)(t746 == ((uint8_t)4ULL));
                    if (!t747) {
                        goto gm_lb47;
                    }
                    uint32_t t748 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l55 = t748;
                    gm_t9qkh0rsooc8d t749 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)gm_h227) + 16) + 4));
                    F.l56 = t749;
                    {
                        memmove(((uint8_t *)&F.l57), ((((uint8_t *)gm_h227) + 16) + 16), 48);
                    }
                    {
                        void * t750 = F.l0;
                        void * t751 = GM_LD(void *, (((uint8_t *)t750) + 16));
                        gm_t88rcucg1b7uk t752 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t751, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l57))));
                        F.l58 = t752;
                    }
                    {
                        {
                            uint8_t t753 = GM_LD(uint8_t, (((uint8_t *)&F.l56) + 0));
                            uint8_t t754 = (uint8_t)(t753 == ((uint8_t)2ULL));
                            if (!t754) {
                                goto gm_lb49;
                            }
                            {
                                void * t755 = F.l7;
                                gm_t88rcucg1b7uk t756 = F.l58;
                                gm_tlehlk3mrhb8h t757;
                                gm_f_kind_htv6093((void *)&t757, t755, GM_CONV(gm_csguankko4lmhd, t756));
                                uint8_t t758 = GM_LD(uint8_t, (((uint8_t *)&t757) + 0));
                                uint8_t t759 = (uint8_t)((t758 == ((uint8_t)4ULL)));
                                gm_tlehlk3mrhb8h t760;
                                memset(&t760, 0, sizeof t760);
                                GM_ST(uint8_t, ((uint8_t *)&t760 + 0), ((uint8_t)4ULL));
                                F.l59 = t759;
                            }
                            goto gm_lb48;
                        }
gm_lb49:;
                        {
                            void * t761 = F.l7;
                            gm_t88rcucg1b7uk t762 = F.l58;
                            gm_tg5lql6itufk7 t763 = gm_f_int_w_a8oe7le((void *)NULL, cx, NULL, t761, t762);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l326 = t763;
                            {
                                {
                                    uint8_t t764 = (uint8_t)((((uint8_t *)&F.l326))[8] != 0);
                                    if (t764) {
                                        goto gm_lb52;
                                    }
                                    F.l325 = ((uint8_t)0);
                                    goto gm_lb51;
                                }
gm_lb52:;
                                {
                                    F.l325 = ((uint8_t)1);
                                    goto gm_lb51;
                                }
gm_lb53:;
                                gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 411, 22);
                            }
gm_lb51:;
                            uint8_t t765 = F.l325;
                            F.l59 = t765;
                            goto gm_lb48;
                        }
gm_lb50:;
                        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 409, 21);
                    }
gm_lb48:;
                    uint8_t t766 = F.l59;
                    uint8_t t767 = (uint8_t)!t766;
                    if (t767) {
                        {
                            void * t768 = F.l0;
                            gm_t9qkh0rsooc8d t769 = F.l56;
                            gm_t88rcucg1b7uk t770 = F.l58;
                            gm_tpicomcddikd3 t771;
                            GM_ST(uint8_t, (uint8_t *)&t771 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t771 + 2, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t771 + 0), t769);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t771 + 4), t770);
                            gm_b16_8 t772 = F.l1;
                            uint64_t t773 = F.l2;
                            uint32_t t774 = F.l55;
                            void * t775 = F.l0;
                            gm_t7b7esi3n9r90 t776 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l57));
                            gm_ts1so7r5q9o16 t777;
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t777 + 0), t776);
                            gm_thhc5dhmsi8pk t778;
                            memset(&t778, 0, sizeof t778);
                            GM_ST(uint8_t, ((uint8_t *)&t778 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tpicomcddikd3, ((uint8_t *)&t778 + 8), t771);
                            F.l60 = t777;
                            void * t779 = (void *)((uint8_t *)&F.l60);
                            uint64_t t780 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t781;
                            GM_ST(void *, (uint8_t *)&t781, (void *)(((uint8_t *)t779 + (uintptr_t)((uint64_t)0ULL) * 48)));
                            GM_ST(uintptr_t, (uint8_t *)&t781 + 8, (uintptr_t)(t780));
                            gm_b16_8 t782 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t775, t781);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tl874t2atnlh3 t783 = F.l6;
                            void * t784 = (void *)((uint8_t *)&F.l8);
                            gm_b0_1 t785 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t768, &t778, t772, t773, t774, t782, t783, t784);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t786 = F.l0;
                        uint32_t t787 = F.l4;
                        uint64_t t788 = F.l8;
                        uint64_t t789 = gm_f_lc_end_9c1i3j2((void *)NULL, cx, NULL, t786, t787, t788);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t789;
                        goto gm_fret;
                    }
                    {
                        void * t790 = F.l0;
                        uint32_t t791 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t790, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l57)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l61 = t791;
                    }
                    void * t792 = F.l0;
                    uint32_t t793 = F.l55;
                    void * t794 = F.l5;
                    gm_t9805qtonbsag t795 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t792, t793, t794);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l62 = t795;
                    uint8_t t796 = GM_LD(uint8_t, (((uint8_t *)&F.l62) + 4));
                    if (t796) {
                        F.l8 = ((uint64_t)2ULL);
                    }
                    gm_t9qkh0rsooc8d t797 = F.l56;
                    uint8_t t798 = GM_LD(uint8_t, (((uint8_t *)&t797) + 0));
                    uint8_t t799 = (uint8_t)((t798 == ((uint8_t)2ULL)));
                    gm_t9qkh0rsooc8d t800;
                    GM_ST(uint8_t, ((uint8_t *)&t800 + 0), ((uint8_t)2ULL));
                    if (t799) {
                        void * t801 = F.l0;
                        uint32_t t802 = GM_LD(uint32_t, ((uint8_t *)&F.l62));
                        uint32_t t803 = F.l61;
                        gm_tcc1rq4n1avb2 t804;
                        GM_ST(uint32_t, ((uint8_t *)&t804 + 0), t802);
                        GM_ST(uint32_t, ((uint8_t *)&t804 + 4), t803);
                        gm_ti9ju7p1cvp3v t805;
                        memset(&t805, 0, sizeof t805);
                        GM_ST(uint8_t, ((uint8_t *)&t805 + 0), ((uint8_t)28ULL));
                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t805 + 8), t804);
                        gm_b0_1 t806 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t801, &t805);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        void * t807 = F.l7;
                        gm_t88rcucg1b7uk t808 = F.l58;
                        gm_tg5lql6itufk7 t809 = gm_f_int_w_a8oe7le((void *)NULL, cx, NULL, t807, t808);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l327 = t809;
                        uint8_t t810 = (uint8_t)((((uint8_t *)&F.l327))[8] != 0);
                        if (t810) {
                            gm_ttovhfee8mf28 t811 = GM_LD(gm_ttovhfee8mf28, ((uint8_t *)&F.l327));
                            F.l63 = t811;
                        } else {
                            gm_trap("reached `@unreachable()`", gm_srct8vis9r8b4d9, 423, 37);
                        }
                        {
                            void * t812 = F.l0;
                            gm_t9qkh0rsooc8d t813 = F.l56;
                            gm_ttovhfee8mf28 t814 = F.l63;
                            uint32_t t815 = GM_LD(uint32_t, ((uint8_t *)&F.l62));
                            uint32_t t816 = F.l61;
                            void * t817 = F.l0;
                            void * t818 = F.l0;
                            void * t819 = GM_LD(void *, (((uint8_t *)t818) + 16));
                            void * t820 = GM_LD(void *, (((uint8_t *)t819) + 24));
                            uint64_t t821 = GM_LD(uint64_t, ((((uint8_t *)t819) + 24) + 8));
                            uint32_t t822 = F.l55;
                            if ((uintptr_t)t822 >= (uintptr_t)(t821)) gm_trap_index((uintptr_t)t822, t821, gm_srct8vis9r8b4d9, 424, 62);
                            gm_t88rcucg1b7uk t823 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t820) + (uintptr_t)t822 * 4));
                            gm_tl874t2atnlh3 t824 = F.l6;
                            void * t825 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t817, t823, t824);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_to7n9gnqtgp47 t826;
                            GM_ST(uint8_t, (uint8_t *)&t826 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t826 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t826 + 20, 0);
                            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t826 + 0), t813);
                            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t826 + 4), t814);
                            GM_ST(uint32_t, ((uint8_t *)&t826 + 12), t815);
                            GM_ST(uint32_t, ((uint8_t *)&t826 + 16), t816);
                            GM_ST(void *, ((uint8_t *)&t826 + 24), t825);
                            gm_ti9ju7p1cvp3v t827;
                            GM_ST(uint8_t, (uint8_t *)&t827 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t827 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t827 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t827 + 40, 0);
                            GM_ST(uint64_t, (uint8_t *)&t827 + 48, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t827 + 0), ((uint8_t)29ULL));
                            GM_ST(gm_to7n9gnqtgp47, ((uint8_t *)&t827 + 8), t826);
                            gm_b0_1 t828 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t812, &t827);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb1;
                }
gm_lb47:;
                {
                    uint8_t t829 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t830 = (uint8_t)(t829 == ((uint8_t)5ULL));
                    if (!t830) {
                        goto gm_lb54;
                    }
                    uint32_t t831 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l64 = t831;
                    uint8_t t832 = GM_LD(uint8_t, ((((uint8_t *)gm_h227) + 16) + 4));
                    F.l65 = t832;
                    {
                        memmove(((uint8_t *)&F.l66), ((((uint8_t *)gm_h227) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l67), ((((uint8_t *)gm_h227) + 16) + 64), 48);
                    }
                    {
                        void * t833 = F.l0;
                        void * t834 = GM_LD(void *, (((uint8_t *)t833) + 16));
                        gm_t88rcucg1b7uk t835 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t834, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l66))));
                        F.l68 = t835;
                    }
                    void * t836 = F.l7;
                    gm_t88rcucg1b7uk t837 = F.l68;
                    gm_tbgiuvo2j5vcs t838 = gm_f_word_cmp_s2rbdbn((void *)NULL, cx, NULL, t836, t837);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l328 = t838;
                    uint8_t t839 = (uint8_t)((((uint8_t *)&F.l328))[8] != 0);
                    if (t839) {
                        gm_tmn7n0n9raou5 t840 = GM_LD(gm_tmn7n0n9raou5, ((uint8_t *)&F.l328));
                        F.l70 = t840;
                    } else {
                        {
                            void * t841 = F.l0;
                            uint8_t t842 = F.l65;
                            gm_t88rcucg1b7uk t843 = F.l68;
                            gm_tbngattl1fo51 t844;
                            GM_ST(uint8_t, (uint8_t *)&t844 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t844 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t844 + 0), t842);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t844 + 4), t843);
                            gm_b16_8 t845 = F.l1;
                            uint64_t t846 = F.l2;
                            uint32_t t847 = F.l64;
                            void * t848 = F.l0;
                            gm_t7b7esi3n9r90 t849 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l66));
                            gm_t7b7esi3n9r90 t850 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l67));
                            gm_t9ht437qjakp3 t851;
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t851 + 0), t849);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t851 + 48), t850);
                            gm_thhc5dhmsi8pk t852;
                            memset(&t852, 0, sizeof t852);
                            GM_ST(uint8_t, ((uint8_t *)&t852 + 0), ((uint8_t)2ULL));
                            GM_ST(gm_tbngattl1fo51, ((uint8_t *)&t852 + 8), t844);
                            F.l69 = t851;
                            void * t853 = (void *)((uint8_t *)&F.l69);
                            uint64_t t854 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t855;
                            GM_ST(void *, (uint8_t *)&t855, (void *)(((uint8_t *)t853 + (uintptr_t)((uint64_t)0ULL) * 48)));
                            GM_ST(uintptr_t, (uint8_t *)&t855 + 8, (uintptr_t)(t854));
                            gm_b16_8 t856 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t848, t855);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tl874t2atnlh3 t857 = F.l6;
                            void * t858 = (void *)((uint8_t *)&F.l8);
                            gm_b0_1 t859 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t841, &t852, t845, t846, t847, t856, t857, t858);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t860 = F.l0;
                        uint32_t t861 = F.l4;
                        uint64_t t862 = F.l8;
                        uint64_t t863 = gm_f_lc_end_9c1i3j2((void *)NULL, cx, NULL, t860, t861, t862);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t863;
                        goto gm_fret;
                    }
                    {
                        void * t864 = F.l0;
                        uint32_t t865 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t864, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l66)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l71 = t865;
                    }
                    {
                        void * t866 = F.l0;
                        uint32_t t867 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t866, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l67)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l72 = t867;
                    }
                    void * t868 = F.l0;
                    uint32_t t869 = F.l64;
                    void * t870 = F.l5;
                    uint8_t t871 = gm_f_lc_fuses_djir0s1(t868, t869, t870);
                    if (t871) {
                        uint8_t t872 = (uint8_t)(GM_LD(void *, ((uint8_t *)&F.l5)) != 0);
                        if (t872) {
                            void * t873 = GM_LD(void *, ((uint8_t *)&F.l5));
                            F.l73 = t873;
                        } else {
                            gm_trap("reached `@unreachable()`", gm_srct8vis9r8b4d9, 436, 31);
                        }
                        void * t874 = F.l0;
                        uint32_t t875 = F.l4;
                        gm_b0_1 t876 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t874, t875);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t877 = F.l73;
                        {
                            {
                                uint8_t t878 = GM_LD(uint8_t, (((uint8_t *)t877) + 0));
                                uint8_t t879 = (uint8_t)(t878 == ((uint8_t)29ULL));
                                if (!t879) {
                                    goto gm_lb56;
                                }
                                F.l329 = ((uint8_t)1);
                                goto gm_lb55;
                            }
gm_lb56:;
                            {
                                F.l329 = ((uint8_t)0);
                                goto gm_lb55;
                            }
gm_lb57:;
                            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 438, 20);
                        }
gm_lb55:;
                        uint8_t t880 = F.l329;
                        if (t880) {
                            void * t881 = F.l0;
                            void * t882 = F.l0;
                            uint32_t t883 = GM_LD(uint32_t, (((uint8_t *)t882) + 296));
                            gm_b0_1 t884 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t881, t883);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t885 = F.l0;
                            void * t886 = F.l0;
                            uint32_t t887 = GM_LD(uint32_t, (((uint8_t *)t886) + 296));
                            uint32_t r888; bool o889 = __builtin_add_overflow(t887, ((uint32_t)1ULL), &r888);
                            if (o889) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 440, 21);
                            uint32_t t890 = r888;
                            GM_ST(uint32_t, (((uint8_t *)t885) + 296), t890);
                        }
                        void * t891 = F.l0;
                        void * t892 = F.l73;
                        gm_tmn7n0n9raou5 t893 = F.l70;
                        uint8_t t894 = F.l65;
                        uint32_t t895 = F.l71;
                        uint32_t t896 = F.l72;
                        gm_b0_1 t897 = gm_f_lc_branch_eq_n73tc39((void *)NULL, cx, NULL, t891, t892, t893, t894, t895, t896);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t898 = F.l0;
                        gm_b0_1 t899 = gm_f_lc_skip_fused_1pg0bqt((void *)NULL, cx, NULL, t898);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = ((uint64_t)2ULL);
                        goto gm_fret;
                    }
                    void * t900 = F.l0;
                    uint32_t t901 = F.l64;
                    void * t902 = F.l5;
                    gm_t9805qtonbsag t903 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t900, t901, t902);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l74 = t903;
                    uint8_t t904 = GM_LD(uint8_t, (((uint8_t *)&F.l74) + 4));
                    if (t904) {
                        F.l8 = ((uint64_t)2ULL);
                    }
                    {
                        void * t905 = F.l0;
                        gm_tmn7n0n9raou5 t906 = F.l70;
                        uint8_t t907 = F.l65;
                        uint32_t t908 = GM_LD(uint32_t, ((uint8_t *)&F.l74));
                        uint32_t t909 = F.l71;
                        uint32_t t910 = F.l72;
                        gm_tufm7evi61pnh t911;
                        GM_ST(uint8_t, (uint8_t *)&t911 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t911 + 10, 0);
                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t911 + 0), t906);
                        GM_ST(uint8_t, ((uint8_t *)&t911 + 8), t907);
                        GM_ST(uint32_t, ((uint8_t *)&t911 + 12), t908);
                        GM_ST(uint32_t, ((uint8_t *)&t911 + 16), t909);
                        GM_ST(uint32_t, ((uint8_t *)&t911 + 20), t910);
                        gm_ti9ju7p1cvp3v t912;
                        GM_ST(uint8_t, (uint8_t *)&t912 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t912 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t912 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t912 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t912 + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&t912 + 48, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t912 + 0), ((uint8_t)27ULL));
                        GM_ST(gm_tufm7evi61pnh, ((uint8_t *)&t912 + 8), t911);
                        gm_b0_1 t913 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t905, &t912);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb54:;
                {
                    {
                        uint8_t t914 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                        uint8_t t915 = (uint8_t)(t914 == ((uint8_t)6ULL));
                        if (!t915) {
                            goto gm_lb58;
                        }
                        uint32_t t916 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                        F.l75 = t916;
                        gm_tmn7n0n9raou5 t917 = GM_LD(gm_tmn7n0n9raou5, ((((uint8_t *)gm_h227) + 16) + 4));
                        F.l76 = t917;
                        memmove(((uint8_t *)&F.l77), ((((uint8_t *)gm_h227) + 16) + 16), 48);
                        void * t918 = F.l0;
                        void * t919 = GM_LD(void *, (((uint8_t *)t918) + 16));
                        gm_t88rcucg1b7uk t920 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t919, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l77))));
                        F.l78 = t920;
                        void * t921 = F.l7;
                        gm_tmn7n0n9raou5 t922 = F.l76;
                        gm_t88rcucg1b7uk t923 = F.l78;
                        void * t924 = F.l0;
                        void * t925 = GM_LD(void *, (((uint8_t *)t924) + 16));
                        void * t926 = GM_LD(void *, (((uint8_t *)t925) + 24));
                        uint64_t t927 = GM_LD(uint64_t, ((((uint8_t *)t925) + 24) + 8));
                        uint32_t t928 = F.l75;
                        if ((uintptr_t)t928 >= (uintptr_t)(t927)) gm_trap_index((uintptr_t)t928, t927, gm_srct8vis9r8b4d9, 452, 43);
                        gm_t88rcucg1b7uk t929 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t926) + (uintptr_t)t928 * 4));
                        gm_f_lir_coerce_t7sb5ak((void *)&F.l330, (void *)NULL, cx, NULL, t921, t922, t923, t929);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t930 = (uint8_t)((((uint8_t *)&F.l330))[20] != 0);
                        if (t930) {
                            memmove(((uint8_t *)&F.l88), ((uint8_t *)&F.l330), 20);
                        } else {
                            {
                                {
                                    uint8_t t931 = GM_LD(uint8_t, (((uint8_t *)&F.l76) + 0));
                                    uint8_t t932 = (uint8_t)(t931 == ((uint8_t)2ULL));
                                    if (!t932) {
                                        goto gm_lb60;
                                    }
                                    gm_t9qkh0rsooc8d t933;
                                    GM_ST(uint8_t, ((uint8_t *)&t933 + 0), ((uint8_t)1ULL));
                                    gm_taari1s0m51a7 t934;
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t934), t933);
                                    ((uint8_t *)&t934)[1] = 1;
                                    F.l79 = t934;
                                    goto gm_lb59;
                                }
gm_lb60:;
                                {
                                    uint8_t t935 = GM_LD(uint8_t, (((uint8_t *)&F.l76) + 0));
                                    uint8_t t936 = (uint8_t)(t935 == ((uint8_t)3ULL));
                                    if (!t936) {
                                        goto gm_lb61;
                                    }
                                    gm_t9qkh0rsooc8d t937;
                                    GM_ST(uint8_t, ((uint8_t *)&t937 + 0), ((uint8_t)2ULL));
                                    gm_taari1s0m51a7 t938;
                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t938), t937);
                                    ((uint8_t *)&t938)[1] = 1;
                                    F.l79 = t938;
                                    goto gm_lb59;
                                }
gm_lb61:;
                                {
                                    gm_taari1s0m51a7 t939;
                                    memset(&t939, 0, sizeof t939);
                                    F.l79 = t939;
                                    goto gm_lb59;
                                }
gm_lb62:;
                                gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 453, 33);
                            }
gm_lb59:;
                            {
                                {
                                    uint8_t t940 = (uint8_t)((((uint8_t *)&F.l79))[1] != 0);
                                    if (!t940) {
                                        goto gm_lb64;
                                    }
                                    gm_t9qkh0rsooc8d t941 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)&F.l79));
                                    F.l80 = t941;
                                    void * t942 = F.l0;
                                    uint32_t t943 = F.l75;
                                    gm_t9qkh0rsooc8d t944 = F.l80;
                                    void * t945 = F.l5;
                                    void * t946 = (void *)((uint8_t *)&F.l8);
                                    uint8_t t947 = gm_f_lc_wrap_knn3rjb((void *)NULL, cx, NULL, t942, t943, t944, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l77)), t945, t946);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t948 = (uint8_t)!t947;
                                    if (t948) {
                                        void * t949 = F.l0;
                                        gm_tmn7n0n9raou5 t950 = F.l76;
                                        gm_t88rcucg1b7uk t951 = F.l78;
                                        gm_tm7p68clol9c3 t952;
                                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t952 + 0), t950);
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t952 + 8), t951);
                                        gm_b16_8 t953 = F.l1;
                                        uint64_t t954 = F.l2;
                                        uint32_t t955 = F.l75;
                                        void * t956 = F.l0;
                                        gm_t7b7esi3n9r90 t957 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l77));
                                        gm_ts1so7r5q9o16 t958;
                                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t958 + 0), t957);
                                        gm_thhc5dhmsi8pk t959;
                                        memset(&t959, 0, sizeof t959);
                                        GM_ST(uint8_t, ((uint8_t *)&t959 + 0), ((uint8_t)4ULL));
                                        GM_ST(gm_tm7p68clol9c3, ((uint8_t *)&t959 + 8), t952);
                                        F.l81 = t958;
                                        void * t960 = (void *)((uint8_t *)&F.l81);
                                        uint64_t t961 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                        gm_b16_8 t962;
                                        GM_ST(void *, (uint8_t *)&t962, (void *)(((uint8_t *)t960 + (uintptr_t)((uint64_t)0ULL) * 48)));
                                        GM_ST(uintptr_t, (uint8_t *)&t962 + 8, (uintptr_t)(t961));
                                        gm_b16_8 t963 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t956, t962);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tl874t2atnlh3 t964 = F.l6;
                                        void * t965 = (void *)((uint8_t *)&F.l8);
                                        gm_b0_1 t966 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t949, &t959, t953, t954, t955, t963, t964, t965);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t967 = F.l0;
                                    uint32_t t968 = F.l4;
                                    uint64_t t969 = F.l8;
                                    uint64_t t970 = gm_f_lc_end_9c1i3j2((void *)NULL, cx, NULL, t967, t968, t969);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t970;
                                    goto gm_fret;
                                }
gm_lb64:;
                            }
gm_lb63:;
                            {
                                {
                                    {
                                        gm_tmn7n0n9raou5 t971 = F.l76;
                                        gm_tmn7n0n9raou5 t972;
                                        GM_ST(uint8_t, (uint8_t *)&t972 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t972 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t972 + 4, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t972 + 0), ((uint8_t)8ULL));
                                        gm_tmn7n0n9raou5 t973;
                                        GM_ST(uint8_t, (uint8_t *)&t973 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t973 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t973 + 4, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t973 + 0), ((uint8_t)10ULL));
                                        gm_tmn7n0n9raou5 t974;
                                        GM_ST(uint8_t, (uint8_t *)&t974 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t974 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t974 + 4, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t974 + 0), ((uint8_t)12ULL));
                                        gm_tnj2fm376v8gd t975;
                                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t975 + 0), t972);
                                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t975 + 8), t973);
                                        GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t975 + 16), t974);
                                        uint8_t t976 = 0;
                                        if (gm_eqcmo75g2ssd(((uint8_t *)&t975) + 0, ((uint8_t *)&t971))) t976 = 1;
                                        if (gm_eqcmo75g2ssd(((uint8_t *)&t975) + 8, ((uint8_t *)&t971))) t976 = 1;
                                        if (gm_eqcmo75g2ssd(((uint8_t *)&t975) + 16, ((uint8_t *)&t971))) t976 = 1;
                                        uint8_t t977 = (uint8_t)(t976);
                                        if (!t977) {
                                            goto gm_lb66;
                                        }
                                    }
                                    void * t978 = F.l7;
                                    gm_t88rcucg1b7uk t979 = F.l78;
                                    uint64_t t980 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t978, t979);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t981 = F.l7;
                                    void * t982 = F.l0;
                                    void * t983 = GM_LD(void *, (((uint8_t *)t982) + 16));
                                    void * t984 = GM_LD(void *, (((uint8_t *)t983) + 24));
                                    uint64_t t985 = GM_LD(uint64_t, ((((uint8_t *)t983) + 24) + 8));
                                    uint32_t t986 = F.l75;
                                    if ((uintptr_t)t986 >= (uintptr_t)(t985)) gm_trap_index((uintptr_t)t986, t985, gm_srct8vis9r8b4d9, 464, 94);
                                    gm_t88rcucg1b7uk t987 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t984) + (uintptr_t)t986 * 4));
                                    uint64_t t988 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t981, t987);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t989 = ((t980 == t988));
                                    if (!t989) {
                                        goto gm_lb66;
                                    }
                                    void * t990 = F.l7;
                                    gm_t88rcucg1b7uk t991 = F.l78;
                                    uint64_t t992 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t990, t991);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t993 = (t992 > ((uint64_t)8ULL));
                                    if (!t993) {
                                        goto gm_lb66;
                                    }
                                    {
                                        void * t994 = F.l0;
                                        gm_t9rfq1ocel0om t995 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t994, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l77)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l82 = t995;
                                    }
                                    {
                                        void * t996 = F.l0;
                                        void * t997 = F.l0;
                                        uint32_t t998 = F.l75;
                                        uint32_t t999 = gm_f_lc_slot_3qjtefo(t997, t998);
                                        gm_t9rfq1ocel0om t1000 = F.l82;
                                        uint32_t t1001 = gm_f_arg_at_q821du9(t1000);
                                        void * t1002 = F.l7;
                                        gm_t88rcucg1b7uk t1003 = F.l78;
                                        uint64_t t1004 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t1002, t1003);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        if (!((uint64_t)(t1004) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 467, 66);
                                        uint32_t t1005 = (uint32_t)t1004;
                                        gm_tl874t2atnlh3 t1006;
                                        GM_ST(uint32_t, ((uint8_t *)&t1006 + 0), t999);
                                        GM_ST(uint32_t, ((uint8_t *)&t1006 + 4), t1001);
                                        GM_ST(uint32_t, ((uint8_t *)&t1006 + 8), t1005);
                                        gm_ti9ju7p1cvp3v t1007;
                                        memset(&t1007, 0, sizeof t1007);
                                        GM_ST(uint8_t, ((uint8_t *)&t1007 + 0), ((uint8_t)60ULL));
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1007 + 8), t1006);
                                        gm_b0_1 t1008 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t996, &t1007);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    void * t1009 = F.l0;
                                    uint32_t t1010 = F.l4;
                                    uint64_t t1011 = F.l8;
                                    uint64_t t1012 = gm_f_lc_end_9c1i3j2((void *)NULL, cx, NULL, t1009, t1010, t1011);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t1012;
                                    goto gm_fret;
                                }
gm_lb66:;
                            }
gm_lb65:;
                            {
                                {
                                    gm_tmn7n0n9raou5 t1013 = F.l76;
                                    uint8_t t1014 = GM_LD(uint8_t, (((uint8_t *)&t1013) + 0));
                                    uint8_t t1015 = (uint8_t)((t1014 == ((uint8_t)9ULL)));
                                    if (!t1015) {
                                        goto gm_lb68;
                                    }
                                    void * t1016 = F.l7;
                                    void * t1017 = F.l0;
                                    void * t1018 = GM_LD(void *, (((uint8_t *)t1017) + 16));
                                    void * t1019 = GM_LD(void *, (((uint8_t *)t1018) + 24));
                                    uint64_t t1020 = GM_LD(uint64_t, ((((uint8_t *)t1018) + 24) + 8));
                                    uint32_t t1021 = F.l75;
                                    if ((uintptr_t)t1021 >= (uintptr_t)(t1020)) gm_trap_index((uintptr_t)t1021, t1020, gm_srct8vis9r8b4d9, 470, 56);
                                    gm_t88rcucg1b7uk t1022 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1019) + (uintptr_t)t1021 * 4));
                                    gm_tmn7n0n9raou5 t1023;
                                    GM_ST(uint8_t, (uint8_t *)&t1023 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t1023 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t1023 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t1023 + 0), ((uint8_t)9ULL));
                                    uint64_t t1024 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t1016, t1022);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t1025 = (t1024 > ((uint64_t)8ULL));
                                    if (!t1025) {
                                        goto gm_lb68;
                                    }
                                    void * t1026 = F.l0;
                                    uint8_t t1027 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t1026, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l77)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    if (!t1027) {
                                        goto gm_lb68;
                                    }
                                    {
                                        {
                                            {
                                                void * t1028 = F.l7;
                                                gm_t88rcucg1b7uk t1029 = F.l78;
                                                gm_f_kind_htv6093((void *)&F.l331, t1028, GM_CONV(gm_csguankko4lmhd, t1029));
                                            }
                                            uint8_t t1030 = GM_LD(uint8_t, (((uint8_t *)&F.l331) + 0));
                                            uint8_t t1031 = (uint8_t)(t1030 == ((uint8_t)8ULL));
                                            if (!t1031) {
                                                goto gm_lb70;
                                            }
                                            gm_t88rcucg1b7uk t1032 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l331) + 8) + 4));
                                            F.l83 = t1032;
                                            {
                                                void * t1033 = F.l7;
                                                gm_t88rcucg1b7uk t1034 = F.l83;
                                                gm_f_kind_htv6093((void *)&F.l332, t1033, GM_CONV(gm_csguankko4lmhd, t1034));
                                            }
                                            uint8_t t1035 = GM_LD(uint8_t, (((uint8_t *)&F.l332) + 0));
                                            uint8_t t1036 = (uint8_t)(t1035 == ((uint8_t)11ULL));
                                            if (!t1036) {
                                                goto gm_lb70;
                                            }
                                            uint64_t t1037 = GM_LD(uint64_t, (((uint8_t *)&F.l332) + 8));
                                            F.l84 = t1037;
                                            void * t1038 = F.l0;
                                            uint32_t t1039 = F.l75;
                                            uint32_t t1040 = gm_f_lc_slot_3qjtefo(t1038, t1039);
                                            F.l85 = t1040;
                                            void * t1041 = F.l7;
                                            uint64_t t1042 = GM_LD(uint64_t, (((uint8_t *)t1041) + 104));
                                            if (!((uint64_t)(t1042) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 473, 31);
                                            uint32_t t1043 = (uint32_t)t1042;
                                            F.l86 = t1043;
                                            {
                                                void * t1044 = F.l0;
                                                uint32_t t1045 = F.l85;
                                                uint32_t t1046 = F.l86;
                                                void * t1047 = F.l0;
                                                uint32_t t1048 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t1047, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l77)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tl874t2atnlh3 t1049;
                                                GM_ST(uint32_t, ((uint8_t *)&t1049 + 0), t1045);
                                                GM_ST(uint32_t, ((uint8_t *)&t1049 + 4), t1046);
                                                GM_ST(uint32_t, ((uint8_t *)&t1049 + 8), t1048);
                                                gm_ti9ju7p1cvp3v t1050;
                                                memset(&t1050, 0, sizeof t1050);
                                                GM_ST(uint8_t, ((uint8_t *)&t1050 + 0), ((uint8_t)62ULL));
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1050 + 8), t1049);
                                                gm_b0_1 t1051 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1044, &t1050);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            {
                                                void * t1052 = F.l0;
                                                uint32_t t1053 = F.l85;
                                                uint32_t t1054 = F.l86;
                                                uint32_t r1055; bool o1056 = __builtin_add_overflow(t1053, t1054, &r1055);
                                                if (o1056) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 475, 42);
                                                uint32_t t1057 = r1055;
                                                uint32_t t1058 = F.l86;
                                                void * t1059 = F.l0;
                                                void * t1060 = (void *)(((uint8_t *)t1059) + 200);
                                                uint64_t t1061 = F.l84;
                                                gm_t9805qtonbsag t1062 = gm_f_get_bjkgton(t1060, t1061);
                                                F.l334 = t1062;
                                                uint8_t t1063 = (uint8_t)((((uint8_t *)&F.l334))[4] != 0);
                                                if (t1063) {
                                                    uint32_t t1064 = GM_LD(uint32_t, ((uint8_t *)&F.l334));
                                                    F.l333 = t1064;
                                                } else {
                                                    F.l333 = ((uint32_t)4294967295ULL);
                                                }
                                                uint32_t t1065 = F.l333;
                                                gm_tl874t2atnlh3 t1066;
                                                GM_ST(uint32_t, ((uint8_t *)&t1066 + 0), t1057);
                                                GM_ST(uint32_t, ((uint8_t *)&t1066 + 4), t1058);
                                                GM_ST(uint32_t, ((uint8_t *)&t1066 + 8), t1065);
                                                gm_ti9ju7p1cvp3v t1067;
                                                memset(&t1067, 0, sizeof t1067);
                                                GM_ST(uint8_t, ((uint8_t *)&t1067 + 0), ((uint8_t)62ULL));
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t1067 + 8), t1066);
                                                gm_b0_1 t1068 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1052, &t1067);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            void * t1069 = F.l0;
                                            uint32_t t1070 = F.l4;
                                            uint64_t t1071 = F.l8;
                                            uint64_t t1072 = gm_f_lc_end_9c1i3j2((void *)NULL, cx, NULL, t1069, t1070, t1071);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = t1072;
                                            goto gm_fret;
                                        }
gm_lb70:;
                                    }
gm_lb69:;
                                    goto gm_lb67;
                                }
gm_lb68:;
                            }
gm_lb67:;
                            {
                                void * t1073 = F.l0;
                                gm_tmn7n0n9raou5 t1074 = F.l76;
                                gm_t88rcucg1b7uk t1075 = F.l78;
                                gm_tm7p68clol9c3 t1076;
                                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t1076 + 0), t1074);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t1076 + 8), t1075);
                                gm_b16_8 t1077 = F.l1;
                                uint64_t t1078 = F.l2;
                                uint32_t t1079 = F.l75;
                                void * t1080 = F.l0;
                                gm_t7b7esi3n9r90 t1081 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l77));
                                gm_ts1so7r5q9o16 t1082;
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1082 + 0), t1081);
                                gm_thhc5dhmsi8pk t1083;
                                memset(&t1083, 0, sizeof t1083);
                                GM_ST(uint8_t, ((uint8_t *)&t1083 + 0), ((uint8_t)4ULL));
                                GM_ST(gm_tm7p68clol9c3, ((uint8_t *)&t1083 + 8), t1076);
                                F.l87 = t1082;
                                void * t1084 = (void *)((uint8_t *)&F.l87);
                                uint64_t t1085 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t1086;
                                GM_ST(void *, (uint8_t *)&t1086, (void *)(((uint8_t *)t1084 + (uintptr_t)((uint64_t)0ULL) * 48)));
                                GM_ST(uintptr_t, (uint8_t *)&t1086 + 8, (uintptr_t)(t1085));
                                gm_b16_8 t1087 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t1080, t1086);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t1088 = F.l6;
                                void * t1089 = (void *)((uint8_t *)&F.l8);
                                gm_b0_1 t1090 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t1073, &t1083, t1077, t1078, t1079, t1087, t1088, t1089);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t1091 = F.l0;
                            uint32_t t1092 = F.l4;
                            uint64_t t1093 = F.l8;
                            uint64_t t1094 = gm_f_lc_end_9c1i3j2((void *)NULL, cx, NULL, t1091, t1092, t1093);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t1094;
                            goto gm_fret;
                        }
                        memmove(((uint8_t *)&F.l88), ((uint8_t *)&F.l88), 20);
                        void * t1095 = F.l0;
                        uint32_t t1096 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t1095, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l77)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l89 = t1096;
                        void * t1097 = F.l0;
                        uint32_t t1098 = F.l75;
                        void * t1099 = F.l5;
                        gm_t9805qtonbsag t1100 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t1097, t1098, t1099);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l90 = t1100;
                        uint8_t t1101 = GM_LD(uint8_t, (((uint8_t *)&F.l90) + 4));
                        if (t1101) {
                            F.l8 = ((uint64_t)2ULL);
                        }
                        uint8_t t1102 = GM_LD(uint8_t, ((uint8_t *)&F.l88));
                        if (t1102) {
                            uint32_t t1103 = F.l89;
                            uint32_t t1104 = GM_LD(uint32_t, ((uint8_t *)&F.l90));
                            uint8_t t1105 = (!(t1103 == t1104));
                            if (t1105) {
                                void * t1106 = F.l0;
                                uint32_t t1107 = GM_LD(uint32_t, ((uint8_t *)&F.l90));
                                uint32_t t1108 = F.l89;
                                gm_tcc1rq4n1avb2 t1109;
                                GM_ST(uint32_t, ((uint8_t *)&t1109 + 0), t1107);
                                GM_ST(uint32_t, ((uint8_t *)&t1109 + 4), t1108);
                                gm_ti9ju7p1cvp3v t1110;
                                memset(&t1110, 0, sizeof t1110);
                                GM_ST(uint8_t, ((uint8_t *)&t1110 + 0), ((uint8_t)67ULL));
                                GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t1110 + 8), t1109);
                                gm_b0_1 t1111 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1106, &t1110);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        } else {
                            void * t1112 = F.l0;
                            gm_ttovhfee8mf28 t1113 = GM_LD(gm_ttovhfee8mf28, (((uint8_t *)&F.l88) + 4));
                            gm_ttovhfee8mf28 t1114 = GM_LD(gm_ttovhfee8mf28, (((uint8_t *)&F.l88) + 12));
                            uint32_t t1115 = GM_LD(uint32_t, ((uint8_t *)&F.l90));
                            uint32_t t1116 = F.l89;
                            gm_t15hmfia7l7vj t1117;
                            GM_ST(uint8_t, (uint8_t *)&t1117 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1117 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t1117 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t1117 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1117 + 0), ((uint8_t)0ULL));
                            gm_tknqtkodnrrqf t1118;
                            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t1118 + 0), t1117);
                            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t1118 + 12), t1113);
                            GM_ST(gm_ttovhfee8mf28, ((uint8_t *)&t1118 + 20), t1114);
                            GM_ST(uint32_t, ((uint8_t *)&t1118 + 28), t1115);
                            GM_ST(uint32_t, ((uint8_t *)&t1118 + 32), t1116);
                            gm_ti9ju7p1cvp3v t1119;
                            GM_ST(uint8_t, (uint8_t *)&t1119 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1119 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t1119 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&t1119 + 44, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1119 + 48, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1119 + 0), ((uint8_t)30ULL));
                            GM_ST(gm_tknqtkodnrrqf, ((uint8_t *)&t1119 + 8), t1118);
                            gm_b0_1 t1120 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1112, &t1119);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb1;
                    }
                }
gm_lb58:;
                {
                    uint8_t t1121 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1122 = (uint8_t)(t1121 == ((uint8_t)7ULL));
                    if (!t1122) {
                        goto gm_lb71;
                    }
                    gm_t9805qtonbsag t1123 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)gm_h227) + 16));
                    F.l91 = t1123;
                    gm_t15hmfia7l7vj t1124 = GM_LD(gm_t15hmfia7l7vj, ((((uint8_t *)gm_h227) + 16) + 8));
                    F.l92 = t1124;
                    gm_b16_8 t1125 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 24));
                    F.l93 = t1125;
                    void * t1126 = F.l0;
                    gm_b16_8 t1127 = F.l1;
                    uint64_t t1128 = F.l2;
                    gm_t9805qtonbsag t1129 = F.l91;
                    gm_t15hmfia7l7vj t1130 = F.l92;
                    gm_b16_8 t1131 = F.l93;
                    gm_b16_8 t1132 = GM_LD(gm_b16_8, ((uint8_t *)&t1131));
                    gm_tl874t2atnlh3 t1133 = F.l6;
                    void * t1134 = (void *)((uint8_t *)&F.l8);
                    gm_b0_1 t1135 = gm_f_lc_builtin_c96sclp((void *)NULL, cx, NULL, t1126, t1127, t1128, t1129, t1130, t1132, t1133, t1134);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb71:;
                {
                    uint8_t t1136 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1137 = (uint8_t)(t1136 == ((uint8_t)8ULL));
                    if (!t1137) {
                        goto gm_lb72;
                    }
                    gm_t9805qtonbsag t1138 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)gm_h227) + 16));
                    F.l94 = t1138;
                    memmove(((uint8_t *)&F.l95), ((((uint8_t *)gm_h227) + 16) + 16), 64);
                    gm_b16_8 t1139 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 80));
                    F.l96 = t1139;
                    void * t1140 = F.l7;
                    void * t1141 = GM_LD(void *, (((uint8_t *)t1140) + 8));
                    void * t1142 = (void *)(((uint8_t *)t1141) + 8);
                    gm_t88rcucg1b7uk t1143 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t1142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l97 = t1143;
                    {
                        {
                            uint8_t t1144 = (uint8_t)((((uint8_t *)&F.l94))[4] != 0);
                            if (!t1144) {
                                goto gm_lb74;
                            }
                            uint32_t t1145 = GM_LD(uint32_t, ((uint8_t *)&F.l94));
                            F.l98 = t1145;
                            void * t1146 = F.l0;
                            void * t1147 = GM_LD(void *, (((uint8_t *)t1146) + 16));
                            void * t1148 = GM_LD(void *, (((uint8_t *)t1147) + 24));
                            uint64_t t1149 = GM_LD(uint64_t, ((((uint8_t *)t1147) + 24) + 8));
                            uint32_t t1150 = F.l98;
                            if ((uintptr_t)t1150 >= (uintptr_t)(t1149)) gm_trap_index((uintptr_t)t1150, t1149, gm_srct8vis9r8b4d9, 494, 29);
                            gm_t88rcucg1b7uk t1151 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1148) + (uintptr_t)t1150 * 4));
                            F.l97 = t1151;
                            goto gm_lb73;
                        }
gm_lb74:;
                    }
gm_lb73:;
                    {
                        {
                            uint8_t t1152 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                            uint8_t t1153 = (uint8_t)(t1152 == ((uint8_t)0ULL));
                            if (!t1153) {
                                goto gm_lb76;
                            }
                            uint32_t t1154 = GM_LD(uint32_t, (((uint8_t *)&F.l95) + 16));
                            F.l99 = t1154;
                            {
                                gm_trqfvmjtt4sij t1155;
                                gm_f_list_6oos54v_2((void *)&t1155, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l100 = t1155;
                            }
                            gm_b16_8 t1156 = F.l96;
                            F.l101 = t1156;
                            F.l102 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t1157 = F.l102;
                                    uint64_t t1158 = GM_LD(uint64_t, (((uint8_t *)&F.l101) + 8));
                                    uint8_t t1159 = (t1157 < t1158);
                                    if (!t1159) {
                                        goto gm_lb77;
                                    }
                                    {
                                        void * t1160 = GM_LD(void *, ((uint8_t *)&F.l101));
                                        uint64_t t1161 = GM_LD(uint64_t, (((uint8_t *)&F.l101) + 8));
                                        uint64_t t1162 = F.l102;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l103), (((uint8_t *)t1160) + (uintptr_t)t1162 * 48), 48);
                                                }
                                                {
                                                    void * t1163 = (void *)((uint8_t *)&F.l100);
                                                    void * t1164 = F.l0;
                                                    gm_t9rfq1ocel0om t1165 = gm_f_lc_call_arg_fmohgpk((void *)NULL, cx, NULL, t1164, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l103)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t1166 = gm_f_push_jis5lhu_2((void *)NULL, cx, NULL, t1163, t1165);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb80;
                                            }
gm_lb81:;
                                            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 498, 21);
                                        }
gm_lb80:;
                                    }
gm_lb79:;
                                    uint64_t t1167 = F.l102;
                                    uint64_t t1168 = (uint64_t)((uint64_t)t1167 + (uint64_t)((uint64_t)1ULL));
                                    F.l102 = t1168;
                                }
                            }
gm_lb77:;
                            void * t1169 = F.l0;
                            gm_t9805qtonbsag t1170 = F.l94;
                            void * t1171 = F.l5;
                            void * t1172 = (void *)((uint8_t *)&F.l8);
                            gm_tj2m9dbh1ekv6 t1173 = gm_f_lc_call_dest_ad3eac5((void *)NULL, cx, NULL, t1169, t1170, t1171, t1172);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l104 = t1173;
                            {
                                void * t1174 = F.l0;
                                uint32_t t1175 = F.l99;
                                gm_b16_8 t1176 = GM_LD(gm_b16_8, ((uint8_t *)&F.l100));
                                gm_tj2m9dbh1ekv6 t1177 = F.l104;
                                void * t1178 = F.l0;
                                gm_t88rcucg1b7uk t1179 = F.l97;
                                gm_tl874t2atnlh3 t1180 = F.l6;
                                void * t1181 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t1178, t1179, t1180);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_thaddei6om6bp t1182;
                                GM_ST(uint32_t, (uint8_t *)&t1182 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t1182 + 0), t1175);
                                GM_ST(gm_b16_8, ((uint8_t *)&t1182 + 8), t1176);
                                GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t1182 + 24), t1177);
                                GM_ST(void *, ((uint8_t *)&t1182 + 32), t1181);
                                gm_ti9ju7p1cvp3v t1183;
                                GM_ST(uint8_t, (uint8_t *)&t1183 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1183 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1183 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1183 + 48, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1183 + 0), ((uint8_t)56ULL));
                                GM_ST(gm_thaddei6om6bp, ((uint8_t *)&t1183 + 8), t1182);
                                gm_b0_1 t1184 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1174, &t1183);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb75;
                        }
gm_lb76:;
                        {
                            uint8_t t1185 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                            uint8_t t1186 = (uint8_t)(t1185 == ((uint8_t)1ULL));
                            if (!t1186) {
                                goto gm_lb82;
                            }
                            {
                                memmove(((uint8_t *)&F.l105), (((uint8_t *)&F.l95) + 16), 48);
                            }
                            {
                                void * t1187 = F.l0;
                                gm_t9rfq1ocel0om t1188 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t1187, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l105)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint32_t t1189 = gm_f_arg_at_q821du9(t1188);
                                F.l106 = t1189;
                            }
                            {
                                gm_trqfvmjtt4sij t1190;
                                gm_f_list_6oos54v_2((void *)&t1190, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l107 = t1190;
                            }
                            gm_b16_8 t1191 = F.l96;
                            F.l108 = t1191;
                            F.l109 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t1192 = F.l109;
                                    uint64_t t1193 = GM_LD(uint64_t, (((uint8_t *)&F.l108) + 8));
                                    uint8_t t1194 = (t1192 < t1193);
                                    if (!t1194) {
                                        goto gm_lb83;
                                    }
                                    {
                                        void * t1195 = GM_LD(void *, ((uint8_t *)&F.l108));
                                        uint64_t t1196 = GM_LD(uint64_t, (((uint8_t *)&F.l108) + 8));
                                        uint64_t t1197 = F.l109;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l110), (((uint8_t *)t1195) + (uintptr_t)t1197 * 48), 48);
                                                }
                                                {
                                                    void * t1198 = (void *)((uint8_t *)&F.l107);
                                                    void * t1199 = F.l0;
                                                    gm_t9rfq1ocel0om t1200 = gm_f_lc_call_arg_fmohgpk((void *)NULL, cx, NULL, t1199, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l110)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t1201 = gm_f_push_jis5lhu_2((void *)NULL, cx, NULL, t1198, t1200);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb86;
                                            }
gm_lb87:;
                                            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 505, 21);
                                        }
gm_lb86:;
                                    }
gm_lb85:;
                                    uint64_t t1202 = F.l109;
                                    uint64_t t1203 = (uint64_t)((uint64_t)t1202 + (uint64_t)((uint64_t)1ULL));
                                    F.l109 = t1203;
                                }
                            }
gm_lb83:;
                            void * t1204 = F.l0;
                            gm_t9805qtonbsag t1205 = F.l94;
                            void * t1206 = F.l5;
                            void * t1207 = (void *)((uint8_t *)&F.l8);
                            gm_tj2m9dbh1ekv6 t1208 = gm_f_lc_call_dest_ad3eac5((void *)NULL, cx, NULL, t1204, t1205, t1206, t1207);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l111 = t1208;
                            {
                                void * t1209 = F.l0;
                                uint32_t t1210 = F.l106;
                                void * t1211 = F.l0;
                                void * t1212 = F.l0;
                                void * t1213 = GM_LD(void *, (((uint8_t *)t1212) + 16));
                                gm_t88rcucg1b7uk t1214 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t1213, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l105))));
                                gm_tl874t2atnlh3 t1215 = F.l6;
                                void * t1216 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t1211, t1214, t1215);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t1217 = GM_LD(gm_b16_8, ((uint8_t *)&F.l107));
                                gm_tj2m9dbh1ekv6 t1218 = F.l111;
                                void * t1219 = F.l0;
                                gm_t88rcucg1b7uk t1220 = F.l97;
                                gm_tl874t2atnlh3 t1221 = F.l6;
                                void * t1222 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t1219, t1220, t1221);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t9ka92sj5labh t1223;
                                GM_ST(uint32_t, (uint8_t *)&t1223 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t1223 + 0), t1210);
                                GM_ST(void *, ((uint8_t *)&t1223 + 8), t1216);
                                GM_ST(gm_b16_8, ((uint8_t *)&t1223 + 16), t1217);
                                GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t1223 + 32), t1218);
                                GM_ST(void *, ((uint8_t *)&t1223 + 40), t1222);
                                gm_ti9ju7p1cvp3v t1224;
                                GM_ST(uint8_t, (uint8_t *)&t1224 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1224 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1224 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1224 + 0), ((uint8_t)57ULL));
                                GM_ST(gm_t9ka92sj5labh, ((uint8_t *)&t1224 + 8), t1223);
                                gm_b0_1 t1225 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1209, &t1224);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb75;
                        }
gm_lb82:;
                        {
                            uint8_t t1226 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                            uint8_t t1227 = (uint8_t)(t1226 == ((uint8_t)2ULL));
                            if (!t1227) {
                                goto gm_lb88;
                            }
                            {
                                memmove(((uint8_t *)&F.l112), (((uint8_t *)&F.l95) + 16), 24);
                            }
                            uint32_t t1228 = GM_LD(uint32_t, ((((uint8_t *)&F.l95) + 16) + 24));
                            F.l113 = t1228;
                            {
                                gm_trqfvmjtt4sij t1229;
                                gm_f_list_6oos54v_2((void *)&t1229, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l114 = t1229;
                            }
                            gm_b16_8 t1230 = F.l96;
                            F.l115 = t1230;
                            F.l116 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t1231 = F.l116;
                                    uint64_t t1232 = GM_LD(uint64_t, (((uint8_t *)&F.l115) + 8));
                                    uint8_t t1233 = (t1231 < t1232);
                                    if (!t1233) {
                                        goto gm_lb89;
                                    }
                                    {
                                        void * t1234 = GM_LD(void *, ((uint8_t *)&F.l115));
                                        uint64_t t1235 = GM_LD(uint64_t, (((uint8_t *)&F.l115) + 8));
                                        uint64_t t1236 = F.l116;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l117), (((uint8_t *)t1234) + (uintptr_t)t1236 * 48), 48);
                                                }
                                                {
                                                    void * t1237 = (void *)((uint8_t *)&F.l114);
                                                    void * t1238 = F.l0;
                                                    gm_t9rfq1ocel0om t1239 = gm_f_lc_call_arg_fmohgpk((void *)NULL, cx, NULL, t1238, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l117)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t1240 = gm_f_push_jis5lhu_2((void *)NULL, cx, NULL, t1237, t1239);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb92;
                                            }
gm_lb93:;
                                            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 511, 21);
                                        }
gm_lb92:;
                                    }
gm_lb91:;
                                    uint64_t t1241 = F.l116;
                                    uint64_t t1242 = (uint64_t)((uint64_t)t1241 + (uint64_t)((uint64_t)1ULL));
                                    F.l116 = t1242;
                                }
                            }
gm_lb89:;
                            void * t1243 = F.l0;
                            gm_t9805qtonbsag t1244 = F.l94;
                            void * t1245 = F.l5;
                            void * t1246 = (void *)((uint8_t *)&F.l8);
                            gm_tj2m9dbh1ekv6 t1247 = gm_f_lc_call_dest_ad3eac5((void *)NULL, cx, NULL, t1243, t1244, t1245, t1246);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l118 = t1247;
                            {
                                void * t1248 = F.l0;
                                uint32_t t1249 = F.l113;
                                void * t1250 = F.l0;
                                gm_b16_8 t1251 = F.l96;
                                gm_b16_8 t1252 = GM_LD(gm_b16_8, ((uint8_t *)&t1251));
                                gm_tl874t2atnlh3 t1253 = F.l6;
                                gm_tiilmfd16v3fc t1254 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&F.l112));
                                gm_b16_8 t1255 = gm_f_lc_type_nodes_ulgejq1((void *)NULL, cx, NULL, t1250, t1252, t1253);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tf4r0415i49d1 t1256;
                                GM_ST(uint32_t, (uint8_t *)&t1256 + 28, 0);
                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t1256 + 0), t1254);
                                GM_ST(uint32_t, ((uint8_t *)&t1256 + 24), t1249);
                                GM_ST(gm_b16_8, ((uint8_t *)&t1256 + 32), t1255);
                                gm_t88rcucg1b7uk t1257 = F.l97;
                                gm_tl874t2atnlh3 t1258 = F.l6;
                                gm_tonfvq9tuagj7 t1259;
                                GM_ST(uint8_t, (uint8_t *)&t1259 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1259 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1259 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1259 + 0), ((uint8_t)2ULL));
                                GM_ST(gm_tf4r0415i49d1, ((uint8_t *)&t1259 + 8), t1256);
                                void * t1260 = gm_f_lc_op_node_pdmklio((void *)NULL, cx, NULL, t1248, &t1259, t1257, t1258);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l119 = t1260;
                            }
                            {
                                void * t1261 = F.l0;
                                gm_b16_8 t1262 = GM_LD(gm_b16_8, ((uint8_t *)&F.l114));
                                gm_tj2m9dbh1ekv6 t1263 = F.l118;
                                void * t1264 = F.l119;
                                gm_tbeu0qv6bbs2s t1265;
                                GM_ST(gm_b16_8, ((uint8_t *)&t1265 + 0), t1262);
                                GM_ST(gm_tj2m9dbh1ekv6, ((uint8_t *)&t1265 + 16), t1263);
                                GM_ST(void *, ((uint8_t *)&t1265 + 24), t1264);
                                gm_ti9ju7p1cvp3v t1266;
                                GM_ST(uint8_t, (uint8_t *)&t1266 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1266 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1266 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1266 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1266 + 48, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1266 + 0), ((uint8_t)59ULL));
                                GM_ST(gm_tbeu0qv6bbs2s, ((uint8_t *)&t1266 + 8), t1265);
                                gm_b0_1 t1267 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1261, &t1266);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb75;
                        }
gm_lb88:;
                        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 495, 13);
                    }
gm_lb75:;
                    goto gm_lb1;
                }
gm_lb72:;
            }
            {
                {
                    uint8_t t1268 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1269 = (uint8_t)(t1268 == ((uint8_t)9ULL));
                    if (!t1269) {
                        goto gm_lb94;
                    }
                    uint32_t t1270 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l120 = t1270;
                    gm_b16_8 t1271 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 8));
                    F.l121 = t1271;
                    void * t1272 = F.l0;
                    gm_b16_8 t1273 = F.l1;
                    uint64_t t1274 = F.l2;
                    uint32_t t1275 = F.l120;
                    gm_b16_8 t1276 = F.l121;
                    gm_b16_8 t1277 = GM_LD(gm_b16_8, ((uint8_t *)&t1276));
                    gm_tl874t2atnlh3 t1278 = F.l6;
                    void * t1279 = (void *)((uint8_t *)&F.l8);
                    gm_b0_1 t1280 = gm_f_lc_aggregate_isjdjq0((void *)NULL, cx, NULL, t1272, t1273, t1274, t1275, t1277, t1278, t1279);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb94:;
                {
                    uint8_t t1281 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1282 = (uint8_t)(t1281 == ((uint8_t)10ULL));
                    if (!t1282) {
                        goto gm_lb95;
                    }
                    uint32_t t1283 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l122 = t1283;
                    gm_b16_8 t1284 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 8));
                    F.l123 = t1284;
                    uint8_t t1285 = GM_LD(uint8_t, ((((uint8_t *)gm_h227) + 16) + 24));
                    F.l124 = t1285;
                    void * t1286 = F.l0;
                    void * t1287 = GM_LD(void *, (((uint8_t *)t1286) + 16));
                    void * t1288 = GM_LD(void *, (((uint8_t *)t1287) + 24));
                    uint64_t t1289 = GM_LD(uint64_t, ((((uint8_t *)t1287) + 24) + 8));
                    uint32_t t1290 = F.l122;
                    if ((uintptr_t)t1290 >= (uintptr_t)(t1289)) gm_trap_index((uintptr_t)t1290, t1289, gm_srct8vis9r8b4d9, 520, 18);
                    gm_t88rcucg1b7uk t1291 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1288) + (uintptr_t)t1290 * 4));
                    F.l125 = t1291;
                    void * t1292 = F.l7;
                    gm_t88rcucg1b7uk t1293 = F.l125;
                    uint64_t t1294 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t1292, t1293);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l126 = t1294;
                    uint8_t t1295 = F.l124;
                    if (t1295) {
                        gm_b16_8 t1296 = F.l123;
                        memset(&F.l127, 0, sizeof F.l127);
                        GM_ST(uint8_t, ((uint8_t *)&F.l127 + 0), ((uint8_t)4ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&F.l127 + 8), t1296);
                    } else {
                        gm_b16_8 t1297 = F.l123;
                        memset(&F.l127, 0, sizeof F.l127);
                        GM_ST(uint8_t, ((uint8_t *)&F.l127 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&F.l127 + 8), t1297);
                    }
                    void * t1298 = F.l7;
                    gm_tl874t2atnlh3 t1299 = F.l6;
                    gm_b16_8 t1300 = F.l123;
                    uint8_t t1301 = F.l124;
                    gm_f_string_literal_337m6cd((void *)&F.l335, (void *)NULL, cx, NULL, t1298, t1299, t1300, t1301);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t1302 = (uint8_t)!((((uint8_t *)&F.l335))[0] != 0);
                    if (t1302) {
                        uint64_t t1303 = GM_LD(uint64_t, (((uint8_t *)&F.l335) + 8));
                        gm_tf5srh4mp4b3i t1304;
                        GM_ST(uint8_t, (uint8_t *)&t1304 + 9, 0);
                        GM_ST(uint16_t, (uint8_t *)&t1304 + 10, 0);
                        GM_ST(uint32_t, (uint8_t *)&t1304 + 12, 0);
                        GM_ST(uint64_t, ((uint8_t *)&t1304), t1303);
                        ((uint8_t *)&t1304)[8] = 1;
                        F.l128 = t1304;
                    } else {
                        gm_tf5srh4mp4b3i t1305;
                        memset(&t1305, 0, sizeof t1305);
                        F.l128 = t1305;
                    }
                    {
                        {
                            uint8_t t1306 = (uint8_t)((((uint8_t *)&F.l128))[8] != 0);
                            if (!t1306) {
                                goto gm_lb97;
                            }
                            uint64_t t1307 = GM_LD(uint64_t, ((uint8_t *)&F.l128));
                            F.l129 = t1307;
                            uint64_t t1308 = F.l126;
                            uint8_t t1309 = (t1308 > ((uint64_t)8ULL));
                            if (!t1309) {
                                goto gm_lb97;
                            }
                            uint8_t t1310 = F.l124;
                            uint8_t t1311 = (uint8_t)!t1310;
                            if (!t1311) {
                                goto gm_lb97;
                            }
                            {
                                uint64_t t1312 = F.l126;
                                uint64_t t1313 = gm_f_us_cuv01fp(t1312);
                                gm_b16_8 t1314 = gm_f_make_fill_jpvm0kc((void *)NULL, cx, NULL, t1313, ((uint8_t)0ULL), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k9lrk3munne)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l130 = t1314;
                            }
                            void * t1315 = F.l7;
                            gm_b16_8 t1316 = F.l130;
                            uint64_t t1317 = F.l129;
                            uint64_t t1318 = GM_LD(uint64_t, (((uint8_t *)&F.l123) + 8));
                            uint64_t t1319 = (uint64_t)t1318;
                            gm_f_put_slice_ko14loi(t1315, t1316, t1317, t1319);
                            {
                                void * t1320 = F.l0;
                                void * t1321 = F.l0;
                                uint32_t t1322 = F.l122;
                                uint32_t t1323 = gm_f_lc_slot_3qjtefo(t1321, t1322);
                                gm_b16_8 t1324 = F.l130;
                                gm_b16_8 t1325 = GM_LD(gm_b16_8, ((uint8_t *)&t1324));
                                gm_tiilmfd16v3fc t1326;
                                GM_ST(uint32_t, (uint8_t *)&t1326 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t1326 + 0), t1323);
                                GM_ST(gm_b16_8, ((uint8_t *)&t1326 + 8), t1325);
                                gm_ti9ju7p1cvp3v t1327;
                                GM_ST(uint8_t, (uint8_t *)&t1327 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1327 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1327 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1327 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1327 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1327 + 48, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1327 + 0), ((uint8_t)63ULL));
                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t1327 + 8), t1326);
                                gm_b0_1 t1328 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1320, &t1327);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb96;
                        }
gm_lb97:;
                        {
                            {
                                uint8_t t1329 = (uint8_t)((((uint8_t *)&F.l128))[8] != 0);
                                if (!t1329) {
                                    goto gm_lb99;
                                }
                                uint64_t t1330 = GM_LD(uint64_t, ((uint8_t *)&F.l128));
                                F.l131 = t1330;
                                uint8_t t1331 = F.l124;
                                if (!t1331) {
                                    goto gm_lb99;
                                }
                                uint64_t t1332 = F.l126;
                                uint8_t t1333 = (t1332 <= ((uint64_t)8ULL));
                                if (!t1333) {
                                    goto gm_lb99;
                                }
                                void * t1334 = F.l0;
                                uint32_t t1335 = F.l122;
                                void * t1336 = F.l5;
                                gm_t9805qtonbsag t1337 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t1334, t1335, t1336);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l132 = t1337;
                                uint8_t t1338 = GM_LD(uint8_t, (((uint8_t *)&F.l132) + 4));
                                if (t1338) {
                                    F.l8 = ((uint64_t)2ULL);
                                }
                                void * t1339 = F.l0;
                                uint32_t t1340 = GM_LD(uint32_t, ((uint8_t *)&F.l132));
                                uint64_t t1341 = F.l131;
                                gm_tb31k5l794t7p t1342;
                                GM_ST(uint32_t, (uint8_t *)&t1342 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t1342 + 0), t1340);
                                GM_ST(uint64_t, ((uint8_t *)&t1342 + 8), t1341);
                                gm_ti9ju7p1cvp3v t1343;
                                memset(&t1343, 0, sizeof t1343);
                                GM_ST(uint8_t, ((uint8_t *)&t1343 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t1343 + 8), t1342);
                                gm_b0_1 t1344 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1339, &t1343);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb98;
                            }
gm_lb99:;
                            uint64_t t1345 = F.l126;
                            uint8_t t1346 = (t1345 > ((uint64_t)8ULL));
                            if (t1346) {
                                void * t1347 = F.l0;
                                void * t1348 = F.l0;
                                uint32_t t1349 = F.l122;
                                uint32_t t1350 = gm_f_lc_slot_3qjtefo(t1348, t1349);
                                void * t1351 = F.l0;
                                gm_t88rcucg1b7uk t1352 = F.l125;
                                gm_tl874t2atnlh3 t1353 = F.l6;
                                void * t1354 = gm_f_lc_op_node_pdmklio((void *)NULL, cx, NULL, t1351, &(*(gm_tonfvq9tuagj7 *)((uint8_t *)&F.l127)), t1352, t1353);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_ttggq7ng4kp3p t1355;
                                GM_ST(uint32_t, (uint8_t *)&t1355 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t1355 + 0), t1350);
                                GM_ST(void *, ((uint8_t *)&t1355 + 8), t1354);
                                gm_ti9ju7p1cvp3v t1356;
                                memset(&t1356, 0, sizeof t1356);
                                GM_ST(uint8_t, ((uint8_t *)&t1356 + 0), ((uint8_t)55ULL));
                                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t1356 + 8), t1355);
                                gm_b0_1 t1357 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1347, &t1356);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                {
                                    {
                                        uint64_t t1358 = F.l126;
                                        uint8_t t1359 = ((t1358 == ((uint64_t)8ULL)));
                                        if (!t1359) {
                                            goto gm_lb101;
                                        }
                                        void * t1360 = F.l7;
                                        uint8_t t1361 = GM_LD(uint8_t, (((uint8_t *)t1360) + 18));
                                        if (!t1361) {
                                            goto gm_lb101;
                                        }
                                        void * t1362 = F.l0;
                                        uint32_t t1363 = F.l122;
                                        void * t1364 = F.l5;
                                        gm_t9805qtonbsag t1365 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t1362, t1363, t1364);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l133 = t1365;
                                        uint8_t t1366 = GM_LD(uint8_t, (((uint8_t *)&F.l133) + 4));
                                        if (t1366) {
                                            F.l8 = ((uint64_t)2ULL);
                                        }
                                        {
                                            void * t1367 = F.l0;
                                            uint32_t t1368 = GM_LD(uint32_t, ((uint8_t *)&F.l133));
                                            uint32_t r1369; bool o1370 = __builtin_mul_overflow(t1368, ((uint32_t)8ULL), &r1369);
                                            if (o1370) gm_trap("integer overflow in `*`", gm_srct8vis9r8b4d9, 538, 36);
                                            uint32_t t1371 = r1369;
                                            void * t1372 = F.l0;
                                            gm_t88rcucg1b7uk t1373 = F.l125;
                                            gm_tl874t2atnlh3 t1374 = F.l6;
                                            void * t1375 = gm_f_lc_op_node_pdmklio((void *)NULL, cx, NULL, t1372, &(*(gm_tonfvq9tuagj7 *)((uint8_t *)&F.l127)), t1373, t1374);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_ttggq7ng4kp3p t1376;
                                            GM_ST(uint32_t, (uint8_t *)&t1376 + 4, 0);
                                            GM_ST(uint32_t, ((uint8_t *)&t1376 + 0), t1371);
                                            GM_ST(void *, ((uint8_t *)&t1376 + 8), t1375);
                                            gm_ti9ju7p1cvp3v t1377;
                                            memset(&t1377, 0, sizeof t1377);
                                            GM_ST(uint8_t, ((uint8_t *)&t1377 + 0), ((uint8_t)55ULL));
                                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t1377 + 8), t1376);
                                            gm_b0_1 t1378 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1367, &t1377);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb100;
                                    }
gm_lb101:;
                                    {
                                        void * t1379 = F.l0;
                                        gm_b16_8 t1380 = F.l123;
                                        uint8_t t1381 = F.l124;
                                        gm_th2lqbo77pvsc t1382;
                                        GM_ST(uint8_t, (uint8_t *)&t1382 + 17, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t1382 + 18, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t1382 + 20, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t1382 + 0), t1380);
                                        GM_ST(uint8_t, ((uint8_t *)&t1382 + 16), t1381);
                                        gm_b16_8 t1383 = F.l1;
                                        uint64_t t1384 = F.l2;
                                        uint32_t t1385 = F.l122;
                                        gm_thhc5dhmsi8pk t1386;
                                        memset(&t1386, 0, sizeof t1386);
                                        GM_ST(uint8_t, ((uint8_t *)&t1386 + 0), ((uint8_t)10ULL));
                                        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t1386 + 8), t1382);
                                        gm_b16_8 t1387 = gm_f_empty_slice_fa4sjvq_2();
                                        gm_tl874t2atnlh3 t1388 = F.l6;
                                        void * t1389 = (void *)((uint8_t *)&F.l8);
                                        gm_b0_1 t1390 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t1379, &t1386, t1383, t1384, t1385, t1387, t1388, t1389);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                }
gm_lb100:;
                            }
                        }
gm_lb98:;
                    }
gm_lb96:;
                    goto gm_lb1;
                }
gm_lb95:;
                {
                    uint8_t t1391 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1392 = (uint8_t)(t1391 == ((uint8_t)11ULL));
                    if (!t1392) {
                        goto gm_lb102;
                    }
                    uint32_t t1393 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l134 = t1393;
                    {
                        memmove(((uint8_t *)&F.l135), ((((uint8_t *)gm_h227) + 16) + 16), 48);
                    }
                    void * t1394 = F.l0;
                    void * t1395 = GM_LD(void *, (((uint8_t *)t1394) + 16));
                    void * t1396 = GM_LD(void *, (((uint8_t *)t1395) + 24));
                    uint64_t t1397 = GM_LD(uint64_t, ((((uint8_t *)t1395) + 24) + 8));
                    uint32_t t1398 = F.l134;
                    if ((uintptr_t)t1398 >= (uintptr_t)(t1397)) gm_trap_index((uintptr_t)t1398, t1397, gm_srct8vis9r8b4d9, 544, 18);
                    gm_t88rcucg1b7uk t1399 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1396) + (uintptr_t)t1398 * 4));
                    F.l136 = t1399;
                    F.l137 = ((uint64_t)0ULL);
                    {
                        {
                            void * t1400 = F.l7;
                            gm_t88rcucg1b7uk t1401 = F.l136;
                            gm_f_kind_htv6093((void *)&F.l336, t1400, GM_CONV(gm_csguankko4lmhd, t1401));
                            uint8_t t1402 = GM_LD(uint8_t, (((uint8_t *)&F.l336) + 0));
                            uint8_t t1403 = (uint8_t)(t1402 == ((uint8_t)11ULL));
                            if (!t1403) {
                                goto gm_lb104;
                            }
                            uint64_t t1404 = GM_LD(uint64_t, (((uint8_t *)&F.l336) + 8));
                            F.l138 = t1404;
                            uint64_t t1405 = F.l138;
                            F.l137 = t1405;
                            goto gm_lb103;
                        }
gm_lb104:;
                    }
gm_lb103:;
                    {
                        void * t1406 = F.l0;
                        uint64_t t1407 = F.l137;
                        gm_b16_8 t1408 = F.l1;
                        uint64_t t1409 = F.l2;
                        uint32_t t1410 = F.l134;
                        void * t1411 = F.l0;
                        gm_t7b7esi3n9r90 t1412 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l135));
                        gm_ts1so7r5q9o16 t1413;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1413 + 0), t1412);
                        gm_thhc5dhmsi8pk t1414;
                        memset(&t1414, 0, sizeof t1414);
                        GM_ST(uint8_t, ((uint8_t *)&t1414 + 0), ((uint8_t)8ULL));
                        GM_ST(uint64_t, ((uint8_t *)&t1414 + 8), t1407);
                        F.l139 = t1413;
                        void * t1415 = (void *)((uint8_t *)&F.l139);
                        uint64_t t1416 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t1417;
                        GM_ST(void *, (uint8_t *)&t1417, (void *)(((uint8_t *)t1415 + (uintptr_t)((uint64_t)0ULL) * 48)));
                        GM_ST(uintptr_t, (uint8_t *)&t1417 + 8, (uintptr_t)(t1416));
                        gm_b16_8 t1418 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t1411, t1417);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t1419 = F.l6;
                        void * t1420 = (void *)((uint8_t *)&F.l8);
                        gm_b0_1 t1421 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t1406, &t1414, t1408, t1409, t1410, t1418, t1419, t1420);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb102:;
                {
                    uint8_t t1422 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1423 = (uint8_t)(t1422 == ((uint8_t)12ULL));
                    if (!t1423) {
                        goto gm_lb105;
                    }
                    uint32_t t1424 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l140 = t1424;
                    {
                        memmove(((uint8_t *)&F.l141), ((((uint8_t *)gm_h227) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l142), ((((uint8_t *)gm_h227) + 16) + 64), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l143), ((((uint8_t *)gm_h227) + 16) + 112), 48);
                    }
                    uint8_t t1425 = GM_LD(uint8_t, ((((uint8_t *)gm_h227) + 16) + 160));
                    F.l144 = t1425;
                    uint64_t t1426 = GM_LD(uint64_t, ((((uint8_t *)gm_h227) + 16) + 168));
                    F.l145 = t1426;
                    {
                        {
                            void * t1427 = F.l7;
                            void * t1428 = F.l0;
                            void * t1429 = GM_LD(void *, (((uint8_t *)t1428) + 16));
                            void * t1430 = GM_LD(void *, (((uint8_t *)t1429) + 24));
                            uint64_t t1431 = GM_LD(uint64_t, ((((uint8_t *)t1429) + 24) + 8));
                            uint32_t t1432 = F.l140;
                            if ((uintptr_t)t1432 >= (uintptr_t)(t1431)) gm_trap_index((uintptr_t)t1432, t1431, gm_srct8vis9r8b4d9, 550, 23);
                            gm_t88rcucg1b7uk t1433 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1430) + (uintptr_t)t1432 * 4));
                            uint64_t t1434 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t1427, t1433);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t1435 = (t1434 > ((uint64_t)8ULL));
                            if (!t1435) {
                                goto gm_lb107;
                            }
                            {
                                void * t1436 = F.l0;
                                uint8_t t1437 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t1436, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l141)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (!t1437) {
                                    goto gm_lb107;
                                }
                            }
                            {
                                void * t1438 = F.l0;
                                uint8_t t1439 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t1438, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l142)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (!t1439) {
                                    goto gm_lb107;
                                }
                            }
                            {
                                void * t1440 = F.l0;
                                uint8_t t1441 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t1440, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l143)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (!t1441) {
                                    goto gm_lb107;
                                }
                            }
                            {
                                void * t1442 = F.l0;
                                void * t1443 = F.l0;
                                uint32_t t1444 = F.l140;
                                uint32_t t1445 = gm_f_lc_slot_3qjtefo(t1443, t1444);
                                void * t1446 = F.l0;
                                uint32_t t1447 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t1446, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l141)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t1448 = F.l0;
                                uint32_t t1449 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t1448, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l142)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t1450 = F.l0;
                                uint32_t t1451 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t1450, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l143)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t1452 = F.l144;
                                uint64_t t1453 = F.l145;
                                void * t1454 = F.l0;
                                void * t1455 = F.l0;
                                void * t1456 = GM_LD(void *, (((uint8_t *)t1455) + 16));
                                void * t1457 = GM_LD(void *, (((uint8_t *)t1456) + 24));
                                uint64_t t1458 = GM_LD(uint64_t, ((((uint8_t *)t1456) + 24) + 8));
                                uint32_t t1459 = F.l140;
                                if ((uintptr_t)t1459 >= (uintptr_t)(t1458)) gm_trap_index((uintptr_t)t1459, t1458, gm_srct8vis9r8b4d9, 551, 136);
                                gm_t88rcucg1b7uk t1460 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1457) + (uintptr_t)t1459 * 4));
                                gm_tl874t2atnlh3 t1461 = F.l6;
                                void * t1462 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t1454, t1460, t1461);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_td7fbab3thbb2 t1463;
                                GM_ST(uint16_t, (uint8_t *)&t1463 + 22, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t1463 + 0), t1445);
                                GM_ST(uint32_t, ((uint8_t *)&t1463 + 4), t1447);
                                GM_ST(uint32_t, ((uint8_t *)&t1463 + 8), ((uint32_t)4294967295ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t1463 + 12), t1449);
                                GM_ST(uint32_t, ((uint8_t *)&t1463 + 16), t1451);
                                GM_ST(uint8_t, ((uint8_t *)&t1463 + 20), ((uint8_t)0));
                                GM_ST(uint8_t, ((uint8_t *)&t1463 + 21), t1452);
                                GM_ST(uint64_t, ((uint8_t *)&t1463 + 24), t1453);
                                GM_ST(void *, ((uint8_t *)&t1463 + 32), t1462);
                                gm_ti9ju7p1cvp3v t1464;
                                GM_ST(uint8_t, (uint8_t *)&t1464 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1464 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1464 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1464 + 48, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1464 + 0), ((uint8_t)65ULL));
                                GM_ST(gm_td7fbab3thbb2, ((uint8_t *)&t1464 + 8), t1463);
                                gm_b0_1 t1465 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1442, &t1464);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb106;
                        }
gm_lb107:;
                        {
                            void * t1466 = F.l0;
                            uint8_t t1467 = F.l144;
                            uint64_t t1468 = F.l145;
                            gm_tphtgnn9vgkcv t1469;
                            GM_ST(uint8_t, (uint8_t *)&t1469 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1469 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t1469 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1469 + 0), t1467);
                            GM_ST(uint64_t, ((uint8_t *)&t1469 + 8), t1468);
                            gm_b16_8 t1470 = F.l1;
                            uint64_t t1471 = F.l2;
                            uint32_t t1472 = F.l140;
                            void * t1473 = F.l0;
                            gm_t7b7esi3n9r90 t1474 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l141));
                            gm_t7b7esi3n9r90 t1475 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l142));
                            gm_t7b7esi3n9r90 t1476 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l143));
                            gm_t2shmkc4heak4 t1477;
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1477 + 0), t1474);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1477 + 48), t1475);
                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1477 + 96), t1476);
                            gm_thhc5dhmsi8pk t1478;
                            memset(&t1478, 0, sizeof t1478);
                            GM_ST(uint8_t, ((uint8_t *)&t1478 + 0), ((uint8_t)13ULL));
                            GM_ST(gm_tphtgnn9vgkcv, ((uint8_t *)&t1478 + 8), t1469);
                            F.l146 = t1477;
                            void * t1479 = (void *)((uint8_t *)&F.l146);
                            uint64_t t1480 = ((uintptr_t)((uint64_t)3ULL)) - (uintptr_t)((uint64_t)0ULL);
                            gm_b16_8 t1481;
                            GM_ST(void *, (uint8_t *)&t1481, (void *)(((uint8_t *)t1479 + (uintptr_t)((uint64_t)0ULL) * 48)));
                            GM_ST(uintptr_t, (uint8_t *)&t1481 + 8, (uintptr_t)(t1480));
                            gm_b16_8 t1482 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t1473, t1481);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tl874t2atnlh3 t1483 = F.l6;
                            void * t1484 = (void *)((uint8_t *)&F.l8);
                            gm_b0_1 t1485 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t1466, &t1478, t1470, t1471, t1472, t1482, t1483, t1484);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
gm_lb106:;
                    goto gm_lb1;
                }
gm_lb105:;
                {
                    uint8_t t1486 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1487 = (uint8_t)(t1486 == ((uint8_t)13ULL));
                    if (!t1487) {
                        goto gm_lb108;
                    }
                    {
                        memmove(((uint8_t *)&F.l147), (((uint8_t *)gm_h227) + 16), 64);
                    }
                    gm_b16_8 t1488 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 64));
                    F.l148 = t1488;
                    gm_b16_8 t1489 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 80));
                    F.l149 = t1489;
                    gm_b16_8 t1490 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 96));
                    F.l150 = t1490;
                    {
                        memmove(((uint8_t *)&F.l151), ((((uint8_t *)gm_h227) + 16) + 112), 64);
                    }
                    {
                        gm_trqfvmjtt4sij t1491;
                        gm_f_list_0202sdh((void *)&t1491, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l152 = t1491;
                    }
                    {
                        void * t1492 = F.l7;
                        void * t1493 = GM_LD(void *, (((uint8_t *)t1492) + 8));
                        void * t1494 = (void *)(((uint8_t *)t1493) + 8);
                        gm_t88rcucg1b7uk t1495 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t1494);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memset(&F.l153, 0, sizeof F.l153);
                        GM_ST(uint8_t, ((uint8_t *)&F.l153 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l153 + 8), t1495);
                    }
                    {
                        {
                            uint8_t t1496 = GM_LD(uint8_t, (((uint8_t *)&F.l147) + 0));
                            uint8_t t1497 = (uint8_t)(t1496 == ((uint8_t)0ULL));
                            if (!t1497) {
                                goto gm_lb110;
                            }
                            {
                                memmove(((uint8_t *)&F.l154), (((uint8_t *)&F.l147) + 16), 24);
                            }
                            uint32_t t1498 = GM_LD(uint32_t, ((((uint8_t *)&F.l147) + 16) + 24));
                            F.l155 = t1498;
                            {
                                uint32_t t1499 = F.l155;
                                gm_tiilmfd16v3fc t1500 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&F.l154));
                                gm_t419mo45g7j0a t1501;
                                GM_ST(uint32_t, (uint8_t *)&t1501 + 28, 0);
                                GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t1501 + 0), t1500);
                                GM_ST(uint32_t, ((uint8_t *)&t1501 + 24), t1499);
                                GM_ST(uint8_t, (uint8_t *)&F.l153 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l153 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l153 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&F.l153 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_t419mo45g7j0a, ((uint8_t *)&F.l153 + 8), t1501);
                            }
                            goto gm_lb109;
                        }
gm_lb110:;
                        {
                            uint8_t t1502 = GM_LD(uint8_t, (((uint8_t *)&F.l147) + 0));
                            uint8_t t1503 = (uint8_t)(t1502 == ((uint8_t)1ULL));
                            if (!t1503) {
                                goto gm_lb111;
                            }
                            {
                                memmove(((uint8_t *)&F.l156), (((uint8_t *)&F.l147) + 16), 48);
                            }
                            {
                                void * t1504 = F.l0;
                                void * t1505 = GM_LD(void *, (((uint8_t *)t1504) + 16));
                                gm_t88rcucg1b7uk t1506 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t1505, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l156))));
                                memset(&F.l153, 0, sizeof F.l153);
                                GM_ST(uint8_t, ((uint8_t *)&F.l153 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l153 + 8), t1506);
                            }
                            {
                                void * t1507 = (void *)((uint8_t *)&F.l152);
                                gm_b0_1 t1508 = gm_f_push_0pgacsj((void *)NULL, cx, NULL, t1507, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l156)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb109;
                        }
gm_lb111:;
                        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 559, 13);
                    }
gm_lb109:;
                    void * t1509 = (void *)((uint8_t *)&F.l152);
                    gm_b16_8 t1510 = F.l150;
                    gm_b16_8 t1511 = GM_LD(gm_b16_8, ((uint8_t *)&t1510));
                    gm_b0_1 t1512 = gm_f_extend_qmfcuqk_2((void *)NULL, cx, NULL, t1509, t1511);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        {
                            uint8_t t1513 = (uint8_t)((((uint8_t *)&F.l151))[48] != 0);
                            if (!t1513) {
                                goto gm_lb113;
                            }
                            {
                                memmove(((uint8_t *)&F.l157), ((uint8_t *)&F.l151), 48);
                            }
                            {
                                void * t1514 = (void *)((uint8_t *)&F.l152);
                                gm_b0_1 t1515 = gm_f_push_0pgacsj((void *)NULL, cx, NULL, t1514, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l157)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb112;
                        }
gm_lb113:;
                    }
gm_lb112:;
                    {
                        gm_trqfvmjtt4sij t1516;
                        gm_f_list_nof7vfj((void *)&t1516, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l158 = t1516;
                    }
                    gm_b16_8 t1517 = F.l150;
                    F.l159 = t1517;
                    F.l160 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t1518 = F.l160;
                            uint64_t t1519 = GM_LD(uint64_t, (((uint8_t *)&F.l159) + 8));
                            uint8_t t1520 = (t1518 < t1519);
                            if (!t1520) {
                                goto gm_lb114;
                            }
                            {
                                void * t1521 = GM_LD(void *, ((uint8_t *)&F.l159));
                                uint64_t t1522 = GM_LD(uint64_t, (((uint8_t *)&F.l159) + 8));
                                uint64_t t1523 = F.l160;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l161), (((uint8_t *)t1521) + (uintptr_t)t1523 * 48), 48);
                                        }
                                        {
                                            void * t1524 = (void *)((uint8_t *)&F.l158);
                                            void * t1525 = F.l0;
                                            void * t1526 = GM_LD(void *, (((uint8_t *)t1525) + 16));
                                            gm_t88rcucg1b7uk t1527 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t1526, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l161))));
                                            gm_b0_1 t1528 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t1524, t1527);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb117;
                                    }
gm_lb118:;
                                    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 569, 13);
                                }
gm_lb117:;
                            }
gm_lb116:;
                            uint64_t t1529 = F.l160;
                            uint64_t t1530 = (uint64_t)((uint64_t)t1529 + (uint64_t)((uint64_t)1ULL));
                            F.l160 = t1530;
                        }
                    }
gm_lb114:;
                    {
                        void * t1531 = F.l0;
                        gm_b16_8 t1532 = F.l148;
                        gm_b16_8 t1533 = F.l149;
                        gm_b16_8 t1534 = GM_LD(gm_b16_8, ((uint8_t *)&F.l158));
                        gm_tcgnlqgmuvh2q t1535 = GM_LD(gm_tcgnlqgmuvh2q, ((uint8_t *)&F.l153));
                        {
                            {
                                uint8_t t1536 = (uint8_t)((((uint8_t *)&F.l151))[48] != 0);
                                if (t1536) {
                                    goto gm_lb120;
                                }
                                F.l337 = ((uint8_t)0);
                                goto gm_lb119;
                            }
gm_lb120:;
                            {
                                F.l337 = ((uint8_t)1);
                                goto gm_lb119;
                            }
gm_lb121:;
                            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 570, 59);
                        }
gm_lb119:;
                        uint8_t t1537 = F.l337;
                        gm_th85ofcroahr1 t1538;
                        GM_ST(uint8_t, (uint8_t *)&t1538 + 89, 0);
                        GM_ST(uint16_t, (uint8_t *)&t1538 + 90, 0);
                        GM_ST(uint32_t, (uint8_t *)&t1538 + 92, 0);
                        GM_ST(gm_tcgnlqgmuvh2q, ((uint8_t *)&t1538 + 0), t1535);
                        GM_ST(gm_b16_8, ((uint8_t *)&t1538 + 40), t1532);
                        GM_ST(gm_b16_8, ((uint8_t *)&t1538 + 56), t1533);
                        GM_ST(gm_b16_8, ((uint8_t *)&t1538 + 72), t1534);
                        GM_ST(uint8_t, ((uint8_t *)&t1538 + 88), t1537);
                        void * t1539 = F.l0;
                        gm_b16_8 t1540 = GM_LD(gm_b16_8, ((uint8_t *)&F.l152));
                        gm_b16_8 t1541 = GM_LD(gm_b16_8, ((uint8_t *)&t1540));
                        gm_thhc5dhmsi8pk t1542;
                        GM_ST(uint8_t, (uint8_t *)&t1542 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t1542 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t1542 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t1542 + 0), ((uint8_t)20ULL));
                        GM_ST(gm_th85ofcroahr1, ((uint8_t *)&t1542 + 8), t1538);
                        gm_b16_8 t1543 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t1539, t1541);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t1544 = F.l7;
                        void * t1545 = GM_LD(void *, (((uint8_t *)t1544) + 8));
                        void * t1546 = (void *)(((uint8_t *)t1545) + 8);
                        gm_tj2m9dbh1ekv6 t1547;
                        GM_ST(uint8_t, (uint8_t *)&t1547 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t1547 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t1547 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t1547 + 0), ((uint8_t)0ULL));
                        gm_t88rcucg1b7uk t1548 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t1546);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t1549 = F.l6;
                        gm_b0_1 t1550 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t1531, &t1542, t1543, t1547, t1548, t1549, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb108:;
                {
                    uint8_t t1551 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1552 = (uint8_t)(t1551 == ((uint8_t)14ULL));
                    if (!t1552) {
                        goto gm_lb122;
                    }
                    uint32_t t1553 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l162 = t1553;
                    uint32_t t1554 = GM_LD(uint32_t, ((((uint8_t *)gm_h227) + 16) + 4));
                    F.l163 = t1554;
                    {
                        memmove(((uint8_t *)&F.l164), ((((uint8_t *)gm_h227) + 16) + 16), 64);
                    }
                    {
                        {
                            uint8_t t1555 = (uint8_t)((((uint8_t *)&F.l164))[48] != 0);
                            if (!t1555) {
                                goto gm_lb124;
                            }
                            {
                                memmove(((uint8_t *)&F.l165), ((uint8_t *)&F.l164), 48);
                            }
                            {
                                void * t1556 = F.l0;
                                gm_t7b7esi3n9r90 t1557 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l165));
                                gm_ts1so7r5q9o16 t1558;
                                GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1558 + 0), t1557);
                                F.l166 = t1558;
                                void * t1559 = (void *)((uint8_t *)&F.l166);
                                uint64_t t1560 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                gm_b16_8 t1561;
                                GM_ST(void *, (uint8_t *)&t1561, (void *)(((uint8_t *)t1559 + (uintptr_t)((uint64_t)0ULL) * 48)));
                                GM_ST(uintptr_t, (uint8_t *)&t1561 + 8, (uintptr_t)(t1560));
                                gm_b16_8 t1562 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t1556, t1561);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l167 = t1562;
                            }
                            goto gm_lb123;
                        }
gm_lb124:;
                        gm_b16_8 t1563 = gm_f_empty_slice_fa4sjvq_2();
                        F.l167 = t1563;
                    }
gm_lb123:;
                    {
                        void * t1564 = F.l0;
                        uint32_t t1565 = F.l163;
                        gm_b16_8 t1566 = F.l1;
                        uint64_t t1567 = F.l2;
                        uint32_t t1568 = F.l162;
                        gm_b16_8 t1569 = F.l167;
                        gm_tl874t2atnlh3 t1570 = F.l6;
                        void * t1571 = (void *)((uint8_t *)&F.l8);
                        gm_thhc5dhmsi8pk t1572;
                        memset(&t1572, 0, sizeof t1572);
                        GM_ST(uint8_t, ((uint8_t *)&t1572 + 0), ((uint8_t)12ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t1572 + 8), t1565);
                        gm_b0_1 t1573 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t1564, &t1572, t1566, t1567, t1568, t1569, t1570, t1571);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb122:;
                {
                    uint8_t t1574 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1575 = (uint8_t)(t1574 == ((uint8_t)15ULL));
                    if (!t1575) {
                        goto gm_lb125;
                    }
                    uint32_t t1576 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l168 = t1576;
                    gm_t9qkh0rsooc8d t1577 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)gm_h227) + 16) + 4));
                    F.l169 = t1577;
                    memmove(((uint8_t *)&F.l170), ((((uint8_t *)gm_h227) + 16) + 16), 64);
                    void * t1578 = F.l0;
                    void * t1579 = GM_LD(void *, (((uint8_t *)t1578) + 16));
                    void * t1580 = GM_LD(void *, (((uint8_t *)t1579) + 24));
                    uint64_t t1581 = GM_LD(uint64_t, ((((uint8_t *)t1579) + 24) + 8));
                    uint32_t t1582 = F.l168;
                    if ((uintptr_t)t1582 >= (uintptr_t)(t1581)) gm_trap_index((uintptr_t)t1582, t1581, gm_srct8vis9r8b4d9, 577, 18);
                    gm_t88rcucg1b7uk t1583 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1580) + (uintptr_t)t1582 * 4));
                    F.l171 = t1583;
                    {
                        {
                            gm_t9qkh0rsooc8d t1584 = F.l169;
                            uint8_t t1585 = GM_LD(uint8_t, (((uint8_t *)&t1584) + 0));
                            uint8_t t1586 = (uint8_t)((t1585 == ((uint8_t)0ULL)));
                            if (!t1586) {
                                goto gm_lb127;
                            }
                            void * t1587 = F.l0;
                            gm_t88rcucg1b7uk t1588 = F.l171;
                            gm_t9qkh0rsooc8d t1589;
                            GM_ST(uint8_t, ((uint8_t *)&t1589 + 0), ((uint8_t)0ULL));
                            uint8_t t1590 = gm_f_lc_word_shnd764((void *)NULL, cx, NULL, t1587, t1588);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (!t1590) {
                                goto gm_lb127;
                            }
                            void * t1591 = F.l0;
                            uint32_t t1592 = F.l168;
                            void * t1593 = F.l5;
                            gm_t9805qtonbsag t1594 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t1591, t1592, t1593);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l172 = t1594;
                            uint8_t t1595 = GM_LD(uint8_t, (((uint8_t *)&F.l172) + 4));
                            if (t1595) {
                                F.l8 = ((uint64_t)2ULL);
                            }
                            void * t1596 = F.l0;
                            uint32_t t1597 = GM_LD(uint32_t, ((uint8_t *)&F.l172));
                            gm_tb31k5l794t7p t1598;
                            GM_ST(uint32_t, (uint8_t *)&t1598 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t1598 + 0), t1597);
                            GM_ST(uint64_t, ((uint8_t *)&t1598 + 8), ((uint64_t)0ULL));
                            gm_ti9ju7p1cvp3v t1599;
                            memset(&t1599, 0, sizeof t1599);
                            GM_ST(uint8_t, ((uint8_t *)&t1599 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t1599 + 8), t1598);
                            gm_b0_1 t1600 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1596, &t1599);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb126;
                        }
gm_lb127:;
                        {
                            {
                                gm_t9qkh0rsooc8d t1601 = F.l169;
                                uint8_t t1602 = GM_LD(uint8_t, (((uint8_t *)&t1601) + 0));
                                uint8_t t1603 = (uint8_t)((t1602 == ((uint8_t)0ULL)));
                                if (!t1603) {
                                    goto gm_lb129;
                                }
                                void * t1604 = F.l7;
                                gm_t88rcucg1b7uk t1605 = F.l171;
                                gm_t9qkh0rsooc8d t1606;
                                GM_ST(uint8_t, ((uint8_t *)&t1606 + 0), ((uint8_t)0ULL));
                                uint64_t t1607 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t1604, t1605);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t1608 = (t1607 > ((uint64_t)8ULL));
                                if (!t1608) {
                                    goto gm_lb129;
                                }
                                void * t1609 = F.l0;
                                void * t1610 = F.l0;
                                uint32_t t1611 = F.l168;
                                uint32_t t1612 = gm_f_lc_slot_3qjtefo(t1610, t1611);
                                void * t1613 = F.l7;
                                gm_t88rcucg1b7uk t1614 = F.l171;
                                uint64_t t1615 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t1613, t1614);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                if (!((uint64_t)(t1615) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 583, 51);
                                uint32_t t1616 = (uint32_t)t1615;
                                gm_tcc1rq4n1avb2 t1617;
                                GM_ST(uint32_t, ((uint8_t *)&t1617 + 0), t1612);
                                GM_ST(uint32_t, ((uint8_t *)&t1617 + 4), t1616);
                                gm_ti9ju7p1cvp3v t1618;
                                memset(&t1618, 0, sizeof t1618);
                                GM_ST(uint8_t, ((uint8_t *)&t1618 + 0), ((uint8_t)64ULL));
                                GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t1618 + 8), t1617);
                                gm_b0_1 t1619 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1609, &t1618);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb128;
                            }
gm_lb129:;
                            void * t1620 = F.l0;
                            uint32_t t1621 = F.l168;
                            gm_t9qkh0rsooc8d t1622 = F.l169;
                            uint8_t t1623 = (uint8_t)((((uint8_t *)&F.l170))[48] != 0);
                            if (t1623) {
                                memmove(((uint8_t *)&F.l338), ((uint8_t *)&F.l170), 48);
                            } else {
                                void * t1624 = F.l7;
                                void * t1625 = GM_LD(void *, (((uint8_t *)t1624) + 8));
                                void * t1626 = (void *)(((uint8_t *)t1625) + 8);
                                gm_t88rcucg1b7uk t1627 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t1626);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                memset(&F.l338, 0, sizeof F.l338);
                                GM_ST(uint8_t, ((uint8_t *)&F.l338 + 0), ((uint8_t)3ULL));
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l338 + 16), t1627);
                            }
                            void * t1628 = F.l5;
                            void * t1629 = (void *)((uint8_t *)&F.l8);
                            uint8_t t1630 = gm_f_lc_wrap_knn3rjb((void *)NULL, cx, NULL, t1620, t1621, t1622, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l338)), t1628, t1629);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t1631 = (uint8_t)!t1630;
                            if (t1631) {
                                {
                                    {
                                        uint8_t t1632 = (uint8_t)((((uint8_t *)&F.l170))[48] != 0);
                                        if (!t1632) {
                                            goto gm_lb131;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l173), ((uint8_t *)&F.l170), 48);
                                        }
                                        {
                                            void * t1633 = F.l0;
                                            gm_t7b7esi3n9r90 t1634 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l173));
                                            gm_ts1so7r5q9o16 t1635;
                                            GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1635 + 0), t1634);
                                            F.l174 = t1635;
                                            void * t1636 = (void *)((uint8_t *)&F.l174);
                                            uint64_t t1637 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                                            gm_b16_8 t1638;
                                            GM_ST(void *, (uint8_t *)&t1638, (void *)(((uint8_t *)t1636 + (uintptr_t)((uint64_t)0ULL) * 48)));
                                            GM_ST(uintptr_t, (uint8_t *)&t1638 + 8, (uintptr_t)(t1637));
                                            gm_b16_8 t1639 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t1633, t1638);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.l175 = t1639;
                                        }
                                        goto gm_lb130;
                                    }
gm_lb131:;
                                    gm_b16_8 t1640 = gm_f_empty_slice_fa4sjvq_2();
                                    F.l175 = t1640;
                                }
gm_lb130:;
                                void * t1641 = F.l0;
                                gm_t9qkh0rsooc8d t1642 = F.l169;
                                gm_b16_8 t1643 = F.l1;
                                uint64_t t1644 = F.l2;
                                uint32_t t1645 = F.l168;
                                gm_b16_8 t1646 = F.l175;
                                gm_tl874t2atnlh3 t1647 = F.l6;
                                void * t1648 = (void *)((uint8_t *)&F.l8);
                                gm_thhc5dhmsi8pk t1649;
                                memset(&t1649, 0, sizeof t1649);
                                GM_ST(uint8_t, ((uint8_t *)&t1649 + 0), ((uint8_t)11ULL));
                                GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t1649 + 8), t1642);
                                gm_b0_1 t1650 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t1641, &t1649, t1643, t1644, t1645, t1646, t1647, t1648);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
gm_lb128:;
                    }
gm_lb126:;
                    goto gm_lb1;
                }
gm_lb125:;
                {
                    uint8_t t1651 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1652 = (uint8_t)(t1651 == ((uint8_t)16ULL));
                    if (!t1652) {
                        goto gm_lb132;
                    }
                    uint32_t t1653 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l176 = t1653;
                    uint32_t t1654 = GM_LD(uint32_t, ((((uint8_t *)gm_h227) + 16) + 4));
                    F.l177 = t1654;
                    uint8_t t1655 = GM_LD(uint8_t, ((((uint8_t *)gm_h227) + 16) + 8));
                    F.l178 = t1655;
                    uint8_t t1656 = F.l178;
                    if (t1656) {
                        void * t1657 = F.l0;
                        uint32_t t1658 = F.l177;
                        gm_b16_8 t1659 = F.l1;
                        uint64_t t1660 = F.l2;
                        uint32_t t1661 = F.l176;
                        gm_thhc5dhmsi8pk t1662;
                        memset(&t1662, 0, sizeof t1662);
                        GM_ST(uint8_t, ((uint8_t *)&t1662 + 0), ((uint8_t)21ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t1662 + 8), t1658);
                        gm_b16_8 t1663 = gm_f_empty_slice_fa4sjvq_2();
                        gm_tl874t2atnlh3 t1664 = F.l6;
                        void * t1665 = (void *)((uint8_t *)&F.l8);
                        gm_b0_1 t1666 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t1657, &t1662, t1659, t1660, t1661, t1663, t1664, t1665);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        void * t1667 = F.l0;
                        uint32_t t1668 = F.l176;
                        void * t1669 = F.l5;
                        gm_t9805qtonbsag t1670 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t1667, t1668, t1669);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l179 = t1670;
                        uint8_t t1671 = GM_LD(uint8_t, (((uint8_t *)&F.l179) + 4));
                        if (t1671) {
                            F.l8 = ((uint64_t)2ULL);
                        }
                        void * t1672 = F.l0;
                        uint32_t t1673 = GM_LD(uint32_t, ((uint8_t *)&F.l179));
                        void * t1674 = F.l7;
                        uint32_t t1675 = F.l177;
                        uint64_t t1676 = gm_f_fn_addr_odbbf6a(t1674, t1675);
                        gm_tb31k5l794t7p t1677;
                        GM_ST(uint32_t, (uint8_t *)&t1677 + 4, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t1677 + 0), t1673);
                        GM_ST(uint64_t, ((uint8_t *)&t1677 + 8), t1676);
                        gm_ti9ju7p1cvp3v t1678;
                        memset(&t1678, 0, sizeof t1678);
                        GM_ST(uint8_t, ((uint8_t *)&t1678 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t1678 + 8), t1677);
                        gm_b0_1 t1679 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1672, &t1678);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb132:;
            }
            {
                {
                    uint8_t t1680 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1681 = (uint8_t)(t1680 == ((uint8_t)17ULL));
                    if (!t1681) {
                        goto gm_lb133;
                    }
                    uint32_t t1682 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l180 = t1682;
                    uint32_t t1683 = GM_LD(uint32_t, ((((uint8_t *)gm_h227) + 16) + 4));
                    F.l181 = t1683;
                    void * t1684 = F.l0;
                    void * t1685 = F.l0;
                    uint32_t t1686 = F.l180;
                    uint32_t t1687 = gm_f_lc_slot_3qjtefo(t1685, t1686);
                    uint32_t t1688 = F.l181;
                    gm_tcc1rq4n1avb2 t1689;
                    GM_ST(uint32_t, ((uint8_t *)&t1689 + 0), t1687);
                    GM_ST(uint32_t, ((uint8_t *)&t1689 + 4), t1688);
                    gm_ti9ju7p1cvp3v t1690;
                    memset(&t1690, 0, sizeof t1690);
                    GM_ST(uint8_t, ((uint8_t *)&t1690 + 0), ((uint8_t)79ULL));
                    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t1690 + 8), t1689);
                    gm_b0_1 t1691 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1684, &t1690);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb133:;
                {
                    uint8_t t1692 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1693 = (uint8_t)(t1692 == ((uint8_t)18ULL));
                    if (!t1693) {
                        goto gm_lb134;
                    }
                    uint32_t t1694 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l182 = t1694;
                    void * t1695 = F.l0;
                    uint32_t t1696 = F.l182;
                    void * t1697 = F.l5;
                    gm_t46lmulm8gaj3 t1698 = gm_f_lc_dest_9ninpck((void *)NULL, cx, NULL, t1695, t1696, t1697);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l183 = t1698;
                    uint8_t t1699 = GM_LD(uint8_t, (((uint8_t *)&F.l183) + 8));
                    if (t1699) {
                        F.l8 = ((uint64_t)2ULL);
                    }
                    void * t1700 = F.l0;
                    gm_thhc5dhmsi8pk t1701;
                    memset(&t1701, 0, sizeof t1701);
                    GM_ST(uint8_t, ((uint8_t *)&t1701 + 0), ((uint8_t)22ULL));
                    gm_b16_8 t1702 = gm_f_empty_slice_fa4sjvq_2();
                    gm_tj2m9dbh1ekv6 t1703 = GM_LD(gm_tj2m9dbh1ekv6, ((uint8_t *)&F.l183));
                    void * t1704 = F.l0;
                    void * t1705 = GM_LD(void *, (((uint8_t *)t1704) + 16));
                    void * t1706 = GM_LD(void *, (((uint8_t *)t1705) + 24));
                    uint64_t t1707 = GM_LD(uint64_t, ((((uint8_t *)t1705) + 24) + 8));
                    uint32_t t1708 = F.l182;
                    if ((uintptr_t)t1708 >= (uintptr_t)(t1707)) gm_trap_index((uintptr_t)t1708, t1707, gm_srct8vis9r8b4d9, 602, 62);
                    gm_t88rcucg1b7uk t1709 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1706) + (uintptr_t)t1708 * 4));
                    gm_tl874t2atnlh3 t1710 = F.l6;
                    gm_b0_1 t1711 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t1700, &t1701, t1702, t1703, t1709, t1710, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb134:;
                {
                    uint8_t t1712 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1713 = (uint8_t)(t1712 == ((uint8_t)19ULL));
                    if (!t1713) {
                        goto gm_lb135;
                    }
                    uint32_t t1714 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l184 = t1714;
                    void * t1715 = GM_LD(void *, ((((uint8_t *)gm_h227) + 16) + 8));
                    F.l185 = t1715;
                    void * t1716 = F.l7;
                    void * t1717 = (void *)(((uint8_t *)t1716) + 1256);
                    void * t1718 = F.l185;
                    gm_b0_1 t1719 = gm_f_push_k19nvn9((void *)NULL, cx, NULL, t1717, t1718);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t1720 = F.l0;
                    uint32_t t1721 = F.l184;
                    void * t1722 = F.l5;
                    gm_t9805qtonbsag t1723 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t1720, t1721, t1722);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l186 = t1723;
                    uint8_t t1724 = GM_LD(uint8_t, (((uint8_t *)&F.l186) + 4));
                    if (t1724) {
                        F.l8 = ((uint64_t)2ULL);
                    }
                    void * t1725 = F.l0;
                    uint32_t t1726 = GM_LD(uint32_t, ((uint8_t *)&F.l186));
                    void * t1727 = F.l7;
                    uint64_t t1728 = GM_LD(uint64_t, ((((uint8_t *)t1727) + 1256) + 8));
                    uint64_t t1729 = (uint64_t)t1728;
                    gm_tb31k5l794t7p t1730;
                    GM_ST(uint32_t, (uint8_t *)&t1730 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t1730 + 0), t1726);
                    GM_ST(uint64_t, ((uint8_t *)&t1730 + 8), t1729);
                    gm_ti9ju7p1cvp3v t1731;
                    memset(&t1731, 0, sizeof t1731);
                    GM_ST(uint8_t, ((uint8_t *)&t1731 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t1731 + 8), t1730);
                    gm_b0_1 t1732 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1725, &t1731);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb135:;
                {
                    uint8_t t1733 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1734 = (uint8_t)(t1733 == ((uint8_t)23ULL));
                    if (!t1734) {
                        goto gm_lb136;
                    }
                    uint32_t t1735 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l187 = t1735;
                    {
                        memmove(((uint8_t *)&F.l188), ((((uint8_t *)gm_h227) + 16) + 8), 56);
                    }
                    void * t1736 = F.l7;
                    void * t1737 = GM_LD(void *, (((uint8_t *)t1736) + 8));
                    void * t1738 = F.l0;
                    void * t1739 = GM_LD(void *, (((uint8_t *)t1738) + 16));
                    void * t1740 = (void *)((uint8_t *)&F.l188);
                    gm_tkn42u7na3t81 t1741 = gm_f_place_type_5jm3hnm((void *)NULL, cx, NULL, t1737, t1739, t1740);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l339 = t1741;
                    uint8_t t1742 = (uint8_t)((((uint8_t *)&F.l339))[4] != 0);
                    if (t1742) {
                        gm_t88rcucg1b7uk t1743 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l339));
                        F.l189 = t1743;
                    } else {
                        void * t1744 = F.l0;
                        gm_b16_8 t1745;
                        GM_ST(void *, (uint8_t *)&t1745, (void *)(gm_sheokv0g7eanf));
                        GM_ST(uintptr_t, (uint8_t *)&t1745 + 8, (uintptr_t)(49));
                        gm_thhc5dhmsi8pk t1746;
                        memset(&t1746, 0, sizeof t1746);
                        GM_ST(uint8_t, ((uint8_t *)&t1746 + 0), ((uint8_t)18ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t1746 + 8), t1745);
                        gm_b16_8 t1747 = gm_f_empty_slice_fa4sjvq_2();
                        void * t1748 = F.l7;
                        void * t1749 = GM_LD(void *, (((uint8_t *)t1748) + 8));
                        void * t1750 = (void *)(((uint8_t *)t1749) + 8);
                        gm_tj2m9dbh1ekv6 t1751;
                        GM_ST(uint8_t, (uint8_t *)&t1751 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t1751 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t1751 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t1751 + 0), ((uint8_t)0ULL));
                        gm_t88rcucg1b7uk t1752 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t1750);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t1753 = F.l6;
                        gm_b0_1 t1754 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t1744, &t1746, t1747, t1751, t1752, t1753, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t1755 = F.l0;
                        uint32_t t1756 = F.l4;
                        uint64_t t1757 = F.l8;
                        uint64_t t1758 = gm_f_lc_end_9c1i3j2((void *)NULL, cx, NULL, t1755, t1756, t1757);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t1758;
                        goto gm_fret;
                    }
                    void * t1759 = F.l0;
                    uint32_t t1760 = F.l187;
                    void * t1761 = F.l5;
                    gm_t9805qtonbsag t1762 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t1759, t1760, t1761);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l190 = t1762;
                    uint8_t t1763 = GM_LD(uint8_t, (((uint8_t *)&F.l190) + 4));
                    if (t1763) {
                        F.l8 = ((uint64_t)2ULL);
                    }
                    {
                        void * t1764 = F.l7;
                        gm_t88rcucg1b7uk t1765 = F.l189;
                        gm_f_kind_htv6093((void *)&F.l340, t1764, GM_CONV(gm_csguankko4lmhd, t1765));
                    }
                    {
                        {
                            uint8_t t1766 = GM_LD(uint8_t, (((uint8_t *)&F.l340) + 0));
                            uint8_t t1767 = (uint8_t)(t1766 == ((uint8_t)13ULL));
                            if (!t1767) {
                                goto gm_lb138;
                            }
                            gm_t88rcucg1b7uk t1768 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l340) + 8));
                            F.l191 = t1768;
                            void * t1769 = F.l7;
                            void * t1770 = GM_LD(void *, (((uint8_t *)t1769) + 8));
                            gm_t88rcucg1b7uk t1771 = F.l191;
                            uint8_t t1772 = gm_f_is_nullable_pointer_nkie06s(t1770, GM_CONV(gm_csguankko4lmhd, t1771));
                            if (t1772) {
                                void * t1773 = F.l0;
                                uint32_t t1774 = gm_f_lc_alloc_82anfem((void *)NULL, cx, NULL, t1773);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l192 = t1774;
                                {
                                    void * t1775 = F.l0;
                                    uint32_t t1776 = F.l192;
                                    void * t1777 = F.l7;
                                    uint64_t t1778 = GM_LD(uint64_t, (((uint8_t *)t1777) + 104));
                                    void * t1779 = F.l7;
                                    void * t1780 = GM_LD(void *, (((uint8_t *)t1779) + 8));
                                    void * t1781 = (void *)(((uint8_t *)t1780) + 8);
                                    gm_tlg23kb3oj23s t1782 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l188));
                                    gm_t88rcucg1b7uk t1783 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t1781);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tl874t2atnlh3 t1784 = F.l6;
                                    gm_b0_1 t1785 = gm_f_lc_load_at_dvvec6c((void *)NULL, cx, NULL, t1775, t1776, &t1782, ((uint64_t)0ULL), t1778, t1783, t1784);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                {
                                    void * t1786 = F.l0;
                                    uint32_t t1787 = GM_LD(uint32_t, ((uint8_t *)&F.l190));
                                    uint32_t t1788 = F.l192;
                                    void * t1789 = F.l0;
                                    void * t1790 = (void *)(((uint8_t *)t1789) + 200);
                                    gm_tmn7n0n9raou5 t1791;
                                    GM_ST(uint8_t, (uint8_t *)&t1791 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t1791 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t1791 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t1791 + 0), ((uint8_t)0ULL));
                                    gm_t9805qtonbsag t1792 = gm_f_get_bjkgton(t1790, ((uint64_t)0ULL));
                                    F.l342 = t1792;
                                    uint8_t t1793 = (uint8_t)((((uint8_t *)&F.l342))[4] != 0);
                                    if (t1793) {
                                        uint32_t t1794 = GM_LD(uint32_t, ((uint8_t *)&F.l342));
                                        F.l341 = t1794;
                                    } else {
                                        F.l341 = ((uint32_t)4294967295ULL);
                                    }
                                    uint32_t t1795 = F.l341;
                                    gm_tufm7evi61pnh t1796;
                                    GM_ST(uint8_t, (uint8_t *)&t1796 + 9, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t1796 + 10, 0);
                                    GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t1796 + 0), t1791);
                                    GM_ST(uint8_t, ((uint8_t *)&t1796 + 8), ((uint8_t)1));
                                    GM_ST(uint32_t, ((uint8_t *)&t1796 + 12), t1787);
                                    GM_ST(uint32_t, ((uint8_t *)&t1796 + 16), t1788);
                                    GM_ST(uint32_t, ((uint8_t *)&t1796 + 20), t1795);
                                    gm_ti9ju7p1cvp3v t1797;
                                    GM_ST(uint8_t, (uint8_t *)&t1797 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t1797 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t1797 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1797 + 32, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1797 + 40, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1797 + 48, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t1797 + 0), ((uint8_t)27ULL));
                                    GM_ST(gm_tufm7evi61pnh, ((uint8_t *)&t1797 + 8), t1796);
                                    gm_b0_1 t1798 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1786, &t1797);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t1799 = F.l0;
                                uint32_t t1800 = F.l192;
                                gm_b0_1 t1801 = gm_f_lc_give_380a4h8((void *)NULL, cx, NULL, t1799, t1800);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t1802 = F.l0;
                                uint32_t t1803 = GM_LD(uint32_t, ((uint8_t *)&F.l190));
                                void * t1804 = F.l7;
                                gm_t88rcucg1b7uk t1805 = F.l189;
                                gm_tlg23kb3oj23s t1806 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l188));
                                gm_b16_8 t1807 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t1804, t1805);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l343 = t1807;
                                void * t1808 = GM_LD(void *, ((uint8_t *)&F.l343));
                                uint64_t t1809 = GM_LD(uint64_t, (((uint8_t *)&F.l343) + 8));
                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1809)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1809, gm_srct8vis9r8b4d9, 624, 45);
                                uint64_t t1810 = GM_LD(uint64_t, (((uint8_t *)t1808) + (uintptr_t)((uint64_t)1ULL) * 8));
                                void * t1811 = F.l7;
                                void * t1812 = GM_LD(void *, (((uint8_t *)t1811) + 8));
                                void * t1813 = (void *)(((uint8_t *)t1812) + 8);
                                gm_t88rcucg1b7uk t1814 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t1813);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t1815 = F.l6;
                                gm_b0_1 t1816 = gm_f_lc_load_at_dvvec6c((void *)NULL, cx, NULL, t1802, t1803, &t1806, t1810, ((uint64_t)1ULL), t1814, t1815);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb137;
                        }
gm_lb138:;
                        {
                            void * t1817 = F.l0;
                            uint32_t t1818 = gm_f_lc_alloc_82anfem((void *)NULL, cx, NULL, t1817);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l193 = t1818;
                            {
                                void * t1819 = F.l0;
                                uint32_t t1820 = F.l193;
                                void * t1821 = F.l7;
                                gm_t88rcucg1b7uk t1822 = F.l189;
                                gm_tlg23kb3oj23s t1823 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l188));
                                gm_b16_8 t1824 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t1821, t1822);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l344 = t1824;
                                void * t1825 = GM_LD(void *, ((uint8_t *)&F.l344));
                                uint64_t t1826 = GM_LD(uint64_t, (((uint8_t *)&F.l344) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t1826)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t1826, gm_srct8vis9r8b4d9, 628, 41);
                                uint64_t t1827 = GM_LD(uint64_t, (((uint8_t *)t1825) + (uintptr_t)((uint64_t)0ULL) * 8));
                                void * t1828 = F.l7;
                                void * t1829 = GM_LD(void *, (((uint8_t *)t1828) + 8));
                                void * t1830 = (void *)(((uint8_t *)t1829) + 8);
                                gm_t88rcucg1b7uk t1831 = gm_f_bool_ty_pn2p277((void *)NULL, cx, NULL, t1830);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t1832 = F.l6;
                                gm_b0_1 t1833 = gm_f_lc_load_at_dvvec6c((void *)NULL, cx, NULL, t1819, t1820, &t1823, t1827, ((uint64_t)1ULL), t1831, t1832);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t1834 = F.l0;
                                uint32_t t1835 = GM_LD(uint32_t, ((uint8_t *)&F.l190));
                                uint32_t t1836 = F.l193;
                                gm_tcc1rq4n1avb2 t1837;
                                GM_ST(uint32_t, ((uint8_t *)&t1837 + 0), t1835);
                                GM_ST(uint32_t, ((uint8_t *)&t1837 + 4), t1836);
                                gm_ti9ju7p1cvp3v t1838;
                                memset(&t1838, 0, sizeof t1838);
                                GM_ST(uint8_t, ((uint8_t *)&t1838 + 0), ((uint8_t)28ULL));
                                GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t1838 + 8), t1837);
                                gm_b0_1 t1839 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1834, &t1838);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t1840 = F.l0;
                            uint32_t t1841 = F.l193;
                            gm_b0_1 t1842 = gm_f_lc_give_380a4h8((void *)NULL, cx, NULL, t1840, t1841);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb137;
                        }
gm_lb139:;
                        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 617, 13);
                    }
gm_lb137:;
                    goto gm_lb1;
                }
gm_lb136:;
                {
                    uint8_t t1843 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1844 = (uint8_t)(t1843 == ((uint8_t)24ULL));
                    if (!t1844) {
                        goto gm_lb140;
                    }
                    uint32_t t1845 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l194 = t1845;
                    memmove(((uint8_t *)&F.l195), ((((uint8_t *)gm_h227) + 16) + 8), 56);
                    uint32_t t1846 = GM_LD(uint32_t, ((((uint8_t *)gm_h227) + 16) + 64));
                    F.l196 = t1846;
                    void * t1847 = F.l7;
                    void * t1848 = GM_LD(void *, (((uint8_t *)t1847) + 8));
                    void * t1849 = F.l0;
                    void * t1850 = GM_LD(void *, (((uint8_t *)t1849) + 16));
                    void * t1851 = (void *)((uint8_t *)&F.l195);
                    gm_tkn42u7na3t81 t1852 = gm_f_place_type_5jm3hnm((void *)NULL, cx, NULL, t1848, t1850, t1851);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l345 = t1852;
                    uint8_t t1853 = (uint8_t)((((uint8_t *)&F.l345))[4] != 0);
                    if (t1853) {
                        gm_t88rcucg1b7uk t1854 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&F.l345));
                        F.l197 = t1854;
                    } else {
                        void * t1855 = F.l0;
                        gm_b16_8 t1856;
                        GM_ST(void *, (uint8_t *)&t1856, (void *)(gm_sheokv0g7eanf));
                        GM_ST(uintptr_t, (uint8_t *)&t1856 + 8, (uintptr_t)(49));
                        gm_thhc5dhmsi8pk t1857;
                        memset(&t1857, 0, sizeof t1857);
                        GM_ST(uint8_t, ((uint8_t *)&t1857 + 0), ((uint8_t)18ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t1857 + 8), t1856);
                        gm_b16_8 t1858 = gm_f_empty_slice_fa4sjvq_2();
                        void * t1859 = F.l7;
                        void * t1860 = GM_LD(void *, (((uint8_t *)t1859) + 8));
                        void * t1861 = (void *)(((uint8_t *)t1860) + 8);
                        gm_tj2m9dbh1ekv6 t1862;
                        GM_ST(uint8_t, (uint8_t *)&t1862 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t1862 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t1862 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t1862 + 0), ((uint8_t)0ULL));
                        gm_t88rcucg1b7uk t1863 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t1861);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t1864 = F.l6;
                        gm_b0_1 t1865 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t1855, &t1857, t1858, t1862, t1863, t1864, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t1866 = F.l0;
                        uint32_t t1867 = F.l4;
                        uint64_t t1868 = F.l8;
                        uint64_t t1869 = gm_f_lc_end_9c1i3j2((void *)NULL, cx, NULL, t1866, t1867, t1868);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t1869;
                        goto gm_fret;
                    }
                    {
                        {
                            {
                                void * t1870 = F.l7;
                                gm_t88rcucg1b7uk t1871 = F.l197;
                                gm_f_lir_tag_hspeung((void *)&F.l346, (void *)NULL, cx, NULL, t1870, t1871);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t1872 = (uint8_t)((((uint8_t *)&F.l346))[24] != 0);
                            if (!t1872) {
                                goto gm_lb142;
                            }
                            {
                                memmove(((uint8_t *)&F.l198), ((uint8_t *)&F.l346), 24);
                            }
                            void * t1873 = F.l0;
                            uint32_t t1874 = F.l194;
                            void * t1875 = F.l5;
                            gm_t9805qtonbsag t1876 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t1873, t1874, t1875);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l199 = t1876;
                            uint8_t t1877 = GM_LD(uint8_t, (((uint8_t *)&F.l199) + 4));
                            if (t1877) {
                                F.l8 = ((uint64_t)2ULL);
                            }
                            void * t1878 = F.l0;
                            uint32_t t1879 = gm_f_lc_alloc_82anfem((void *)NULL, cx, NULL, t1878);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l200 = t1879;
                            {
                                void * t1880 = F.l0;
                                uint32_t t1881 = F.l200;
                                uint32_t t1882 = GM_LD(uint32_t, ((uint8_t *)&F.l198));
                                uint64_t t1883 = (uint64_t)t1882;
                                void * t1884 = F.l7;
                                void * t1885 = GM_LD(void *, (((uint8_t *)t1884) + 8));
                                void * t1886 = (void *)(((uint8_t *)t1885) + 8);
                                gm_tlg23kb3oj23s t1887 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l195));
                                gm_t88rcucg1b7uk t1888 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t1886);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t1889 = F.l6;
                                gm_b0_1 t1890 = gm_f_lc_load_at_dvvec6c((void *)NULL, cx, NULL, t1880, t1881, &t1887, ((uint64_t)0ULL), t1883, t1888, t1889);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t1891 = F.l0;
                                uint32_t t1892 = GM_LD(uint32_t, ((uint8_t *)&F.l199));
                                uint32_t t1893 = F.l200;
                                void * t1894 = F.l0;
                                void * t1895 = (void *)(((uint8_t *)t1894) + 200);
                                void * t1896 = GM_LD(void *, (((uint8_t *)&F.l198) + 8));
                                uint64_t t1897 = GM_LD(uint64_t, ((((uint8_t *)&F.l198) + 8) + 8));
                                uint32_t t1898 = F.l196;
                                if ((uintptr_t)t1898 >= (uintptr_t)(t1897)) gm_trap_index((uintptr_t)t1898, t1897, gm_srct8vis9r8b4d9, 644, 75);
                                uint64_t t1899 = GM_LD(uint64_t, (((uint8_t *)t1896) + (uintptr_t)t1898 * 8));
                                gm_tmn7n0n9raou5 t1900;
                                GM_ST(uint8_t, (uint8_t *)&t1900 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1900 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1900 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1900 + 0), ((uint8_t)0ULL));
                                gm_t9805qtonbsag t1901 = gm_f_get_bjkgton(t1895, t1899);
                                F.l348 = t1901;
                                uint8_t t1902 = (uint8_t)((((uint8_t *)&F.l348))[4] != 0);
                                if (t1902) {
                                    uint32_t t1903 = GM_LD(uint32_t, ((uint8_t *)&F.l348));
                                    F.l347 = t1903;
                                } else {
                                    F.l347 = ((uint32_t)4294967295ULL);
                                }
                                uint32_t t1904 = F.l347;
                                gm_tufm7evi61pnh t1905;
                                GM_ST(uint8_t, (uint8_t *)&t1905 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1905 + 10, 0);
                                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t1905 + 0), t1900);
                                GM_ST(uint8_t, ((uint8_t *)&t1905 + 8), ((uint8_t)0));
                                GM_ST(uint32_t, ((uint8_t *)&t1905 + 12), t1892);
                                GM_ST(uint32_t, ((uint8_t *)&t1905 + 16), t1893);
                                GM_ST(uint32_t, ((uint8_t *)&t1905 + 20), t1904);
                                gm_ti9ju7p1cvp3v t1906;
                                GM_ST(uint8_t, (uint8_t *)&t1906 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1906 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1906 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1906 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1906 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1906 + 48, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1906 + 0), ((uint8_t)27ULL));
                                GM_ST(gm_tufm7evi61pnh, ((uint8_t *)&t1906 + 8), t1905);
                                gm_b0_1 t1907 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t1891, &t1906);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t1908 = F.l0;
                            uint32_t t1909 = F.l200;
                            gm_b0_1 t1910 = gm_f_lc_give_380a4h8((void *)NULL, cx, NULL, t1908, t1909);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb141;
                        }
gm_lb142:;
                        void * t1911 = F.l0;
                        void * t1912 = F.l7;
                        gm_t88rcucg1b7uk t1913 = F.l197;
                        uint64_t t1914 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t1912, t1913);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint32_t t1915 = gm_f_lc_scratch_38h6rev(t1911, t1914);
                        F.l201 = t1915;
                        {
                            void * t1916 = F.l0;
                            uint32_t t1917 = F.l201;
                            void * t1918 = F.l7;
                            gm_t88rcucg1b7uk t1919 = F.l197;
                            gm_tlg23kb3oj23s t1920 = GM_LD(gm_tlg23kb3oj23s, ((uint8_t *)&F.l195));
                            uint64_t t1921 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t1918, t1919);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tl874t2atnlh3 t1922 = F.l6;
                            gm_b0_1 t1923 = gm_f_lc_get_puerdfi((void *)NULL, cx, NULL, t1916, t1917, &t1920, t1921, t1922);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t1924 = F.l0;
                            uint32_t t1925 = F.l196;
                            gm_t88rcucg1b7uk t1926 = F.l197;
                            gm_tplpbqf3duvn3 t1927;
                            GM_ST(uint32_t, ((uint8_t *)&t1927 + 0), t1925);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t1927 + 4), t1926);
                            gm_b16_8 t1928 = F.l1;
                            uint64_t t1929 = F.l2;
                            uint32_t t1930 = F.l194;
                            void * t1931 = F.l0;
                            uint32_t t1932 = F.l201;
                            void * t1933 = F.l7;
                            gm_t88rcucg1b7uk t1934 = F.l197;
                            gm_thhc5dhmsi8pk t1935;
                            memset(&t1935, 0, sizeof t1935);
                            GM_ST(uint8_t, ((uint8_t *)&t1935 + 0), ((uint8_t)16ULL));
                            GM_ST(gm_tplpbqf3duvn3, ((uint8_t *)&t1935 + 8), t1927);
                            uint64_t t1936 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t1933, t1934);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint32_t t1937 = (uint32_t)t1936;
                            gm_tcc1rq4n1avb2 t1938;
                            GM_ST(uint32_t, ((uint8_t *)&t1938 + 0), t1932);
                            GM_ST(uint32_t, ((uint8_t *)&t1938 + 4), t1937);
                            gm_t9rfq1ocel0om t1939;
                            GM_ST(uint8_t, (uint8_t *)&t1939 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1939 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1939 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t1939 + 4), t1938);
                            gm_b16_8 t1940 = gm_f_lc_args_of_m1908ir((void *)NULL, cx, NULL, t1931, t1939);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tl874t2atnlh3 t1941 = F.l6;
                            void * t1942 = (void *)((uint8_t *)&F.l8);
                            gm_b0_1 t1943 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t1924, &t1935, t1928, t1929, t1930, t1940, t1941, t1942);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
gm_lb141:;
                    goto gm_lb1;
                }
gm_lb140:;
                {
                    uint8_t t1944 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1945 = (uint8_t)(t1944 == ((uint8_t)20ULL));
                    if (!t1945) {
                        goto gm_lb143;
                    }
                    uint32_t t1946 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l202 = t1946;
                    uint8_t t1947 = GM_LD(uint8_t, ((((uint8_t *)gm_h227) + 16) + 4));
                    F.l203 = t1947;
                    {
                        memmove(((uint8_t *)&F.l204), ((((uint8_t *)gm_h227) + 16) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l205), ((((uint8_t *)gm_h227) + 16) + 64), 48);
                    }
                    {
                        void * t1948 = F.l0;
                        uint8_t t1949 = F.l203;
                        void * t1950 = F.l0;
                        void * t1951 = GM_LD(void *, (((uint8_t *)t1950) + 16));
                        gm_t88rcucg1b7uk t1952 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t1951, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l204))));
                        void * t1953 = F.l0;
                        void * t1954 = GM_LD(void *, (((uint8_t *)t1953) + 16));
                        gm_t88rcucg1b7uk t1955 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t1954, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l205))));
                        gm_t96noogrpespd t1956;
                        GM_ST(uint8_t, (uint8_t *)&t1956 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t1956 + 2, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t1956 + 0), t1949);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t1956 + 4), t1952);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t1956 + 8), t1955);
                        gm_b16_8 t1957 = F.l1;
                        uint64_t t1958 = F.l2;
                        uint32_t t1959 = F.l202;
                        void * t1960 = F.l0;
                        gm_t7b7esi3n9r90 t1961 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l204));
                        gm_t7b7esi3n9r90 t1962 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l205));
                        gm_t9ht437qjakp3 t1963;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1963 + 0), t1961);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1963 + 48), t1962);
                        gm_thhc5dhmsi8pk t1964;
                        memset(&t1964, 0, sizeof t1964);
                        GM_ST(uint8_t, ((uint8_t *)&t1964 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t96noogrpespd, ((uint8_t *)&t1964 + 8), t1956);
                        F.l206 = t1963;
                        void * t1965 = (void *)((uint8_t *)&F.l206);
                        uint64_t t1966 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t1967;
                        GM_ST(void *, (uint8_t *)&t1967, (void *)(((uint8_t *)t1965 + (uintptr_t)((uint64_t)0ULL) * 48)));
                        GM_ST(uintptr_t, (uint8_t *)&t1967 + 8, (uintptr_t)(t1966));
                        gm_b16_8 t1968 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t1960, t1967);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t1969 = F.l6;
                        void * t1970 = (void *)((uint8_t *)&F.l8);
                        gm_b0_1 t1971 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t1948, &t1964, t1957, t1958, t1959, t1968, t1969, t1970);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb143:;
                {
                    uint8_t t1972 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1973 = (uint8_t)(t1972 == ((uint8_t)21ULL));
                    if (!t1973) {
                        goto gm_lb144;
                    }
                    uint32_t t1974 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l207 = t1974;
                    {
                        memmove(((uint8_t *)&F.l208), ((((uint8_t *)gm_h227) + 16) + 16), 48);
                    }
                    uint32_t t1975 = GM_LD(uint32_t, ((((uint8_t *)gm_h227) + 16) + 64));
                    F.l209 = t1975;
                    {
                        void * t1976 = F.l0;
                        uint32_t t1977 = F.l209;
                        void * t1978 = F.l0;
                        void * t1979 = GM_LD(void *, (((uint8_t *)t1978) + 16));
                        gm_t88rcucg1b7uk t1980 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t1979, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l208))));
                        gm_tplpbqf3duvn3 t1981;
                        GM_ST(uint32_t, ((uint8_t *)&t1981 + 0), t1977);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t1981 + 4), t1980);
                        gm_b16_8 t1982 = F.l1;
                        uint64_t t1983 = F.l2;
                        uint32_t t1984 = F.l207;
                        void * t1985 = F.l0;
                        gm_t7b7esi3n9r90 t1986 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l208));
                        gm_ts1so7r5q9o16 t1987;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t1987 + 0), t1986);
                        gm_thhc5dhmsi8pk t1988;
                        memset(&t1988, 0, sizeof t1988);
                        GM_ST(uint8_t, ((uint8_t *)&t1988 + 0), ((uint8_t)6ULL));
                        GM_ST(gm_tplpbqf3duvn3, ((uint8_t *)&t1988 + 8), t1981);
                        F.l210 = t1987;
                        void * t1989 = (void *)((uint8_t *)&F.l210);
                        uint64_t t1990 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t1991;
                        GM_ST(void *, (uint8_t *)&t1991, (void *)(((uint8_t *)t1989 + (uintptr_t)((uint64_t)0ULL) * 48)));
                        GM_ST(uintptr_t, (uint8_t *)&t1991 + 8, (uintptr_t)(t1990));
                        gm_b16_8 t1992 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t1985, t1991);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t1993 = F.l6;
                        void * t1994 = (void *)((uint8_t *)&F.l8);
                        gm_b0_1 t1995 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t1976, &t1988, t1982, t1983, t1984, t1992, t1993, t1994);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb144:;
                {
                    uint8_t t1996 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t1997 = (uint8_t)(t1996 == ((uint8_t)22ULL));
                    if (!t1997) {
                        goto gm_lb145;
                    }
                    uint32_t t1998 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l211 = t1998;
                    {
                        memmove(((uint8_t *)&F.l212), ((((uint8_t *)gm_h227) + 16) + 16), 48);
                    }
                    uint32_t t1999 = GM_LD(uint32_t, ((((uint8_t *)gm_h227) + 16) + 64));
                    F.l213 = t1999;
                    {
                        memmove(((uint8_t *)&F.l214), ((((uint8_t *)gm_h227) + 16) + 80), 48);
                    }
                    {
                        void * t2000 = F.l0;
                        uint32_t t2001 = F.l213;
                        void * t2002 = F.l0;
                        void * t2003 = GM_LD(void *, (((uint8_t *)t2002) + 16));
                        gm_t88rcucg1b7uk t2004 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t2003, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l214))));
                        gm_tplpbqf3duvn3 t2005;
                        GM_ST(uint32_t, ((uint8_t *)&t2005 + 0), t2001);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t2005 + 4), t2004);
                        gm_b16_8 t2006 = F.l1;
                        uint64_t t2007 = F.l2;
                        uint32_t t2008 = F.l211;
                        void * t2009 = F.l0;
                        gm_t7b7esi3n9r90 t2010 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l212));
                        gm_t7b7esi3n9r90 t2011 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l214));
                        gm_t9ht437qjakp3 t2012;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t2012 + 0), t2010);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t2012 + 48), t2011);
                        gm_thhc5dhmsi8pk t2013;
                        memset(&t2013, 0, sizeof t2013);
                        GM_ST(uint8_t, ((uint8_t *)&t2013 + 0), ((uint8_t)7ULL));
                        GM_ST(gm_tplpbqf3duvn3, ((uint8_t *)&t2013 + 8), t2005);
                        F.l215 = t2012;
                        void * t2014 = (void *)((uint8_t *)&F.l215);
                        uint64_t t2015 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t2016;
                        GM_ST(void *, (uint8_t *)&t2016, (void *)(((uint8_t *)t2014 + (uintptr_t)((uint64_t)0ULL) * 48)));
                        GM_ST(uintptr_t, (uint8_t *)&t2016 + 8, (uintptr_t)(t2015));
                        gm_b16_8 t2017 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t2009, t2016);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t2018 = F.l6;
                        void * t2019 = (void *)((uint8_t *)&F.l8);
                        gm_b0_1 t2020 = gm_f_lc_generic_4ek642l((void *)NULL, cx, NULL, t2000, &t2013, t2006, t2007, t2008, t2017, t2018, t2019);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb145:;
                {
                    {
                        uint8_t t2021 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                        uint8_t t2022 = (uint8_t)(t2021 == ((uint8_t)26ULL));
                        if (!t2022) {
                            goto gm_lb146;
                        }
                        memmove(((uint8_t *)&F.l216), (((uint8_t *)gm_h227) + 16), 192);
                        {
                            switch (gm_c_lc_inst_t10upan_2023(&F, env, cx, inst)) {
                            case 1:
                                goto gm_lad;
                            case 2:
                                goto gm_fret;
                            case 3:
                                goto gm_lb147;
                            }
                        }
gm_lb147:;
                        goto gm_lb1;
                    }
                }
gm_lb146:;
            }
            {
                {
                    uint8_t t2285 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2286 = (uint8_t)(t2285 == ((uint8_t)27ULL));
                    if (!t2286) {
                        goto gm_lb176;
                    }
                    uint32_t t2287 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l246 = t2287;
                    gm_b16_8 t2288 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 8));
                    F.l247 = t2288;
                    void * t2289 = F.l0;
                    uint32_t t2290 = F.l4;
                    gm_b0_1 t2291 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2289, t2290);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t2292 = F.l0;
                    uint32_t t2293 = F.l246;
                    gm_b16_8 t2294 = F.l247;
                    gm_b16_8 t2295 = GM_LD(gm_b16_8, ((uint8_t *)&t2294));
                    gm_b0_1 t2296 = gm_f_lc_block_ggqd9or((void *)NULL, cx, NULL, t2292, t2293, t2295);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t2297 = F.l0;
                    uint32_t t2298 = GM_LD(uint32_t, (((uint8_t *)t2297) + 296));
                    F.l248 = t2298;
                    void * t2299 = F.l0;
                    void * t2300 = F.l0;
                    uint32_t t2301 = GM_LD(uint32_t, (((uint8_t *)t2300) + 296));
                    uint32_t r2302; bool o2303 = __builtin_add_overflow(t2301, ((uint32_t)1ULL), &r2302);
                    if (o2303) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 710, 13);
                    uint32_t t2304 = r2302;
                    GM_ST(uint32_t, (((uint8_t *)t2299) + 296), t2304);
                    void * t2305 = F.l0;
                    uint32_t t2306 = F.l248;
                    gm_b0_1 t2307 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2305, t2306);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = ((uint64_t)1ULL);
                    goto gm_fret;
                }
gm_lb176:;
                {
                    uint8_t t2308 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2309 = (uint8_t)(t2308 == ((uint8_t)28ULL));
                    if (!t2309) {
                        goto gm_lb177;
                    }
                    uint32_t t2310 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l249 = t2310;
                    gm_b16_8 t2311 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 8));
                    F.l250 = t2311;
                    void * t2312 = F.l0;
                    uint32_t t2313 = F.l4;
                    gm_b0_1 t2314 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2312, t2313);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t2315 = F.l0;
                        void * t2316 = (void *)(((uint8_t *)t2315) + 320);
                        uint32_t t2317 = F.l249;
                        gm_tnv4vgg19jsld t2318;
                        GM_ST(uint8_t, (uint8_t *)&t2318 + 13, 0);
                        GM_ST(uint16_t, (uint8_t *)&t2318 + 14, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t2318 + 0), t2317);
                        GM_ST(uint32_t, ((uint8_t *)&t2318 + 4), ((uint32_t)4294967295ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t2318 + 8), ((uint32_t)4294967295ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t2318 + 12), ((uint8_t)0));
                        GM_ST(uint32_t, ((uint8_t *)&t2318 + 16), ((uint32_t)4294967295ULL));
                        gm_b0_1 t2319 = gm_f_push_65fk5re((void *)NULL, cx, NULL, t2316, &t2318);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t2320 = F.l0;
                    uint32_t t2321 = gm_f_lc_here_ncattc7(t2320);
                    F.l251 = t2321;
                    uint32_t t2322 = F.l251;
                    void * t2323 = F.l0;
                    uint32_t t2324 = GM_LD(uint32_t, (((uint8_t *)t2323) + 300));
                    uint8_t t2325 = (t2322 > t2324);
                    if (t2325) {
                        void * t2326 = F.l0;
                        uint32_t t2327 = F.l251;
                        GM_ST(uint32_t, (((uint8_t *)t2326) + 300), t2327);
                    }
                    void * t2328 = F.l0;
                    gm_b16_8 t2329 = F.l250;
                    gm_b16_8 t2330 = GM_LD(gm_b16_8, ((uint8_t *)&t2329));
                    gm_b0_1 t2331 = gm_f_lc_list_23jf0oo((void *)NULL, cx, NULL, t2328, t2330);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        void * t2332 = F.l0;
                        uint32_t t2333 = F.l251;
                        gm_ti9ju7p1cvp3v t2334;
                        memset(&t2334, 0, sizeof t2334);
                        GM_ST(uint8_t, ((uint8_t *)&t2334 + 0), ((uint8_t)74ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t2334 + 8), t2333);
                        gm_b0_1 t2335 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2332, &t2334);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t2336 = F.l0;
                        void * t2337 = (void *)(((uint8_t *)t2336) + 320);
                        gm_t2eqm3cil0dll t2338;
                        gm_f_pop_0k64l3p((void *)&t2338, t2337);
                    }
                    void * t2339 = F.l0;
                    uint32_t t2340 = GM_LD(uint32_t, (((uint8_t *)t2339) + 296));
                    F.l252 = t2340;
                    void * t2341 = F.l0;
                    void * t2342 = F.l0;
                    uint32_t t2343 = GM_LD(uint32_t, (((uint8_t *)t2342) + 296));
                    uint32_t r2344; bool o2345 = __builtin_add_overflow(t2343, ((uint32_t)1ULL), &r2344);
                    if (o2345) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 723, 13);
                    uint32_t t2346 = r2344;
                    GM_ST(uint32_t, (((uint8_t *)t2341) + 296), t2346);
                    void * t2347 = F.l0;
                    uint32_t t2348 = F.l252;
                    gm_b0_1 t2349 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2347, t2348);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = ((uint64_t)1ULL);
                    goto gm_fret;
                }
gm_lb177:;
                {
                    uint8_t t2350 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2351 = (uint8_t)(t2350 == ((uint8_t)29ULL));
                    if (!t2351) {
                        goto gm_lb178;
                    }
                    {
                        memmove(((uint8_t *)&F.l253), (((uint8_t *)gm_h227) + 16), 48);
                    }
                    gm_b16_8 t2352 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 48));
                    F.l254 = t2352;
                    gm_b16_8 t2353 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 64));
                    F.l255 = t2353;
                    {
                        {
                            uint64_t t2354 = GM_LD(uint64_t, (((uint8_t *)&F.l255) + 8));
                            uint8_t t2355 = ((t2354 == ((uint64_t)0ULL)));
                            if (!t2355) {
                                goto gm_lb180;
                            }
                            uint64_t t2356 = GM_LD(uint64_t, (((uint8_t *)&F.l254) + 8));
                            uint8_t t2357 = ((t2356 == ((uint64_t)1ULL)));
                            if (!t2357) {
                                goto gm_lb180;
                            }
                            {
                                {
                                    void * t2358 = GM_LD(void *, ((uint8_t *)&F.l254));
                                    uint64_t t2359 = GM_LD(uint64_t, (((uint8_t *)&F.l254) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t2359)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t2359, gm_srct8vis9r8b4d9, 730, 29);
                                    uint8_t t2360 = GM_LD(uint8_t, ((((uint8_t *)t2358) + (uintptr_t)((uint64_t)0ULL) * 224) + 0));
                                    uint8_t t2361 = (uint8_t)(t2360 == ((uint8_t)30ULL));
                                    if (!t2361) {
                                        goto gm_lb182;
                                    }
                                    uint32_t t2362 = GM_LD(uint32_t, ((((uint8_t *)t2358) + (uintptr_t)((uint64_t)0ULL) * 224) + 16));
                                    F.l256 = t2362;
                                    void * t2363 = F.l0;
                                    uint32_t t2364 = F.l256;
                                    uint8_t t2365 = gm_f_lc_br_needs_5jajlk0(t2363, t2364);
                                    uint8_t t2366 = (uint8_t)!t2365;
                                    if (!t2366) {
                                        goto gm_lb182;
                                    }
                                    {
                                        void * t2367 = F.l0;
                                        void * t2368 = F.l0;
                                        uint32_t t2369 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2368, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l253)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_tcc1rq4n1avb2 t2370;
                                        GM_ST(uint32_t, ((uint8_t *)&t2370 + 0), t2369);
                                        GM_ST(uint32_t, ((uint8_t *)&t2370 + 4), ((uint32_t)0ULL));
                                        gm_ti9ju7p1cvp3v t2371;
                                        memset(&t2371, 0, sizeof t2371);
                                        GM_ST(uint8_t, ((uint8_t *)&t2371 + 0), ((uint8_t)36ULL));
                                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t2371 + 8), t2370);
                                        uint32_t t2372 = gm_f_lc_jump_uiil7sq((void *)NULL, cx, NULL, t2367, &t2371);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l257 = t2372;
                                    }
                                    void * t2373 = F.l0;
                                    void * t2374 = (void *)(((uint8_t *)t2373) + 256);
                                    uint32_t t2375 = F.l257;
                                    uint32_t t2376 = F.l256;
                                    gm_tcc1rq4n1avb2 t2377;
                                    GM_ST(uint32_t, ((uint8_t *)&t2377 + 0), t2375);
                                    GM_ST(uint32_t, ((uint8_t *)&t2377 + 4), t2376);
                                    gm_b0_1 t2378 = gm_f_push_hmr5a2t((void *)NULL, cx, NULL, t2374, t2377);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t2379 = F.l0;
                                    uint32_t t2380 = F.l4;
                                    gm_b0_1 t2381 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2379, t2380);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t2382 = F.l0;
                                    void * t2383 = F.l0;
                                    uint32_t t2384 = GM_LD(uint32_t, (((uint8_t *)t2383) + 296));
                                    uint32_t r2385; bool o2386 = __builtin_add_overflow(t2384, ((uint32_t)2ULL), &r2385);
                                    if (o2386) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 734, 21);
                                    uint32_t t2387 = r2385;
                                    GM_ST(uint32_t, (((uint8_t *)t2382) + 296), t2387);
                                    void * t2388 = F.l0;
                                    uint32_t t2389 = F.l4;
                                    uint32_t r2390; bool o2391 = __builtin_add_overflow(t2389, ((uint32_t)1ULL), &r2390);
                                    if (o2391) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 735, 30);
                                    uint32_t t2392 = r2390;
                                    gm_b0_1 t2393 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2388, t2392);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    void * t2394 = F.l0;
                                    uint32_t t2395 = F.l4;
                                    uint32_t r2396; bool o2397 = __builtin_add_overflow(t2395, ((uint32_t)2ULL), &r2396);
                                    if (o2397) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 736, 30);
                                    uint32_t t2398 = r2396;
                                    gm_b0_1 t2399 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2394, t2398);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = ((uint64_t)1ULL);
                                    goto gm_fret;
                                }
gm_lb182:;
                            }
gm_lb181:;
                            goto gm_lb179;
                        }
gm_lb180:;
                    }
gm_lb179:;
                    {
                        void * t2400 = F.l0;
                        void * t2401 = F.l0;
                        uint32_t t2402 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2401, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l253)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tcc1rq4n1avb2 t2403;
                        GM_ST(uint32_t, ((uint8_t *)&t2403 + 0), t2402);
                        GM_ST(uint32_t, ((uint8_t *)&t2403 + 4), ((uint32_t)0ULL));
                        gm_ti9ju7p1cvp3v t2404;
                        memset(&t2404, 0, sizeof t2404);
                        GM_ST(uint8_t, ((uint8_t *)&t2404 + 0), ((uint8_t)35ULL));
                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t2404 + 8), t2403);
                        uint32_t t2405 = gm_f_lc_jump_uiil7sq((void *)NULL, cx, NULL, t2400, &t2404);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l258 = t2405;
                    }
                    void * t2406 = F.l0;
                    uint32_t t2407 = F.l4;
                    gm_b0_1 t2408 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2406, t2407);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t2409 = F.l0;
                    uint32_t t2410 = F.l258;
                    gm_b16_8 t2411 = F.l254;
                    gm_b16_8 t2412 = GM_LD(gm_b16_8, ((uint8_t *)&t2411));
                    gm_b16_8 t2413 = F.l255;
                    gm_b16_8 t2414 = GM_LD(gm_b16_8, ((uint8_t *)&t2413));
                    gm_b0_1 t2415 = gm_f_lc_if_body_nv3uvpd((void *)NULL, cx, NULL, t2409, t2410, t2412, t2414);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t2416 = F.l0;
                    uint32_t t2417 = GM_LD(uint32_t, (((uint8_t *)t2416) + 296));
                    F.l259 = t2417;
                    void * t2418 = F.l0;
                    void * t2419 = F.l0;
                    uint32_t t2420 = GM_LD(uint32_t, (((uint8_t *)t2419) + 296));
                    uint32_t r2421; bool o2422 = __builtin_add_overflow(t2420, ((uint32_t)1ULL), &r2421);
                    if (o2422) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 744, 13);
                    uint32_t t2423 = r2421;
                    GM_ST(uint32_t, (((uint8_t *)t2418) + 296), t2423);
                    void * t2424 = F.l0;
                    uint32_t t2425 = F.l259;
                    gm_b0_1 t2426 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2424, t2425);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = ((uint64_t)1ULL);
                    goto gm_fret;
                }
gm_lb178:;
                {
                    uint8_t t2427 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2428 = (uint8_t)(t2427 == ((uint8_t)30ULL));
                    if (!t2428) {
                        goto gm_lb183;
                    }
                    uint32_t t2429 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l260 = t2429;
                    void * t2430 = F.l0;
                    uint32_t t2431 = F.l260;
                    gm_tl874t2atnlh3 t2432 = F.l6;
                    gm_b0_1 t2433 = gm_f_lc_br_6utttb3((void *)NULL, cx, NULL, t2430, t2431, t2432);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb183:;
                {
                    uint8_t t2434 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2435 = (uint8_t)(t2434 == ((uint8_t)31ULL));
                    if (!t2435) {
                        goto gm_lb184;
                    }
                    {
                        memmove(((uint8_t *)&F.l261), (((uint8_t *)gm_h227) + 16), 48);
                    }
                    uint8_t t2436 = GM_LD(uint8_t, ((((uint8_t *)gm_h227) + 16) + 48));
                    F.l262 = t2436;
                    uint32_t t2437 = GM_LD(uint32_t, ((((uint8_t *)gm_h227) + 16) + 52));
                    F.l263 = t2437;
                    {
                        void * t2438 = F.l0;
                        uint32_t t2439 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2438, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l261)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l264 = t2439;
                    }
                    void * t2440 = F.l0;
                    uint32_t t2441 = F.l263;
                    uint8_t t2442 = gm_f_lc_br_needs_5jajlk0(t2440, t2441);
                    if (t2442) {
                        uint8_t t2443 = F.l262;
                        if (t2443) {
                            void * t2444 = F.l0;
                            uint32_t t2445 = F.l264;
                            gm_tcc1rq4n1avb2 t2446;
                            GM_ST(uint32_t, ((uint8_t *)&t2446 + 0), t2445);
                            GM_ST(uint32_t, ((uint8_t *)&t2446 + 4), ((uint32_t)0ULL));
                            gm_ti9ju7p1cvp3v t2447;
                            memset(&t2447, 0, sizeof t2447);
                            GM_ST(uint8_t, ((uint8_t *)&t2447 + 0), ((uint8_t)36ULL));
                            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t2447 + 8), t2446);
                            uint32_t t2448 = gm_f_lc_jump_uiil7sq((void *)NULL, cx, NULL, t2444, &t2447);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l265 = t2448;
                        } else {
                            void * t2449 = F.l0;
                            uint32_t t2450 = F.l264;
                            gm_tcc1rq4n1avb2 t2451;
                            GM_ST(uint32_t, ((uint8_t *)&t2451 + 0), t2450);
                            GM_ST(uint32_t, ((uint8_t *)&t2451 + 4), ((uint32_t)0ULL));
                            gm_ti9ju7p1cvp3v t2452;
                            memset(&t2452, 0, sizeof t2452);
                            GM_ST(uint8_t, ((uint8_t *)&t2452 + 0), ((uint8_t)35ULL));
                            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t2452 + 8), t2451);
                            uint32_t t2453 = gm_f_lc_jump_uiil7sq((void *)NULL, cx, NULL, t2449, &t2452);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l265 = t2453;
                        }
                        void * t2454 = F.l0;
                        uint32_t t2455 = F.l263;
                        gm_tl874t2atnlh3 t2456 = F.l6;
                        gm_b0_1 t2457 = gm_f_lc_br_6utttb3((void *)NULL, cx, NULL, t2454, t2455, t2456);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t2458 = F.l0;
                        uint32_t t2459 = F.l265;
                        void * t2460 = F.l0;
                        uint32_t t2461 = gm_f_lc_here_ncattc7(t2460);
                        gm_f_lc_patch_j7grjv5(t2458, t2459, t2461);
                    } else {
                        uint8_t t2462 = F.l262;
                        if (t2462) {
                            void * t2463 = F.l0;
                            uint32_t t2464 = F.l264;
                            gm_tcc1rq4n1avb2 t2465;
                            GM_ST(uint32_t, ((uint8_t *)&t2465 + 0), t2464);
                            GM_ST(uint32_t, ((uint8_t *)&t2465 + 4), ((uint32_t)0ULL));
                            gm_ti9ju7p1cvp3v t2466;
                            memset(&t2466, 0, sizeof t2466);
                            GM_ST(uint8_t, ((uint8_t *)&t2466 + 0), ((uint8_t)35ULL));
                            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t2466 + 8), t2465);
                            uint32_t t2467 = gm_f_lc_jump_uiil7sq((void *)NULL, cx, NULL, t2463, &t2466);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l266 = t2467;
                        } else {
                            void * t2468 = F.l0;
                            uint32_t t2469 = F.l264;
                            gm_tcc1rq4n1avb2 t2470;
                            GM_ST(uint32_t, ((uint8_t *)&t2470 + 0), t2469);
                            GM_ST(uint32_t, ((uint8_t *)&t2470 + 4), ((uint32_t)0ULL));
                            gm_ti9ju7p1cvp3v t2471;
                            memset(&t2471, 0, sizeof t2471);
                            GM_ST(uint8_t, ((uint8_t *)&t2471 + 0), ((uint8_t)36ULL));
                            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t2471 + 8), t2470);
                            uint32_t t2472 = gm_f_lc_jump_uiil7sq((void *)NULL, cx, NULL, t2468, &t2471);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l266 = t2472;
                        }
                        void * t2473 = F.l0;
                        void * t2474 = (void *)(((uint8_t *)t2473) + 256);
                        uint32_t t2475 = F.l266;
                        uint32_t t2476 = F.l263;
                        gm_tcc1rq4n1avb2 t2477;
                        GM_ST(uint32_t, ((uint8_t *)&t2477 + 0), t2475);
                        GM_ST(uint32_t, ((uint8_t *)&t2477 + 4), t2476);
                        gm_b0_1 t2478 = gm_f_push_hmr5a2t((void *)NULL, cx, NULL, t2474, t2477);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb184:;
                {
                    uint8_t t2479 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2480 = (uint8_t)(t2479 == ((uint8_t)32ULL));
                    if (!t2480) {
                        goto gm_lb185;
                    }
                    memmove(((uint8_t *)&F.l267), (((uint8_t *)gm_h227) + 16), 64);
                    uint8_t t2481 = (uint8_t)((((uint8_t *)&F.l267))[48] != 0);
                    if (t2481) {
                        memmove(((uint8_t *)&F.l268), ((uint8_t *)&F.l267), 48);
                    } else {
                        void * t2482 = F.l7;
                        void * t2483 = GM_LD(void *, (((uint8_t *)t2482) + 8));
                        void * t2484 = (void *)(((uint8_t *)t2483) + 8);
                        gm_t88rcucg1b7uk t2485 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t2484);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        memset(&F.l268, 0, sizeof F.l268);
                        GM_ST(uint8_t, ((uint8_t *)&F.l268 + 0), ((uint8_t)3ULL));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l268 + 16), t2485);
                    }
                    void * t2486 = F.l0;
                    uint8_t t2487 = gm_f_lc_in_sub_stea626(t2486);
                    if (t2487) {
                        {
                            void * t2488 = F.l7;
                            void * t2489 = F.l0;
                            void * t2490 = GM_LD(void *, (((uint8_t *)t2489) + 16));
                            gm_t88rcucg1b7uk t2491 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t2490, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l268))));
                            uint64_t t2492 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t2488, t2491);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t2493 = (t2492 > ((uint64_t)0ULL));
                            if (t2493) {
                                void * t2494 = F.l0;
                                gm_t9rfq1ocel0om t2495 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t2494, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l268)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tljrakdfgqaqk t2496;
                                GM_ST(uint8_t, (uint8_t *)&t2496 + 13, 0);
                                GM_ST(uint16_t, (uint8_t *)&t2496 + 14, 0);
                                GM_ST(gm_t9rfq1ocel0om, ((uint8_t *)&t2496), t2495);
                                ((uint8_t *)&t2496)[12] = 1;
                                F.l269 = t2496;
                            } else {
                                gm_tljrakdfgqaqk t2497;
                                memset(&t2497, 0, sizeof t2497);
                                F.l269 = t2497;
                            }
                        }
                        {
                            void * t2498 = F.l0;
                            gm_tljrakdfgqaqk t2499 = F.l269;
                            void * t2500 = F.l0;
                            void * t2501 = GM_LD(void *, (((uint8_t *)t2500) + 16));
                            gm_t88rcucg1b7uk t2502 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t2501) + 40));
                            gm_tl874t2atnlh3 t2503 = F.l6;
                            gm_t7pnmbsgd9mnq t2504;
                            GM_ST(uint8_t, (uint8_t *)&t2504 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t2504 + 2, 0);
                            GM_ST(uint64_t, (uint8_t *)&t2504 + 8, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t2504 + 0), ((uint8_t)2ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t2504 + 4), ((uint32_t)0ULL));
                            gm_tmkrta74bdadr t2505;
                            GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t2505 + 0), t2504);
                            GM_ST(gm_tljrakdfgqaqk, ((uint8_t *)&t2505 + 16), t2499);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t2505 + 32), t2502);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t2505 + 36), t2503);
                            void * t2506 = gm_f_new_rqsivcd((void *)NULL, cx, NULL, &t2505, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k7p6vulaq45)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_ti9ju7p1cvp3v t2507;
                            memset(&t2507, 0, sizeof t2507);
                            GM_ST(uint8_t, ((uint8_t *)&t2507 + 0), ((uint8_t)42ULL));
                            GM_ST(void *, ((uint8_t *)&t2507 + 8), t2506);
                            gm_b0_1 t2508 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2498, &t2507);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    } else {
                        {
                            {
                                uint8_t t2509 = GM_LD(uint8_t, (((uint8_t *)&F.l268) + 0));
                                uint8_t t2510 = (uint8_t)(t2509 == ((uint8_t)3ULL));
                                if (!t2510) {
                                    goto gm_lb187;
                                }
                                F.l359 = ((uint8_t)1);
                                goto gm_lb186;
                            }
gm_lb187:;
                            {
                                F.l359 = ((uint8_t)0);
                                goto gm_lb186;
                            }
gm_lb188:;
                            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 766, 23);
                        }
gm_lb186:;
                        uint8_t t2511 = F.l359;
                        if (t2511) {
                            F.l358 = ((uint8_t)1);
                        } else {
                            void * t2512 = F.l7;
                            void * t2513 = F.l0;
                            void * t2514 = GM_LD(void *, (((uint8_t *)t2513) + 16));
                            gm_t88rcucg1b7uk t2515 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t2514, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l268))));
                            uint64_t t2516 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t2512, t2515);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t2517 = ((t2516 == ((uint64_t)0ULL)));
                            F.l358 = t2517;
                        }
                        uint8_t t2518 = F.l358;
                        if (t2518) {
                            void * t2519 = F.l0;
                            gm_ti9ju7p1cvp3v t2520;
                            memset(&t2520, 0, sizeof t2520);
                            GM_ST(uint8_t, ((uint8_t *)&t2520 + 0), ((uint8_t)73ULL));
                            gm_b0_1 t2521 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2519, &t2520);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        } else {
                            void * t2522 = F.l0;
                            uint8_t t2523 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t2522, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l268)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            if (t2523) {
                                void * t2524 = F.l0;
                                void * t2525 = F.l0;
                                uint32_t t2526 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t2525, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l268)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_ti9ju7p1cvp3v t2527;
                                memset(&t2527, 0, sizeof t2527);
                                GM_ST(uint8_t, ((uint8_t *)&t2527 + 0), ((uint8_t)71ULL));
                                GM_ST(uint32_t, ((uint8_t *)&t2527 + 8), t2526);
                                gm_b0_1 t2528 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2524, &t2527);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            } else {
                                void * t2529 = F.l0;
                                gm_t9rfq1ocel0om t2530 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t2529, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l268)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l270 = t2530;
                                {
                                    {
                                        uint8_t t2531 = GM_LD(uint8_t, (((uint8_t *)&F.l270) + 0));
                                        uint8_t t2532 = (uint8_t)(t2531 == ((uint8_t)1ULL));
                                        if (!t2532) {
                                            goto gm_lb190;
                                        }
                                        uint32_t t2533 = GM_LD(uint32_t, (((uint8_t *)&F.l270) + 4));
                                        F.l271 = t2533;
                                        uint32_t t2534 = GM_LD(uint32_t, ((((uint8_t *)&F.l270) + 4) + 4));
                                        F.l272 = t2534;
                                        void * t2535 = F.l0;
                                        uint32_t t2536 = F.l271;
                                        uint32_t t2537 = F.l272;
                                        gm_tcc1rq4n1avb2 t2538;
                                        GM_ST(uint32_t, ((uint8_t *)&t2538 + 0), t2536);
                                        GM_ST(uint32_t, ((uint8_t *)&t2538 + 4), t2537);
                                        gm_ti9ju7p1cvp3v t2539;
                                        memset(&t2539, 0, sizeof t2539);
                                        GM_ST(uint8_t, ((uint8_t *)&t2539 + 0), ((uint8_t)72ULL));
                                        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t2539 + 8), t2538);
                                        gm_b0_1 t2540 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2535, &t2539);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb189;
                                    }
gm_lb190:;
                                }
gm_lb189:;
                            }
                        }
                    }
                    goto gm_lb1;
                }
gm_lb185:;
                {
                    uint8_t t2541 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2542 = (uint8_t)(t2541 == ((uint8_t)33ULL));
                    if (!t2542) {
                        goto gm_lb191;
                    }
                    uint8_t t2543 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 16));
                    F.l273 = t2543;
                    gm_b16_8 t2544 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 8));
                    F.l274 = t2544;
                    void * t2545 = F.l0;
                    uint32_t t2546 = F.l4;
                    gm_b0_1 t2547 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2545, t2546);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t2548 = F.l0;
                    gm_b16_8 t2549 = F.l274;
                    gm_b16_8 t2550 = GM_LD(gm_b16_8, ((uint8_t *)&t2549));
                    void * t2551 = gm_f_lc_sub_s33dsse((void *)NULL, cx, NULL, t2548, t2550);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l275 = t2551;
                    void * t2552 = F.l0;
                    uint8_t t2553 = F.l273;
                    void * t2554 = F.l275;
                    gm_tgtub0v94d5u5 t2555;
                    GM_ST(uint8_t, (uint8_t *)&t2555 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t2555 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t2555 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t2555 + 0), t2553);
                    GM_ST(void *, ((uint8_t *)&t2555 + 8), t2554);
                    gm_ti9ju7p1cvp3v t2556;
                    memset(&t2556, 0, sizeof t2556);
                    GM_ST(uint8_t, ((uint8_t *)&t2556 + 0), ((uint8_t)44ULL));
                    GM_ST(gm_tgtub0v94d5u5, ((uint8_t *)&t2556 + 8), t2555);
                    gm_b0_1 t2557 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2552, &t2556);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t2558 = F.l0;
                    uint32_t t2559 = GM_LD(uint32_t, (((uint8_t *)t2558) + 296));
                    F.l276 = t2559;
                    void * t2560 = F.l0;
                    void * t2561 = F.l0;
                    uint32_t t2562 = GM_LD(uint32_t, (((uint8_t *)t2561) + 296));
                    uint32_t r2563; bool o2564 = __builtin_add_overflow(t2562, ((uint32_t)1ULL), &r2563);
                    if (o2564) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 780, 13);
                    uint32_t t2565 = r2563;
                    GM_ST(uint32_t, (((uint8_t *)t2560) + 296), t2565);
                    void * t2566 = F.l0;
                    uint32_t t2567 = F.l276;
                    gm_b0_1 t2568 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2566, t2567);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = ((uint64_t)1ULL);
                    goto gm_fret;
                }
gm_lb191:;
                {
                    uint8_t t2569 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2570 = (uint8_t)(t2569 == ((uint8_t)34ULL));
                    if (!t2570) {
                        goto gm_lb192;
                    }
                    {
                        memmove(((uint8_t *)&F.l277), (((uint8_t *)gm_h227) + 16), 48);
                    }
                    {
                        void * t2571 = F.l0;
                        void * t2572 = F.l0;
                        gm_t7b7esi3n9r90 t2573 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l277));
                        gm_ts1so7r5q9o16 t2574;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t2574 + 0), t2573);
                        gm_thhc5dhmsi8pk t2575;
                        memset(&t2575, 0, sizeof t2575);
                        GM_ST(uint8_t, ((uint8_t *)&t2575 + 0), ((uint8_t)17ULL));
                        F.l278 = t2574;
                        void * t2576 = (void *)((uint8_t *)&F.l278);
                        uint64_t t2577 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t2578;
                        GM_ST(void *, (uint8_t *)&t2578, (void *)(((uint8_t *)t2576 + (uintptr_t)((uint64_t)0ULL) * 48)));
                        GM_ST(uintptr_t, (uint8_t *)&t2578 + 8, (uintptr_t)(t2577));
                        gm_b16_8 t2579 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t2572, t2578);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t2580 = F.l7;
                        void * t2581 = GM_LD(void *, (((uint8_t *)t2580) + 8));
                        void * t2582 = (void *)(((uint8_t *)t2581) + 8);
                        gm_tj2m9dbh1ekv6 t2583;
                        GM_ST(uint8_t, (uint8_t *)&t2583 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t2583 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t2583 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t2583 + 0), ((uint8_t)0ULL));
                        gm_t88rcucg1b7uk t2584 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t2582);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t2585 = F.l6;
                        gm_b0_1 t2586 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t2571, &t2575, t2579, t2583, t2584, t2585, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb192:;
                {
                    uint8_t t2587 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2588 = (uint8_t)(t2587 == ((uint8_t)35ULL));
                    if (!t2588) {
                        goto gm_lb193;
                    }
                    memmove(((uint8_t *)&F.l279), (((uint8_t *)gm_h227) + 16), 64);
                    {
                        {
                            uint8_t t2589 = (uint8_t)((((uint8_t *)&F.l279))[48] != 0);
                            if (!t2589) {
                                goto gm_lb195;
                            }
                            {
                                memmove(((uint8_t *)&F.l280), ((uint8_t *)&F.l279), 48);
                            }
                            {
                                void * t2590 = F.l0;
                                void * t2591 = F.l0;
                                gm_t9rfq1ocel0om t2592 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t2591, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l280)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint32_t t2593 = gm_f_arg_at_q821du9(t2592);
                                void * t2594 = F.l0;
                                void * t2595 = F.l7;
                                void * t2596 = GM_LD(void *, (((uint8_t *)t2595) + 8));
                                void * t2597 = (void *)(((uint8_t *)t2596) + 8);
                                gm_t88rcucg1b7uk t2598 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t2597);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t2599 = F.l6;
                                void * t2600 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t2594, t2598, t2599);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t3hcdie243ee3 t2601;
                                GM_ST(uint8_t, (uint8_t *)&t2601 + 5, 0);
                                GM_ST(uint16_t, (uint8_t *)&t2601 + 6, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t2601 + 0), t2593);
                                GM_ST(uint8_t, ((uint8_t *)&t2601 + 4), ((uint8_t)1));
                                GM_ST(void *, ((uint8_t *)&t2601 + 8), t2600);
                                gm_ti9ju7p1cvp3v t2602;
                                memset(&t2602, 0, sizeof t2602);
                                GM_ST(uint8_t, ((uint8_t *)&t2602 + 0), ((uint8_t)58ULL));
                                GM_ST(gm_t3hcdie243ee3, ((uint8_t *)&t2602 + 8), t2601);
                                gm_b0_1 t2603 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2590, &t2602);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb194;
                        }
gm_lb195:;
                        void * t2604 = F.l0;
                        void * t2605 = F.l0;
                        void * t2606 = F.l7;
                        void * t2607 = GM_LD(void *, (((uint8_t *)t2606) + 8));
                        void * t2608 = (void *)(((uint8_t *)t2607) + 8);
                        gm_t88rcucg1b7uk t2609 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t2608);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tl874t2atnlh3 t2610 = F.l6;
                        void * t2611 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t2605, t2609, t2610);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t3hcdie243ee3 t2612;
                        GM_ST(uint8_t, (uint8_t *)&t2612 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t2612 + 6, 0);
                        GM_ST(uint32_t, ((uint8_t *)&t2612 + 0), ((uint32_t)0ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t2612 + 4), ((uint8_t)0));
                        GM_ST(void *, ((uint8_t *)&t2612 + 8), t2611);
                        gm_ti9ju7p1cvp3v t2613;
                        memset(&t2613, 0, sizeof t2613);
                        GM_ST(uint8_t, ((uint8_t *)&t2613 + 0), ((uint8_t)58ULL));
                        GM_ST(gm_t3hcdie243ee3, ((uint8_t *)&t2613 + 8), t2612);
                        gm_b0_1 t2614 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2604, &t2613);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb194:;
                    goto gm_lb1;
                }
gm_lb193:;
                {
                    uint8_t t2615 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2616 = (uint8_t)(t2615 == ((uint8_t)36ULL));
                    if (!t2616) {
                        goto gm_lb196;
                    }
                    gm_b16_8 t2617 = GM_LD(gm_b16_8, (((uint8_t *)gm_h227) + 16));
                    F.l281 = t2617;
                    void * t2618 = F.l0;
                    uint32_t t2619 = F.l4;
                    gm_b0_1 t2620 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2618, t2619);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t2621 = F.l7;
                    uint8_t t2622 = gm_f_fast_23em7sv(t2621);
                    if (t2622) {
                        gm_b16_8 t2623 = F.l281;
                        gm_b16_8 t2624 = GM_LD(gm_b16_8, ((uint8_t *)&t2623));
                        uint32_t t2625 = gm_f_lir_list_positions_gndlngu(t2624);
                        F.l282 = t2625;
                        F.l284 = ((uint32_t)0ULL);
                        uint32_t t2626 = F.l282;
                        F.l283 = t2626;
                        {
                            for (;;) {
                                uint32_t t2627 = F.l284;
                                uint32_t t2628 = F.l283;
                                uint8_t t2629 = (t2627 < t2628);
                                if (!t2629) {
                                    goto gm_lb197;
                                }
                                {
                                    {
                                        {
                                            uint32_t t2630 = F.l284;
                                            F.l285 = t2630;
                                            void * t2631 = F.l0;
                                            void * t2632 = F.l0;
                                            uint32_t t2633 = GM_LD(uint32_t, (((uint8_t *)t2632) + 296));
                                            uint32_t t2634 = F.l285;
                                            uint32_t r2635; bool o2636 = __builtin_add_overflow(t2633, t2634, &r2635);
                                            if (o2636) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 797, 42);
                                            uint32_t t2637 = r2635;
                                            gm_b0_1 t2638 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2631, t2637);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb200;
                                        }
gm_lb201:;
                                        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 797, 17);
                                    }
gm_lb200:;
                                }
gm_lb199:;
                                uint32_t t2639 = F.l284;
                                uint32_t t2640 = (uint32_t)((uint32_t)t2639 + (uint32_t)((uint32_t)1ULL));
                                F.l284 = t2640;
                            }
                        }
gm_lb197:;
                        void * t2641 = F.l0;
                        void * t2642 = F.l0;
                        uint32_t t2643 = GM_LD(uint32_t, (((uint8_t *)t2642) + 296));
                        uint32_t t2644 = F.l282;
                        uint32_t r2645; bool o2646 = __builtin_add_overflow(t2643, t2644, &r2645);
                        if (o2646) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 798, 17);
                        uint32_t t2647 = r2645;
                        GM_ST(uint32_t, (((uint8_t *)t2641) + 296), t2647);
                    } else {
                        void * t2648 = F.l0;
                        gm_b16_8 t2649 = F.l281;
                        gm_b16_8 t2650 = GM_LD(gm_b16_8, ((uint8_t *)&t2649));
                        gm_b0_1 t2651 = gm_f_lc_list_23jf0oo((void *)NULL, cx, NULL, t2648, t2650);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    void * t2652 = F.l0;
                    uint32_t t2653 = GM_LD(uint32_t, (((uint8_t *)t2652) + 296));
                    F.l286 = t2653;
                    void * t2654 = F.l0;
                    void * t2655 = F.l0;
                    uint32_t t2656 = GM_LD(uint32_t, (((uint8_t *)t2655) + 296));
                    uint32_t r2657; bool o2658 = __builtin_add_overflow(t2656, ((uint32_t)1ULL), &r2657);
                    if (o2658) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 803, 13);
                    uint32_t t2659 = r2657;
                    GM_ST(uint32_t, (((uint8_t *)t2654) + 296), t2659);
                    void * t2660 = F.l0;
                    uint32_t t2661 = F.l286;
                    gm_b0_1 t2662 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2660, t2661);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = ((uint64_t)1ULL);
                    goto gm_fret;
                }
gm_lb196:;
                {
                    uint8_t t2663 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2664 = (uint8_t)(t2663 == ((uint8_t)37ULL));
                    if (!t2664) {
                        goto gm_lb202;
                    }
                    uint32_t t2665 = GM_LD(uint32_t, (((uint8_t *)gm_h227) + 16));
                    F.l287 = t2665;
                    uint32_t t2666 = GM_LD(uint32_t, ((((uint8_t *)gm_h227) + 16) + 4));
                    F.l288 = t2666;
                    gm_b16_8 t2667 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 8));
                    F.l289 = t2667;
                    memmove(((uint8_t *)&F.l290), ((((uint8_t *)gm_h227) + 16) + 32), 64);
                    gm_b16_8 t2668 = GM_LD(gm_b16_8, ((((uint8_t *)gm_h227) + 16) + 96));
                    F.l291 = t2668;
                    {
                        {
                            uint8_t t2669 = (uint8_t)((((uint8_t *)&F.l290))[48] != 0);
                            if (!t2669) {
                                goto gm_lb204;
                            }
                            {
                                memmove(((uint8_t *)&F.l292), ((uint8_t *)&F.l290), 48);
                            }
                            {
                                void * t2670 = F.l0;
                                gm_t9rfq1ocel0om t2671 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t2670, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l292)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tljrakdfgqaqk t2672;
                                GM_ST(uint8_t, (uint8_t *)&t2672 + 13, 0);
                                GM_ST(uint16_t, (uint8_t *)&t2672 + 14, 0);
                                GM_ST(gm_t9rfq1ocel0om, ((uint8_t *)&t2672), t2671);
                                ((uint8_t *)&t2672)[12] = 1;
                                F.l293 = t2672;
                            }
                            goto gm_lb203;
                        }
gm_lb204:;
                        {
                            uint8_t t2673 = (uint8_t)((((uint8_t *)&F.l290))[48] != 0);
                            if (t2673) {
                                goto gm_lb205;
                            }
                            gm_tljrakdfgqaqk t2674;
                            memset(&t2674, 0, sizeof t2674);
                            F.l293 = t2674;
                            goto gm_lb203;
                        }
gm_lb205:;
                        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 808, 27);
                    }
gm_lb203:;
                    void * t2675 = F.l0;
                    uint32_t t2676 = F.l4;
                    gm_b0_1 t2677 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2675, t2676);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t2678 = F.l0;
                    uint32_t t2679 = F.l287;
                    uint32_t t2680 = F.l288;
                    gm_b16_8 t2681 = F.l289;
                    gm_b16_8 t2682 = GM_LD(gm_b16_8, ((uint8_t *)&t2681));
                    gm_tljrakdfgqaqk t2683 = F.l293;
                    gm_b16_8 t2684 = F.l291;
                    gm_b16_8 t2685 = GM_LD(gm_b16_8, ((uint8_t *)&t2684));
                    gm_tl874t2atnlh3 t2686 = F.l6;
                    gm_b0_1 t2687 = gm_f_lc_with_5qekbej((void *)NULL, cx, NULL, t2678, t2679, t2680, t2682, t2683, t2685, t2686);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t2688 = F.l0;
                    uint32_t t2689 = GM_LD(uint32_t, (((uint8_t *)t2688) + 296));
                    F.l294 = t2689;
                    void * t2690 = F.l0;
                    void * t2691 = F.l0;
                    uint32_t t2692 = GM_LD(uint32_t, (((uint8_t *)t2691) + 296));
                    uint32_t r2693; bool o2694 = __builtin_add_overflow(t2692, ((uint32_t)1ULL), &r2693);
                    if (o2694) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 812, 13);
                    uint32_t t2695 = r2693;
                    GM_ST(uint32_t, (((uint8_t *)t2690) + 296), t2695);
                    void * t2696 = F.l0;
                    uint32_t t2697 = F.l294;
                    gm_b0_1 t2698 = gm_f_lc_die_6l2pbch((void *)NULL, cx, NULL, t2696, t2697);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = ((uint64_t)1ULL);
                    goto gm_fret;
                }
gm_lb202:;
                {
                    uint8_t t2699 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2700 = (uint8_t)(t2699 == ((uint8_t)38ULL));
                    if (!t2700) {
                        goto gm_lb206;
                    }
                    memmove(((uint8_t *)&F.l295), (((uint8_t *)gm_h227) + 16), 80);
                    F.l296 = ((uint32_t)0ULL);
                    void * t2701 = F.l0;
                    gm_b16_8 t2702 = GM_LD(gm_b16_8, (((uint8_t *)t2701) + 320));
                    F.l297 = t2702;
                    F.l298 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t2703 = F.l298;
                            uint64_t t2704 = GM_LD(uint64_t, (((uint8_t *)&F.l297) + 8));
                            uint8_t t2705 = (t2703 < t2704);
                            if (!t2705) {
                                goto gm_lb207;
                            }
                            {
                                void * t2706 = GM_LD(void *, ((uint8_t *)&F.l297));
                                uint64_t t2707 = GM_LD(uint64_t, (((uint8_t *)&F.l297) + 8));
                                uint64_t t2708 = F.l298;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l299), (((uint8_t *)t2706) + (uintptr_t)t2708 * 20), 20);
                                        uint32_t t2709 = GM_LD(uint32_t, (((uint8_t *)&F.l299) + 16));
                                        uint8_t t2710 = (!(t2709 == ((uint32_t)4294967295ULL)));
                                        if (t2710) {
                                            uint32_t t2711 = GM_LD(uint32_t, (((uint8_t *)&F.l299) + 16));
                                            F.l296 = t2711;
                                        }
                                        goto gm_lb210;
                                    }
gm_lb211:;
                                    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 818, 13);
                                }
gm_lb210:;
                            }
gm_lb209:;
                            uint64_t t2712 = F.l298;
                            uint64_t t2713 = (uint64_t)((uint64_t)t2712 + (uint64_t)((uint64_t)1ULL));
                            F.l298 = t2713;
                        }
                    }
gm_lb207:;
                    {
                        {
                            uint8_t t2714 = GM_LD(uint8_t, (((uint8_t *)&F.l295) + 0));
                            uint8_t t2715 = (uint8_t)(t2714 == ((uint8_t)0ULL));
                            if (!t2715) {
                                goto gm_lb213;
                            }
                            uint32_t t2716 = GM_LD(uint32_t, (((uint8_t *)&F.l295) + 16));
                            F.l300 = t2716;
                            void * t2717 = F.l0;
                            uint32_t t2718 = F.l300;
                            uint32_t t2719 = F.l296;
                            gm_tl874t2atnlh3 t2720;
                            GM_ST(uint32_t, ((uint8_t *)&t2720 + 0), t2718);
                            GM_ST(uint32_t, ((uint8_t *)&t2720 + 4), ((uint32_t)4294967295ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t2720 + 8), t2719);
                            gm_ti9ju7p1cvp3v t2721;
                            memset(&t2721, 0, sizeof t2721);
                            GM_ST(uint8_t, ((uint8_t *)&t2721 + 0), ((uint8_t)77ULL));
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t2721 + 8), t2720);
                            gm_b0_1 t2722 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2717, &t2721);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb212;
                        }
gm_lb213:;
                        {
                            uint8_t t2723 = GM_LD(uint8_t, (((uint8_t *)&F.l295) + 0));
                            uint8_t t2724 = (uint8_t)(t2723 == ((uint8_t)1ULL));
                            if (!t2724) {
                                goto gm_lb214;
                            }
                            uint32_t t2725 = GM_LD(uint32_t, (((uint8_t *)&F.l295) + 16));
                            F.l301 = t2725;
                            {
                                memmove(((uint8_t *)&F.l302), ((((uint8_t *)&F.l295) + 16) + 16), 48);
                            }
                            {
                                void * t2726 = F.l0;
                                uint32_t t2727 = F.l301;
                                void * t2728 = F.l0;
                                gm_t9rfq1ocel0om t2729 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t2728, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l302)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint32_t t2730 = gm_f_arg_at_q821du9(t2729);
                                uint32_t t2731 = F.l296;
                                gm_tl874t2atnlh3 t2732;
                                GM_ST(uint32_t, ((uint8_t *)&t2732 + 0), t2727);
                                GM_ST(uint32_t, ((uint8_t *)&t2732 + 4), t2730);
                                GM_ST(uint32_t, ((uint8_t *)&t2732 + 8), t2731);
                                gm_ti9ju7p1cvp3v t2733;
                                memset(&t2733, 0, sizeof t2733);
                                GM_ST(uint8_t, ((uint8_t *)&t2733 + 0), ((uint8_t)77ULL));
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t2733 + 8), t2732);
                                gm_b0_1 t2734 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2726, &t2733);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb212;
                        }
gm_lb214:;
                        {
                            uint8_t t2735 = GM_LD(uint8_t, (((uint8_t *)&F.l295) + 0));
                            uint8_t t2736 = (uint8_t)(t2735 == ((uint8_t)2ULL));
                            if (!t2736) {
                                goto gm_lb215;
                            }
                            gm_b16_8 t2737 = GM_LD(gm_b16_8, (((uint8_t *)&F.l295) + 16));
                            F.l303 = t2737;
                            {
                                memmove(((uint8_t *)&F.l304), ((((uint8_t *)&F.l295) + 16) + 16), 48);
                            }
                            {
                                void * t2738 = F.l0;
                                gm_t9rfq1ocel0om t2739 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t2738, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l304)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l305 = t2739;
                            }
                            {
                                {
                                    uint8_t t2740 = GM_LD(uint8_t, (((uint8_t *)&F.l305) + 0));
                                    uint8_t t2741 = (uint8_t)(t2740 == ((uint8_t)1ULL));
                                    if (!t2741) {
                                        goto gm_lb217;
                                    }
                                    uint32_t t2742 = GM_LD(uint32_t, ((((uint8_t *)&F.l305) + 4) + 4));
                                    F.l306 = t2742;
                                    uint32_t t2743 = F.l306;
                                    F.l307 = t2743;
                                    goto gm_lb216;
                                }
gm_lb217:;
                                F.l307 = ((uint32_t)0ULL);
                            }
gm_lb216:;
                            {
                                void * t2744 = F.l0;
                                gm_b16_8 t2745 = F.l303;
                                gm_b16_8 t2746 = GM_LD(gm_b16_8, ((uint8_t *)&t2745));
                                gm_t9rfq1ocel0om t2747 = F.l305;
                                uint32_t t2748 = gm_f_arg_at_q821du9(t2747);
                                uint32_t t2749 = F.l307;
                                uint32_t t2750 = F.l296;
                                gm_taohonfcrgrgb t2751;
                                GM_ST(uint32_t, (uint8_t *)&t2751 + 28, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t2751 + 0), t2746);
                                GM_ST(uint32_t, ((uint8_t *)&t2751 + 16), t2748);
                                GM_ST(uint32_t, ((uint8_t *)&t2751 + 20), t2749);
                                GM_ST(uint32_t, ((uint8_t *)&t2751 + 24), t2750);
                                gm_ti9ju7p1cvp3v t2752;
                                GM_ST(uint8_t, (uint8_t *)&t2752 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t2752 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t2752 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t2752 + 40, 0);
                                GM_ST(uint64_t, (uint8_t *)&t2752 + 48, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t2752 + 0), ((uint8_t)78ULL));
                                GM_ST(gm_taohonfcrgrgb, ((uint8_t *)&t2752 + 8), t2751);
                                gm_b0_1 t2753 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2744, &t2752);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb212;
                        }
gm_lb215:;
                        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 821, 13);
                    }
gm_lb212:;
                    goto gm_lb1;
                }
gm_lb206:;
            }
            {
                {
                    uint8_t t2754 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2755 = (uint8_t)(t2754 == ((uint8_t)39ULL));
                    if (!t2755) {
                        goto gm_lb218;
                    }
                    gm_t7pnmbsgd9mnq t2756 = GM_LD(gm_t7pnmbsgd9mnq, (((uint8_t *)gm_h227) + 16));
                    F.l308 = t2756;
                    {
                        memmove(((uint8_t *)&F.l309), ((((uint8_t *)gm_h227) + 16) + 16), 64);
                    }
                    gm_tljrakdfgqaqk t2757;
                    memset(&t2757, 0, sizeof t2757);
                    F.l310 = t2757;
                    void * t2758 = F.l7;
                    void * t2759 = GM_LD(void *, (((uint8_t *)t2758) + 8));
                    void * t2760 = (void *)(((uint8_t *)t2759) + 8);
                    gm_t88rcucg1b7uk t2761 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t2760);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.l311 = t2761;
                    {
                        {
                            uint8_t t2762 = (uint8_t)((((uint8_t *)&F.l309))[48] != 0);
                            if (!t2762) {
                                goto gm_lb220;
                            }
                            {
                                memmove(((uint8_t *)&F.l312), ((uint8_t *)&F.l309), 48);
                            }
                            {
                                void * t2763 = F.l0;
                                void * t2764 = GM_LD(void *, (((uint8_t *)t2763) + 16));
                                gm_t88rcucg1b7uk t2765 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t2764, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l312))));
                                F.l311 = t2765;
                            }
                            void * t2766 = F.l7;
                            gm_t88rcucg1b7uk t2767 = F.l311;
                            uint64_t t2768 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t2766, t2767);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            uint8_t t2769 = (t2768 > ((uint64_t)0ULL));
                            if (t2769) {
                                void * t2770 = F.l0;
                                gm_t9rfq1ocel0om t2771 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t2770, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l312)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tljrakdfgqaqk t2772;
                                GM_ST(uint8_t, (uint8_t *)&t2772 + 13, 0);
                                GM_ST(uint16_t, (uint8_t *)&t2772 + 14, 0);
                                GM_ST(gm_t9rfq1ocel0om, ((uint8_t *)&t2772), t2771);
                                ((uint8_t *)&t2772)[12] = 1;
                                F.l310 = t2772;
                            }
                            goto gm_lb219;
                        }
gm_lb220:;
                    }
gm_lb219:;
                    {
                        void * t2773 = F.l0;
                        gm_t7pnmbsgd9mnq t2774 = F.l308;
                        gm_tljrakdfgqaqk t2775 = F.l310;
                        gm_t88rcucg1b7uk t2776 = F.l311;
                        gm_tl874t2atnlh3 t2777 = F.l6;
                        gm_tmkrta74bdadr t2778;
                        GM_ST(gm_t7pnmbsgd9mnq, ((uint8_t *)&t2778 + 0), t2774);
                        GM_ST(gm_tljrakdfgqaqk, ((uint8_t *)&t2778 + 16), t2775);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t2778 + 32), t2776);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t2778 + 36), t2777);
                        void * t2779 = gm_f_new_rqsivcd((void *)NULL, cx, NULL, &t2778, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_keqkvqk13jo)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_ti9ju7p1cvp3v t2780;
                        memset(&t2780, 0, sizeof t2780);
                        GM_ST(uint8_t, ((uint8_t *)&t2780 + 0), ((uint8_t)42ULL));
                        GM_ST(void *, ((uint8_t *)&t2780 + 8), t2779);
                        gm_b0_1 t2781 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2773, &t2780);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb218:;
                {
                    uint8_t t2782 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2783 = (uint8_t)(t2782 == ((uint8_t)40ULL));
                    if (!t2783) {
                        goto gm_lb221;
                    }
                    {
                        memmove(((uint8_t *)&F.l313), (((uint8_t *)gm_h227) + 16), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l314), ((((uint8_t *)gm_h227) + 16) + 48), 48);
                    }
                    {
                        void * t2784 = F.l0;
                        void * t2785 = F.l0;
                        gm_t7b7esi3n9r90 t2786 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l313));
                        gm_t7b7esi3n9r90 t2787 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l314));
                        gm_t9ht437qjakp3 t2788;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t2788 + 0), t2786);
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t2788 + 48), t2787);
                        gm_thhc5dhmsi8pk t2789;
                        memset(&t2789, 0, sizeof t2789);
                        GM_ST(uint8_t, ((uint8_t *)&t2789 + 0), ((uint8_t)24ULL));
                        F.l315 = t2788;
                        void * t2790 = (void *)((uint8_t *)&F.l315);
                        uint64_t t2791 = ((uintptr_t)((uint64_t)2ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t2792;
                        GM_ST(void *, (uint8_t *)&t2792, (void *)(((uint8_t *)t2790 + (uintptr_t)((uint64_t)0ULL) * 48)));
                        GM_ST(uintptr_t, (uint8_t *)&t2792 + 8, (uintptr_t)(t2791));
                        gm_b16_8 t2793 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t2785, t2792);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t2794 = F.l0;
                        void * t2795 = GM_LD(void *, (((uint8_t *)t2794) + 16));
                        gm_tj2m9dbh1ekv6 t2796;
                        GM_ST(uint8_t, (uint8_t *)&t2796 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t2796 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t2796 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t2796 + 0), ((uint8_t)0ULL));
                        gm_t88rcucg1b7uk t2797 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t2795, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l313))));
                        gm_tl874t2atnlh3 t2798 = F.l6;
                        gm_b0_1 t2799 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t2784, &t2789, t2793, t2796, t2797, t2798, ((uint8_t)1));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb221:;
                {
                    uint8_t t2800 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2801 = (uint8_t)(t2800 == ((uint8_t)41ULL));
                    if (!t2801) {
                        goto gm_lb222;
                    }
                    {
                        memmove(((uint8_t *)&F.l316), (((uint8_t *)gm_h227) + 16), 48);
                    }
                    {
                        void * t2802 = F.l0;
                        void * t2803 = F.l0;
                        gm_t7b7esi3n9r90 t2804 = GM_LD(gm_t7b7esi3n9r90, ((uint8_t *)&F.l316));
                        gm_ts1so7r5q9o16 t2805;
                        GM_ST(gm_t7b7esi3n9r90, ((uint8_t *)&t2805 + 0), t2804);
                        gm_thhc5dhmsi8pk t2806;
                        memset(&t2806, 0, sizeof t2806);
                        GM_ST(uint8_t, ((uint8_t *)&t2806 + 0), ((uint8_t)25ULL));
                        F.l317 = t2805;
                        void * t2807 = (void *)((uint8_t *)&F.l317);
                        uint64_t t2808 = ((uintptr_t)((uint64_t)1ULL)) - (uintptr_t)((uint64_t)0ULL);
                        gm_b16_8 t2809;
                        GM_ST(void *, (uint8_t *)&t2809, (void *)(((uint8_t *)t2807 + (uintptr_t)((uint64_t)0ULL) * 48)));
                        GM_ST(uintptr_t, (uint8_t *)&t2809 + 8, (uintptr_t)(t2808));
                        gm_b16_8 t2810 = gm_f_lc_args_nt5nnkk((void *)NULL, cx, NULL, t2803, t2809);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t2811 = F.l0;
                        void * t2812 = GM_LD(void *, (((uint8_t *)t2811) + 16));
                        gm_tj2m9dbh1ekv6 t2813;
                        GM_ST(uint8_t, (uint8_t *)&t2813 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t2813 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t2813 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t2813 + 0), ((uint8_t)0ULL));
                        gm_t88rcucg1b7uk t2814 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t2812, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l316))));
                        gm_tl874t2atnlh3 t2815 = F.l6;
                        gm_b0_1 t2816 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t2802, &t2806, t2810, t2813, t2814, t2815, ((uint8_t)1));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb222:;
                {
                    uint8_t t2817 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2818 = (uint8_t)(t2817 == ((uint8_t)42ULL));
                    if (!t2818) {
                        goto gm_lb223;
                    }
                    void * t2819 = F.l0;
                    void * t2820 = F.l0;
                    void * t2821 = F.l7;
                    void * t2822 = GM_LD(void *, (((uint8_t *)t2821) + 8));
                    void * t2823 = (void *)(((uint8_t *)t2822) + 8);
                    gm_t88rcucg1b7uk t2824 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t2823);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t2825 = F.l6;
                    void * t2826 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t2820, t2824, t2825);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_ti9ju7p1cvp3v t2827;
                    memset(&t2827, 0, sizeof t2827);
                    GM_ST(uint8_t, ((uint8_t *)&t2827 + 0), ((uint8_t)70ULL));
                    GM_ST(void *, ((uint8_t *)&t2827 + 8), t2826);
                    gm_b0_1 t2828 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t2819, &t2827);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb223:;
                {
                    uint8_t t2829 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2830 = (uint8_t)(t2829 == ((uint8_t)43ULL));
                    if (!t2830) {
                        goto gm_lb224;
                    }
                    goto gm_lb1;
                }
gm_lb224:;
                {
                    uint8_t t2831 = GM_LD(uint8_t, (((uint8_t *)gm_h227) + 0));
                    uint8_t t2832 = (uint8_t)(t2831 == ((uint8_t)44ULL));
                    if (!t2832) {
                        goto gm_lb225;
                    }
                    void * t2833 = F.l0;
                    gm_b16_8 t2834;
                    GM_ST(void *, (uint8_t *)&t2834, (void *)(gm_spic5gjomd7lu));
                    GM_ST(uintptr_t, (uint8_t *)&t2834 + 8, (uintptr_t)(61));
                    gm_thhc5dhmsi8pk t2835;
                    memset(&t2835, 0, sizeof t2835);
                    GM_ST(uint8_t, ((uint8_t *)&t2835 + 0), ((uint8_t)18ULL));
                    GM_ST(gm_b16_8, ((uint8_t *)&t2835 + 8), t2834);
                    gm_b16_8 t2836 = gm_f_empty_slice_fa4sjvq_2();
                    void * t2837 = F.l7;
                    void * t2838 = GM_LD(void *, (((uint8_t *)t2837) + 8));
                    void * t2839 = (void *)(((uint8_t *)t2838) + 8);
                    gm_tj2m9dbh1ekv6 t2840;
                    GM_ST(uint8_t, (uint8_t *)&t2840 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t2840 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t2840 + 4, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t2840 + 0), ((uint8_t)0ULL));
                    gm_t88rcucg1b7uk t2841 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t2839);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tl874t2atnlh3 t2842 = F.l6;
                    gm_b0_1 t2843 = gm_f_lc_gen_jm9tnpn((void *)NULL, cx, NULL, t2833, &t2835, t2836, t2840, t2841, t2842, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb225:;
                gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 293, 5);
            }
        }
gm_lb1:;
    }
    {
        void * t2844 = F.l0;
        uint32_t t2845 = F.l4;
        uint64_t t2846 = F.l8;
        uint64_t t2847 = gm_f_lc_end_9c1i3j2((void *)NULL, cx, NULL, t2844, t2845, t2846);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t2847;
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
extern __attribute__((aligned(4))) uint32_t gm_f_lc_jump_uiil7sq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_lc_list_23jf0oo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_lc_local_reg_73rusr0(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lc_local_reg_73rusr0 F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* l */
    uint64_t gm_l2; /* i */
    uint64_t gm_l3; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 269u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint32_t t2 = gm_l1;
    uint64_t t3 = (uint64_t)t2;
    gm_l2 = t3;
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)t4));
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + 18));
    uint8_t t7 = (uint8_t)!t6;
    if (t7) {
        gm_l4 = ((uint8_t)1);
    } else {
        void * t8 = gm_l0;
        void * t9 = GM_LD(void *, (((uint8_t *)t8) + 8));
        void * t10 = GM_LD(void *, (((uint8_t *)t9) + 112));
        uint64_t t11 = GM_LD(uint64_t, ((((uint8_t *)t9) + 112) + 8));
        uint64_t t12 = gm_l2;
        if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srct8vis9r8b4d9, 187, 31);
        uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t10) + (uintptr_t)t12 * 1));
        gm_l4 = t13;
    }
    uint8_t t14 = gm_l4;
    if (t14) {
        gm_t9805qtonbsag t15;
        memset(&t15, 0, sizeof t15);
        F.ret = t15;
        goto gm_fret;
    }
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 8));
    void * t18 = GM_LD(void *, (((uint8_t *)t17) + 80));
    uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)t17) + 80) + 8));
    uint64_t t20 = gm_l2;
    if ((uintptr_t)t20 >= (uintptr_t)(t19)) gm_trap_index((uintptr_t)t20, t19, gm_srct8vis9r8b4d9, 188, 10);
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)t18) + (uintptr_t)t20 * 8));
    gm_l3 = t21;
    uint64_t t22 = gm_l3;
    uint8_t t23 = ((t22 == ((uint64_t)0ULL)));
    if (t23) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint64_t t24 = gm_l3;
        uint8_t t25 = (t24 > ((uint64_t)8ULL));
        gm_l5 = t25;
    }
    uint8_t t26 = gm_l5;
    if (t26) {
        gm_t9805qtonbsag t27;
        memset(&t27, 0, sizeof t27);
        F.ret = t27;
        goto gm_fret;
    }
    void * t28 = gm_l0;
    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 8));
    void * t30 = GM_LD(void *, (((uint8_t *)t29) + 64));
    uint64_t t31 = GM_LD(uint64_t, ((((uint8_t *)t29) + 64) + 8));
    uint64_t t32 = gm_l2;
    if ((uintptr_t)t32 >= (uintptr_t)(t31)) gm_trap_index((uintptr_t)t32, t31, gm_srct8vis9r8b4d9, 190, 6);
    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t30) + (uintptr_t)t32 * 8));
    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srct8vis9r8b4d9, 190, 6);
    uint64_t t34 = (uint64_t)(t33 / ((uint64_t)8ULL));
    if (!((uint64_t)(t34) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 190, 5);
    uint32_t t35 = (uint32_t)t34;
    gm_t9805qtonbsag t36;
    GM_ST(uint8_t, (uint8_t *)&t36 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t36 + 6, 0);
    GM_ST(uint32_t, ((uint8_t *)&t36), t35);
    ((uint8_t *)&t36)[4] = 1;
    F.ret = t36;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_lc_node_mb0pcd1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_lc_node_mb0pcd1 F;
    void * gm_l0; /* c */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 236u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t88rcucg1b7uk t2 = gm_l1;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_t88rcucg1b7uk t5 = gm_l1;
    gm_tonfvq9tuagj7 t6;
    memset(&t6, 0, sizeof t6);
    GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)0ULL));
    uint64_t t7 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t8 = gm_l2;
    gm_t899u3lua3tvr t9;
    GM_ST(uint32_t, (uint8_t *)&t9 + 60, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 84, 0);
    GM_ST(gm_tonfvq9tuagj7, ((uint8_t *)&t9 + 0), t6);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t9 + 56), t2);
    GM_ST(uint64_t, ((uint8_t *)&t9 + 64), t7);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t9 + 72), t8);
    void * t10 = gm_f_new_her8si0((void *)NULL, cx, NULL, &t9, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kh0l7tmcc0l)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void * gm_f_lc_op_node_pdmklio(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_lc_op_node_pdmklio F;
    void * gm_l0; /* c */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_tl874t2atnlh3 gm_l3; /* span */
    GM_STACK_CHECK(&F, 236u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t88rcucg1b7uk t2 = gm_l2;
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)t3));
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_tonfvq9tuagj7 t6 = GM_LD(gm_tonfvq9tuagj7, ((uint8_t *)&F.l1));
    uint64_t t7 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t4, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t8 = gm_l3;
    gm_t899u3lua3tvr t9;
    GM_ST(uint32_t, (uint8_t *)&t9 + 60, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 84, 0);
    GM_ST(gm_tonfvq9tuagj7, ((uint8_t *)&t9 + 0), t6);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t9 + 56), t2);
    GM_ST(uint64_t, ((uint8_t *)&t9 + 64), t7);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t9 + 72), t8);
    void * t10 = gm_f_new_her8si0((void *)NULL, cx, NULL, &t9, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kabmfeaip4o)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void gm_f_lc_patch_j7grjv5(void * a0, uint32_t a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lc_patch_j7grjv5 F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* at */
    uint32_t gm_l2; /* to */
    void * gm_l3; /* i */
    uint32_t gm_l4; /* r */
    uint32_t gm_l5; /* r */
    gm_tnkql1rjn1vbj gm_l6; /* x */
    gm_tufm7evi61pnh gm_l7; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 618u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint32_t t9 = gm_l2;
    void * t10 = gm_l0;
    uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)t10) + 300));
    uint8_t t12 = (t9 > t11);
    if (t12) {
        void * t13 = gm_l0;
        uint32_t t14 = gm_l2;
        GM_ST(uint32_t, (((uint8_t *)t13) + 300), t14);
    }
    void * t15 = gm_l0;
    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 24));
    uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t15) + 24) + 8));
    uint32_t t18 = gm_l1;
    if ((uintptr_t)t18 >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)t18, t17, gm_srct8vis9r8b4d9, 21, 11);
    void * t19 = (void *)(((uint8_t *)t16) + (uintptr_t)t18 * 56);
    gm_l3 = t19;
    void * t20 = gm_l3;
    {
        {
            uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t20) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)34ULL));
            if (!t22) {
                goto gm_lb2;
            }
            void * t23 = gm_l3;
            uint32_t t24 = gm_l2;
            gm_ti9ju7p1cvp3v t25;
            memset(&t25, 0, sizeof t25);
            GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)34ULL));
            GM_ST(uint32_t, ((uint8_t *)&t25 + 8), t24);
            GM_ST(gm_ti9ju7p1cvp3v, ((uint8_t *)t23), t25);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)t20) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)35ULL));
            if (!t27) {
                goto gm_lb3;
            }
            uint32_t t28 = GM_LD(uint32_t, (((uint8_t *)t20) + 8));
            gm_l4 = t28;
            void * t29 = gm_l3;
            uint32_t t30 = gm_l4;
            uint32_t t31 = gm_l2;
            gm_tcc1rq4n1avb2 t32;
            GM_ST(uint32_t, ((uint8_t *)&t32 + 0), t30);
            GM_ST(uint32_t, ((uint8_t *)&t32 + 4), t31);
            gm_ti9ju7p1cvp3v t33;
            memset(&t33, 0, sizeof t33);
            GM_ST(uint8_t, ((uint8_t *)&t33 + 0), ((uint8_t)35ULL));
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t33 + 8), t32);
            GM_ST(gm_ti9ju7p1cvp3v, ((uint8_t *)t29), t33);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)t20) + 0));
            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)36ULL));
            if (!t35) {
                goto gm_lb4;
            }
            uint32_t t36 = GM_LD(uint32_t, (((uint8_t *)t20) + 8));
            gm_l5 = t36;
            void * t37 = gm_l3;
            uint32_t t38 = gm_l5;
            uint32_t t39 = gm_l2;
            gm_tcc1rq4n1avb2 t40;
            GM_ST(uint32_t, ((uint8_t *)&t40 + 0), t38);
            GM_ST(uint32_t, ((uint8_t *)&t40 + 4), t39);
            gm_ti9ju7p1cvp3v t41;
            memset(&t41, 0, sizeof t41);
            GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)36ULL));
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t41 + 8), t40);
            GM_ST(gm_ti9ju7p1cvp3v, ((uint8_t *)t37), t41);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)t20) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)24ULL));
            if (!t43) {
                goto gm_lb5;
            }
            {
                memmove(((uint8_t *)&gm_l6), (((uint8_t *)t20) + 8), 24);
            }
            {
                void * t44 = gm_l3;
                gm_ts6oqppjh0ba3 t45 = GM_LD(gm_ts6oqppjh0ba3, ((uint8_t *)&gm_l6));
                gm_tmn7n0n9raou5 t46 = GM_LD(gm_tmn7n0n9raou5, (((uint8_t *)&gm_l6) + 4));
                uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 12));
                uint32_t t48 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 16));
                uint32_t t49 = gm_l2;
                gm_tnkql1rjn1vbj t50;
                GM_ST(uint16_t, (uint8_t *)&t50 + 2, 0);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t50 + 0), t45);
                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t50 + 4), t46);
                GM_ST(uint32_t, ((uint8_t *)&t50 + 12), t47);
                GM_ST(uint32_t, ((uint8_t *)&t50 + 16), t48);
                GM_ST(uint32_t, ((uint8_t *)&t50 + 20), t49);
                gm_ti9ju7p1cvp3v t51;
                GM_ST(uint8_t, (uint8_t *)&t51 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t51 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t51 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t51 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t51 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t51 + 0), ((uint8_t)24ULL));
                GM_ST(gm_tnkql1rjn1vbj, ((uint8_t *)&t51 + 8), t50);
                GM_ST(gm_ti9ju7p1cvp3v, ((uint8_t *)t44), t51);
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)t20) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)25ULL));
            if (!t53) {
                goto gm_lb6;
            }
            {
                memmove(((uint8_t *)&gm_l7), (((uint8_t *)t20) + 8), 24);
            }
            {
                void * t54 = gm_l3;
                gm_tmn7n0n9raou5 t55 = GM_LD(gm_tmn7n0n9raou5, ((uint8_t *)&gm_l7));
                uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 8));
                uint32_t t57 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 12));
                uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 16));
                uint32_t t59 = gm_l2;
                gm_tufm7evi61pnh t60;
                GM_ST(uint8_t, (uint8_t *)&t60 + 9, 0);
                GM_ST(uint16_t, (uint8_t *)&t60 + 10, 0);
                GM_ST(gm_tmn7n0n9raou5, ((uint8_t *)&t60 + 0), t55);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 8), t56);
                GM_ST(uint32_t, ((uint8_t *)&t60 + 12), t57);
                GM_ST(uint32_t, ((uint8_t *)&t60 + 16), t58);
                GM_ST(uint32_t, ((uint8_t *)&t60 + 20), t59);
                gm_ti9ju7p1cvp3v t61;
                GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t61 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t61 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t61 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t61 + 40, 0);
                GM_ST(uint64_t, (uint8_t *)&t61 + 48, 0);
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)25ULL));
                GM_ST(gm_tufm7evi61pnh, ((uint8_t *)&t61 + 8), t60);
                GM_ST(gm_ti9ju7p1cvp3v, ((uint8_t *)t54), t61);
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 22, 5);
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint32_t gm_f_lc_scratch_38h6rev(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lc_scratch_38h6rev F;
    void * gm_l0; /* c */
    uint64_t gm_l1; /* size */
    uint32_t gm_l2; /* at */
    GM_STACK_CHECK_SHALLOW(&F, 172u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    uint32_t t3 = GM_LD(uint32_t, (((uint8_t *)t2) + 304));
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, (((uint8_t *)t4) + 144));
    void * t6 = GM_LD(void *, (((uint8_t *)t5) + 408));
    uint64_t t7 = GM_LD(uint64_t, ((((uint8_t *)t5) + 408) + 8));
    void * t8 = gm_l0;
    uint32_t t9 = GM_LD(uint32_t, (((uint8_t *)t8) + 308));
    if ((uintptr_t)t9 >= (uintptr_t)(t7)) gm_trap_index((uintptr_t)t9, t7, gm_srct8vis9r8b4d9, 81, 21);
    uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)t6) + (uintptr_t)t9 * 4));
    uint32_t r11; bool o12 = __builtin_add_overflow(t3, t10, &r11);
    if (o12) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 81, 11);
    uint32_t t13 = r11;
    void * t14 = gm_l0;
    uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t14) + 312));
    uint32_t r16; bool o17 = __builtin_add_overflow(t13, t15, &r16);
    if (o17) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 81, 11);
    uint32_t t18 = r16;
    gm_l2 = t18;
    void * t19 = gm_l0;
    void * t20 = gm_l0;
    uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t20) + 312));
    uint64_t t22 = gm_l1;
    uint64_t r23; bool o24 = __builtin_add_overflow(t22, ((uint64_t)7ULL), &r23);
    if (o24) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 82, 25);
    uint64_t t25 = r23;
    if (((uint64_t)8ULL) == 0) gm_trap("division by zero", gm_srct8vis9r8b4d9, 82, 24);
    uint64_t t26 = (uint64_t)(t25 / ((uint64_t)8ULL));
    uint64_t r27; bool o28 = __builtin_mul_overflow(t26, ((uint64_t)8ULL), &r27);
    if (o28) gm_trap("integer overflow in `*`", gm_srct8vis9r8b4d9, 82, 24);
    uint64_t t29 = r27;
    if (!((uint64_t)(t29) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 82, 23);
    uint32_t t30 = (uint32_t)t29;
    uint32_t r31; bool o32 = __builtin_add_overflow(t21, t30, &r31);
    if (o32) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 82, 5);
    uint32_t t33 = r31;
    GM_ST(uint32_t, (((uint8_t *)t19) + 312), t33);
    uint32_t t34 = gm_l2;
    F.ret = t34;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint32_t gm_f_lc_slot_3qjtefo(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void * gm_f_lc_sub_s33dsse(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_lc_sub_s33dsse F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* body */
    uint32_t gm_l5; /* saved_joined */
    gm_b16_8 gm_l6; /* <tmp> */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    gm_b16_8 gm_l9; /* <tmp> */
    void * gm_l10; /* <tmp> */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_b16_8 gm_l14; /* <tmp> */
    gm_b16_8 gm_l15; /* <tmp> */
    void * gm_l16; /* code */
    GM_STACK_CHECK(&F, 1060u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        void * t2 = gm_l0;
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t2) + 24), 40);
    }
    {
        void * t3 = gm_l0;
        memmove(((uint8_t *)&F.l3), (((uint8_t *)t3) + 256), 40);
    }
    {
        void * t4 = gm_l0;
        memmove(((uint8_t *)&F.l4), (((uint8_t *)t4) + 360), 40);
    }
    void * t5 = gm_l0;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t5) + 300));
    gm_l5 = t6;
    {
        void * t7 = gm_l0;
        gm_trqfvmjtt4sij t8;
        gm_f_list_m6i5ef0((void *)&t8, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t7) + 24), t8);
    }
    {
        void * t9 = gm_l0;
        gm_trqfvmjtt4sij t10;
        gm_f_list_b3cfnn8((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t9) + 256), t10);
    }
    {
        void * t11 = gm_l0;
        gm_trqfvmjtt4sij t12;
        gm_f_list_bf8dj7f((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t11) + 360), t12);
    }
    void * t13 = gm_l0;
    GM_ST(uint32_t, (((uint8_t *)t13) + 300), ((uint32_t)0ULL));
    {
        void * t14 = gm_l0;
        void * t15 = (void *)(((uint8_t *)t14) + 320);
        gm_b0_1 t16 = gm_f_push_65fk5re((void *)NULL, cx, NULL, t15, &(*(gm_tnv4vgg19jsld *)((uint8_t *)gm_kgpjjm31s7h)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t17 = gm_l0;
    gm_b16_8 t18 = gm_l1;
    gm_b0_1 t19 = gm_f_lc_list_23jf0oo((void *)NULL, cx, NULL, t17, t18);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t20 = gm_l0;
        void * t21 = (void *)(((uint8_t *)t20) + 24);
        gm_ti9ju7p1cvp3v t22;
        memset(&t22, 0, sizeof t22);
        GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)73ULL));
        gm_b0_1 t23 = gm_f_push_7g6eqp6((void *)NULL, cx, NULL, t21, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t24 = gm_l0;
        void * t25 = (void *)(((uint8_t *)t24) + 320);
        gm_t2eqm3cil0dll t26;
        gm_f_pop_0k64l3p((void *)&t26, t25);
    }
    void * t27 = gm_l0;
    gm_b16_8 t28 = GM_LD(gm_b16_8, (((uint8_t *)t27) + 24));
    gm_l6 = t28;
    gm_b16_8 t29 = gm_f_empty_slice_8nfeia6();
    gm_l7 = t29;
    void * t30 = gm_l0;
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 8));
    uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)t31) + 128));
    gm_l8 = t32;
    gm_b16_8 t33 = gm_f_empty_slice_d914i5u();
    gm_l9 = t33;
    void * t34 = gm_l0;
    void * t35 = GM_LD(void *, (((uint8_t *)t34) + 8));
    gm_l10 = t35;
    gm_b16_8 t36 = gm_f_empty_slice_dg6bggq();
    gm_l11 = t36;
    gm_l12 = ((uint64_t)0ULL);
    gm_l13 = ((uint64_t)0ULL);
    void * t37 = gm_l0;
    gm_b16_8 t38 = GM_LD(gm_b16_8, (((uint8_t *)t37) + 360));
    gm_l14 = t38;
    gm_b16_8 t39 = gm_f_empty_slice_84b0b46();
    gm_l15 = t39;
    {
        gm_b16_8 t40 = gm_l6;
        gm_b16_8 t41 = gm_l7;
        uint64_t t42 = gm_l8;
        gm_b16_8 t43 = gm_l9;
        void * t44 = gm_l10;
        gm_b16_8 t45 = gm_l11;
        uint64_t t46 = gm_l12;
        uint64_t t47 = gm_l13;
        gm_b16_8 t48 = gm_l15;
        gm_b16_8 t49 = gm_l14;
        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)gm_ch3g3buh6cp));
        gm_t6dju0a5d2j73 t51;
        GM_ST(uint8_t, (uint8_t *)&t51 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t51 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t51 + 36, 0);
        GM_ST(uint32_t, (uint8_t *)&t51 + 92, 0);
        GM_ST(uint8_t, (uint8_t *)&t51 + 161, 0);
        GM_ST(uint16_t, (uint8_t *)&t51 + 162, 0);
        GM_ST(uint32_t, (uint8_t *)&t51 + 164, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 0), t40);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 16), t41);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 32), ((uint8_t)0));
        GM_ST(uint64_t, ((uint8_t *)&t51 + 40), t42);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 48), t43);
        GM_ST(void *, ((uint8_t *)&t51 + 64), t44);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 72), t45);
        GM_ST(uint32_t, ((uint8_t *)&t51 + 88), ((uint32_t)4294967295ULL));
        GM_ST(uint64_t, ((uint8_t *)&t51 + 96), t46);
        GM_ST(uint64_t, ((uint8_t *)&t51 + 104), t47);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 112), t48);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 128), t49);
        GM_ST(gm_b16_8, ((uint8_t *)&t51 + 144), t50);
        GM_ST(uint8_t, ((uint8_t *)&t51 + 160), ((uint8_t)1));
        void * t52 = gm_f_new_uiusob6((void *)NULL, cx, NULL, &t51, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_km5ch4e1ot0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l16 = t52;
    }
    void * t53 = gm_l0;
    void * t54 = (void *)(((uint8_t *)t53) + 400);
    void * t55 = gm_l16;
    gm_b0_1 t56 = gm_f_push_7jse7dj((void *)NULL, cx, NULL, t54, t55);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        void * t57 = gm_l0;
        memmove((((uint8_t *)t57) + 24), ((uint8_t *)&F.l2), 40);
    }
    {
        void * t58 = gm_l0;
        memmove((((uint8_t *)t58) + 256), ((uint8_t *)&F.l3), 40);
    }
    {
        void * t59 = gm_l0;
        memmove((((uint8_t *)t59) + 360), ((uint8_t *)&F.l4), 40);
    }
    void * t60 = gm_l0;
    uint32_t t61 = gm_l5;
    GM_ST(uint32_t, (((uint8_t *)t60) + 300), t61);
    void * t62 = gm_l16;
    F.ret = t62;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_lc_type_nodes_ulgejq1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_lc_type_nodes_ulgejq1 F;
    void * gm_l0; /* c */
    gm_b16_8 gm_l1; /* vs */
    gm_tl874t2atnlh3 gm_l2; /* span */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 277u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_trqfvmjtt4sij t7;
    gm_f_list_sjspm77((void *)&t7, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l3 = t7;
    gm_b16_8 t8 = gm_l1;
    gm_l4 = t8;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t9 = gm_l5;
            uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t11 = (t9 < t10);
            if (!t11) {
                goto gm_lb1;
            }
            {
                void * t12 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t14 = gm_l5;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t12) + (uintptr_t)t14 * 48), 48);
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l3);
                            void * t16 = gm_l0;
                            void * t17 = gm_l0;
                            void * t18 = GM_LD(void *, (((uint8_t *)t17) + 16));
                            gm_t88rcucg1b7uk t19 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t18, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l6))));
                            gm_tl874t2atnlh3 t20 = gm_l2;
                            void * t21 = gm_f_lc_node_mb0pcd1((void *)NULL, cx, NULL, t16, t19, t20);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b0_1 t22 = gm_f_push_uehemid((void *)NULL, cx, NULL, t15, t21);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 180, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t23 = gm_l5;
            uint64_t t24 = (uint64_t)((uint64_t)t23 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t24;
        }
    }
gm_lb1:;
    gm_b16_8 t25 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    F.ret = t25;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_lc_unstored_5cgvieo(void * a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_lc_unstored_5cgvieo F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* l */
    uint32_t gm_l2; /* from */
    uint32_t gm_l3; /* to */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint32_t gm_l6; /* p */
    GM_STACK_CHECK_SHALLOW(&F, 181u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 144));
    void * t11 = GM_LD(void *, (((uint8_t *)t10) + 200));
    uint64_t t12 = GM_LD(uint64_t, ((((uint8_t *)t10) + 200) + 8));
    uint32_t t13 = gm_l1;
    if ((uintptr_t)t13 >= (uintptr_t)(t12)) gm_trap_index((uintptr_t)t13, t12, gm_srct8vis9r8b4d9, 227, 14);
    gm_b16_8 t14 = GM_LD(gm_b16_8, (((uint8_t *)t11) + (uintptr_t)t13 * 40));
    gm_l4 = t14;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l5;
            uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t17 = (t15 < t16);
            if (!t17) {
                goto gm_lb1;
            }
            {
                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t20 = gm_l5;
                {
                    {
                        uint32_t t21 = GM_LD(uint32_t, (((uint8_t *)t18) + (uintptr_t)t20 * 4));
                        gm_l6 = t21;
                        {
                            {
                                uint32_t t22 = gm_l6;
                                uint32_t t23 = gm_l2;
                                uint8_t t24 = (t22 > t23);
                                if (!t24) {
                                    goto gm_lb7;
                                }
                                uint32_t t25 = gm_l6;
                                uint32_t t26 = gm_l3;
                                uint8_t t27 = (t25 <= t26);
                                if (!t27) {
                                    goto gm_lb7;
                                }
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 227, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t28 = gm_l5;
            uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t29;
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
inline __attribute__((aligned(4))) uint32_t gm_f_lc_val_v92e8mn(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_lc_val_v92e8mn F;
    void * gm_l0; /* c */
    uint32_t gm_l2; /* t */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    uint64_t gm_l4; /* bits */
    gm_t88rcucg1b7uk gm_l5; /* t */
    GM_STACK_CHECK(&F, 305u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    uint32_t gm_l6;
    uint32_t gm_l7;
    gm_t9805qtonbsag gm_l8;
    uint32_t gm_l9;
    gm_t9805qtonbsag gm_l10;
    uint32_t gm_l11;
    gm_t9805qtonbsag gm_l12;
    {
        {
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)0ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint32_t t10 = GM_LD(uint32_t, (((uint8_t *)&F.l1) + 16));
            gm_l2 = t10;
            void * t11 = gm_l0;
            void * t12 = GM_LD(void *, (((uint8_t *)t11) + 64));
            uint64_t t13 = GM_LD(uint64_t, ((((uint8_t *)t11) + 64) + 8));
            uint32_t t14 = gm_l2;
            if ((uintptr_t)t14 >= (uintptr_t)(t13)) gm_trap_index((uintptr_t)t14, t13, gm_srct8vis9r8b4d9, 69, 17);
            uint32_t t15 = GM_LD(uint32_t, (((uint8_t *)t12) + (uintptr_t)t14 * 4));
            gm_l6 = t15;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
            if (!t17) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t18 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l1) + 16));
            gm_l3 = t18;
            uint64_t t19 = GM_LD(uint64_t, ((((uint8_t *)&F.l1) + 16) + 8));
            gm_l4 = t19;
            void * t20 = gm_l0;
            void * t21 = (void *)(((uint8_t *)t20) + 200);
            void * t22 = gm_l0;
            void * t23 = GM_LD(void *, ((uint8_t *)t22));
            gm_t88rcucg1b7uk t24 = gm_l3;
            uint64_t t25 = gm_l4;
            uint64_t t26 = gm_f_word_bits_28rat0h((void *)NULL, cx, NULL, t23, t24, t25);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t27 = gm_f_get_bjkgton(t21, t26);
            gm_l8 = t27;
            uint8_t t28 = (uint8_t)((((uint8_t *)&gm_l8))[4] != 0);
            if (t28) {
                uint32_t t29 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                gm_l7 = t29;
            } else {
                gm_l7 = ((uint32_t)4294967295ULL);
            }
            uint32_t t30 = gm_l7;
            gm_l6 = t30;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t31 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)3ULL));
            if (!t32) {
                goto gm_lb4;
            }
            void * t33 = gm_l0;
            void * t34 = (void *)(((uint8_t *)t33) + 200);
            gm_t9805qtonbsag t35 = gm_f_get_bjkgton(t34, ((uint64_t)0ULL));
            gm_l10 = t35;
            uint8_t t36 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
            if (t36) {
                uint32_t t37 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                gm_l9 = t37;
            } else {
                gm_l9 = ((uint32_t)4294967295ULL);
            }
            uint32_t t38 = gm_l9;
            gm_l6 = t38;
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)4ULL));
            if (!t40) {
                goto gm_lb5;
            }
            gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l1) + 16));
            gm_l5 = t41;
            void * t42 = gm_l0;
            void * t43 = (void *)(((uint8_t *)t42) + 200);
            void * t44 = gm_l0;
            void * t45 = GM_LD(void *, ((uint8_t *)t44));
            gm_t88rcucg1b7uk t46 = gm_l5;
            uint64_t t47 = gm_f_uninit_word_mahth3v((void *)NULL, cx, NULL, t45, t46);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t9805qtonbsag t48 = gm_f_get_bjkgton(t43, t47);
            gm_l12 = t48;
            uint8_t t49 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
            if (t49) {
                uint32_t t50 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                gm_l11 = t50;
            } else {
                gm_l11 = ((uint32_t)4294967295ULL);
            }
            uint32_t t51 = gm_l11;
            gm_l6 = t51;
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)2ULL));
            if (!t53) {
                goto gm_lb6;
            }
            gm_l6 = ((uint32_t)4294967295ULL);
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 68, 58);
    }
gm_lb1:;
    uint32_t t54 = gm_l6;
    F.ret = t54;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9rfq1ocel0om gm_f_lc_word_bytes_9co1bu3(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2) {
    struct gm_fr_lc_word_bytes_9co1bu3 F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* r */
    uint64_t gm_l2; /* n */
    uint32_t gm_l3; /* at */
    GM_STACK_CHECK(&F, 249u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, ((uint8_t *)t2));
    uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)t3) + 18));
    if (t4) {
        uint32_t t5 = gm_l1;
        uint32_t r6; bool o7 = __builtin_mul_overflow(t5, ((uint32_t)8ULL), &r6);
        if (o7) gm_trap("integer overflow in `*`", gm_srct8vis9r8b4d9, 120, 39);
        uint32_t t8 = r6;
        uint64_t t9 = gm_l2;
        if (!((uint64_t)(t9) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 120, 46);
        uint32_t t10 = (uint32_t)t9;
        gm_tcc1rq4n1avb2 t11;
        GM_ST(uint32_t, ((uint8_t *)&t11 + 0), t8);
        GM_ST(uint32_t, ((uint8_t *)&t11 + 4), t10);
        gm_t9rfq1ocel0om t12;
        GM_ST(uint8_t, (uint8_t *)&t12 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t12 + 2, 0);
        GM_ST(uint8_t, ((uint8_t *)&t12 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t12 + 4), t11);
        F.ret = t12;
        goto gm_fret;
    }
    void * t13 = gm_l0;
    uint32_t t14 = gm_f_lc_scratch_38h6rev(t13, ((uint64_t)8ULL));
    gm_l3 = t14;
    void * t15 = gm_l0;
    uint32_t t16 = gm_l3;
    uint64_t t17 = gm_l2;
    if (!((uint64_t)(t17) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 122, 26);
    uint32_t t18 = (uint32_t)t17;
    uint32_t t19 = gm_l1;
    gm_tl874t2atnlh3 t20;
    GM_ST(uint32_t, ((uint8_t *)&t20 + 0), t16);
    GM_ST(uint32_t, ((uint8_t *)&t20 + 4), t18);
    GM_ST(uint32_t, ((uint8_t *)&t20 + 8), t19);
    gm_ti9ju7p1cvp3v t21;
    memset(&t21, 0, sizeof t21);
    GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)62ULL));
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t21 + 8), t20);
    gm_b0_1 t22 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t15, &t21);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    uint32_t t23 = gm_l3;
    uint64_t t24 = gm_l2;
    if (!((uint64_t)(t24) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 123, 15);
    uint32_t t25 = (uint32_t)t24;
    gm_tcc1rq4n1avb2 t26;
    GM_ST(uint32_t, ((uint8_t *)&t26 + 0), t23);
    GM_ST(uint32_t, ((uint8_t *)&t26 + 4), t25);
    gm_t9rfq1ocel0om t27;
    GM_ST(uint8_t, (uint8_t *)&t27 + 1, 0);
    GM_ST(uint16_t, (uint8_t *)&t27 + 2, 0);
    GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)1ULL));
    GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t27 + 4), t26);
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
extern __attribute__((aligned(4))) uint8_t gm_f_lc_word_shnd764(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_lc_wrap_knn3rjb(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t9qkh0rsooc8d a2, const void * a3, void * a4, void * a5) {
    struct gm_fr_lc_wrap_knn3rjb F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* d */
    gm_t9qkh0rsooc8d gm_l2; /* kind */
    void * gm_l4; /* next */
    void * gm_l5; /* taken */
    void * gm_l6; /* m */
    gm_t88rcucg1b7uk gm_l7; /* t */
    gm_t88rcucg1b7uk gm_l8; /* vt */
    uint64_t gm_l9; /* vn */
    gm_t88rcucg1b7uk gm_l10; /* inner */
    uint32_t gm_l11; /* rv */
    gm_t9805qtonbsag gm_l12; /* r */
    uint64_t gm_l13; /* k */
    uint32_t gm_l14; /* rv */
    gm_t9805qtonbsag gm_l15; /* r */
    gm_t9805qtonbsag gm_l16; /* r */
    uint32_t gm_l17; /* at */
    uint32_t gm_l18; /* size */
    gm_b16_8 gm_l19; /* offs */
    uint64_t gm_l20; /* flag */
    uint64_t gm_l21; /* pay */
    uint8_t gm_l22; /* set */
    gm_t88rcucg1b7uk gm_l23; /* inner */
    gm_tljrakdfgqaqk gm_l24; /* a */
    uint32_t gm_l25; /* rv */
    uint32_t gm_l26; /* o */
    gm_t9rfq1ocel0om gm_l27; /* x */
    GM_STACK_CHECK(&F, 1799u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    memcpy(&F.l3, a3, sizeof F.l3);
    gm_l4 = a4;
    gm_l5 = a5;
    gm_tlehlk3mrhb8h gm_l28;
    gm_tf5srh4mp4b3i gm_l29;
    uint32_t gm_l30;
    gm_t9805qtonbsag gm_l31;
    uint32_t gm_l32;
    gm_t9805qtonbsag gm_l33;
    gm_tlehlk3mrhb8h gm_l34;
    uint32_t gm_l35;
    gm_t9805qtonbsag gm_l36;
    {
        void * t18 = gm_l0;
        void * t19 = GM_LD(void *, ((uint8_t *)t18));
        gm_l6 = t19;
        void * t20 = gm_l0;
        void * t21 = GM_LD(void *, (((uint8_t *)t20) + 16));
        void * t22 = GM_LD(void *, (((uint8_t *)t21) + 24));
        uint64_t t23 = GM_LD(uint64_t, ((((uint8_t *)t21) + 24) + 8));
        uint32_t t24 = gm_l1;
        if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srct8vis9r8b4d9, 865, 10);
        gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t22) + (uintptr_t)t24 * 4));
        gm_l7 = t25;
        void * t26 = gm_l0;
        void * t27 = GM_LD(void *, (((uint8_t *)t26) + 16));
        gm_t88rcucg1b7uk t28 = GM_CONV(gm_t88rcucg1b7uk, gm_f_value_type_p69quvj(t27, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3))));
        gm_l8 = t28;
        void * t29 = gm_l6;
        gm_t88rcucg1b7uk t30 = gm_l8;
        uint64_t t31 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t29, t30);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l9 = t31;
        gm_t9qkh0rsooc8d t32 = gm_l2;
        uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&t32) + 0));
        uint8_t t34 = (uint8_t)((t33 == ((uint8_t)0ULL)));
        gm_t9qkh0rsooc8d t35;
        GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)0ULL));
        if (t34) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t36 = gm_l6;
        gm_t88rcucg1b7uk t37 = gm_l7;
        uint64_t t38 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t36, t37);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t39 = (t38 <= ((uint64_t)8ULL));
        if (t39) {
            gm_t9qkh0rsooc8d t40 = gm_l2;
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&t40) + 0));
            uint8_t t42 = (uint8_t)((t41 == ((uint8_t)1ULL)));
            gm_t9qkh0rsooc8d t43;
            GM_ST(uint8_t, ((uint8_t *)&t43 + 0), ((uint8_t)1ULL));
            if (t42) {
                {
                    {
                        {
                            void * t44 = gm_l6;
                            gm_t88rcucg1b7uk t45 = gm_l7;
                            gm_f_kind_htv6093((void *)&gm_l28, t44, GM_CONV(gm_csguankko4lmhd, t45));
                        }
                        uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                        uint8_t t47 = (uint8_t)(t46 == ((uint8_t)13ULL));
                        if (!t47) {
                            goto gm_lb2;
                        }
                        gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l28) + 8));
                        gm_l10 = t48;
                        {
                            {
                                void * t49 = gm_l0;
                                uint8_t t50 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t49, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t51 = (uint8_t)!t50;
                                if (!t51) {
                                    goto gm_lb4;
                                }
                                uint64_t t52 = gm_l9;
                                uint8_t t53 = (t52 > ((uint64_t)0ULL));
                                if (!t53) {
                                    goto gm_lb4;
                                }
                                F.ret = ((uint8_t)0);
                                goto gm_fret;
                            }
gm_lb4:;
                        }
gm_lb3:;
                        void * t54 = gm_l6;
                        void * t55 = GM_LD(void *, (((uint8_t *)t54) + 8));
                        gm_t88rcucg1b7uk t56 = gm_l10;
                        uint8_t t57 = gm_f_is_nullable_pointer_nkie06s(t55, GM_CONV(gm_csguankko4lmhd, t56));
                        if (t57) {
                            void * t58 = gm_l0;
                            uint32_t t59 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t58, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l11 = t59;
                            void * t60 = gm_l0;
                            uint32_t t61 = gm_l1;
                            void * t62 = gm_l4;
                            gm_t9805qtonbsag t63 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t60, t61, t62);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l12 = t63;
                            uint8_t t64 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 4));
                            if (t64) {
                                void * t65 = gm_l5;
                                GM_ST(uint64_t, ((uint8_t *)t65), ((uint64_t)2ULL));
                            }
                            uint32_t t66 = gm_l11;
                            uint32_t t67 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                            uint8_t t68 = (!(t66 == t67));
                            if (t68) {
                                void * t69 = gm_l0;
                                uint32_t t70 = GM_LD(uint32_t, ((uint8_t *)&gm_l12));
                                uint32_t t71 = gm_l11;
                                gm_tcc1rq4n1avb2 t72;
                                GM_ST(uint32_t, ((uint8_t *)&t72 + 0), t70);
                                GM_ST(uint32_t, ((uint8_t *)&t72 + 4), t71);
                                gm_ti9ju7p1cvp3v t73;
                                memset(&t73, 0, sizeof t73);
                                GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)67ULL));
                                GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t73 + 8), t72);
                                gm_b0_1 t74 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t69, &t73);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        void * t75 = gm_l6;
                        gm_t88rcucg1b7uk t76 = gm_l7;
                        gm_tf5srh4mp4b3i t77 = gm_f_lir_wrap_word_flag_t4ajfts((void *)NULL, cx, NULL, t75, t76);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l29 = t77;
                        uint8_t t78 = (uint8_t)((((uint8_t *)&gm_l29))[8] != 0);
                        if (t78) {
                            uint64_t t79 = GM_LD(uint64_t, ((uint8_t *)&gm_l29));
                            gm_l13 = t79;
                        } else {
                            F.ret = ((uint8_t)0);
                            goto gm_fret;
                        }
                        uint64_t t80 = gm_l9;
                        uint8_t t81 = (t80 > ((uint64_t)0ULL));
                        if (t81) {
                            void * t82 = gm_l0;
                            uint32_t t83 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t82, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l14 = t83;
                        } else {
                            void * t84 = gm_l0;
                            void * t85 = (void *)(((uint8_t *)t84) + 200);
                            gm_t9805qtonbsag t86 = gm_f_get_bjkgton(t85, ((uint64_t)0ULL));
                            gm_l31 = t86;
                            uint8_t t87 = (uint8_t)((((uint8_t *)&gm_l31))[4] != 0);
                            if (t87) {
                                uint32_t t88 = GM_LD(uint32_t, ((uint8_t *)&gm_l31));
                                gm_l30 = t88;
                            } else {
                                gm_l30 = ((uint32_t)4294967295ULL);
                            }
                            uint32_t t89 = gm_l30;
                            gm_l14 = t89;
                        }
                        void * t90 = gm_l0;
                        uint32_t t91 = gm_l1;
                        void * t92 = gm_l4;
                        gm_t9805qtonbsag t93 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t90, t91, t92);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l15 = t93;
                        uint8_t t94 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 4));
                        if (t94) {
                            void * t95 = gm_l5;
                            GM_ST(uint64_t, ((uint8_t *)t95), ((uint64_t)2ULL));
                        }
                        {
                            void * t96 = gm_l0;
                            uint32_t t97 = GM_LD(uint32_t, ((uint8_t *)&gm_l15));
                            uint32_t t98 = gm_l14;
                            void * t99 = gm_l0;
                            void * t100 = (void *)(((uint8_t *)t99) + 200);
                            uint64_t t101 = gm_l13;
                            gm_t9805qtonbsag t102 = gm_f_get_bjkgton(t100, t101);
                            gm_l33 = t102;
                            uint8_t t103 = (uint8_t)((((uint8_t *)&gm_l33))[4] != 0);
                            if (t103) {
                                uint32_t t104 = GM_LD(uint32_t, ((uint8_t *)&gm_l33));
                                gm_l32 = t104;
                            } else {
                                gm_l32 = ((uint32_t)4294967295ULL);
                            }
                            uint32_t t105 = gm_l32;
                            gm_t51d05oujnurh t106;
                            GM_ST(uint8_t, (uint8_t *)&t106 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t106 + 2, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t106 + 0), ((uint8_t)1ULL));
                            GM_ST(uint32_t, ((uint8_t *)&t106 + 4), t97);
                            GM_ST(uint32_t, ((uint8_t *)&t106 + 8), t98);
                            GM_ST(uint32_t, ((uint8_t *)&t106 + 12), t105);
                            gm_ti9ju7p1cvp3v t107;
                            memset(&t107, 0, sizeof t107);
                            GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)8ULL));
                            GM_ST(gm_t51d05oujnurh, ((uint8_t *)&t107 + 8), t106);
                            gm_b0_1 t108 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t96, &t107);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        F.ret = ((uint8_t)1);
                        goto gm_fret;
                    }
gm_lb2:;
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
gm_lb1:;
            }
            {
                {
                    gm_t9qkh0rsooc8d t109 = gm_l2;
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&t109) + 0));
                    uint8_t t111 = (uint8_t)((t110 == ((uint8_t)2ULL)));
                    if (!t111) {
                        goto gm_lb6;
                    }
                    uint64_t t112 = gm_l9;
                    uint8_t t113 = ((t112 == ((uint64_t)0ULL)));
                    if (!t113) {
                        goto gm_lb6;
                    }
                    void * t114 = gm_l0;
                    uint32_t t115 = gm_l1;
                    void * t116 = gm_l4;
                    gm_t9qkh0rsooc8d t117;
                    GM_ST(uint8_t, ((uint8_t *)&t117 + 0), ((uint8_t)2ULL));
                    gm_t9805qtonbsag t118 = gm_f_lc_target_nuog83m((void *)NULL, cx, NULL, t114, t115, t116);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l16 = t118;
                    uint8_t t119 = GM_LD(uint8_t, (((uint8_t *)&gm_l16) + 4));
                    if (t119) {
                        void * t120 = gm_l5;
                        GM_ST(uint64_t, ((uint8_t *)t120), ((uint64_t)2ULL));
                    }
                    void * t121 = gm_l0;
                    uint32_t t122 = GM_LD(uint32_t, ((uint8_t *)&gm_l16));
                    gm_tb31k5l794t7p t123;
                    GM_ST(uint32_t, (uint8_t *)&t123 + 4, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t123 + 0), t122);
                    GM_ST(uint64_t, ((uint8_t *)&t123 + 8), ((uint64_t)0ULL));
                    gm_ti9ju7p1cvp3v t124;
                    memset(&t124, 0, sizeof t124);
                    GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_tb31k5l794t7p, ((uint8_t *)&t124 + 8), t123);
                    gm_b0_1 t125 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t121, &t124);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = ((uint8_t)1);
                    goto gm_fret;
                }
gm_lb6:;
            }
gm_lb5:;
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
    }
    {
        void * t126 = gm_l0;
        uint32_t t127 = gm_l1;
        uint32_t t128 = gm_f_lc_slot_3qjtefo(t126, t127);
        gm_l17 = t128;
        void * t129 = gm_l6;
        gm_t88rcucg1b7uk t130 = gm_l7;
        uint64_t t131 = gm_f_size_hr4b76n((void *)NULL, cx, NULL, t129, t130);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (!((uint64_t)(t131) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 896, 13);
        uint32_t t132 = (uint32_t)t131;
        gm_l18 = t132;
        void * t133 = gm_l6;
        gm_t88rcucg1b7uk t134 = gm_l7;
        gm_b16_8 t135 = gm_f_offsets_qpt7c30((void *)NULL, cx, NULL, t133, t134);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l19 = t135;
        gm_l20 = ((uint64_t)0ULL);
        gm_l21 = ((uint64_t)0ULL);
        gm_l22 = ((uint8_t)0);
        void * t136 = gm_l6;
        gm_t88rcucg1b7uk t137 = gm_l7;
        gm_f_kind_htv6093((void *)&gm_l34, t136, GM_CONV(gm_csguankko4lmhd, t137));
        {
            {
                uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)&gm_l34) + 0));
                uint8_t t139 = (uint8_t)(t138 == ((uint8_t)13ULL));
                if (!t139) {
                    goto gm_lb8;
                }
                gm_t88rcucg1b7uk t140 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l34) + 8));
                gm_l23 = t140;
                void * t141 = gm_l6;
                void * t142 = GM_LD(void *, (((uint8_t *)t141) + 8));
                gm_t88rcucg1b7uk t143 = gm_l23;
                uint8_t t144 = gm_f_is_nullable_pointer_nkie06s(t142, GM_CONV(gm_csguankko4lmhd, t143));
                if (t144) {
                    F.ret = ((uint8_t)0);
                    goto gm_fret;
                }
                void * t145 = GM_LD(void *, ((uint8_t *)&gm_l19));
                uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t146)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t146, gm_srct8vis9r8b4d9, 904, 20);
                uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)t145) + (uintptr_t)((uint64_t)1ULL) * 8));
                gm_l20 = t147;
                gm_l22 = ((uint8_t)1);
                goto gm_lb7;
            }
gm_lb8:;
            {
                uint8_t t148 = GM_LD(uint8_t, (((uint8_t *)&gm_l34) + 0));
                uint8_t t149 = (uint8_t)(t148 == ((uint8_t)14ULL));
                if (!t149) {
                    goto gm_lb9;
                }
                void * t150 = GM_LD(void *, ((uint8_t *)&gm_l19));
                uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t151, gm_srct8vis9r8b4d9, 908, 19);
                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)t150) + (uintptr_t)((uint64_t)1ULL) * 8));
                gm_l21 = t152;
                gm_t9qkh0rsooc8d t153 = gm_l2;
                uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&t153) + 0));
                uint8_t t155 = (uint8_t)((t154 == ((uint8_t)3ULL)));
                gm_t9qkh0rsooc8d t156;
                GM_ST(uint8_t, ((uint8_t *)&t156 + 0), ((uint8_t)3ULL));
                gm_l22 = t155;
                goto gm_lb7;
            }
gm_lb9:;
            {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
gm_lb10:;
            gm_trap("no match arm matched the scrutinee", gm_srct8vis9r8b4d9, 901, 5);
        }
gm_lb7:;
        {
            {
                uint64_t t157 = gm_l9;
                uint8_t t158 = (t157 > ((uint64_t)0ULL));
                if (!t158) {
                    goto gm_lb12;
                }
                {
                    void * t159 = gm_l0;
                    uint8_t t160 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t159, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t161 = (uint8_t)!t160;
                    if (!t161) {
                        goto gm_lb12;
                    }
                }
                {
                    void * t162 = gm_l0;
                    gm_t9rfq1ocel0om t163 = gm_f_lc_arg_b9sli5p((void *)NULL, cx, NULL, t162, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tljrakdfgqaqk t164;
                    GM_ST(uint8_t, (uint8_t *)&t164 + 13, 0);
                    GM_ST(uint16_t, (uint8_t *)&t164 + 14, 0);
                    GM_ST(gm_t9rfq1ocel0om, ((uint8_t *)&t164), t163);
                    ((uint8_t *)&t164)[12] = 1;
                    gm_l24 = t164;
                }
                goto gm_lb11;
            }
gm_lb12:;
            gm_tljrakdfgqaqk t165;
            memset(&t165, 0, sizeof t165);
            gm_l24 = t165;
        }
gm_lb11:;
    }
    {
        {
            {
                uint64_t t166 = gm_l9;
                uint8_t t167 = (t166 > ((uint64_t)0ULL));
                if (!t167) {
                    goto gm_lb14;
                }
                {
                    void * t168 = gm_l0;
                    uint8_t t169 = gm_f_lc_in_reg_decu7kf((void *)NULL, cx, NULL, t168, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    if (!t169) {
                        goto gm_lb14;
                    }
                }
                {
                    void * t170 = gm_l0;
                    uint32_t t171 = gm_f_lc_val_v92e8mn((void *)NULL, cx, NULL, t170, &(*(gm_t7b7esi3n9r90 *)((uint8_t *)&F.l3)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l25 = t171;
                }
                goto gm_lb13;
            }
gm_lb14:;
            gm_l25 = ((uint32_t)4294967295ULL);
        }
gm_lb13:;
        gm_tljrakdfgqaqk t172 = gm_l24;
        uint32_t t173 = gm_l17;
        uint32_t t174 = gm_l18;
        uint8_t t175 = gm_f_let_overlap_t71j8s3(t172, t173, t174);
        if (t175) {
            F.ret = ((uint8_t)0);
            goto gm_fret;
        }
        void * t176 = gm_l0;
        uint32_t t177 = gm_l17;
        uint32_t t178 = gm_l18;
        gm_tcc1rq4n1avb2 t179;
        GM_ST(uint32_t, ((uint8_t *)&t179 + 0), t177);
        GM_ST(uint32_t, ((uint8_t *)&t179 + 4), t178);
        gm_ti9ju7p1cvp3v t180;
        memset(&t180, 0, sizeof t180);
        GM_ST(uint8_t, ((uint8_t *)&t180 + 0), ((uint8_t)64ULL));
        GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t180 + 8), t179);
        gm_b0_1 t181 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t176, &t180);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t182 = gm_l9;
        uint8_t t183 = (t182 > ((uint64_t)0ULL));
        if (t183) {
            uint32_t t184 = gm_l17;
            uint64_t t185 = gm_l21;
            if (!((uint64_t)(t185) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 919, 19);
            uint32_t t186 = (uint32_t)t185;
            uint32_t r187; bool o188 = __builtin_add_overflow(t184, t186, &r187);
            if (o188) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 919, 14);
            uint32_t t189 = r187;
            gm_l26 = t189;
            {
                {
                    uint8_t t190 = (uint8_t)((((uint8_t *)&gm_l24))[12] != 0);
                    if (!t190) {
                        goto gm_lb16;
                    }
                    gm_t9rfq1ocel0om t191 = GM_LD(gm_t9rfq1ocel0om, ((uint8_t *)&gm_l24));
                    gm_l27 = t191;
                    void * t192 = gm_l0;
                    uint32_t t193 = gm_l26;
                    gm_t9rfq1ocel0om t194 = gm_l27;
                    uint32_t t195 = gm_f_arg_at_q821du9(t194);
                    uint64_t t196 = gm_l9;
                    if (!((uint64_t)(t196) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 920, 56);
                    uint32_t t197 = (uint32_t)t196;
                    gm_tl874t2atnlh3 t198;
                    GM_ST(uint32_t, ((uint8_t *)&t198 + 0), t193);
                    GM_ST(uint32_t, ((uint8_t *)&t198 + 4), t195);
                    GM_ST(uint32_t, ((uint8_t *)&t198 + 8), t197);
                    gm_ti9ju7p1cvp3v t199;
                    memset(&t199, 0, sizeof t199);
                    GM_ST(uint8_t, ((uint8_t *)&t199 + 0), ((uint8_t)60ULL));
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t199 + 8), t198);
                    gm_b0_1 t200 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t192, &t199);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb15;
                }
gm_lb16:;
                void * t201 = gm_l0;
                uint32_t t202 = gm_l26;
                uint64_t t203 = gm_l9;
                if (!((uint64_t)(t203) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 920, 94);
                uint32_t t204 = (uint32_t)t203;
                uint32_t t205 = gm_l25;
                gm_tl874t2atnlh3 t206;
                GM_ST(uint32_t, ((uint8_t *)&t206 + 0), t202);
                GM_ST(uint32_t, ((uint8_t *)&t206 + 4), t204);
                GM_ST(uint32_t, ((uint8_t *)&t206 + 8), t205);
                gm_ti9ju7p1cvp3v t207;
                memset(&t207, 0, sizeof t207);
                GM_ST(uint8_t, ((uint8_t *)&t207 + 0), ((uint8_t)62ULL));
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t207 + 8), t206);
                gm_b0_1 t208 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t201, &t207);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
gm_lb15:;
        }
        uint8_t t209 = gm_l22;
        if (t209) {
            void * t210 = gm_l0;
            uint32_t t211 = gm_l17;
            uint64_t t212 = gm_l20;
            if (!((uint64_t)(t212) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srct8vis9r8b4d9, 922, 36);
            uint32_t t213 = (uint32_t)t212;
            uint32_t r214; bool o215 = __builtin_add_overflow(t211, t213, &r214);
            if (o215) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 922, 31);
            uint32_t t216 = r214;
            void * t217 = gm_l0;
            void * t218 = (void *)(((uint8_t *)t217) + 200);
            gm_t9805qtonbsag t219 = gm_f_get_bjkgton(t218, ((uint64_t)1ULL));
            gm_l36 = t219;
            uint8_t t220 = (uint8_t)((((uint8_t *)&gm_l36))[4] != 0);
            if (t220) {
                uint32_t t221 = GM_LD(uint32_t, ((uint8_t *)&gm_l36));
                gm_l35 = t221;
            } else {
                gm_l35 = ((uint32_t)4294967295ULL);
            }
            uint32_t t222 = gm_l35;
            gm_tl874t2atnlh3 t223;
            GM_ST(uint32_t, ((uint8_t *)&t223 + 0), t216);
            GM_ST(uint32_t, ((uint8_t *)&t223 + 4), ((uint32_t)1ULL));
            GM_ST(uint32_t, ((uint8_t *)&t223 + 8), t222);
            gm_ti9ju7p1cvp3v t224;
            memset(&t224, 0, sizeof t224);
            GM_ST(uint8_t, ((uint8_t *)&t224 + 0), ((uint8_t)62ULL));
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t224 + 8), t223);
            gm_b0_1 t225 = gm_f_lc_emit_nu86r7d((void *)NULL, cx, NULL, t210, &t224);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
    }
    {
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
inline __attribute__((aligned(4))) uint8_t gm_f_let_overlap_t71j8s3(gm_tljrakdfgqaqk a0, uint32_t a1, uint32_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_let_overlap_t71j8s3 F;
    gm_tljrakdfgqaqk gm_l0; /* a */
    uint32_t gm_l1; /* at */
    uint32_t gm_l2; /* size */
    gm_t9rfq1ocel0om gm_l3; /* x */
    uint32_t gm_l4; /* o */
    uint32_t gm_l5; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 107u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t t4 = (uint8_t)((((uint8_t *)&gm_l0))[12] != 0);
    if (t4) {
        gm_t9rfq1ocel0om t5 = GM_LD(gm_t9rfq1ocel0om, ((uint8_t *)&gm_l0));
        gm_l3 = t5;
    } else {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)1ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
            gm_l4 = t8;
            uint32_t t9 = GM_LD(uint32_t, ((((uint8_t *)&gm_l3) + 4) + 4));
            gm_l5 = t9;
            uint32_t t10 = gm_l4;
            uint32_t t11 = gm_l1;
            uint32_t t12 = gm_l2;
            uint32_t r13; bool o14 = __builtin_add_overflow(t11, t12, &r13);
            if (o14) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 930, 9);
            uint32_t t15 = r13;
            uint8_t t16 = (t10 < t15);
            if (t16) {
                uint32_t t17 = gm_l1;
                uint32_t t18 = gm_l4;
                uint32_t t19 = gm_l5;
                uint32_t r20; bool o21 = __builtin_add_overflow(t18, t19, &r20);
                if (o21) gm_trap("integer overflow in `+`", gm_srct8vis9r8b4d9, 930, 28);
                uint32_t t22 = r20;
                uint8_t t23 = (t17 < t22);
                gm_l7 = t23;
            } else {
                gm_l7 = ((uint8_t)0);
            }
            uint8_t t24 = gm_l7;
            gm_l6 = t24;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l6 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t25 = gm_l6;
    F.ret = t25;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
