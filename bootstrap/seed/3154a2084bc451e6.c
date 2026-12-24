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
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k0gn7sac5pt_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k1umgjqrbkf_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8gk4puesad_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k8upcoeidcs_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k93ip4f9vku_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kb8poqrtf7g_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kf9so0oab5o_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_killhgomdtd_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kj45892ulfh_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kl5b02juaoa_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmnip3ksasl_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kq6te48ps2f_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_krlms0mdefs_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kukq3ep6ok2_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint64_t f0; uint64_t f1; uint64_t f2; uint64_t f3; } gm_t66j1im9ip128;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; void * f1; void * f2; } gm_tbbqefuhv2r8h;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; } gm_t0uuhaljsf410;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
_Static_assert(sizeof(gm_t66j1im9ip128) == 32 && _Alignof(gm_t66j1im9ip128) == 8 && offsetof(gm_t66j1im9ip128, f0) == 0 && offsetof(gm_t66j1im9ip128, f1) == 8 && offsetof(gm_t66j1im9ip128, f2) == 16 && offsetof(gm_t66j1im9ip128, f3) == 24, "layout of `(u64, u64, u64, u64)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t79rbdv4rafe5;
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
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t66j1im9ip128 f0; uint8_t f1; uint8_t pe[7]; } gm_td8hfgklo8dil;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t9qkh0rsooc8d f0; gm_t9qkh0rsooc8d f1; gm_t9qkh0rsooc8d f2; } gm_tk22flr9mh3ql;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tk9n3vlila9qg;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; void * f3; } gm_tl93vjpcesj48;
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_ts78ca2amthgu;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0uuhaljsf410) == 64 && _Alignof(gm_t0uuhaljsf410) == 8 && offsetof(gm_t0uuhaljsf410, f0) == 0 && offsetof(gm_t0uuhaljsf410, f1) == 16 && offsetof(gm_t0uuhaljsf410, f2) == 32 && offsetof(gm_t0uuhaljsf410, f3) == 48, "layout of `(string, string, string, string)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { gm_tiilmfd16v3fc f0; gm_b16_8 f1; } gm_t1cs2fjnrqap1;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; gm_tkn42u7na3t81 v1; } f1; } gm_t1qr0p6kln6tf;
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_tpe1hv3fekn05 v1; } f1; } gm_t4lnf71mruqpt;
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { void * f0; gm_th2lqbo77pvsc f1; } gm_tagc77imt2chm;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t79rbdv4rafe5 v0; void * v1; } f1; } gm_tapdr2ag17fh7;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
_Static_assert(sizeof(gm_td8hfgklo8dil) == 40 && _Alignof(gm_td8hfgklo8dil) == 8 && offsetof(gm_td8hfgklo8dil, f0) == 0 && offsetof(gm_td8hfgklo8dil, f1) == 32, "layout of `?ScopeMark`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
typedef struct { gm_tiilmfd16v3fc f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tj44oivvogvtl;
_Static_assert(sizeof(gm_tk22flr9mh3ql) == 3 && _Alignof(gm_tk22flr9mh3ql) == 1 && offsetof(gm_tk22flr9mh3ql, f0) == 0 && offsetof(gm_tk22flr9mh3ql, f1) == 1 && offsetof(gm_tk22flr9mh3ql, f2) == 2, "layout of `(Punct, Punct, Punct)`");
_Static_assert(sizeof(gm_tk9n3vlila9qg) == 40 && _Alignof(gm_tk9n3vlila9qg) == 8 && offsetof(gm_tk9n3vlila9qg, f0) == 0 && offsetof(gm_tk9n3vlila9qg, f1) == 16 && offsetof(gm_tk9n3vlila9qg, f2) == 32, "layout of `(lib: string, link_name: string, variadic: bool)`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
_Static_assert(sizeof(gm_tl93vjpcesj48) == 48 && _Alignof(gm_tl93vjpcesj48) == 8 && offsetof(gm_tl93vjpcesj48, f0) == 0 && offsetof(gm_tl93vjpcesj48, f1) == 8 && offsetof(gm_tl93vjpcesj48, f2) == 24 && offsetof(gm_tl93vjpcesj48, f3) == 40, "layout of `NestedFn`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; void * f2; gm_th2lqbo77pvsc f3; gm_tl874t2atnlh3 f4; uint8_t pe[4]; } gm_tlivgedjs5ps3;
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
typedef struct { gm_tiilmfd16v3fc f0; uint8_t f1; uint8_t pe[7]; } gm_tqu3m2l3n8mnc;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_ts78ca2amthgu) == 40 && _Alignof(gm_ts78ca2amthgu) == 8 && offsetof(gm_ts78ca2amthgu, f0) == 0 && offsetof(gm_ts78ca2amthgu, f1) == 8 && offsetof(gm_ts78ca2amthgu, f2) == 24, "layout of `(ty: Ty, name: string, span: Span)`");
typedef struct { gm_th2lqbo77pvsc f0; uint32_t f1; uint8_t pe[4]; } gm_tuanp0jbrlb6j;
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
typedef struct { gm_tlivgedjs5ps3 f0; gm_b16_8 f1; gm_tapdr2ag17fh7 f2; gm_tl874t2atnlh3 f3; uint8_t pe[4]; } gm_t0kv05e068jrn;
_Static_assert(sizeof(gm_t1cs2fjnrqap1) == 40 && _Alignof(gm_t1cs2fjnrqap1) == 8 && offsetof(gm_t1cs2fjnrqap1, f0) == 0 && offsetof(gm_t1cs2fjnrqap1, f1) == 24, "layout of `HandlerLit`");
_Static_assert(sizeof(gm_t1qr0p6kln6tf) == 12 && _Alignof(gm_t1qr0p6kln6tf) == 4 && offsetof(gm_t1qr0p6kln6tf, f0) == 0 && offsetof(gm_t1qr0p6kln6tf, f1) == 4, "layout of `LabelValue`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
_Static_assert(sizeof(gm_t4lnf71mruqpt) == 32 && _Alignof(gm_t4lnf71mruqpt) == 8 && offsetof(gm_t4lnf71mruqpt, f0) == 0 && offsetof(gm_t4lnf71mruqpt, f1) == 8, "layout of `HandlerValue`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t08olq97rscn3 v0; void * v1; gm_tlcl4u558l6p5 v2; void * v3; void * v4; void * v5; gm_tagc77imt2chm v6; gm_b16_8 v7; } f1; } gm_t672h5ilhuiqu;
typedef struct { gm_th2lqbo77pvsc f0; uint32_t f1; uint8_t f2; uint8_t p3[3]; gm_t1qr0p6kln6tf f3; uint8_t pe[4]; } gm_t8enl5g7b22jb;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tagc77imt2chm) == 32 && _Alignof(gm_tagc77imt2chm) == 8 && offsetof(gm_tagc77imt2chm, f0) == 0 && offsetof(gm_tagc77imt2chm, f1) == 8, "layout of `PathPattern`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tapdr2ag17fh7) == 48 && _Alignof(gm_tapdr2ag17fh7) == 8 && offsetof(gm_tapdr2ag17fh7, f0) == 0 && offsetof(gm_tapdr2ag17fh7, f1) == 8, "layout of `WhenElse`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
_Static_assert(sizeof(gm_tj44oivvogvtl) == 40 && _Alignof(gm_tj44oivvogvtl) == 8 && offsetof(gm_tj44oivvogvtl, f0) == 0 && offsetof(gm_tj44oivvogvtl, f1) == 24, "layout of `Performed`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
typedef struct { gm_tuanp0jbrlb6j f0; uint8_t f1; uint8_t pe[7]; } gm_tjvtgq0p0sehv;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tlivgedjs5ps3) == 72 && _Alignof(gm_tlivgedjs5ps3) == 8 && offsetof(gm_tlivgedjs5ps3, f0) == 0 && offsetof(gm_tlivgedjs5ps3, f1) == 16 && offsetof(gm_tlivgedjs5ps3, f2) == 24 && offsetof(gm_tlivgedjs5ps3, f3) == 32 && offsetof(gm_tlivgedjs5ps3, f4) == 56, "layout of `FnSig`");
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_tqu3m2l3n8mnc) == 32 && _Alignof(gm_tqu3m2l3n8mnc) == 8 && offsetof(gm_tqu3m2l3n8mnc, f0) == 0 && offsetof(gm_tqu3m2l3n8mnc, f1) == 24, "layout of `?FnInstance`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_tuanp0jbrlb6j) == 32 && _Alignof(gm_tuanp0jbrlb6j) == 8 && offsetof(gm_tuanp0jbrlb6j, f0) == 0 && offsetof(gm_tuanp0jbrlb6j, f1) == 24, "layout of `ForLabel`");
_Static_assert(sizeof(gm_t0kv05e068jrn) == 152 && _Alignof(gm_t0kv05e068jrn) == 8 && offsetof(gm_t0kv05e068jrn, f0) == 0 && offsetof(gm_t0kv05e068jrn, f1) == 72 && offsetof(gm_t0kv05e068jrn, f2) == 88 && offsetof(gm_t0kv05e068jrn, f3) == 136, "layout of `FnLit`");
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_t672h5ilhuiqu) == 40 && _Alignof(gm_t672h5ilhuiqu) == 8 && offsetof(gm_t672h5ilhuiqu, f0) == 0 && offsetof(gm_t672h5ilhuiqu, f1) == 8, "layout of `PatternKind`");
_Static_assert(sizeof(gm_t8enl5g7b22jb) == 48 && _Alignof(gm_t8enl5g7b22jb) == 8 && offsetof(gm_t8enl5g7b22jb, f0) == 0 && offsetof(gm_t8enl5g7b22jb, f1) == 24 && offsetof(gm_t8enl5g7b22jb, f2) == 28 && offsetof(gm_t8enl5g7b22jb, f3) == 32, "layout of `LabelInfo`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_t672h5ilhuiqu f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tchftectkig9o;
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
typedef struct { gm_t8enl5g7b22jb f0; uint8_t f1; uint8_t pe[7]; } gm_te5gbhu3us3k4;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_tjvtgq0p0sehv) == 40 && _Alignof(gm_tjvtgq0p0sehv) == 8 && offsetof(gm_tjvtgq0p0sehv, f0) == 0 && offsetof(gm_tjvtgq0p0sehv, f1) == 32, "layout of `?ForLabel`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t9805qtonbsag f1; gm_t9805qtonbsag f2; gm_tkn42u7na3t81 f3; uint8_t p4[4]; gm_tjvtgq0p0sehv f4; gm_tkn42u7na3t81 f5; gm_tqu3m2l3n8mnc f6; } gm_tnqmlaad6uchl;
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
typedef struct { gm_tnqmlaad6uchl f0; uint8_t f1; uint8_t pe[7]; } gm_t403eokj7ifg9;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { gm_t1s75i08qtptd f0; gm_tchftectkig9o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tadebv0hfcfqk;
_Static_assert(sizeof(gm_tchftectkig9o) == 64 && _Alignof(gm_tchftectkig9o) == 8 && offsetof(gm_tchftectkig9o, f0) == 0 && offsetof(gm_tchftectkig9o, f1) == 8 && offsetof(gm_tchftectkig9o, f2) == 48, "layout of `Pattern`");
_Static_assert(sizeof(gm_te5gbhu3us3k4) == 56 && _Alignof(gm_te5gbhu3us3k4) == 8 && offsetof(gm_te5gbhu3us3k4, f0) == 0 && offsetof(gm_te5gbhu3us3k4, f1) == 48, "layout of `?LabelInfo`");
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; gm_t5sshbe29di0m v1; uint8_t v2; } f1; } gm_thpk8dcp27dtj;
_Static_assert(sizeof(gm_tnqmlaad6uchl) == 112 && _Alignof(gm_tnqmlaad6uchl) == 8 && offsetof(gm_tnqmlaad6uchl, f0) == 0 && offsetof(gm_tnqmlaad6uchl, f1) == 4 && offsetof(gm_tnqmlaad6uchl, f2) == 12 && offsetof(gm_tnqmlaad6uchl, f3) == 20 && offsetof(gm_tnqmlaad6uchl, f4) == 32 && offsetof(gm_tnqmlaad6uchl, f5) == 72 && offsetof(gm_tnqmlaad6uchl, f6) == 80, "layout of `ClauseInfo`");
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_t403eokj7ifg9) == 120 && _Alignof(gm_t403eokj7ifg9) == 8 && offsetof(gm_t403eokj7ifg9, f0) == 0 && offsetof(gm_t403eokj7ifg9, f1) == 112, "layout of `?ClauseInfo`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
_Static_assert(sizeof(gm_tadebv0hfcfqk) == 120 && _Alignof(gm_tadebv0hfcfqk) == 8 && offsetof(gm_tadebv0hfcfqk, f0) == 0 && offsetof(gm_tadebv0hfcfqk, f1) == 40 && offsetof(gm_tadebv0hfcfqk, f2) == 104, "layout of `PatArg`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_thpk8dcp27dtj v1; uint32_t v2; gm_ts78ca2amthgu v3; gm_t88rcucg1b7uk v4; } f1; } gm_tcjjkn504rre8;
_Static_assert(sizeof(gm_thpk8dcp27dtj) == 104 && _Alignof(gm_thpk8dcp27dtj) == 8 && offsetof(gm_thpk8dcp27dtj, f0) == 0 && offsetof(gm_thpk8dcp27dtj, f1) == 8, "layout of `Untyped`");
typedef struct { gm_t5si4verbkncp f0; uint8_t f1; uint8_t pe[7]; } gm_ti19qe78ki36r;
typedef struct { gm_t08olq97rscn3 f0; gm_t5si4verbkncp f1; } gm_tjtk8h3nu7tan;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v0; gm_tjtk8h3nu7tan v1; gm_t5si4verbkncp v2; } f1; } gm_t7gks08e82ne4;
_Static_assert(sizeof(gm_tcjjkn504rre8) == 112 && _Alignof(gm_tcjjkn504rre8) == 8 && offsetof(gm_tcjjkn504rre8, f0) == 0 && offsetof(gm_tcjjkn504rre8, f1) == 8, "layout of `LocalBinding`");
_Static_assert(sizeof(gm_ti19qe78ki36r) == 104 && _Alignof(gm_ti19qe78ki36r) == 8 && offsetof(gm_ti19qe78ki36r, f0) == 0 && offsetof(gm_ti19qe78ki36r, f1) == 96, "layout of `?Expr`");
typedef struct { gm_tcjjkn504rre8 f0; uint8_t f1; uint8_t pe[7]; } gm_tj1k2redtkk85;
_Static_assert(sizeof(gm_tjtk8h3nu7tan) == 128 && _Alignof(gm_tjtk8h3nu7tan) == 8 && offsetof(gm_tjtk8h3nu7tan, f0) == 0 && offsetof(gm_tjtk8h3nu7tan, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_t7gks08e82ne4) == 136 && _Alignof(gm_t7gks08e82ne4) == 8 && offsetof(gm_t7gks08e82ne4, f0) == 0 && offsetof(gm_t7gks08e82ne4, f1) == 8, "layout of `ArgKind`");
typedef struct { gm_t7gks08e82ne4 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tghiimnea794m;
_Static_assert(sizeof(gm_tj1k2redtkk85) == 120 && _Alignof(gm_tj1k2redtkk85) == 8 && offsetof(gm_tj1k2redtkk85, f0) == 0 && offsetof(gm_tj1k2redtkk85, f1) == 112, "layout of `?LocalBinding`");
_Static_assert(sizeof(gm_tghiimnea794m) == 152 && _Alignof(gm_tghiimnea794m) == 8 && offsetof(gm_tghiimnea794m, f0) == 0 && offsetof(gm_tghiimnea794m, f1) == 136, "layout of `Arg`");
struct gm_fr_block_of_2gjl2i1 {
    gm_frame h;
    void * ret;
};
struct gm_fr_block_q09sn1p {
    gm_frame h;
    void * ret;
};
struct gm_fr_block_typed_e7svg7n {
    gm_frame h;
    void * ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_empty_effects_r0iv3pv {
    gm_frame h;
    gm_tnpifv20irnph ret;
};
struct gm_fr_empty_slice_3jt8vgk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_3v2gjd4_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_73v4ttb {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_92arfe8 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_c3qnk0a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_fa4sjvq {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_he774nl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ilis91k {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ito0pap {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_jvoelso {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_qlbp545 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r81t436 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r9g5q6n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_enumerate_loop_5f6m89f {
    gm_frame h;
    gm_tsth9qu1dv0g3 l5; /* callee */
    gm_tl874t2atnlh3 l12; /* span */
    gm_trqfvmjtt4sij l17; /* fields */
    gm_trqfvmjtt4sij l20; /* stmts */
    void * ret;
};
struct gm_fr_error_89glhjr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_9huj44a {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_error_expr_o6qt7e2 {
    gm_frame h;
    void * ret;
};
struct gm_fr_error_ki8i3k6 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_extend_43vto3v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_nkql463_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_fn_l13pr9s {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_for_iterator_cc5qo7n {
    gm_frame h;
    gm_tsth9qu1dv0g3 l11; /* callee */
    gm_tddtjfggdat0d l14; /* sig */
    gm_tddtjfggdat0d l15; /* sig */
    gm_trqfvmjtt4sij l16; /* yields */
    gm_trqfvmjtt4sij l27; /* pre */
    gm_trqfvmjtt4sij l32; /* params */
    gm_tchftectkig9o l35; /* pat_ast */
    gm_trqfvmjtt4sij l36; /* args */
    gm_tchftectkig9o l39; /* p */
    gm_trqfvmjtt4sij l40; /* binds */
    gm_trqfvmjtt4sij l43; /* arms */
    gm_tk9n3vlila9qg l45; /* frame */
    gm_trqfvmjtt4sij l46; /* ids */
    gm_trqfvmjtt4sij l47; /* clauses */
    gm_trqfvmjtt4sij l48; /* handlers */
    void * ret;
};
struct gm_fr_format_mpnc7rc {
    gm_frame h;
    gm_t0uuhaljsf410 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_t04dp7b {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_hoist_args_po0rnjr {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_hoist_iter_value_cs229ip {
    gm_frame h;
    gm_ti19qe78ki36r l3; /* place */
    gm_t5si4verbkncp l7; /* b */
    gm_t5si4verbkncp l11; /* b */
    gm_t5si4verbkncp l14; /* b */
    gm_t5si4verbkncp l15; /* i */
    gm_t5si4verbkncp l17; /* v */
    gm_t5si4verbkncp l19; /* o */
    gm_t5si4verbkncp l20; /* expr */
    gm_trqfvmjtt4sij l25; /* pre */
    gm_t5si4verbkncp ret;
};
struct gm_fr_hoist_iterator_call_5rmgsce {
    gm_frame h;
    gm_t5si4verbkncp l5; /* new_callee */
    gm_t5si4verbkncp l8; /* b */
    gm_trqfvmjtt4sij l9; /* out */
    gm_tghiimnea794m l12; /* a */
    gm_t5si4verbkncp l13; /* e */
    gm_t5si4verbkncp l15; /* e */
    gm_t5si4verbkncp l16; /* e */
    gm_t7gks08e82ne4 l17; /* kind */
    gm_t5si4verbkncp ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_unit_n83ttnb {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_iter_stable_k9c87oo {
    gm_frame h;
    gm_tghiimnea794m l13; /* a */
    gm_t5si4verbkncp l14; /* x */
    gm_t5si4verbkncp l15; /* x */
    uint8_t ret;
};
struct gm_fr_iterator_arg_r0if28f {
    gm_frame h;
    gm_tddtjfggdat0d l3; /* sig */
    gm_t5si4verbkncp l11; /* call */
    gm_tlivgedjs5ps3 l12; /* fsig */
    gm_ti19qe78ki36r ret;
};
struct gm_fr_iterator_call_as_value_00i5mch {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_lift_temps_7c6gk6l {
    gm_frame h;
    void * l0; /* cx */
    void * l2; /* pre */
    gm_b0_1 ret;
};
struct gm_fr_list_084fcd6 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_58nr42v_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_6l26q4a {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_6oos54v {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_af74s0q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ir0h3tc_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_p0pjtrh {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ttksl9g {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_uvfu1k1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_vp1djv1_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_local_0mqb060 {
    gm_frame h;
    void * ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_not_an_iterator_au10b3l {
    gm_frame h;
    void * ret;
};
struct gm_fr_place_iter_pre_qn5c5b5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_pop_570g79n {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_pop_dt2bd2s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* x */
    gm_tqetrgo0q24b5 ret;
};
struct gm_fr_pop_ruvva9t {
    gm_frame h;
    gm_t8enl5g7b22jb l2; /* x */
    gm_te5gbhu3us3k4 ret;
};
struct gm_fr_pop_scope_g5j7o4e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_pop_suovrtr {
    gm_frame h;
    gm_td8hfgklo8dil ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_0mk7udh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_bpovr2k_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_bu0mlkm {
    gm_frame h;
    gm_t1cs2fjnrqap1 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_d1r4h19 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d6c76ud_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_d943vgp_2 {
    gm_frame h;
    gm_tu9od693vb52r l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_f5fsh94 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_jd7smj6 {
    gm_frame h;
    gm_tl93vjpcesj48 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_jis5lhu {
    gm_frame h;
    gm_tghiimnea794m l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_l74t9rq {
    gm_frame h;
    gm_tadebv0hfcfqk l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_o8u01sh {
    gm_frame h;
    gm_t5v0c8ia6a5mo l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_ucgmlo2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_08uc6h5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_7sj41hq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_8l7j2k6 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h9tbucc_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_kqobl40 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_m244brh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_s9eh08e {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_sqitcho {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_t5pgl2t {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_v0p8ic9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_restore_scope_edqq1v8 {
    gm_frame h;
    gm_b0_1 ret;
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
struct gm_fr_temp_ilbvj8q {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_trim_fdrfe6i {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_truncate_7r782uc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_daelje0 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_dsb08pk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_ua7l21h {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_truncate_upeumbt {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_unit_2age34u {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_usize_ty_qnrd30f {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
inline bool gm_eqlv5i3f25jk(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_block_expected_bv4ukm2(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
__attribute__((aligned(4))) void * gm_f_block_expected_bv4ukm2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2, gm_tkn42u7na3t81 a3);
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_block_q09sn1p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
inline __attribute__((aligned(4))) void * gm_f_block_q09sn1p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) int32_t gm_f_cmp_ref_8ntrqll(void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_counting_loop_s4u2ugd(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint32_t a3, gm_t88rcucg1b7uk a4, void * a5, void * a6);
__attribute__((aligned(4))) void * gm_f_counting_loop_s4u2ugd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, uint32_t a3, gm_t88rcucg1b7uk a4, void * a5, void * a6);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_3l5mhoj(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_3l5mhoj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_binds_rk1ncsj(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_declare_binds_rk1ncsj_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_denotes_type_jgfet92(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_denotes_type_jgfet92_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c3qnk0a(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fa4sjvq(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ilis91k(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ito0pap(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jvoelso(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qlbp545(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r9g5q6n(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
__attribute__((aligned(4))) gm_b0_1 gm_f_enter_fn_vo5kel1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2, gm_tnpifv20irnph a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_enter_fn_vo5kel1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_t88rcucg1b7uk a2, gm_tnpifv20irnph a3);
__attribute__((aligned(4))) void * gm_f_enumerate_loop_5f6m89f(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4);
__attribute__((aligned(4))) void * gm_f_enumerate_loop_5f6m89f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_89glhjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_error_9huj44a_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_error_s6hn871(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_error_s6hn871_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_exit_fn_kj6vbu8(void *gm_out, void * a0);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_43vto3v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_43vto3v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463_2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_nab29co(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_l13pr9s(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
__attribute__((aligned(4))) void * gm_f_for_each_value_5qklbg7(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_for_each_value_5qklbg7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_for_iterator_cc5qo7n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_for_iterator_cc5qo7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_forget_label_breaks_vl4mn72(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_lo2svpj_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mpnc7rc(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mpnc7rc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rqlkk21_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t04dp7b(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t04dp7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_hoist_args_po0rnjr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_hoist_args_po0rnjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_hoist_iter_value_cs229ip(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_hoist_iter_value_cs229ip_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_hoist_iterator_call_5rmgsce(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_hoist_iterator_call_5rmgsce_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_irrefutable_lpkmeii(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_irrefutable_lpkmeii_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_iter_stable_k9c87oo(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_iter_stable_k9c87oo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_iterator_arg_r0if28f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_iterator_arg_r0if28f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_iterator_call_as_value_00i5mch(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) uint8_t gm_f_iterator_call_as_value_00i5mch_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lift_temps_7c6gk6l(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lift_temps_7c6gk6l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_list_084fcd6(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_084fcd6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6l26q4a(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6l26q4a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6oos54v(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_6oos54v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_af74s0q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_af74s0q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p0pjtrh(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p0pjtrh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void * gm_f_local_0mqb060(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_lookup_local_6f38t7p(void *gm_out, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_new_cnt7p5u(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_cnt7p5u_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_label_3207tcb(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2, gm_t1qr0p6kln6tf a3);
__attribute__((aligned(4))) uint32_t gm_f_new_label_3207tcb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, uint8_t a2, gm_t1qr0p6kln6tf a3);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint32_t gm_f_new_nested_fn_r5u4ioo(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint64_t a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, gm_tnpifv20irnph a7);
__attribute__((aligned(4))) uint32_t gm_f_new_nested_fn_r5u4ioo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3, uint64_t a4, gm_b16_8 a5, gm_t88rcucg1b7uk a6, gm_tnpifv20irnph a7);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_not_an_iterator_au10b3l(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_not_an_iterator_au10b3l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_pattern_5gn6kid(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4);
__attribute__((aligned(4))) void * gm_f_pattern_5gn6kid_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2, gm_t9qkh0rsooc8d a3, void * a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_place_iter_pre_qn5c5b5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint64_t a3, void * a4);
__attribute__((aligned(4))) gm_b0_1 gm_f_place_iter_pre_qn5c5b5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint64_t a3, void * a4);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_t9805qtonbsag gm_f_pop_570g79n(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_dt2bd2s(void *gm_out, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_ruvva9t(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_pop_scope_g5j7o4e(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_suovrtr(void *gm_out, void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bu0mlkm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bu0mlkm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f5fsh94(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f5fsh94_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jd7smj6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jd7smj6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jis5lhu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jis5lhu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l74t9rq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l74t9rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_mu7j3lg(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_scope_mu7j3lg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_08uc6h5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_08uc6h5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8l7j2k6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8l7j2k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kqobl40(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kqobl40_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_s9eh08e(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_s9eh08e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sqitcho(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sqitcho_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t5pgl2t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t5pgl2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_remove_vrfdutr(void *gm_out, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_rfind_ai5s2js(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_end_6sjv6rg(gm_b16_8 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_trim_start_179crak(gm_b16_8 a0);
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_ua7l21h(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern const gm_k0gn7sac5pt_t gm_k0gn7sac5pt[1] __attribute__((aligned(8)));
extern const gm_k1umgjqrbkf_t gm_k1umgjqrbkf[1] __attribute__((aligned(8)));
extern const gm_k8gk4puesad_t gm_k8gk4puesad[1] __attribute__((aligned(8)));
extern const gm_k8upcoeidcs_t gm_k8upcoeidcs[1] __attribute__((aligned(8)));
extern const gm_k93ip4f9vku_t gm_k93ip4f9vku[1] __attribute__((aligned(8)));
extern const gm_kb8poqrtf7g_t gm_kb8poqrtf7g[1] __attribute__((aligned(8)));
extern const gm_kf9so0oab5o_t gm_kf9so0oab5o[1] __attribute__((aligned(8)));
extern const gm_killhgomdtd_t gm_killhgomdtd[1] __attribute__((aligned(8)));
extern const gm_kj45892ulfh_t gm_kj45892ulfh[1] __attribute__((aligned(8)));
extern const gm_kl5b02juaoa_t gm_kl5b02juaoa[1] __attribute__((aligned(8)));
extern const gm_kmnip3ksasl_t gm_kmnip3ksasl[1] __attribute__((aligned(8)));
extern const gm_kq6te48ps2f_t gm_kq6te48ps2f[1] __attribute__((aligned(8)));
extern const gm_krlms0mdefs_t gm_krlms0mdefs[1] __attribute__((aligned(8)));
extern const gm_kukq3ep6ok2_t gm_kukq3ep6ok2[1] __attribute__((aligned(8)));
extern const uint8_t gm_s4m4ttv1faeb1[175];
extern const uint8_t gm_sa39b9bt4jpna[36];
extern const uint8_t gm_sb8airrqr74u5[73];
extern const uint8_t gm_sbol12a8gjr17[9];
extern const uint8_t gm_sbr6raqk787l2[10];
extern const uint8_t gm_sc0gdocdik6sv[7];
extern const uint8_t gm_sfvnlkgl40moh[72];
extern const uint8_t gm_shv1k5m05egbe[6];
extern const uint8_t gm_sigq4ahgd0l2a[64];
extern const uint8_t gm_sl3q52ep6aa53[2];
extern const uint8_t gm_smooaouqmm8dj[2];
extern const uint8_t gm_so4k586t2v79t[64];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcoimgd0jo62fr[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_ss7qhfi2s00na[11];
extern const gm_tmpl gm_tplfb67h0nat3pe;
extern const gm_tmpl gm_tplqtueduh1r3n9;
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
inline bool gm_eqlv5i3f25jk(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_block_of_2gjl2i1 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* stmts */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_l1;
    gm_tl874t2atnlh3 t6 = gm_l2;
    void * t7 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t4, t5, ((void *)0), t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void * gm_f_block_of_2gjl2i1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_block_of_2gjl2i1 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* stmts */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_l1;
    gm_tl874t2atnlh3 t6 = gm_l2;
    void * t7 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t4, t5, ((void *)0), t6);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
inline __attribute__((aligned(4))) void * gm_f_block_q09sn1p(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_block_q09sn1p F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    uint8_t gm_l2; /* value */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_tkn42u7na3t81 t5;
    memset(&t5, 0, sizeof t5);
    void * t6 = gm_f_block_expected_bv4ukm2((void *)NULL, cx, NULL, t2, t3, t4, t5);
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
inline __attribute__((aligned(4))) void * gm_f_block_q09sn1p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_block_q09sn1p F;
    void * gm_l0; /* cx */
    void * gm_l1; /* b */
    uint8_t gm_l2; /* value */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    uint8_t t4 = gm_l2;
    gm_tkn42u7na3t81 t5;
    memset(&t5, 0, sizeof t5);
    void * t6 = gm_f_block_expected_bv4ukm2_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4, t5);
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
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_block_typed_e7svg7n F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_b16_8 gm_l1; /* stmts */
    void * gm_l2; /* tail */
    gm_tl874t2atnlh3 gm_l3; /* span */
    GM_STACK_CHECK(&F, 228u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3 = gm_l1;
    void * t4 = gm_l2;
    gm_tl874t2atnlh3 t5 = gm_l3;
    gm_tgabaikr08mjg t6;
    GM_ST(uint32_t, (uint8_t *)&t6 + 36, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t6 + 0), t3);
    GM_ST(void *, ((uint8_t *)&t6 + 16), t4);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 24), t5);
    void * t7 = gm_f_new_dsbahke((void *)NULL, cx, NULL, &t6, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kf9so0oab5o)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tl874t2atnlh3 t8 = gm_l3;
    gm_t2utdmquh0c0o t9;
    memset(&t9, 0, sizeof t9);
    GM_ST(uint8_t, ((uint8_t *)&t9 + 0), ((uint8_t)47ULL));
    GM_ST(void *, ((uint8_t *)&t9 + 8), t7);
    void * t10 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t9, t8);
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
inline __attribute__((aligned(4))) gm_tnpifv20irnph gm_f_empty_effects_r0iv3pv(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_effects_r0iv3pv F;
    GM_STACK_CHECK_SHALLOW(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
    gm_b16_8 t3 = GM_LD(gm_b16_8, ((uint8_t *)&t2));
    gm_tnpifv20irnph t4;
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 0), t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3jt8vgk(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3jt8vgk F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3v2gjd4_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3v2gjd4_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_73v4ttb F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_92arfe8(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_92arfe8 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c3qnk0a(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_c3qnk0a F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_fa4sjvq(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_fa4sjvq F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 152)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_g3tddrb_2 F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 88)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_he774nl(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_he774nl F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ilis91k(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ilis91k F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ito0pap(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ito0pap F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_jvoelso(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_jvoelso F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_qlbp545(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_qlbp545 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_r81t436 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r9g5q6n(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_r9g5q6n F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_vj3ckdj_2 F;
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
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_error_expr_o6qt7e2 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_empty_slice_g3tddrb_2();
    gm_tl874t2atnlh3 t6 = gm_l1;
    gm_t2utdmquh0c0o t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)36ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t5);
    void * t8 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t4, &t7, t6);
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
inline __attribute__((aligned(4))) void * gm_f_error_expr_o6qt7e2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_error_expr_o6qt7e2 F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    GM_STACK_CHECK(&F, 156u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 8);
    gm_t88rcucg1b7uk t4 = gm_f_error_ki8i3k6_sso7d0d((void *)NULL, cx, NULL, t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t5 = gm_f_empty_slice_g3tddrb_2();
    gm_tl874t2atnlh3 t6 = gm_l1;
    gm_t2utdmquh0c0o t7;
    memset(&t7, 0, sizeof t7);
    GM_ST(uint8_t, ((uint8_t *)&t7 + 0), ((uint8_t)36ULL));
    GM_ST(gm_b16_8, ((uint8_t *)&t7 + 8), t5);
    void * t8 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t4, &t7, t6);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_error_ki8i3k6 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)27ULL));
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_error_ki8i3k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_error_ki8i3k6 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK(&F, 84u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    gm_tlehlk3mrhb8h t3;
    memset(&t3, 0, sizeof t3);
    GM_ST(uint8_t, ((uint8_t *)&t3 + 0), ((uint8_t)27ULL));
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t3);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_43vto3v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_43vto3v F;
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
        gm_b0_1 t16 = gm_f_regrow_s9eh08e((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 40)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 40);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_43vto3v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_43vto3v F;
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
        gm_b0_1 t16 = gm_f_regrow_s9eh08e_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 40)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 40);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 40)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463_2(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_nkql463_2 F;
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
        gm_b0_1 t16 = gm_f_regrow_h08har5_2((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 32);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_nkql463_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_nkql463_2 F;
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
        gm_b0_1 t16 = gm_f_regrow_h08har5_2_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 32)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 32);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_l13pr9s(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_l13pr9s F;
    void * gm_l0; /* c */
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lift_temps_7c6gk6l *)((&F.h)->up))->l0));
    void * t3 = gm_l0;
    void * t4 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_lift_temps_7c6gk6l *)((&F.h)->up))->l2));
    gm_b0_1 t5 = gm_f_lift_temps_7c6gk6l((void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mpnc7rc(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mpnc7rc F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4m4ttv1faeb1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(174));
    gm_b16_8 t3 = gm_f_format_rqlkk21((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplqtueduh1r3n9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_mpnc7rc_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_mpnc7rc F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s4m4ttv1faeb1));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(174));
    gm_b16_8 t3 = gm_f_format_rqlkk21_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t0uuhaljsf410 *)((uint8_t *)a0)), ((void *)&gm_tplqtueduh1r3n9), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t04dp7b(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_t04dp7b F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbol12a8gjr17));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_lo2svpj((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfb67h0nat3pe), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t04dp7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_t04dp7b F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbol12a8gjr17));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(8));
    gm_b16_8 t4 = gm_f_format_lo2svpj_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplfb67h0nat3pe), t3);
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 268, 57);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_unit_n83ttnb(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_unit_n83ttnb F;
    void * gm_l0; /* t */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* elems */
    GM_STACK_CHECK_SHALLOW(&F, 127u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l3;
    gm_tlehlk3mrhb8h gm_l4;
    {
        {
            void * t4 = gm_l0;
            gm_t88rcucg1b7uk t5 = gm_l1;
            gm_f_kind_jcnt4hm((void *)&gm_l4, t4, GM_CONV(gm_csguankko4lmhd, t5));
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)12ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_b16_8 t8 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l4) + 8));
            gm_l2 = t8;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t10 = ((t9 == ((uint64_t)0ULL)));
            gm_l3 = t10;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((uint8_t)0);
        goto gm_fret;
        gm_l3 = ((uint8_t)0);
    }
gm_lb1:;
    uint8_t t11 = gm_l3;
    F.ret = t11;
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
inline __attribute__((aligned(4))) void gm_f_list_084fcd6(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_084fcd6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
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
inline __attribute__((aligned(4))) void gm_f_list_084fcd6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_084fcd6 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_92arfe8();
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
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_58nr42v_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3v2gjd4_2();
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
inline __attribute__((aligned(4))) void gm_f_list_58nr42v_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_58nr42v_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_3v2gjd4_2();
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
inline __attribute__((aligned(4))) void gm_f_list_6l26q4a(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6l26q4a F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ilis91k();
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
inline __attribute__((aligned(4))) void gm_f_list_6l26q4a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6l26q4a F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_ilis91k();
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
inline __attribute__((aligned(4))) void gm_f_list_6oos54v(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6oos54v F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fa4sjvq();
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
inline __attribute__((aligned(4))) void gm_f_list_6oos54v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_6oos54v F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_fa4sjvq();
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
inline __attribute__((aligned(4))) void gm_f_list_af74s0q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_af74s0q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_he774nl();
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
inline __attribute__((aligned(4))) void gm_f_list_af74s0q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_af74s0q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_he774nl();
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj_2();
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
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ir0h3tc_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_vj3ckdj_2();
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
inline __attribute__((aligned(4))) void gm_f_list_p0pjtrh(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p0pjtrh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qlbp545();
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
inline __attribute__((aligned(4))) void gm_f_list_p0pjtrh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p0pjtrh F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_qlbp545();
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
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ttksl9g F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r9g5q6n();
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
inline __attribute__((aligned(4))) void gm_f_list_ttksl9g_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ttksl9g F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r9g5q6n();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb_2();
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
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_vp1djv1_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_g3tddrb_2();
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
inline __attribute__((aligned(4))) void * gm_f_local_0mqb060(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_local_0mqb060 F;
    uint32_t gm_l0; /* id */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    GM_STACK_CHECK(&F, 116u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t88rcucg1b7uk t2 = gm_l1;
    uint32_t t3 = gm_l0;
    gm_tl874t2atnlh3 t4 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&((struct gm_fr_enumerate_loop_5f6m89f *)((&F.h)->up))->l12));
    gm_t2utdmquh0c0o t5;
    memset(&t5, 0, sizeof t5);
    GM_ST(uint8_t, ((uint8_t *)&t5 + 0), ((uint8_t)15ULL));
    GM_ST(uint32_t, ((uint8_t *)&t5 + 8), t3);
    void * t6 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t2, &t5, t4);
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
    void * t6 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kj45892ulfh)));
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
    void * t6 = gm_f_new_ve8bb01_2_sso7d0d((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kj45892ulfh)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_dt2bd2s(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_dt2bd2s F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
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
        memset(&(*(gm_tqetrgo0q24b5 *)gm_out), 0, sizeof (*(gm_tqetrgo0q24b5 *)gm_out));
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
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 40), 40);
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
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 40)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_trqfvmjtt4sij t27 = GM_LD(gm_trqfvmjtt4sij, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out) + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out)), t27);
        ((uint8_t *)&(*(gm_tqetrgo0q24b5 *)gm_out))[40] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_ruvva9t(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_ruvva9t F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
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
        memset(&(*(gm_te5gbhu3us3k4 *)gm_out), 0, sizeof (*(gm_te5gbhu3us3k4 *)gm_out));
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
        memmove(((uint8_t *)&F.l2), (((uint8_t *)t7) + (uintptr_t)t13 * 48), 48);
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
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 48)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_t8enl5g7b22jb t27 = GM_LD(gm_t8enl5g7b22jb, ((uint8_t *)&F.l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out) + 52, 0);
        GM_ST(gm_t8enl5g7b22jb, ((uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out)), t27);
        ((uint8_t *)&(*(gm_te5gbhu3us3k4 *)gm_out))[48] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_pop_scope_g5j7o4e(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_scope_g5j7o4e F;
    void * gm_l0; /* cx */
    gm_t66j1im9ip128 gm_l1; /* m */
    GM_STACK_CHECK_SHALLOW(&F, 201u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_td8hfgklo8dil gm_l2;
    void * t4 = gm_l0;
    void * t5 = (void *)(((uint8_t *)t4) + 400);
    gm_tqetrgo0q24b5 t6;
    gm_f_pop_dt2bd2s((void *)&t6, t5);
    void * t7 = gm_l0;
    void * t8 = (void *)(((uint8_t *)t7) + 880);
    gm_t9805qtonbsag t9 = gm_f_pop_570g79n(t8);
    {
        {
            {
                void * t10 = gm_l0;
                void * t11 = (void *)(((uint8_t *)t10) + 920);
                gm_f_pop_suovrtr((void *)&gm_l2, t11);
            }
            uint8_t t12 = (uint8_t)((((uint8_t *)&gm_l2))[32] != 0);
            if (!t12) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&gm_l1), ((uint8_t *)&gm_l2), 32);
            }
            {
                void * t13 = gm_l0;
                void * t14 = GM_LD(void *, (((uint8_t *)t13) + 384));
                gm_f_restore_scope_edqq1v8(t14, &(*(gm_t66j1im9ip128 *)((uint8_t *)&gm_l1)));
            }
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) __attribute__((always_inline)) inline void gm_f_pop_suovrtr(void *gm_out, void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_pop_suovrtr F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    gm_t66j1im9ip128 gm_l2; /* x */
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
        memset(&(*(gm_td8hfgklo8dil *)gm_out), 0, sizeof (*(gm_td8hfgklo8dil *)gm_out));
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
        memmove(((uint8_t *)&gm_l2), (((uint8_t *)t7) + (uintptr_t)t13 * 32), 32);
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
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t16 + (uintptr_t)((uint64_t)0ULL) * 32)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    GM_ST(gm_b16_8, ((uint8_t *)t14), t26);
    {
        gm_t66j1im9ip128 t27 = GM_LD(gm_t66j1im9ip128, ((uint8_t *)&gm_l2));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out) + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out) + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out) + 36, 0);
        GM_ST(gm_t66j1im9ip128, ((uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out)), t27);
        ((uint8_t *)&(*(gm_td8hfgklo8dil *)gm_out))[32] = 1;
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1) {
    struct gm_fr_push_0mk7udh F;
    void * gm_l0; /* l */
    gm_tl874t2atnlh3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_r81t436();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_v0p8ic9_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tl874t2atnlh3 t15 = gm_l1;
    GM_ST(gm_tl874t2atnlh3, (((uint8_t *)t13) + (uintptr_t)t14 * 12), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bpovr2k_2 F;
    void * gm_l0; /* l */
    gm_tbbqefuhv2r8h gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3v2gjd4_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h9tbucc_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bpovr2k_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bpovr2k_2 F;
    void * gm_l0; /* l */
    gm_tbbqefuhv2r8h gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3v2gjd4_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h9tbucc_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bu0mlkm(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bu0mlkm F;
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
        gm_b16_8 t9 = gm_f_empty_slice_c3qnk0a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8l7j2k6((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_bu0mlkm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_bu0mlkm F;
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
        gm_b16_8 t9 = gm_f_empty_slice_c3qnk0a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_8l7j2k6_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d1r4h19 F;
    void * gm_l0; /* l */
    gm_tiilmfd16v3fc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_92arfe8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_m244brh((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d1r4h19_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d1r4h19 F;
    void * gm_l0; /* l */
    gm_tiilmfd16v3fc gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_92arfe8();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_m244brh_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud_2 F;
    void * gm_l0; /* l */
    gm_trcmmd12cefb1 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)&gm_l1), 32);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d6c76ud_2 F;
    void * gm_l0; /* l */
    gm_trcmmd12cefb1 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_vj3ckdj_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h08har5_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)&gm_l1), 32);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 88), ((uint8_t *)&F.l1), 88);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_d943vgp_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_g3tddrb_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_61fb705_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 88), ((uint8_t *)&F.l1), 88);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 88)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f5fsh94(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_f5fsh94 F;
    void * gm_l0; /* l */
    gm_t4lnf71mruqpt gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_qlbp545();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_sqitcho((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)&gm_l1), 32);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_f5fsh94_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_f5fsh94 F;
    void * gm_l0; /* l */
    gm_t4lnf71mruqpt gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_qlbp545();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_sqitcho_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 32), ((uint8_t *)&gm_l1), 32);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 32)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jd7smj6(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_jd7smj6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_jvoelso();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_kqobl40((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)a1), 48);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jd7smj6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_jd7smj6 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_jvoelso();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_kqobl40_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 48), ((uint8_t *)a1), 48);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jis5lhu(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_jis5lhu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fa4sjvq();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_08uc6h5((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 152), ((uint8_t *)&F.l1), 152);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 152)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_jis5lhu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_jis5lhu F;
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
        gm_b16_8 t9 = gm_f_empty_slice_fa4sjvq();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_08uc6h5_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 152), ((uint8_t *)&F.l1), 152);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 152)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l74t9rq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l74t9rq F;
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
        gm_b16_8 t9 = gm_f_empty_slice_r9g5q6n();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_t5pgl2t((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 120), ((uint8_t *)&F.l1), 120);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_l74t9rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_l74t9rq F;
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
        gm_b16_8 t9 = gm_f_empty_slice_r9g5q6n();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_t5pgl2t_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 120), ((uint8_t *)&F.l1), 120);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 120)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o8u01sh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_he774nl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7sj41hq((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_o8u01sh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_o8u01sh F;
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
        gm_b16_8 t9 = gm_f_empty_slice_he774nl();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_7sj41hq_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1) {
    struct gm_fr_push_ucgmlo2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_73v4ttb();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_k4j2gj3_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_08uc6h5(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_08uc6h5 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)152ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_08uc6h5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_08uc6h5 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)152ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_61fb705_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)88ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7sj41hq F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_7sj41hq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_7sj41hq F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)56ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8l7j2k6(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8l7j2k6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_8l7j2k6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_8l7j2k6 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h08har5_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h9tbucc_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h9tbucc_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h9tbucc_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_k4j2gj3 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kqobl40(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_kqobl40 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_kqobl40_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_kqobl40 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_m244brh F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_m244brh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_m244brh F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sqitcho(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_sqitcho F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_sqitcho_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_sqitcho F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)32ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t5pgl2t(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_t5pgl2t F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)120ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_t5pgl2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_t5pgl2t F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)120ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_v0p8ic9 F;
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
inline __attribute__((aligned(4))) void gm_f_restore_scope_edqq1v8(void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_restore_scope_edqq1v8 F;
    void * gm_l0; /* s */
    gm_t66j1im9ip128 gm_l1; /* mark */
    GM_STACK_CHECK_SHALLOW(&F, 136u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 1744);
    uint64_t t4 = GM_LD(uint64_t, ((uint8_t *)a1));
    gm_f_truncate_7r782uc(t3, t4);
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 1784);
    uint64_t t7 = GM_LD(uint64_t, (((uint8_t *)a1) + 8));
    gm_f_truncate_daelje0(t6, t7);
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 1864);
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)a1) + 16));
    gm_f_truncate_dsb08pk(t9, t10);
    void * t11 = gm_l0;
    void * t12 = (void *)(((uint8_t *)t11) + 1824);
    uint64_t t13 = GM_LD(uint64_t, (((uint8_t *)a1) + 24));
    gm_f_truncate_upeumbt(t12, t13);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_temp_ilbvj8q F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shv1k5m05egbe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tl874t2atnlh3 t5 = gm_l2;
    uint32_t t6 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1), t5);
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
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2) {
    struct gm_fr_temp_ilbvj8q F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_tl874t2atnlh3 gm_l2; /* span */
    GM_STACK_CHECK(&F, 76u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shv1k5m05egbe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(5));
    gm_t88rcucg1b7uk t4 = gm_l1;
    gm_tl874t2atnlh3 t5 = gm_l2;
    uint32_t t6 = gm_f_new_local_003h9es_sso7d0d((void *)NULL, cx, NULL, t2, t3, t4, ((uint8_t)1), t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_trim_fdrfe6i(gm_b16_8 a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_trim_fdrfe6i F;
    gm_b16_8 gm_l0; /* s */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_b16_8 t2 = gm_l0;
    gm_b16_8 t3 = gm_f_trim_start_179crak(t2);
    gm_b16_8 t4 = gm_f_trim_end_6sjv6rg(t3);
    F.ret = t4;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_truncate_7r782uc(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_7r782uc F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_daelje0(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_daelje0 F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_dsb08pk(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_dsb08pk F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 24)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_ua7l21h(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_ua7l21h F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 40)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_truncate_upeumbt(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_truncate_upeumbt F;
    void * gm_l0; /* l */
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK_SHALLOW(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, (((uint8_t *)t3) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)t7));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
        uint64_t t10 = gm_l1;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_srcrgc9bkquf6nr, 140, 36);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 128)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        GM_ST(gm_b16_8, ((uint8_t *)t6), t14);
    }
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_unit_2age34u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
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
    gm_t88rcucg1b7uk t9 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t8);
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
inline __attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_usize_ty_qnrd30f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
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
    gm_t88rcucg1b7uk t4 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t2, &t3);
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2;
    gm_f_new_20tfatq((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t2);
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
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_zero_s25l990 F;
    GM_STACK_CHECK(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2;
    gm_f_new_20tfatq_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t2);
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
__attribute__((aligned(4))) void * gm_f_enumerate_loop_5f6m89f(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4) {
    struct gm_fr_enumerate_loop_5f6m89f F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    void * gm_l2; /* call */
    gm_b16_8 gm_l3; /* bound */
    gm_t88rcucg1b7uk gm_l4; /* elem */
    gm_b16_8 gm_l6; /* args */
    uint32_t gm_l7; /* fid */
    void * gm_l8; /* sig */
    void * gm_l9; /* tys */
    gm_t88rcucg1b7uk gm_l10; /* sty */
    gm_t88rcucg1b7uk gm_l11; /* x_ty */
    gm_t88rcucg1b7uk gm_l13; /* usize_t */
    uint32_t gm_l14; /* s */
    uint32_t gm_l15; /* i */
    gm_closure gm_l16; /* local */
    void * gm_l18; /* item */
    void * gm_l19; /* lp */
    GM_STACK_CHECK(&F, 1810u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l21;
    void * gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    void * gm_l25;
    gm_tlehlk3mrhb8h gm_l26;
    {
        {
            void * t8 = gm_l2;
            uint8_t t9 = GM_LD(uint8_t, ((((uint8_t *)t8) + 8) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)35ULL));
            if (!t10) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l5), ((((uint8_t *)t8) + 8) + 8), 40);
            gm_b16_8 t11 = GM_LD(gm_b16_8, (((((uint8_t *)t8) + 8) + 8) + 40));
            gm_l6 = t11;
            {
                {
                    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                    uint8_t t13 = (uint8_t)(t12 == ((uint8_t)0ULL));
                    if (!t13) {
                        goto gm_lb4;
                    }
                    uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 8));
                    gm_l7 = t14;
                    void * t15 = gm_l0;
                    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
                    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 440));
                    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 440) + 8));
                    uint32_t t19 = gm_l7;
                    if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srcoimgd0jo62fr, 123, 13);
                    void * t20 = (void *)(((uint8_t *)t17) + (uintptr_t)t19 * 200);
                    gm_l8 = t20;
                    void * t21 = gm_l8;
                    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)t21));
                    gm_b16_8 t23;
                    GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sbr6raqk787l2));
                    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(9));
                    uint8_t t24 = (!gm_eq0iqiubfm7e(((uint8_t *)&t22), ((uint8_t *)&t23)));
                    if (t24) {
                        gm_l24 = ((uint8_t)1);
                    } else {
                        void * t25 = gm_l0;
                        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
                        void * t27 = GM_LD(void *, ((uint8_t *)t26));
                        void * t28 = GM_LD(void *, (((uint8_t *)t27) + 200));
                        uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 200) + 8));
                        void * t30 = gm_l8;
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 32));
                        if ((uintptr_t)t31 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t31, t29, gm_srcoimgd0jo62fr, 124, 43);
                        uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t28) + (uintptr_t)t31 * 184) + 112));
                        uint8_t t33 = (uint8_t)!t32;
                        gm_l24 = t33;
                    }
                    uint8_t t34 = gm_l24;
                    if (t34) {
                        gm_l23 = ((uint8_t)1);
                    } else {
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t36 = (!(t35 == ((uint64_t)1ULL)));
                        gm_l23 = t36;
                    }
                    uint8_t t37 = gm_l23;
                    if (t37) {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    void * t38 = gm_l0;
                    void * t39 = GM_LD(void *, (((uint8_t *)t38) + 384));
                    void * t40 = (void *)(((uint8_t *)t39) + 8);
                    gm_l9 = t40;
                    void * t41 = gm_l0;
                    void * t42 = (void *)(((uint8_t *)t41) + 440);
                    void * t43 = gm_l0;
                    void * t44 = GM_LD(void *, (((uint8_t *)t43) + 384));
                    void * t45 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t46, gm_srcoimgd0jo62fr, 126, 35);
                    gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t45) + (uintptr_t)((uint64_t)0ULL) * 88));
                    gm_t88rcucg1b7uk t48 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t42, t44, t47);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t48;
                    {
                        {
                            {
                                void * t49 = gm_l9;
                                gm_t88rcucg1b7uk t50 = gm_l10;
                                gm_f_kind_jcnt4hm((void *)&gm_l26, t49, GM_CONV(gm_csguankko4lmhd, t50));
                            }
                            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)10ULL));
                            if (!t52) {
                                goto gm_lb6;
                            }
                            gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l26) + 8) + 4));
                            gm_l11 = t53;
                            void * t54 = gm_l1;
                            gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t54) + 104));
                            F.l12 = t55;
                            void * t56 = gm_l9;
                            gm_t88rcucg1b7uk t57 = gm_f_usize_ty_qnrd30f((void *)NULL, cx, NULL, t56);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l13 = t57;
                            void * t58 = gm_l0;
                            gm_t88rcucg1b7uk t59 = gm_l10;
                            gm_tl874t2atnlh3 t60 = F.l12;
                            uint32_t t61 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t58, t59, t60);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l14 = t61;
                            void * t62 = gm_l0;
                            gm_t88rcucg1b7uk t63 = gm_l13;
                            gm_tl874t2atnlh3 t64 = F.l12;
                            uint32_t t65 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t62, t63, t64);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l15 = t65;
                            gm_closure t66 = ((gm_closure){(void *)gm_f_local_0mqb060, (void *)&F.h, cx});
                            gm_l16 = t66;
                            {
                                gm_trqfvmjtt4sij t67;
                                gm_f_list_vp1djv1_2((void *)&t67, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l17 = t67;
                            }
                            {
                                void * t68 = (void *)((uint8_t *)&F.l17);
                                gm_closure t69 = gm_l16;
                                uint32_t t70 = gm_l15;
                                gm_t88rcucg1b7uk t71 = gm_l13;
                                gm_closure t72 = t69;
                                gm_node *ccx73 = t72.cx;
                                gm_node cn74; { gm_node *f = gm_find(cx, 587034433); if (f) { cn74 = *f; cn74.next = ccx73; ccx73 = &cn74; } }
                                void * t75 = t72.code;
                                void * t76;
                                if (GM_PTR_TAGGED(t75)) {
                                    t76 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t75))(t70, GM_CONV(gm_csguankko4lmhd, t71));
                                } else {
                                    t76 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t75)(t72.env, ccx73, NULL, t70, t71);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t77 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t68, &(*(gm_tu9od693vb52r *)((uint8_t *)t76)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t78 = (void *)((uint8_t *)&F.l17);
                                gm_t88rcucg1b7uk t79 = gm_l11;
                                gm_closure t80 = gm_l16;
                                uint32_t t81 = gm_l14;
                                gm_t88rcucg1b7uk t82 = gm_l10;
                                gm_closure t83 = t80;
                                gm_node *ccx84 = t83.cx;
                                gm_node cn85; { gm_node *f = gm_find(cx, 587034433); if (f) { cn85 = *f; cn85.next = ccx84; ccx84 = &cn85; } }
                                void * t86 = t83.code;
                                void * t87;
                                if (GM_PTR_TAGGED(t86)) {
                                    t87 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t86))(t81, GM_CONV(gm_csguankko4lmhd, t82));
                                } else {
                                    t87 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t86)(t83.env, ccx84, NULL, t81, t82);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_closure t88 = gm_l16;
                                uint32_t t89 = gm_l15;
                                gm_t88rcucg1b7uk t90 = gm_l13;
                                gm_closure t91 = t88;
                                gm_node *ccx92 = t91.cx;
                                gm_node cn93; { gm_node *f = gm_find(cx, 587034433); if (f) { cn93 = *f; cn93.next = ccx92; ccx92 = &cn93; } }
                                void * t94 = t91.code;
                                void * t95;
                                if (GM_PTR_TAGGED(t94)) {
                                    t95 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t94))(t89, GM_CONV(gm_csguankko4lmhd, t90));
                                } else {
                                    t95 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t94)(t91.env, ccx92, NULL, t89, t90);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tlcl4u558l6p5 t96;
                                GM_ST(uint8_t, (uint8_t *)&t96 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t96 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t96 + 20, 0);
                                GM_ST(void *, ((uint8_t *)&t96 + 0), t87);
                                GM_ST(void *, ((uint8_t *)&t96 + 8), t95);
                                GM_ST(uint8_t, ((uint8_t *)&t96 + 16), ((uint8_t)0));
                                gm_tl874t2atnlh3 t97 = F.l12;
                                gm_t2utdmquh0c0o t98;
                                memset(&t98, 0, sizeof t98);
                                GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)20ULL));
                                GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t98 + 8), t96);
                                void * t99 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t79, &t98, t97);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t100 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t78, &(*(gm_tu9od693vb52r *)((uint8_t *)t99)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                gm_t88rcucg1b7uk t101 = gm_l4;
                                gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                                gm_tl874t2atnlh3 t103 = F.l12;
                                gm_t2utdmquh0c0o t104;
                                memset(&t104, 0, sizeof t104);
                                GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)36ULL));
                                GM_ST(gm_b16_8, ((uint8_t *)&t104 + 8), t102);
                                void * t105 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t101, &t104, t103);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l18 = t105;
                            }
                            {
                                void * t106 = gm_l0;
                                void * t107 = gm_l1;
                                gm_t88rcucg1b7uk t108 = gm_l4;
                                uint32_t t109 = gm_l15;
                                gm_t88rcucg1b7uk t110 = gm_l13;
                                gm_t88rcucg1b7uk t111 = gm_l13;
                                gm_closure t112 = gm_l16;
                                uint32_t t113 = gm_l14;
                                gm_t88rcucg1b7uk t114 = gm_l10;
                                gm_closure t115 = t112;
                                gm_node *ccx116 = t115.cx;
                                gm_node cn117; { gm_node *f = gm_find(cx, 587034433); if (f) { cn117 = *f; cn117.next = ccx116; ccx116 = &cn117; } }
                                void * t118 = t115.code;
                                void * t119;
                                if (GM_PTR_TAGGED(t118)) {
                                    t119 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t118))(t113, GM_CONV(gm_csguankko4lmhd, t114));
                                } else {
                                    t119 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t118)(t115.env, ccx116, NULL, t113, t114);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t120 = F.l12;
                                gm_t2utdmquh0c0o t121;
                                memset(&t121, 0, sizeof t121);
                                GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)22ULL));
                                GM_ST(void *, ((uint8_t *)&t121 + 8), t119);
                                void * t122 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t111, &t121, t120);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t123 = gm_l18;
                                void * t124 = gm_f_counting_loop_s4u2ugd((void *)NULL, cx, NULL, t106, t107, t108, t109, t110, t122, t123);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l19 = t124;
                            }
                            {
                                gm_trqfvmjtt4sij t125;
                                gm_f_list_ir0h3tc_2((void *)&t125, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l20 = t125;
                            }
                            void * t126 = (void *)((uint8_t *)&F.l20);
                            gm_b16_8 t127 = gm_l3;
                            gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
                            gm_b0_1 t129 = gm_f_extend_nkql463_2((void *)NULL, cx, NULL, t126, t128);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t130 = (void *)((uint8_t *)&F.l20);
                                uint32_t t131 = gm_l14;
                                void * t132 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t133)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t133, gm_srcoimgd0jo62fr, 140, 25);
                                void * t134 = (void *)(((uint8_t *)t132) + (uintptr_t)((uint64_t)0ULL) * 88);
                                gm_ttggq7ng4kp3p t135;
                                GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t135 + 0), t131);
                                GM_ST(void *, ((uint8_t *)&t135 + 8), t134);
                                gm_trcmmd12cefb1 t136;
                                GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t136 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t136 + 8), t135);
                                gm_b0_1 t137 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t130, &t136);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t138 = (void *)((uint8_t *)&F.l20);
                                uint32_t t139 = gm_l15;
                                gm_t88rcucg1b7uk t140 = gm_l13;
                                gm_tbil905j7kv47 t141;
                                gm_f_zero_s25l990((void *)&t141, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t142 = F.l12;
                                gm_t2utdmquh0c0o t143;
                                GM_ST(uint8_t, (uint8_t *)&t143 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t143 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t143 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t143 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t143 + 8), t141);
                                void * t144 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t140, &t143, t142);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_ttggq7ng4kp3p t145;
                                GM_ST(uint32_t, (uint8_t *)&t145 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t145 + 0), t139);
                                GM_ST(void *, ((uint8_t *)&t145 + 8), t144);
                                gm_trcmmd12cefb1 t146;
                                GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t146 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t146 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t146 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t146 + 8), t145);
                                gm_b0_1 t147 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t138, &t146);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t148 = (void *)((uint8_t *)&F.l20);
                                void * t149 = gm_l19;
                                gm_trcmmd12cefb1 t150;
                                GM_ST(uint8_t, (uint8_t *)&t150 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t150 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t150 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t150 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&t150 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t150 + 0), ((uint8_t)4ULL));
                                GM_ST(void *, ((uint8_t *)&t150 + 8), t149);
                                gm_b0_1 t151 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t148, &t150);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t152 = gm_l0;
                            void * t153 = GM_LD(void *, (((uint8_t *)t152) + 384));
                            gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                            gm_tl874t2atnlh3 t155 = F.l12;
                            void * t156 = gm_f_block_of_2gjl2i1((void *)NULL, cx, NULL, t153, t154, t155);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l25 = t156;
                            goto gm_lb5;
                        }
gm_lb6:;
                        F.ret = ((void *)0);
                        goto gm_fret;
                        gm_l25 = ((void *)0);
                    }
gm_lb5:;
                    void * t157 = gm_l25;
                    gm_l22 = t157;
                    goto gm_lb3;
                }
gm_lb4:;
                F.ret = ((void *)0);
                goto gm_fret;
                gm_l22 = ((void *)0);
            }
gm_lb3:;
            void * t158 = gm_l22;
            gm_l21 = t158;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((void *)0);
        goto gm_fret;
        gm_l21 = ((void *)0);
    }
gm_lb1:;
    void * t159 = gm_l21;
    F.ret = t159;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_enumerate_loop_5f6m89f_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_b16_8 a3, gm_t88rcucg1b7uk a4) {
    struct gm_fr_enumerate_loop_5f6m89f F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    void * gm_l2; /* call */
    gm_b16_8 gm_l3; /* bound */
    gm_t88rcucg1b7uk gm_l4; /* elem */
    gm_b16_8 gm_l6; /* args */
    uint32_t gm_l7; /* fid */
    void * gm_l8; /* sig */
    void * gm_l9; /* tys */
    gm_t88rcucg1b7uk gm_l10; /* sty */
    gm_t88rcucg1b7uk gm_l11; /* x_ty */
    gm_t88rcucg1b7uk gm_l13; /* usize_t */
    uint32_t gm_l14; /* s */
    uint32_t gm_l15; /* i */
    gm_closure gm_l16; /* local */
    void * gm_l18; /* item */
    void * gm_l19; /* lp */
    GM_STACK_CHECK(&F, 1810u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l21;
    void * gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    void * gm_l25;
    gm_tlehlk3mrhb8h gm_l26;
    {
        {
            void * t8 = gm_l2;
            uint8_t t9 = GM_LD(uint8_t, ((((uint8_t *)t8) + 8) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)35ULL));
            if (!t10) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&F.l5), ((((uint8_t *)t8) + 8) + 8), 40);
            gm_b16_8 t11 = GM_LD(gm_b16_8, (((((uint8_t *)t8) + 8) + 8) + 40));
            gm_l6 = t11;
            {
                {
                    uint8_t t12 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                    uint8_t t13 = (uint8_t)(t12 == ((uint8_t)0ULL));
                    if (!t13) {
                        goto gm_lb4;
                    }
                    uint32_t t14 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 8));
                    gm_l7 = t14;
                    void * t15 = gm_l0;
                    void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
                    void * t17 = GM_LD(void *, (((uint8_t *)t16) + 440));
                    uint64_t t18 = GM_LD(uint64_t, ((((uint8_t *)t16) + 440) + 8));
                    uint32_t t19 = gm_l7;
                    if ((uintptr_t)t19 >= (uintptr_t)(t18)) gm_trap_index((uintptr_t)t19, t18, gm_srcoimgd0jo62fr, 123, 13);
                    void * t20 = (void *)(((uint8_t *)t17) + (uintptr_t)t19 * 200);
                    gm_l8 = t20;
                    void * t21 = gm_l8;
                    gm_b16_8 t22 = GM_LD(gm_b16_8, ((uint8_t *)t21));
                    gm_b16_8 t23;
                    GM_ST(void *, (uint8_t *)&t23, (void *)(gm_sbr6raqk787l2));
                    GM_ST(uintptr_t, (uint8_t *)&t23 + 8, (uintptr_t)(9));
                    uint8_t t24 = (!gm_eq0iqiubfm7e(((uint8_t *)&t22), ((uint8_t *)&t23)));
                    if (t24) {
                        gm_l24 = ((uint8_t)1);
                    } else {
                        void * t25 = gm_l0;
                        void * t26 = GM_LD(void *, (((uint8_t *)t25) + 384));
                        void * t27 = GM_LD(void *, ((uint8_t *)t26));
                        void * t28 = GM_LD(void *, (((uint8_t *)t27) + 200));
                        uint64_t t29 = GM_LD(uint64_t, ((((uint8_t *)t27) + 200) + 8));
                        void * t30 = gm_l8;
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)t30) + 32));
                        if ((uintptr_t)t31 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t31, t29, gm_srcoimgd0jo62fr, 124, 43);
                        uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t28) + (uintptr_t)t31 * 184) + 112));
                        uint8_t t33 = (uint8_t)!t32;
                        gm_l24 = t33;
                    }
                    uint8_t t34 = gm_l24;
                    if (t34) {
                        gm_l23 = ((uint8_t)1);
                    } else {
                        uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t36 = (!(t35 == ((uint64_t)1ULL)));
                        gm_l23 = t36;
                    }
                    uint8_t t37 = gm_l23;
                    if (t37) {
                        F.ret = ((void *)0);
                        goto gm_fret;
                    }
                    void * t38 = gm_l0;
                    void * t39 = GM_LD(void *, (((uint8_t *)t38) + 384));
                    void * t40 = (void *)(((uint8_t *)t39) + 8);
                    gm_l9 = t40;
                    void * t41 = gm_l0;
                    void * t42 = (void *)(((uint8_t *)t41) + 440);
                    void * t43 = gm_l0;
                    void * t44 = GM_LD(void *, (((uint8_t *)t43) + 384));
                    void * t45 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t46)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t46, gm_srcoimgd0jo62fr, 126, 35);
                    gm_t88rcucg1b7uk t47 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t45) + (uintptr_t)((uint64_t)0ULL) * 88));
                    gm_t88rcucg1b7uk t48 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t42, t44, t47);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t48;
                    {
                        {
                            {
                                void * t49 = gm_l9;
                                gm_t88rcucg1b7uk t50 = gm_l10;
                                gm_f_kind_jcnt4hm((void *)&gm_l26, t49, GM_CONV(gm_csguankko4lmhd, t50));
                            }
                            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)10ULL));
                            if (!t52) {
                                goto gm_lb6;
                            }
                            gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l26) + 8) + 4));
                            gm_l11 = t53;
                            void * t54 = gm_l1;
                            gm_tl874t2atnlh3 t55 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t54) + 104));
                            F.l12 = t55;
                            void * t56 = gm_l9;
                            gm_t88rcucg1b7uk t57 = gm_f_usize_ty_qnrd30f_sso7d0d((void *)NULL, cx, NULL, t56);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l13 = t57;
                            void * t58 = gm_l0;
                            gm_t88rcucg1b7uk t59 = gm_l10;
                            gm_tl874t2atnlh3 t60 = F.l12;
                            uint32_t t61 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t58, t59, t60);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l14 = t61;
                            void * t62 = gm_l0;
                            gm_t88rcucg1b7uk t63 = gm_l13;
                            gm_tl874t2atnlh3 t64 = F.l12;
                            uint32_t t65 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t62, t63, t64);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l15 = t65;
                            gm_closure t66 = ((gm_closure){(void *)gm_f_local_0mqb060, (void *)&F.h, cx});
                            gm_l16 = t66;
                            {
                                gm_trqfvmjtt4sij t67;
                                gm_f_list_vp1djv1_2_sso7d0d((void *)&t67, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l17 = t67;
                            }
                            {
                                void * t68 = (void *)((uint8_t *)&F.l17);
                                gm_closure t69 = gm_l16;
                                uint32_t t70 = gm_l15;
                                gm_t88rcucg1b7uk t71 = gm_l13;
                                gm_closure t72 = t69;
                                gm_node *ccx73 = t72.cx;
                                gm_node cn74; { gm_node *f = gm_find(cx, 587034433); if (f) { cn74 = *f; cn74.next = ccx73; ccx73 = &cn74; } }
                                void * t75 = t72.code;
                                void * t76;
                                if (GM_PTR_TAGGED(t75)) {
                                    t76 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t75))(t70, GM_CONV(gm_csguankko4lmhd, t71));
                                } else {
                                    t76 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t75)(t72.env, ccx73, NULL, t70, t71);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t77 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t68, &(*(gm_tu9od693vb52r *)((uint8_t *)t76)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t78 = (void *)((uint8_t *)&F.l17);
                                gm_t88rcucg1b7uk t79 = gm_l11;
                                gm_closure t80 = gm_l16;
                                uint32_t t81 = gm_l14;
                                gm_t88rcucg1b7uk t82 = gm_l10;
                                gm_closure t83 = t80;
                                gm_node *ccx84 = t83.cx;
                                gm_node cn85; { gm_node *f = gm_find(cx, 587034433); if (f) { cn85 = *f; cn85.next = ccx84; ccx84 = &cn85; } }
                                void * t86 = t83.code;
                                void * t87;
                                if (GM_PTR_TAGGED(t86)) {
                                    t87 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t86))(t81, GM_CONV(gm_csguankko4lmhd, t82));
                                } else {
                                    t87 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t86)(t83.env, ccx84, NULL, t81, t82);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_closure t88 = gm_l16;
                                uint32_t t89 = gm_l15;
                                gm_t88rcucg1b7uk t90 = gm_l13;
                                gm_closure t91 = t88;
                                gm_node *ccx92 = t91.cx;
                                gm_node cn93; { gm_node *f = gm_find(cx, 587034433); if (f) { cn93 = *f; cn93.next = ccx92; ccx92 = &cn93; } }
                                void * t94 = t91.code;
                                void * t95;
                                if (GM_PTR_TAGGED(t94)) {
                                    t95 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t94))(t89, GM_CONV(gm_csguankko4lmhd, t90));
                                } else {
                                    t95 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t94)(t91.env, ccx92, NULL, t89, t90);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tlcl4u558l6p5 t96;
                                GM_ST(uint8_t, (uint8_t *)&t96 + 17, 0);
                                GM_ST(uint16_t, (uint8_t *)&t96 + 18, 0);
                                GM_ST(uint32_t, (uint8_t *)&t96 + 20, 0);
                                GM_ST(void *, ((uint8_t *)&t96 + 0), t87);
                                GM_ST(void *, ((uint8_t *)&t96 + 8), t95);
                                GM_ST(uint8_t, ((uint8_t *)&t96 + 16), ((uint8_t)0));
                                gm_tl874t2atnlh3 t97 = F.l12;
                                gm_t2utdmquh0c0o t98;
                                memset(&t98, 0, sizeof t98);
                                GM_ST(uint8_t, ((uint8_t *)&t98 + 0), ((uint8_t)20ULL));
                                GM_ST(gm_tlcl4u558l6p5, ((uint8_t *)&t98 + 8), t96);
                                void * t99 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t79, &t98, t97);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t100 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t78, &(*(gm_tu9od693vb52r *)((uint8_t *)t99)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                gm_t88rcucg1b7uk t101 = gm_l4;
                                gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                                gm_tl874t2atnlh3 t103 = F.l12;
                                gm_t2utdmquh0c0o t104;
                                memset(&t104, 0, sizeof t104);
                                GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)36ULL));
                                GM_ST(gm_b16_8, ((uint8_t *)&t104 + 8), t102);
                                void * t105 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t101, &t104, t103);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l18 = t105;
                            }
                            {
                                void * t106 = gm_l0;
                                void * t107 = gm_l1;
                                gm_t88rcucg1b7uk t108 = gm_l4;
                                uint32_t t109 = gm_l15;
                                gm_t88rcucg1b7uk t110 = gm_l13;
                                gm_t88rcucg1b7uk t111 = gm_l13;
                                gm_closure t112 = gm_l16;
                                uint32_t t113 = gm_l14;
                                gm_t88rcucg1b7uk t114 = gm_l10;
                                gm_closure t115 = t112;
                                gm_node *ccx116 = t115.cx;
                                gm_node cn117; { gm_node *f = gm_find(cx, 587034433); if (f) { cn117 = *f; cn117.next = ccx116; ccx116 = &cn117; } }
                                void * t118 = t115.code;
                                void * t119;
                                if (GM_PTR_TAGGED(t118)) {
                                    t119 = ((void * (*)(uint32_t, gm_csguankko4lmhd))GM_PTR_UNTAG(t118))(t113, GM_CONV(gm_csguankko4lmhd, t114));
                                } else {
                                    t119 = ((void * (*)(void *, gm_node *, gm_node *, uint32_t, gm_t88rcucg1b7uk))t118)(t115.env, ccx116, NULL, t113, t114);
                                }
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t120 = F.l12;
                                gm_t2utdmquh0c0o t121;
                                memset(&t121, 0, sizeof t121);
                                GM_ST(uint8_t, ((uint8_t *)&t121 + 0), ((uint8_t)22ULL));
                                GM_ST(void *, ((uint8_t *)&t121 + 8), t119);
                                void * t122 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t111, &t121, t120);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t123 = gm_l18;
                                void * t124 = gm_f_counting_loop_s4u2ugd_sso7d0d((void *)NULL, cx, NULL, t106, t107, t108, t109, t110, t122, t123);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l19 = t124;
                            }
                            {
                                gm_trqfvmjtt4sij t125;
                                gm_f_list_ir0h3tc_2_sso7d0d((void *)&t125, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l20 = t125;
                            }
                            void * t126 = (void *)((uint8_t *)&F.l20);
                            gm_b16_8 t127 = gm_l3;
                            gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
                            gm_b0_1 t129 = gm_f_extend_nkql463_2_sso7d0d((void *)NULL, cx, NULL, t126, t128);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t130 = (void *)((uint8_t *)&F.l20);
                                uint32_t t131 = gm_l14;
                                void * t132 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                uint64_t t133 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t133)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t133, gm_srcoimgd0jo62fr, 140, 25);
                                void * t134 = (void *)(((uint8_t *)t132) + (uintptr_t)((uint64_t)0ULL) * 88);
                                gm_ttggq7ng4kp3p t135;
                                GM_ST(uint32_t, (uint8_t *)&t135 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t135 + 0), t131);
                                GM_ST(void *, ((uint8_t *)&t135 + 8), t134);
                                gm_trcmmd12cefb1 t136;
                                GM_ST(uint8_t, (uint8_t *)&t136 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t136 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t136 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t136 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t136 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t136 + 8), t135);
                                gm_b0_1 t137 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t130, &t136);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t138 = (void *)((uint8_t *)&F.l20);
                                uint32_t t139 = gm_l15;
                                gm_t88rcucg1b7uk t140 = gm_l13;
                                gm_tbil905j7kv47 t141;
                                gm_f_zero_s25l990_sso7d0d((void *)&t141, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tl874t2atnlh3 t142 = F.l12;
                                gm_t2utdmquh0c0o t143;
                                GM_ST(uint8_t, (uint8_t *)&t143 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t143 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t143 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t143 + 56, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t143 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t143 + 8), t141);
                                void * t144 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t140, &t143, t142);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_ttggq7ng4kp3p t145;
                                GM_ST(uint32_t, (uint8_t *)&t145 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t145 + 0), t139);
                                GM_ST(void *, ((uint8_t *)&t145 + 8), t144);
                                gm_trcmmd12cefb1 t146;
                                GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t146 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t146 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t146 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t146 + 8), t145);
                                gm_b0_1 t147 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t138, &t146);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t148 = (void *)((uint8_t *)&F.l20);
                                void * t149 = gm_l19;
                                gm_trcmmd12cefb1 t150;
                                GM_ST(uint8_t, (uint8_t *)&t150 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t150 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t150 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t150 + 16, 0);
                                GM_ST(uint64_t, (uint8_t *)&t150 + 24, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t150 + 0), ((uint8_t)4ULL));
                                GM_ST(void *, ((uint8_t *)&t150 + 8), t149);
                                gm_b0_1 t151 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t148, &t150);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            void * t152 = gm_l0;
                            void * t153 = GM_LD(void *, (((uint8_t *)t152) + 384));
                            gm_b16_8 t154 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                            gm_tl874t2atnlh3 t155 = F.l12;
                            void * t156 = gm_f_block_of_2gjl2i1_sso7d0d((void *)NULL, cx, NULL, t153, t154, t155);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l25 = t156;
                            goto gm_lb5;
                        }
gm_lb6:;
                        F.ret = ((void *)0);
                        goto gm_fret;
                        gm_l25 = ((void *)0);
                    }
gm_lb5:;
                    void * t157 = gm_l25;
                    gm_l22 = t157;
                    goto gm_lb3;
                }
gm_lb4:;
                F.ret = ((void *)0);
                goto gm_fret;
                gm_l22 = ((void *)0);
            }
gm_lb3:;
            void * t158 = gm_l22;
            gm_l21 = t158;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((void *)0);
        goto gm_fret;
        gm_l21 = ((void *)0);
    }
gm_lb1:;
    void * t159 = gm_l21;
    F.ret = t159;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_l13pr9s(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_for_iterator_cc5qo7n(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_for_iterator_cc5qo7n F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* tys */
    uint32_t gm_l4; /* yield_eff */
    uint64_t gm_l5; /* start */
    void * gm_l6; /* call */
    gm_b16_8 gm_l7; /* bound */
    void * gm_l8; /* b */
    void * gm_l9; /* t */
    gm_tnpifv20irnph gm_l10; /* effects */
    uint32_t gm_l12; /* id */
    void * gm_l13; /* c */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    gm_tiilmfd16v3fc gm_l19; /* e */
    void * gm_l20; /* e */
    gm_tiilmfd16v3fc gm_l21; /* eref */
    gm_t88rcucg1b7uk gm_l22; /* elem */
    gm_t88rcucg1b7uk gm_l23; /* t */
    uint64_t gm_l24; /* i */
    void * gm_l25; /* e */
    gm_t88rcucg1b7uk gm_l26; /* result_ty */
    gm_th2lqbo77pvsc gm_l28; /* label_name */
    gm_t08olq97rscn3 gm_l29; /* l */
    uint32_t gm_l30; /* label */
    uint32_t gm_l31; /* hid */
    uint32_t gm_l33; /* fn_id */
    uint32_t gm_l34; /* xid */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    void * gm_l41; /* pat */
    void * gm_l42; /* body */
    void * gm_l44; /* m */
    void * gm_l49; /* w */
    GM_STACK_CHECK(&F, 4897u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l50;
    gm_tlehlk3mrhb8h gm_l51;
    void * gm_l52;
    void * gm_l53;
    {
        void * t43 = gm_l1;
        gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t43) + 104));
        gm_l2 = t44;
        void * t45 = gm_l0;
        void * t46 = GM_LD(void *, (((uint8_t *)t45) + 384));
        void * t47 = (void *)(((uint8_t *)t46) + 8);
        gm_l3 = t47;
        void * t48 = gm_l0;
        void * t49 = GM_LD(void *, (((uint8_t *)t48) + 384));
        uint8_t t50 = (uint8_t)(((((uint8_t *)t49) + 2220))[4] != 0);
        if (t50) {
            uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)t49) + 2220));
            gm_l4 = t51;
        } else {
            void * t52 = gm_l0;
            gm_tl874t2atnlh3 t53 = gm_l2;
            gm_b16_8 t54;
            GM_ST(void *, (uint8_t *)&t54, (void *)(gm_sa39b9bt4jpna));
            GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(35));
            gm_b0_1 t55 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t52, t53, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t56 = gm_l0;
            void * t57 = GM_LD(void *, (((uint8_t *)t56) + 384));
            gm_tl874t2atnlh3 t58 = gm_l2;
            void * t59 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t57, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t59;
            goto gm_fret;
        }
        void * t60 = gm_l0;
        uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t60) + 64) + 8));
        gm_l5 = t61;
        void * t62 = gm_l0;
        void * t63 = gm_l1;
        void * t64 = GM_LD(void *, (((uint8_t *)t63) + 56));
        gm_tkn42u7na3t81 t65;
        memset(&t65, 0, sizeof t65);
        void * t66 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t62, t64, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t66;
        gm_b16_8 t67 = gm_f_empty_slice_vj3ckdj_2();
        gm_l7 = t67;
        {
            {
                void * t68 = gm_l6;
                uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)t68) + 8) + 0));
                uint8_t t70 = (uint8_t)(t69 == ((uint8_t)47ULL));
                if (!t70) {
                    goto gm_lb2;
                }
                void * t71 = GM_LD(void *, ((((uint8_t *)t68) + 8) + 8));
                gm_l8 = t71;
                void * t72 = gm_l8;
                uint8_t t73 = (uint8_t)(GM_LD(void *, (((uint8_t *)t72) + 16)) != 0);
                if (!t73) {
                    goto gm_lb2;
                }
                void * t74 = GM_LD(void *, (((uint8_t *)t72) + 16));
                gm_l9 = t74;
                void * t75 = gm_l9;
                {
                    {
                        uint8_t t76 = GM_LD(uint8_t, ((((uint8_t *)t75) + 8) + 0));
                        uint8_t t77 = (uint8_t)(t76 == ((uint8_t)35ULL));
                        if (!t77) {
                            goto gm_lb4;
                        }
                        gm_l50 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l50 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 17, 50);
                }
gm_lb3:;
                uint8_t t78 = gm_l50;
                if (!t78) {
                    goto gm_lb2;
                }
                void * t79 = gm_l8;
                gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)t79));
                gm_l7 = t80;
                void * t81 = gm_l9;
                gm_l6 = t81;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        gm_tnpifv20irnph t82 = gm_f_empty_effects_r0iv3pv();
        gm_l10 = t82;
        void * t83 = gm_l6;
        {
            {
                uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)t83) + 8) + 0));
                uint8_t t85 = (uint8_t)(t84 == ((uint8_t)35ULL));
                if (!t85) {
                    goto gm_lb7;
                }
                memmove(((uint8_t *)&F.l11), ((((uint8_t *)t83) + 8) + 8), 40);
                {
                    {
                        uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                        uint8_t t87 = (uint8_t)(t86 == ((uint8_t)0ULL));
                        if (!t87) {
                            goto gm_lb9;
                        }
                        uint32_t t88 = GM_LD(uint32_t, (((uint8_t *)&F.l11) + 8));
                        gm_l12 = t88;
                        void * t89 = gm_l0;
                        void * t90 = GM_LD(void *, (((uint8_t *)t89) + 384));
                        void * t91 = GM_LD(void *, (((uint8_t *)t90) + 440));
                        uint64_t t92 = GM_LD(uint64_t, ((((uint8_t *)t90) + 440) + 8));
                        uint32_t t93 = gm_l12;
                        if ((uintptr_t)t93 >= (uintptr_t)(t92)) gm_trap_index((uintptr_t)t93, t92, gm_srcoimgd0jo62fr, 24, 36);
                        gm_tnpifv20irnph t94 = GM_LD(gm_tnpifv20irnph, ((((uint8_t *)t91) + (uintptr_t)t93 * 200) + 64));
                        gm_l10 = t94;
                        goto gm_lb8;
                    }
gm_lb9:;
                    {
                        uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                        uint8_t t96 = (uint8_t)(t95 == ((uint8_t)2ULL));
                        if (!t96) {
                            goto gm_lb10;
                        }
                        void * t97 = GM_LD(void *, (((uint8_t *)&F.l11) + 8));
                        gm_l13 = t97;
                        void * t98 = gm_l3;
                        void * t99 = gm_l0;
                        void * t100 = (void *)(((uint8_t *)t99) + 440);
                        void * t101 = gm_l0;
                        void * t102 = GM_LD(void *, (((uint8_t *)t101) + 384));
                        void * t103 = gm_l13;
                        gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t103));
                        gm_t88rcucg1b7uk t105 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t100, t102, t104);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_kind_jcnt4hm((void *)&gm_l51, t98, GM_CONV(gm_csguankko4lmhd, t105));
                        {
                            {
                                {
                                    {
                                        uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                                        uint8_t t107 = (uint8_t)(t106 == ((uint8_t)15ULL));
                                        if (!t107) {
                                            goto gm_lb14;
                                        }
                                        memmove(((uint8_t *)&F.l14), (((uint8_t *)&gm_l51) + 8), 48);
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                    {
                                        uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                                        uint8_t t109 = (uint8_t)(t108 == ((uint8_t)16ULL));
                                        if (!t109) {
                                            goto gm_lb15;
                                        }
                                        memmove(((uint8_t *)&F.l14), (((uint8_t *)&gm_l51) + 8), 48);
                                        goto gm_lb13;
                                    }
gm_lb15:;
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_tnpifv20irnph t110 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&F.l14) + 24));
                                gm_l10 = t110;
                                goto gm_lb11;
                            }
gm_lb12:;
                            {
                                goto gm_lb11;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 25, 29);
                        }
gm_lb11:;
                        goto gm_lb8;
                    }
gm_lb10:;
                    {
                        void * t111 = gm_l0;
                        void * t112 = gm_l1;
                        void * t113 = gm_l6;
                        void * t114 = gm_f_not_an_iterator_au10b3l((void *)NULL, cx, NULL, t111, t112, t113);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t114;
                        goto gm_fret;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 23, 29);
                }
gm_lb8:;
                goto gm_lb6;
            }
gm_lb7:;
            {
                void * t115 = gm_l0;
                void * t116 = gm_l1;
                void * t117 = gm_l6;
                void * t118 = gm_f_not_an_iterator_au10b3l((void *)NULL, cx, NULL, t115, t116, t117);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t118;
                goto gm_fret;
            }
gm_lb18:;
            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 22, 5);
        }
gm_lb6:;
    }
    {
        gm_trqfvmjtt4sij t119;
        gm_f_list_084fcd6((void *)&t119, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t119;
        gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
        gm_l17 = t120;
        gm_l18 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t121 = gm_l18;
                uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint8_t t123 = (t121 < t122);
                if (!t123) {
                    goto gm_lb19;
                }
                {
                    void * t124 = GM_LD(void *, ((uint8_t *)&gm_l17));
                    uint64_t t125 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint64_t t126 = gm_l18;
                    {
                        {
                            memmove(((uint8_t *)&gm_l19), (((uint8_t *)t124) + (uintptr_t)t126 * 24), 24);
                            uint32_t t127 = GM_LD(uint32_t, ((uint8_t *)&gm_l19));
                            uint32_t t128 = gm_l4;
                            uint8_t t129 = ((t127 == t128));
                            if (t129) {
                                void * t130 = (void *)((uint8_t *)&F.l16);
                                gm_b0_1 t131 = gm_f_push_d1r4h19((void *)NULL, cx, NULL, t130, &(*(gm_tiilmfd16v3fc *)((uint8_t *)&gm_l19)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 34, 5);
                    }
gm_lb22:;
                }
gm_lb21:;
                uint64_t t132 = gm_l18;
                uint64_t t133 = (uint64_t)((uint64_t)t132 + (uint64_t)((uint64_t)1ULL));
                gm_l18 = t133;
            }
        }
gm_lb19:;
        uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
        uint8_t t135 = ((t134 == ((uint64_t)0ULL)));
        if (t135) {
            {
                {
                    void * t136 = gm_l0;
                    void * t137 = gm_l1;
                    void * t138 = gm_l6;
                    void * t139 = gm_f_for_each_value_5qklbg7((void *)NULL, cx, NULL, t136, t137, t138);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l52 = t139;
                    uint8_t t140 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l52)) != 0);
                    if (!t140) {
                        goto gm_lb25;
                    }
                    void * t141 = GM_LD(void *, ((uint8_t *)&gm_l52));
                    gm_l20 = t141;
                    void * t142 = gm_l20;
                    F.ret = t142;
                    goto gm_fret;
                }
gm_lb25:;
            }
gm_lb24:;
            void * t143 = gm_l0;
            void * t144 = gm_l1;
            void * t145 = GM_LD(void *, (((uint8_t *)t144) + 56));
            gm_tl874t2atnlh3 t146 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t145) + 80));
            gm_b16_8 t147;
            GM_ST(void *, (uint8_t *)&t147, (void *)(gm_sigq4ahgd0l2a));
            GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(63));
            gm_b0_1 t148 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t143, t146, t147);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t149 = gm_l0;
            void * t150 = GM_LD(void *, (((uint8_t *)t149) + 384));
            gm_tl874t2atnlh3 t151 = gm_l2;
            void * t152 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t150, t151);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t152;
            goto gm_fret;
        }
        uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
        uint8_t t154 = (t153 > ((uint64_t)1ULL));
        if (t154) {
            void * t155 = gm_l0;
            void * t156 = gm_l1;
            void * t157 = GM_LD(void *, (((uint8_t *)t156) + 56));
            gm_tl874t2atnlh3 t158 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t157) + 80));
            gm_b16_8 t159;
            GM_ST(void *, (uint8_t *)&t159, (void *)(gm_sfvnlkgl40moh));
            GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(71));
            gm_b0_1 t160 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t155, t158, t159);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t161 = gm_l0;
            void * t162 = GM_LD(void *, (((uint8_t *)t161) + 384));
            gm_tl874t2atnlh3 t163 = gm_l2;
            void * t164 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t162, t163);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t164;
            goto gm_fret;
        }
    }
    {
        void * t165 = GM_LD(void *, ((uint8_t *)&F.l16));
        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t166)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t166, gm_srcoimgd0jo62fr, 47, 13);
        memmove(((uint8_t *)&gm_l21), (((uint8_t *)t165) + (uintptr_t)((uint64_t)0ULL) * 24), 24);
        void * t167 = gm_l3;
        gm_t88rcucg1b7uk t168 = gm_f_error_ki8i3k6((void *)NULL, cx, NULL, t167);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t168;
        {
            {
                uint64_t t169 = GM_LD(uint64_t, ((((uint8_t *)&gm_l21) + 8) + 8));
                uint8_t t170 = (t169 > ((uint64_t)0ULL));
                if (!t170) {
                    goto gm_lb27;
                }
                void * t171 = GM_LD(void *, (((uint8_t *)&gm_l21) + 8));
                uint64_t t172 = GM_LD(uint64_t, ((((uint8_t *)&gm_l21) + 8) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t172, gm_srcoimgd0jo62fr, 49, 41);
                uint8_t t173 = GM_LD(uint8_t, ((((uint8_t *)t171) + (uintptr_t)((uint64_t)0ULL) * 40) + 0));
                uint8_t t174 = (uint8_t)(t173 == ((uint8_t)0ULL));
                if (!t174) {
                    goto gm_lb27;
                }
                gm_t88rcucg1b7uk t175 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t171) + (uintptr_t)((uint64_t)0ULL) * 40) + 8));
                gm_l23 = t175;
                gm_t88rcucg1b7uk t176 = gm_l23;
                gm_l22 = t176;
                goto gm_lb26;
            }
gm_lb27:;
        }
gm_lb26:;
        uint64_t t177 = gm_l5;
        gm_l24 = t177;
        {
            for (;;) {
                uint64_t t178 = gm_l24;
                void * t179 = gm_l0;
                uint64_t t180 = GM_LD(uint64_t, ((((uint8_t *)t179) + 64) + 8));
                uint8_t t181 = (t178 < t180);
                if (!t181) {
                    goto gm_lb28;
                }
                {
                    void * t182 = gm_l0;
                    void * t183 = GM_LD(void *, (((uint8_t *)t182) + 64));
                    uint64_t t184 = GM_LD(uint64_t, ((((uint8_t *)t182) + 64) + 8));
                    uint64_t t185 = gm_l24;
                    if ((uintptr_t)t185 >= (uintptr_t)(t184)) gm_trap_index((uintptr_t)t185, t184, gm_srcoimgd0jo62fr, 53, 27);
                    void * t186 = (void *)(((uint8_t *)t183) + (uintptr_t)t185 * 40);
                    void * t187 = (void *)((uint8_t *)&gm_l21);
                    int32_t t188 = gm_f_cmp_ref_8ntrqll(t186, t187);
                    uint8_t t189 = ((t188 == ((int32_t)0LL)));
                    if (t189) {
                        void * t190 = gm_l0;
                        void * t191 = (void *)(((uint8_t *)t190) + 64);
                        uint64_t t192 = gm_l24;
                        gm_tj44oivvogvtl t193;
                        gm_f_remove_vrfdutr((void *)&t193, t191, t192);
                    } else {
                        uint64_t t194 = gm_l24;
                        uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
                        if (o196) gm_trap("integer overflow in `+`", gm_srcoimgd0jo62fr, 56, 13);
                        uint64_t t197 = r195;
                        gm_l24 = t197;
                    }
                }
gm_lb30:;
            }
        }
gm_lb28:;
        {
            {
                void * t198 = gm_l0;
                void * t199 = gm_l1;
                void * t200 = gm_l6;
                gm_b16_8 t201 = gm_l7;
                gm_t88rcucg1b7uk t202 = gm_l22;
                void * t203 = gm_f_enumerate_loop_5f6m89f((void *)NULL, cx, NULL, t198, t199, t200, t201, t202);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l53 = t203;
                uint8_t t204 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l53)) != 0);
                if (!t204) {
                    goto gm_lb32;
                }
                void * t205 = GM_LD(void *, ((uint8_t *)&gm_l53));
                gm_l25 = t205;
                void * t206 = gm_l25;
                F.ret = t206;
                goto gm_fret;
            }
gm_lb32:;
        }
gm_lb31:;
    }
    {
        void * t207 = gm_l6;
        gm_t88rcucg1b7uk t208 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t207));
        gm_l26 = t208;
        gm_trqfvmjtt4sij t209;
        gm_f_list_ir0h3tc_2((void *)&t209, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l27 = t209;
        void * t210 = (void *)((uint8_t *)&F.l27);
        gm_b16_8 t211 = gm_l7;
        gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&t211));
        gm_b0_1 t213 = gm_f_extend_nkql463_2((void *)NULL, cx, NULL, t210, t212);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t214 = gm_l0;
        void * t215 = gm_l6;
        void * t216 = (void *)((uint8_t *)&F.l27);
        gm_b0_1 t217 = gm_f_hoist_args_po0rnjr((void *)NULL, cx, NULL, t214, t215, t216);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t218 = gm_l0;
        gm_b0_1 t219 = gm_f_push_scope_mu7j3lg((void *)NULL, cx, NULL, t218);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&gm_l28, 0, sizeof gm_l28);
        {
            {
                {
                    void * t220 = gm_l1;
                    uint8_t t221 = (uint8_t)((((uint8_t *)t220))[32] != 0);
                    if (!t221) {
                        goto gm_lb34;
                    }
                    memmove(((uint8_t *)&gm_l29), ((uint8_t *)t220), 32);
                }
                {
                    void * t222 = gm_l0;
                    gm_b16_8 t223 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l29));
                    gm_tl874t2atnlh3 t224 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l29) + 16));
                    gm_tcjjkn504rre8 t225;
                    memset(&t225, 0, sizeof t225);
                    GM_ST(uint8_t, ((uint8_t *)&t225 + 0), ((uint8_t)2ULL));
                    gm_b0_1 t226 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t222, t223, &t225, t224);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    gm_b16_8 t227 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l29));
                    GM_ST(uint8_t, (uint8_t *)&gm_l28 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l28 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l28 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l28), t227);
                    ((uint8_t *)&gm_l28)[16] = 1;
                }
                goto gm_lb33;
            }
gm_lb34:;
        }
gm_lb33:;
        void * t228 = gm_l0;
        gm_t88rcucg1b7uk t229 = gm_l26;
        gm_t1qr0p6kln6tf t230;
        GM_ST(uint8_t, (uint8_t *)&t230 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t230 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t230 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t230 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t230 + 4), t229);
        uint32_t t231 = gm_f_new_label_3207tcb((void *)NULL, cx, NULL, t228, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l28)), ((uint8_t)1), t230);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l30 = t231;
        void * t232 = gm_l0;
        void * t233 = GM_LD(void *, (((uint8_t *)t232) + 384));
        uint64_t t234 = GM_LD(uint64_t, ((((uint8_t *)t233) + 600) + 8));
        if (!((uint64_t)(t234) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcoimgd0jo62fr, 72, 12);
        uint32_t t235 = (uint32_t)t234;
        gm_l31 = t235;
        void * t236 = gm_l0;
        void * t237 = GM_LD(void *, (((uint8_t *)t236) + 384));
        void * t238 = (void *)(((uint8_t *)t237) + 600);
        gm_tiilmfd16v3fc t239 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l21));
        gm_b16_8 t240 = gm_f_empty_slice_d914i5u();
        gm_t1cs2fjnrqap1 t241;
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t241 + 0), t239);
        GM_ST(gm_b16_8, ((uint8_t *)&t241 + 24), t240);
        gm_b0_1 t242 = gm_f_push_bu0mlkm((void *)NULL, cx, NULL, t238, &t241);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t243;
        gm_f_list_af74s0q((void *)&t243, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l32 = t243;
        void * t244 = (void *)((uint8_t *)&F.l32);
        gm_b16_8 t245;
        GM_ST(void *, (uint8_t *)&t245, (void *)(gm_sc0gdocdik6sv));
        GM_ST(uintptr_t, (uint8_t *)&t245 + 8, (uintptr_t)(6));
        gm_t88rcucg1b7uk t246 = gm_l22;
        gm_tl874t2atnlh3 t247 = gm_l2;
        gm_t9805qtonbsag t248;
        memset(&t248, 0, sizeof t248);
        gm_t5v0c8ia6a5mo t249;
        GM_ST(uint8_t, (uint8_t *)&t249 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t249 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t249 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t249 + 0), t245);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t249 + 16), t246);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t249 + 20), t247);
        GM_ST(void *, ((uint8_t *)&t249 + 32), ((void *)0));
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t249 + 40), t248);
        GM_ST(uint8_t, ((uint8_t *)&t249 + 48), ((uint8_t)0));
        gm_b0_1 t250 = gm_f_push_o8u01sh((void *)NULL, cx, NULL, t244, &t249);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t251 = gm_l0;
        void * t252 = GM_LD(void *, (((uint8_t *)t251) + 384));
        gm_b16_8 t253;
        GM_ST(void *, (uint8_t *)&t253, (void *)(gm_ss7qhfi2s00na));
        GM_ST(uintptr_t, (uint8_t *)&t253 + 8, (uintptr_t)(10));
        gm_tl874t2atnlh3 t254 = gm_l2;
        void * t255 = gm_l0;
        uint64_t t256 = GM_LD(uint64_t, (((uint8_t *)t255) + 392));
        gm_b16_8 t257 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
        void * t258 = gm_l3;
        gm_t9qkh0rsooc8d t259;
        GM_ST(uint8_t, ((uint8_t *)&t259 + 0), ((uint8_t)2ULL));
        gm_t88rcucg1b7uk t260 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t258);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t261 = gm_f_empty_effects_r0iv3pv();
        uint32_t t262 = gm_f_new_nested_fn_r5u4ioo((void *)NULL, cx, NULL, t252, t259, t253, t254, t256, t257, t260, t261);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l33 = t262;
    }
    {
        void * t263 = gm_l0;
        uint32_t t264 = gm_l33;
        void * t265 = gm_l3;
        gm_t88rcucg1b7uk t266 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t265);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t267 = gm_f_empty_effects_r0iv3pv();
        gm_b0_1 t268 = gm_f_enter_fn_vo5kel1((void *)NULL, cx, NULL, t263, t264, t266, t267);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t269 = gm_l0;
        uint32_t t270 = gm_l31;
        gm_t9805qtonbsag t271;
        GM_ST(uint8_t, (uint8_t *)&t271 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t271 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t271), t270);
        ((uint8_t *)&t271)[4] = 1;
        gm_t9805qtonbsag t272;
        memset(&t272, 0, sizeof t272);
        gm_tkn42u7na3t81 t273;
        memset(&t273, 0, sizeof t273);
        uint32_t t274 = gm_l30;
        gm_th2lqbo77pvsc t275 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l28));
        gm_tuanp0jbrlb6j t276;
        GM_ST(uint32_t, (uint8_t *)&t276 + 28, 0);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t276 + 0), t275);
        GM_ST(uint32_t, ((uint8_t *)&t276 + 24), t274);
        gm_tjvtgq0p0sehv t277;
        GM_ST(uint8_t, (uint8_t *)&t277 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t277 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t277 + 36, 0);
        GM_ST(gm_tuanp0jbrlb6j, ((uint8_t *)&t277), t276);
        ((uint8_t *)&t277)[32] = 1;
        gm_t88rcucg1b7uk t278 = gm_l26;
        gm_tkn42u7na3t81 t279;
        GM_ST(uint8_t, (uint8_t *)&t279 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t279 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t279), t278);
        ((uint8_t *)&t279)[4] = 1;
        gm_tiilmfd16v3fc t280 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l21));
        gm_tqu3m2l3n8mnc t281;
        GM_ST(uint8_t, (uint8_t *)&t281 + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&t281 + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&t281 + 28, 0);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t281), t280);
        ((uint8_t *)&t281)[24] = 1;
        gm_t9qkh0rsooc8d t282;
        GM_ST(uint8_t, ((uint8_t *)&t282 + 0), ((uint8_t)1ULL));
        gm_tnqmlaad6uchl t283;
        GM_ST(uint8_t, (uint8_t *)&t283 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t283 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t283 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t283 + 0), t282);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t283 + 4), t271);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t283 + 12), t272);
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t283 + 20), t273);
        GM_ST(gm_tjvtgq0p0sehv, ((uint8_t *)&t283 + 32), t277);
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t283 + 72), t279);
        GM_ST(gm_tqu3m2l3n8mnc, ((uint8_t *)&t283 + 80), t281);
        gm_t403eokj7ifg9 t284;
        GM_ST(uint8_t, (uint8_t *)&t284 + 113, 0);
        GM_ST(uint16_t, (uint8_t *)&t284 + 114, 0);
        GM_ST(uint32_t, (uint8_t *)&t284 + 116, 0);
        GM_ST(gm_tnqmlaad6uchl, ((uint8_t *)&t284), t283);
        ((uint8_t *)&t284)[112] = 1;
        GM_ST(gm_t403eokj7ifg9, (((uint8_t *)t269) + 184), t284);
        void * t285 = gm_l0;
        gm_b16_8 t286;
        GM_ST(void *, (uint8_t *)&t286, (void *)(gm_sc0gdocdik6sv));
        GM_ST(uintptr_t, (uint8_t *)&t286 + 8, (uintptr_t)(6));
        gm_t88rcucg1b7uk t287 = gm_l22;
        gm_tl874t2atnlh3 t288 = gm_l2;
        uint32_t t289 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t285, t286, t287, ((uint8_t)0), t288);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l34 = t289;
        void * t290 = gm_l1;
        void * t291 = GM_LD(void *, (((uint8_t *)t290) + 40));
        uint64_t t292 = GM_LD(uint64_t, ((((uint8_t *)t290) + 40) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t292)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t292, gm_srcoimgd0jo62fr, 82, 16);
        memmove(((uint8_t *)&F.l35), (((uint8_t *)t291) + (uintptr_t)((uint64_t)0ULL) * 64), 64);
        void * t293 = gm_l1;
        uint64_t t294 = GM_LD(uint64_t, ((((uint8_t *)t293) + 40) + 8));
        uint8_t t295 = (!(t294 == ((uint64_t)1ULL)));
        if (t295) {
            {
                gm_trqfvmjtt4sij t296;
                gm_f_list_ttksl9g((void *)&t296, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l36 = t296;
            }
            void * t297 = gm_l1;
            gm_b16_8 t298 = GM_LD(gm_b16_8, (((uint8_t *)t297) + 40));
            gm_l37 = t298;
            gm_l38 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t299 = gm_l38;
                    uint64_t t300 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                    uint8_t t301 = (t299 < t300);
                    if (!t301) {
                        goto gm_lb35;
                    }
                    {
                        void * t302 = GM_LD(void *, ((uint8_t *)&gm_l37));
                        uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                        uint64_t t304 = gm_l38;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l39), (((uint8_t *)t302) + (uintptr_t)t304 * 64), 64);
                                }
                                {
                                    void * t305 = (void *)((uint8_t *)&F.l36);
                                    gm_t1s75i08qtptd t306;
                                    memset(&t306, 0, sizeof t306);
                                    gm_tl874t2atnlh3 t307 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l39) + 48));
                                    gm_tchftectkig9o t308 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l39));
                                    gm_tadebv0hfcfqk t309;
                                    GM_ST(uint32_t, (uint8_t *)&t309 + 116, 0);
                                    GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t309 + 0), t306);
                                    GM_ST(gm_tchftectkig9o, ((uint8_t *)&t309 + 40), t308);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t309 + 104), t307);
                                    gm_b0_1 t310 = gm_f_push_l74t9rq((void *)NULL, cx, NULL, t305, &t309);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb38;
                            }
gm_lb39:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 85, 9);
                        }
gm_lb38:;
                    }
gm_lb37:;
                    uint64_t t311 = gm_l38;
                    uint64_t t312 = (uint64_t)((uint64_t)t311 + (uint64_t)((uint64_t)1ULL));
                    gm_l38 = t312;
                }
            }
gm_lb35:;
            {
                void * t313 = gm_l1;
                void * t314 = GM_LD(void *, (((uint8_t *)t313) + 40));
                uint64_t t315 = GM_LD(uint64_t, ((((uint8_t *)t313) + 40) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t315)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t315, gm_srcoimgd0jo62fr, 86, 35);
                uint32_t t316 = GM_LD(uint32_t, (((uint8_t *)t314) + (uintptr_t)((uint64_t)0ULL) * 64));
                gm_b16_8 t317 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                void * t318 = gm_l1;
                void * t319 = GM_LD(void *, (((uint8_t *)t318) + 40));
                uint64_t t320 = GM_LD(uint64_t, ((((uint8_t *)t318) + 40) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t320)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t320, gm_srcoimgd0jo62fr, 86, 81);
                gm_tl874t2atnlh3 t321 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t319) + (uintptr_t)((uint64_t)0ULL) * 64) + 48));
                gm_t672h5ilhuiqu t322;
                GM_ST(uint8_t, (uint8_t *)&t322 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t322 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t322 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t322 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t322 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t322 + 0), ((uint8_t)9ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t322 + 8), t317);
                gm_tchftectkig9o t323;
                GM_ST(uint32_t, (uint8_t *)&t323 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t323 + 60, 0);
                GM_ST(uint32_t, ((uint8_t *)&t323 + 0), t316);
                GM_ST(gm_t672h5ilhuiqu, ((uint8_t *)&t323 + 8), t322);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t323 + 48), t321);
                F.l35 = t323;
            }
        }
    }
    {
        gm_trqfvmjtt4sij t324;
        gm_f_list_6l26q4a((void *)&t324, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l40 = t324;
        void * t325 = gm_l0;
        void * t326 = (void *)((uint8_t *)&F.l35);
        gm_t88rcucg1b7uk t327 = gm_l22;
        void * t328 = (void *)((uint8_t *)&F.l40);
        gm_t9qkh0rsooc8d t329;
        GM_ST(uint8_t, ((uint8_t *)&t329 + 0), ((uint8_t)1ULL));
        void * t330 = gm_f_pattern_5gn6kid((void *)NULL, cx, NULL, t325, t326, t327, t329, t328);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l41 = t330;
        {
            {
                void * t331 = gm_l3;
                gm_t88rcucg1b7uk t332 = gm_l22;
                uint8_t t333 = gm_f_is_error_8k27gd1(t331, GM_CONV(gm_csguankko4lmhd, t332));
                uint8_t t334 = (uint8_t)!t333;
                if (!t334) {
                    goto gm_lb41;
                }
                void * t335 = gm_l0;
                void * t336 = GM_LD(void *, (((uint8_t *)t335) + 384));
                void * t337 = gm_l41;
                uint8_t t338 = gm_f_irrefutable_lpkmeii((void *)NULL, cx, NULL, t336, t337);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t339 = (uint8_t)!t338;
                if (!t339) {
                    goto gm_lb41;
                }
                void * t340 = gm_l0;
                gm_tl874t2atnlh3 t341 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l35) + 48));
                gm_b16_8 t342;
                GM_ST(void *, (uint8_t *)&t342, (void *)(gm_so4k586t2v79t));
                GM_ST(uintptr_t, (uint8_t *)&t342 + 8, (uintptr_t)(63));
                gm_b0_1 t343 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t340, t341, t342);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb40;
            }
gm_lb41:;
        }
gm_lb40:;
        void * t344 = gm_l0;
        void * t345 = (void *)((uint8_t *)&F.l40);
        gm_b0_1 t346 = gm_f_declare_binds_rk1ncsj((void *)NULL, cx, NULL, t344, t345);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t347 = gm_l0;
        void * t348 = gm_l1;
        void * t349 = (void *)(((uint8_t *)t348) + 64);
        void * t350 = gm_f_block_q09sn1p((void *)NULL, cx, NULL, t347, t349, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l42 = t350;
        gm_trqfvmjtt4sij t351;
        gm_f_list_58nr42v_2((void *)&t351, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l43 = t351;
        void * t352 = (void *)((uint8_t *)&F.l43);
        void * t353 = gm_l41;
        void * t354 = gm_l42;
        gm_tbbqefuhv2r8h t355;
        GM_ST(void *, ((uint8_t *)&t355 + 0), t353);
        GM_ST(void *, ((uint8_t *)&t355 + 8), ((void *)0));
        GM_ST(void *, ((uint8_t *)&t355 + 16), t354);
        gm_b0_1 t356 = gm_f_push_bpovr2k_2((void *)NULL, cx, NULL, t352, &t355);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t357 = gm_l3;
        gm_t88rcucg1b7uk t358 = gm_f_unit_2age34u((void *)NULL, cx, NULL, t357);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t359 = gm_l22;
        uint32_t t360 = gm_l34;
        gm_tl874t2atnlh3 t361 = gm_l2;
        gm_t2utdmquh0c0o t362;
        memset(&t362, 0, sizeof t362);
        GM_ST(uint8_t, ((uint8_t *)&t362 + 0), ((uint8_t)15ULL));
        GM_ST(uint32_t, ((uint8_t *)&t362 + 8), t360);
        void * t363 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t359, &t362, t361);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t364 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
        gm_tkaapcii86udk t365;
        GM_ST(void *, ((uint8_t *)&t365 + 0), t363);
        GM_ST(gm_b16_8, ((uint8_t *)&t365 + 8), t364);
        gm_tl874t2atnlh3 t366 = gm_l2;
        gm_t2utdmquh0c0o t367;
        memset(&t367, 0, sizeof t367);
        GM_ST(uint8_t, ((uint8_t *)&t367 + 0), ((uint8_t)45ULL));
        GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t367 + 8), t365);
        void * t368 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t358, &t367, t366);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l44 = t368;
        void * t369 = gm_l0;
        gm_f_exit_fn_kj6vbu8((void *)&F.l45, t369);
        void * t370 = gm_l0;
        void * t371 = (void *)(((uint8_t *)t370) + 64);
        gm_b16_8 t372 = GM_LD(gm_b16_8, (((uint8_t *)&F.l45) + 16));
        gm_b16_8 t373 = GM_LD(gm_b16_8, ((uint8_t *)&t372));
        gm_b0_1 t374 = gm_f_extend_43vto3v((void *)NULL, cx, NULL, t371, t373);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t375 = gm_l0;
        void * t376 = GM_LD(void *, (((uint8_t *)t375) + 384));
        void * t377 = GM_LD(void *, (((uint8_t *)t376) + 480));
        uint64_t t378 = GM_LD(uint64_t, ((((uint8_t *)t376) + 480) + 8));
        uint32_t t379 = gm_l33;
        if ((uintptr_t)t379 >= (uintptr_t)(t378)) gm_trap_index((uintptr_t)t379, t378, gm_srcoimgd0jo62fr, 100, 5);
        void * t380 = gm_l0;
        gm_t9805qtonbsag t381 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t380) + 160));
        GM_ST(gm_t9805qtonbsag, ((((uint8_t *)t377) + (uintptr_t)t379 * 64) + 48), t381);
        gm_trqfvmjtt4sij t382;
        gm_f_list_go2qg0b((void *)&t382, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l46 = t382;
        void * t383 = (void *)((uint8_t *)&F.l46);
        uint32_t t384 = gm_l34;
        gm_b0_1 t385 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t383, t384);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t386 = gm_l0;
        void * t387 = (void *)(((uint8_t *)t386) + 960);
        uint32_t t388 = gm_l33;
        gm_b16_8 t389 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
        gm_b16_8 t390 = GM_LD(gm_b16_8, ((uint8_t *)&F.l45));
        void * t391 = gm_l44;
        gm_tl93vjpcesj48 t392;
        GM_ST(uint32_t, (uint8_t *)&t392 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t392 + 0), t388);
        GM_ST(gm_b16_8, ((uint8_t *)&t392 + 8), t389);
        GM_ST(gm_b16_8, ((uint8_t *)&t392 + 24), t390);
        GM_ST(void *, ((uint8_t *)&t392 + 40), t391);
        gm_b0_1 t393 = gm_f_push_jd7smj6((void *)NULL, cx, NULL, t387, &t392);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t394 = gm_l0;
        void * t395 = (void *)(((uint8_t *)t394) + 104);
        gm_te5gbhu3us3k4 t396;
        gm_f_pop_ruvva9t((void *)&t396, t395);
        void * t397 = gm_l0;
        uint32_t t398 = gm_l30;
        uint8_t t399 = gm_f_forget_label_breaks_vl4mn72(t397, t398);
        void * t400 = gm_l0;
        gm_f_pop_scope_g5j7o4e(t400);
        gm_trqfvmjtt4sij t401;
        gm_f_list_go2qg0b((void *)&t401, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l47 = t401;
        void * t402 = (void *)((uint8_t *)&F.l47);
        uint32_t t403 = gm_l33;
        gm_b0_1 t404 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t402, t403);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t405 = gm_l0;
        void * t406 = GM_LD(void *, (((uint8_t *)t405) + 384));
        void * t407 = GM_LD(void *, (((uint8_t *)t406) + 600));
        uint64_t t408 = GM_LD(uint64_t, ((((uint8_t *)t406) + 600) + 8));
        uint32_t t409 = gm_l31;
        if ((uintptr_t)t409 >= (uintptr_t)(t408)) gm_trap_index((uintptr_t)t409, t408, gm_srcoimgd0jo62fr, 109, 5);
        gm_b16_8 t410 = GM_LD(gm_b16_8, ((uint8_t *)&F.l47));
        GM_ST(gm_b16_8, ((((uint8_t *)t407) + (uintptr_t)t409 * 40) + 24), t410);
        gm_trqfvmjtt4sij t411;
        gm_f_list_p0pjtrh((void *)&t411, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l48 = t411;
        void * t412 = (void *)((uint8_t *)&F.l48);
        void * t413 = gm_l3;
        uint32_t t414 = gm_l31;
        gm_tlehlk3mrhb8h t415;
        memset(&t415, 0, sizeof t415);
        GM_ST(uint8_t, ((uint8_t *)&t415 + 0), ((uint8_t)26ULL));
        GM_ST(uint32_t, ((uint8_t *)&t415 + 8), t414);
        gm_t88rcucg1b7uk t416 = gm_f_intern_ia19mhl((void *)NULL, cx, NULL, t413, &t415);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t417 = gm_l31;
        gm_tl874t2atnlh3 t418 = gm_l2;
        gm_t2utdmquh0c0o t419;
        memset(&t419, 0, sizeof t419);
        GM_ST(uint8_t, ((uint8_t *)&t419 + 0), ((uint8_t)29ULL));
        GM_ST(uint32_t, ((uint8_t *)&t419 + 8), t417);
        void * t420 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t416, &t419, t418);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t4lnf71mruqpt t421;
        GM_ST(uint8_t, (uint8_t *)&t421 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t421 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t421 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t421 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t421 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t421 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t421 + 8), t420);
        gm_b0_1 t422 = gm_f_push_f5fsh94((void *)NULL, cx, NULL, t412, &t421);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t423 = gm_l26;
        uint32_t t424 = gm_l30;
        gm_b16_8 t425 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
        void * t426 = gm_l6;
        gm_t710lsrq1m8gk t427;
        GM_ST(uint32_t, (uint8_t *)&t427 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t427 + 0), t424);
        GM_ST(gm_b16_8, ((uint8_t *)&t427 + 8), t425);
        GM_ST(void *, ((uint8_t *)&t427 + 24), ((void *)0));
        GM_ST(void *, ((uint8_t *)&t427 + 32), t426);
        gm_tl874t2atnlh3 t428 = gm_l2;
        gm_t2utdmquh0c0o t429;
        GM_ST(uint8_t, (uint8_t *)&t429 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t429 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t429 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t429 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t429 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t429 + 0), ((uint8_t)60ULL));
        GM_ST(gm_t710lsrq1m8gk, ((uint8_t *)&t429 + 8), t427);
        void * t430 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t423, &t429, t428);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l49 = t430;
    }
    {
        uint64_t t431 = GM_LD(uint64_t, (((uint8_t *)&F.l27) + 8));
        uint8_t t432 = ((t431 == ((uint64_t)0ULL)));
        if (t432) {
            void * t433 = gm_l49;
            F.ret = t433;
            goto gm_fret;
        }
        gm_t88rcucg1b7uk t434 = gm_l26;
        gm_b16_8 t435 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
        void * t436 = gm_l49;
        gm_tl874t2atnlh3 t437 = gm_l2;
        void * t438 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t434, t435, t436, t437);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t438;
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
__attribute__((aligned(4))) void * gm_f_for_iterator_cc5qo7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_for_iterator_cc5qo7n F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    gm_tl874t2atnlh3 gm_l2; /* span */
    void * gm_l3; /* tys */
    uint32_t gm_l4; /* yield_eff */
    uint64_t gm_l5; /* start */
    void * gm_l6; /* call */
    gm_b16_8 gm_l7; /* bound */
    void * gm_l8; /* b */
    void * gm_l9; /* t */
    gm_tnpifv20irnph gm_l10; /* effects */
    uint32_t gm_l12; /* id */
    void * gm_l13; /* c */
    gm_b16_8 gm_l17; /* <tmp> */
    uint64_t gm_l18; /* <tmp> */
    gm_tiilmfd16v3fc gm_l19; /* e */
    void * gm_l20; /* e */
    gm_tiilmfd16v3fc gm_l21; /* eref */
    gm_t88rcucg1b7uk gm_l22; /* elem */
    gm_t88rcucg1b7uk gm_l23; /* t */
    uint64_t gm_l24; /* i */
    void * gm_l25; /* e */
    gm_t88rcucg1b7uk gm_l26; /* result_ty */
    gm_th2lqbo77pvsc gm_l28; /* label_name */
    gm_t08olq97rscn3 gm_l29; /* l */
    uint32_t gm_l30; /* label */
    uint32_t gm_l31; /* hid */
    uint32_t gm_l33; /* fn_id */
    uint32_t gm_l34; /* xid */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    void * gm_l41; /* pat */
    void * gm_l42; /* body */
    void * gm_l44; /* m */
    void * gm_l49; /* w */
    GM_STACK_CHECK(&F, 4897u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l50;
    gm_tlehlk3mrhb8h gm_l51;
    void * gm_l52;
    void * gm_l53;
    {
        void * t43 = gm_l1;
        gm_tl874t2atnlh3 t44 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t43) + 104));
        gm_l2 = t44;
        void * t45 = gm_l0;
        void * t46 = GM_LD(void *, (((uint8_t *)t45) + 384));
        void * t47 = (void *)(((uint8_t *)t46) + 8);
        gm_l3 = t47;
        void * t48 = gm_l0;
        void * t49 = GM_LD(void *, (((uint8_t *)t48) + 384));
        uint8_t t50 = (uint8_t)(((((uint8_t *)t49) + 2220))[4] != 0);
        if (t50) {
            uint32_t t51 = GM_LD(uint32_t, (((uint8_t *)t49) + 2220));
            gm_l4 = t51;
        } else {
            void * t52 = gm_l0;
            gm_tl874t2atnlh3 t53 = gm_l2;
            gm_b16_8 t54;
            GM_ST(void *, (uint8_t *)&t54, (void *)(gm_sa39b9bt4jpna));
            GM_ST(uintptr_t, (uint8_t *)&t54 + 8, (uintptr_t)(35));
            gm_b0_1 t55 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t52, t53, t54);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t56 = gm_l0;
            void * t57 = GM_LD(void *, (((uint8_t *)t56) + 384));
            gm_tl874t2atnlh3 t58 = gm_l2;
            void * t59 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t57, t58);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t59;
            goto gm_fret;
        }
        void * t60 = gm_l0;
        uint64_t t61 = GM_LD(uint64_t, ((((uint8_t *)t60) + 64) + 8));
        gm_l5 = t61;
        void * t62 = gm_l0;
        void * t63 = gm_l1;
        void * t64 = GM_LD(void *, (((uint8_t *)t63) + 56));
        gm_tkn42u7na3t81 t65;
        memset(&t65, 0, sizeof t65);
        void * t66 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t62, t64, t65);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l6 = t66;
        gm_b16_8 t67 = gm_f_empty_slice_vj3ckdj_2();
        gm_l7 = t67;
        {
            {
                void * t68 = gm_l6;
                uint8_t t69 = GM_LD(uint8_t, ((((uint8_t *)t68) + 8) + 0));
                uint8_t t70 = (uint8_t)(t69 == ((uint8_t)47ULL));
                if (!t70) {
                    goto gm_lb2;
                }
                void * t71 = GM_LD(void *, ((((uint8_t *)t68) + 8) + 8));
                gm_l8 = t71;
                void * t72 = gm_l8;
                uint8_t t73 = (uint8_t)(GM_LD(void *, (((uint8_t *)t72) + 16)) != 0);
                if (!t73) {
                    goto gm_lb2;
                }
                void * t74 = GM_LD(void *, (((uint8_t *)t72) + 16));
                gm_l9 = t74;
                void * t75 = gm_l9;
                {
                    {
                        uint8_t t76 = GM_LD(uint8_t, ((((uint8_t *)t75) + 8) + 0));
                        uint8_t t77 = (uint8_t)(t76 == ((uint8_t)35ULL));
                        if (!t77) {
                            goto gm_lb4;
                        }
                        gm_l50 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l50 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 17, 50);
                }
gm_lb3:;
                uint8_t t78 = gm_l50;
                if (!t78) {
                    goto gm_lb2;
                }
                void * t79 = gm_l8;
                gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)t79));
                gm_l7 = t80;
                void * t81 = gm_l9;
                gm_l6 = t81;
                goto gm_lb1;
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        gm_tnpifv20irnph t82 = gm_f_empty_effects_r0iv3pv();
        gm_l10 = t82;
        void * t83 = gm_l6;
        {
            {
                uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)t83) + 8) + 0));
                uint8_t t85 = (uint8_t)(t84 == ((uint8_t)35ULL));
                if (!t85) {
                    goto gm_lb7;
                }
                memmove(((uint8_t *)&F.l11), ((((uint8_t *)t83) + 8) + 8), 40);
                {
                    {
                        uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                        uint8_t t87 = (uint8_t)(t86 == ((uint8_t)0ULL));
                        if (!t87) {
                            goto gm_lb9;
                        }
                        uint32_t t88 = GM_LD(uint32_t, (((uint8_t *)&F.l11) + 8));
                        gm_l12 = t88;
                        void * t89 = gm_l0;
                        void * t90 = GM_LD(void *, (((uint8_t *)t89) + 384));
                        void * t91 = GM_LD(void *, (((uint8_t *)t90) + 440));
                        uint64_t t92 = GM_LD(uint64_t, ((((uint8_t *)t90) + 440) + 8));
                        uint32_t t93 = gm_l12;
                        if ((uintptr_t)t93 >= (uintptr_t)(t92)) gm_trap_index((uintptr_t)t93, t92, gm_srcoimgd0jo62fr, 24, 36);
                        gm_tnpifv20irnph t94 = GM_LD(gm_tnpifv20irnph, ((((uint8_t *)t91) + (uintptr_t)t93 * 200) + 64));
                        gm_l10 = t94;
                        goto gm_lb8;
                    }
gm_lb9:;
                    {
                        uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&F.l11) + 0));
                        uint8_t t96 = (uint8_t)(t95 == ((uint8_t)2ULL));
                        if (!t96) {
                            goto gm_lb10;
                        }
                        void * t97 = GM_LD(void *, (((uint8_t *)&F.l11) + 8));
                        gm_l13 = t97;
                        void * t98 = gm_l3;
                        void * t99 = gm_l0;
                        void * t100 = (void *)(((uint8_t *)t99) + 440);
                        void * t101 = gm_l0;
                        void * t102 = GM_LD(void *, (((uint8_t *)t101) + 384));
                        void * t103 = gm_l13;
                        gm_t88rcucg1b7uk t104 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t103));
                        gm_t88rcucg1b7uk t105 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t100, t102, t104);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_kind_jcnt4hm((void *)&gm_l51, t98, GM_CONV(gm_csguankko4lmhd, t105));
                        {
                            {
                                {
                                    {
                                        uint8_t t106 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                                        uint8_t t107 = (uint8_t)(t106 == ((uint8_t)15ULL));
                                        if (!t107) {
                                            goto gm_lb14;
                                        }
                                        memmove(((uint8_t *)&F.l14), (((uint8_t *)&gm_l51) + 8), 48);
                                        goto gm_lb13;
                                    }
gm_lb14:;
                                    {
                                        uint8_t t108 = GM_LD(uint8_t, (((uint8_t *)&gm_l51) + 0));
                                        uint8_t t109 = (uint8_t)(t108 == ((uint8_t)16ULL));
                                        if (!t109) {
                                            goto gm_lb15;
                                        }
                                        memmove(((uint8_t *)&F.l14), (((uint8_t *)&gm_l51) + 8), 48);
                                        goto gm_lb13;
                                    }
gm_lb15:;
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_tnpifv20irnph t110 = GM_LD(gm_tnpifv20irnph, (((uint8_t *)&F.l14) + 24));
                                gm_l10 = t110;
                                goto gm_lb11;
                            }
gm_lb12:;
                            {
                                goto gm_lb11;
                            }
gm_lb16:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 25, 29);
                        }
gm_lb11:;
                        goto gm_lb8;
                    }
gm_lb10:;
                    {
                        void * t111 = gm_l0;
                        void * t112 = gm_l1;
                        void * t113 = gm_l6;
                        void * t114 = gm_f_not_an_iterator_au10b3l_sso7d0d((void *)NULL, cx, NULL, t111, t112, t113);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t114;
                        goto gm_fret;
                    }
gm_lb17:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 23, 29);
                }
gm_lb8:;
                goto gm_lb6;
            }
gm_lb7:;
            {
                void * t115 = gm_l0;
                void * t116 = gm_l1;
                void * t117 = gm_l6;
                void * t118 = gm_f_not_an_iterator_au10b3l_sso7d0d((void *)NULL, cx, NULL, t115, t116, t117);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t118;
                goto gm_fret;
            }
gm_lb18:;
            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 22, 5);
        }
gm_lb6:;
    }
    {
        gm_trqfvmjtt4sij t119;
        gm_f_list_084fcd6_sso7d0d((void *)&t119, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l16 = t119;
        gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l10));
        gm_l17 = t120;
        gm_l18 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t121 = gm_l18;
                uint64_t t122 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                uint8_t t123 = (t121 < t122);
                if (!t123) {
                    goto gm_lb19;
                }
                {
                    void * t124 = GM_LD(void *, ((uint8_t *)&gm_l17));
                    uint64_t t125 = GM_LD(uint64_t, (((uint8_t *)&gm_l17) + 8));
                    uint64_t t126 = gm_l18;
                    {
                        {
                            memmove(((uint8_t *)&gm_l19), (((uint8_t *)t124) + (uintptr_t)t126 * 24), 24);
                            uint32_t t127 = GM_LD(uint32_t, ((uint8_t *)&gm_l19));
                            uint32_t t128 = gm_l4;
                            uint8_t t129 = ((t127 == t128));
                            if (t129) {
                                void * t130 = (void *)((uint8_t *)&F.l16);
                                gm_b0_1 t131 = gm_f_push_d1r4h19_sso7d0d((void *)NULL, cx, NULL, t130, &(*(gm_tiilmfd16v3fc *)((uint8_t *)&gm_l19)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb22;
                        }
gm_lb23:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 34, 5);
                    }
gm_lb22:;
                }
gm_lb21:;
                uint64_t t132 = gm_l18;
                uint64_t t133 = (uint64_t)((uint64_t)t132 + (uint64_t)((uint64_t)1ULL));
                gm_l18 = t133;
            }
        }
gm_lb19:;
        uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
        uint8_t t135 = ((t134 == ((uint64_t)0ULL)));
        if (t135) {
            {
                {
                    void * t136 = gm_l0;
                    void * t137 = gm_l1;
                    void * t138 = gm_l6;
                    void * t139 = gm_f_for_each_value_5qklbg7_sso7d0d((void *)NULL, cx, NULL, t136, t137, t138);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l52 = t139;
                    uint8_t t140 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l52)) != 0);
                    if (!t140) {
                        goto gm_lb25;
                    }
                    void * t141 = GM_LD(void *, ((uint8_t *)&gm_l52));
                    gm_l20 = t141;
                    void * t142 = gm_l20;
                    F.ret = t142;
                    goto gm_fret;
                }
gm_lb25:;
            }
gm_lb24:;
            void * t143 = gm_l0;
            void * t144 = gm_l1;
            void * t145 = GM_LD(void *, (((uint8_t *)t144) + 56));
            gm_tl874t2atnlh3 t146 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t145) + 80));
            gm_b16_8 t147;
            GM_ST(void *, (uint8_t *)&t147, (void *)(gm_sigq4ahgd0l2a));
            GM_ST(uintptr_t, (uint8_t *)&t147 + 8, (uintptr_t)(63));
            gm_b0_1 t148 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t143, t146, t147);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t149 = gm_l0;
            void * t150 = GM_LD(void *, (((uint8_t *)t149) + 384));
            gm_tl874t2atnlh3 t151 = gm_l2;
            void * t152 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t150, t151);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t152;
            goto gm_fret;
        }
        uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
        uint8_t t154 = (t153 > ((uint64_t)1ULL));
        if (t154) {
            void * t155 = gm_l0;
            void * t156 = gm_l1;
            void * t157 = GM_LD(void *, (((uint8_t *)t156) + 56));
            gm_tl874t2atnlh3 t158 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t157) + 80));
            gm_b16_8 t159;
            GM_ST(void *, (uint8_t *)&t159, (void *)(gm_sfvnlkgl40moh));
            GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(71));
            gm_b0_1 t160 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t155, t158, t159);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t161 = gm_l0;
            void * t162 = GM_LD(void *, (((uint8_t *)t161) + 384));
            gm_tl874t2atnlh3 t163 = gm_l2;
            void * t164 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t162, t163);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t164;
            goto gm_fret;
        }
    }
    {
        void * t165 = GM_LD(void *, ((uint8_t *)&F.l16));
        uint64_t t166 = GM_LD(uint64_t, (((uint8_t *)&F.l16) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t166)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t166, gm_srcoimgd0jo62fr, 47, 13);
        memmove(((uint8_t *)&gm_l21), (((uint8_t *)t165) + (uintptr_t)((uint64_t)0ULL) * 24), 24);
        void * t167 = gm_l3;
        gm_t88rcucg1b7uk t168 = gm_f_error_ki8i3k6_sso7d0d((void *)NULL, cx, NULL, t167);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t168;
        {
            {
                uint64_t t169 = GM_LD(uint64_t, ((((uint8_t *)&gm_l21) + 8) + 8));
                uint8_t t170 = (t169 > ((uint64_t)0ULL));
                if (!t170) {
                    goto gm_lb27;
                }
                void * t171 = GM_LD(void *, (((uint8_t *)&gm_l21) + 8));
                uint64_t t172 = GM_LD(uint64_t, ((((uint8_t *)&gm_l21) + 8) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t172, gm_srcoimgd0jo62fr, 49, 41);
                uint8_t t173 = GM_LD(uint8_t, ((((uint8_t *)t171) + (uintptr_t)((uint64_t)0ULL) * 40) + 0));
                uint8_t t174 = (uint8_t)(t173 == ((uint8_t)0ULL));
                if (!t174) {
                    goto gm_lb27;
                }
                gm_t88rcucg1b7uk t175 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t171) + (uintptr_t)((uint64_t)0ULL) * 40) + 8));
                gm_l23 = t175;
                gm_t88rcucg1b7uk t176 = gm_l23;
                gm_l22 = t176;
                goto gm_lb26;
            }
gm_lb27:;
        }
gm_lb26:;
        uint64_t t177 = gm_l5;
        gm_l24 = t177;
        {
            for (;;) {
                uint64_t t178 = gm_l24;
                void * t179 = gm_l0;
                uint64_t t180 = GM_LD(uint64_t, ((((uint8_t *)t179) + 64) + 8));
                uint8_t t181 = (t178 < t180);
                if (!t181) {
                    goto gm_lb28;
                }
                {
                    void * t182 = gm_l0;
                    void * t183 = GM_LD(void *, (((uint8_t *)t182) + 64));
                    uint64_t t184 = GM_LD(uint64_t, ((((uint8_t *)t182) + 64) + 8));
                    uint64_t t185 = gm_l24;
                    if ((uintptr_t)t185 >= (uintptr_t)(t184)) gm_trap_index((uintptr_t)t185, t184, gm_srcoimgd0jo62fr, 53, 27);
                    void * t186 = (void *)(((uint8_t *)t183) + (uintptr_t)t185 * 40);
                    void * t187 = (void *)((uint8_t *)&gm_l21);
                    int32_t t188 = gm_f_cmp_ref_8ntrqll(t186, t187);
                    uint8_t t189 = ((t188 == ((int32_t)0LL)));
                    if (t189) {
                        void * t190 = gm_l0;
                        void * t191 = (void *)(((uint8_t *)t190) + 64);
                        uint64_t t192 = gm_l24;
                        gm_tj44oivvogvtl t193;
                        gm_f_remove_vrfdutr((void *)&t193, t191, t192);
                    } else {
                        uint64_t t194 = gm_l24;
                        uint64_t r195; bool o196 = __builtin_add_overflow(t194, ((uint64_t)1ULL), &r195);
                        if (o196) gm_trap("integer overflow in `+`", gm_srcoimgd0jo62fr, 56, 13);
                        uint64_t t197 = r195;
                        gm_l24 = t197;
                    }
                }
gm_lb30:;
            }
        }
gm_lb28:;
        {
            {
                void * t198 = gm_l0;
                void * t199 = gm_l1;
                void * t200 = gm_l6;
                gm_b16_8 t201 = gm_l7;
                gm_t88rcucg1b7uk t202 = gm_l22;
                void * t203 = gm_f_enumerate_loop_5f6m89f_sso7d0d((void *)NULL, cx, NULL, t198, t199, t200, t201, t202);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l53 = t203;
                uint8_t t204 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l53)) != 0);
                if (!t204) {
                    goto gm_lb32;
                }
                void * t205 = GM_LD(void *, ((uint8_t *)&gm_l53));
                gm_l25 = t205;
                void * t206 = gm_l25;
                F.ret = t206;
                goto gm_fret;
            }
gm_lb32:;
        }
gm_lb31:;
    }
    {
        void * t207 = gm_l6;
        gm_t88rcucg1b7uk t208 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t207));
        gm_l26 = t208;
        gm_trqfvmjtt4sij t209;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t209, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l27 = t209;
        void * t210 = (void *)((uint8_t *)&F.l27);
        gm_b16_8 t211 = gm_l7;
        gm_b16_8 t212 = GM_LD(gm_b16_8, ((uint8_t *)&t211));
        gm_b0_1 t213 = gm_f_extend_nkql463_2_sso7d0d((void *)NULL, cx, NULL, t210, t212);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t214 = gm_l0;
        void * t215 = gm_l6;
        void * t216 = (void *)((uint8_t *)&F.l27);
        gm_b0_1 t217 = gm_f_hoist_args_po0rnjr_sso7d0d((void *)NULL, cx, NULL, t214, t215, t216);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t218 = gm_l0;
        gm_b0_1 t219 = gm_f_push_scope_mu7j3lg_sso7d0d((void *)NULL, cx, NULL, t218);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        memset(&gm_l28, 0, sizeof gm_l28);
        {
            {
                {
                    void * t220 = gm_l1;
                    uint8_t t221 = (uint8_t)((((uint8_t *)t220))[32] != 0);
                    if (!t221) {
                        goto gm_lb34;
                    }
                    memmove(((uint8_t *)&gm_l29), ((uint8_t *)t220), 32);
                }
                {
                    void * t222 = gm_l0;
                    gm_b16_8 t223 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l29));
                    gm_tl874t2atnlh3 t224 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l29) + 16));
                    gm_tcjjkn504rre8 t225;
                    memset(&t225, 0, sizeof t225);
                    GM_ST(uint8_t, ((uint8_t *)&t225 + 0), ((uint8_t)2ULL));
                    gm_b0_1 t226 = gm_f_declare_3l5mhoj_sso7d0d((void *)NULL, cx, NULL, t222, t223, &t225, t224);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    gm_b16_8 t227 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l29));
                    GM_ST(uint8_t, (uint8_t *)&gm_l28 + 17, 0);
                    GM_ST(uint16_t, (uint8_t *)&gm_l28 + 18, 0);
                    GM_ST(uint32_t, (uint8_t *)&gm_l28 + 20, 0);
                    GM_ST(gm_b16_8, ((uint8_t *)&gm_l28), t227);
                    ((uint8_t *)&gm_l28)[16] = 1;
                }
                goto gm_lb33;
            }
gm_lb34:;
        }
gm_lb33:;
        void * t228 = gm_l0;
        gm_t88rcucg1b7uk t229 = gm_l26;
        gm_t1qr0p6kln6tf t230;
        GM_ST(uint8_t, (uint8_t *)&t230 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t230 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t230 + 8, 0);
        GM_ST(uint8_t, ((uint8_t *)&t230 + 0), ((uint8_t)1ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t230 + 4), t229);
        uint32_t t231 = gm_f_new_label_3207tcb_sso7d0d((void *)NULL, cx, NULL, t228, &(*(gm_th2lqbo77pvsc *)((uint8_t *)&gm_l28)), ((uint8_t)1), t230);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l30 = t231;
        void * t232 = gm_l0;
        void * t233 = GM_LD(void *, (((uint8_t *)t232) + 384));
        uint64_t t234 = GM_LD(uint64_t, ((((uint8_t *)t233) + 600) + 8));
        if (!((uint64_t)(t234) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srcoimgd0jo62fr, 72, 12);
        uint32_t t235 = (uint32_t)t234;
        gm_l31 = t235;
        void * t236 = gm_l0;
        void * t237 = GM_LD(void *, (((uint8_t *)t236) + 384));
        void * t238 = (void *)(((uint8_t *)t237) + 600);
        gm_tiilmfd16v3fc t239 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l21));
        gm_b16_8 t240 = gm_f_empty_slice_d914i5u();
        gm_t1cs2fjnrqap1 t241;
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t241 + 0), t239);
        GM_ST(gm_b16_8, ((uint8_t *)&t241 + 24), t240);
        gm_b0_1 t242 = gm_f_push_bu0mlkm_sso7d0d((void *)NULL, cx, NULL, t238, &t241);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t243;
        gm_f_list_af74s0q_sso7d0d((void *)&t243, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l32 = t243;
        void * t244 = (void *)((uint8_t *)&F.l32);
        gm_b16_8 t245;
        GM_ST(void *, (uint8_t *)&t245, (void *)(gm_sc0gdocdik6sv));
        GM_ST(uintptr_t, (uint8_t *)&t245 + 8, (uintptr_t)(6));
        gm_t88rcucg1b7uk t246 = gm_l22;
        gm_tl874t2atnlh3 t247 = gm_l2;
        gm_t9805qtonbsag t248;
        memset(&t248, 0, sizeof t248);
        gm_t5v0c8ia6a5mo t249;
        GM_ST(uint8_t, (uint8_t *)&t249 + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&t249 + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&t249 + 52, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t249 + 0), t245);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t249 + 16), t246);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t249 + 20), t247);
        GM_ST(void *, ((uint8_t *)&t249 + 32), ((void *)0));
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t249 + 40), t248);
        GM_ST(uint8_t, ((uint8_t *)&t249 + 48), ((uint8_t)0));
        gm_b0_1 t250 = gm_f_push_o8u01sh_sso7d0d((void *)NULL, cx, NULL, t244, &t249);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t251 = gm_l0;
        void * t252 = GM_LD(void *, (((uint8_t *)t251) + 384));
        gm_b16_8 t253;
        GM_ST(void *, (uint8_t *)&t253, (void *)(gm_ss7qhfi2s00na));
        GM_ST(uintptr_t, (uint8_t *)&t253 + 8, (uintptr_t)(10));
        gm_tl874t2atnlh3 t254 = gm_l2;
        void * t255 = gm_l0;
        uint64_t t256 = GM_LD(uint64_t, (((uint8_t *)t255) + 392));
        gm_b16_8 t257 = GM_LD(gm_b16_8, ((uint8_t *)&F.l32));
        void * t258 = gm_l3;
        gm_t9qkh0rsooc8d t259;
        GM_ST(uint8_t, ((uint8_t *)&t259 + 0), ((uint8_t)2ULL));
        gm_t88rcucg1b7uk t260 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t258);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t261 = gm_f_empty_effects_r0iv3pv();
        uint32_t t262 = gm_f_new_nested_fn_r5u4ioo_sso7d0d((void *)NULL, cx, NULL, t252, t259, t253, t254, t256, t257, t260, t261);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l33 = t262;
    }
    {
        void * t263 = gm_l0;
        uint32_t t264 = gm_l33;
        void * t265 = gm_l3;
        gm_t88rcucg1b7uk t266 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t265);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tnpifv20irnph t267 = gm_f_empty_effects_r0iv3pv();
        gm_b0_1 t268 = gm_f_enter_fn_vo5kel1_sso7d0d((void *)NULL, cx, NULL, t263, t264, t266, t267);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t269 = gm_l0;
        uint32_t t270 = gm_l31;
        gm_t9805qtonbsag t271;
        GM_ST(uint8_t, (uint8_t *)&t271 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t271 + 6, 0);
        GM_ST(uint32_t, ((uint8_t *)&t271), t270);
        ((uint8_t *)&t271)[4] = 1;
        gm_t9805qtonbsag t272;
        memset(&t272, 0, sizeof t272);
        gm_tkn42u7na3t81 t273;
        memset(&t273, 0, sizeof t273);
        uint32_t t274 = gm_l30;
        gm_th2lqbo77pvsc t275 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l28));
        gm_tuanp0jbrlb6j t276;
        GM_ST(uint32_t, (uint8_t *)&t276 + 28, 0);
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t276 + 0), t275);
        GM_ST(uint32_t, ((uint8_t *)&t276 + 24), t274);
        gm_tjvtgq0p0sehv t277;
        GM_ST(uint8_t, (uint8_t *)&t277 + 33, 0);
        GM_ST(uint16_t, (uint8_t *)&t277 + 34, 0);
        GM_ST(uint32_t, (uint8_t *)&t277 + 36, 0);
        GM_ST(gm_tuanp0jbrlb6j, ((uint8_t *)&t277), t276);
        ((uint8_t *)&t277)[32] = 1;
        gm_t88rcucg1b7uk t278 = gm_l26;
        gm_tkn42u7na3t81 t279;
        GM_ST(uint8_t, (uint8_t *)&t279 + 5, 0);
        GM_ST(uint16_t, (uint8_t *)&t279 + 6, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t279), t278);
        ((uint8_t *)&t279)[4] = 1;
        gm_tiilmfd16v3fc t280 = GM_LD(gm_tiilmfd16v3fc, ((uint8_t *)&gm_l21));
        gm_tqu3m2l3n8mnc t281;
        GM_ST(uint8_t, (uint8_t *)&t281 + 25, 0);
        GM_ST(uint16_t, (uint8_t *)&t281 + 26, 0);
        GM_ST(uint32_t, (uint8_t *)&t281 + 28, 0);
        GM_ST(gm_tiilmfd16v3fc, ((uint8_t *)&t281), t280);
        ((uint8_t *)&t281)[24] = 1;
        gm_t9qkh0rsooc8d t282;
        GM_ST(uint8_t, ((uint8_t *)&t282 + 0), ((uint8_t)1ULL));
        gm_tnqmlaad6uchl t283;
        GM_ST(uint8_t, (uint8_t *)&t283 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t283 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t283 + 28, 0);
        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t283 + 0), t282);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t283 + 4), t271);
        GM_ST(gm_t9805qtonbsag, ((uint8_t *)&t283 + 12), t272);
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t283 + 20), t273);
        GM_ST(gm_tjvtgq0p0sehv, ((uint8_t *)&t283 + 32), t277);
        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t283 + 72), t279);
        GM_ST(gm_tqu3m2l3n8mnc, ((uint8_t *)&t283 + 80), t281);
        gm_t403eokj7ifg9 t284;
        GM_ST(uint8_t, (uint8_t *)&t284 + 113, 0);
        GM_ST(uint16_t, (uint8_t *)&t284 + 114, 0);
        GM_ST(uint32_t, (uint8_t *)&t284 + 116, 0);
        GM_ST(gm_tnqmlaad6uchl, ((uint8_t *)&t284), t283);
        ((uint8_t *)&t284)[112] = 1;
        GM_ST(gm_t403eokj7ifg9, (((uint8_t *)t269) + 184), t284);
        void * t285 = gm_l0;
        gm_b16_8 t286;
        GM_ST(void *, (uint8_t *)&t286, (void *)(gm_sc0gdocdik6sv));
        GM_ST(uintptr_t, (uint8_t *)&t286 + 8, (uintptr_t)(6));
        gm_t88rcucg1b7uk t287 = gm_l22;
        gm_tl874t2atnlh3 t288 = gm_l2;
        uint32_t t289 = gm_f_new_local_003h9es_sso7d0d((void *)NULL, cx, NULL, t285, t286, t287, ((uint8_t)0), t288);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l34 = t289;
        void * t290 = gm_l1;
        void * t291 = GM_LD(void *, (((uint8_t *)t290) + 40));
        uint64_t t292 = GM_LD(uint64_t, ((((uint8_t *)t290) + 40) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t292)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t292, gm_srcoimgd0jo62fr, 82, 16);
        memmove(((uint8_t *)&F.l35), (((uint8_t *)t291) + (uintptr_t)((uint64_t)0ULL) * 64), 64);
        void * t293 = gm_l1;
        uint64_t t294 = GM_LD(uint64_t, ((((uint8_t *)t293) + 40) + 8));
        uint8_t t295 = (!(t294 == ((uint64_t)1ULL)));
        if (t295) {
            {
                gm_trqfvmjtt4sij t296;
                gm_f_list_ttksl9g_sso7d0d((void *)&t296, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l36 = t296;
            }
            void * t297 = gm_l1;
            gm_b16_8 t298 = GM_LD(gm_b16_8, (((uint8_t *)t297) + 40));
            gm_l37 = t298;
            gm_l38 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t299 = gm_l38;
                    uint64_t t300 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                    uint8_t t301 = (t299 < t300);
                    if (!t301) {
                        goto gm_lb35;
                    }
                    {
                        void * t302 = GM_LD(void *, ((uint8_t *)&gm_l37));
                        uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                        uint64_t t304 = gm_l38;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l39), (((uint8_t *)t302) + (uintptr_t)t304 * 64), 64);
                                }
                                {
                                    void * t305 = (void *)((uint8_t *)&F.l36);
                                    gm_t1s75i08qtptd t306;
                                    memset(&t306, 0, sizeof t306);
                                    gm_tl874t2atnlh3 t307 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l39) + 48));
                                    gm_tchftectkig9o t308 = GM_LD(gm_tchftectkig9o, ((uint8_t *)&F.l39));
                                    gm_tadebv0hfcfqk t309;
                                    GM_ST(uint32_t, (uint8_t *)&t309 + 116, 0);
                                    GM_ST(gm_t1s75i08qtptd, ((uint8_t *)&t309 + 0), t306);
                                    GM_ST(gm_tchftectkig9o, ((uint8_t *)&t309 + 40), t308);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t309 + 104), t307);
                                    gm_b0_1 t310 = gm_f_push_l74t9rq_sso7d0d((void *)NULL, cx, NULL, t305, &t309);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb38;
                            }
gm_lb39:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 85, 9);
                        }
gm_lb38:;
                    }
gm_lb37:;
                    uint64_t t311 = gm_l38;
                    uint64_t t312 = (uint64_t)((uint64_t)t311 + (uint64_t)((uint64_t)1ULL));
                    gm_l38 = t312;
                }
            }
gm_lb35:;
            {
                void * t313 = gm_l1;
                void * t314 = GM_LD(void *, (((uint8_t *)t313) + 40));
                uint64_t t315 = GM_LD(uint64_t, ((((uint8_t *)t313) + 40) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t315)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t315, gm_srcoimgd0jo62fr, 86, 35);
                uint32_t t316 = GM_LD(uint32_t, (((uint8_t *)t314) + (uintptr_t)((uint64_t)0ULL) * 64));
                gm_b16_8 t317 = GM_LD(gm_b16_8, ((uint8_t *)&F.l36));
                void * t318 = gm_l1;
                void * t319 = GM_LD(void *, (((uint8_t *)t318) + 40));
                uint64_t t320 = GM_LD(uint64_t, ((((uint8_t *)t318) + 40) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t320)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t320, gm_srcoimgd0jo62fr, 86, 81);
                gm_tl874t2atnlh3 t321 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t319) + (uintptr_t)((uint64_t)0ULL) * 64) + 48));
                gm_t672h5ilhuiqu t322;
                GM_ST(uint8_t, (uint8_t *)&t322 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t322 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t322 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t322 + 24, 0);
                GM_ST(uint64_t, (uint8_t *)&t322 + 32, 0);
                GM_ST(uint8_t, ((uint8_t *)&t322 + 0), ((uint8_t)9ULL));
                GM_ST(gm_b16_8, ((uint8_t *)&t322 + 8), t317);
                gm_tchftectkig9o t323;
                GM_ST(uint32_t, (uint8_t *)&t323 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t323 + 60, 0);
                GM_ST(uint32_t, ((uint8_t *)&t323 + 0), t316);
                GM_ST(gm_t672h5ilhuiqu, ((uint8_t *)&t323 + 8), t322);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t323 + 48), t321);
                F.l35 = t323;
            }
        }
    }
    {
        gm_trqfvmjtt4sij t324;
        gm_f_list_6l26q4a_sso7d0d((void *)&t324, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l40 = t324;
        void * t325 = gm_l0;
        void * t326 = (void *)((uint8_t *)&F.l35);
        gm_t88rcucg1b7uk t327 = gm_l22;
        void * t328 = (void *)((uint8_t *)&F.l40);
        gm_t9qkh0rsooc8d t329;
        GM_ST(uint8_t, ((uint8_t *)&t329 + 0), ((uint8_t)1ULL));
        void * t330 = gm_f_pattern_5gn6kid_sso7d0d((void *)NULL, cx, NULL, t325, t326, t327, t329, t328);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l41 = t330;
        {
            {
                void * t331 = gm_l3;
                gm_t88rcucg1b7uk t332 = gm_l22;
                uint8_t t333 = gm_f_is_error_8k27gd1(t331, GM_CONV(gm_csguankko4lmhd, t332));
                uint8_t t334 = (uint8_t)!t333;
                if (!t334) {
                    goto gm_lb41;
                }
                void * t335 = gm_l0;
                void * t336 = GM_LD(void *, (((uint8_t *)t335) + 384));
                void * t337 = gm_l41;
                uint8_t t338 = gm_f_irrefutable_lpkmeii_sso7d0d((void *)NULL, cx, NULL, t336, t337);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                uint8_t t339 = (uint8_t)!t338;
                if (!t339) {
                    goto gm_lb41;
                }
                void * t340 = gm_l0;
                gm_tl874t2atnlh3 t341 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l35) + 48));
                gm_b16_8 t342;
                GM_ST(void *, (uint8_t *)&t342, (void *)(gm_so4k586t2v79t));
                GM_ST(uintptr_t, (uint8_t *)&t342 + 8, (uintptr_t)(63));
                gm_b0_1 t343 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t340, t341, t342);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb40;
            }
gm_lb41:;
        }
gm_lb40:;
        void * t344 = gm_l0;
        void * t345 = (void *)((uint8_t *)&F.l40);
        gm_b0_1 t346 = gm_f_declare_binds_rk1ncsj_sso7d0d((void *)NULL, cx, NULL, t344, t345);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t347 = gm_l0;
        void * t348 = gm_l1;
        void * t349 = (void *)(((uint8_t *)t348) + 64);
        void * t350 = gm_f_block_q09sn1p_sso7d0d((void *)NULL, cx, NULL, t347, t349, ((uint8_t)0));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l42 = t350;
        gm_trqfvmjtt4sij t351;
        gm_f_list_58nr42v_2_sso7d0d((void *)&t351, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l43 = t351;
        void * t352 = (void *)((uint8_t *)&F.l43);
        void * t353 = gm_l41;
        void * t354 = gm_l42;
        gm_tbbqefuhv2r8h t355;
        GM_ST(void *, ((uint8_t *)&t355 + 0), t353);
        GM_ST(void *, ((uint8_t *)&t355 + 8), ((void *)0));
        GM_ST(void *, ((uint8_t *)&t355 + 16), t354);
        gm_b0_1 t356 = gm_f_push_bpovr2k_2_sso7d0d((void *)NULL, cx, NULL, t352, &t355);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t357 = gm_l3;
        gm_t88rcucg1b7uk t358 = gm_f_unit_2age34u_sso7d0d((void *)NULL, cx, NULL, t357);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t359 = gm_l22;
        uint32_t t360 = gm_l34;
        gm_tl874t2atnlh3 t361 = gm_l2;
        gm_t2utdmquh0c0o t362;
        memset(&t362, 0, sizeof t362);
        GM_ST(uint8_t, ((uint8_t *)&t362 + 0), ((uint8_t)15ULL));
        GM_ST(uint32_t, ((uint8_t *)&t362 + 8), t360);
        void * t363 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t359, &t362, t361);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t364 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
        gm_tkaapcii86udk t365;
        GM_ST(void *, ((uint8_t *)&t365 + 0), t363);
        GM_ST(gm_b16_8, ((uint8_t *)&t365 + 8), t364);
        gm_tl874t2atnlh3 t366 = gm_l2;
        gm_t2utdmquh0c0o t367;
        memset(&t367, 0, sizeof t367);
        GM_ST(uint8_t, ((uint8_t *)&t367 + 0), ((uint8_t)45ULL));
        GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t367 + 8), t365);
        void * t368 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t358, &t367, t366);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l44 = t368;
        void * t369 = gm_l0;
        gm_f_exit_fn_kj6vbu8((void *)&F.l45, t369);
        void * t370 = gm_l0;
        void * t371 = (void *)(((uint8_t *)t370) + 64);
        gm_b16_8 t372 = GM_LD(gm_b16_8, (((uint8_t *)&F.l45) + 16));
        gm_b16_8 t373 = GM_LD(gm_b16_8, ((uint8_t *)&t372));
        gm_b0_1 t374 = gm_f_extend_43vto3v_sso7d0d((void *)NULL, cx, NULL, t371, t373);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t375 = gm_l0;
        void * t376 = GM_LD(void *, (((uint8_t *)t375) + 384));
        void * t377 = GM_LD(void *, (((uint8_t *)t376) + 480));
        uint64_t t378 = GM_LD(uint64_t, ((((uint8_t *)t376) + 480) + 8));
        uint32_t t379 = gm_l33;
        if ((uintptr_t)t379 >= (uintptr_t)(t378)) gm_trap_index((uintptr_t)t379, t378, gm_srcoimgd0jo62fr, 100, 5);
        void * t380 = gm_l0;
        gm_t9805qtonbsag t381 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t380) + 160));
        GM_ST(gm_t9805qtonbsag, ((((uint8_t *)t377) + (uintptr_t)t379 * 64) + 48), t381);
        gm_trqfvmjtt4sij t382;
        gm_f_list_go2qg0b_sso7d0d((void *)&t382, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l46 = t382;
        void * t383 = (void *)((uint8_t *)&F.l46);
        uint32_t t384 = gm_l34;
        gm_b0_1 t385 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t383, t384);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t386 = gm_l0;
        void * t387 = (void *)(((uint8_t *)t386) + 960);
        uint32_t t388 = gm_l33;
        gm_b16_8 t389 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
        gm_b16_8 t390 = GM_LD(gm_b16_8, ((uint8_t *)&F.l45));
        void * t391 = gm_l44;
        gm_tl93vjpcesj48 t392;
        GM_ST(uint32_t, (uint8_t *)&t392 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t392 + 0), t388);
        GM_ST(gm_b16_8, ((uint8_t *)&t392 + 8), t389);
        GM_ST(gm_b16_8, ((uint8_t *)&t392 + 24), t390);
        GM_ST(void *, ((uint8_t *)&t392 + 40), t391);
        gm_b0_1 t393 = gm_f_push_jd7smj6_sso7d0d((void *)NULL, cx, NULL, t387, &t392);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t394 = gm_l0;
        void * t395 = (void *)(((uint8_t *)t394) + 104);
        gm_te5gbhu3us3k4 t396;
        gm_f_pop_ruvva9t((void *)&t396, t395);
        void * t397 = gm_l0;
        uint32_t t398 = gm_l30;
        uint8_t t399 = gm_f_forget_label_breaks_vl4mn72(t397, t398);
        void * t400 = gm_l0;
        gm_f_pop_scope_g5j7o4e(t400);
        gm_trqfvmjtt4sij t401;
        gm_f_list_go2qg0b_sso7d0d((void *)&t401, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l47 = t401;
        void * t402 = (void *)((uint8_t *)&F.l47);
        uint32_t t403 = gm_l33;
        gm_b0_1 t404 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t402, t403);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t405 = gm_l0;
        void * t406 = GM_LD(void *, (((uint8_t *)t405) + 384));
        void * t407 = GM_LD(void *, (((uint8_t *)t406) + 600));
        uint64_t t408 = GM_LD(uint64_t, ((((uint8_t *)t406) + 600) + 8));
        uint32_t t409 = gm_l31;
        if ((uintptr_t)t409 >= (uintptr_t)(t408)) gm_trap_index((uintptr_t)t409, t408, gm_srcoimgd0jo62fr, 109, 5);
        gm_b16_8 t410 = GM_LD(gm_b16_8, ((uint8_t *)&F.l47));
        GM_ST(gm_b16_8, ((((uint8_t *)t407) + (uintptr_t)t409 * 40) + 24), t410);
        gm_trqfvmjtt4sij t411;
        gm_f_list_p0pjtrh_sso7d0d((void *)&t411, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l48 = t411;
        void * t412 = (void *)((uint8_t *)&F.l48);
        void * t413 = gm_l3;
        uint32_t t414 = gm_l31;
        gm_tlehlk3mrhb8h t415;
        memset(&t415, 0, sizeof t415);
        GM_ST(uint8_t, ((uint8_t *)&t415 + 0), ((uint8_t)26ULL));
        GM_ST(uint32_t, ((uint8_t *)&t415 + 8), t414);
        gm_t88rcucg1b7uk t416 = gm_f_intern_ia19mhl_sso7d0d((void *)NULL, cx, NULL, t413, &t415);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t417 = gm_l31;
        gm_tl874t2atnlh3 t418 = gm_l2;
        gm_t2utdmquh0c0o t419;
        memset(&t419, 0, sizeof t419);
        GM_ST(uint8_t, ((uint8_t *)&t419 + 0), ((uint8_t)29ULL));
        GM_ST(uint32_t, ((uint8_t *)&t419 + 8), t417);
        void * t420 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t416, &t419, t418);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t4lnf71mruqpt t421;
        GM_ST(uint8_t, (uint8_t *)&t421 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t421 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t421 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t421 + 16, 0);
        GM_ST(uint64_t, (uint8_t *)&t421 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t421 + 0), ((uint8_t)0ULL));
        GM_ST(void *, ((uint8_t *)&t421 + 8), t420);
        gm_b0_1 t422 = gm_f_push_f5fsh94_sso7d0d((void *)NULL, cx, NULL, t412, &t421);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t88rcucg1b7uk t423 = gm_l26;
        uint32_t t424 = gm_l30;
        gm_b16_8 t425 = GM_LD(gm_b16_8, ((uint8_t *)&F.l48));
        void * t426 = gm_l6;
        gm_t710lsrq1m8gk t427;
        GM_ST(uint32_t, (uint8_t *)&t427 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t427 + 0), t424);
        GM_ST(gm_b16_8, ((uint8_t *)&t427 + 8), t425);
        GM_ST(void *, ((uint8_t *)&t427 + 24), ((void *)0));
        GM_ST(void *, ((uint8_t *)&t427 + 32), t426);
        gm_tl874t2atnlh3 t428 = gm_l2;
        gm_t2utdmquh0c0o t429;
        GM_ST(uint8_t, (uint8_t *)&t429 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t429 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t429 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t429 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t429 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t429 + 0), ((uint8_t)60ULL));
        GM_ST(gm_t710lsrq1m8gk, ((uint8_t *)&t429 + 8), t427);
        void * t430 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t423, &t429, t428);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l49 = t430;
    }
    {
        uint64_t t431 = GM_LD(uint64_t, (((uint8_t *)&F.l27) + 8));
        uint8_t t432 = ((t431 == ((uint64_t)0ULL)));
        if (t432) {
            void * t433 = gm_l49;
            F.ret = t433;
            goto gm_fret;
        }
        gm_t88rcucg1b7uk t434 = gm_l26;
        gm_b16_8 t435 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
        void * t436 = gm_l49;
        gm_tl874t2atnlh3 t437 = gm_l2;
        void * t438 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t434, t435, t436, t437);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t438;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_hoist_args_po0rnjr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_hoist_args_po0rnjr F;
    void * gm_l0; /* cx */
    void * gm_l1; /* call */
    void * gm_l2; /* pre */
    gm_b16_8 gm_l3; /* args */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    void * gm_l7; /* a */
    uint32_t gm_l8; /* t */
    void * gm_l9; /* v */
    GM_STACK_CHECK(&F, 475u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l10;
    {
        {
            void * t14 = gm_l1;
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)35ULL));
            if (!t16) {
                goto gm_lb2;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, (((((uint8_t *)t14) + 8) + 8) + 40));
            gm_l3 = t17;
            gm_l5 = ((uint64_t)0ULL);
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            gm_l4 = t18;
            {
                for (;;) {
                    uint64_t t19 = gm_l5;
                    uint64_t t20 = gm_l4;
                    uint8_t t21 = (t19 < t20);
                    if (!t21) {
                        goto gm_lb3;
                    }
                    {
                        {
                            {
                                uint64_t t22 = gm_l5;
                                gm_l6 = t22;
                                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t25 = gm_l6;
                                void * t26 = (void *)(((uint8_t *)t23) + (uintptr_t)t25 * 88);
                                gm_l7 = t26;
                                void * t27 = gm_l7;
                                {
                                    {
                                        uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 0));
                                        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
                                        if (!t29) {
                                            goto gm_lb9;
                                        }
                                        gm_l10 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 0));
                                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)4ULL));
                                        if (!t31) {
                                            goto gm_lb10;
                                        }
                                        gm_l10 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    {
                                        uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 0));
                                        uint8_t t33 = (uint8_t)(t32 == ((uint8_t)3ULL));
                                        if (!t33) {
                                            goto gm_lb11;
                                        }
                                        gm_l10 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb11:;
                                    {
                                        gm_l10 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb12:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 160, 12);
                                }
gm_lb8:;
                                uint8_t t34 = gm_l10;
                                if (t34) {
                                    goto gm_lb5;
                                }
                                void * t35 = gm_l0;
                                void * t36 = gm_l7;
                                void * t37 = gm_l2;
                                gm_b0_1 t38 = gm_f_lift_temps_7c6gk6l((void *)NULL, cx, NULL, t35, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t39 = gm_l0;
                                void * t40 = gm_l7;
                                gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t40));
                                void * t42 = gm_l7;
                                gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t42) + 72));
                                uint32_t t44 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t39, t41, t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l8 = t44;
                                {
                                    void * t45 = gm_l7;
                                    void * t46 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &(*(gm_tu9od693vb52r *)((uint8_t *)t45)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1umgjqrbkf)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l9 = t46;
                                }
                                {
                                    void * t47 = gm_l7;
                                    void * t48 = gm_l7;
                                    gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t48));
                                    uint32_t t50 = gm_l8;
                                    void * t51 = gm_l7;
                                    gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t51) + 72));
                                    gm_t2utdmquh0c0o t53;
                                    memset(&t53, 0, sizeof t53);
                                    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)15ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t53 + 8), t50);
                                    void * t54 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t49, &t53, t52);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    memmove(((uint8_t *)t47), ((uint8_t *)t54), 88);
                                }
                                {
                                    void * t55 = gm_l2;
                                    uint32_t t56 = gm_l8;
                                    void * t57 = gm_l9;
                                    gm_ttggq7ng4kp3p t58;
                                    GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t58 + 0), t56);
                                    GM_ST(void *, ((uint8_t *)&t58 + 8), t57);
                                    gm_trcmmd12cefb1 t59;
                                    GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t59 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t59 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t59 + 24, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)0ULL));
                                    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t59 + 8), t58);
                                    gm_b0_1 t60 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t55, &t59);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 158, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t61 = gm_l5;
                    uint64_t t62 = (uint64_t)((uint64_t)t61 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t62;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_hoist_args_po0rnjr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_hoist_args_po0rnjr F;
    void * gm_l0; /* cx */
    void * gm_l1; /* call */
    void * gm_l2; /* pre */
    gm_b16_8 gm_l3; /* args */
    uint64_t gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    void * gm_l7; /* a */
    uint32_t gm_l8; /* t */
    void * gm_l9; /* v */
    GM_STACK_CHECK(&F, 475u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l10;
    {
        {
            void * t14 = gm_l1;
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)35ULL));
            if (!t16) {
                goto gm_lb2;
            }
            gm_b16_8 t17 = GM_LD(gm_b16_8, (((((uint8_t *)t14) + 8) + 8) + 40));
            gm_l3 = t17;
            gm_l5 = ((uint64_t)0ULL);
            uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            gm_l4 = t18;
            {
                for (;;) {
                    uint64_t t19 = gm_l5;
                    uint64_t t20 = gm_l4;
                    uint8_t t21 = (t19 < t20);
                    if (!t21) {
                        goto gm_lb3;
                    }
                    {
                        {
                            {
                                uint64_t t22 = gm_l5;
                                gm_l6 = t22;
                                void * t23 = GM_LD(void *, ((uint8_t *)&gm_l3));
                                uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                                uint64_t t25 = gm_l6;
                                void * t26 = (void *)(((uint8_t *)t23) + (uintptr_t)t25 * 88);
                                gm_l7 = t26;
                                void * t27 = gm_l7;
                                {
                                    {
                                        uint8_t t28 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 0));
                                        uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
                                        if (!t29) {
                                            goto gm_lb9;
                                        }
                                        gm_l10 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    {
                                        uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 0));
                                        uint8_t t31 = (uint8_t)(t30 == ((uint8_t)4ULL));
                                        if (!t31) {
                                            goto gm_lb10;
                                        }
                                        gm_l10 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb10:;
                                    {
                                        uint8_t t32 = GM_LD(uint8_t, ((((uint8_t *)t27) + 8) + 0));
                                        uint8_t t33 = (uint8_t)(t32 == ((uint8_t)3ULL));
                                        if (!t33) {
                                            goto gm_lb11;
                                        }
                                        gm_l10 = ((uint8_t)1);
                                        goto gm_lb8;
                                    }
gm_lb11:;
                                    {
                                        gm_l10 = ((uint8_t)0);
                                        goto gm_lb8;
                                    }
gm_lb12:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 160, 12);
                                }
gm_lb8:;
                                uint8_t t34 = gm_l10;
                                if (t34) {
                                    goto gm_lb5;
                                }
                                void * t35 = gm_l0;
                                void * t36 = gm_l7;
                                void * t37 = gm_l2;
                                gm_b0_1 t38 = gm_f_lift_temps_7c6gk6l_sso7d0d((void *)NULL, cx, NULL, t35, t36, t37);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                void * t39 = gm_l0;
                                void * t40 = gm_l7;
                                gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t40));
                                void * t42 = gm_l7;
                                gm_tl874t2atnlh3 t43 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t42) + 72));
                                uint32_t t44 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t39, t41, t43);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l8 = t44;
                                {
                                    void * t45 = gm_l7;
                                    void * t46 = gm_f_new_ve8bb01_2_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tu9od693vb52r *)((uint8_t *)t45)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k1umgjqrbkf)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l9 = t46;
                                }
                                {
                                    void * t47 = gm_l7;
                                    void * t48 = gm_l7;
                                    gm_t88rcucg1b7uk t49 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t48));
                                    uint32_t t50 = gm_l8;
                                    void * t51 = gm_l7;
                                    gm_tl874t2atnlh3 t52 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t51) + 72));
                                    gm_t2utdmquh0c0o t53;
                                    memset(&t53, 0, sizeof t53);
                                    GM_ST(uint8_t, ((uint8_t *)&t53 + 0), ((uint8_t)15ULL));
                                    GM_ST(uint32_t, ((uint8_t *)&t53 + 8), t50);
                                    void * t54 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t49, &t53, t52);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    memmove(((uint8_t *)t47), ((uint8_t *)t54), 88);
                                }
                                {
                                    void * t55 = gm_l2;
                                    uint32_t t56 = gm_l8;
                                    void * t57 = gm_l9;
                                    gm_ttggq7ng4kp3p t58;
                                    GM_ST(uint32_t, (uint8_t *)&t58 + 4, 0);
                                    GM_ST(uint32_t, ((uint8_t *)&t58 + 0), t56);
                                    GM_ST(void *, ((uint8_t *)&t58 + 8), t57);
                                    gm_trcmmd12cefb1 t59;
                                    GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t59 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t59 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t59 + 24, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)0ULL));
                                    GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t59 + 8), t58);
                                    gm_b0_1 t60 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t55, &t59);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 158, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t61 = gm_l5;
                    uint64_t t62 = (uint64_t)((uint64_t)t61 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t62;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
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
__attribute__((aligned(4))) void gm_f_hoist_iter_value_cs229ip(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_hoist_iter_value_cs229ip F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    uint8_t gm_l2; /* receiver */
    void * gm_l4; /* x */
    void * gm_l5; /* base */
    gm_t08olq97rscn3 gm_l6; /* name */
    void * gm_l8; /* base */
    uint32_t gm_l9; /* index */
    gm_tl874t2atnlh3 gm_l10; /* index_span */
    void * gm_l12; /* base */
    void * gm_l13; /* index */
    void * gm_l16; /* x */
    void * gm_l18; /* operand */
    uint64_t gm_l21; /* mark */
    void * gm_l22; /* v */
    gm_t88rcucg1b7uk gm_l23; /* ty */
    uint8_t gm_l24; /* keep_place */
    gm_b16_8 gm_l26; /* name */
    uint32_t gm_l27; /* local */
    GM_STACK_CHECK(&F, 2557u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l28;
    uint8_t gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    gm_tlehlk3mrhb8h gm_l33;
    uint8_t gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    uint8_t gm_l37;
    gm_tlehlk3mrhb8h gm_l38;
    {
        void * t25 = gm_l0;
        void * t26 = gm_l1;
        uint8_t t27 = gm_f_iter_stable_k9c87oo((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t27) {
            void * t28 = gm_l1;
            memmove(gm_out, ((uint8_t *)t28), 96);
            goto gm_fdone;
        }
        memset(&F.l3, 0, sizeof F.l3);
        void * t29 = gm_l1;
        {
            {
                uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t31 = (uint8_t)(t30 == ((uint8_t)9ULL));
                if (!t31) {
                    goto gm_lb2;
                }
                void * t32 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
                gm_l4 = t32;
                void * t33 = gm_l0;
                void * t34 = gm_l4;
                uint8_t t35 = gm_l2;
                gm_f_hoist_iter_value_cs229ip((void *)&(*(gm_t5si4verbkncp *)gm_out), (void *)NULL, cx, NULL, t33, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
gm_lb2:;
            {
                uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t37 = (uint8_t)(t36 == ((uint8_t)6ULL));
                if (!t37) {
                    goto gm_lb3;
                }
                {
                    void * t38 = gm_l1;
                    gm_t5si4verbkncp t39 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)t38));
                    GM_ST(uint8_t, (uint8_t *)&F.l3 + 97, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l3 + 98, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l3 + 100, 0);
                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l3), t39);
                    ((uint8_t *)&F.l3)[96] = 1;
                }
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t41 = (uint8_t)(t40 == ((uint8_t)21ULL));
                if (!t41) {
                    goto gm_lb4;
                }
                void * t42 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
                gm_l5 = t42;
                {
                    memmove(((uint8_t *)&gm_l6), (((((uint8_t *)t29) + 8) + 8) + 8), 32);
                }
                {
                    void * t43 = gm_l0;
                    void * t44 = gm_l5;
                    gm_f_hoist_iter_value_cs229ip((void *)&F.l7, (void *)NULL, cx, NULL, t43, t44, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t45 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l7)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kq6te48ps2f)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t08olq97rscn3 t46 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
                    gm_tioie2ju3q4ul t47;
                    GM_ST(void *, ((uint8_t *)&t47 + 0), t45);
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t47 + 8), t46);
                    void * t48 = gm_l1;
                    gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t48) + 80));
                    gm_tgred596vnmpr t50;
                    GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t50 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t50 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t50 + 48, 0);
                    GM_ST(uint64_t, (uint8_t *)&t50 + 56, 0);
                    GM_ST(uint64_t, (uint8_t *)&t50 + 64, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)21ULL));
                    GM_ST(gm_tioie2ju3q4ul, ((uint8_t *)&t50 + 8), t47);
                    gm_t5si4verbkncp t51;
                    GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t51 + 92, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t51 + 0), ((uint32_t)4294967295ULL));
                    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t51 + 8), t50);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t51 + 80), t49);
                    GM_ST(uint8_t, (uint8_t *)&F.l3 + 97, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l3 + 98, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l3 + 100, 0);
                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l3), t51);
                    ((uint8_t *)&F.l3)[96] = 1;
                }
                goto gm_lb1;
            }
gm_lb4:;
            {
                uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t53 = (uint8_t)(t52 == ((uint8_t)22ULL));
                if (!t53) {
                    goto gm_lb5;
                }
                void * t54 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
                gm_l8 = t54;
                uint32_t t55 = GM_LD(uint32_t, (((((uint8_t *)t29) + 8) + 8) + 8));
                gm_l9 = t55;
                gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t29) + 8) + 8) + 12));
                gm_l10 = t56;
                {
                    void * t57 = gm_l0;
                    void * t58 = gm_l8;
                    gm_f_hoist_iter_value_cs229ip((void *)&F.l11, (void *)NULL, cx, NULL, t57, t58, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t59 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l11)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kukq3ep6ok2)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t60 = gm_l9;
                    gm_tl874t2atnlh3 t61 = gm_l10;
                    gm_tupk62cr6lbdu t62;
                    GM_ST(void *, ((uint8_t *)&t62 + 0), t59);
                    GM_ST(uint32_t, ((uint8_t *)&t62 + 8), t60);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t62 + 12), t61);
                    void * t63 = gm_l1;
                    gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t63) + 80));
                    gm_tgred596vnmpr t65;
                    memset(&t65, 0, sizeof t65);
                    GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)22ULL));
                    GM_ST(gm_tupk62cr6lbdu, ((uint8_t *)&t65 + 8), t62);
                    gm_t5si4verbkncp t66;
                    GM_ST(uint32_t, (uint8_t *)&t66 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t66 + 92, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t66 + 0), ((uint32_t)4294967295ULL));
                    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t66 + 8), t65);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t66 + 80), t64);
                    GM_ST(uint8_t, (uint8_t *)&F.l3 + 97, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l3 + 98, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l3 + 100, 0);
                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l3), t66);
                    ((uint8_t *)&F.l3)[96] = 1;
                }
                goto gm_lb1;
            }
gm_lb5:;
            {
                uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t68 = (uint8_t)(t67 == ((uint8_t)19ULL));
                if (!t68) {
                    goto gm_lb6;
                }
                void * t69 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
                gm_l12 = t69;
                void * t70 = GM_LD(void *, (((((uint8_t *)t29) + 8) + 8) + 8));
                gm_l13 = t70;
                {
                    void * t71 = gm_l0;
                    void * t72 = gm_l12;
                    gm_f_hoist_iter_value_cs229ip((void *)&F.l14, (void *)NULL, cx, NULL, t71, t72, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t73 = gm_l0;
                    void * t74 = gm_l13;
                    gm_f_hoist_iter_value_cs229ip((void *)&F.l15, (void *)NULL, cx, NULL, t73, t74, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t75 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l14)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k8gk4puesad)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t76 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l15)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_killhgomdtd)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t3mf58gv9kf3n t77;
                    GM_ST(void *, ((uint8_t *)&t77 + 0), t75);
                    GM_ST(void *, ((uint8_t *)&t77 + 8), t76);
                    void * t78 = gm_l1;
                    gm_tl874t2atnlh3 t79 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t78) + 80));
                    gm_tgred596vnmpr t80;
                    memset(&t80, 0, sizeof t80);
                    GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)19ULL));
                    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t80 + 8), t77);
                    gm_t5si4verbkncp t81;
                    GM_ST(uint32_t, (uint8_t *)&t81 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t81 + 92, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t81 + 0), ((uint32_t)4294967295ULL));
                    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t81 + 8), t80);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t81 + 80), t79);
                    GM_ST(uint8_t, (uint8_t *)&F.l3 + 97, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l3 + 98, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l3 + 100, 0);
                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l3), t81);
                    ((uint8_t *)&F.l3)[96] = 1;
                }
                goto gm_lb1;
            }
gm_lb6:;
            {
                uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t83 = (uint8_t)(t82 == ((uint8_t)17ULL));
                if (!t83) {
                    goto gm_lb7;
                }
                void * t84 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
                gm_l16 = t84;
                {
                    void * t85 = gm_l0;
                    void * t86 = gm_l16;
                    gm_f_hoist_iter_value_cs229ip((void *)&F.l17, (void *)NULL, cx, NULL, t85, t86, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t87 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l17)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_krlms0mdefs)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t88 = gm_l1;
                    gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t88) + 80));
                    gm_tgred596vnmpr t90;
                    memset(&t90, 0, sizeof t90);
                    GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)17ULL));
                    GM_ST(void *, ((uint8_t *)&t90 + 8), t87);
                    gm_t5si4verbkncp t91;
                    GM_ST(uint32_t, (uint8_t *)&t91 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t91 + 92, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t91 + 0), ((uint32_t)4294967295ULL));
                    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t91 + 8), t90);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t91 + 80), t89);
                    GM_ST(uint8_t, (uint8_t *)&F.l3 + 97, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l3 + 98, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l3 + 100, 0);
                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l3), t91);
                    ((uint8_t *)&F.l3)[96] = 1;
                }
                goto gm_lb1;
            }
gm_lb7:;
            {
                uint8_t t92 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t93 = (uint8_t)(t92 == ((uint8_t)12ULL));
                if (!t93) {
                    goto gm_lb8;
                }
                uint8_t t94 = GM_LD(uint8_t, (((((uint8_t *)t29) + 8) + 8) + 0));
                uint8_t t95 = (uint8_t)(t94 == ((uint8_t)2ULL));
                if (!t95) {
                    goto gm_lb8;
                }
                void * t96 = GM_LD(void *, (((((uint8_t *)t29) + 8) + 8) + 8));
                gm_l18 = t96;
                {
                    void * t97 = gm_l0;
                    void * t98 = gm_l18;
                    gm_f_hoist_iter_value_cs229ip((void *)&F.l19, (void *)NULL, cx, NULL, t97, t98, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    gm_t9qkh0rsooc8d t99;
                    GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)2ULL));
                    void * t100 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l19)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kb8poqrtf7g)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t8ghgl2jj0qha t101;
                    GM_ST(uint8_t, (uint8_t *)&t101 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t101 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t101 + 4, 0);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t101 + 0), t99);
                    GM_ST(void *, ((uint8_t *)&t101 + 8), t100);
                    void * t102 = gm_l1;
                    gm_tl874t2atnlh3 t103 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t102) + 80));
                    gm_tgred596vnmpr t104;
                    memset(&t104, 0, sizeof t104);
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)12ULL));
                    GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t104 + 8), t101);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 92, 0);
                    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 0), ((uint32_t)4294967295ULL));
                    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 8), t104);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 80), t103);
                    goto gm_fdone;
                }
            }
gm_lb8:;
            {
                goto gm_lb1;
            }
gm_lb9:;
            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 309, 5);
        }
gm_lb1:;
    }
    {
        uint8_t t105 = (uint8_t)((((uint8_t *)&F.l3))[96] != 0);
        if (t105) {
            memmove(((uint8_t *)&F.l20), ((uint8_t *)&F.l3), 96);
        } else {
            void * t106 = gm_l1;
            memmove(((uint8_t *)&F.l20), ((uint8_t *)t106), 96);
        }
        void * t107 = gm_l0;
        uint64_t t108 = GM_LD(uint64_t, ((((uint8_t *)t107) + 64) + 8));
        gm_l21 = t108;
        void * t109 = gm_l0;
        void * t110 = (void *)((uint8_t *)&F.l20);
        gm_tkn42u7na3t81 t111;
        memset(&t111, 0, sizeof t111);
        void * t112 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t109, t110, t111);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t112;
        {
            {
                {
                    {
                        uint8_t t113 = GM_LD(uint8_t, ((((uint8_t *)&F.l20) + 8) + 0));
                        uint8_t t114 = (uint8_t)(t113 == ((uint8_t)18ULL));
                        if (!t114) {
                            goto gm_lb13;
                        }
                        gm_l28 = ((uint8_t)1);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        gm_l28 = ((uint8_t)0);
                        goto gm_lb12;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 340, 8);
                }
gm_lb12:;
                uint8_t t115 = gm_l28;
                if (!t115) {
                    goto gm_lb11;
                }
                gm_tl874t2atnlh3 t116 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l20) + 80));
                void * t117 = gm_l0;
                gm_b16_8 t118 = GM_LD(gm_b16_8, (((uint8_t *)t117) + 1080));
                uint8_t t119 = 0;
                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t118) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t118))) + i * 12, ((uint8_t *)&t116))) { t119 = 1; break; }
                uint8_t t120 = (uint8_t)(t119);
                if (!t120) {
                    goto gm_lb11;
                }
                void * t121 = gm_l0;
                void * t122 = (void *)(((uint8_t *)t121) + 64);
                uint64_t t123 = gm_l21;
                gm_f_truncate_ua7l21h(t122, t123);
                void * t124 = gm_l0;
                void * t125 = (void *)((uint8_t *)&F.l20);
                gm_f_hoist_iterator_call_5rmgsce((void *)&(*(gm_t5si4verbkncp *)gm_out), (void *)NULL, cx, NULL, t124, t125);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
gm_lb11:;
        }
gm_lb10:;
        void * t126 = gm_l0;
        void * t127 = (void *)(((uint8_t *)t126) + 440);
        void * t128 = gm_l0;
        void * t129 = GM_LD(void *, (((uint8_t *)t128) + 384));
        void * t130 = gm_l22;
        gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t130));
        gm_t88rcucg1b7uk t132 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t127, t129, t131);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l23 = t132;
        {
            {
                uint8_t t133 = (uint8_t)((((uint8_t *)&F.l3))[96] != 0);
                if (t133) {
                    goto gm_lb16;
                }
                gm_l30 = ((uint8_t)0);
                goto gm_lb15;
            }
gm_lb16:;
            {
                gm_l30 = ((uint8_t)1);
                goto gm_lb15;
            }
gm_lb17:;
            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 345, 19);
        }
gm_lb15:;
        uint8_t t134 = gm_l30;
        if (t134) {
            uint8_t t135 = gm_l2;
            if (t135) {
                gm_l31 = ((uint8_t)1);
            } else {
                void * t136 = gm_l0;
                void * t137 = GM_LD(void *, (((uint8_t *)t136) + 384));
                void * t138 = (void *)(((uint8_t *)t137) + 8);
                gm_t88rcucg1b7uk t139 = gm_l23;
                gm_f_kind_jcnt4hm((void *)&gm_l33, t138, GM_CONV(gm_csguankko4lmhd, t139));
                {
                    {
                        uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l33) + 0));
                        uint8_t t141 = (uint8_t)(t140 == ((uint8_t)11ULL));
                        if (!t141) {
                            goto gm_lb19;
                        }
                        gm_l32 = ((uint8_t)1);
                        goto gm_lb18;
                    }
gm_lb19:;
                    {
                        gm_l32 = ((uint8_t)0);
                        goto gm_lb18;
                    }
gm_lb20:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 345, 54);
                }
gm_lb18:;
                uint8_t t142 = gm_l32;
                gm_l31 = t142;
            }
            uint8_t t143 = gm_l31;
            gm_l29 = t143;
        } else {
            gm_l29 = ((uint8_t)0);
        }
    }
    {
        uint8_t t144 = gm_l29;
        gm_l24 = t144;
        void * t145 = gm_l0;
        void * t146 = GM_LD(void *, (((uint8_t *)t145) + 384));
        void * t147 = (void *)(((uint8_t *)t146) + 8);
        gm_t88rcucg1b7uk t148 = gm_l23;
        uint8_t t149 = gm_f_is_error_8k27gd1(t147, GM_CONV(gm_csguankko4lmhd, t148));
        if (t149) {
            gm_l36 = ((uint8_t)1);
        } else {
            void * t150 = gm_l0;
            void * t151 = GM_LD(void *, (((uint8_t *)t150) + 384));
            void * t152 = (void *)(((uint8_t *)t151) + 8);
            gm_t88rcucg1b7uk t153 = gm_l23;
            uint8_t t154 = gm_f_has_infer_3o82a0b(t152, GM_CONV(gm_csguankko4lmhd, t153));
            gm_l36 = t154;
        }
        uint8_t t155 = gm_l36;
        if (t155) {
            gm_l35 = ((uint8_t)1);
        } else {
            void * t156 = gm_l0;
            void * t157 = GM_LD(void *, (((uint8_t *)t156) + 384));
            void * t158 = (void *)(((uint8_t *)t157) + 8);
            gm_t88rcucg1b7uk t159 = gm_l23;
            gm_f_kind_jcnt4hm((void *)&gm_l38, t158, GM_CONV(gm_csguankko4lmhd, t159));
            {
                {
                    uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                    uint8_t t161 = (uint8_t)(t160 == ((uint8_t)15ULL));
                    if (!t161) {
                        goto gm_lb22;
                    }
                    gm_l37 = ((uint8_t)1);
                    goto gm_lb21;
                }
gm_lb22:;
                {
                    gm_l37 = ((uint8_t)0);
                    goto gm_lb21;
                }
gm_lb23:;
                gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 348, 59);
            }
gm_lb21:;
            uint8_t t162 = gm_l37;
            gm_l35 = t162;
        }
        uint8_t t163 = gm_l35;
        if (t163) {
            gm_l34 = ((uint8_t)1);
        } else {
            uint8_t t164 = gm_l24;
            gm_l34 = t164;
        }
        uint8_t t165 = gm_l34;
        if (t165) {
            memmove(gm_out, ((uint8_t *)&F.l20), 96);
            goto gm_fdone;
        }
        void * t166 = gm_l0;
        memmove(((uint8_t *)&F.l25), (((uint8_t *)t166) + 1280), 40);
        void * t167 = gm_l0;
        gm_trqfvmjtt4sij t168;
        gm_f_list_ir0h3tc_2((void *)&t168, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t167) + 1280), t168);
        void * t169 = gm_l0;
        void * t170 = gm_l22;
        void * t171 = (void *)((uint8_t *)&F.l25);
        gm_b0_1 t172 = gm_f_lift_temps_7c6gk6l((void *)NULL, cx, NULL, t169, t170, t171);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t173 = gm_l0;
        uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)t173) + 8));
        gm_t4ce0jd3tdro4 t175;
        GM_ST(uint64_t, ((uint8_t *)&t175 + 0), t174);
        gm_b16_8 t176 = gm_f_format_t04dp7b((void *)NULL, cx, NULL, t175);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
        gm_l26 = t177;
        void * t178 = gm_l0;
        gm_b16_8 t179 = gm_l26;
        gm_t88rcucg1b7uk t180 = gm_l23;
        void * t181 = gm_l1;
        gm_tl874t2atnlh3 t182 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t181) + 80));
        uint32_t t183 = gm_f_new_local_003h9es((void *)NULL, cx, NULL, t178, t179, t180, ((uint8_t)1), t182);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l27 = t183;
    }
    {
        void * t184 = (void *)((uint8_t *)&F.l25);
        uint32_t t185 = gm_l27;
        void * t186 = gm_l22;
        gm_ttggq7ng4kp3p t187;
        GM_ST(uint32_t, (uint8_t *)&t187 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t187 + 0), t185);
        GM_ST(void *, ((uint8_t *)&t187 + 8), t186);
        gm_trcmmd12cefb1 t188;
        GM_ST(uint8_t, (uint8_t *)&t188 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t188 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t188 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t188 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t188 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t188 + 8), t187);
        gm_b0_1 t189 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t184, &t188);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t190 = gm_l0;
        memmove((((uint8_t *)t190) + 1280), ((uint8_t *)&F.l25), 40);
        void * t191 = gm_l0;
        gm_b16_8 t192 = gm_l26;
        uint32_t t193 = gm_l27;
        void * t194 = gm_l1;
        gm_tl874t2atnlh3 t195 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t194) + 80));
        gm_tcjjkn504rre8 t196;
        memset(&t196, 0, sizeof t196);
        GM_ST(uint8_t, ((uint8_t *)&t196 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t196 + 8), t193);
        gm_b0_1 t197 = gm_f_declare_3l5mhoj((void *)NULL, cx, NULL, t191, t192, &t196, t195);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t198 = gm_l26;
        void * t199 = gm_l1;
        gm_tl874t2atnlh3 t200 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t199) + 80));
        gm_t08olq97rscn3 t201;
        GM_ST(uint32_t, (uint8_t *)&t201 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t201 + 0), t198);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t201 + 16), t200);
        void * t202 = gm_l1;
        gm_tl874t2atnlh3 t203 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t202) + 80));
        gm_tgred596vnmpr t204;
        memset(&t204, 0, sizeof t204);
        GM_ST(uint8_t, ((uint8_t *)&t204 + 0), ((uint8_t)6ULL));
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t204 + 8), t201);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 92, 0);
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 0), ((uint32_t)4294967295ULL));
        GM_ST(gm_tgred596vnmpr, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 8), t204);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 80), t203);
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
__attribute__((aligned(4))) void gm_f_hoist_iter_value_cs229ip_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint8_t a2) {
    struct gm_fr_hoist_iter_value_cs229ip F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    uint8_t gm_l2; /* receiver */
    void * gm_l4; /* x */
    void * gm_l5; /* base */
    gm_t08olq97rscn3 gm_l6; /* name */
    void * gm_l8; /* base */
    uint32_t gm_l9; /* index */
    gm_tl874t2atnlh3 gm_l10; /* index_span */
    void * gm_l12; /* base */
    void * gm_l13; /* index */
    void * gm_l16; /* x */
    void * gm_l18; /* operand */
    uint64_t gm_l21; /* mark */
    void * gm_l22; /* v */
    gm_t88rcucg1b7uk gm_l23; /* ty */
    uint8_t gm_l24; /* keep_place */
    gm_b16_8 gm_l26; /* name */
    uint32_t gm_l27; /* local */
    GM_STACK_CHECK(&F, 2557u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l28;
    uint8_t gm_l29;
    uint8_t gm_l30;
    uint8_t gm_l31;
    uint8_t gm_l32;
    gm_tlehlk3mrhb8h gm_l33;
    uint8_t gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    uint8_t gm_l37;
    gm_tlehlk3mrhb8h gm_l38;
    {
        void * t25 = gm_l0;
        void * t26 = gm_l1;
        uint8_t t27 = gm_f_iter_stable_k9c87oo_sso7d0d((void *)NULL, cx, NULL, t25, t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        if (t27) {
            void * t28 = gm_l1;
            memmove(gm_out, ((uint8_t *)t28), 96);
            goto gm_fdone;
        }
        memset(&F.l3, 0, sizeof F.l3);
        void * t29 = gm_l1;
        {
            {
                uint8_t t30 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t31 = (uint8_t)(t30 == ((uint8_t)9ULL));
                if (!t31) {
                    goto gm_lb2;
                }
                void * t32 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
                gm_l4 = t32;
                void * t33 = gm_l0;
                void * t34 = gm_l4;
                uint8_t t35 = gm_l2;
                gm_f_hoist_iter_value_cs229ip_sso7d0d((void *)&(*(gm_t5si4verbkncp *)gm_out), (void *)NULL, cx, NULL, t33, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
gm_lb2:;
            {
                uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t37 = (uint8_t)(t36 == ((uint8_t)6ULL));
                if (!t37) {
                    goto gm_lb3;
                }
                {
                    void * t38 = gm_l1;
                    gm_t5si4verbkncp t39 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)t38));
                    GM_ST(uint8_t, (uint8_t *)&F.l3 + 97, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l3 + 98, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l3 + 100, 0);
                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l3), t39);
                    ((uint8_t *)&F.l3)[96] = 1;
                }
                goto gm_lb1;
            }
gm_lb3:;
            {
                uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t41 = (uint8_t)(t40 == ((uint8_t)21ULL));
                if (!t41) {
                    goto gm_lb4;
                }
                void * t42 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
                gm_l5 = t42;
                {
                    memmove(((uint8_t *)&gm_l6), (((((uint8_t *)t29) + 8) + 8) + 8), 32);
                }
                {
                    void * t43 = gm_l0;
                    void * t44 = gm_l5;
                    gm_f_hoist_iter_value_cs229ip_sso7d0d((void *)&F.l7, (void *)NULL, cx, NULL, t43, t44, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t45 = gm_f_new_ve8bb01_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l7)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kq6te48ps2f)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t08olq97rscn3 t46 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l6));
                    gm_tioie2ju3q4ul t47;
                    GM_ST(void *, ((uint8_t *)&t47 + 0), t45);
                    GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t47 + 8), t46);
                    void * t48 = gm_l1;
                    gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t48) + 80));
                    gm_tgred596vnmpr t50;
                    GM_ST(uint8_t, (uint8_t *)&t50 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t50 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t50 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t50 + 48, 0);
                    GM_ST(uint64_t, (uint8_t *)&t50 + 56, 0);
                    GM_ST(uint64_t, (uint8_t *)&t50 + 64, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)21ULL));
                    GM_ST(gm_tioie2ju3q4ul, ((uint8_t *)&t50 + 8), t47);
                    gm_t5si4verbkncp t51;
                    GM_ST(uint32_t, (uint8_t *)&t51 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t51 + 92, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t51 + 0), ((uint32_t)4294967295ULL));
                    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t51 + 8), t50);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t51 + 80), t49);
                    GM_ST(uint8_t, (uint8_t *)&F.l3 + 97, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l3 + 98, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l3 + 100, 0);
                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l3), t51);
                    ((uint8_t *)&F.l3)[96] = 1;
                }
                goto gm_lb1;
            }
gm_lb4:;
            {
                uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t53 = (uint8_t)(t52 == ((uint8_t)22ULL));
                if (!t53) {
                    goto gm_lb5;
                }
                void * t54 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
                gm_l8 = t54;
                uint32_t t55 = GM_LD(uint32_t, (((((uint8_t *)t29) + 8) + 8) + 8));
                gm_l9 = t55;
                gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((((uint8_t *)t29) + 8) + 8) + 12));
                gm_l10 = t56;
                {
                    void * t57 = gm_l0;
                    void * t58 = gm_l8;
                    gm_f_hoist_iter_value_cs229ip_sso7d0d((void *)&F.l11, (void *)NULL, cx, NULL, t57, t58, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t59 = gm_f_new_ve8bb01_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l11)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kukq3ep6ok2)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint32_t t60 = gm_l9;
                    gm_tl874t2atnlh3 t61 = gm_l10;
                    gm_tupk62cr6lbdu t62;
                    GM_ST(void *, ((uint8_t *)&t62 + 0), t59);
                    GM_ST(uint32_t, ((uint8_t *)&t62 + 8), t60);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t62 + 12), t61);
                    void * t63 = gm_l1;
                    gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t63) + 80));
                    gm_tgred596vnmpr t65;
                    memset(&t65, 0, sizeof t65);
                    GM_ST(uint8_t, ((uint8_t *)&t65 + 0), ((uint8_t)22ULL));
                    GM_ST(gm_tupk62cr6lbdu, ((uint8_t *)&t65 + 8), t62);
                    gm_t5si4verbkncp t66;
                    GM_ST(uint32_t, (uint8_t *)&t66 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t66 + 92, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t66 + 0), ((uint32_t)4294967295ULL));
                    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t66 + 8), t65);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t66 + 80), t64);
                    GM_ST(uint8_t, (uint8_t *)&F.l3 + 97, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l3 + 98, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l3 + 100, 0);
                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l3), t66);
                    ((uint8_t *)&F.l3)[96] = 1;
                }
                goto gm_lb1;
            }
gm_lb5:;
            {
                uint8_t t67 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t68 = (uint8_t)(t67 == ((uint8_t)19ULL));
                if (!t68) {
                    goto gm_lb6;
                }
                void * t69 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
                gm_l12 = t69;
                void * t70 = GM_LD(void *, (((((uint8_t *)t29) + 8) + 8) + 8));
                gm_l13 = t70;
                {
                    void * t71 = gm_l0;
                    void * t72 = gm_l12;
                    gm_f_hoist_iter_value_cs229ip_sso7d0d((void *)&F.l14, (void *)NULL, cx, NULL, t71, t72, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t73 = gm_l0;
                    void * t74 = gm_l13;
                    gm_f_hoist_iter_value_cs229ip_sso7d0d((void *)&F.l15, (void *)NULL, cx, NULL, t73, t74, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t75 = gm_f_new_ve8bb01_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l14)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k8gk4puesad)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t76 = gm_f_new_ve8bb01_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l15)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_killhgomdtd)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t3mf58gv9kf3n t77;
                    GM_ST(void *, ((uint8_t *)&t77 + 0), t75);
                    GM_ST(void *, ((uint8_t *)&t77 + 8), t76);
                    void * t78 = gm_l1;
                    gm_tl874t2atnlh3 t79 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t78) + 80));
                    gm_tgred596vnmpr t80;
                    memset(&t80, 0, sizeof t80);
                    GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)19ULL));
                    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&t80 + 8), t77);
                    gm_t5si4verbkncp t81;
                    GM_ST(uint32_t, (uint8_t *)&t81 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t81 + 92, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t81 + 0), ((uint32_t)4294967295ULL));
                    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t81 + 8), t80);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t81 + 80), t79);
                    GM_ST(uint8_t, (uint8_t *)&F.l3 + 97, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l3 + 98, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l3 + 100, 0);
                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l3), t81);
                    ((uint8_t *)&F.l3)[96] = 1;
                }
                goto gm_lb1;
            }
gm_lb6:;
            {
                uint8_t t82 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t83 = (uint8_t)(t82 == ((uint8_t)17ULL));
                if (!t83) {
                    goto gm_lb7;
                }
                void * t84 = GM_LD(void *, ((((uint8_t *)t29) + 8) + 8));
                gm_l16 = t84;
                {
                    void * t85 = gm_l0;
                    void * t86 = gm_l16;
                    gm_f_hoist_iter_value_cs229ip_sso7d0d((void *)&F.l17, (void *)NULL, cx, NULL, t85, t86, ((uint8_t)0));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    void * t87 = gm_f_new_ve8bb01_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l17)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_krlms0mdefs)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t88 = gm_l1;
                    gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t88) + 80));
                    gm_tgred596vnmpr t90;
                    memset(&t90, 0, sizeof t90);
                    GM_ST(uint8_t, ((uint8_t *)&t90 + 0), ((uint8_t)17ULL));
                    GM_ST(void *, ((uint8_t *)&t90 + 8), t87);
                    gm_t5si4verbkncp t91;
                    GM_ST(uint32_t, (uint8_t *)&t91 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t91 + 92, 0);
                    GM_ST(uint32_t, ((uint8_t *)&t91 + 0), ((uint32_t)4294967295ULL));
                    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t91 + 8), t90);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t91 + 80), t89);
                    GM_ST(uint8_t, (uint8_t *)&F.l3 + 97, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l3 + 98, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l3 + 100, 0);
                    GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l3), t91);
                    ((uint8_t *)&F.l3)[96] = 1;
                }
                goto gm_lb1;
            }
gm_lb7:;
            {
                uint8_t t92 = GM_LD(uint8_t, ((((uint8_t *)t29) + 8) + 0));
                uint8_t t93 = (uint8_t)(t92 == ((uint8_t)12ULL));
                if (!t93) {
                    goto gm_lb8;
                }
                uint8_t t94 = GM_LD(uint8_t, (((((uint8_t *)t29) + 8) + 8) + 0));
                uint8_t t95 = (uint8_t)(t94 == ((uint8_t)2ULL));
                if (!t95) {
                    goto gm_lb8;
                }
                void * t96 = GM_LD(void *, (((((uint8_t *)t29) + 8) + 8) + 8));
                gm_l18 = t96;
                {
                    void * t97 = gm_l0;
                    void * t98 = gm_l18;
                    gm_f_hoist_iter_value_cs229ip_sso7d0d((void *)&F.l19, (void *)NULL, cx, NULL, t97, t98, ((uint8_t)1));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    gm_t9qkh0rsooc8d t99;
                    GM_ST(uint8_t, ((uint8_t *)&t99 + 0), ((uint8_t)2ULL));
                    void * t100 = gm_f_new_ve8bb01_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l19)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kb8poqrtf7g)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_t8ghgl2jj0qha t101;
                    GM_ST(uint8_t, (uint8_t *)&t101 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t101 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t101 + 4, 0);
                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t101 + 0), t99);
                    GM_ST(void *, ((uint8_t *)&t101 + 8), t100);
                    void * t102 = gm_l1;
                    gm_tl874t2atnlh3 t103 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t102) + 80));
                    gm_tgred596vnmpr t104;
                    memset(&t104, 0, sizeof t104);
                    GM_ST(uint8_t, ((uint8_t *)&t104 + 0), ((uint8_t)12ULL));
                    GM_ST(gm_t8ghgl2jj0qha, ((uint8_t *)&t104 + 8), t101);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 92, 0);
                    GM_ST(uint32_t, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 0), ((uint32_t)4294967295ULL));
                    GM_ST(gm_tgred596vnmpr, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 8), t104);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 80), t103);
                    goto gm_fdone;
                }
            }
gm_lb8:;
            {
                goto gm_lb1;
            }
gm_lb9:;
            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 309, 5);
        }
gm_lb1:;
    }
    {
        uint8_t t105 = (uint8_t)((((uint8_t *)&F.l3))[96] != 0);
        if (t105) {
            memmove(((uint8_t *)&F.l20), ((uint8_t *)&F.l3), 96);
        } else {
            void * t106 = gm_l1;
            memmove(((uint8_t *)&F.l20), ((uint8_t *)t106), 96);
        }
        void * t107 = gm_l0;
        uint64_t t108 = GM_LD(uint64_t, ((((uint8_t *)t107) + 64) + 8));
        gm_l21 = t108;
        void * t109 = gm_l0;
        void * t110 = (void *)((uint8_t *)&F.l20);
        gm_tkn42u7na3t81 t111;
        memset(&t111, 0, sizeof t111);
        void * t112 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t109, t110, t111);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l22 = t112;
        {
            {
                {
                    {
                        uint8_t t113 = GM_LD(uint8_t, ((((uint8_t *)&F.l20) + 8) + 0));
                        uint8_t t114 = (uint8_t)(t113 == ((uint8_t)18ULL));
                        if (!t114) {
                            goto gm_lb13;
                        }
                        gm_l28 = ((uint8_t)1);
                        goto gm_lb12;
                    }
gm_lb13:;
                    {
                        gm_l28 = ((uint8_t)0);
                        goto gm_lb12;
                    }
gm_lb14:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 340, 8);
                }
gm_lb12:;
                uint8_t t115 = gm_l28;
                if (!t115) {
                    goto gm_lb11;
                }
                gm_tl874t2atnlh3 t116 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l20) + 80));
                void * t117 = gm_l0;
                gm_b16_8 t118 = GM_LD(gm_b16_8, (((uint8_t *)t117) + 1080));
                uint8_t t119 = 0;
                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t118) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t118))) + i * 12, ((uint8_t *)&t116))) { t119 = 1; break; }
                uint8_t t120 = (uint8_t)(t119);
                if (!t120) {
                    goto gm_lb11;
                }
                void * t121 = gm_l0;
                void * t122 = (void *)(((uint8_t *)t121) + 64);
                uint64_t t123 = gm_l21;
                gm_f_truncate_ua7l21h(t122, t123);
                void * t124 = gm_l0;
                void * t125 = (void *)((uint8_t *)&F.l20);
                gm_f_hoist_iterator_call_5rmgsce_sso7d0d((void *)&(*(gm_t5si4verbkncp *)gm_out), (void *)NULL, cx, NULL, t124, t125);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_fdone;
            }
gm_lb11:;
        }
gm_lb10:;
        void * t126 = gm_l0;
        void * t127 = (void *)(((uint8_t *)t126) + 440);
        void * t128 = gm_l0;
        void * t129 = GM_LD(void *, (((uint8_t *)t128) + 384));
        void * t130 = gm_l22;
        gm_t88rcucg1b7uk t131 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t130));
        gm_t88rcucg1b7uk t132 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t127, t129, t131);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l23 = t132;
        {
            {
                uint8_t t133 = (uint8_t)((((uint8_t *)&F.l3))[96] != 0);
                if (t133) {
                    goto gm_lb16;
                }
                gm_l30 = ((uint8_t)0);
                goto gm_lb15;
            }
gm_lb16:;
            {
                gm_l30 = ((uint8_t)1);
                goto gm_lb15;
            }
gm_lb17:;
            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 345, 19);
        }
gm_lb15:;
        uint8_t t134 = gm_l30;
        if (t134) {
            uint8_t t135 = gm_l2;
            if (t135) {
                gm_l31 = ((uint8_t)1);
            } else {
                void * t136 = gm_l0;
                void * t137 = GM_LD(void *, (((uint8_t *)t136) + 384));
                void * t138 = (void *)(((uint8_t *)t137) + 8);
                gm_t88rcucg1b7uk t139 = gm_l23;
                gm_f_kind_jcnt4hm((void *)&gm_l33, t138, GM_CONV(gm_csguankko4lmhd, t139));
                {
                    {
                        uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l33) + 0));
                        uint8_t t141 = (uint8_t)(t140 == ((uint8_t)11ULL));
                        if (!t141) {
                            goto gm_lb19;
                        }
                        gm_l32 = ((uint8_t)1);
                        goto gm_lb18;
                    }
gm_lb19:;
                    {
                        gm_l32 = ((uint8_t)0);
                        goto gm_lb18;
                    }
gm_lb20:;
                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 345, 54);
                }
gm_lb18:;
                uint8_t t142 = gm_l32;
                gm_l31 = t142;
            }
            uint8_t t143 = gm_l31;
            gm_l29 = t143;
        } else {
            gm_l29 = ((uint8_t)0);
        }
    }
    {
        uint8_t t144 = gm_l29;
        gm_l24 = t144;
        void * t145 = gm_l0;
        void * t146 = GM_LD(void *, (((uint8_t *)t145) + 384));
        void * t147 = (void *)(((uint8_t *)t146) + 8);
        gm_t88rcucg1b7uk t148 = gm_l23;
        uint8_t t149 = gm_f_is_error_8k27gd1(t147, GM_CONV(gm_csguankko4lmhd, t148));
        if (t149) {
            gm_l36 = ((uint8_t)1);
        } else {
            void * t150 = gm_l0;
            void * t151 = GM_LD(void *, (((uint8_t *)t150) + 384));
            void * t152 = (void *)(((uint8_t *)t151) + 8);
            gm_t88rcucg1b7uk t153 = gm_l23;
            uint8_t t154 = gm_f_has_infer_3o82a0b(t152, GM_CONV(gm_csguankko4lmhd, t153));
            gm_l36 = t154;
        }
        uint8_t t155 = gm_l36;
        if (t155) {
            gm_l35 = ((uint8_t)1);
        } else {
            void * t156 = gm_l0;
            void * t157 = GM_LD(void *, (((uint8_t *)t156) + 384));
            void * t158 = (void *)(((uint8_t *)t157) + 8);
            gm_t88rcucg1b7uk t159 = gm_l23;
            gm_f_kind_jcnt4hm((void *)&gm_l38, t158, GM_CONV(gm_csguankko4lmhd, t159));
            {
                {
                    uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&gm_l38) + 0));
                    uint8_t t161 = (uint8_t)(t160 == ((uint8_t)15ULL));
                    if (!t161) {
                        goto gm_lb22;
                    }
                    gm_l37 = ((uint8_t)1);
                    goto gm_lb21;
                }
gm_lb22:;
                {
                    gm_l37 = ((uint8_t)0);
                    goto gm_lb21;
                }
gm_lb23:;
                gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 348, 59);
            }
gm_lb21:;
            uint8_t t162 = gm_l37;
            gm_l35 = t162;
        }
        uint8_t t163 = gm_l35;
        if (t163) {
            gm_l34 = ((uint8_t)1);
        } else {
            uint8_t t164 = gm_l24;
            gm_l34 = t164;
        }
        uint8_t t165 = gm_l34;
        if (t165) {
            memmove(gm_out, ((uint8_t *)&F.l20), 96);
            goto gm_fdone;
        }
        void * t166 = gm_l0;
        memmove(((uint8_t *)&F.l25), (((uint8_t *)t166) + 1280), 40);
        void * t167 = gm_l0;
        gm_trqfvmjtt4sij t168;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t168, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t167) + 1280), t168);
        void * t169 = gm_l0;
        void * t170 = gm_l22;
        void * t171 = (void *)((uint8_t *)&F.l25);
        gm_b0_1 t172 = gm_f_lift_temps_7c6gk6l_sso7d0d((void *)NULL, cx, NULL, t169, t170, t171);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t173 = gm_l0;
        uint64_t t174 = GM_LD(uint64_t, (((uint8_t *)t173) + 8));
        gm_t4ce0jd3tdro4 t175;
        GM_ST(uint64_t, ((uint8_t *)&t175 + 0), t174);
        gm_b16_8 t176 = gm_f_format_t04dp7b_sso7d0d((void *)NULL, cx, NULL, t175);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t177 = GM_LD(gm_b16_8, ((uint8_t *)&t176));
        gm_l26 = t177;
        void * t178 = gm_l0;
        gm_b16_8 t179 = gm_l26;
        gm_t88rcucg1b7uk t180 = gm_l23;
        void * t181 = gm_l1;
        gm_tl874t2atnlh3 t182 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t181) + 80));
        uint32_t t183 = gm_f_new_local_003h9es_sso7d0d((void *)NULL, cx, NULL, t178, t179, t180, ((uint8_t)1), t182);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l27 = t183;
    }
    {
        void * t184 = (void *)((uint8_t *)&F.l25);
        uint32_t t185 = gm_l27;
        void * t186 = gm_l22;
        gm_ttggq7ng4kp3p t187;
        GM_ST(uint32_t, (uint8_t *)&t187 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t187 + 0), t185);
        GM_ST(void *, ((uint8_t *)&t187 + 8), t186);
        gm_trcmmd12cefb1 t188;
        GM_ST(uint8_t, (uint8_t *)&t188 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t188 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t188 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t188 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t188 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t188 + 8), t187);
        gm_b0_1 t189 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t184, &t188);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t190 = gm_l0;
        memmove((((uint8_t *)t190) + 1280), ((uint8_t *)&F.l25), 40);
        void * t191 = gm_l0;
        gm_b16_8 t192 = gm_l26;
        uint32_t t193 = gm_l27;
        void * t194 = gm_l1;
        gm_tl874t2atnlh3 t195 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t194) + 80));
        gm_tcjjkn504rre8 t196;
        memset(&t196, 0, sizeof t196);
        GM_ST(uint8_t, ((uint8_t *)&t196 + 0), ((uint8_t)0ULL));
        GM_ST(uint32_t, ((uint8_t *)&t196 + 8), t193);
        gm_b0_1 t197 = gm_f_declare_3l5mhoj_sso7d0d((void *)NULL, cx, NULL, t191, t192, &t196, t195);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t198 = gm_l26;
        void * t199 = gm_l1;
        gm_tl874t2atnlh3 t200 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t199) + 80));
        gm_t08olq97rscn3 t201;
        GM_ST(uint32_t, (uint8_t *)&t201 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t201 + 0), t198);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t201 + 16), t200);
        void * t202 = gm_l1;
        gm_tl874t2atnlh3 t203 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t202) + 80));
        gm_tgred596vnmpr t204;
        memset(&t204, 0, sizeof t204);
        GM_ST(uint8_t, ((uint8_t *)&t204 + 0), ((uint8_t)6ULL));
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t204 + 8), t201);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 4, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 92, 0);
        GM_ST(uint32_t, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 0), ((uint32_t)4294967295ULL));
        GM_ST(gm_tgred596vnmpr, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 8), t204);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&(*(gm_t5si4verbkncp *)gm_out) + 80), t203);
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
__attribute__((aligned(4))) void gm_f_hoist_iterator_call_5rmgsce(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_hoist_iterator_call_5rmgsce F;
    void * gm_l0; /* cx */
    void * gm_l1; /* call */
    void * gm_l2; /* callee */
    gm_b16_8 gm_l3; /* args */
    uint8_t gm_l4; /* trailing_comma */
    void * gm_l6; /* base */
    gm_t08olq97rscn3 gm_l7; /* name */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t08olq97rscn3 gm_l14; /* n */
    GM_STACK_CHECK(&F, 1588u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t5si4verbkncp gm_l18;
    {
        {
            void * t15 = gm_l1;
            uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)18ULL));
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = GM_LD(void *, ((((uint8_t *)t15) + 8) + 8));
            gm_l2 = t18;
            gm_b16_8 t19 = GM_LD(gm_b16_8, (((((uint8_t *)t15) + 8) + 8) + 8));
            gm_l3 = t19;
            uint8_t t20 = GM_LD(uint8_t, (((((uint8_t *)t15) + 8) + 8) + 24));
            gm_l4 = t20;
            {
                void * t21 = gm_l2;
                memmove(((uint8_t *)&F.l5), ((uint8_t *)t21), 96);
            }
            {
                {
                    void * t22 = gm_l2;
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)21ULL));
                    if (!t24) {
                        goto gm_lb4;
                    }
                    void * t25 = GM_LD(void *, ((((uint8_t *)t22) + 8) + 8));
                    gm_l6 = t25;
                    memmove(((uint8_t *)&gm_l7), (((((uint8_t *)t22) + 8) + 8) + 8), 32);
                    void * t26 = gm_l0;
                    void * t27 = gm_l6;
                    uint8_t t28 = gm_f_denotes_type_jgfet92((void *)NULL, cx, NULL, t26, t27);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t29 = (uint8_t)!t28;
                    if (t29) {
                        {
                            void * t30 = gm_l0;
                            void * t31 = gm_l6;
                            gm_f_hoist_iter_value_cs229ip((void *)&F.l8, (void *)NULL, cx, NULL, t30, t31, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t32 = gm_l2;
                            uint32_t t33 = GM_LD(uint32_t, ((uint8_t *)t32));
                            void * t34 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l8)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kl5b02juaoa)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t08olq97rscn3 t35 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l7));
                            gm_tioie2ju3q4ul t36;
                            GM_ST(void *, ((uint8_t *)&t36 + 0), t34);
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t36 + 8), t35);
                            void * t37 = gm_l2;
                            gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t37) + 80));
                            gm_tgred596vnmpr t39;
                            GM_ST(uint8_t, (uint8_t *)&t39 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t39 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t39 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t39 + 48, 0);
                            GM_ST(uint64_t, (uint8_t *)&t39 + 56, 0);
                            GM_ST(uint64_t, (uint8_t *)&t39 + 64, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)21ULL));
                            GM_ST(gm_tioie2ju3q4ul, ((uint8_t *)&t39 + 8), t36);
                            GM_ST(uint32_t, (uint8_t *)&F.l5 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l5 + 92, 0);
                            GM_ST(uint32_t, ((uint8_t *)&F.l5 + 0), t33);
                            GM_ST(gm_tgred596vnmpr, ((uint8_t *)&F.l5 + 8), t39);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&F.l5 + 80), t38);
                        }
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                gm_trqfvmjtt4sij t40;
                gm_f_list_6oos54v((void *)&t40, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l9 = t40;
            }
            gm_b16_8 t41 = gm_l3;
            gm_l10 = t41;
            gm_l11 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t42 = gm_l11;
                    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t44 = (t42 < t43);
                    if (!t44) {
                        goto gm_lb5;
                    }
                    {
                        void * t45 = GM_LD(void *, ((uint8_t *)&gm_l10));
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                        uint64_t t47 = gm_l11;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l12), (((uint8_t *)t45) + (uintptr_t)t47 * 152), 152);
                                }
                                {
                                    {
                                        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                                        uint8_t t49 = (uint8_t)(t48 == ((uint8_t)0ULL));
                                        if (!t49) {
                                            goto gm_lb11;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l13), (((uint8_t *)&F.l12) + 8), 96);
                                        }
                                        {
                                            void * t50 = gm_l0;
                                            void * t51 = (void *)((uint8_t *)&F.l13);
                                            gm_t5si4verbkncp t52;
                                            gm_f_hoist_iter_value_cs229ip((void *)&t52, (void *)NULL, cx, NULL, t50, t51, ((uint8_t)0));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            memset(&F.l17, 0, sizeof F.l17);
                                            GM_ST(uint8_t, ((uint8_t *)&F.l17 + 0), ((uint8_t)0ULL));
                                            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l17 + 8), t52);
                                        }
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    {
                                        uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                                        uint8_t t54 = (uint8_t)(t53 == ((uint8_t)1ULL));
                                        if (!t54) {
                                            goto gm_lb12;
                                        }
                                        {
                                            memmove(((uint8_t *)&gm_l14), (((uint8_t *)&F.l12) + 8), 32);
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l15), ((((uint8_t *)&F.l12) + 8) + 32), 96);
                                        }
                                        {
                                            void * t55 = gm_l0;
                                            void * t56 = (void *)((uint8_t *)&F.l15);
                                            gm_t08olq97rscn3 t57 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l14));
                                            gm_t5si4verbkncp t58;
                                            gm_f_hoist_iter_value_cs229ip((void *)&t58, (void *)NULL, cx, NULL, t55, t56, ((uint8_t)0));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tjtk8h3nu7tan t59;
                                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t59 + 0), t57);
                                            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t59 + 32), t58);
                                            GM_ST(uint8_t, (uint8_t *)&F.l17 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l17 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l17 + 4, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&F.l17 + 0), ((uint8_t)1ULL));
                                            GM_ST(gm_tjtk8h3nu7tan, ((uint8_t *)&F.l17 + 8), t59);
                                        }
                                        goto gm_lb10;
                                    }
gm_lb12:;
                                    {
                                        uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                                        uint8_t t61 = (uint8_t)(t60 == ((uint8_t)2ULL));
                                        if (!t61) {
                                            goto gm_lb13;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l16), (((uint8_t *)&F.l12) + 8), 96);
                                        }
                                        {
                                            gm_t5si4verbkncp t62 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l16));
                                            memset(&F.l17, 0, sizeof F.l17);
                                            GM_ST(uint8_t, ((uint8_t *)&F.l17 + 0), ((uint8_t)2ULL));
                                            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l17 + 8), t62);
                                        }
                                        goto gm_lb10;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 266, 29);
                                }
gm_lb10:;
                                {
                                    void * t63 = (void *)((uint8_t *)&F.l9);
                                    gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 136));
                                    gm_t7gks08e82ne4 t65 = GM_LD(gm_t7gks08e82ne4, ((uint8_t *)&F.l17));
                                    gm_tghiimnea794m t66;
                                    GM_ST(uint32_t, (uint8_t *)&t66 + 148, 0);
                                    GM_ST(gm_t7gks08e82ne4, ((uint8_t *)&t66 + 0), t65);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t66 + 136), t64);
                                    gm_b0_1 t67 = gm_f_push_jis5lhu((void *)NULL, cx, NULL, t63, &t66);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 265, 5);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t68 = gm_l11;
                    uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
                    gm_l11 = t69;
                }
            }
gm_lb5:;
            {
                void * t70 = gm_l1;
                uint32_t t71 = GM_LD(uint32_t, ((uint8_t *)t70));
                void * t72 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l5)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k93ip4f9vku)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                uint8_t t74 = gm_l4;
                gm_tlljg61a2ctgq t75;
                GM_ST(uint8_t, (uint8_t *)&t75 + 25, 0);
                GM_ST(uint16_t, (uint8_t *)&t75 + 26, 0);
                GM_ST(uint32_t, (uint8_t *)&t75 + 28, 0);
                GM_ST(void *, ((uint8_t *)&t75 + 0), t72);
                GM_ST(gm_b16_8, ((uint8_t *)&t75 + 8), t73);
                GM_ST(uint8_t, ((uint8_t *)&t75 + 24), t74);
                void * t76 = gm_l1;
                gm_tl874t2atnlh3 t77 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t76) + 80));
                gm_tgred596vnmpr t78;
                memset(&t78, 0, sizeof t78);
                GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)18ULL));
                GM_ST(gm_tlljg61a2ctgq, ((uint8_t *)&t78 + 8), t75);
                GM_ST(uint32_t, (uint8_t *)&gm_l18 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l18 + 92, 0);
                GM_ST(uint32_t, ((uint8_t *)&gm_l18 + 0), t71);
                GM_ST(gm_tgred596vnmpr, ((uint8_t *)&gm_l18 + 8), t78);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l18 + 80), t77);
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t79 = gm_l1;
        memmove(gm_out, ((uint8_t *)t79), 96);
        goto gm_fdone;
        gm_l18 = GM_ZERO(gm_t5si4verbkncp);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l18), 96);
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
__attribute__((aligned(4))) void gm_f_hoist_iterator_call_5rmgsce_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_hoist_iterator_call_5rmgsce F;
    void * gm_l0; /* cx */
    void * gm_l1; /* call */
    void * gm_l2; /* callee */
    gm_b16_8 gm_l3; /* args */
    uint8_t gm_l4; /* trailing_comma */
    void * gm_l6; /* base */
    gm_t08olq97rscn3 gm_l7; /* name */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    gm_t08olq97rscn3 gm_l14; /* n */
    GM_STACK_CHECK(&F, 1588u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t5si4verbkncp gm_l18;
    {
        {
            void * t15 = gm_l1;
            uint8_t t16 = GM_LD(uint8_t, ((((uint8_t *)t15) + 8) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)18ULL));
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = GM_LD(void *, ((((uint8_t *)t15) + 8) + 8));
            gm_l2 = t18;
            gm_b16_8 t19 = GM_LD(gm_b16_8, (((((uint8_t *)t15) + 8) + 8) + 8));
            gm_l3 = t19;
            uint8_t t20 = GM_LD(uint8_t, (((((uint8_t *)t15) + 8) + 8) + 24));
            gm_l4 = t20;
            {
                void * t21 = gm_l2;
                memmove(((uint8_t *)&F.l5), ((uint8_t *)t21), 96);
            }
            {
                {
                    void * t22 = gm_l2;
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t22) + 8) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)21ULL));
                    if (!t24) {
                        goto gm_lb4;
                    }
                    void * t25 = GM_LD(void *, ((((uint8_t *)t22) + 8) + 8));
                    gm_l6 = t25;
                    memmove(((uint8_t *)&gm_l7), (((((uint8_t *)t22) + 8) + 8) + 8), 32);
                    void * t26 = gm_l0;
                    void * t27 = gm_l6;
                    uint8_t t28 = gm_f_denotes_type_jgfet92_sso7d0d((void *)NULL, cx, NULL, t26, t27);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    uint8_t t29 = (uint8_t)!t28;
                    if (t29) {
                        {
                            void * t30 = gm_l0;
                            void * t31 = gm_l6;
                            gm_f_hoist_iter_value_cs229ip_sso7d0d((void *)&F.l8, (void *)NULL, cx, NULL, t30, t31, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t32 = gm_l2;
                            uint32_t t33 = GM_LD(uint32_t, ((uint8_t *)t32));
                            void * t34 = gm_f_new_ve8bb01_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l8)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kl5b02juaoa)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t08olq97rscn3 t35 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l7));
                            gm_tioie2ju3q4ul t36;
                            GM_ST(void *, ((uint8_t *)&t36 + 0), t34);
                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t36 + 8), t35);
                            void * t37 = gm_l2;
                            gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t37) + 80));
                            gm_tgred596vnmpr t39;
                            GM_ST(uint8_t, (uint8_t *)&t39 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t39 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t39 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t39 + 48, 0);
                            GM_ST(uint64_t, (uint8_t *)&t39 + 56, 0);
                            GM_ST(uint64_t, (uint8_t *)&t39 + 64, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t39 + 0), ((uint8_t)21ULL));
                            GM_ST(gm_tioie2ju3q4ul, ((uint8_t *)&t39 + 8), t36);
                            GM_ST(uint32_t, (uint8_t *)&F.l5 + 4, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l5 + 92, 0);
                            GM_ST(uint32_t, ((uint8_t *)&F.l5 + 0), t33);
                            GM_ST(gm_tgred596vnmpr, ((uint8_t *)&F.l5 + 8), t39);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&F.l5 + 80), t38);
                        }
                    }
                    goto gm_lb3;
                }
gm_lb4:;
            }
gm_lb3:;
            {
                gm_trqfvmjtt4sij t40;
                gm_f_list_6oos54v_sso7d0d((void *)&t40, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l9 = t40;
            }
            gm_b16_8 t41 = gm_l3;
            gm_l10 = t41;
            gm_l11 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t42 = gm_l11;
                    uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint8_t t44 = (t42 < t43);
                    if (!t44) {
                        goto gm_lb5;
                    }
                    {
                        void * t45 = GM_LD(void *, ((uint8_t *)&gm_l10));
                        uint64_t t46 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                        uint64_t t47 = gm_l11;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l12), (((uint8_t *)t45) + (uintptr_t)t47 * 152), 152);
                                }
                                {
                                    {
                                        uint8_t t48 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                                        uint8_t t49 = (uint8_t)(t48 == ((uint8_t)0ULL));
                                        if (!t49) {
                                            goto gm_lb11;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l13), (((uint8_t *)&F.l12) + 8), 96);
                                        }
                                        {
                                            void * t50 = gm_l0;
                                            void * t51 = (void *)((uint8_t *)&F.l13);
                                            gm_t5si4verbkncp t52;
                                            gm_f_hoist_iter_value_cs229ip_sso7d0d((void *)&t52, (void *)NULL, cx, NULL, t50, t51, ((uint8_t)0));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            memset(&F.l17, 0, sizeof F.l17);
                                            GM_ST(uint8_t, ((uint8_t *)&F.l17 + 0), ((uint8_t)0ULL));
                                            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l17 + 8), t52);
                                        }
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    {
                                        uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                                        uint8_t t54 = (uint8_t)(t53 == ((uint8_t)1ULL));
                                        if (!t54) {
                                            goto gm_lb12;
                                        }
                                        {
                                            memmove(((uint8_t *)&gm_l14), (((uint8_t *)&F.l12) + 8), 32);
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l15), ((((uint8_t *)&F.l12) + 8) + 32), 96);
                                        }
                                        {
                                            void * t55 = gm_l0;
                                            void * t56 = (void *)((uint8_t *)&F.l15);
                                            gm_t08olq97rscn3 t57 = GM_LD(gm_t08olq97rscn3, ((uint8_t *)&gm_l14));
                                            gm_t5si4verbkncp t58;
                                            gm_f_hoist_iter_value_cs229ip_sso7d0d((void *)&t58, (void *)NULL, cx, NULL, t55, t56, ((uint8_t)0));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            gm_tjtk8h3nu7tan t59;
                                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t59 + 0), t57);
                                            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&t59 + 32), t58);
                                            GM_ST(uint8_t, (uint8_t *)&F.l17 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&F.l17 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&F.l17 + 4, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&F.l17 + 0), ((uint8_t)1ULL));
                                            GM_ST(gm_tjtk8h3nu7tan, ((uint8_t *)&F.l17 + 8), t59);
                                        }
                                        goto gm_lb10;
                                    }
gm_lb12:;
                                    {
                                        uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                                        uint8_t t61 = (uint8_t)(t60 == ((uint8_t)2ULL));
                                        if (!t61) {
                                            goto gm_lb13;
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l16), (((uint8_t *)&F.l12) + 8), 96);
                                        }
                                        {
                                            gm_t5si4verbkncp t62 = GM_LD(gm_t5si4verbkncp, ((uint8_t *)&F.l16));
                                            memset(&F.l17, 0, sizeof F.l17);
                                            GM_ST(uint8_t, ((uint8_t *)&F.l17 + 0), ((uint8_t)2ULL));
                                            GM_ST(gm_t5si4verbkncp, ((uint8_t *)&F.l17 + 8), t62);
                                        }
                                        goto gm_lb10;
                                    }
gm_lb13:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 266, 29);
                                }
gm_lb10:;
                                {
                                    void * t63 = (void *)((uint8_t *)&F.l9);
                                    gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l12) + 136));
                                    gm_t7gks08e82ne4 t65 = GM_LD(gm_t7gks08e82ne4, ((uint8_t *)&F.l17));
                                    gm_tghiimnea794m t66;
                                    GM_ST(uint32_t, (uint8_t *)&t66 + 148, 0);
                                    GM_ST(gm_t7gks08e82ne4, ((uint8_t *)&t66 + 0), t65);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t66 + 136), t64);
                                    gm_b0_1 t67 = gm_f_push_jis5lhu_sso7d0d((void *)NULL, cx, NULL, t63, &t66);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb8;
                            }
gm_lb9:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 265, 5);
                        }
gm_lb8:;
                    }
gm_lb7:;
                    uint64_t t68 = gm_l11;
                    uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
                    gm_l11 = t69;
                }
            }
gm_lb5:;
            {
                void * t70 = gm_l1;
                uint32_t t71 = GM_LD(uint32_t, ((uint8_t *)t70));
                void * t72 = gm_f_new_ve8bb01_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l5)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k93ip4f9vku)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t73 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                uint8_t t74 = gm_l4;
                gm_tlljg61a2ctgq t75;
                GM_ST(uint8_t, (uint8_t *)&t75 + 25, 0);
                GM_ST(uint16_t, (uint8_t *)&t75 + 26, 0);
                GM_ST(uint32_t, (uint8_t *)&t75 + 28, 0);
                GM_ST(void *, ((uint8_t *)&t75 + 0), t72);
                GM_ST(gm_b16_8, ((uint8_t *)&t75 + 8), t73);
                GM_ST(uint8_t, ((uint8_t *)&t75 + 24), t74);
                void * t76 = gm_l1;
                gm_tl874t2atnlh3 t77 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t76) + 80));
                gm_tgred596vnmpr t78;
                memset(&t78, 0, sizeof t78);
                GM_ST(uint8_t, ((uint8_t *)&t78 + 0), ((uint8_t)18ULL));
                GM_ST(gm_tlljg61a2ctgq, ((uint8_t *)&t78 + 8), t75);
                GM_ST(uint32_t, (uint8_t *)&gm_l18 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l18 + 92, 0);
                GM_ST(uint32_t, ((uint8_t *)&gm_l18 + 0), t71);
                GM_ST(gm_tgred596vnmpr, ((uint8_t *)&gm_l18 + 8), t78);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&gm_l18 + 80), t77);
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t79 = gm_l1;
        memmove(gm_out, ((uint8_t *)t79), 96);
        goto gm_fdone;
        gm_l18 = GM_ZERO(gm_t5si4verbkncp);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l18), 96);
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
__attribute__((aligned(4))) uint8_t gm_f_iter_stable_k9c87oo(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_iter_stable_k9c87oo F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t08olq97rscn3 gm_l2; /* id */
    void * gm_l3; /* x */
    void * gm_l4; /* base */
    gm_t9qkh0rsooc8d gm_l5; /* op */
    void * gm_l6; /* operand */
    void * gm_l7; /* lhs */
    void * gm_l8; /* rhs */
    void * gm_l9; /* callee */
    gm_b16_8 gm_l10; /* args */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 631u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_tj1k2redtkk85 gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    void * t35 = gm_l1;
    {
        {
            {
                {
                    uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                    if (!t37) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                    if (!t39) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)2ULL));
                    if (!t41) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)3ULL));
                    if (!t43) {
                        goto gm_lb7;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)4ULL));
                    if (!t45) {
                        goto gm_lb8;
                    }
                    goto gm_lb3;
                }
gm_lb8:;
                {
                    uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)5ULL));
                    if (!t47) {
                        goto gm_lb9;
                    }
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)7ULL));
                    if (!t49) {
                        goto gm_lb10;
                    }
                    goto gm_lb3;
                }
gm_lb10:;
                {
                    uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)8ULL));
                    if (!t51) {
                        goto gm_lb11;
                    }
                    goto gm_lb3;
                }
gm_lb11:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l16 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)6ULL));
            if (!t53) {
                goto gm_lb12;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t35) + 8) + 8), 32);
            }
            {
                void * t54 = gm_l0;
                gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                gm_f_lookup_local_6f38t7p((void *)&gm_l18, t54, t55);
            }
            {
                {
                    uint8_t t56 = (uint8_t)((((uint8_t *)&gm_l18))[112] != 0);
                    if (t56) {
                        goto gm_lb14;
                    }
                    gm_l17 = ((uint8_t)1);
                    goto gm_lb13;
                }
gm_lb14:;
                {
                    gm_l17 = ((uint8_t)0);
                    goto gm_lb13;
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 281, 23);
            }
gm_lb13:;
            uint8_t t57 = gm_l17;
            gm_l16 = t57;
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t58 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)9ULL));
            if (!t59) {
                goto gm_lb16;
            }
            void * t60 = GM_LD(void *, ((((uint8_t *)t35) + 8) + 8));
            gm_l3 = t60;
            void * t61 = gm_l0;
            void * t62 = gm_l3;
            uint8_t t63 = gm_f_iter_stable_k9c87oo((void *)NULL, cx, NULL, t61, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t63;
            goto gm_lb1;
        }
gm_lb16:;
        {
            uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)21ULL));
            if (!t65) {
                goto gm_lb17;
            }
            void * t66 = GM_LD(void *, ((((uint8_t *)t35) + 8) + 8));
            gm_l4 = t66;
            void * t67 = gm_l0;
            void * t68 = gm_l4;
            uint8_t t69 = gm_f_iter_stable_k9c87oo((void *)NULL, cx, NULL, t67, t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t69;
            goto gm_lb1;
        }
gm_lb17:;
        {
            uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)12ULL));
            if (!t71) {
                goto gm_lb18;
            }
            gm_t9qkh0rsooc8d t72 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t35) + 8) + 8));
            gm_l5 = t72;
            void * t73 = GM_LD(void *, (((((uint8_t *)t35) + 8) + 8) + 8));
            gm_l6 = t73;
            gm_t9qkh0rsooc8d t74 = gm_l5;
            gm_t9qkh0rsooc8d t75;
            GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)0ULL));
            gm_t9qkh0rsooc8d t76;
            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)1ULL));
            gm_t9qkh0rsooc8d t77;
            GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)5ULL));
            gm_tk22flr9mh3ql t78;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t78 + 0), t75);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t78 + 1), t76);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t78 + 2), t77);
            uint8_t t79 = 0;
            if (gm_eqlv5i3f25jk(((uint8_t *)&t78) + 0, ((uint8_t *)&t74))) t79 = 1;
            if (gm_eqlv5i3f25jk(((uint8_t *)&t78) + 1, ((uint8_t *)&t74))) t79 = 1;
            if (gm_eqlv5i3f25jk(((uint8_t *)&t78) + 2, ((uint8_t *)&t74))) t79 = 1;
            uint8_t t80 = (uint8_t)(t79);
            if (t80) {
                void * t81 = gm_l0;
                void * t82 = gm_l6;
                uint8_t t83 = gm_f_iter_stable_k9c87oo((void *)NULL, cx, NULL, t81, t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l19 = t83;
            } else {
                gm_l19 = ((uint8_t)0);
            }
            uint8_t t84 = gm_l19;
            gm_l16 = t84;
            goto gm_lb1;
        }
gm_lb18:;
        {
            uint8_t t85 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
            uint8_t t86 = (uint8_t)(t85 == ((uint8_t)13ULL));
            if (!t86) {
                goto gm_lb19;
            }
            void * t87 = GM_LD(void *, (((((uint8_t *)t35) + 8) + 8) + 8));
            gm_l7 = t87;
            void * t88 = GM_LD(void *, (((((uint8_t *)t35) + 8) + 8) + 16));
            gm_l8 = t88;
            void * t89 = gm_l0;
            void * t90 = gm_l7;
            uint8_t t91 = gm_f_iter_stable_k9c87oo((void *)NULL, cx, NULL, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t91) {
                void * t92 = gm_l0;
                void * t93 = gm_l8;
                uint8_t t94 = gm_f_iter_stable_k9c87oo((void *)NULL, cx, NULL, t92, t93);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l20 = t94;
            } else {
                gm_l20 = ((uint8_t)0);
            }
            uint8_t t95 = gm_l20;
            gm_l16 = t95;
            goto gm_lb1;
        }
gm_lb19:;
        {
            uint8_t t96 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
            uint8_t t97 = (uint8_t)(t96 == ((uint8_t)18ULL));
            if (!t97) {
                goto gm_lb20;
            }
            void * t98 = GM_LD(void *, ((((uint8_t *)t35) + 8) + 8));
            gm_l9 = t98;
            gm_b16_8 t99 = GM_LD(gm_b16_8, (((((uint8_t *)t35) + 8) + 8) + 8));
            gm_l10 = t99;
            void * t100 = gm_l9;
            {
                {
                    uint8_t t101 = GM_LD(uint8_t, ((((uint8_t *)t100) + 8) + 0));
                    uint8_t t102 = (uint8_t)(t101 == ((uint8_t)8ULL));
                    if (!t102) {
                        goto gm_lb22;
                    }
                    gm_l21 = ((uint8_t)0);
                    goto gm_lb21;
                }
gm_lb22:;
                {
                    gm_l21 = ((uint8_t)1);
                    goto gm_lb21;
                }
gm_lb23:;
                gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 288, 16);
            }
gm_lb21:;
            uint8_t t103 = gm_l21;
            if (t103) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            gm_b16_8 t104 = gm_l10;
            gm_l11 = t104;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t105 = gm_l12;
                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t107 = (t105 < t106);
                    if (!t107) {
                        goto gm_lb24;
                    }
                    {
                        void * t108 = GM_LD(void *, ((uint8_t *)&gm_l11));
                        uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t t110 = gm_l12;
                        {
                            {
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)t108) + (uintptr_t)t110 * 152), 152);
                                {
                                    {
                                        uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                                        uint8_t t112 = (uint8_t)(t111 == ((uint8_t)0ULL));
                                        if (!t112) {
                                            goto gm_lb30;
                                        }
                                        memmove(((uint8_t *)&F.l14), (((uint8_t *)&F.l13) + 8), 96);
                                        void * t113 = gm_l0;
                                        void * t114 = (void *)((uint8_t *)&F.l14);
                                        uint8_t t115 = gm_f_iter_stable_k9c87oo((void *)NULL, cx, NULL, t113, t114);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t116 = (uint8_t)!t115;
                                        if (t116) {
                                            F.ret = ((uint8_t)0);
                                            goto gm_fret;
                                        }
                                        goto gm_lb29;
                                    }
gm_lb30:;
                                    {
                                        uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                                        uint8_t t118 = (uint8_t)(t117 == ((uint8_t)1ULL));
                                        if (!t118) {
                                            goto gm_lb31;
                                        }
                                        memmove(((uint8_t *)&F.l15), ((((uint8_t *)&F.l13) + 8) + 32), 96);
                                        void * t119 = gm_l0;
                                        void * t120 = (void *)((uint8_t *)&F.l15);
                                        uint8_t t121 = gm_f_iter_stable_k9c87oo((void *)NULL, cx, NULL, t119, t120);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t122 = (uint8_t)!t121;
                                        if (t122) {
                                            F.ret = ((uint8_t)0);
                                            goto gm_fret;
                                        }
                                        goto gm_lb29;
                                    }
gm_lb31:;
                                    {
                                        uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                                        uint8_t t124 = (uint8_t)(t123 == ((uint8_t)2ULL));
                                        if (!t124) {
                                            goto gm_lb32;
                                        }
                                        F.ret = ((uint8_t)0);
                                        goto gm_fret;
                                    }
gm_lb32:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 290, 17);
                                }
gm_lb29:;
                                goto gm_lb27;
                            }
gm_lb28:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 289, 13);
                        }
gm_lb27:;
                    }
gm_lb26:;
                    uint64_t t125 = gm_l12;
                    uint64_t t126 = (uint64_t)((uint64_t)t125 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t126;
                }
            }
gm_lb24:;
            gm_l16 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb20:;
        {
            void * t127 = gm_l0;
            void * t128 = gm_l1;
            uint8_t t129 = gm_f_denotes_type_jgfet92((void *)NULL, cx, NULL, t127, t128);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t129;
            goto gm_lb1;
        }
gm_lb33:;
        gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 279, 5);
    }
gm_lb1:;
    uint8_t t130 = gm_l16;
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
__attribute__((aligned(4))) uint8_t gm_f_iter_stable_k9c87oo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_iter_stable_k9c87oo F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t08olq97rscn3 gm_l2; /* id */
    void * gm_l3; /* x */
    void * gm_l4; /* base */
    gm_t9qkh0rsooc8d gm_l5; /* op */
    void * gm_l6; /* operand */
    void * gm_l7; /* lhs */
    void * gm_l8; /* rhs */
    void * gm_l9; /* callee */
    gm_b16_8 gm_l10; /* args */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 631u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_tj1k2redtkk85 gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    uint8_t gm_l21;
    void * t35 = gm_l1;
    {
        {
            {
                {
                    uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                    if (!t37) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t38 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t39 = (uint8_t)(t38 == ((uint8_t)1ULL));
                    if (!t39) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t41 = (uint8_t)(t40 == ((uint8_t)2ULL));
                    if (!t41) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                {
                    uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)3ULL));
                    if (!t43) {
                        goto gm_lb7;
                    }
                    goto gm_lb3;
                }
gm_lb7:;
                {
                    uint8_t t44 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)4ULL));
                    if (!t45) {
                        goto gm_lb8;
                    }
                    goto gm_lb3;
                }
gm_lb8:;
                {
                    uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)5ULL));
                    if (!t47) {
                        goto gm_lb9;
                    }
                    goto gm_lb3;
                }
gm_lb9:;
                {
                    uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)7ULL));
                    if (!t49) {
                        goto gm_lb10;
                    }
                    goto gm_lb3;
                }
gm_lb10:;
                {
                    uint8_t t50 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
                    uint8_t t51 = (uint8_t)(t50 == ((uint8_t)8ULL));
                    if (!t51) {
                        goto gm_lb11;
                    }
                    goto gm_lb3;
                }
gm_lb11:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l16 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)6ULL));
            if (!t53) {
                goto gm_lb12;
            }
            {
                memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t35) + 8) + 8), 32);
            }
            {
                void * t54 = gm_l0;
                gm_b16_8 t55 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l2));
                gm_f_lookup_local_6f38t7p((void *)&gm_l18, t54, t55);
            }
            {
                {
                    uint8_t t56 = (uint8_t)((((uint8_t *)&gm_l18))[112] != 0);
                    if (t56) {
                        goto gm_lb14;
                    }
                    gm_l17 = ((uint8_t)1);
                    goto gm_lb13;
                }
gm_lb14:;
                {
                    gm_l17 = ((uint8_t)0);
                    goto gm_lb13;
                }
gm_lb15:;
                gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 281, 23);
            }
gm_lb13:;
            uint8_t t57 = gm_l17;
            gm_l16 = t57;
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t58 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
            uint8_t t59 = (uint8_t)(t58 == ((uint8_t)9ULL));
            if (!t59) {
                goto gm_lb16;
            }
            void * t60 = GM_LD(void *, ((((uint8_t *)t35) + 8) + 8));
            gm_l3 = t60;
            void * t61 = gm_l0;
            void * t62 = gm_l3;
            uint8_t t63 = gm_f_iter_stable_k9c87oo_sso7d0d((void *)NULL, cx, NULL, t61, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t63;
            goto gm_lb1;
        }
gm_lb16:;
        {
            uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
            uint8_t t65 = (uint8_t)(t64 == ((uint8_t)21ULL));
            if (!t65) {
                goto gm_lb17;
            }
            void * t66 = GM_LD(void *, ((((uint8_t *)t35) + 8) + 8));
            gm_l4 = t66;
            void * t67 = gm_l0;
            void * t68 = gm_l4;
            uint8_t t69 = gm_f_iter_stable_k9c87oo_sso7d0d((void *)NULL, cx, NULL, t67, t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t69;
            goto gm_lb1;
        }
gm_lb17:;
        {
            uint8_t t70 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)12ULL));
            if (!t71) {
                goto gm_lb18;
            }
            gm_t9qkh0rsooc8d t72 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t35) + 8) + 8));
            gm_l5 = t72;
            void * t73 = GM_LD(void *, (((((uint8_t *)t35) + 8) + 8) + 8));
            gm_l6 = t73;
            gm_t9qkh0rsooc8d t74 = gm_l5;
            gm_t9qkh0rsooc8d t75;
            GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)0ULL));
            gm_t9qkh0rsooc8d t76;
            GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)1ULL));
            gm_t9qkh0rsooc8d t77;
            GM_ST(uint8_t, ((uint8_t *)&t77 + 0), ((uint8_t)5ULL));
            gm_tk22flr9mh3ql t78;
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t78 + 0), t75);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t78 + 1), t76);
            GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t78 + 2), t77);
            uint8_t t79 = 0;
            if (gm_eqlv5i3f25jk(((uint8_t *)&t78) + 0, ((uint8_t *)&t74))) t79 = 1;
            if (gm_eqlv5i3f25jk(((uint8_t *)&t78) + 1, ((uint8_t *)&t74))) t79 = 1;
            if (gm_eqlv5i3f25jk(((uint8_t *)&t78) + 2, ((uint8_t *)&t74))) t79 = 1;
            uint8_t t80 = (uint8_t)(t79);
            if (t80) {
                void * t81 = gm_l0;
                void * t82 = gm_l6;
                uint8_t t83 = gm_f_iter_stable_k9c87oo_sso7d0d((void *)NULL, cx, NULL, t81, t82);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l19 = t83;
            } else {
                gm_l19 = ((uint8_t)0);
            }
            uint8_t t84 = gm_l19;
            gm_l16 = t84;
            goto gm_lb1;
        }
gm_lb18:;
        {
            uint8_t t85 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
            uint8_t t86 = (uint8_t)(t85 == ((uint8_t)13ULL));
            if (!t86) {
                goto gm_lb19;
            }
            void * t87 = GM_LD(void *, (((((uint8_t *)t35) + 8) + 8) + 8));
            gm_l7 = t87;
            void * t88 = GM_LD(void *, (((((uint8_t *)t35) + 8) + 8) + 16));
            gm_l8 = t88;
            void * t89 = gm_l0;
            void * t90 = gm_l7;
            uint8_t t91 = gm_f_iter_stable_k9c87oo_sso7d0d((void *)NULL, cx, NULL, t89, t90);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            if (t91) {
                void * t92 = gm_l0;
                void * t93 = gm_l8;
                uint8_t t94 = gm_f_iter_stable_k9c87oo_sso7d0d((void *)NULL, cx, NULL, t92, t93);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l20 = t94;
            } else {
                gm_l20 = ((uint8_t)0);
            }
            uint8_t t95 = gm_l20;
            gm_l16 = t95;
            goto gm_lb1;
        }
gm_lb19:;
        {
            uint8_t t96 = GM_LD(uint8_t, ((((uint8_t *)t35) + 8) + 0));
            uint8_t t97 = (uint8_t)(t96 == ((uint8_t)18ULL));
            if (!t97) {
                goto gm_lb20;
            }
            void * t98 = GM_LD(void *, ((((uint8_t *)t35) + 8) + 8));
            gm_l9 = t98;
            gm_b16_8 t99 = GM_LD(gm_b16_8, (((((uint8_t *)t35) + 8) + 8) + 8));
            gm_l10 = t99;
            void * t100 = gm_l9;
            {
                {
                    uint8_t t101 = GM_LD(uint8_t, ((((uint8_t *)t100) + 8) + 0));
                    uint8_t t102 = (uint8_t)(t101 == ((uint8_t)8ULL));
                    if (!t102) {
                        goto gm_lb22;
                    }
                    gm_l21 = ((uint8_t)0);
                    goto gm_lb21;
                }
gm_lb22:;
                {
                    gm_l21 = ((uint8_t)1);
                    goto gm_lb21;
                }
gm_lb23:;
                gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 288, 16);
            }
gm_lb21:;
            uint8_t t103 = gm_l21;
            if (t103) {
                F.ret = ((uint8_t)0);
                goto gm_fret;
            }
            gm_b16_8 t104 = gm_l10;
            gm_l11 = t104;
            gm_l12 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t105 = gm_l12;
                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint8_t t107 = (t105 < t106);
                    if (!t107) {
                        goto gm_lb24;
                    }
                    {
                        void * t108 = GM_LD(void *, ((uint8_t *)&gm_l11));
                        uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                        uint64_t t110 = gm_l12;
                        {
                            {
                                memmove(((uint8_t *)&F.l13), (((uint8_t *)t108) + (uintptr_t)t110 * 152), 152);
                                {
                                    {
                                        uint8_t t111 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                                        uint8_t t112 = (uint8_t)(t111 == ((uint8_t)0ULL));
                                        if (!t112) {
                                            goto gm_lb30;
                                        }
                                        memmove(((uint8_t *)&F.l14), (((uint8_t *)&F.l13) + 8), 96);
                                        void * t113 = gm_l0;
                                        void * t114 = (void *)((uint8_t *)&F.l14);
                                        uint8_t t115 = gm_f_iter_stable_k9c87oo_sso7d0d((void *)NULL, cx, NULL, t113, t114);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t116 = (uint8_t)!t115;
                                        if (t116) {
                                            F.ret = ((uint8_t)0);
                                            goto gm_fret;
                                        }
                                        goto gm_lb29;
                                    }
gm_lb30:;
                                    {
                                        uint8_t t117 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                                        uint8_t t118 = (uint8_t)(t117 == ((uint8_t)1ULL));
                                        if (!t118) {
                                            goto gm_lb31;
                                        }
                                        memmove(((uint8_t *)&F.l15), ((((uint8_t *)&F.l13) + 8) + 32), 96);
                                        void * t119 = gm_l0;
                                        void * t120 = (void *)((uint8_t *)&F.l15);
                                        uint8_t t121 = gm_f_iter_stable_k9c87oo_sso7d0d((void *)NULL, cx, NULL, t119, t120);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        uint8_t t122 = (uint8_t)!t121;
                                        if (t122) {
                                            F.ret = ((uint8_t)0);
                                            goto gm_fret;
                                        }
                                        goto gm_lb29;
                                    }
gm_lb31:;
                                    {
                                        uint8_t t123 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                                        uint8_t t124 = (uint8_t)(t123 == ((uint8_t)2ULL));
                                        if (!t124) {
                                            goto gm_lb32;
                                        }
                                        F.ret = ((uint8_t)0);
                                        goto gm_fret;
                                    }
gm_lb32:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 290, 17);
                                }
gm_lb29:;
                                goto gm_lb27;
                            }
gm_lb28:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 289, 13);
                        }
gm_lb27:;
                    }
gm_lb26:;
                    uint64_t t125 = gm_l12;
                    uint64_t t126 = (uint64_t)((uint64_t)t125 + (uint64_t)((uint64_t)1ULL));
                    gm_l12 = t126;
                }
            }
gm_lb24:;
            gm_l16 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb20:;
        {
            void * t127 = gm_l0;
            void * t128 = gm_l1;
            uint8_t t129 = gm_f_denotes_type_jgfet92_sso7d0d((void *)NULL, cx, NULL, t127, t128);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l16 = t129;
            goto gm_lb1;
        }
gm_lb33:;
        gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 279, 5);
    }
gm_lb1:;
    uint8_t t130 = gm_l16;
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
__attribute__((aligned(4))) void gm_f_iterator_arg_r0if28f(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_iterator_arg_r0if28f F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    uint32_t gm_l4; /* y */
    uint8_t gm_l5; /* yields */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tiilmfd16v3fc gm_l8; /* x */
    void * gm_l9; /* inner */
    void * gm_l10; /* x */
    void * gm_l13; /* lit */
    GM_STACK_CHECK(&F, 1091u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_ti19qe78ki36r gm_l14;
    gm_tlehlk3mrhb8h gm_l15;
    uint8_t gm_l16;
    {
        {
            {
                void * t15 = gm_l0;
                void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
                void * t17 = (void *)(((uint8_t *)t16) + 8);
                gm_t88rcucg1b7uk t18 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l15, t17, GM_CONV(gm_csguankko4lmhd, t18));
            }
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)15ULL));
            if (!t20) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l15) + 8), 48);
            }
            void * t21 = gm_l0;
            void * t22 = GM_LD(void *, (((uint8_t *)t21) + 384));
            uint8_t t23 = (uint8_t)(((((uint8_t *)t22) + 2220))[4] != 0);
            if (t23) {
                uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t22) + 2220));
                gm_l4 = t24;
            } else {
                memset(&(*(gm_ti19qe78ki36r *)gm_out), 0, sizeof (*(gm_ti19qe78ki36r *)gm_out));
                goto gm_fdone;
            }
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
            uint8_t t26 = (t25 > ((uint64_t)0ULL));
            if (t26) {
                memset(&(*(gm_ti19qe78ki36r *)gm_out), 0, sizeof (*(gm_ti19qe78ki36r *)gm_out));
                goto gm_fdone;
            }
            gm_l5 = ((uint8_t)0);
            gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 24));
            gm_l6 = t27;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t28 = gm_l7;
                    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t30 = (t28 < t29);
                    if (!t30) {
                        goto gm_lb3;
                    }
                    {
                        void * t31 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t33 = gm_l7;
                        {
                            {
                                memmove(((uint8_t *)&gm_l8), (((uint8_t *)t31) + (uintptr_t)t33 * 24), 24);
                                uint32_t t34 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                uint32_t t35 = gm_l4;
                                uint8_t t36 = ((t34 == t35));
                                if (t36) {
                                    gm_l5 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 221, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t37 = gm_l7;
                    uint64_t t38 = (uint64_t)((uint64_t)t37 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t38;
                }
            }
gm_lb3:;
            uint8_t t39 = gm_l5;
            uint8_t t40 = (uint8_t)!t39;
            if (t40) {
                memset(&(*(gm_ti19qe78ki36r *)gm_out), 0, sizeof (*(gm_ti19qe78ki36r *)gm_out));
                goto gm_fdone;
            }
            void * t41 = gm_l1;
            gm_l9 = t41;
            {
                for (;;) {
                    void * t42 = gm_l9;
                    uint8_t t43 = GM_LD(uint8_t, ((((uint8_t *)t42) + 8) + 0));
                    uint8_t t44 = (uint8_t)(t43 == ((uint8_t)9ULL));
                    if (!t44) {
                        goto gm_lb8;
                    }
                    void * t45 = GM_LD(void *, ((((uint8_t *)t42) + 8) + 8));
                    gm_l10 = t45;
                    {
                        void * t46 = gm_l10;
                        gm_l9 = t46;
                    }
gm_lb10:;
                }
            }
gm_lb8:;
            void * t47 = gm_l9;
            {
                {
                    uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t47) + 8) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)18ULL));
                    if (!t49) {
                        goto gm_lb12;
                    }
                    gm_l16 = ((uint8_t)0);
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    gm_l16 = ((uint8_t)1);
                    goto gm_lb11;
                }
gm_lb13:;
                gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 227, 8);
            }
gm_lb11:;
            uint8_t t50 = gm_l16;
            if (t50) {
                memset(&(*(gm_ti19qe78ki36r *)gm_out), 0, sizeof (*(gm_ti19qe78ki36r *)gm_out));
                goto gm_fdone;
            }
            {
                void * t51 = gm_l0;
                void * t52 = gm_l9;
                gm_f_hoist_iterator_call_5rmgsce((void *)&F.l11, (void *)NULL, cx, NULL, t51, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t53 = gm_f_empty_slice_ito0pap();
                gm_th2lqbo77pvsc t54;
                memset(&t54, 0, sizeof t54);
                void * t55 = gm_l1;
                gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 80));
                GM_ST(uint8_t, (uint8_t *)&F.l12 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l12 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l12 + 20, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l12 + 68, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&F.l12 + 0), t53);
                GM_ST(uint8_t, ((uint8_t *)&F.l12 + 16), ((uint8_t)0));
                GM_ST(void *, ((uint8_t *)&F.l12 + 24), ((void *)0));
                GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l12 + 32), t54);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&F.l12 + 56), t56);
            }
            {
                gm_tlivgedjs5ps3 t57 = GM_LD(gm_tlivgedjs5ps3, ((uint8_t *)&F.l12));
                gm_b16_8 t58 = gm_f_empty_slice_3jt8vgk();
                void * t59 = gm_f_new_ve8bb01((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l11)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k0gn7sac5pt)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t60 = gm_l1;
                gm_tl874t2atnlh3 t61 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t60) + 80));
                gm_tapdr2ag17fh7 t62;
                memset(&t62, 0, sizeof t62);
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)1ULL));
                GM_ST(void *, ((uint8_t *)&t62 + 8), t59);
                gm_t0kv05e068jrn t63;
                GM_ST(uint32_t, (uint8_t *)&t63 + 148, 0);
                GM_ST(gm_tlivgedjs5ps3, ((uint8_t *)&t63 + 0), t57);
                GM_ST(gm_b16_8, ((uint8_t *)&t63 + 72), t58);
                GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&t63 + 88), t62);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t63 + 136), t61);
                void * t64 = gm_f_new_cnt7p5u((void *)NULL, cx, NULL, &t63, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k8upcoeidcs)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t64;
            }
            void * t65 = gm_l0;
            void * t66 = (void *)(((uint8_t *)t65) + 1328);
            void * t67 = gm_l1;
            gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t67) + 80));
            gm_b0_1 t69 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t66, t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t70 = gm_l1;
                uint32_t t71 = GM_LD(uint32_t, ((uint8_t *)t70));
                void * t72 = gm_l13;
                void * t73 = gm_l1;
                gm_tl874t2atnlh3 t74 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t73) + 80));
                gm_tgred596vnmpr t75;
                memset(&t75, 0, sizeof t75);
                GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)35ULL));
                GM_ST(void *, ((uint8_t *)&t75 + 8), t72);
                gm_t5si4verbkncp t76;
                GM_ST(uint32_t, (uint8_t *)&t76 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t76 + 92, 0);
                GM_ST(uint32_t, ((uint8_t *)&t76 + 0), t71);
                GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t76 + 8), t75);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t76 + 80), t74);
                GM_ST(uint8_t, (uint8_t *)&gm_l14 + 97, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l14 + 98, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l14 + 100, 0);
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&gm_l14), t76);
                ((uint8_t *)&gm_l14)[96] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_ti19qe78ki36r *)gm_out), 0, sizeof (*(gm_ti19qe78ki36r *)gm_out));
        goto gm_fdone;
        gm_l14 = GM_ZERO(gm_ti19qe78ki36r);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l14), 104);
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
__attribute__((aligned(4))) void gm_f_iterator_arg_r0if28f_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_iterator_arg_r0if28f F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    uint32_t gm_l4; /* y */
    uint8_t gm_l5; /* yields */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tiilmfd16v3fc gm_l8; /* x */
    void * gm_l9; /* inner */
    void * gm_l10; /* x */
    void * gm_l13; /* lit */
    GM_STACK_CHECK(&F, 1091u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_ti19qe78ki36r gm_l14;
    gm_tlehlk3mrhb8h gm_l15;
    uint8_t gm_l16;
    {
        {
            {
                void * t15 = gm_l0;
                void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
                void * t17 = (void *)(((uint8_t *)t16) + 8);
                gm_t88rcucg1b7uk t18 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l15, t17, GM_CONV(gm_csguankko4lmhd, t18));
            }
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)15ULL));
            if (!t20) {
                goto gm_lb2;
            }
            {
                memmove(((uint8_t *)&F.l3), (((uint8_t *)&gm_l15) + 8), 48);
            }
            void * t21 = gm_l0;
            void * t22 = GM_LD(void *, (((uint8_t *)t21) + 384));
            uint8_t t23 = (uint8_t)(((((uint8_t *)t22) + 2220))[4] != 0);
            if (t23) {
                uint32_t t24 = GM_LD(uint32_t, (((uint8_t *)t22) + 2220));
                gm_l4 = t24;
            } else {
                memset(&(*(gm_ti19qe78ki36r *)gm_out), 0, sizeof (*(gm_ti19qe78ki36r *)gm_out));
                goto gm_fdone;
            }
            uint64_t t25 = GM_LD(uint64_t, (((uint8_t *)&F.l3) + 8));
            uint8_t t26 = (t25 > ((uint64_t)0ULL));
            if (t26) {
                memset(&(*(gm_ti19qe78ki36r *)gm_out), 0, sizeof (*(gm_ti19qe78ki36r *)gm_out));
                goto gm_fdone;
            }
            gm_l5 = ((uint8_t)0);
            gm_b16_8 t27 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 24));
            gm_l6 = t27;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t28 = gm_l7;
                    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t30 = (t28 < t29);
                    if (!t30) {
                        goto gm_lb3;
                    }
                    {
                        void * t31 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t33 = gm_l7;
                        {
                            {
                                memmove(((uint8_t *)&gm_l8), (((uint8_t *)t31) + (uintptr_t)t33 * 24), 24);
                                uint32_t t34 = GM_LD(uint32_t, ((uint8_t *)&gm_l8));
                                uint32_t t35 = gm_l4;
                                uint8_t t36 = ((t34 == t35));
                                if (t36) {
                                    gm_l5 = ((uint8_t)1);
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 221, 5);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t37 = gm_l7;
                    uint64_t t38 = (uint64_t)((uint64_t)t37 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t38;
                }
            }
gm_lb3:;
            uint8_t t39 = gm_l5;
            uint8_t t40 = (uint8_t)!t39;
            if (t40) {
                memset(&(*(gm_ti19qe78ki36r *)gm_out), 0, sizeof (*(gm_ti19qe78ki36r *)gm_out));
                goto gm_fdone;
            }
            void * t41 = gm_l1;
            gm_l9 = t41;
            {
                for (;;) {
                    void * t42 = gm_l9;
                    uint8_t t43 = GM_LD(uint8_t, ((((uint8_t *)t42) + 8) + 0));
                    uint8_t t44 = (uint8_t)(t43 == ((uint8_t)9ULL));
                    if (!t44) {
                        goto gm_lb8;
                    }
                    void * t45 = GM_LD(void *, ((((uint8_t *)t42) + 8) + 8));
                    gm_l10 = t45;
                    {
                        void * t46 = gm_l10;
                        gm_l9 = t46;
                    }
gm_lb10:;
                }
            }
gm_lb8:;
            void * t47 = gm_l9;
            {
                {
                    uint8_t t48 = GM_LD(uint8_t, ((((uint8_t *)t47) + 8) + 0));
                    uint8_t t49 = (uint8_t)(t48 == ((uint8_t)18ULL));
                    if (!t49) {
                        goto gm_lb12;
                    }
                    gm_l16 = ((uint8_t)0);
                    goto gm_lb11;
                }
gm_lb12:;
                {
                    gm_l16 = ((uint8_t)1);
                    goto gm_lb11;
                }
gm_lb13:;
                gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 227, 8);
            }
gm_lb11:;
            uint8_t t50 = gm_l16;
            if (t50) {
                memset(&(*(gm_ti19qe78ki36r *)gm_out), 0, sizeof (*(gm_ti19qe78ki36r *)gm_out));
                goto gm_fdone;
            }
            {
                void * t51 = gm_l0;
                void * t52 = gm_l9;
                gm_f_hoist_iterator_call_5rmgsce_sso7d0d((void *)&F.l11, (void *)NULL, cx, NULL, t51, t52);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                gm_b16_8 t53 = gm_f_empty_slice_ito0pap();
                gm_th2lqbo77pvsc t54;
                memset(&t54, 0, sizeof t54);
                void * t55 = gm_l1;
                gm_tl874t2atnlh3 t56 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t55) + 80));
                GM_ST(uint8_t, (uint8_t *)&F.l12 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&F.l12 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l12 + 20, 0);
                GM_ST(uint32_t, (uint8_t *)&F.l12 + 68, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&F.l12 + 0), t53);
                GM_ST(uint8_t, ((uint8_t *)&F.l12 + 16), ((uint8_t)0));
                GM_ST(void *, ((uint8_t *)&F.l12 + 24), ((void *)0));
                GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&F.l12 + 32), t54);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&F.l12 + 56), t56);
            }
            {
                gm_tlivgedjs5ps3 t57 = GM_LD(gm_tlivgedjs5ps3, ((uint8_t *)&F.l12));
                gm_b16_8 t58 = gm_f_empty_slice_3jt8vgk();
                void * t59 = gm_f_new_ve8bb01_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5si4verbkncp *)((uint8_t *)&F.l11)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k0gn7sac5pt)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t60 = gm_l1;
                gm_tl874t2atnlh3 t61 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t60) + 80));
                gm_tapdr2ag17fh7 t62;
                memset(&t62, 0, sizeof t62);
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)1ULL));
                GM_ST(void *, ((uint8_t *)&t62 + 8), t59);
                gm_t0kv05e068jrn t63;
                GM_ST(uint32_t, (uint8_t *)&t63 + 148, 0);
                GM_ST(gm_tlivgedjs5ps3, ((uint8_t *)&t63 + 0), t57);
                GM_ST(gm_b16_8, ((uint8_t *)&t63 + 72), t58);
                GM_ST(gm_tapdr2ag17fh7, ((uint8_t *)&t63 + 88), t62);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t63 + 136), t61);
                void * t64 = gm_f_new_cnt7p5u_sso7d0d((void *)NULL, cx, NULL, &t63, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k8upcoeidcs)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l13 = t64;
            }
            void * t65 = gm_l0;
            void * t66 = (void *)(((uint8_t *)t65) + 1328);
            void * t67 = gm_l1;
            gm_tl874t2atnlh3 t68 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t67) + 80));
            gm_b0_1 t69 = gm_f_push_0mk7udh_sso7d0d((void *)NULL, cx, NULL, t66, t68);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            {
                void * t70 = gm_l1;
                uint32_t t71 = GM_LD(uint32_t, ((uint8_t *)t70));
                void * t72 = gm_l13;
                void * t73 = gm_l1;
                gm_tl874t2atnlh3 t74 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t73) + 80));
                gm_tgred596vnmpr t75;
                memset(&t75, 0, sizeof t75);
                GM_ST(uint8_t, ((uint8_t *)&t75 + 0), ((uint8_t)35ULL));
                GM_ST(void *, ((uint8_t *)&t75 + 8), t72);
                gm_t5si4verbkncp t76;
                GM_ST(uint32_t, (uint8_t *)&t76 + 4, 0);
                GM_ST(uint32_t, (uint8_t *)&t76 + 92, 0);
                GM_ST(uint32_t, ((uint8_t *)&t76 + 0), t71);
                GM_ST(gm_tgred596vnmpr, ((uint8_t *)&t76 + 8), t75);
                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t76 + 80), t74);
                GM_ST(uint8_t, (uint8_t *)&gm_l14 + 97, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l14 + 98, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l14 + 100, 0);
                GM_ST(gm_t5si4verbkncp, ((uint8_t *)&gm_l14), t76);
                ((uint8_t *)&gm_l14)[96] = 1;
            }
            goto gm_lb1;
        }
gm_lb2:;
        memset(&(*(gm_ti19qe78ki36r *)gm_out), 0, sizeof (*(gm_ti19qe78ki36r *)gm_out));
        goto gm_fdone;
        gm_l14 = GM_ZERO(gm_ti19qe78ki36r);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l14), 104);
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
__attribute__((aligned(4))) uint8_t gm_f_iterator_call_as_value_00i5mch(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_iterator_call_as_value_00i5mch F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e0 */
    void * gm_l2; /* v */
    gm_t88rcucg1b7uk gm_l3; /* param */
    void * gm_l4; /* e */
    void * gm_l5; /* x */
    void * gm_l6; /* tys */
    gm_b16_8 gm_l7; /* text */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* i */
    gm_b16_8 gm_l10; /* c */
    gm_b16_8 gm_l11; /* p */
    uint64_t gm_l12; /* i */
    GM_STACK_CHECK(&F, 1221u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    gm_tf5srh4mp4b3i gm_l17;
    void * t15 = gm_l1;
    gm_l4 = t15;
    {
        for (;;) {
            void * t16 = gm_l4;
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)9ULL));
            if (!t18) {
                goto gm_lb1;
            }
            void * t19 = GM_LD(void *, ((((uint8_t *)t16) + 8) + 8));
            gm_l5 = t19;
            {
                void * t20 = gm_l5;
                gm_l4 = t20;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 384));
    void * t23 = (void *)(((uint8_t *)t22) + 8);
    gm_l6 = t23;
    void * t24 = gm_l4;
    {
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)18ULL));
            if (!t26) {
                goto gm_lb5;
            }
            gm_l15 = ((uint8_t)0);
            goto gm_lb4;
        }
gm_lb5:;
        {
            gm_l15 = ((uint8_t)1);
            goto gm_lb4;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 195, 8);
    }
gm_lb4:;
    uint8_t t27 = gm_l15;
    if (t27) {
        gm_l14 = ((uint8_t)1);
    } else {
        void * t28 = gm_l6;
        void * t29 = gm_l0;
        void * t30 = (void *)(((uint8_t *)t29) + 440);
        void * t31 = gm_l0;
        void * t32 = GM_LD(void *, (((uint8_t *)t31) + 384));
        void * t33 = gm_l2;
        gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t33));
        gm_t88rcucg1b7uk t35 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t30, t32, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t36 = gm_f_is_unit_n83ttnb(t28, GM_CONV(gm_csguankko4lmhd, t35));
        uint8_t t37 = (uint8_t)!t36;
        gm_l14 = t37;
    }
    uint8_t t38 = gm_l14;
    if (t38) {
        gm_l13 = ((uint8_t)1);
    } else {
        void * t39 = gm_l6;
        void * t40 = gm_l0;
        void * t41 = (void *)(((uint8_t *)t40) + 440);
        void * t42 = gm_l0;
        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 384));
        gm_t88rcucg1b7uk t44 = gm_l3;
        gm_t88rcucg1b7uk t45 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t41, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t46 = gm_f_is_unit_n83ttnb(t39, GM_CONV(gm_csguankko4lmhd, t45));
        gm_l13 = t46;
    }
    uint8_t t47 = gm_l13;
    if (t47) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t48 = gm_l4;
    gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t48) + 80));
    void * t50 = gm_l0;
    gm_b16_8 t51 = GM_LD(gm_b16_8, (((uint8_t *)t50) + 1080));
    uint8_t t52 = 0;
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t51) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t51))) + i * 12, ((uint8_t *)&t49))) { t52 = 1; break; }
    uint8_t t53 = (uint8_t)(!t52);
    if (t53) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t54 = gm_l0;
    void * t55 = GM_LD(void *, (((uint8_t *)t54) + 384));
    void * t56 = GM_LD(void *, ((uint8_t *)t55));
    void * t57 = GM_LD(void *, ((uint8_t *)t56));
    void * t58 = gm_l4;
    uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)t58) + 80));
    void * t60 = gm_f_file_o15fqku(t57, t59);
    void * t61 = GM_LD(void *, (((uint8_t *)t60) + 16));
    uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t60) + 16) + 8));
    void * t63 = gm_l4;
    uint32_t t64 = GM_LD(uint32_t, ((((uint8_t *)t63) + 80) + 4));
    void * t65 = gm_l4;
    uint32_t t66 = GM_LD(uint32_t, ((((uint8_t *)t65) + 80) + 8));
    uint64_t t67 = (uintptr_t)t64;
    uint64_t t68 = (uintptr_t)t66;
    if (t67 > t68 || t68 > (uintptr_t)t62) gm_trap_slice(t67, t68, t62, gm_srcoimgd0jo62fr, 197, 13);
    uint64_t t69 = ((uintptr_t)t66) - (uintptr_t)t64;
    gm_b16_8 t70;
    GM_ST(void *, (uint8_t *)&t70, (void *)(((uint8_t *)t61 + (uintptr_t)t64 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(t69));
    gm_l7 = t70;
    {
        {
            gm_b16_8 t71 = gm_l7;
            gm_b16_8 t72;
            GM_ST(void *, (uint8_t *)&t72, (void *)(gm_smooaouqmm8dj));
            GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(1));
            gm_tf5srh4mp4b3i t73 = gm_f_find_nab29co(t71, t72);
            gm_l16 = t73;
            uint8_t t74 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
            if (!t74) {
                goto gm_lb8;
            }
            uint64_t t75 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
            gm_l8 = t75;
            void * t76 = GM_LD(void *, ((uint8_t *)&gm_l7));
            uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint64_t t78 = gm_l8;
            uint64_t t79 = (uintptr_t)((uint64_t)0ULL);
            uint64_t t80 = (uintptr_t)t78;
            if (t79 > t80 || t80 > (uintptr_t)t77) gm_trap_slice(t79, t80, t77, gm_srcoimgd0jo62fr, 198, 42);
            uint64_t t81 = ((uintptr_t)t78) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t82;
            GM_ST(void *, (uint8_t *)&t82, (void *)(((uint8_t *)t76 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(t81));
            gm_l7 = t82;
            goto gm_lb7;
        }
gm_lb8:;
    }
gm_lb7:;
    {
        {
            gm_b16_8 t83 = gm_l7;
            gm_b16_8 t84;
            GM_ST(void *, (uint8_t *)&t84, (void *)(gm_sl3q52ep6aa53));
            GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(1));
            gm_tf5srh4mp4b3i t85 = gm_f_rfind_ai5s2js(t83, t84);
            gm_l17 = t85;
            uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l17))[8] != 0);
            if (!t86) {
                goto gm_lb10;
            }
            uint64_t t87 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
            gm_l9 = t87;
            void * t88 = GM_LD(void *, ((uint8_t *)&gm_l7));
            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint64_t t90 = gm_l9;
            uint64_t r91; bool o92 = __builtin_add_overflow(t90, ((uint64_t)1ULL), &r91);
            if (o92) gm_trap("integer overflow in `+`", gm_srcoimgd0jo62fr, 199, 48);
            uint64_t t93 = r91;
            uint64_t t94 = (uintptr_t)t93;
            uint64_t t95 = (uintptr_t)t89;
            if (t94 > t95 || t95 > (uintptr_t)t89) gm_trap_slice(t94, t95, t89, gm_srcoimgd0jo62fr, 199, 43);
            uint64_t t96 = ((uintptr_t)t89) - (uintptr_t)t93;
            gm_b16_8 t97;
            GM_ST(void *, (uint8_t *)&t97, (void *)(((uint8_t *)t88 + (uintptr_t)t93 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(t96));
            gm_l7 = t97;
            goto gm_lb9;
        }
gm_lb10:;
    }
gm_lb9:;
    gm_b16_8 t98 = gm_l7;
    gm_b16_8 t99 = gm_f_trim_fdrfe6i(t98);
    gm_l10 = t99;
    void * t100 = gm_l0;
    void * t101 = gm_l0;
    void * t102 = (void *)(((uint8_t *)t101) + 440);
    void * t103 = gm_l0;
    void * t104 = GM_LD(void *, (((uint8_t *)t103) + 384));
    gm_t88rcucg1b7uk t105 = gm_l3;
    gm_t88rcucg1b7uk t106 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t102, t104, t105);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t107 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t100, t106);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t107;
    void * t108 = gm_l0;
    void * t109 = gm_l4;
    gm_tl874t2atnlh3 t110 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t109) + 80));
    gm_b16_8 t111 = gm_l10;
    gm_b16_8 t112 = gm_l11;
    gm_b16_8 t113 = gm_l10;
    gm_b16_8 t114 = gm_l10;
    gm_t0uuhaljsf410 t115;
    GM_ST(gm_b16_8, ((uint8_t *)&t115 + 0), t111);
    GM_ST(gm_b16_8, ((uint8_t *)&t115 + 16), t112);
    GM_ST(gm_b16_8, ((uint8_t *)&t115 + 32), t113);
    GM_ST(gm_b16_8, ((uint8_t *)&t115 + 48), t114);
    gm_b16_8 t116 = gm_f_format_mpnc7rc((void *)NULL, cx, NULL, &t115);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t117 = GM_LD(gm_b16_8, ((uint8_t *)&t116));
    gm_b0_1 t118 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t108, t110, t117);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t119 = gm_l12;
            void * t120 = gm_l0;
            uint64_t t121 = GM_LD(uint64_t, ((((uint8_t *)t120) + 64) + 8));
            uint8_t t122 = (t119 < t121);
            if (!t122) {
                goto gm_lb11;
            }
            {
                void * t123 = gm_l0;
                void * t124 = GM_LD(void *, (((uint8_t *)t123) + 64));
                uint64_t t125 = GM_LD(uint64_t, ((((uint8_t *)t123) + 64) + 8));
                uint64_t t126 = gm_l12;
                if ((uintptr_t)t126 >= (uintptr_t)(t125)) gm_trap_index((uintptr_t)t126, t125, gm_srcoimgd0jo62fr, 205, 12);
                gm_tl874t2atnlh3 t127 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t124) + (uintptr_t)t126 * 40) + 24));
                void * t128 = gm_l4;
                gm_tl874t2atnlh3 t129 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t128) + 80));
                uint8_t t130 = (gm_eqff85ac10o3(((uint8_t *)&t127), ((uint8_t *)&t129)));
                if (t130) {
                    void * t131 = gm_l0;
                    void * t132 = (void *)(((uint8_t *)t131) + 64);
                    uint64_t t133 = gm_l12;
                    gm_tj44oivvogvtl t134;
                    gm_f_remove_vrfdutr((void *)&t134, t132, t133);
                } else {
                    uint64_t t135 = gm_l12;
                    uint64_t r136; bool o137 = __builtin_add_overflow(t135, ((uint64_t)1ULL), &r136);
                    if (o137) gm_trap("integer overflow in `+`", gm_srcoimgd0jo62fr, 208, 13);
                    uint64_t t138 = r136;
                    gm_l12 = t138;
                }
            }
gm_lb13:;
        }
    }
gm_lb11:;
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
__attribute__((aligned(4))) uint8_t gm_f_iterator_call_as_value_00i5mch_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_iterator_call_as_value_00i5mch F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e0 */
    void * gm_l2; /* v */
    gm_t88rcucg1b7uk gm_l3; /* param */
    void * gm_l4; /* e */
    void * gm_l5; /* x */
    void * gm_l6; /* tys */
    gm_b16_8 gm_l7; /* text */
    uint64_t gm_l8; /* i */
    uint64_t gm_l9; /* i */
    gm_b16_8 gm_l10; /* c */
    gm_b16_8 gm_l11; /* p */
    uint64_t gm_l12; /* i */
    GM_STACK_CHECK(&F, 1221u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    gm_tf5srh4mp4b3i gm_l16;
    gm_tf5srh4mp4b3i gm_l17;
    void * t15 = gm_l1;
    gm_l4 = t15;
    {
        for (;;) {
            void * t16 = gm_l4;
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t16) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)9ULL));
            if (!t18) {
                goto gm_lb1;
            }
            void * t19 = GM_LD(void *, ((((uint8_t *)t16) + 8) + 8));
            gm_l5 = t19;
            {
                void * t20 = gm_l5;
                gm_l4 = t20;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    void * t21 = gm_l0;
    void * t22 = GM_LD(void *, (((uint8_t *)t21) + 384));
    void * t23 = (void *)(((uint8_t *)t22) + 8);
    gm_l6 = t23;
    void * t24 = gm_l4;
    {
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t24) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)18ULL));
            if (!t26) {
                goto gm_lb5;
            }
            gm_l15 = ((uint8_t)0);
            goto gm_lb4;
        }
gm_lb5:;
        {
            gm_l15 = ((uint8_t)1);
            goto gm_lb4;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 195, 8);
    }
gm_lb4:;
    uint8_t t27 = gm_l15;
    if (t27) {
        gm_l14 = ((uint8_t)1);
    } else {
        void * t28 = gm_l6;
        void * t29 = gm_l0;
        void * t30 = (void *)(((uint8_t *)t29) + 440);
        void * t31 = gm_l0;
        void * t32 = GM_LD(void *, (((uint8_t *)t31) + 384));
        void * t33 = gm_l2;
        gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t33));
        gm_t88rcucg1b7uk t35 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t30, t32, t34);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t36 = gm_f_is_unit_n83ttnb(t28, GM_CONV(gm_csguankko4lmhd, t35));
        uint8_t t37 = (uint8_t)!t36;
        gm_l14 = t37;
    }
    uint8_t t38 = gm_l14;
    if (t38) {
        gm_l13 = ((uint8_t)1);
    } else {
        void * t39 = gm_l6;
        void * t40 = gm_l0;
        void * t41 = (void *)(((uint8_t *)t40) + 440);
        void * t42 = gm_l0;
        void * t43 = GM_LD(void *, (((uint8_t *)t42) + 384));
        gm_t88rcucg1b7uk t44 = gm_l3;
        gm_t88rcucg1b7uk t45 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t41, t43, t44);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t46 = gm_f_is_unit_n83ttnb(t39, GM_CONV(gm_csguankko4lmhd, t45));
        gm_l13 = t46;
    }
    uint8_t t47 = gm_l13;
    if (t47) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t48 = gm_l4;
    gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t48) + 80));
    void * t50 = gm_l0;
    gm_b16_8 t51 = GM_LD(gm_b16_8, (((uint8_t *)t50) + 1080));
    uint8_t t52 = 0;
    for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t51) + 8)); i++) if (gm_eqff85ac10o3(((uint8_t *)GM_LD(void *, ((uint8_t *)&t51))) + i * 12, ((uint8_t *)&t49))) { t52 = 1; break; }
    uint8_t t53 = (uint8_t)(!t52);
    if (t53) {
        F.ret = ((uint8_t)0);
        goto gm_fret;
    }
    void * t54 = gm_l0;
    void * t55 = GM_LD(void *, (((uint8_t *)t54) + 384));
    void * t56 = GM_LD(void *, ((uint8_t *)t55));
    void * t57 = GM_LD(void *, ((uint8_t *)t56));
    void * t58 = gm_l4;
    uint32_t t59 = GM_LD(uint32_t, (((uint8_t *)t58) + 80));
    void * t60 = gm_f_file_o15fqku(t57, t59);
    void * t61 = GM_LD(void *, (((uint8_t *)t60) + 16));
    uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t60) + 16) + 8));
    void * t63 = gm_l4;
    uint32_t t64 = GM_LD(uint32_t, ((((uint8_t *)t63) + 80) + 4));
    void * t65 = gm_l4;
    uint32_t t66 = GM_LD(uint32_t, ((((uint8_t *)t65) + 80) + 8));
    uint64_t t67 = (uintptr_t)t64;
    uint64_t t68 = (uintptr_t)t66;
    if (t67 > t68 || t68 > (uintptr_t)t62) gm_trap_slice(t67, t68, t62, gm_srcoimgd0jo62fr, 197, 13);
    uint64_t t69 = ((uintptr_t)t66) - (uintptr_t)t64;
    gm_b16_8 t70;
    GM_ST(void *, (uint8_t *)&t70, (void *)(((uint8_t *)t61 + (uintptr_t)t64 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t70 + 8, (uintptr_t)(t69));
    gm_l7 = t70;
    {
        {
            gm_b16_8 t71 = gm_l7;
            gm_b16_8 t72;
            GM_ST(void *, (uint8_t *)&t72, (void *)(gm_smooaouqmm8dj));
            GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(1));
            gm_tf5srh4mp4b3i t73 = gm_f_find_nab29co(t71, t72);
            gm_l16 = t73;
            uint8_t t74 = (uint8_t)((((uint8_t *)&gm_l16))[8] != 0);
            if (!t74) {
                goto gm_lb8;
            }
            uint64_t t75 = GM_LD(uint64_t, ((uint8_t *)&gm_l16));
            gm_l8 = t75;
            void * t76 = GM_LD(void *, ((uint8_t *)&gm_l7));
            uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint64_t t78 = gm_l8;
            uint64_t t79 = (uintptr_t)((uint64_t)0ULL);
            uint64_t t80 = (uintptr_t)t78;
            if (t79 > t80 || t80 > (uintptr_t)t77) gm_trap_slice(t79, t80, t77, gm_srcoimgd0jo62fr, 198, 42);
            uint64_t t81 = ((uintptr_t)t78) - (uintptr_t)((uint64_t)0ULL);
            gm_b16_8 t82;
            GM_ST(void *, (uint8_t *)&t82, (void *)(((uint8_t *)t76 + (uintptr_t)((uint64_t)0ULL) * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(t81));
            gm_l7 = t82;
            goto gm_lb7;
        }
gm_lb8:;
    }
gm_lb7:;
    {
        {
            gm_b16_8 t83 = gm_l7;
            gm_b16_8 t84;
            GM_ST(void *, (uint8_t *)&t84, (void *)(gm_sl3q52ep6aa53));
            GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(1));
            gm_tf5srh4mp4b3i t85 = gm_f_rfind_ai5s2js(t83, t84);
            gm_l17 = t85;
            uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l17))[8] != 0);
            if (!t86) {
                goto gm_lb10;
            }
            uint64_t t87 = GM_LD(uint64_t, ((uint8_t *)&gm_l17));
            gm_l9 = t87;
            void * t88 = GM_LD(void *, ((uint8_t *)&gm_l7));
            uint64_t t89 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
            uint64_t t90 = gm_l9;
            uint64_t r91; bool o92 = __builtin_add_overflow(t90, ((uint64_t)1ULL), &r91);
            if (o92) gm_trap("integer overflow in `+`", gm_srcoimgd0jo62fr, 199, 48);
            uint64_t t93 = r91;
            uint64_t t94 = (uintptr_t)t93;
            uint64_t t95 = (uintptr_t)t89;
            if (t94 > t95 || t95 > (uintptr_t)t89) gm_trap_slice(t94, t95, t89, gm_srcoimgd0jo62fr, 199, 43);
            uint64_t t96 = ((uintptr_t)t89) - (uintptr_t)t93;
            gm_b16_8 t97;
            GM_ST(void *, (uint8_t *)&t97, (void *)(((uint8_t *)t88 + (uintptr_t)t93 * 1)));
            GM_ST(uintptr_t, (uint8_t *)&t97 + 8, (uintptr_t)(t96));
            gm_l7 = t97;
            goto gm_lb9;
        }
gm_lb10:;
    }
gm_lb9:;
    gm_b16_8 t98 = gm_l7;
    gm_b16_8 t99 = gm_f_trim_fdrfe6i(t98);
    gm_l10 = t99;
    void * t100 = gm_l0;
    void * t101 = gm_l0;
    void * t102 = (void *)(((uint8_t *)t101) + 440);
    void * t103 = gm_l0;
    void * t104 = GM_LD(void *, (((uint8_t *)t103) + 384));
    gm_t88rcucg1b7uk t105 = gm_l3;
    gm_t88rcucg1b7uk t106 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t102, t104, t105);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t107 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t100, t106);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l11 = t107;
    void * t108 = gm_l0;
    void * t109 = gm_l4;
    gm_tl874t2atnlh3 t110 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t109) + 80));
    gm_b16_8 t111 = gm_l10;
    gm_b16_8 t112 = gm_l11;
    gm_b16_8 t113 = gm_l10;
    gm_b16_8 t114 = gm_l10;
    gm_t0uuhaljsf410 t115;
    GM_ST(gm_b16_8, ((uint8_t *)&t115 + 0), t111);
    GM_ST(gm_b16_8, ((uint8_t *)&t115 + 16), t112);
    GM_ST(gm_b16_8, ((uint8_t *)&t115 + 32), t113);
    GM_ST(gm_b16_8, ((uint8_t *)&t115 + 48), t114);
    gm_b16_8 t116 = gm_f_format_mpnc7rc_sso7d0d((void *)NULL, cx, NULL, &t115);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t117 = GM_LD(gm_b16_8, ((uint8_t *)&t116));
    gm_b0_1 t118 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t108, t110, t117);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t119 = gm_l12;
            void * t120 = gm_l0;
            uint64_t t121 = GM_LD(uint64_t, ((((uint8_t *)t120) + 64) + 8));
            uint8_t t122 = (t119 < t121);
            if (!t122) {
                goto gm_lb11;
            }
            {
                void * t123 = gm_l0;
                void * t124 = GM_LD(void *, (((uint8_t *)t123) + 64));
                uint64_t t125 = GM_LD(uint64_t, ((((uint8_t *)t123) + 64) + 8));
                uint64_t t126 = gm_l12;
                if ((uintptr_t)t126 >= (uintptr_t)(t125)) gm_trap_index((uintptr_t)t126, t125, gm_srcoimgd0jo62fr, 205, 12);
                gm_tl874t2atnlh3 t127 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t124) + (uintptr_t)t126 * 40) + 24));
                void * t128 = gm_l4;
                gm_tl874t2atnlh3 t129 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t128) + 80));
                uint8_t t130 = (gm_eqff85ac10o3(((uint8_t *)&t127), ((uint8_t *)&t129)));
                if (t130) {
                    void * t131 = gm_l0;
                    void * t132 = (void *)(((uint8_t *)t131) + 64);
                    uint64_t t133 = gm_l12;
                    gm_tj44oivvogvtl t134;
                    gm_f_remove_vrfdutr((void *)&t134, t132, t133);
                } else {
                    uint64_t t135 = gm_l12;
                    uint64_t r136; bool o137 = __builtin_add_overflow(t135, ((uint64_t)1ULL), &r136);
                    if (o137) gm_trap("integer overflow in `+`", gm_srcoimgd0jo62fr, 208, 13);
                    uint64_t t138 = r136;
                    gm_l12 = t138;
                }
            }
gm_lb13:;
        }
    }
gm_lb11:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lift_temps_7c6gk6l(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_lift_temps_7c6gk6l F;
    void * gm_l1; /* e */
    void * gm_l3; /* inner */
    uint32_t gm_l4; /* t */
    void * gm_l5; /* v */
    GM_STACK_CHECK(&F, 440u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    uint8_t gm_l6;
    void * t8 = gm_l1;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, ((((uint8_t *)t8) + 8) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)35ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t11 = GM_LD(uint8_t, ((((uint8_t *)t8) + 8) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)28ULL));
            if (!t12) {
                goto gm_lb3;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 175, 8);
    }
gm_lb1:;
    uint8_t t13 = gm_l6;
    if (t13) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            void * t14 = gm_l1;
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)25ULL));
            if (!t16) {
                goto gm_lb6;
            }
            void * t17 = GM_LD(void *, ((((uint8_t *)t14) + 8) + 8));
            gm_l3 = t17;
            void * t18 = F.l0;
            void * t19 = gm_l3;
            void * t20 = F.l2;
            gm_b0_1 t21 = gm_f_lift_temps_7c6gk6l((void *)NULL, cx, NULL, t18, t19, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t22 = F.l0;
            void * t23 = gm_l3;
            gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
            void * t25 = gm_l3;
            gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t25) + 72));
            uint32_t t27 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t22, t24, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t27;
            {
                void * t28 = gm_l3;
                void * t29 = gm_f_new_ve8bb01_2((void *)NULL, cx, NULL, &(*(gm_tu9od693vb52r *)((uint8_t *)t28)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kmnip3ksasl)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l5 = t29;
            }
            {
                void * t30 = gm_l3;
                void * t31 = gm_l3;
                gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t31));
                uint32_t t33 = gm_l4;
                void * t34 = gm_l3;
                gm_tl874t2atnlh3 t35 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t34) + 72));
                gm_t2utdmquh0c0o t36;
                memset(&t36, 0, sizeof t36);
                GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)15ULL));
                GM_ST(uint32_t, ((uint8_t *)&t36 + 8), t33);
                void * t37 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t32, &t36, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                memmove(((uint8_t *)t30), ((uint8_t *)t37), 88);
            }
            {
                void * t38 = F.l2;
                uint32_t t39 = gm_l4;
                void * t40 = gm_l5;
                gm_ttggq7ng4kp3p t41;
                GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t41 + 0), t39);
                GM_ST(void *, ((uint8_t *)&t41 + 8), t40);
                gm_trcmmd12cefb1 t42;
                GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t42 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t42 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t42 + 8), t41);
                gm_b0_1 t43 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t38, &t42);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t44 = gm_l1;
                void * t45 = gm_l3;
                gm_t2utdmquh0c0o t46;
                memset(&t46, 0, sizeof t46);
                GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)24ULL));
                GM_ST(void *, ((uint8_t *)&t46 + 8), t45);
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t44) + 8), t46);
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb6:;
    }
gm_lb5:;
    void * t47 = gm_l1;
    gm_closure t48 = ((gm_closure){(void *)gm_f_fn_l13pr9s, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t47, t48);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_lift_temps_7c6gk6l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_lift_temps_7c6gk6l F;
    void * gm_l1; /* e */
    void * gm_l3; /* inner */
    uint32_t gm_l4; /* t */
    void * gm_l5; /* v */
    GM_STACK_CHECK(&F, 440u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    gm_l1 = a1;
    F.l2 = a2;
    uint8_t gm_l6;
    void * t8 = gm_l1;
    {
        {
            uint8_t t9 = GM_LD(uint8_t, ((((uint8_t *)t8) + 8) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)35ULL));
            if (!t10) {
                goto gm_lb2;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t11 = GM_LD(uint8_t, ((((uint8_t *)t8) + 8) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)28ULL));
            if (!t12) {
                goto gm_lb3;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 175, 8);
    }
gm_lb1:;
    uint8_t t13 = gm_l6;
    if (t13) {
        F.ret = GM_ZERO(gm_b0_1);
        goto gm_fret;
    }
    {
        {
            void * t14 = gm_l1;
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)25ULL));
            if (!t16) {
                goto gm_lb6;
            }
            void * t17 = GM_LD(void *, ((((uint8_t *)t14) + 8) + 8));
            gm_l3 = t17;
            void * t18 = F.l0;
            void * t19 = gm_l3;
            void * t20 = F.l2;
            gm_b0_1 t21 = gm_f_lift_temps_7c6gk6l_sso7d0d((void *)NULL, cx, NULL, t18, t19, t20);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t22 = F.l0;
            void * t23 = gm_l3;
            gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t23));
            void * t25 = gm_l3;
            gm_tl874t2atnlh3 t26 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t25) + 72));
            uint32_t t27 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t22, t24, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t27;
            {
                void * t28 = gm_l3;
                void * t29 = gm_f_new_ve8bb01_2_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tu9od693vb52r *)((uint8_t *)t28)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kmnip3ksasl)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l5 = t29;
            }
            {
                void * t30 = gm_l3;
                void * t31 = gm_l3;
                gm_t88rcucg1b7uk t32 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t31));
                uint32_t t33 = gm_l4;
                void * t34 = gm_l3;
                gm_tl874t2atnlh3 t35 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t34) + 72));
                gm_t2utdmquh0c0o t36;
                memset(&t36, 0, sizeof t36);
                GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)15ULL));
                GM_ST(uint32_t, ((uint8_t *)&t36 + 8), t33);
                void * t37 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t32, &t36, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                memmove(((uint8_t *)t30), ((uint8_t *)t37), 88);
            }
            {
                void * t38 = F.l2;
                uint32_t t39 = gm_l4;
                void * t40 = gm_l5;
                gm_ttggq7ng4kp3p t41;
                GM_ST(uint32_t, (uint8_t *)&t41 + 4, 0);
                GM_ST(uint32_t, ((uint8_t *)&t41 + 0), t39);
                GM_ST(void *, ((uint8_t *)&t41 + 8), t40);
                gm_trcmmd12cefb1 t42;
                GM_ST(uint8_t, (uint8_t *)&t42 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t42 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t42 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t42 + 24, 0);
                GM_ST(uint8_t, ((uint8_t *)&t42 + 0), ((uint8_t)0ULL));
                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t42 + 8), t41);
                gm_b0_1 t43 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t38, &t42);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                void * t44 = gm_l1;
                void * t45 = gm_l3;
                gm_t2utdmquh0c0o t46;
                memset(&t46, 0, sizeof t46);
                GM_ST(uint8_t, ((uint8_t *)&t46 + 0), ((uint8_t)24ULL));
                GM_ST(void *, ((uint8_t *)&t46 + 8), t45);
                GM_ST(gm_t2utdmquh0c0o, (((uint8_t *)t44) + 8), t46);
            }
            F.ret = GM_ZERO(gm_b0_1);
            goto gm_fret;
        }
gm_lb6:;
    }
gm_lb5:;
    void * t47 = gm_l1;
    gm_closure t48 = ((gm_closure){(void *)gm_f_fn_l13pr9s, (void *)&F.h, cx});
    gm_f_for_each_child_fm49s73(t47, t48);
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
extern __attribute__((aligned(4))) void * gm_f_local_0mqb060(void *env, gm_node *cx, gm_node *inst, uint32_t a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void * gm_f_not_an_iterator_au10b3l(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_not_an_iterator_au10b3l F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    void * gm_l2; /* call */
    void * gm_l3; /* e */
    GM_STACK_CHECK(&F, 239u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l4;
    {
        {
            void * t4 = gm_l0;
            void * t5 = gm_l1;
            void * t6 = gm_l2;
            void * t7 = gm_f_for_each_value_5qklbg7((void *)NULL, cx, NULL, t4, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t7;
            uint8_t t8 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = GM_LD(void *, ((uint8_t *)&gm_l4));
            gm_l3 = t9;
            void * t10 = gm_l3;
            F.ret = t10;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 384));
    void * t13 = (void *)(((uint8_t *)t12) + 8);
    void * t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t14));
    uint8_t t16 = gm_f_is_error_8k27gd1(t13, GM_CONV(gm_csguankko4lmhd, t15));
    uint8_t t17 = (uint8_t)!t16;
    if (t17) {
        void * t18 = gm_l0;
        void * t19 = gm_l1;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 56));
        gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 80));
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sb8airrqr74u5));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(72));
        gm_b0_1 t23 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t18, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
    void * t26 = gm_l1;
    gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t26) + 104));
    void * t28 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t25, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t28;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_not_an_iterator_au10b3l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_not_an_iterator_au10b3l F;
    void * gm_l0; /* cx */
    void * gm_l1; /* f */
    void * gm_l2; /* call */
    void * gm_l3; /* e */
    GM_STACK_CHECK(&F, 239u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l4;
    {
        {
            void * t4 = gm_l0;
            void * t5 = gm_l1;
            void * t6 = gm_l2;
            void * t7 = gm_f_for_each_value_5qklbg7_sso7d0d((void *)NULL, cx, NULL, t4, t5, t6);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l4 = t7;
            uint8_t t8 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
            if (!t8) {
                goto gm_lb2;
            }
            void * t9 = GM_LD(void *, ((uint8_t *)&gm_l4));
            gm_l3 = t9;
            void * t10 = gm_l3;
            F.ret = t10;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t11 = gm_l0;
    void * t12 = GM_LD(void *, (((uint8_t *)t11) + 384));
    void * t13 = (void *)(((uint8_t *)t12) + 8);
    void * t14 = gm_l2;
    gm_t88rcucg1b7uk t15 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t14));
    uint8_t t16 = gm_f_is_error_8k27gd1(t13, GM_CONV(gm_csguankko4lmhd, t15));
    uint8_t t17 = (uint8_t)!t16;
    if (t17) {
        void * t18 = gm_l0;
        void * t19 = gm_l1;
        void * t20 = GM_LD(void *, (((uint8_t *)t19) + 56));
        gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 80));
        gm_b16_8 t22;
        GM_ST(void *, (uint8_t *)&t22, (void *)(gm_sb8airrqr74u5));
        GM_ST(uintptr_t, (uint8_t *)&t22 + 8, (uintptr_t)(72));
        gm_b0_1 t23 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t18, t21, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t24 = gm_l0;
    void * t25 = GM_LD(void *, (((uint8_t *)t24) + 384));
    void * t26 = gm_l1;
    gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t26) + 104));
    void * t28 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t25, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t28;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_place_iter_pre_qn5c5b5(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint64_t a3, void * a4) {
    struct gm_fr_place_iter_pre_qn5c5b5 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* bound */
    void * gm_l2; /* written */
    uint64_t gm_l3; /* i */
    void * gm_l4; /* stmts */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* j */
    void * gm_l8; /* v */
    GM_STACK_CHECK(&F, 403u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 1280) + 8));
    uint8_t t11 = (t10 > ((uint64_t)0ULL));
    if (t11) {
        void * t12 = gm_l2;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)t12));
        gm_l5 = t13;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t14 = gm_l6;
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t16 = (t14 < t15);
                if (!t16) {
                    goto gm_lb1;
                }
                {
                    void * t17 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t19 = gm_l6;
                    {
                        {
                            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t17) + (uintptr_t)t19 * 8));
                            gm_l7 = t20;
                            {
                                {
                                    void * t21 = gm_l1;
                                    void * t22 = GM_LD(void *, ((uint8_t *)t21));
                                    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t21) + 8));
                                    uint64_t t24 = gm_l7;
                                    if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcoimgd0jo62fr, 244, 21);
                                    uint8_t t25 = (uint8_t)(GM_LD(void *, (((uint8_t *)t22) + (uintptr_t)t24 * 8)) != 0);
                                    if (!t25) {
                                        goto gm_lb7;
                                    }
                                    void * t26 = GM_LD(void *, (((uint8_t *)t22) + (uintptr_t)t24 * 8));
                                    gm_l8 = t26;
                                    void * t27 = gm_l1;
                                    void * t28 = GM_LD(void *, ((uint8_t *)t27));
                                    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t27) + 8));
                                    uint64_t t30 = gm_l7;
                                    if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_srcoimgd0jo62fr, 244, 32);
                                    void * t31 = gm_l0;
                                    void * t32 = gm_l8;
                                    void * t33 = gm_l4;
                                    void * t34 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t31, t32, t33);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(void *, (((uint8_t *)t28) + (uintptr_t)t30 * 8), t34);
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 243, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t35 = gm_l6;
                uint64_t t36 = (uint64_t)((uint64_t)t35 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t36;
            }
        }
gm_lb1:;
        void * t37 = gm_l4;
        void * t38 = gm_l0;
        gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)t38) + 1280));
        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
        gm_b0_1 t41 = gm_f_extend_nkql463_2((void *)NULL, cx, NULL, t37, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t42 = gm_l0;
        gm_trqfvmjtt4sij t43;
        gm_f_list_ir0h3tc_2((void *)&t43, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t42) + 1280), t43);
    }
    void * t44 = gm_l2;
    uint64_t t45 = gm_l3;
    gm_b0_1 t46 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t44, t45);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_place_iter_pre_qn5c5b5_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2, uint64_t a3, void * a4) {
    struct gm_fr_place_iter_pre_qn5c5b5 F;
    void * gm_l0; /* cx */
    void * gm_l1; /* bound */
    void * gm_l2; /* written */
    uint64_t gm_l3; /* i */
    void * gm_l4; /* stmts */
    gm_b16_8 gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* j */
    void * gm_l8; /* v */
    GM_STACK_CHECK(&F, 403u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * t9 = gm_l0;
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t9) + 1280) + 8));
    uint8_t t11 = (t10 > ((uint64_t)0ULL));
    if (t11) {
        void * t12 = gm_l2;
        gm_b16_8 t13 = GM_LD(gm_b16_8, ((uint8_t *)t12));
        gm_l5 = t13;
        gm_l6 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t14 = gm_l6;
                uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                uint8_t t16 = (t14 < t15);
                if (!t16) {
                    goto gm_lb1;
                }
                {
                    void * t17 = GM_LD(void *, ((uint8_t *)&gm_l5));
                    uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                    uint64_t t19 = gm_l6;
                    {
                        {
                            uint64_t t20 = GM_LD(uint64_t, (((uint8_t *)t17) + (uintptr_t)t19 * 8));
                            gm_l7 = t20;
                            {
                                {
                                    void * t21 = gm_l1;
                                    void * t22 = GM_LD(void *, ((uint8_t *)t21));
                                    uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)t21) + 8));
                                    uint64_t t24 = gm_l7;
                                    if ((uintptr_t)t24 >= (uintptr_t)(t23)) gm_trap_index((uintptr_t)t24, t23, gm_srcoimgd0jo62fr, 244, 21);
                                    uint8_t t25 = (uint8_t)(GM_LD(void *, (((uint8_t *)t22) + (uintptr_t)t24 * 8)) != 0);
                                    if (!t25) {
                                        goto gm_lb7;
                                    }
                                    void * t26 = GM_LD(void *, (((uint8_t *)t22) + (uintptr_t)t24 * 8));
                                    gm_l8 = t26;
                                    void * t27 = gm_l1;
                                    void * t28 = GM_LD(void *, ((uint8_t *)t27));
                                    uint64_t t29 = GM_LD(uint64_t, (((uint8_t *)t27) + 8));
                                    uint64_t t30 = gm_l7;
                                    if ((uintptr_t)t30 >= (uintptr_t)(t29)) gm_trap_index((uintptr_t)t30, t29, gm_srcoimgd0jo62fr, 244, 32);
                                    void * t31 = gm_l0;
                                    void * t32 = gm_l8;
                                    void * t33 = gm_l4;
                                    void * t34 = gm_f_bind_temp_sa5rcbr_sso7d0d((void *)NULL, cx, NULL, t31, t32, t33);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    GM_ST(void *, (((uint8_t *)t28) + (uintptr_t)t30 * 8), t34);
                                    goto gm_lb6;
                                }
gm_lb7:;
                            }
gm_lb6:;
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srcoimgd0jo62fr, 243, 9);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t35 = gm_l6;
                uint64_t t36 = (uint64_t)((uint64_t)t35 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t36;
            }
        }
gm_lb1:;
        void * t37 = gm_l4;
        void * t38 = gm_l0;
        gm_b16_8 t39 = GM_LD(gm_b16_8, (((uint8_t *)t38) + 1280));
        gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
        gm_b0_1 t41 = gm_f_extend_nkql463_2_sso7d0d((void *)NULL, cx, NULL, t37, t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        void * t42 = gm_l0;
        gm_trqfvmjtt4sij t43;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t43, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_trqfvmjtt4sij, (((uint8_t *)t42) + 1280), t43);
    }
    void * t44 = gm_l2;
    uint64_t t45 = gm_l3;
    gm_b0_1 t46 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t44, t45);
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
