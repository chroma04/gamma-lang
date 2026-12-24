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
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k12a04tffoc_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k2ik5bo8hkp_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k3jlcpeg8b2_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k94t53tm0ps_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kentopp0l8q_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kgmh5kmlumn_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kgmuvj46cmf_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_km5sdhdai3d_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kptpc7q7hc4_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ks4ac8kcd11_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { unsigned __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_t9p38b040grms;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9p38b040grms) == 32 && _Alignof(gm_t9p38b040grms) == 16 && offsetof(gm_t9p38b040grms, f0) == 0 && offsetof(gm_t9p38b040grms, f1) == 16, "layout of `?u128`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { uint64_t f0; uint64_t f1; gm_b16_8 f2; } gm_tbccvikg6b96e;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; unsigned __int128 f1; } gm_tou0girmhri5g;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_t15hmfia7l7vj f0; } gm_t9qn66h8f0ski;
typedef struct { gm_tkaapcii86udk f0; uint8_t f1; uint8_t pe[7]; } gm_tab260m0n3sqj;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
_Static_assert(sizeof(gm_tbccvikg6b96e) == 32 && _Alignof(gm_tbccvikg6b96e) == 8 && offsetof(gm_tbccvikg6b96e, f0) == 0 && offsetof(gm_tbccvikg6b96e, f1) == 8 && offsetof(gm_tbccvikg6b96e, f2) == 16, "layout of `Layout`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_tkaapcii86udk f0; uint64_t f1; } gm_to6glrduves6o;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; gm_trqfvmjtt4sij f2; } gm_tolm6p7jp1hb3;
_Static_assert(sizeof(gm_tou0girmhri5g) == 32 && _Alignof(gm_tou0girmhri5g) == 16 && offsetof(gm_tou0girmhri5g, f0) == 0 && offsetof(gm_tou0girmhri5g, f1) == 16, "layout of `([]u8, u128)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { unsigned __int128 v0; double v1; uint8_t v2; void * v3; gm_tkaapcii86udk v4; gm_to6glrduves6o v5; void * v6; void * v7; void * v8; gm_ttggq7ng4kp3p v9; uint32_t v10; gm_ttggq7ng4kp3p v11; gm_ttggq7ng4kp3p v12; } f1; } gm_t6evimt84lndq;
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9qn66h8f0ski) == 12 && _Alignof(gm_t9qn66h8f0ski) == 4 && offsetof(gm_t9qn66h8f0ski, f0) == 0, "layout of `(Builtin,)`");
_Static_assert(sizeof(gm_tab260m0n3sqj) == 32 && _Alignof(gm_tab260m0n3sqj) == 8 && offsetof(gm_tab260m0n3sqj, f0) == 0 && offsetof(gm_tab260m0n3sqj, f1) == 24, "layout of `?Place`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_to6glrduves6o) == 32 && _Alignof(gm_to6glrduves6o) == 8 && offsetof(gm_to6glrduves6o, f0) == 0 && offsetof(gm_to6glrduves6o, f1) == 24, "layout of `(start: Place, len: u64)`");
_Static_assert(sizeof(gm_tolm6p7jp1hb3) == 72 && _Alignof(gm_tolm6p7jp1hb3) == 8 && offsetof(gm_tolm6p7jp1hb3, f0) == 0 && offsetof(gm_tolm6p7jp1hb3, f1) == 16 && offsetof(gm_tolm6p7jp1hb3, f2) == 32, "layout of `EvalTrap`");
typedef struct { void * f0; uint8_t p1[8]; gm_t6evimt84lndq f1; } gm_t2i13nq5toap9;
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_t6evimt84lndq) == 48 && _Alignof(gm_t6evimt84lndq) == 16 && offsetof(gm_t6evimt84lndq, f0) == 0 && offsetof(gm_t6evimt84lndq, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
typedef struct { uint64_t f0; uint8_t p1[8]; gm_t6evimt84lndq f1; } gm_thf8as07kj3uj;
typedef struct { gm_t6evimt84lndq f0; uint8_t f1; uint8_t pe[15]; } gm_tjoi8o798ne9k;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_tbil905j7kv47 f0; uint8_t f1; uint8_t pe[7]; } gm_tttf9il9dihkp;
_Static_assert(sizeof(gm_t2i13nq5toap9) == 64 && _Alignof(gm_t2i13nq5toap9) == 16 && offsetof(gm_t2i13nq5toap9, f0) == 0 && offsetof(gm_t2i13nq5toap9, f1) == 16, "layout of `(frame: ^Frame, value: Value)`");
typedef struct { gm_t5sshbe29di0m f0; uint8_t f1; uint8_t pe[7]; } gm_t4i3pu9sf6271;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { void * f0; uint32_t f1; uint8_t p2[4]; gm_tjoi8o798ne9k f2; } gm_ta160mkacvukc;
typedef struct { uint32_t f0; uint8_t p1[12]; gm_tjoi8o798ne9k f1; } gm_tbnj1edh31eaa;
_Static_assert(sizeof(gm_thf8as07kj3uj) == 64 && _Alignof(gm_thf8as07kj3uj) == 16 && offsetof(gm_thf8as07kj3uj, f0) == 0 && offsetof(gm_thf8as07kj3uj, f1) == 16, "layout of `(usize, Value)`");
_Static_assert(sizeof(gm_tjoi8o798ne9k) == 64 && _Alignof(gm_tjoi8o798ne9k) == 16 && offsetof(gm_tjoi8o798ne9k, f0) == 0 && offsetof(gm_tjoi8o798ne9k, f1) == 48, "layout of `?Value`");
_Static_assert(sizeof(gm_tttf9il9dihkp) == 56 && _Alignof(gm_tttf9il9dihkp) == 8 && offsetof(gm_tttf9il9dihkp, f0) == 0 && offsetof(gm_tttf9il9dihkp, f1) == 48, "layout of `?Int`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_ta160mkacvukc v0; gm_tbl8il92l97ut v1; gm_t2i13nq5toap9 v2; gm_tbnj1edh31eaa v3; void * v4; gm_tbgd14esf0jvi v5; } f1; } gm_t39uai1ajk3qv;
_Static_assert(sizeof(gm_t4i3pu9sf6271) == 104 && _Alignof(gm_t4i3pu9sf6271) == 8 && offsetof(gm_t4i3pu9sf6271, f0) == 0 && offsetof(gm_t4i3pu9sf6271, f1) == 96, "layout of `?Rat`");
_Static_assert(sizeof(gm_ta160mkacvukc) == 80 && _Alignof(gm_ta160mkacvukc) == 16 && offsetof(gm_ta160mkacvukc, f0) == 0 && offsetof(gm_ta160mkacvukc, f1) == 8 && offsetof(gm_ta160mkacvukc, f2) == 16, "layout of `(frame: ^Frame, label: u32, value: ?Value)`");
_Static_assert(sizeof(gm_tbnj1edh31eaa) == 80 && _Alignof(gm_tbnj1edh31eaa) == 16 && offsetof(gm_tbnj1edh31eaa, f0) == 0 && offsetof(gm_tbnj1edh31eaa, f1) == 16, "layout of `(with_id: u32, value: ?Value)`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; double v1; } f1; } gm_t26jhpkpc0sda;
_Static_assert(sizeof(gm_t39uai1ajk3qv) == 96 && _Alignof(gm_t39uai1ajk3qv) == 16 && offsetof(gm_t39uai1ajk3qv, f0) == 0 && offsetof(gm_t39uai1ajk3qv, f1) == 16, "layout of `Flow`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; gm_tkaapcii86udk v1; } f1; } gm_t5kq49rr2n9f8;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; gm_b16_8 v1; } f1; } gm_t65n7r6ql4pgd;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; unsigned __int128 v1; } f1; } gm_t8carr7mku484;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; } f1; } gm_t9j082e6qvnjj;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; gm_t6evimt84lndq v1; } f1; } gm_ttk92ufj2f6eh;
_Static_assert(sizeof(gm_t26jhpkpc0sda) == 112 && _Alignof(gm_t26jhpkpc0sda) == 16 && offsetof(gm_t26jhpkpc0sda, f0) == 0 && offsetof(gm_t26jhpkpc0sda, f1) == 16, "layout of `Flow!f64`");
_Static_assert(sizeof(gm_t5kq49rr2n9f8) == 112 && _Alignof(gm_t5kq49rr2n9f8) == 16 && offsetof(gm_t5kq49rr2n9f8, f0) == 0 && offsetof(gm_t5kq49rr2n9f8, f1) == 16, "layout of `Flow!Place`");
_Static_assert(sizeof(gm_t65n7r6ql4pgd) == 112 && _Alignof(gm_t65n7r6ql4pgd) == 16 && offsetof(gm_t65n7r6ql4pgd, f0) == 0 && offsetof(gm_t65n7r6ql4pgd, f1) == 16, "layout of `Flow![]Value`");
_Static_assert(sizeof(gm_t8carr7mku484) == 112 && _Alignof(gm_t8carr7mku484) == 16 && offsetof(gm_t8carr7mku484, f0) == 0 && offsetof(gm_t8carr7mku484, f1) == 16, "layout of `Flow!u128`");
_Static_assert(sizeof(gm_t9j082e6qvnjj) == 112 && _Alignof(gm_t9j082e6qvnjj) == 16 && offsetof(gm_t9j082e6qvnjj, f0) == 0 && offsetof(gm_t9j082e6qvnjj, f1) == 16, "layout of `Flow!()`");
_Static_assert(sizeof(gm_ttk92ufj2f6eh) == 112 && _Alignof(gm_ttk92ufj2f6eh) == 16 && offsetof(gm_ttk92ufj2f6eh, f0) == 0 && offsetof(gm_ttk92ufj2f6eh, f1) == 16, "layout of `Flow!Value`");
struct gm_fr_abs_4us7vu2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_abs_v7cf214 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_add_420lj6o {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_add_rukn8ev {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_append_sajo2rq {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_big_float_jmiufgl {
    gm_frame h;
    gm_tbil905j7kv47 l1; /* i */
    double ret;
};
struct gm_fr_big_of_1cq0qao {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_bit_058dl43 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_bits128_jigkui4 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    unsigned __int128 ret;
};
struct gm_fr_bits_lr3of4i {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint64_t ret;
};
struct gm_fr_builtin_psq6ql3 {
    gm_frame h;
    void * l0; /* m */
    gm_t15hmfia7l7vj l1; /* op */
    gm_b16_8 l2; /* args */
    void * l3; /* e */
    void * l4; /* tys */
    gm_tl874t2atnlh3 l5; /* span */
    uint8_t l6; /* ok */
    gm_t6evimt84lndq l7; /* msg */
    gm_b16_8 l8; /* text */
    gm_b16_8 l9; /* vals */
    gm_t6evimt84lndq l10; /* x */
    gm_t88rcucg1b7uk l11; /* at */
    unsigned __int128 l12; /* bits */
    uint8_t l13; /* b */
    double l14; /* f */
    uint32_t l15; /* i */
    gm_tbil905j7kv47 l16; /* tag */
    unsigned __int128 l17; /* bits */
    double l18; /* f */
    gm_tbil905j7kv47 l19; /* i */
    unsigned __int128 l20; /* bits */
    gm_tbil905j7kv47 l21; /* v */
    gm_t5sshbe29di0m l22; /* r */
    gm_t88rcucg1b7uk l23; /* t */
    unsigned __int128 l24; /* bits */
    gm_tbil905j7kv47 l25; /* v */
    gm_t5sshbe29di0m l26; /* r */
    double l27; /* f */
    gm_t5sshbe29di0m l28; /* q */
    gm_t5sshbe29di0m l29; /* r */
    gm_t5sshbe29di0m l30; /* r */
    gm_tbil905j7kv47 l31; /* v */
    unsigned __int128 l32; /* bits */
    double l33; /* f */
    gm_t5sshbe29di0m l34; /* q */
    gm_t6evimt84lndq l35; /* y */
    unsigned __int128 l36; /* a */
    unsigned __int128 l37; /* b */
    int32_t l38; /* c */
    double l39; /* a */
    double l40; /* b */
    unsigned __int128 l41; /* v */
    unsigned __int128 l42; /* lo */
    unsigned __int128 l43; /* hi */
    gm_tbil905j7kv47 l44; /* a */
    unsigned __int128 l45; /* bits */
    gm_tbil905j7kv47 l46; /* v */
    gm_t5sshbe29di0m l47; /* r */
    gm_tbil905j7kv47 l48; /* a */
    double l49; /* f */
    unsigned __int128 l50; /* a */
    unsigned __int128 l51; /* b */
    gm_tbil905j7kv47 l52; /* d */
    gm_t9qkh0rsooc8d l53; /* flavor */
    unsigned __int128 l54; /* base */
    unsigned __int128 l55; /* n */
    gm_tbil905j7kv47 l56; /* exact */
    gm_t88rcucg1b7uk l57; /* t */
    gm_t5sshbe29di0m l58; /* r */
    uint8_t l59; /* fits */
    gm_b16_8 l60; /* text */
    double l61; /* f */
    double l62; /* f */
    double l63; /* f */
    double l64; /* f */
    uint32_t l65; /* i */
    gm_tbil905j7kv47 l66; /* tag */
    uint64_t l67; /* n */
    gm_tab260m0n3sqj l68; /* start */
    void * l69; /* a */
    gm_to6glrduves6o l70; /* sl */
    unsigned __int128 l71; /* bits */
    __int128 l72; /* i */
    uint64_t l73; /* k */
    gm_tkaapcii86udk l74; /* pl */
    gm_tkaapcii86udk l75; /* pl */
    gm_tkaapcii86udk l76; /* pl */
    void * l77; /* a */
    gm_t6evimt84lndq l78; /* v */
    gm_to6glrduves6o l79; /* d */
    gm_to6glrduves6o l80; /* s */
    gm_trqfvmjtt4sij l81; /* elems */
    uint64_t l82; /* <tmp> */
    uint64_t l83; /* <tmp> */
    uint64_t l84; /* k */
    gm_b16_8 l85; /* <tmp> */
    uint64_t l86; /* <tmp> */
    uint64_t l87; /* k */
    gm_t6evimt84lndq l88; /* v */
    void * l89; /* inner */
    gm_t6evimt84lndq l90; /* pv */
    gm_tkaapcii86udk l91; /* pl */
    uint64_t l92; /* elem */
    gm_t88rcucg1b7uk l93; /* t */
    gm_t88rcucg1b7uk l94; /* t */
    uint64_t l95; /* index */
    uint64_t l96; /* base */
    unsigned __int128 l97; /* bits */
    gm_trqfvmjtt4sij l98; /* path */
    double l99; /* f */
    unsigned __int128 l100; /* raw */
    gm_ttovhfee8mf28 l101; /* info */
    uint32_t l102; /* n */
    unsigned __int128 l103; /* v */
    gm_closure l104; /* bit */
    unsigned __int128 l105; /* r */
    uint32_t l106; /* c */
    uint32_t l107; /* c */
    uint32_t l108; /* c */
    uint32_t l109; /* <tmp> */
    uint32_t l110; /* <tmp> */
    uint32_t l111; /* i */
    uint32_t l112; /* <tmp> */
    uint32_t l113; /* <tmp> */
    uint32_t l114; /* i */
    uint32_t l115; /* <tmp> */
    uint32_t l116; /* <tmp> */
    uint32_t l117; /* i */
    unsigned __int128 l118; /* amount_bits */
    gm_tbil905j7kv47 l119; /* amount */
    uint32_t l120; /* k */
    uint32_t l121; /* <tmp> */
    uint32_t l122; /* <tmp> */
    uint32_t l123; /* i */
    unsigned __int128 l124; /* seed */
    uint64_t l125; /* h */
    gm_t15hmfia7l7vj l126; /* other */
    gm_ttk92ufj2f6eh l127;
    gm_t6evimt84lndq l128;
    gm_ttk92ufj2f6eh l129;
    gm_th2lqbo77pvsc l130;
    gm_b16_8 l131;
    gm_t65n7r6ql4pgd l132;
    gm_ttk92ufj2f6eh l133;
    gm_ttk92ufj2f6eh l134;
    gm_ttk92ufj2f6eh l135;
    gm_tlehlk3mrhb8h l136;
    gm_t26jhpkpc0sda l137;
    unsigned __int128 l138;
    gm_t26jhpkpc0sda l139;
    gm_tttf9il9dihkp l140;
    gm_ttk92ufj2f6eh l141;
    gm_tlehlk3mrhb8h l142;
    gm_t26jhpkpc0sda l143;
    gm_tlehlk3mrhb8h l144;
    gm_t26jhpkpc0sda l145;
    gm_tttf9il9dihkp l146;
    gm_ttk92ufj2f6eh l147;
    uint8_t l148;
    gm_ttk92ufj2f6eh l149;
    gm_tlehlk3mrhb8h l150;
    gm_ttk92ufj2f6eh l151;
    uint8_t l152;
    gm_t4i3pu9sf6271 l153;
    uint8_t l154;
    gm_t4i3pu9sf6271 l155;
    gm_tbil905j7kv47 l156;
    gm_ttk92ufj2f6eh l157;
    gm_ttk92ufj2f6eh l158;
    gm_ttk92ufj2f6eh l159;
    gm_ttk92ufj2f6eh l160;
    gm_ttk92ufj2f6eh l161;
    gm_ttk92ufj2f6eh l162;
    gm_ttk92ufj2f6eh l163;
    gm_ttk92ufj2f6eh l164;
    gm_ttk92ufj2f6eh l165;
    gm_ttk92ufj2f6eh l166;
    gm_ttk92ufj2f6eh l167;
    double l168;
    uint8_t l169;
    uint8_t l170;
    gm_ttk92ufj2f6eh l171;
    gm_ttk92ufj2f6eh l172;
    gm_ttk92ufj2f6eh l173;
    gm_ttk92ufj2f6eh l174;
    uint8_t l175;
    gm_ttk92ufj2f6eh l176;
    gm_t8carr7mku484 l177;
    gm_ttk92ufj2f6eh l178;
    gm_ttk92ufj2f6eh l179;
    uint8_t l180;
    gm_ttk92ufj2f6eh l181;
    gm_ttk92ufj2f6eh l182;
    gm_ttk92ufj2f6eh l183;
    gm_tttf9il9dihkp l184;
    __int128 l185;
    uint8_t l186;
    gm_t5kq49rr2n9f8 l187;
    gm_t6evimt84lndq l188;
    gm_ttk92ufj2f6eh l189;
    gm_ttk92ufj2f6eh l190;
    gm_thf8as07kj3uj l191;
    gm_t9j082e6qvnjj l192;
    gm_ttk92ufj2f6eh l193;
    gm_tlehlk3mrhb8h l194;
    gm_tbccvikg6b96e l195;
    gm_ttk92ufj2f6eh l196;
    gm_ttk92ufj2f6eh l197;
    gm_t26jhpkpc0sda l198;
    gm_ttk92ufj2f6eh l199;
    uint64_t l200;
    gm_tf5srh4mp4b3i l201;
    gm_ttk92ufj2f6eh l202;
    gm_t9j082e6qvnjj l203;
    gm_ttk92ufj2f6eh ret;
};
struct gm_fr_cmp_i1knrgu {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    int32_t ret;
};
struct gm_fr_compare_uncu8t8 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    int32_t ret;
};
struct gm_fr_copy_pmkg67r {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbci5ospk5nnn l1; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_bmj0um5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_v2ik7pl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_div_floor_u3mfihk {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* q */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_empty_slice_84b0b46 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8othtri {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dheabhi_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_extend_ll5819n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_format_0sujqbp {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_o6d0gj1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_u0vfg08 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ven7kt5 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_from_i128_1n0s49q {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_from_int_ofjuoqh {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* i */
    gm_t5sshbe29di0m ret;
};
struct gm_fr_from_u128_gl5fk0t {
    gm_frame h;
    gm_tbil905j7kv47 ret;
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
struct gm_fr_from_u64_ud13q5v {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_is_integer_ab2ohk2 {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    uint8_t ret;
};
struct gm_fr_is_negative_k87pp3n {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint8_t ret;
};
struct gm_fr_is_negative_rb46l9j {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_0202sdh_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_j8jr9cr {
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
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_pow_mhlb5fr {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* base */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_push_0pgacsj_2 {
    gm_frame h;
    gm_t6evimt84lndq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_7o6oubd {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_ddqa9t6_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hvk9f35 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_rem_ib4l1vl {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_sign_ifheigi {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    int32_t ret;
};
struct gm_fr_sub_njblicf {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* b */
    gm_b0_1 ret;
};
struct gm_fr_sub_pktm5cr {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_to_u128_6mpj0l5 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_t9p38b040grms ret;
};
struct gm_fr_to_u64_m01t1da {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_to_u64_r5ea3is {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_trap_jftbss6 {
    gm_frame h;
    gm_t39uai1ajk3qv ret;
};
struct gm_fr_unit_value_evae6mr {
    gm_frame h;
    gm_t6evimt84lndq ret;
};
struct gm_fr_unsupported_2seq49l {
    gm_frame h;
    gm_t39uai1ajk3qv ret;
};
struct gm_fr_wrap_bt8r149 {
    gm_frame h;
    unsigned __int128 ret;
};
struct gm_fr_write_decimal_ke367ab {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_b0_1 ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
GM_NOINLINE int gm_c_builtin_psq6ql3_220(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_293(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_580(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_220(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_293(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_580(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out);
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) void gm_f_abs_4us7vu2(void * a0);
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_add_420lj6o(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_add_420lj6o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_args_6f16vj1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_args_6f16vj1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint8_t gm_f_bit_058dl43(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) uint64_t gm_f_bit_len_d9k8v6t(const void * a0);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0);
__attribute__((aligned(4))) void gm_f_builtin_psq6ql3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_b16_8 a2, void * a3);
__attribute__((aligned(4))) void gm_f_builtin_psq6ql3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_b16_8 a2, void * a3);
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1);
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_copy_nk4jid6(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_copy_nk4jid6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
inline __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_mod_floor_eqv1ila(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_mod_floor_eqv1ila_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_rem_sc09dcc(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_rem_sc09dcc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8othtri(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
__attribute__((aligned(4))) void gm_f_eval_2vbtp1v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_eval_2vbtp1v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_fit_8hvi4bv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_fit_8hvi4bv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_float_exact_1g17c6c(void *gm_out, void *env, gm_node *cx, gm_node *inst, double a0);
__attribute__((aligned(4))) void gm_f_float_exact_1g17c6c_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, double a0);
__attribute__((aligned(4))) void gm_f_float_to_int_sf4dap7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, double a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3);
__attribute__((aligned(4))) void gm_f_float_to_int_sf4dap7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, double a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sujqbp(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sujqbp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6hv2i2f(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_6hv2i2f_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_hmhrs8a(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_hmhrs8a_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_ncqd055_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o6d0gj1(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o6d0gj1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u0vfg08(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u0vfg08_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ven7kt5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ven7kt5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0);
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
__attribute__((aligned(4))) void gm_f_from_i128_h0hht4t(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
__attribute__((aligned(4))) void gm_f_from_i128_h0hht4t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void gm_f_hash_value_j2e3sqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_hash_value_j2e3sqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_ttovhfee8mf28 gm_f_int_info_2r9qb5n(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_int_range_hue3vms(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_int_range_hue3vms_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __int128 gm_f_int_value_6hmh8tj(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_ab2ohk2(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_k87pp3n(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_rb46l9j(const void * a0);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_layout_a5ovnrm_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_j8jr9cr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_j8jr9cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_load_nf7o5kl(void *gm_out, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_low128_j3ssqrq(void *gm_out, const void * a0);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_4n5ua3o(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_mask_gbhl4hp(uint32_t a0);
__attribute__((aligned(4))) void * gm_f_new_15vqrvd(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_15vqrvd_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_new_68mi004(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_68mi004_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_70le0lp(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_70le0lp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lcff781(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lcff781_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, const void * a1);
__attribute__((aligned(4))) void gm_f_offset_nkn711s(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_offset_nkn711s_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_place_9889dgp(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_place_9889dgp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_pow_ae3hesl(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_pow_ae3hesl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_7o6oubd_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hvk9f35_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) void gm_f_reinterpret_jmr6jts(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_reinterpret_jmr6jts_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_round_float_saju9fu(void *gm_out, void * a0, double a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
inline __attribute__((aligned(4))) int32_t gm_f_sign_ifheigi(const void * a0);
__attribute__((aligned(4))) void gm_f_store_kejn5q1(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_store_kejn5q1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void gm_f_string_of_plna4gu(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_string_of_plna4gu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_to_u128_6mpj0l5(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0);
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is(const void * a0);
inline __attribute__((aligned(4))) void gm_f_trap_jftbss6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_trap_jftbss6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_unit_value_evae6mr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_unit_value_evae6mr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_unsupported_2seq49l(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_variant_tag_4pbamin(void *gm_out, void * a0, gm_csguankko4lmhd a1, uint32_t a2);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_wrap_bt8r149(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf(const void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern const gm_k12a04tffoc_t gm_k12a04tffoc[1] __attribute__((aligned(8)));
extern const gm_k2ik5bo8hkp_t gm_k2ik5bo8hkp[1] __attribute__((aligned(8)));
extern const gm_k3jlcpeg8b2_t gm_k3jlcpeg8b2[1] __attribute__((aligned(8)));
extern const gm_k94t53tm0ps_t gm_k94t53tm0ps[1] __attribute__((aligned(8)));
extern const gm_kentopp0l8q_t gm_kentopp0l8q[1] __attribute__((aligned(8)));
extern const gm_kgmh5kmlumn_t gm_kgmh5kmlumn[1] __attribute__((aligned(8)));
extern const gm_kgmuvj46cmf_t gm_kgmuvj46cmf[1] __attribute__((aligned(8)));
extern const gm_km5sdhdai3d_t gm_km5sdhdai3d[1] __attribute__((aligned(8)));
extern const gm_kptpc7q7hc4_t gm_kptpc7q7hc4[1] __attribute__((aligned(8)));
extern const gm_ks4ac8kcd11_t gm_ks4ac8kcd11[1] __attribute__((aligned(8)));
extern const uint8_t gm_s13hosdv3k3g6[21];
extern const uint8_t gm_s2kubr08sqj72[15];
extern const uint8_t gm_s9o2c36nosv54[41];
extern const uint8_t gm_sciu02cqahje3[52];
extern const uint8_t gm_sckeklr60tlq3[34];
extern const uint8_t gm_sd3b7a2bnmpef[25];
extern const uint8_t gm_sdpkj0pb6qtc0[33];
extern const uint8_t gm_seg4idqqmijmd[34];
extern const uint8_t gm_sjn4krvshoajd[26];
extern const uint8_t gm_sjrfhni982v07[32];
extern const uint8_t gm_smqhtg33814q9[23];
extern const uint8_t gm_smr3su985na96[16];
extern const uint8_t gm_spi8n2atkg603[17];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcicq0s9qknrke[];
extern const char gm_srcoov8ipalkii5[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srffcdgl461h6[15];
extern const uint8_t gm_su1oqg46rlg2d[10];
extern const uint8_t gm_sv7lsha1e0i8r[13];
extern const uint8_t gm_svpofgjtij7vj[4];
extern const gm_tmpl gm_tpl0j5bgvjcbn0u;
extern const gm_tmpl gm_tpl15v8rvh46nek;
extern const gm_tmpl gm_tpl4isjs1bg9fhg;
extern const gm_tmpl gm_tpl598lk1ciiqvp;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline __attribute__((aligned(4))) void gm_f_abs_4us7vu2(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_abs_4us7vu2 F;
    void * gm_l0; /* z */
    GM_STACK_CHECK_SHALLOW(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    GM_ST(uint8_t, ((uint8_t *)t2), ((uint8_t)0));
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_abs_v7cf214 F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_abs_4us7vu2(t3);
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
inline __attribute__((aligned(4))) void gm_f_abs_v7cf214_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_abs_v7cf214 F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_abs_4us7vu2(t3);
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
inline __attribute__((aligned(4))) void gm_f_add_420lj6o(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_add_420lj6o F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_add_rukn8ev((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_add_420lj6o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_add_420lj6o F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_add_rukn8ev_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_append_sajo2rq F;
    gm_b16_8 gm_l0; /* path */
    uint64_t gm_l1; /* i */
    GM_STACK_CHECK(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t2;
    void * t3 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t4 = gm_l0;
    gm_b0_1 t5 = gm_f_extend_ll5819n((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l2);
    uint64_t t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1) {
    struct gm_fr_append_sajo2rq F;
    gm_b16_8 gm_l0; /* path */
    uint64_t gm_l1; /* i */
    GM_STACK_CHECK(&F, 168u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_trqfvmjtt4sij t2;
    gm_f_list_kl0t9m0_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.l2 = t2;
    void * t3 = (void *)((uint8_t *)&F.l2);
    gm_b16_8 t4 = gm_l0;
    gm_b0_1 t5 = gm_f_extend_ll5819n_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t6 = (void *)((uint8_t *)&F.l2);
    uint64_t t7 = gm_l1;
    gm_b0_1 t8 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t6, t7);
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
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_big_float_jmiufgl F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5sshbe29di0m t2;
    gm_f_from_int_ofjuoqh((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3 = gm_f_to_f64_4avhrht((void *)NULL, cx, NULL, &t2);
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
inline __attribute__((aligned(4))) double gm_f_big_float_jmiufgl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_big_float_jmiufgl F;
    void * gm_l0; /* m */
    GM_STACK_CHECK(&F, 128u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t5sshbe29di0m t2;
    gm_f_from_int_ofjuoqh_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    double t3 = gm_f_to_f64_4avhrht_sso7d0d((void *)NULL, cx, NULL, &t2);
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
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_big_of_1cq0qao F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* bits */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_ttovhfee8mf28 gm_l3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    gm_ttovhfee8mf28 t4 = gm_f_int_info_2r9qb5n(t2, GM_CONV(gm_csguankko4lmhd, t3));
    gm_l3 = t4;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
    if (t5) {
        void * t6 = gm_l0;
        unsigned __int128 t7 = gm_l1;
        gm_t88rcucg1b7uk t8 = gm_l2;
        __int128 t9 = gm_f_int_value_6hmh8tj(t6, t7, GM_CONV(gm_csguankko4lmhd, t8));
        gm_f_from_i128_1n0s49q((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    unsigned __int128 t10 = gm_l1;
    gm_f_from_u128_gl5fk0t((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t10);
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
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_big_of_1cq0qao F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* bits */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK(&F, 117u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_ttovhfee8mf28 gm_l3;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l2;
    gm_ttovhfee8mf28 t4 = gm_f_int_info_2r9qb5n(t2, GM_CONV(gm_csguankko4lmhd, t3));
    gm_l3 = t4;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
    if (t5) {
        void * t6 = gm_l0;
        unsigned __int128 t7 = gm_l1;
        gm_t88rcucg1b7uk t8 = gm_l2;
        __int128 t9 = gm_f_int_value_6hmh8tj(t6, t7, GM_CONV(gm_csguankko4lmhd, t8));
        gm_f_from_i128_1n0s49q_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        goto gm_fdone;
    }
    unsigned __int128 t10 = gm_l1;
    gm_f_from_u128_gl5fk0t_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, t10);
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
inline __attribute__((aligned(4))) uint8_t gm_f_bit_058dl43(void *env, gm_node *cx, gm_node *inst, uint32_t a0) {
    struct gm_fr_bit_058dl43 F;
    uint32_t gm_l0; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 75u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    unsigned __int128 t2 = GM_LD(unsigned __int128, ((uint8_t *)&((struct gm_fr_builtin_psq6ql3 *)((&F.h)->up))->l103));
    uint32_t t3 = gm_l0;
    unsigned __int128 t4 = (unsigned __int128)t3;
    unsigned __int128 n5 = (unsigned __int128)t4;
    if (n5 >= 128) gm_trap_shift((uint64_t)n5, "u128", gm_srcicq0s9qknrke, 262, 43);
    unsigned __int128 t6 = (unsigned __int128)(t2 >> (int)n5);
    unsigned __int128 t7 = (unsigned __int128)(t6 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
    uint8_t t8 = ((t7 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bits128_jigkui4 F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    unsigned __int128 t2 = gm_f_wrap_u128_tai5qlf(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bits_lr3of4i F;
    GM_STACK_CHECK_SHALLOW(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_bit_len_d9k8v6t(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    uint64_t t3 = (uint64_t)t2;
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_cmp_i1knrgu F;
    GM_STACK_CHECK_SHALLOW(&F, 12u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t t2 = gm_f_compare_uncu8t8(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_compare_uncu8t8 F;
    int32_t gm_l2; /* c */
    GM_STACK_CHECK_SHALLOW(&F, 113u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t gm_l3;
    int32_t gm_l4;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (!(t2 == t3));
    if (t4) {
        uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)a0));
        if (t5) {
            gm_l3 = ((int32_t)-1LL);
        } else {
            gm_l3 = ((int32_t)1LL);
        }
        int32_t t6 = gm_l3;
        F.ret = t6;
        goto gm_fret;
    }
    gm_b16_8 t7 = GM_LD(gm_b16_8, (((uint8_t *)a0) + 8));
    gm_b16_8 t8 = GM_LD(gm_b16_8, ((uint8_t *)&t7));
    gm_b16_8 t9 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
    int32_t t11 = gm_f_mag_cmp_4n5ua3o(t8, t10);
    gm_l2 = t11;
    uint8_t t12 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t12) {
        int32_t t13 = gm_l2;
        if (t13 == ((int32_t)-2147483648LL)) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 174, 22);
        int32_t t14 = (int32_t)((uint32_t)0 - (uint32_t)t13);
        gm_l4 = t14;
    } else {
        int32_t t15 = gm_l2;
        gm_l4 = t15;
    }
    int32_t t16 = gm_l4;
    F.ret = t16;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_copy_pmkg67r F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbci5ospk5nnn t2;
        gm_f_new_20tfatq((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_set_ikc6iap((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_tbci5ospk5nnn t5 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l1));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t5);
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
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_copy_pmkg67r F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    {
        gm_tbci5ospk5nnn t2;
        gm_f_new_20tfatq_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_set_ikc6iap_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_tbci5ospk5nnn t5 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)&F.l1));
        GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t5);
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
inline __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_floor_u3mfihk F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t5sshbe29di0m gm_l3;
    {
        gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a0));
        gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a1));
        gm_f_div_mod_floor_eqv1ila((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_div_floor_u3mfihk_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_floor_u3mfihk F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t5sshbe29di0m gm_l3;
    {
        gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a0));
        gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a1));
        gm_f_div_mod_floor_eqv1ila_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l3), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8othtri(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8othtri F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dheabhi_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dheabhi_2 F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ll5819n F;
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 8);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_ll5819n F;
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
        gm_b0_1 t16 = gm_f_regrow_hvk9f35_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 8)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 8);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 8)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sujqbp(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0sujqbp F;
    gm_tou0girmhri5g gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sckeklr60tlq3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_6hv2i2f((void *)NULL, cx, NULL, &(*(gm_tou0girmhri5g *)((uint8_t *)a0)), ((void *)&gm_tpl0j5bgvjcbn0u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0sujqbp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0sujqbp F;
    gm_tou0girmhri5g gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sckeklr60tlq3));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_6hv2i2f_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tou0girmhri5g *)((uint8_t *)a0)), ((void *)&gm_tpl0j5bgvjcbn0u), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o6d0gj1(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0) {
    struct gm_fr_format_o6d0gj1 F;
    gm_t9qn66h8f0ski gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qn66h8f0ski t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdpkj0pb6qtc0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b16_8 t4 = gm_f_format_hmhrs8a((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl598lk1ciiqvp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_o6d0gj1_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t9qn66h8f0ski a0) {
    struct gm_fr_format_o6d0gj1 F;
    gm_t9qn66h8f0ski gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t9qn66h8f0ski t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sdpkj0pb6qtc0));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(32));
    gm_b16_8 t4 = gm_f_format_hmhrs8a_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl598lk1ciiqvp), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u0vfg08(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_u0vfg08 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s13hosdv3k3g6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4isjs1bg9fhg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_u0vfg08_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_u0vfg08 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s13hosdv3k3g6));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(20));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4isjs1bg9fhg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ven7kt5(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_ven7kt5 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sciu02cqahje3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_ncqd055((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl15v8rvh46nek), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ven7kt5_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0) {
    struct gm_fr_format_ven7kt5 F;
    gm_t88rcucg1b7uk gm_l0; /* args */
    GM_STACK_CHECK(&F, 72u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sciu02cqahje3));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(51));
    gm_b16_8 t4 = gm_f_format_ncqd055_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl15v8rvh46nek), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_1n0s49q F;
    __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_i128_h0hht4t((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_1n0s49q F;
    __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_i128_h0hht4t_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
    gm_tbil905j7kv47 t3;
    gm_f_one_08qg1op((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t2);
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_from_int_ofjuoqh F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
    gm_tbil905j7kv47 t3;
    gm_f_one_08qg1op_sso7d0d((void *)&t3, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t2);
    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_gl5fk0t F;
    unsigned __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    unsigned __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u128_pgnduj3((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_gl5fk0t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_gl5fk0t F;
    unsigned __int128 gm_l0; /* v */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    unsigned __int128 t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u128_pgnduj3_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0) {
    struct gm_fr_from_u128_pgnduj3 F;
    unsigned __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tbci5ospk5nnn gm_l2;
    {
        {
            gm_tbci5ospk5nnn t4;
            gm_f_new_20tfatq_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l1 = t4;
        }
        void * t5 = (void *)((uint8_t *)&F.l1);
        unsigned __int128 t6 = gm_l0;
        gm_b0_1 t7 = gm_f_set_magnitude_5v6iov4_sso7d0d((void *)NULL, cx, NULL, t5, t6);
        if (gm_unw.kind) {
            goto gm_ld3_1;
        }
        {
            memmove(((uint8_t *)&gm_l2), ((uint8_t *)&F.l1), 48);
        }
    }
    goto gm_ls8;
gm_ld3_1:;
    if (gm_errdefer_runs(&F.h)) {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t10 = (void *)((uint8_t *)&F.l1);
        gm_f_deinit_bmj0um5(t10);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls8:;
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u64_6b0rbab((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0) {
    struct gm_fr_from_u64_ud13q5v F;
    uint64_t gm_l0; /* v */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint64_t t2 = gm_l0;
    gm_tbci5ospk5nnn t3;
    gm_f_from_u64_6b0rbab_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, t2);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_tbci5ospk5nnn, ((uint8_t *)&(*(gm_tbil905j7kv47 *)gm_out) + 0), t3);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_integer_ab2ohk2(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_integer_ab2ohk2 F;
    GM_STACK_CHECK_SHALLOW(&F, 11u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)(((uint8_t *)a0) + 48)));
    uint8_t t3 = ((t2 == ((uint64_t)1ULL)));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_k87pp3n(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_negative_k87pp3n F;
    GM_STACK_CHECK_SHALLOW(&F, 7u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t t2 = gm_f_sign_ifheigi(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    uint8_t t3 = (t2 < ((int32_t)0LL));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_rb46l9j(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_negative_rb46l9j F;
    GM_STACK_CHECK_SHALLOW(&F, 3u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = gm_f_is_negative_k87pp3n(&(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
    F.ret = t2;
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
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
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
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_0202sdh_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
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
inline __attribute__((aligned(4))) void gm_f_list_j8jr9cr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_j8jr9cr F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8othtri();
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
inline __attribute__((aligned(4))) void gm_f_list_j8jr9cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_j8jr9cr F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8othtri();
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_one_08qg1op F;
    GM_STACK_CHECK(&F, 0u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_f_from_u64_ud13q5v_sso7d0d((void *)&(*(gm_tbil905j7kv47 *)gm_out), (void *)NULL, cx, NULL, ((uint64_t)1ULL));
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
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1) {
    struct gm_fr_pow_mhlb5fr F;
    uint32_t gm_l1; /* exp */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_pow_ae3hesl((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_pow_mhlb5fr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint32_t a1) {
    struct gm_fr_pow_mhlb5fr F;
    uint32_t gm_l1; /* exp */
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l1 = a1;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    uint32_t t4 = gm_l1;
    gm_b0_1 t5 = gm_f_pow_ae3hesl_sso7d0d((void *)NULL, cx, NULL, t3, t4);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0pgacsj_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_0pgacsj_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_dheabhi_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_ddqa9t6_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_ddqa9t6_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_ddqa9t6_2 F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)48ULL), ((uint64_t)16ULL));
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
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_rem_ib4l1vl F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t5sshbe29di0m gm_l3;
    {
        gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a0));
        gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 48), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_rem_ib4l1vl F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t5sshbe29di0m gm_l3;
    {
        gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a0));
        gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l2), (((uint8_t *)&gm_l3) + 48), 48);
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) int32_t gm_f_sign_ifheigi(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sign_ifheigi F;
    GM_STACK_CHECK_SHALLOW(&F, 26u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t gm_l1;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        F.ret = ((int32_t)0LL);
        goto gm_fret;
    }
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t4) {
        gm_l1 = ((int32_t)-1LL);
    } else {
        gm_l1 = ((int32_t)1LL);
    }
    int32_t t5 = gm_l1;
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_sub_njblicf F;
    void * gm_l0; /* z */
    GM_STACK_CHECK(&F, 50u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint8_t t3 = GM_LD(uint8_t, ((uint8_t *)a1));
    uint8_t t4 = (uint8_t)!t3;
    gm_b16_8 t5 = GM_LD(gm_b16_8, (((uint8_t *)a1) + 8));
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&t5));
    gm_b0_1 t7 = gm_f_add_signed_3mg04mr_sso7d0d((void *)NULL, cx, NULL, t2, t4, t6);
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
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_sub_pktm5cr F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_sub_njblicf((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_sub_pktm5cr F;
    GM_STACK_CHECK(&F, 56u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l2);
        gm_b0_1 t4 = gm_f_sub_njblicf_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l2), 48);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_decimal_8bshn5b F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_write_decimal_ke367ab((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t6 = gm_f_into_slice_hq0te56((void *)NULL, cx, NULL, t5);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_to_decimal_8bshn5b F;
    GM_STACK_CHECK(&F, 104u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_uvfu1k1_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        gm_b0_1 t4 = gm_f_write_decimal_ke367ab_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)), t3);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t5 = (void *)((uint8_t *)&F.l1);
    gm_b16_8 t6 = gm_f_into_slice_hq0te56_sso7d0d((void *)NULL, cx, NULL, t5);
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
inline __attribute__((aligned(4))) void gm_f_to_u128_6mpj0l5(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u128_6mpj0l5 F;
    GM_STACK_CHECK_SHALLOW(&F, 49u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = GM_LD(uint8_t, ((uint8_t *)a0));
    if (t2) {
        memset(&(*(gm_t9p38b040grms *)gm_out), 0, sizeof (*(gm_t9p38b040grms *)gm_out));
        goto gm_fdone;
    }
    {
        gm_tbci5ospk5nnn t3 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_low128_j3ssqrq((void *)&(*(gm_t9p38b040grms *)gm_out), &t3);
        goto gm_fdone;
    }
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_m01t1da(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u64_m01t1da F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tf5srh4mp4b3i t2 = gm_f_to_u64_r5ea3is(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_to_u64_r5ea3is(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_u64_r5ea3is F;
    unsigned __int128 gm_l1; /* v */
    GM_STACK_CHECK_SHALLOW(&F, 233u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_t9p38b040grms gm_l2;
    {
        gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
        gm_f_to_u128_6mpj0l5((void *)&gm_l2, &t2);
    }
    uint8_t t3 = (uint8_t)((((uint8_t *)&gm_l2))[16] != 0);
    if (t3) {
        unsigned __int128 t4 = GM_LD(unsigned __int128, ((uint8_t *)&gm_l2));
        gm_l1 = t4;
    } else {
        gm_tf5srh4mp4b3i t5;
        memset(&t5, 0, sizeof t5);
        F.ret = t5;
        goto gm_fret;
    }
    unsigned __int128 t6 = gm_l1;
    gm_tf5srh4mp4b3i t7;
    uint64_t t8 = (uint64_t)t6;
    gm_tf5srh4mp4b3i t9;
    GM_ST(uint8_t, (uint8_t *)&t9 + 9, 0);
    GM_ST(uint16_t, (uint8_t *)&t9 + 10, 0);
    GM_ST(uint32_t, (uint8_t *)&t9 + 12, 0);
    GM_ST(uint64_t, ((uint8_t *)&t9), t8);
    ((uint8_t *)&t9)[8] = 1;
    gm_tf5srh4mp4b3i t10;
    memset(&t10, 0, sizeof t10);
    t7 = ((unsigned __int128)(t6) <= (((unsigned __int128)0ULL << 64) | 18446744073709551615ULL)) ? t9 : t10;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_trap_jftbss6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_trap_jftbss6 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l2;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_trqfvmjtt4sij t4;
    gm_f_list_j8jr9cr((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tolm6p7jp1hb3 t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 28, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 16), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t5 + 32), t4);
    void * t6 = gm_f_new_68mi004((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kentopp0l8q)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t39uai1ajk3qv *)gm_out), 0, sizeof (*(gm_t39uai1ajk3qv *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t39uai1ajk3qv *)gm_out) + 0), ((uint8_t)4ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t39uai1ajk3qv *)gm_out) + 16), t6);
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
inline __attribute__((aligned(4))) void gm_f_trap_jftbss6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2) {
    struct gm_fr_trap_jftbss6 F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* message */
    GM_STACK_CHECK(&F, 184u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t2 = gm_l2;
    gm_tl874t2atnlh3 t3 = gm_l1;
    gm_trqfvmjtt4sij t4;
    gm_f_list_j8jr9cr_sso7d0d((void *)&t4, (void *)NULL, cx, NULL);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tolm6p7jp1hb3 t5;
    GM_ST(uint32_t, (uint8_t *)&t5 + 28, 0);
    GM_ST(gm_b16_8, ((uint8_t *)&t5 + 0), t2);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t5 + 16), t3);
    GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t5 + 32), t4);
    void * t6 = gm_f_new_68mi004_sso7d0d((void *)NULL, cx, NULL, &t5, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kentopp0l8q)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t39uai1ajk3qv *)gm_out), 0, sizeof (*(gm_t39uai1ajk3qv *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t39uai1ajk3qv *)gm_out) + 0), ((uint8_t)4ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t39uai1ajk3qv *)gm_out) + 16), t6);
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
inline __attribute__((aligned(4))) void gm_f_unit_value_evae6mr(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_unit_value_evae6mr F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    void * t4 = gm_f_new_lcff781((void *)NULL, cx, NULL, t3, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_km5sdhdai3d)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t6evimt84lndq *)gm_out), 0, sizeof (*(gm_t6evimt84lndq *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6evimt84lndq *)gm_out) + 0), ((uint8_t)3ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t6evimt84lndq *)gm_out) + 16), t4);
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
inline __attribute__((aligned(4))) void gm_f_unit_value_evae6mr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_unit_value_evae6mr F;
    GM_STACK_CHECK(&F, 40u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dheabhi_2();
    gm_tnpifv20irnph t3;
    GM_ST(gm_b16_8, ((uint8_t *)&t3 + 0), t2);
    void * t4 = gm_f_new_lcff781_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_km5sdhdai3d)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    memset(&(*(gm_t6evimt84lndq *)gm_out), 0, sizeof (*(gm_t6evimt84lndq *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t6evimt84lndq *)gm_out) + 0), ((uint8_t)3ULL));
    GM_ST(void *, ((uint8_t *)&(*(gm_t6evimt84lndq *)gm_out) + 16), t4);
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
inline __attribute__((aligned(4))) void gm_f_unsupported_2seq49l(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1, gm_b16_8 a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_unsupported_2seq49l F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_b16_8 gm_l2; /* what */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_l2 = a2;
    gm_tl874t2atnlh3 t2 = gm_l1;
    gm_b16_8 t3 = gm_l2;
    gm_tbgd14esf0jvi t4;
    GM_ST(uint32_t, (uint8_t *)&t4 + 12, 0);
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t4 + 0), t2);
    GM_ST(gm_b16_8, ((uint8_t *)&t4 + 16), t3);
    memset(&(*(gm_t39uai1ajk3qv *)gm_out), 0, sizeof (*(gm_t39uai1ajk3qv *)gm_out));
    GM_ST(uint8_t, ((uint8_t *)&(*(gm_t39uai1ajk3qv *)gm_out) + 0), ((uint8_t)5ULL));
    GM_ST(gm_tbgd14esf0jvi, ((uint8_t *)&(*(gm_t39uai1ajk3qv *)gm_out) + 16), t4);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) unsigned __int128 gm_f_wrap_bt8r149(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_wrap_bt8r149 F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* bits */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 140u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    gm_ttovhfee8mf28 gm_l3;
    unsigned __int128 t2 = gm_l1;
    void * t3 = gm_l0;
    gm_t88rcucg1b7uk t4 = gm_l2;
    gm_ttovhfee8mf28 t5 = gm_f_int_info_2r9qb5n(t3, GM_CONV(gm_csguankko4lmhd, t4));
    gm_l3 = t5;
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
    unsigned __int128 t7 = gm_f_mask_gbhl4hp(t6);
    unsigned __int128 t8 = (unsigned __int128)(t2 & t7);
    F.ret = t8;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_decimal_ke367ab F;
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    void * t2 = gm_l1;
    gm_b0_1 t3 = gm_f_write_oagjfvs((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t2, ((uint32_t)10ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1) {
    struct gm_fr_write_decimal_ke367ab F;
    void * gm_l1; /* out */
    GM_STACK_CHECK(&F, 16u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    void * t2 = gm_l1;
    gm_b0_1 t3 = gm_f_write_oagjfvs_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbci5ospk5nnn *)((uint8_t *)&F.l0)), t2, ((uint32_t)10ULL));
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
GM_NOINLINE int gm_c_builtin_psq6ql3_220(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    void * t221 = F.l0;
    void * t222 = GM_LD(void *, ((uint8_t *)t221));
    void * t223 = (void *)(((uint8_t *)t222) + 8);
    F.l4 = t223;
    void * t224 = F.l3;
    gm_tl874t2atnlh3 t225 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t224) + 72));
    F.l5 = t225;
    {
        {
            uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t227 = (uint8_t)(t226 == ((uint8_t)67ULL));
            if (!t227) {
                goto gm_lb2;
            }
            {
                void * t228 = F.l0;
                gm_tl874t2atnlh3 t229 = F.l5;
                gm_b16_8 t230;
                GM_ST(void *, (uint8_t *)&t230, (void *)(gm_sd3b7a2bnmpef));
                GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(24));
                gm_t39uai1ajk3qv t231;
                gm_f_trap_jftbss6((void *)&t231, (void *)NULL, cx, NULL, t228, t229, t230);
                if (gm_unw.kind) {
                    return 1;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t231);
                return 2;
            }
        }
gm_lb2:;
        {
            uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t233 = (uint8_t)(t232 == ((uint8_t)65ULL));
            if (!t233) {
                goto gm_lb3;
            }
            {
                {
                    {
                        void * t234 = F.l0;
                        void * t235 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t236)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t236, gm_srcicq0s9qknrke, 13, 38);
                        void * t237 = (void *)(((uint8_t *)t235) + (uintptr_t)((uint64_t)0ULL) * 88);
                        gm_f_eval_2vbtp1v((void *)&F.l127, (void *)NULL, cx, NULL, t234, t237);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t238 = (uint8_t)!((((uint8_t *)&F.l127))[0] != 0);
                    if (t238) {
                    } else {
                        gm_t39uai1ajk3qv t239 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l127) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t239);
                        return 2;
                    }
                    {
                        memmove(((uint8_t *)&F.l128), (((uint8_t *)&F.l127) + 16), 48);
                    }
                    uint8_t t240 = GM_LD(uint8_t, (((uint8_t *)&F.l128) + 0));
                    uint8_t t241 = (uint8_t)(t240 == ((uint8_t)2ULL));
                    if (!t241) {
                        goto gm_lb5;
                    }
                    uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)&F.l128) + 16));
                    F.l6 = t242;
                    {
                        void * t243 = F.l0;
                        void * t244 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t245)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t245, gm_srcicq0s9qknrke, 14, 32);
                        void * t246 = (void *)(((uint8_t *)t244) + (uintptr_t)((uint64_t)1ULL) * 88);
                        gm_f_eval_2vbtp1v((void *)&F.l129, (void *)NULL, cx, NULL, t243, t246);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t247 = (uint8_t)!((((uint8_t *)&F.l129))[0] != 0);
                    if (t247) {
                    } else {
                        gm_t39uai1ajk3qv t248 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l129) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t248);
                        return 2;
                    }
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)&F.l129) + 16), 48);
                    }
                    uint8_t t249 = F.l6;
                    if (t249) {
                        gm_t6evimt84lndq t250;
                        gm_f_unit_value_evae6mr((void *)&t250, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t250);
                        return 2;
                    }
                    {
                        void * t251 = F.l0;
                        gm_t6evimt84lndq t252 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l7));
                        gm_f_string_of_plna4gu((void *)&F.l130, (void *)NULL, cx, NULL, t251, &t252);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t253 = (uint8_t)((((uint8_t *)&F.l130))[16] != 0);
                    if (t253) {
                        gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&F.l130));
                        F.l8 = t254;
                    } else {
                        void * t255 = F.l0;
                        gm_tl874t2atnlh3 t256 = F.l5;
                        gm_b16_8 t257;
                        GM_ST(void *, (uint8_t *)&t257, (void *)(gm_smqhtg33814q9));
                        GM_ST(uintptr_t, (uint8_t *)&t257 + 8, (uintptr_t)(22));
                        gm_t39uai1ajk3qv t258;
                        gm_f_unsupported_2seq49l((void *)&t258, t255, GM_CONV(gm_cseahvg8v7p0vs, t256), t257);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t258);
                        return 2;
                    }
                    {
                        void * t259 = F.l0;
                        gm_tl874t2atnlh3 t260 = F.l5;
                        gm_b16_8 t261 = F.l8;
                        gm_b16_8 t262 = GM_LD(gm_b16_8, ((uint8_t *)&t261));
                        gm_b16_8 t263;
                        GM_ST(void *, (uint8_t *)&t263, (void *)(gm_spi8n2atkg603));
                        GM_ST(uintptr_t, (uint8_t *)&t263 + 8, (uintptr_t)(16));
                        uint8_t t264 = (gm_eq0iqiubfm7e(((uint8_t *)&t262), ((uint8_t *)&t263)));
                        if (t264) {
                            gm_b16_8 t265 = F.l8;
                            gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&t265));
                            F.l131 = t266;
                        } else {
                            gm_b16_8 t267 = F.l8;
                            gm_tnpifv20irnph t268;
                            GM_ST(gm_b16_8, ((uint8_t *)&t268 + 0), t267);
                            gm_b16_8 t269 = gm_f_format_u0vfg08((void *)NULL, cx, NULL, t268);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&t269));
                            F.l131 = t270;
                        }
                        gm_b16_8 t271 = F.l131;
                        gm_t39uai1ajk3qv t272;
                        gm_f_trap_jftbss6((void *)&t272, (void *)NULL, cx, NULL, t259, t260, t271);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t272);
                        return 2;
                    }
                }
gm_lb5:;
                {
                    void * t273 = F.l0;
                    gm_tl874t2atnlh3 t274 = F.l5;
                    gm_b16_8 t275;
                    GM_ST(void *, (uint8_t *)&t275, (void *)(gm_s2kubr08sqj72));
                    GM_ST(uintptr_t, (uint8_t *)&t275 + 8, (uintptr_t)(14));
                    gm_t39uai1ajk3qv t276;
                    gm_f_unsupported_2seq49l((void *)&t276, t273, GM_CONV(gm_cseahvg8v7p0vs, t274), t275);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t276);
                    return 2;
                }
            }
gm_lb4:;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 10, 5);
    }
gm_lb1:;
    void * t277 = F.l0;
    gm_b16_8 t278 = F.l2;
    gm_f_args_6f16vj1((void *)&F.l132, (void *)NULL, cx, NULL, t277, t278);
    if (gm_unw.kind) {
        return 1;
    }
    uint8_t t279 = (uint8_t)!((((uint8_t *)&F.l132))[0] != 0);
    if (t279) {
    } else {
        gm_t39uai1ajk3qv t280 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l132) + 16));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t280);
        return 2;
    }
    gm_b16_8 t281 = GM_LD(gm_b16_8, (((uint8_t *)&F.l132) + 16));
    F.l9 = t281;
    uint64_t t282 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
    uint8_t t283 = (t282 > ((uint64_t)0ULL));
    if (t283) {
        void * t284 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t285 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        memmove(((uint8_t *)&F.l10), (((uint8_t *)t284) + (uintptr_t)((uint64_t)0ULL) * 48), 48);
    } else {
        memset(&F.l10, 0, sizeof F.l10);
        GM_ST(uint8_t, ((uint8_t *)&F.l10 + 0), ((uint8_t)6ULL));
    }
    uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t287 = (t286 > ((uint64_t)0ULL));
    if (t287) {
        void * t288 = GM_LD(void *, ((uint8_t *)&F.l2));
        uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_t88rcucg1b7uk t290 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t288) + (uintptr_t)((uint64_t)0ULL) * 88));
        F.l11 = t290;
    } else {
        void * t291 = F.l3;
        gm_t88rcucg1b7uk t292 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t291));
        F.l11 = t292;
    }
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_293(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        uint8_t t294 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t295 = (uint8_t)(t294 == ((uint8_t)0ULL));
        if (!t295) {
            goto gm_lb8;
        }
        {
            {
                uint8_t t296 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t297 = (uint8_t)(t296 == ((uint8_t)0ULL));
                if (!t297) {
                    goto gm_lb10;
                }
                unsigned __int128 t298 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l12 = t298;
                {
                    void * t299 = F.l4;
                    void * t300 = F.l3;
                    gm_t88rcucg1b7uk t301 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t300));
                    gm_f_kind_jcnt4hm((void *)&F.l136, t299, GM_CONV(gm_csguankko4lmhd, t301));
                }
                {
                    {
                        uint8_t t302 = GM_LD(uint8_t, (((uint8_t *)&F.l136) + 0));
                        uint8_t t303 = (uint8_t)(t302 == ((uint8_t)3ULL));
                        if (!t303) {
                            goto gm_lb12;
                        }
                        {
                            void * t304 = F.l0;
                            void * t305 = F.l0;
                            void * t306 = F.l0;
                            unsigned __int128 t307 = F.l12;
                            gm_t88rcucg1b7uk t308 = F.l11;
                            gm_tbil905j7kv47 t309;
                            gm_f_big_of_1cq0qao((void *)&t309, (void *)NULL, cx, NULL, t306, t307, t308);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            double t310 = gm_f_big_float_jmiufgl((void *)NULL, cx, NULL, t305, &t309);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t311 = F.l3;
                            gm_t88rcucg1b7uk t312 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t311));
                            gm_f_round_float_saju9fu((void *)&F.l137, t304, t310, GM_CONV(gm_csguankko4lmhd, t312));
                        }
                        uint8_t t313 = (uint8_t)!((((uint8_t *)&F.l137))[0] != 0);
                        if (t313) {
                        } else {
                            gm_t39uai1ajk3qv t314 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l137) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t314);
                            return 2;
                        }
                        {
                            double t315 = GM_LD(double, (((uint8_t *)&F.l137) + 16));
                            gm_t6evimt84lndq t316;
                            memset(&t316, 0, sizeof t316);
                            GM_ST(uint8_t, ((uint8_t *)&t316 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t316 + 16), t315);
                            memset(&F.l135, 0, sizeof F.l135);
                            ((uint8_t *)&F.l135)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l135 + 16), t316);
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    {
                        {
                            {
                                uint8_t t317 = GM_LD(uint8_t, (((uint8_t *)&F.l136) + 0));
                                uint8_t t318 = (uint8_t)(t317 == ((uint8_t)0ULL));
                                if (!t318) {
                                    goto gm_lb15;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            {
                                uint8_t t319 = GM_LD(uint8_t, (((uint8_t *)&F.l136) + 0));
                                uint8_t t320 = (uint8_t)(t319 == ((uint8_t)1ULL));
                                if (!t320) {
                                    goto gm_lb16;
                                }
                                goto gm_lb14;
                            }
gm_lb16:;
                            {
                                uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)&F.l136) + 0));
                                uint8_t t322 = (uint8_t)(t321 == ((uint8_t)2ULL));
                                if (!t322) {
                                    goto gm_lb17;
                                }
                                goto gm_lb14;
                            }
gm_lb17:;
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            void * t323 = F.l0;
                            void * t324 = F.l0;
                            unsigned __int128 t325 = F.l12;
                            gm_t88rcucg1b7uk t326 = F.l11;
                            __int128 t327 = gm_f_int_value_6hmh8tj(t324, t325, GM_CONV(gm_csguankko4lmhd, t326));
                            unsigned __int128 t328;
                            memset(&t328, 0, sizeof t328); memcpy(&t328, ((uint8_t *)&t327), sizeof t328 < 16 ? sizeof t328 : 16);
                            void * t329 = F.l3;
                            gm_t88rcucg1b7uk t330 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t329));
                            unsigned __int128 t331 = gm_f_wrap_bt8r149(t323, t328, GM_CONV(gm_csguankko4lmhd, t330));
                            gm_t6evimt84lndq t332;
                            GM_ST(uint8_t, (uint8_t *)&t332 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t332 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t332 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t332 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t332 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t332 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t332 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t332 + 16), t331);
                            memset(&F.l135, 0, sizeof F.l135);
                            ((uint8_t *)&F.l135)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l135 + 16), t332);
                        }
                        goto gm_lb11;
                    }
gm_lb13:;
                    {
                        {
                            void * t333 = F.l0;
                            gm_tl874t2atnlh3 t334 = F.l5;
                            gm_b16_8 t335;
                            GM_ST(void *, (uint8_t *)&t335, (void *)(gm_smr3su985na96));
                            GM_ST(uintptr_t, (uint8_t *)&t335 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t336;
                            gm_f_unsupported_2seq49l((void *)&t336, t333, GM_CONV(gm_cseahvg8v7p0vs, t334), t335);
                            GM_ST(uint8_t, (uint8_t *)&F.l135 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l135 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l135 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l135 + 8, 0);
                            ((uint8_t *)&F.l135)[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l135 + 16), t336);
                        }
                        goto gm_lb11;
                    }
gm_lb18:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 26, 27);
                }
gm_lb11:;
                {
                    memmove(((uint8_t *)&F.l134), ((uint8_t *)&F.l135), 112);
                }
                goto gm_lb9;
            }
gm_lb10:;
            {
                uint8_t t337 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t338 = (uint8_t)(t337 == ((uint8_t)2ULL));
                if (!t338) {
                    goto gm_lb19;
                }
                uint8_t t339 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 16));
                F.l13 = t339;
                uint8_t t340 = F.l13;
                if (t340) {
                    F.l138 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                } else {
                    F.l138 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                }
                {
                    unsigned __int128 t341 = F.l138;
                    gm_t6evimt84lndq t342;
                    GM_ST(uint8_t, (uint8_t *)&t342 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t342 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t342 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t342 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t342 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t342 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t342 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t342 + 16), t341);
                    memset(&F.l134, 0, sizeof F.l134);
                    ((uint8_t *)&F.l134)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l134 + 16), t342);
                }
                goto gm_lb9;
            }
gm_lb19:;
            {
                uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t344 = (uint8_t)(t343 == ((uint8_t)1ULL));
                if (!t344) {
                    goto gm_lb20;
                }
                double t345 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l14 = t345;
                {
                    void * t346 = F.l0;
                    double t347 = F.l14;
                    void * t348 = F.l3;
                    gm_t88rcucg1b7uk t349 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t348));
                    gm_f_round_float_saju9fu((void *)&F.l139, t346, t347, GM_CONV(gm_csguankko4lmhd, t349));
                }
                uint8_t t350 = (uint8_t)!((((uint8_t *)&F.l139))[0] != 0);
                if (t350) {
                } else {
                    gm_t39uai1ajk3qv t351 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l139) + 16));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t351);
                    return 2;
                }
                {
                    double t352 = GM_LD(double, (((uint8_t *)&F.l139) + 16));
                    gm_t6evimt84lndq t353;
                    memset(&t353, 0, sizeof t353);
                    GM_ST(uint8_t, ((uint8_t *)&t353 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t353 + 16), t352);
                    memset(&F.l134, 0, sizeof F.l134);
                    ((uint8_t *)&F.l134)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l134 + 16), t353);
                }
                goto gm_lb9;
            }
gm_lb20:;
            {
                uint8_t t354 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t355 = (uint8_t)(t354 == ((uint8_t)10ULL));
                if (!t355) {
                    goto gm_lb21;
                }
                uint32_t t356 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                F.l15 = t356;
                {
                    void * t357 = F.l0;
                    gm_t88rcucg1b7uk t358 = F.l11;
                    uint32_t t359 = F.l15;
                    gm_f_variant_tag_4pbamin((void *)&F.l140, t357, GM_CONV(gm_csguankko4lmhd, t358), t359);
                }
                uint8_t t360 = (uint8_t)((((uint8_t *)&F.l140))[48] != 0);
                if (t360) {
                    memmove(((uint8_t *)&F.l16), ((uint8_t *)&F.l140), 48);
                } else {
                    void * t361 = F.l0;
                    gm_tl874t2atnlh3 t362 = F.l5;
                    gm_b16_8 t363;
                    GM_ST(void *, (uint8_t *)&t363, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t363 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t364;
                    gm_f_unsupported_2seq49l((void *)&t364, t361, GM_CONV(gm_cseahvg8v7p0vs, t362), t363);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t364);
                    return 2;
                }
                {
                    void * t365 = F.l0;
                    unsigned __int128 t366 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l16)));
                    void * t367 = F.l3;
                    gm_t88rcucg1b7uk t368 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t367));
                    unsigned __int128 t369 = gm_f_wrap_bt8r149(t365, t366, GM_CONV(gm_csguankko4lmhd, t368));
                    gm_t6evimt84lndq t370;
                    GM_ST(uint8_t, (uint8_t *)&t370 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t370 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t370 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t370 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t370 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t370 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t370 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t370 + 16), t369);
                    memset(&F.l134, 0, sizeof F.l134);
                    ((uint8_t *)&F.l134)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l134 + 16), t370);
                }
                goto gm_lb9;
            }
gm_lb21:;
            {
                {
                    void * t371 = F.l0;
                    gm_tl874t2atnlh3 t372 = F.l5;
                    gm_b16_8 t373;
                    GM_ST(void *, (uint8_t *)&t373, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t373 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t374;
                    gm_f_unsupported_2seq49l((void *)&t374, t371, GM_CONV(gm_cseahvg8v7p0vs, t372), t373);
                    GM_ST(uint8_t, (uint8_t *)&F.l134 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l134 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l134 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l134 + 8, 0);
                    ((uint8_t *)&F.l134)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l134 + 16), t374);
                }
                goto gm_lb9;
            }
gm_lb22:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 25, 21);
        }
gm_lb9:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l134), 112);
        return 3;
    }
gm_lb8:;
    {
        {
            {
                uint8_t t375 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t376 = (uint8_t)(t375 == ((uint8_t)1ULL));
                if (!t376) {
                    goto gm_lb25;
                }
                goto gm_lb24;
            }
gm_lb25:;
            {
                uint8_t t377 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t378 = (uint8_t)(t377 == ((uint8_t)3ULL));
                if (!t378) {
                    goto gm_lb26;
                }
                goto gm_lb24;
            }
gm_lb26:;
            {
                uint8_t t379 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t380 = (uint8_t)(t379 == ((uint8_t)4ULL));
                if (!t380) {
                    goto gm_lb27;
                }
                goto gm_lb24;
            }
gm_lb27:;
            {
                uint8_t t381 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t382 = (uint8_t)(t381 == ((uint8_t)5ULL));
                if (!t382) {
                    goto gm_lb28;
                }
                goto gm_lb24;
            }
gm_lb28:;
            goto gm_lb23;
        }
gm_lb24:;
        {
            {
                uint8_t t383 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t384 = (uint8_t)(t383 == ((uint8_t)0ULL));
                if (!t384) {
                    goto gm_lb30;
                }
                unsigned __int128 t385 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l17 = t385;
                {
                    {
                        {
                            void * t386 = F.l4;
                            void * t387 = F.l3;
                            gm_t88rcucg1b7uk t388 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t387));
                            gm_f_kind_jcnt4hm((void *)&F.l142, t386, GM_CONV(gm_csguankko4lmhd, t388));
                        }
                        uint8_t t389 = GM_LD(uint8_t, (((uint8_t *)&F.l142) + 0));
                        uint8_t t390 = (uint8_t)(t389 == ((uint8_t)3ULL));
                        if (!t390) {
                            goto gm_lb32;
                        }
                        {
                            void * t391 = F.l0;
                            void * t392 = F.l0;
                            void * t393 = F.l0;
                            unsigned __int128 t394 = F.l17;
                            gm_t88rcucg1b7uk t395 = F.l11;
                            gm_tbil905j7kv47 t396;
                            gm_f_big_of_1cq0qao((void *)&t396, (void *)NULL, cx, NULL, t393, t394, t395);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            double t397 = gm_f_big_float_jmiufgl((void *)NULL, cx, NULL, t392, &t396);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t398 = F.l3;
                            gm_t88rcucg1b7uk t399 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t398));
                            gm_f_round_float_saju9fu((void *)&F.l143, t391, t397, GM_CONV(gm_csguankko4lmhd, t399));
                        }
                        uint8_t t400 = (uint8_t)!((((uint8_t *)&F.l143))[0] != 0);
                        if (t400) {
                        } else {
                            gm_t39uai1ajk3qv t401 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l143) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t401);
                            return 2;
                        }
                        {
                            double t402 = GM_LD(double, (((uint8_t *)&F.l143) + 16));
                            gm_t6evimt84lndq t403;
                            memset(&t403, 0, sizeof t403);
                            GM_ST(uint8_t, ((uint8_t *)&t403 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t403 + 16), t402);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t403);
                            return 2;
                        }
                    }
gm_lb32:;
                }
gm_lb31:;
                {
                    void * t404 = F.l0;
                    unsigned __int128 t405 = F.l17;
                    void * t406 = F.l3;
                    gm_t88rcucg1b7uk t407 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t406));
                    unsigned __int128 t408 = gm_f_wrap_bt8r149(t404, t405, GM_CONV(gm_csguankko4lmhd, t407));
                    gm_t6evimt84lndq t409;
                    GM_ST(uint8_t, (uint8_t *)&t409 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t409 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t409 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t409 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t409 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t409 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t409 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t409 + 16), t408);
                    memset(&F.l141, 0, sizeof F.l141);
                    ((uint8_t *)&F.l141)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l141 + 16), t409);
                }
                goto gm_lb29;
            }
gm_lb30:;
            {
                uint8_t t410 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t411 = (uint8_t)(t410 == ((uint8_t)1ULL));
                if (!t411) {
                    goto gm_lb33;
                }
                double t412 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l18 = t412;
                {
                    {
                        {
                            void * t413 = F.l4;
                            void * t414 = F.l3;
                            gm_t88rcucg1b7uk t415 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t414));
                            gm_f_kind_jcnt4hm((void *)&F.l144, t413, GM_CONV(gm_csguankko4lmhd, t415));
                        }
                        uint8_t t416 = GM_LD(uint8_t, (((uint8_t *)&F.l144) + 0));
                        uint8_t t417 = (uint8_t)(t416 == ((uint8_t)3ULL));
                        if (!t417) {
                            goto gm_lb35;
                        }
                        {
                            void * t418 = F.l0;
                            double t419 = F.l18;
                            void * t420 = F.l3;
                            gm_t88rcucg1b7uk t421 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t420));
                            gm_f_round_float_saju9fu((void *)&F.l145, t418, t419, GM_CONV(gm_csguankko4lmhd, t421));
                        }
                        uint8_t t422 = (uint8_t)!((((uint8_t *)&F.l145))[0] != 0);
                        if (t422) {
                        } else {
                            gm_t39uai1ajk3qv t423 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l145) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t423);
                            return 2;
                        }
                        {
                            double t424 = GM_LD(double, (((uint8_t *)&F.l145) + 16));
                            gm_t6evimt84lndq t425;
                            memset(&t425, 0, sizeof t425);
                            GM_ST(uint8_t, ((uint8_t *)&t425 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t425 + 16), t424);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t425);
                            return 2;
                        }
                    }
gm_lb35:;
                }
gm_lb34:;
                {
                    void * t426 = F.l0;
                    double t427 = F.l18;
                    void * t428 = F.l3;
                    gm_t88rcucg1b7uk t429 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t428));
                    gm_t15hmfia7l7vj t430 = F.l1;
                    gm_f_float_to_int_sf4dap7((void *)&F.l146, (void *)NULL, cx, NULL, t426, t427, t429, t430);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                uint8_t t431 = (uint8_t)((((uint8_t *)&F.l146))[48] != 0);
                if (t431) {
                    memmove(((uint8_t *)&F.l19), ((uint8_t *)&F.l146), 48);
                } else {
                    void * t432 = F.l0;
                    gm_tl874t2atnlh3 t433 = F.l5;
                    gm_b16_8 t434;
                    GM_ST(void *, (uint8_t *)&t434, (void *)(gm_s9o2c36nosv54));
                    GM_ST(uintptr_t, (uint8_t *)&t434 + 8, (uintptr_t)(40));
                    gm_t39uai1ajk3qv t435;
                    gm_f_trap_jftbss6((void *)&t435, (void *)NULL, cx, NULL, t432, t433, t434);
                    if (gm_unw.kind) {
                        return 1;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t435);
                    return 2;
                }
                {
                    void * t436 = F.l0;
                    unsigned __int128 t437 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l19)));
                    void * t438 = F.l3;
                    gm_t88rcucg1b7uk t439 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t438));
                    unsigned __int128 t440 = gm_f_wrap_bt8r149(t436, t437, GM_CONV(gm_csguankko4lmhd, t439));
                    gm_t6evimt84lndq t441;
                    GM_ST(uint8_t, (uint8_t *)&t441 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t441 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t441 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t441 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t441 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t441 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t441 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t441 + 16), t440);
                    memset(&F.l141, 0, sizeof F.l141);
                    ((uint8_t *)&F.l141)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l141 + 16), t441);
                }
                goto gm_lb29;
            }
gm_lb33:;
            {
                {
                    void * t442 = F.l0;
                    gm_tl874t2atnlh3 t443 = F.l5;
                    gm_b16_8 t444;
                    GM_ST(void *, (uint8_t *)&t444, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t444 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t445;
                    gm_f_unsupported_2seq49l((void *)&t445, t442, GM_CONV(gm_cseahvg8v7p0vs, t443), t444);
                    GM_ST(uint8_t, (uint8_t *)&F.l141 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l141 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l141 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l141 + 8, 0);
                    ((uint8_t *)&F.l141)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l141 + 16), t445);
                }
                goto gm_lb29;
            }
gm_lb36:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 39, 48);
        }
gm_lb29:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l141), 112);
        return 3;
    }
gm_lb23:;
    {
        uint8_t t446 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t447 = (uint8_t)(t446 == ((uint8_t)2ULL));
        if (!t447) {
            goto gm_lb37;
        }
        {
            {
                uint8_t t448 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t449 = (uint8_t)(t448 == ((uint8_t)0ULL));
                if (!t449) {
                    goto gm_lb39;
                }
                unsigned __int128 t450 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l20 = t450;
                {
                    void * t451 = F.l0;
                    unsigned __int128 t452 = F.l20;
                    gm_t88rcucg1b7uk t453 = F.l11;
                    gm_f_big_of_1cq0qao((void *)&F.l21, (void *)NULL, cx, NULL, t451, t452, t453);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    void * t454 = F.l0;
                    void * t455 = F.l3;
                    gm_t88rcucg1b7uk t456 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t455));
                    gm_f_int_range_hue3vms((void *)&F.l22, (void *)NULL, cx, NULL, t454, t456);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    int32_t t457 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)));
                    uint8_t t458 = (t457 < ((int32_t)0LL));
                    if (t458) {
                        F.l148 = ((uint8_t)1);
                    } else {
                        int32_t t459 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l22) + 48)));
                        uint8_t t460 = (t459 > ((int32_t)0LL));
                        F.l148 = t460;
                    }
                }
                uint8_t t461 = F.l148;
                if (t461) {
                    void * t462 = F.l0;
                    gm_tl874t2atnlh3 t463 = F.l5;
                    gm_b16_8 t464;
                    GM_ST(void *, (uint8_t *)&t464, (void *)(gm_sjrfhni982v07));
                    GM_ST(uintptr_t, (uint8_t *)&t464 + 8, (uintptr_t)(31));
                    gm_t39uai1ajk3qv t465;
                    gm_f_trap_jftbss6((void *)&t465, (void *)NULL, cx, NULL, t462, t463, t464);
                    if (gm_unw.kind) {
                        return 1;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t465);
                    return 2;
                }
                {
                    void * t466 = F.l0;
                    unsigned __int128 t467 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)));
                    void * t468 = F.l3;
                    gm_t88rcucg1b7uk t469 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t468));
                    unsigned __int128 t470 = gm_f_wrap_bt8r149(t466, t467, GM_CONV(gm_csguankko4lmhd, t469));
                    gm_t6evimt84lndq t471;
                    GM_ST(uint8_t, (uint8_t *)&t471 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t471 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t471 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t471 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t471 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t471 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t471 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t471 + 16), t470);
                    memset(&F.l147, 0, sizeof F.l147);
                    ((uint8_t *)&F.l147)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l147 + 16), t471);
                }
                goto gm_lb38;
            }
gm_lb39:;
            {
                {
                    void * t472 = F.l0;
                    gm_tl874t2atnlh3 t473 = F.l5;
                    gm_b16_8 t474;
                    GM_ST(void *, (uint8_t *)&t474, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t474 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t475;
                    gm_f_unsupported_2seq49l((void *)&t475, t472, GM_CONV(gm_cseahvg8v7p0vs, t473), t474);
                    GM_ST(uint8_t, (uint8_t *)&F.l147 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l147 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l147 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l147 + 8, 0);
                    ((uint8_t *)&F.l147)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l147 + 16), t475);
                }
                goto gm_lb38;
            }
gm_lb40:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 51, 20);
        }
gm_lb38:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l147), 112);
        return 3;
    }
gm_lb37:;
    {
        uint8_t t476 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t477 = (uint8_t)(t476 == ((uint8_t)6ULL));
        if (!t477) {
            goto gm_lb41;
        }
        {
            {
                {
                    void * t478 = F.l4;
                    void * t479 = F.l3;
                    gm_t88rcucg1b7uk t480 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t479));
                    gm_f_kind_jcnt4hm((void *)&F.l150, t478, GM_CONV(gm_csguankko4lmhd, t480));
                }
                uint8_t t481 = GM_LD(uint8_t, (((uint8_t *)&F.l150) + 0));
                uint8_t t482 = (uint8_t)(t481 == ((uint8_t)13ULL));
                if (!t482) {
                    goto gm_lb43;
                }
                gm_t88rcucg1b7uk t483 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l150) + 8));
                F.l23 = t483;
                {
                    {
                        uint8_t t484 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t485 = (uint8_t)(t484 == ((uint8_t)0ULL));
                        if (!t485) {
                            goto gm_lb45;
                        }
                        unsigned __int128 t486 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                        F.l24 = t486;
                        {
                            void * t487 = F.l0;
                            unsigned __int128 t488 = F.l24;
                            gm_t88rcucg1b7uk t489 = F.l11;
                            gm_f_big_of_1cq0qao((void *)&F.l25, (void *)NULL, cx, NULL, t487, t488, t489);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            void * t490 = F.l0;
                            gm_t88rcucg1b7uk t491 = F.l23;
                            gm_f_int_range_hue3vms((void *)&F.l26, (void *)NULL, cx, NULL, t490, t491);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t492 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l25)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l26)));
                            uint8_t t493 = (t492 < ((int32_t)0LL));
                            if (t493) {
                                F.l152 = ((uint8_t)1);
                            } else {
                                int32_t t494 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l25)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l26) + 48)));
                                uint8_t t495 = (t494 > ((int32_t)0LL));
                                F.l152 = t495;
                            }
                        }
                        uint8_t t496 = F.l152;
                        if (t496) {
                            gm_t6evimt84lndq t497;
                            memset(&t497, 0, sizeof t497);
                            GM_ST(uint8_t, ((uint8_t *)&t497 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t497);
                            return 2;
                        }
                        {
                            void * t498 = F.l0;
                            unsigned __int128 t499 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l25)));
                            gm_t88rcucg1b7uk t500 = F.l23;
                            unsigned __int128 t501 = gm_f_wrap_bt8r149(t498, t499, GM_CONV(gm_csguankko4lmhd, t500));
                            gm_t6evimt84lndq t502;
                            GM_ST(uint8_t, (uint8_t *)&t502 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t502 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t502 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t502 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t502 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t502 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t502 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t502 + 16), t501);
                            void * t503 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t502, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k2ik5bo8hkp)));
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_t6evimt84lndq t504;
                            memset(&t504, 0, sizeof t504);
                            GM_ST(uint8_t, ((uint8_t *)&t504 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t504 + 16), t503);
                            memset(&F.l151, 0, sizeof F.l151);
                            ((uint8_t *)&F.l151)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l151 + 16), t504);
                        }
                        goto gm_lb44;
                    }
gm_lb45:;
                    {
                        uint8_t t505 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t506 = (uint8_t)(t505 == ((uint8_t)1ULL));
                        if (!t506) {
                            goto gm_lb46;
                        }
                        double t507 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                        F.l27 = t507;
                        {
                            double t508 = F.l27;
                            gm_f_float_exact_1g17c6c((void *)&F.l153, (void *)NULL, cx, NULL, t508);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t509 = (uint8_t)((((uint8_t *)&F.l153))[96] != 0);
                        if (t509) {
                            memmove(((uint8_t *)&F.l28), ((uint8_t *)&F.l153), 96);
                        } else {
                            gm_t6evimt84lndq t510;
                            memset(&t510, 0, sizeof t510);
                            GM_ST(uint8_t, ((uint8_t *)&t510 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t510);
                            return 2;
                        }
                        {
                            uint8_t t511 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l28)));
                            uint8_t t512 = (uint8_t)!t511;
                            if (t512) {
                                gm_t6evimt84lndq t513;
                                memset(&t513, 0, sizeof t513);
                                GM_ST(uint8_t, ((uint8_t *)&t513 + 0), ((uint8_t)6ULL));
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t513);
                                return 2;
                            }
                        }
                        {
                            void * t514 = F.l0;
                            gm_t88rcucg1b7uk t515 = F.l23;
                            gm_f_int_range_hue3vms((void *)&F.l29, (void *)NULL, cx, NULL, t514, t515);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t516 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l29)));
                            uint8_t t517 = (t516 < ((int32_t)0LL));
                            if (t517) {
                                F.l154 = ((uint8_t)1);
                            } else {
                                int32_t t518 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l29) + 48)));
                                uint8_t t519 = (t518 > ((int32_t)0LL));
                                F.l154 = t519;
                            }
                        }
                        uint8_t t520 = F.l154;
                        if (t520) {
                            gm_t6evimt84lndq t521;
                            memset(&t521, 0, sizeof t521);
                            GM_ST(uint8_t, ((uint8_t *)&t521 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t521);
                            return 2;
                        }
                        {
                            void * t522 = F.l0;
                            unsigned __int128 t523 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)));
                            gm_t88rcucg1b7uk t524 = F.l23;
                            unsigned __int128 t525 = gm_f_wrap_bt8r149(t522, t523, GM_CONV(gm_csguankko4lmhd, t524));
                            gm_t6evimt84lndq t526;
                            GM_ST(uint8_t, (uint8_t *)&t526 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t526 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t526 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t526 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t526 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t526 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t526 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t526 + 16), t525);
                            void * t527 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t526, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ks4ac8kcd11)));
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_t6evimt84lndq t528;
                            memset(&t528, 0, sizeof t528);
                            GM_ST(uint8_t, ((uint8_t *)&t528 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t528 + 16), t527);
                            memset(&F.l151, 0, sizeof F.l151);
                            ((uint8_t *)&F.l151)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l151 + 16), t528);
                        }
                        goto gm_lb44;
                    }
gm_lb46:;
                    {
                        {
                            void * t529 = F.l0;
                            gm_tl874t2atnlh3 t530 = F.l5;
                            gm_b16_8 t531;
                            GM_ST(void *, (uint8_t *)&t531, (void *)(gm_smr3su985na96));
                            GM_ST(uintptr_t, (uint8_t *)&t531 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t532;
                            gm_f_unsupported_2seq49l((void *)&t532, t529, GM_CONV(gm_cseahvg8v7p0vs, t530), t531);
                            GM_ST(uint8_t, (uint8_t *)&F.l151 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l151 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l151 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l151 + 8, 0);
                            ((uint8_t *)&F.l151)[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l151 + 16), t532);
                        }
                        goto gm_lb44;
                    }
gm_lb47:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 62, 13);
                }
gm_lb44:;
                {
                    memmove(((uint8_t *)&F.l149), ((uint8_t *)&F.l151), 112);
                }
                goto gm_lb42;
            }
gm_lb43:;
            {
                void * t533 = F.l0;
                gm_tl874t2atnlh3 t534 = F.l5;
                gm_b16_8 t535;
                GM_ST(void *, (uint8_t *)&t535, (void *)(gm_smr3su985na96));
                GM_ST(uintptr_t, (uint8_t *)&t535 + 8, (uintptr_t)(15));
                gm_t39uai1ajk3qv t536;
                gm_f_unsupported_2seq49l((void *)&t536, t533, GM_CONV(gm_cseahvg8v7p0vs, t534), t535);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t536);
                return 2;
            }
            F.l149 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb42:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l149), 112);
        return 3;
    }
gm_lb41:;
    {
        uint8_t t537 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t538 = (uint8_t)(t537 == ((uint8_t)7ULL));
        if (!t538) {
            goto gm_lb48;
        }
        {
            void * t539 = F.l0;
            void * t540 = F.l3;
            gm_t88rcucg1b7uk t541 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t540));
            gm_f_int_range_hue3vms((void *)&F.l30, (void *)NULL, cx, NULL, t539, t541);
            if (gm_unw.kind) {
                return 1;
            }
        }
        {
            gm_f_zero_s25l990((void *)&F.l31, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                return 1;
            }
        }
        {
            {
                uint8_t t542 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t543 = (uint8_t)(t542 == ((uint8_t)0ULL));
                if (!t543) {
                    goto gm_lb50;
                }
                unsigned __int128 t544 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l32 = t544;
                void * t545 = F.l0;
                unsigned __int128 t546 = F.l32;
                gm_t88rcucg1b7uk t547 = F.l11;
                gm_f_big_of_1cq0qao((void *)&F.l31, (void *)NULL, cx, NULL, t545, t546, t547);
                if (gm_unw.kind) {
                    return 1;
                }
                goto gm_lb49;
            }
gm_lb50:;
            {
                uint8_t t548 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t549 = (uint8_t)(t548 == ((uint8_t)1ULL));
                if (!t549) {
                    goto gm_lb51;
                }
                double t550 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l33 = t550;
                double t551 = F.l33;
                double t552 = F.l33;
                uint8_t t553 = (!(t551 == t552));
                if (t553) {
                    gm_t6evimt84lndq t554;
                    GM_ST(uint8_t, (uint8_t *)&t554 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t554 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t554 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t554 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t554 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t554 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t554 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t554 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t554);
                    return 2;
                }
                {
                    {
                        {
                            double t555 = F.l33;
                            gm_f_float_exact_1g17c6c((void *)&F.l155, (void *)NULL, cx, NULL, t555);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t556 = (uint8_t)((((uint8_t *)&F.l155))[96] != 0);
                        if (!t556) {
                            goto gm_lb53;
                        }
                        {
                            memmove(((uint8_t *)&F.l34), ((uint8_t *)&F.l155), 96);
                        }
                        {
                            gm_tbil905j7kv47 t557 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l34));
                            gm_tbil905j7kv47 t558 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l34) + 48));
                            gm_f_div_floor_u3mfihk((void *)&F.l31, (void *)NULL, cx, NULL, &t557, &t558);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            {
                                {
                                    uint8_t t559 = gm_f_is_negative_rb46l9j(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l34)));
                                    if (!t559) {
                                        goto gm_lb55;
                                    }
                                }
                                {
                                    uint8_t t560 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l34)));
                                    uint8_t t561 = (uint8_t)!t560;
                                    if (!t561) {
                                        goto gm_lb55;
                                    }
                                }
                                {
                                    gm_tbil905j7kv47 t562 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l31));
                                    gm_tbil905j7kv47 t563;
                                    gm_f_one_08qg1op((void *)&t563, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    gm_f_add_420lj6o((void *)&F.l31, (void *)NULL, cx, NULL, &t562, &t563);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                }
                                goto gm_lb54;
                            }
gm_lb55:;
                        }
gm_lb54:;
                        goto gm_lb52;
                    }
gm_lb53:;
                    double t564 = F.l33;
                    uint8_t t565 = (t564 < ((double)0e0));
                    if (t565) {
                        memmove(((uint8_t *)&F.l156), ((uint8_t *)&F.l30), 48);
                    } else {
                        memmove(((uint8_t *)&F.l156), (((uint8_t *)&F.l30) + 48), 48);
                    }
                    memmove(((uint8_t *)&F.l31), ((uint8_t *)&F.l156), 48);
                }
gm_lb52:;
                goto gm_lb49;
            }
gm_lb51:;
            {
                void * t566 = F.l0;
                gm_tl874t2atnlh3 t567 = F.l5;
                gm_b16_8 t568;
                GM_ST(void *, (uint8_t *)&t568, (void *)(gm_smr3su985na96));
                GM_ST(uintptr_t, (uint8_t *)&t568 + 8, (uintptr_t)(15));
                gm_t39uai1ajk3qv t569;
                gm_f_unsupported_2seq49l((void *)&t569, t566, GM_CONV(gm_cseahvg8v7p0vs, t567), t568);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t569);
                return 2;
            }
gm_lb56:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 82, 13);
        }
gm_lb49:;
        {
            int32_t t570 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l30)));
            uint8_t t571 = (t570 < ((int32_t)0LL));
            if (t571) {
                memmove(((uint8_t *)&F.l31), ((uint8_t *)&F.l30), 48);
            }
        }
        {
            int32_t t572 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l30) + 48)));
            uint8_t t573 = (t572 > ((int32_t)0LL));
            if (t573) {
                memmove(((uint8_t *)&F.l31), (((uint8_t *)&F.l30) + 48), 48);
            }
        }
        {
            void * t574 = F.l0;
            unsigned __int128 t575 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)));
            void * t576 = F.l3;
            gm_t88rcucg1b7uk t577 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t576));
            unsigned __int128 t578 = gm_f_wrap_bt8r149(t574, t575, GM_CONV(gm_csguankko4lmhd, t577));
            gm_t6evimt84lndq t579;
            GM_ST(uint8_t, (uint8_t *)&t579 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t579 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t579 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t579 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t579 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&t579 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&t579 + 0), ((uint8_t)0ULL));
            GM_ST(unsigned __int128, ((uint8_t *)&t579 + 16), t578);
            memset(&F.l133, 0, sizeof F.l133);
            ((uint8_t *)&F.l133)[0] = 0;
            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l133 + 16), t579);
        }
        return 3;
    }
gm_lb48:;
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_580(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        {
            {
                uint8_t t581 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t582 = (uint8_t)(t581 == ((uint8_t)17ULL));
                if (!t582) {
                    goto gm_lb59;
                }
                goto gm_lb58;
            }
gm_lb59:;
            {
                uint8_t t583 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t584 = (uint8_t)(t583 == ((uint8_t)18ULL));
                if (!t584) {
                    goto gm_lb60;
                }
                goto gm_lb58;
            }
gm_lb60:;
            goto gm_lb57;
        }
gm_lb58:;
        {
            void * t585 = GM_LD(void *, ((uint8_t *)&F.l9));
            uint64_t t586 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t586)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t586, gm_srcicq0s9qknrke, 100, 18);
            memmove(((uint8_t *)&F.l35), (((uint8_t *)t585) + (uintptr_t)((uint64_t)1ULL) * 48), 48);
        }
        {
            {
                uint8_t t587 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t588 = (uint8_t)(t587 == ((uint8_t)0ULL));
                if (!t588) {
                    goto gm_lb62;
                }
                unsigned __int128 t589 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l36 = t589;
                {
                    {
                        uint8_t t590 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                        uint8_t t591 = (uint8_t)(t590 == ((uint8_t)0ULL));
                        if (!t591) {
                            goto gm_lb64;
                        }
                        unsigned __int128 t592 = GM_LD(unsigned __int128, (((uint8_t *)&F.l35) + 16));
                        F.l37 = t592;
                        {
                            void * t593 = F.l0;
                            unsigned __int128 t594 = F.l36;
                            gm_t88rcucg1b7uk t595 = F.l11;
                            gm_tbil905j7kv47 t596;
                            gm_f_big_of_1cq0qao((void *)&t596, (void *)NULL, cx, NULL, t593, t594, t595);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t597 = F.l0;
                            unsigned __int128 t598 = F.l37;
                            void * t599 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t600 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t600)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t600, gm_srcicq0s9qknrke, 104, 58);
                            gm_t88rcucg1b7uk t601 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t599) + (uintptr_t)((uint64_t)1ULL) * 88));
                            gm_tbil905j7kv47 t602;
                            gm_f_big_of_1cq0qao((void *)&t602, (void *)NULL, cx, NULL, t597, t598, t601);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            int32_t t603 = gm_f_cmp_i1knrgu(&t596, &t602);
                            F.l38 = t603;
                        }
                        int32_t t604 = F.l38;
                        uint8_t t605 = (t604 <= ((int32_t)0LL));
                        gm_t15hmfia7l7vj t606 = F.l1;
                        uint8_t t607 = GM_LD(uint8_t, (((uint8_t *)&t606) + 0));
                        uint8_t t608 = (uint8_t)((t607 == ((uint8_t)17ULL)));
                        uint8_t t609 = ((t605 == t608));
                        gm_t15hmfia7l7vj t610;
                        GM_ST(uint8_t, (uint8_t *)&t610 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t610 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t610 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t610 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t610 + 0), ((uint8_t)17ULL));
                        if (t609) {
                            gm_t6evimt84lndq t611 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&F.l159, 0, sizeof F.l159);
                            ((uint8_t *)&F.l159)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l159 + 16), t611);
                        } else {
                            gm_t6evimt84lndq t612 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                            memset(&F.l159, 0, sizeof F.l159);
                            ((uint8_t *)&F.l159)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l159 + 16), t612);
                        }
                        {
                            memmove(((uint8_t *)&F.l158), ((uint8_t *)&F.l159), 112);
                        }
                        goto gm_lb63;
                    }
gm_lb64:;
                    {
                        void * t613 = F.l0;
                        gm_tl874t2atnlh3 t614 = F.l5;
                        gm_b16_8 t615;
                        GM_ST(void *, (uint8_t *)&t615, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t615 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t616;
                        gm_f_unsupported_2seq49l((void *)&t616, t613, GM_CONV(gm_cseahvg8v7p0vs, t614), t615);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t616);
                        return 2;
                    }
                    F.l158 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb63:;
                memmove(((uint8_t *)&F.l157), ((uint8_t *)&F.l158), 112);
                goto gm_lb61;
            }
gm_lb62:;
            {
                uint8_t t617 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t618 = (uint8_t)(t617 == ((uint8_t)1ULL));
                if (!t618) {
                    goto gm_lb65;
                }
                double t619 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l39 = t619;
                {
                    {
                        uint8_t t620 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                        uint8_t t621 = (uint8_t)(t620 == ((uint8_t)1ULL));
                        if (!t621) {
                            goto gm_lb67;
                        }
                        double t622 = GM_LD(double, (((uint8_t *)&F.l35) + 16));
                        F.l40 = t622;
                        double t623 = F.l39;
                        double t624 = F.l39;
                        uint8_t t625 = (!(t623 == t624));
                        if (t625) {
                            gm_t6evimt84lndq t626 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t626);
                            return 2;
                        }
                        double t627 = F.l40;
                        double t628 = F.l40;
                        uint8_t t629 = (!(t627 == t628));
                        if (t629) {
                            gm_t6evimt84lndq t630 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t630);
                            return 2;
                        }
                        {
                            {
                                double t631 = F.l39;
                                uint8_t t632 = ((t631 == ((double)0e0)));
                                if (!t632) {
                                    goto gm_lb69;
                                }
                                double t633 = F.l40;
                                uint8_t t634 = ((t633 == ((double)0e0)));
                                if (!t634) {
                                    goto gm_lb69;
                                }
                                gm_t15hmfia7l7vj t635 = F.l1;
                                uint8_t t636 = GM_LD(uint8_t, (((uint8_t *)&t635) + 0));
                                uint8_t t637 = (uint8_t)((t636 == ((uint8_t)17ULL)));
                                gm_t15hmfia7l7vj t638;
                                GM_ST(uint8_t, (uint8_t *)&t638 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t638 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t638 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t638 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t638 + 0), ((uint8_t)17ULL));
                                if (t637) {
                                    double t639 = F.l39;
                                    uint8_t t640 = (uint8_t)(__builtin_signbit(t639) != 0);
                                    if (t640) {
                                        gm_t6evimt84lndq t641 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                        memset(&F.l161, 0, sizeof F.l161);
                                        ((uint8_t *)&F.l161)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l161 + 16), t641);
                                    } else {
                                        gm_t6evimt84lndq t642 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                                        memset(&F.l161, 0, sizeof F.l161);
                                        ((uint8_t *)&F.l161)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l161 + 16), t642);
                                    }
                                    memmove(gm_out, ((uint8_t *)&F.l161), 112);
                                    return 2;
                                }
                                double t643 = F.l39;
                                uint8_t t644 = (uint8_t)(__builtin_signbit(t643) != 0);
                                if (t644) {
                                    gm_t6evimt84lndq t645 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                                    memset(&F.l162, 0, sizeof F.l162);
                                    ((uint8_t *)&F.l162)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l162 + 16), t645);
                                } else {
                                    gm_t6evimt84lndq t646 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    memset(&F.l162, 0, sizeof F.l162);
                                    ((uint8_t *)&F.l162)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l162 + 16), t646);
                                }
                                memmove(gm_out, ((uint8_t *)&F.l162), 112);
                                return 2;
                            }
gm_lb69:;
                        }
gm_lb68:;
                        double t647 = F.l39;
                        double t648 = F.l40;
                        uint8_t t649 = (t647 < t648);
                        gm_t15hmfia7l7vj t650 = F.l1;
                        uint8_t t651 = GM_LD(uint8_t, (((uint8_t *)&t650) + 0));
                        uint8_t t652 = (uint8_t)((t651 == ((uint8_t)17ULL)));
                        uint8_t t653 = ((t649 == t652));
                        gm_t15hmfia7l7vj t654;
                        GM_ST(uint8_t, (uint8_t *)&t654 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t654 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t654 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t654 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t654 + 0), ((uint8_t)17ULL));
                        if (t653) {
                            gm_t6evimt84lndq t655 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&F.l163, 0, sizeof F.l163);
                            ((uint8_t *)&F.l163)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l163 + 16), t655);
                        } else {
                            gm_t6evimt84lndq t656 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                            memset(&F.l163, 0, sizeof F.l163);
                            ((uint8_t *)&F.l163)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l163 + 16), t656);
                        }
                        memmove(((uint8_t *)&F.l160), ((uint8_t *)&F.l163), 112);
                        goto gm_lb66;
                    }
gm_lb67:;
                    {
                        void * t657 = F.l0;
                        gm_tl874t2atnlh3 t658 = F.l5;
                        gm_b16_8 t659;
                        GM_ST(void *, (uint8_t *)&t659, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t659 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t660;
                        gm_f_unsupported_2seq49l((void *)&t660, t657, GM_CONV(gm_cseahvg8v7p0vs, t658), t659);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t660);
                        return 2;
                    }
                    F.l160 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb66:;
                memmove(((uint8_t *)&F.l157), ((uint8_t *)&F.l160), 112);
                goto gm_lb61;
            }
gm_lb65:;
            {
                {
                    void * t661 = F.l0;
                    gm_tl874t2atnlh3 t662 = F.l5;
                    gm_b16_8 t663;
                    GM_ST(void *, (uint8_t *)&t663, (void *)(gm_sv7lsha1e0i8r));
                    GM_ST(uintptr_t, (uint8_t *)&t663 + 8, (uintptr_t)(12));
                    gm_t39uai1ajk3qv t664;
                    gm_f_unsupported_2seq49l((void *)&t664, t661, GM_CONV(gm_cseahvg8v7p0vs, t662), t663);
                    GM_ST(uint8_t, (uint8_t *)&F.l157 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l157 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l157 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l157 + 8, 0);
                    ((uint8_t *)&F.l157)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l157 + 16), t664);
                }
                goto gm_lb61;
            }
gm_lb70:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 101, 13);
        }
gm_lb61:;
        {
            memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l157), 112);
        }
        return 3;
    }
gm_lb57:;
    {
        uint8_t t665 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t666 = (uint8_t)(t665 == ((uint8_t)19ULL));
        if (!t666) {
            goto gm_lb71;
        }
        {
            {
                uint8_t t667 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t668 = (uint8_t)(t667 == ((uint8_t)0ULL));
                if (!t668) {
                    goto gm_lb73;
                }
                unsigned __int128 t669 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l41 = t669;
                {
                    {
                        void * t670 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t671 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t671)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t671, gm_srcicq0s9qknrke, 122, 24);
                        uint8_t t672 = GM_LD(uint8_t, ((((uint8_t *)t670) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t673 = (uint8_t)(t672 == ((uint8_t)0ULL));
                        if (!t673) {
                            goto gm_lb75;
                        }
                        unsigned __int128 t674 = GM_LD(unsigned __int128, ((((uint8_t *)t670) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l42 = t674;
                        {
                            {
                                void * t675 = GM_LD(void *, ((uint8_t *)&F.l9));
                                uint64_t t676 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t676)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t676, gm_srcicq0s9qknrke, 123, 24);
                                uint8_t t677 = GM_LD(uint8_t, ((((uint8_t *)t675) + (uintptr_t)((uint64_t)2ULL) * 48) + 0));
                                uint8_t t678 = (uint8_t)(t677 == ((uint8_t)0ULL));
                                if (!t678) {
                                    goto gm_lb77;
                                }
                                unsigned __int128 t679 = GM_LD(unsigned __int128, ((((uint8_t *)t675) + (uintptr_t)((uint64_t)2ULL) * 48) + 16));
                                F.l43 = t679;
                                {
                                    void * t680 = F.l0;
                                    unsigned __int128 t681 = F.l41;
                                    gm_t88rcucg1b7uk t682 = F.l11;
                                    gm_f_big_of_1cq0qao((void *)&F.l44, (void *)NULL, cx, NULL, t680, t681, t682);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                }
                                {
                                    void * t683 = F.l0;
                                    unsigned __int128 t684 = F.l42;
                                    gm_t88rcucg1b7uk t685 = F.l11;
                                    gm_tbil905j7kv47 t686 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l44));
                                    gm_tbil905j7kv47 t687;
                                    gm_f_big_of_1cq0qao((void *)&t687, (void *)NULL, cx, NULL, t683, t684, t685);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    int32_t t688 = gm_f_cmp_i1knrgu(&t686, &t687);
                                    uint8_t t689 = (t688 < ((int32_t)0LL));
                                    if (t689) {
                                        void * t690 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t691 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t691)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t691, gm_srcicq0s9qknrke, 125, 53);
                                        gm_t6evimt84lndq t692 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t690) + (uintptr_t)((uint64_t)1ULL) * 48));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t692);
                                        return 2;
                                    }
                                }
                                {
                                    void * t693 = F.l0;
                                    unsigned __int128 t694 = F.l43;
                                    gm_t88rcucg1b7uk t695 = F.l11;
                                    gm_tbil905j7kv47 t696 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l44));
                                    gm_tbil905j7kv47 t697;
                                    gm_f_big_of_1cq0qao((void *)&t697, (void *)NULL, cx, NULL, t693, t694, t695);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    int32_t t698 = gm_f_cmp_i1knrgu(&t696, &t697);
                                    uint8_t t699 = (t698 > ((int32_t)0LL));
                                    if (t699) {
                                        void * t700 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t701 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t701)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t701, gm_srcicq0s9qknrke, 126, 53);
                                        gm_t6evimt84lndq t702 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t700) + (uintptr_t)((uint64_t)2ULL) * 48));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t702);
                                        return 2;
                                    }
                                }
                                {
                                    gm_t6evimt84lndq t703 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    memset(&F.l166, 0, sizeof F.l166);
                                    ((uint8_t *)&F.l166)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l166 + 16), t703);
                                }
                                goto gm_lb76;
                            }
gm_lb77:;
                            {
                                void * t704 = F.l0;
                                gm_tl874t2atnlh3 t705 = F.l5;
                                gm_b16_8 t706;
                                GM_ST(void *, (uint8_t *)&t706, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t706 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t707;
                                gm_f_unsupported_2seq49l((void *)&t707, t704, GM_CONV(gm_cseahvg8v7p0vs, t705), t706);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t707);
                                return 2;
                            }
                            F.l166 = GM_ZERO(gm_ttk92ufj2f6eh);
                        }
gm_lb76:;
                        memmove(((uint8_t *)&F.l165), ((uint8_t *)&F.l166), 112);
                        goto gm_lb74;
                    }
gm_lb75:;
                    {
                        void * t708 = F.l0;
                        gm_tl874t2atnlh3 t709 = F.l5;
                        gm_b16_8 t710;
                        GM_ST(void *, (uint8_t *)&t710, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t710 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t711;
                        gm_f_unsupported_2seq49l((void *)&t711, t708, GM_CONV(gm_cseahvg8v7p0vs, t709), t710);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t711);
                        return 2;
                    }
                    F.l165 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb74:;
                memmove(((uint8_t *)&F.l164), ((uint8_t *)&F.l165), 112);
                goto gm_lb72;
            }
gm_lb73:;
            {
                void * t712 = F.l0;
                gm_tl874t2atnlh3 t713 = F.l5;
                gm_b16_8 t714;
                GM_ST(void *, (uint8_t *)&t714, (void *)(gm_seg4idqqmijmd));
                GM_ST(uintptr_t, (uint8_t *)&t714 + 8, (uintptr_t)(33));
                gm_t39uai1ajk3qv t715;
                gm_f_unsupported_2seq49l((void *)&t715, t712, GM_CONV(gm_cseahvg8v7p0vs, t713), t714);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t715);
                return 2;
            }
            F.l164 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb72:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l164), 112);
        return 3;
    }
gm_lb71:;
    {
        uint8_t t716 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t717 = (uint8_t)(t716 == ((uint8_t)20ULL));
        if (!t717) {
            goto gm_lb78;
        }
        {
            {
                uint8_t t718 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t719 = (uint8_t)(t718 == ((uint8_t)0ULL));
                if (!t719) {
                    goto gm_lb80;
                }
                unsigned __int128 t720 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l45 = t720;
                {
                    void * t721 = F.l0;
                    unsigned __int128 t722 = F.l45;
                    gm_t88rcucg1b7uk t723 = F.l11;
                    gm_f_big_of_1cq0qao((void *)&F.l46, (void *)NULL, cx, NULL, t721, t722, t723);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    void * t724 = F.l0;
                    void * t725 = F.l3;
                    gm_t88rcucg1b7uk t726 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t725));
                    gm_f_int_range_hue3vms((void *)&F.l47, (void *)NULL, cx, NULL, t724, t726);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    gm_tbil905j7kv47 t727 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l46));
                    gm_f_abs_v7cf214((void *)&F.l48, (void *)NULL, cx, NULL, &t727);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    int32_t t728 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l48)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l47) + 48)));
                    uint8_t t729 = (t728 > ((int32_t)0LL));
                    if (t729) {
                        void * t730 = F.l0;
                        gm_tl874t2atnlh3 t731 = F.l5;
                        gm_b16_8 t732;
                        GM_ST(void *, (uint8_t *)&t732, (void *)(gm_sjn4krvshoajd));
                        GM_ST(uintptr_t, (uint8_t *)&t732 + 8, (uintptr_t)(25));
                        gm_t39uai1ajk3qv t733;
                        gm_f_trap_jftbss6((void *)&t733, (void *)NULL, cx, NULL, t730, t731, t732);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t733);
                        return 2;
                    }
                }
                {
                    void * t734 = F.l0;
                    unsigned __int128 t735 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l48)));
                    void * t736 = F.l3;
                    gm_t88rcucg1b7uk t737 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t736));
                    unsigned __int128 t738 = gm_f_wrap_bt8r149(t734, t735, GM_CONV(gm_csguankko4lmhd, t737));
                    gm_t6evimt84lndq t739;
                    GM_ST(uint8_t, (uint8_t *)&t739 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t739 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t739 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t739 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t739 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t739 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t739 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t739 + 16), t738);
                    memset(&F.l167, 0, sizeof F.l167);
                    ((uint8_t *)&F.l167)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l167 + 16), t739);
                }
                goto gm_lb79;
            }
gm_lb80:;
            {
                uint8_t t740 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t741 = (uint8_t)(t740 == ((uint8_t)1ULL));
                if (!t741) {
                    goto gm_lb81;
                }
                double t742 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l49 = t742;
                double t743 = F.l49;
                uint8_t t744 = (t743 < ((double)0e0));
                if (t744) {
                    F.l169 = ((uint8_t)1);
                } else {
                    double t745 = F.l49;
                    uint8_t t746 = ((t745 == ((double)0e0)));
                    if (t746) {
                        double t747 = F.l49;
                        uint64_t t748;
                        memset(&t748, 0, sizeof t748); memcpy(&t748, ((uint8_t *)&t747), sizeof t748 < 8 ? sizeof t748 : 8);
                        unsigned __int128 n749 = (unsigned __int128)((uint64_t)63ULL);
                        if (n749 >= 64) gm_trap_shift((uint64_t)n749, "u64", gm_srcicq0s9qknrke, 137, 61);
                        uint64_t t750 = (uint64_t)(t748 >> (int)n749);
                        uint8_t t751 = ((t750 == ((uint64_t)1ULL)));
                        F.l170 = t751;
                    } else {
                        F.l170 = ((uint8_t)0);
                    }
                    uint8_t t752 = F.l170;
                    F.l169 = t752;
                }
                uint8_t t753 = F.l169;
                if (t753) {
                    double t754 = F.l49;
                    double t755 = -t754;
                    F.l168 = t755;
                } else {
                    double t756 = F.l49;
                    F.l168 = t756;
                }
                {
                    double t757 = F.l168;
                    gm_t6evimt84lndq t758;
                    memset(&t758, 0, sizeof t758);
                    GM_ST(uint8_t, ((uint8_t *)&t758 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t758 + 16), t757);
                    memset(&F.l167, 0, sizeof F.l167);
                    ((uint8_t *)&F.l167)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l167 + 16), t758);
                }
                goto gm_lb79;
            }
gm_lb81:;
            {
                {
                    void * t759 = F.l0;
                    gm_tl874t2atnlh3 t760 = F.l5;
                    gm_b16_8 t761;
                    GM_ST(void *, (uint8_t *)&t761, (void *)(gm_sv7lsha1e0i8r));
                    GM_ST(uintptr_t, (uint8_t *)&t761 + 8, (uintptr_t)(12));
                    gm_t39uai1ajk3qv t762;
                    gm_f_unsupported_2seq49l((void *)&t762, t759, GM_CONV(gm_cseahvg8v7p0vs, t760), t761);
                    GM_ST(uint8_t, (uint8_t *)&F.l167 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l167 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l167 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l167 + 8, 0);
                    ((uint8_t *)&F.l167)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l167 + 16), t762);
                }
                goto gm_lb79;
            }
gm_lb82:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 129, 17);
        }
gm_lb79:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l167), 112);
        return 3;
    }
gm_lb78:;
    {
        uint8_t t763 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t764 = (uint8_t)(t763 == ((uint8_t)21ULL));
        if (!t764) {
            goto gm_lb83;
        }
        {
            {
                uint8_t t765 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t766 = (uint8_t)(t765 == ((uint8_t)0ULL));
                if (!t766) {
                    goto gm_lb85;
                }
                unsigned __int128 t767 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l50 = t767;
                {
                    {
                        void * t768 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t769 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t769)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t769, gm_srcicq0s9qknrke, 142, 23);
                        uint8_t t770 = GM_LD(uint8_t, ((((uint8_t *)t768) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t771 = (uint8_t)(t770 == ((uint8_t)0ULL));
                        if (!t771) {
                            goto gm_lb87;
                        }
                        unsigned __int128 t772 = GM_LD(unsigned __int128, ((((uint8_t *)t768) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l51 = t772;
                        {
                            void * t773 = F.l0;
                            unsigned __int128 t774 = F.l50;
                            gm_t88rcucg1b7uk t775 = F.l11;
                            gm_tbil905j7kv47 t776;
                            gm_f_big_of_1cq0qao((void *)&t776, (void *)NULL, cx, NULL, t773, t774, t775);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t777 = F.l0;
                            unsigned __int128 t778 = F.l51;
                            void * t779 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t780 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t780)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t780, gm_srcicq0s9qknrke, 143, 50);
                            gm_t88rcucg1b7uk t781 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t779) + (uintptr_t)((uint64_t)1ULL) * 88));
                            gm_tbil905j7kv47 t782;
                            gm_f_big_of_1cq0qao((void *)&t782, (void *)NULL, cx, NULL, t777, t778, t781);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_tbil905j7kv47 t783;
                            gm_f_sub_pktm5cr((void *)&t783, (void *)NULL, cx, NULL, &t776, &t782);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_f_abs_v7cf214((void *)&F.l52, (void *)NULL, cx, NULL, &t783);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            void * t784 = F.l0;
                            unsigned __int128 t785 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l52)));
                            void * t786 = F.l3;
                            gm_t88rcucg1b7uk t787 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t786));
                            unsigned __int128 t788 = gm_f_wrap_bt8r149(t784, t785, GM_CONV(gm_csguankko4lmhd, t787));
                            gm_t6evimt84lndq t789;
                            GM_ST(uint8_t, (uint8_t *)&t789 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t789 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t789 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t789 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t789 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t789 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t789 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t789 + 16), t788);
                            memset(&F.l172, 0, sizeof F.l172);
                            ((uint8_t *)&F.l172)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l172 + 16), t789);
                        }
                        goto gm_lb86;
                    }
gm_lb87:;
                    {
                        void * t790 = F.l0;
                        gm_tl874t2atnlh3 t791 = F.l5;
                        gm_b16_8 t792;
                        GM_ST(void *, (uint8_t *)&t792, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t792 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t793;
                        gm_f_unsupported_2seq49l((void *)&t793, t790, GM_CONV(gm_cseahvg8v7p0vs, t791), t792);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t793);
                        return 2;
                    }
                    F.l172 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb86:;
                memmove(((uint8_t *)&F.l171), ((uint8_t *)&F.l172), 112);
                goto gm_lb84;
            }
gm_lb85:;
            {
                void * t794 = F.l0;
                gm_tl874t2atnlh3 t795 = F.l5;
                gm_b16_8 t796;
                GM_ST(void *, (uint8_t *)&t796, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t796 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t797;
                gm_f_unsupported_2seq49l((void *)&t797, t794, GM_CONV(gm_cseahvg8v7p0vs, t795), t796);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t797);
                return 2;
            }
            F.l171 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb84:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l171), 112);
        return 3;
    }
gm_lb83:;
    {
        uint8_t t798 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t799 = (uint8_t)(t798 == ((uint8_t)22ULL));
        if (!t799) {
            goto gm_lb88;
        }
        gm_t9qkh0rsooc8d t800 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l1) + 4));
        F.l53 = t800;
        {
            {
                uint8_t t801 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t802 = (uint8_t)(t801 == ((uint8_t)0ULL));
                if (!t802) {
                    goto gm_lb90;
                }
                unsigned __int128 t803 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l54 = t803;
                {
                    {
                        void * t804 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t805 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t805)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t805, gm_srcicq0s9qknrke, 148, 23);
                        uint8_t t806 = GM_LD(uint8_t, ((((uint8_t *)t804) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t807 = (uint8_t)(t806 == ((uint8_t)0ULL));
                        if (!t807) {
                            goto gm_lb92;
                        }
                        unsigned __int128 t808 = GM_LD(unsigned __int128, ((((uint8_t *)t804) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l55 = t808;
                        {
                            void * t809 = F.l0;
                            unsigned __int128 t810 = F.l54;
                            gm_t88rcucg1b7uk t811 = F.l11;
                            gm_tbil905j7kv47 t812;
                            gm_f_big_of_1cq0qao((void *)&t812, (void *)NULL, cx, NULL, t809, t810, t811);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            unsigned __int128 t813 = F.l55;
                            uint32_t t814 = (uint32_t)t813;
                            gm_f_pow_mhlb5fr((void *)&F.l56, (void *)NULL, cx, NULL, &t812, t814);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        gm_t88rcucg1b7uk t815 = F.l11;
                        F.l57 = t815;
                        {
                            void * t816 = F.l0;
                            gm_t88rcucg1b7uk t817 = F.l57;
                            gm_f_int_range_hue3vms((void *)&F.l58, (void *)NULL, cx, NULL, t816, t817);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t818 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l56)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l58)));
                            uint8_t t819 = (t818 >= ((int32_t)0LL));
                            if (t819) {
                                int32_t t820 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l56)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l58) + 48)));
                                uint8_t t821 = (t820 <= ((int32_t)0LL));
                                F.l175 = t821;
                            } else {
                                F.l175 = ((uint8_t)0);
                            }
                        }
                        uint8_t t822 = F.l175;
                        F.l59 = t822;
                        {
                            {
                                uint8_t t823 = GM_LD(uint8_t, (((uint8_t *)&F.l53) + 0));
                                uint8_t t824 = (uint8_t)(t823 == ((uint8_t)3ULL));
                                if (!t824) {
                                    goto gm_lb94;
                                }
                                uint8_t t825 = F.l59;
                                if (t825) {
                                    void * t826 = F.l0;
                                    unsigned __int128 t827 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l56)));
                                    gm_t88rcucg1b7uk t828 = F.l57;
                                    unsigned __int128 t829 = gm_f_wrap_bt8r149(t826, t827, GM_CONV(gm_csguankko4lmhd, t828));
                                    gm_t6evimt84lndq t830;
                                    GM_ST(uint8_t, (uint8_t *)&t830 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t830 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t830 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t830 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t830 + 32, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t830 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t830 + 0), ((uint8_t)0ULL));
                                    GM_ST(unsigned __int128, ((uint8_t *)&t830 + 16), t829);
                                    void * t831 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t830, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k94t53tm0ps)));
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    gm_t6evimt84lndq t832;
                                    memset(&t832, 0, sizeof t832);
                                    GM_ST(uint8_t, ((uint8_t *)&t832 + 0), ((uint8_t)7ULL));
                                    GM_ST(void *, ((uint8_t *)&t832 + 16), t831);
                                    memset(&F.l176, 0, sizeof F.l176);
                                    ((uint8_t *)&F.l176)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l176 + 16), t832);
                                } else {
                                    gm_t6evimt84lndq t833;
                                    memset(&t833, 0, sizeof t833);
                                    GM_ST(uint8_t, ((uint8_t *)&t833 + 0), ((uint8_t)6ULL));
                                    memset(&F.l176, 0, sizeof F.l176);
                                    ((uint8_t *)&F.l176)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l176 + 16), t833);
                                }
                                memmove(gm_out, ((uint8_t *)&F.l176), 112);
                                return 2;
                            }
gm_lb94:;
                            {
                                uint8_t t834 = GM_LD(uint8_t, (((uint8_t *)&F.l53) + 0));
                                uint8_t t835 = (uint8_t)(t834 == ((uint8_t)0ULL));
                                if (!t835) {
                                    goto gm_lb95;
                                }
                                uint8_t t836 = F.l59;
                                uint8_t t837 = (uint8_t)!t836;
                                if (t837) {
                                    {
                                        void * t838 = F.l0;
                                        unsigned __int128 t839 = F.l54;
                                        gm_t88rcucg1b7uk t840 = F.l11;
                                        gm_tbil905j7kv47 t841;
                                        gm_f_big_of_1cq0qao((void *)&t841, (void *)NULL, cx, NULL, t838, t839, t840);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        gm_b16_8 t842 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &t841);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        F.l60 = t842;
                                    }
                                    {
                                        void * t843 = F.l0;
                                        gm_tl874t2atnlh3 t844 = F.l5;
                                        gm_b16_8 t845 = F.l60;
                                        unsigned __int128 t846 = F.l55;
                                        gm_tou0girmhri5g t847;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t847 + 0), t845);
                                        GM_ST(unsigned __int128, ((uint8_t *)&t847 + 16), t846);
                                        gm_b16_8 t848 = gm_f_format_0sujqbp((void *)NULL, cx, NULL, &t847);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        gm_b16_8 t849 = GM_LD(gm_b16_8, ((uint8_t *)&t848));
                                        gm_t39uai1ajk3qv t850;
                                        gm_f_trap_jftbss6((void *)&t850, (void *)NULL, cx, NULL, t843, t844, t849);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t850);
                                        return 2;
                                    }
                                }
                                goto gm_lb93;
                            }
gm_lb95:;
                            {
                                goto gm_lb93;
                            }
gm_lb96:;
                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 153, 13);
                        }
gm_lb93:;
                        {
                            void * t851 = F.l0;
                            gm_t9qkh0rsooc8d t852 = F.l53;
                            gm_t88rcucg1b7uk t853 = F.l57;
                            gm_b16_8 t854;
                            GM_ST(void *, (uint8_t *)&t854, (void *)(gm_svpofgjtij7vj));
                            GM_ST(uintptr_t, (uint8_t *)&t854 + 8, (uintptr_t)(3));
                            gm_tl874t2atnlh3 t855 = F.l5;
                            gm_tbil905j7kv47 t856 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l56));
                            gm_f_fit_8hvi4bv((void *)&F.l177, (void *)NULL, cx, NULL, t851, &t856, t852, t853, t854, t855);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t857 = (uint8_t)!((((uint8_t *)&F.l177))[0] != 0);
                        if (t857) {
                        } else {
                            gm_t39uai1ajk3qv t858 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l177) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t858);
                            return 2;
                        }
                        {
                            unsigned __int128 t859 = GM_LD(unsigned __int128, (((uint8_t *)&F.l177) + 16));
                            gm_t6evimt84lndq t860;
                            GM_ST(uint8_t, (uint8_t *)&t860 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t860 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t860 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t860 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t860 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t860 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t860 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t860 + 16), t859);
                            memset(&F.l174, 0, sizeof F.l174);
                            ((uint8_t *)&F.l174)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l174 + 16), t860);
                        }
                        goto gm_lb91;
                    }
gm_lb92:;
                    {
                        void * t861 = F.l0;
                        gm_tl874t2atnlh3 t862 = F.l5;
                        gm_b16_8 t863;
                        GM_ST(void *, (uint8_t *)&t863, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t863 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t864;
                        gm_f_unsupported_2seq49l((void *)&t864, t861, GM_CONV(gm_cseahvg8v7p0vs, t862), t863);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t864);
                        return 2;
                    }
                    F.l174 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb91:;
                memmove(((uint8_t *)&F.l173), ((uint8_t *)&F.l174), 112);
                goto gm_lb89;
            }
gm_lb90:;
            {
                void * t865 = F.l0;
                gm_tl874t2atnlh3 t866 = F.l5;
                gm_b16_8 t867;
                GM_ST(void *, (uint8_t *)&t867, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t867 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t868;
                gm_f_unsupported_2seq49l((void *)&t868, t865, GM_CONV(gm_cseahvg8v7p0vs, t866), t867);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t868);
                return 2;
            }
            F.l173 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb89:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l173), 112);
        return 3;
    }
gm_lb88:;
    {
        uint8_t t869 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t870 = (uint8_t)(t869 == ((uint8_t)23ULL));
        if (!t870) {
            goto gm_lb97;
        }
        {
            {
                uint8_t t871 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t872 = (uint8_t)(t871 == ((uint8_t)1ULL));
                if (!t872) {
                    goto gm_lb99;
                }
                double t873 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l61 = t873;
                {
                    double t874 = F.l61;
                    double t875 = F.l61;
                    uint8_t t876 = (!(t874 == t875));
                    gm_t6evimt84lndq t877;
                    memset(&t877, 0, sizeof t877);
                    GM_ST(uint8_t, ((uint8_t *)&t877 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t877 + 16), t876);
                    memset(&F.l178, 0, sizeof F.l178);
                    ((uint8_t *)&F.l178)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l178 + 16), t877);
                }
                goto gm_lb98;
            }
gm_lb99:;
            {
                void * t878 = F.l0;
                gm_tl874t2atnlh3 t879 = F.l5;
                gm_b16_8 t880;
                GM_ST(void *, (uint8_t *)&t880, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t880 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t881;
                gm_f_unsupported_2seq49l((void *)&t881, t878, GM_CONV(gm_cseahvg8v7p0vs, t879), t880);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t881);
                return 2;
            }
            F.l178 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb98:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l178), 112);
        return 3;
    }
gm_lb97:;
    {
        uint8_t t882 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t883 = (uint8_t)(t882 == ((uint8_t)24ULL));
        if (!t883) {
            goto gm_lb100;
        }
        {
            {
                uint8_t t884 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t885 = (uint8_t)(t884 == ((uint8_t)1ULL));
                if (!t885) {
                    goto gm_lb102;
                }
                double t886 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l62 = t886;
                double t887 = F.l62;
                double t888 = F.l62;
                uint8_t t889 = ((t887 == t888));
                if (t889) {
                    double t890 = F.l62;
                    double t891 = F.l62;
                    double t892 = (t890 - t891);
                    uint8_t t893 = (!(t892 == ((double)0e0)));
                    F.l180 = t893;
                } else {
                    F.l180 = ((uint8_t)0);
                }
                {
                    uint8_t t894 = F.l180;
                    gm_t6evimt84lndq t895;
                    memset(&t895, 0, sizeof t895);
                    GM_ST(uint8_t, ((uint8_t *)&t895 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t895 + 16), t894);
                    memset(&F.l179, 0, sizeof F.l179);
                    ((uint8_t *)&F.l179)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l179 + 16), t895);
                }
                goto gm_lb101;
            }
gm_lb102:;
            {
                void * t896 = F.l0;
                gm_tl874t2atnlh3 t897 = F.l5;
                gm_b16_8 t898;
                GM_ST(void *, (uint8_t *)&t898, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t898 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t899;
                gm_f_unsupported_2seq49l((void *)&t899, t896, GM_CONV(gm_cseahvg8v7p0vs, t897), t898);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t899);
                return 2;
            }
            F.l179 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb101:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l179), 112);
        return 3;
    }
gm_lb100:;
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_220(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    void * t221 = F.l0;
    void * t222 = GM_LD(void *, ((uint8_t *)t221));
    void * t223 = (void *)(((uint8_t *)t222) + 8);
    F.l4 = t223;
    void * t224 = F.l3;
    gm_tl874t2atnlh3 t225 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t224) + 72));
    F.l5 = t225;
    {
        {
            uint8_t t226 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t227 = (uint8_t)(t226 == ((uint8_t)67ULL));
            if (!t227) {
                goto gm_lb2;
            }
            {
                void * t228 = F.l0;
                gm_tl874t2atnlh3 t229 = F.l5;
                gm_b16_8 t230;
                GM_ST(void *, (uint8_t *)&t230, (void *)(gm_sd3b7a2bnmpef));
                GM_ST(uintptr_t, (uint8_t *)&t230 + 8, (uintptr_t)(24));
                gm_t39uai1ajk3qv t231;
                gm_f_trap_jftbss6_sso7d0d((void *)&t231, (void *)NULL, cx, NULL, t228, t229, t230);
                if (gm_unw.kind) {
                    return 1;
                }
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t231);
                return 2;
            }
        }
gm_lb2:;
        {
            uint8_t t232 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t233 = (uint8_t)(t232 == ((uint8_t)65ULL));
            if (!t233) {
                goto gm_lb3;
            }
            {
                {
                    {
                        void * t234 = F.l0;
                        void * t235 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t236 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t236)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t236, gm_srcicq0s9qknrke, 13, 38);
                        void * t237 = (void *)(((uint8_t *)t235) + (uintptr_t)((uint64_t)0ULL) * 88);
                        gm_f_eval_2vbtp1v_sso7d0d((void *)&F.l127, (void *)NULL, cx, NULL, t234, t237);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t238 = (uint8_t)!((((uint8_t *)&F.l127))[0] != 0);
                    if (t238) {
                    } else {
                        gm_t39uai1ajk3qv t239 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l127) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t239);
                        return 2;
                    }
                    {
                        memmove(((uint8_t *)&F.l128), (((uint8_t *)&F.l127) + 16), 48);
                    }
                    uint8_t t240 = GM_LD(uint8_t, (((uint8_t *)&F.l128) + 0));
                    uint8_t t241 = (uint8_t)(t240 == ((uint8_t)2ULL));
                    if (!t241) {
                        goto gm_lb5;
                    }
                    uint8_t t242 = GM_LD(uint8_t, (((uint8_t *)&F.l128) + 16));
                    F.l6 = t242;
                    {
                        void * t243 = F.l0;
                        void * t244 = GM_LD(void *, ((uint8_t *)&F.l2));
                        uint64_t t245 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t245)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t245, gm_srcicq0s9qknrke, 14, 32);
                        void * t246 = (void *)(((uint8_t *)t244) + (uintptr_t)((uint64_t)1ULL) * 88);
                        gm_f_eval_2vbtp1v_sso7d0d((void *)&F.l129, (void *)NULL, cx, NULL, t243, t246);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t247 = (uint8_t)!((((uint8_t *)&F.l129))[0] != 0);
                    if (t247) {
                    } else {
                        gm_t39uai1ajk3qv t248 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l129) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t248);
                        return 2;
                    }
                    {
                        memmove(((uint8_t *)&F.l7), (((uint8_t *)&F.l129) + 16), 48);
                    }
                    uint8_t t249 = F.l6;
                    if (t249) {
                        gm_t6evimt84lndq t250;
                        gm_f_unit_value_evae6mr_sso7d0d((void *)&t250, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t250);
                        return 2;
                    }
                    {
                        void * t251 = F.l0;
                        gm_t6evimt84lndq t252 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l7));
                        gm_f_string_of_plna4gu_sso7d0d((void *)&F.l130, (void *)NULL, cx, NULL, t251, &t252);
                        if (gm_unw.kind) {
                            return 1;
                        }
                    }
                    uint8_t t253 = (uint8_t)((((uint8_t *)&F.l130))[16] != 0);
                    if (t253) {
                        gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&F.l130));
                        F.l8 = t254;
                    } else {
                        void * t255 = F.l0;
                        gm_tl874t2atnlh3 t256 = F.l5;
                        gm_b16_8 t257;
                        GM_ST(void *, (uint8_t *)&t257, (void *)(gm_smqhtg33814q9));
                        GM_ST(uintptr_t, (uint8_t *)&t257 + 8, (uintptr_t)(22));
                        gm_t39uai1ajk3qv t258;
                        gm_f_unsupported_2seq49l((void *)&t258, t255, GM_CONV(gm_cseahvg8v7p0vs, t256), t257);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t258);
                        return 2;
                    }
                    {
                        void * t259 = F.l0;
                        gm_tl874t2atnlh3 t260 = F.l5;
                        gm_b16_8 t261 = F.l8;
                        gm_b16_8 t262 = GM_LD(gm_b16_8, ((uint8_t *)&t261));
                        gm_b16_8 t263;
                        GM_ST(void *, (uint8_t *)&t263, (void *)(gm_spi8n2atkg603));
                        GM_ST(uintptr_t, (uint8_t *)&t263 + 8, (uintptr_t)(16));
                        uint8_t t264 = (gm_eq0iqiubfm7e(((uint8_t *)&t262), ((uint8_t *)&t263)));
                        if (t264) {
                            gm_b16_8 t265 = F.l8;
                            gm_b16_8 t266 = GM_LD(gm_b16_8, ((uint8_t *)&t265));
                            F.l131 = t266;
                        } else {
                            gm_b16_8 t267 = F.l8;
                            gm_tnpifv20irnph t268;
                            GM_ST(gm_b16_8, ((uint8_t *)&t268 + 0), t267);
                            gm_b16_8 t269 = gm_f_format_u0vfg08_sso7d0d((void *)NULL, cx, NULL, t268);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_b16_8 t270 = GM_LD(gm_b16_8, ((uint8_t *)&t269));
                            F.l131 = t270;
                        }
                        gm_b16_8 t271 = F.l131;
                        gm_t39uai1ajk3qv t272;
                        gm_f_trap_jftbss6_sso7d0d((void *)&t272, (void *)NULL, cx, NULL, t259, t260, t271);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t272);
                        return 2;
                    }
                }
gm_lb5:;
                {
                    void * t273 = F.l0;
                    gm_tl874t2atnlh3 t274 = F.l5;
                    gm_b16_8 t275;
                    GM_ST(void *, (uint8_t *)&t275, (void *)(gm_s2kubr08sqj72));
                    GM_ST(uintptr_t, (uint8_t *)&t275 + 8, (uintptr_t)(14));
                    gm_t39uai1ajk3qv t276;
                    gm_f_unsupported_2seq49l((void *)&t276, t273, GM_CONV(gm_cseahvg8v7p0vs, t274), t275);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t276);
                    return 2;
                }
            }
gm_lb4:;
        }
gm_lb3:;
        {
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 10, 5);
    }
gm_lb1:;
    void * t277 = F.l0;
    gm_b16_8 t278 = F.l2;
    gm_f_args_6f16vj1_sso7d0d((void *)&F.l132, (void *)NULL, cx, NULL, t277, t278);
    if (gm_unw.kind) {
        return 1;
    }
    uint8_t t279 = (uint8_t)!((((uint8_t *)&F.l132))[0] != 0);
    if (t279) {
    } else {
        gm_t39uai1ajk3qv t280 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l132) + 16));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t280);
        return 2;
    }
    gm_b16_8 t281 = GM_LD(gm_b16_8, (((uint8_t *)&F.l132) + 16));
    F.l9 = t281;
    uint64_t t282 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
    uint8_t t283 = (t282 > ((uint64_t)0ULL));
    if (t283) {
        void * t284 = GM_LD(void *, ((uint8_t *)&F.l9));
        uint64_t t285 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
        memmove(((uint8_t *)&F.l10), (((uint8_t *)t284) + (uintptr_t)((uint64_t)0ULL) * 48), 48);
    } else {
        memset(&F.l10, 0, sizeof F.l10);
        GM_ST(uint8_t, ((uint8_t *)&F.l10 + 0), ((uint8_t)6ULL));
    }
    uint64_t t286 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
    uint8_t t287 = (t286 > ((uint64_t)0ULL));
    if (t287) {
        void * t288 = GM_LD(void *, ((uint8_t *)&F.l2));
        uint64_t t289 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
        gm_t88rcucg1b7uk t290 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t288) + (uintptr_t)((uint64_t)0ULL) * 88));
        F.l11 = t290;
    } else {
        void * t291 = F.l3;
        gm_t88rcucg1b7uk t292 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t291));
        F.l11 = t292;
    }
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_293(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        uint8_t t294 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t295 = (uint8_t)(t294 == ((uint8_t)0ULL));
        if (!t295) {
            goto gm_lb8;
        }
        {
            {
                uint8_t t296 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t297 = (uint8_t)(t296 == ((uint8_t)0ULL));
                if (!t297) {
                    goto gm_lb10;
                }
                unsigned __int128 t298 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l12 = t298;
                {
                    void * t299 = F.l4;
                    void * t300 = F.l3;
                    gm_t88rcucg1b7uk t301 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t300));
                    gm_f_kind_jcnt4hm((void *)&F.l136, t299, GM_CONV(gm_csguankko4lmhd, t301));
                }
                {
                    {
                        uint8_t t302 = GM_LD(uint8_t, (((uint8_t *)&F.l136) + 0));
                        uint8_t t303 = (uint8_t)(t302 == ((uint8_t)3ULL));
                        if (!t303) {
                            goto gm_lb12;
                        }
                        {
                            void * t304 = F.l0;
                            void * t305 = F.l0;
                            void * t306 = F.l0;
                            unsigned __int128 t307 = F.l12;
                            gm_t88rcucg1b7uk t308 = F.l11;
                            gm_tbil905j7kv47 t309;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t309, (void *)NULL, cx, NULL, t306, t307, t308);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            double t310 = gm_f_big_float_jmiufgl_sso7d0d((void *)NULL, cx, NULL, t305, &t309);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t311 = F.l3;
                            gm_t88rcucg1b7uk t312 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t311));
                            gm_f_round_float_saju9fu((void *)&F.l137, t304, t310, GM_CONV(gm_csguankko4lmhd, t312));
                        }
                        uint8_t t313 = (uint8_t)!((((uint8_t *)&F.l137))[0] != 0);
                        if (t313) {
                        } else {
                            gm_t39uai1ajk3qv t314 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l137) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t314);
                            return 2;
                        }
                        {
                            double t315 = GM_LD(double, (((uint8_t *)&F.l137) + 16));
                            gm_t6evimt84lndq t316;
                            memset(&t316, 0, sizeof t316);
                            GM_ST(uint8_t, ((uint8_t *)&t316 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t316 + 16), t315);
                            memset(&F.l135, 0, sizeof F.l135);
                            ((uint8_t *)&F.l135)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l135 + 16), t316);
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    {
                        {
                            {
                                uint8_t t317 = GM_LD(uint8_t, (((uint8_t *)&F.l136) + 0));
                                uint8_t t318 = (uint8_t)(t317 == ((uint8_t)0ULL));
                                if (!t318) {
                                    goto gm_lb15;
                                }
                                goto gm_lb14;
                            }
gm_lb15:;
                            {
                                uint8_t t319 = GM_LD(uint8_t, (((uint8_t *)&F.l136) + 0));
                                uint8_t t320 = (uint8_t)(t319 == ((uint8_t)1ULL));
                                if (!t320) {
                                    goto gm_lb16;
                                }
                                goto gm_lb14;
                            }
gm_lb16:;
                            {
                                uint8_t t321 = GM_LD(uint8_t, (((uint8_t *)&F.l136) + 0));
                                uint8_t t322 = (uint8_t)(t321 == ((uint8_t)2ULL));
                                if (!t322) {
                                    goto gm_lb17;
                                }
                                goto gm_lb14;
                            }
gm_lb17:;
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            void * t323 = F.l0;
                            void * t324 = F.l0;
                            unsigned __int128 t325 = F.l12;
                            gm_t88rcucg1b7uk t326 = F.l11;
                            __int128 t327 = gm_f_int_value_6hmh8tj(t324, t325, GM_CONV(gm_csguankko4lmhd, t326));
                            unsigned __int128 t328;
                            memset(&t328, 0, sizeof t328); memcpy(&t328, ((uint8_t *)&t327), sizeof t328 < 16 ? sizeof t328 : 16);
                            void * t329 = F.l3;
                            gm_t88rcucg1b7uk t330 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t329));
                            unsigned __int128 t331 = gm_f_wrap_bt8r149(t323, t328, GM_CONV(gm_csguankko4lmhd, t330));
                            gm_t6evimt84lndq t332;
                            GM_ST(uint8_t, (uint8_t *)&t332 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t332 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t332 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t332 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t332 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t332 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t332 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t332 + 16), t331);
                            memset(&F.l135, 0, sizeof F.l135);
                            ((uint8_t *)&F.l135)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l135 + 16), t332);
                        }
                        goto gm_lb11;
                    }
gm_lb13:;
                    {
                        {
                            void * t333 = F.l0;
                            gm_tl874t2atnlh3 t334 = F.l5;
                            gm_b16_8 t335;
                            GM_ST(void *, (uint8_t *)&t335, (void *)(gm_smr3su985na96));
                            GM_ST(uintptr_t, (uint8_t *)&t335 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t336;
                            gm_f_unsupported_2seq49l((void *)&t336, t333, GM_CONV(gm_cseahvg8v7p0vs, t334), t335);
                            GM_ST(uint8_t, (uint8_t *)&F.l135 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l135 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l135 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l135 + 8, 0);
                            ((uint8_t *)&F.l135)[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l135 + 16), t336);
                        }
                        goto gm_lb11;
                    }
gm_lb18:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 26, 27);
                }
gm_lb11:;
                {
                    memmove(((uint8_t *)&F.l134), ((uint8_t *)&F.l135), 112);
                }
                goto gm_lb9;
            }
gm_lb10:;
            {
                uint8_t t337 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t338 = (uint8_t)(t337 == ((uint8_t)2ULL));
                if (!t338) {
                    goto gm_lb19;
                }
                uint8_t t339 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 16));
                F.l13 = t339;
                uint8_t t340 = F.l13;
                if (t340) {
                    F.l138 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                } else {
                    F.l138 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                }
                {
                    unsigned __int128 t341 = F.l138;
                    gm_t6evimt84lndq t342;
                    GM_ST(uint8_t, (uint8_t *)&t342 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t342 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t342 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t342 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t342 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t342 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t342 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t342 + 16), t341);
                    memset(&F.l134, 0, sizeof F.l134);
                    ((uint8_t *)&F.l134)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l134 + 16), t342);
                }
                goto gm_lb9;
            }
gm_lb19:;
            {
                uint8_t t343 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t344 = (uint8_t)(t343 == ((uint8_t)1ULL));
                if (!t344) {
                    goto gm_lb20;
                }
                double t345 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l14 = t345;
                {
                    void * t346 = F.l0;
                    double t347 = F.l14;
                    void * t348 = F.l3;
                    gm_t88rcucg1b7uk t349 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t348));
                    gm_f_round_float_saju9fu((void *)&F.l139, t346, t347, GM_CONV(gm_csguankko4lmhd, t349));
                }
                uint8_t t350 = (uint8_t)!((((uint8_t *)&F.l139))[0] != 0);
                if (t350) {
                } else {
                    gm_t39uai1ajk3qv t351 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l139) + 16));
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t351);
                    return 2;
                }
                {
                    double t352 = GM_LD(double, (((uint8_t *)&F.l139) + 16));
                    gm_t6evimt84lndq t353;
                    memset(&t353, 0, sizeof t353);
                    GM_ST(uint8_t, ((uint8_t *)&t353 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t353 + 16), t352);
                    memset(&F.l134, 0, sizeof F.l134);
                    ((uint8_t *)&F.l134)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l134 + 16), t353);
                }
                goto gm_lb9;
            }
gm_lb20:;
            {
                uint8_t t354 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t355 = (uint8_t)(t354 == ((uint8_t)10ULL));
                if (!t355) {
                    goto gm_lb21;
                }
                uint32_t t356 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                F.l15 = t356;
                {
                    void * t357 = F.l0;
                    gm_t88rcucg1b7uk t358 = F.l11;
                    uint32_t t359 = F.l15;
                    gm_f_variant_tag_4pbamin((void *)&F.l140, t357, GM_CONV(gm_csguankko4lmhd, t358), t359);
                }
                uint8_t t360 = (uint8_t)((((uint8_t *)&F.l140))[48] != 0);
                if (t360) {
                    memmove(((uint8_t *)&F.l16), ((uint8_t *)&F.l140), 48);
                } else {
                    void * t361 = F.l0;
                    gm_tl874t2atnlh3 t362 = F.l5;
                    gm_b16_8 t363;
                    GM_ST(void *, (uint8_t *)&t363, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t363 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t364;
                    gm_f_unsupported_2seq49l((void *)&t364, t361, GM_CONV(gm_cseahvg8v7p0vs, t362), t363);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t364);
                    return 2;
                }
                {
                    void * t365 = F.l0;
                    unsigned __int128 t366 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l16)));
                    void * t367 = F.l3;
                    gm_t88rcucg1b7uk t368 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t367));
                    unsigned __int128 t369 = gm_f_wrap_bt8r149(t365, t366, GM_CONV(gm_csguankko4lmhd, t368));
                    gm_t6evimt84lndq t370;
                    GM_ST(uint8_t, (uint8_t *)&t370 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t370 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t370 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t370 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t370 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t370 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t370 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t370 + 16), t369);
                    memset(&F.l134, 0, sizeof F.l134);
                    ((uint8_t *)&F.l134)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l134 + 16), t370);
                }
                goto gm_lb9;
            }
gm_lb21:;
            {
                {
                    void * t371 = F.l0;
                    gm_tl874t2atnlh3 t372 = F.l5;
                    gm_b16_8 t373;
                    GM_ST(void *, (uint8_t *)&t373, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t373 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t374;
                    gm_f_unsupported_2seq49l((void *)&t374, t371, GM_CONV(gm_cseahvg8v7p0vs, t372), t373);
                    GM_ST(uint8_t, (uint8_t *)&F.l134 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l134 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l134 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l134 + 8, 0);
                    ((uint8_t *)&F.l134)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l134 + 16), t374);
                }
                goto gm_lb9;
            }
gm_lb22:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 25, 21);
        }
gm_lb9:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l134), 112);
        return 3;
    }
gm_lb8:;
    {
        {
            {
                uint8_t t375 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t376 = (uint8_t)(t375 == ((uint8_t)1ULL));
                if (!t376) {
                    goto gm_lb25;
                }
                goto gm_lb24;
            }
gm_lb25:;
            {
                uint8_t t377 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t378 = (uint8_t)(t377 == ((uint8_t)3ULL));
                if (!t378) {
                    goto gm_lb26;
                }
                goto gm_lb24;
            }
gm_lb26:;
            {
                uint8_t t379 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t380 = (uint8_t)(t379 == ((uint8_t)4ULL));
                if (!t380) {
                    goto gm_lb27;
                }
                goto gm_lb24;
            }
gm_lb27:;
            {
                uint8_t t381 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t382 = (uint8_t)(t381 == ((uint8_t)5ULL));
                if (!t382) {
                    goto gm_lb28;
                }
                goto gm_lb24;
            }
gm_lb28:;
            goto gm_lb23;
        }
gm_lb24:;
        {
            {
                uint8_t t383 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t384 = (uint8_t)(t383 == ((uint8_t)0ULL));
                if (!t384) {
                    goto gm_lb30;
                }
                unsigned __int128 t385 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l17 = t385;
                {
                    {
                        {
                            void * t386 = F.l4;
                            void * t387 = F.l3;
                            gm_t88rcucg1b7uk t388 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t387));
                            gm_f_kind_jcnt4hm((void *)&F.l142, t386, GM_CONV(gm_csguankko4lmhd, t388));
                        }
                        uint8_t t389 = GM_LD(uint8_t, (((uint8_t *)&F.l142) + 0));
                        uint8_t t390 = (uint8_t)(t389 == ((uint8_t)3ULL));
                        if (!t390) {
                            goto gm_lb32;
                        }
                        {
                            void * t391 = F.l0;
                            void * t392 = F.l0;
                            void * t393 = F.l0;
                            unsigned __int128 t394 = F.l17;
                            gm_t88rcucg1b7uk t395 = F.l11;
                            gm_tbil905j7kv47 t396;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t396, (void *)NULL, cx, NULL, t393, t394, t395);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            double t397 = gm_f_big_float_jmiufgl_sso7d0d((void *)NULL, cx, NULL, t392, &t396);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t398 = F.l3;
                            gm_t88rcucg1b7uk t399 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t398));
                            gm_f_round_float_saju9fu((void *)&F.l143, t391, t397, GM_CONV(gm_csguankko4lmhd, t399));
                        }
                        uint8_t t400 = (uint8_t)!((((uint8_t *)&F.l143))[0] != 0);
                        if (t400) {
                        } else {
                            gm_t39uai1ajk3qv t401 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l143) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t401);
                            return 2;
                        }
                        {
                            double t402 = GM_LD(double, (((uint8_t *)&F.l143) + 16));
                            gm_t6evimt84lndq t403;
                            memset(&t403, 0, sizeof t403);
                            GM_ST(uint8_t, ((uint8_t *)&t403 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t403 + 16), t402);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t403);
                            return 2;
                        }
                    }
gm_lb32:;
                }
gm_lb31:;
                {
                    void * t404 = F.l0;
                    unsigned __int128 t405 = F.l17;
                    void * t406 = F.l3;
                    gm_t88rcucg1b7uk t407 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t406));
                    unsigned __int128 t408 = gm_f_wrap_bt8r149(t404, t405, GM_CONV(gm_csguankko4lmhd, t407));
                    gm_t6evimt84lndq t409;
                    GM_ST(uint8_t, (uint8_t *)&t409 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t409 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t409 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t409 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t409 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t409 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t409 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t409 + 16), t408);
                    memset(&F.l141, 0, sizeof F.l141);
                    ((uint8_t *)&F.l141)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l141 + 16), t409);
                }
                goto gm_lb29;
            }
gm_lb30:;
            {
                uint8_t t410 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t411 = (uint8_t)(t410 == ((uint8_t)1ULL));
                if (!t411) {
                    goto gm_lb33;
                }
                double t412 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l18 = t412;
                {
                    {
                        {
                            void * t413 = F.l4;
                            void * t414 = F.l3;
                            gm_t88rcucg1b7uk t415 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t414));
                            gm_f_kind_jcnt4hm((void *)&F.l144, t413, GM_CONV(gm_csguankko4lmhd, t415));
                        }
                        uint8_t t416 = GM_LD(uint8_t, (((uint8_t *)&F.l144) + 0));
                        uint8_t t417 = (uint8_t)(t416 == ((uint8_t)3ULL));
                        if (!t417) {
                            goto gm_lb35;
                        }
                        {
                            void * t418 = F.l0;
                            double t419 = F.l18;
                            void * t420 = F.l3;
                            gm_t88rcucg1b7uk t421 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t420));
                            gm_f_round_float_saju9fu((void *)&F.l145, t418, t419, GM_CONV(gm_csguankko4lmhd, t421));
                        }
                        uint8_t t422 = (uint8_t)!((((uint8_t *)&F.l145))[0] != 0);
                        if (t422) {
                        } else {
                            gm_t39uai1ajk3qv t423 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l145) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t423);
                            return 2;
                        }
                        {
                            double t424 = GM_LD(double, (((uint8_t *)&F.l145) + 16));
                            gm_t6evimt84lndq t425;
                            memset(&t425, 0, sizeof t425);
                            GM_ST(uint8_t, ((uint8_t *)&t425 + 0), ((uint8_t)1ULL));
                            GM_ST(double, ((uint8_t *)&t425 + 16), t424);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t425);
                            return 2;
                        }
                    }
gm_lb35:;
                }
gm_lb34:;
                {
                    void * t426 = F.l0;
                    double t427 = F.l18;
                    void * t428 = F.l3;
                    gm_t88rcucg1b7uk t429 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t428));
                    gm_t15hmfia7l7vj t430 = F.l1;
                    gm_f_float_to_int_sf4dap7_sso7d0d((void *)&F.l146, (void *)NULL, cx, NULL, t426, t427, t429, t430);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                uint8_t t431 = (uint8_t)((((uint8_t *)&F.l146))[48] != 0);
                if (t431) {
                    memmove(((uint8_t *)&F.l19), ((uint8_t *)&F.l146), 48);
                } else {
                    void * t432 = F.l0;
                    gm_tl874t2atnlh3 t433 = F.l5;
                    gm_b16_8 t434;
                    GM_ST(void *, (uint8_t *)&t434, (void *)(gm_s9o2c36nosv54));
                    GM_ST(uintptr_t, (uint8_t *)&t434 + 8, (uintptr_t)(40));
                    gm_t39uai1ajk3qv t435;
                    gm_f_trap_jftbss6_sso7d0d((void *)&t435, (void *)NULL, cx, NULL, t432, t433, t434);
                    if (gm_unw.kind) {
                        return 1;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t435);
                    return 2;
                }
                {
                    void * t436 = F.l0;
                    unsigned __int128 t437 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l19)));
                    void * t438 = F.l3;
                    gm_t88rcucg1b7uk t439 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t438));
                    unsigned __int128 t440 = gm_f_wrap_bt8r149(t436, t437, GM_CONV(gm_csguankko4lmhd, t439));
                    gm_t6evimt84lndq t441;
                    GM_ST(uint8_t, (uint8_t *)&t441 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t441 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t441 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t441 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t441 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t441 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t441 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t441 + 16), t440);
                    memset(&F.l141, 0, sizeof F.l141);
                    ((uint8_t *)&F.l141)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l141 + 16), t441);
                }
                goto gm_lb29;
            }
gm_lb33:;
            {
                {
                    void * t442 = F.l0;
                    gm_tl874t2atnlh3 t443 = F.l5;
                    gm_b16_8 t444;
                    GM_ST(void *, (uint8_t *)&t444, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t444 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t445;
                    gm_f_unsupported_2seq49l((void *)&t445, t442, GM_CONV(gm_cseahvg8v7p0vs, t443), t444);
                    GM_ST(uint8_t, (uint8_t *)&F.l141 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l141 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l141 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l141 + 8, 0);
                    ((uint8_t *)&F.l141)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l141 + 16), t445);
                }
                goto gm_lb29;
            }
gm_lb36:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 39, 48);
        }
gm_lb29:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l141), 112);
        return 3;
    }
gm_lb23:;
    {
        uint8_t t446 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t447 = (uint8_t)(t446 == ((uint8_t)2ULL));
        if (!t447) {
            goto gm_lb37;
        }
        {
            {
                uint8_t t448 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t449 = (uint8_t)(t448 == ((uint8_t)0ULL));
                if (!t449) {
                    goto gm_lb39;
                }
                unsigned __int128 t450 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l20 = t450;
                {
                    void * t451 = F.l0;
                    unsigned __int128 t452 = F.l20;
                    gm_t88rcucg1b7uk t453 = F.l11;
                    gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l21, (void *)NULL, cx, NULL, t451, t452, t453);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    void * t454 = F.l0;
                    void * t455 = F.l3;
                    gm_t88rcucg1b7uk t456 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t455));
                    gm_f_int_range_hue3vms_sso7d0d((void *)&F.l22, (void *)NULL, cx, NULL, t454, t456);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    int32_t t457 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)));
                    uint8_t t458 = (t457 < ((int32_t)0LL));
                    if (t458) {
                        F.l148 = ((uint8_t)1);
                    } else {
                        int32_t t459 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l22) + 48)));
                        uint8_t t460 = (t459 > ((int32_t)0LL));
                        F.l148 = t460;
                    }
                }
                uint8_t t461 = F.l148;
                if (t461) {
                    void * t462 = F.l0;
                    gm_tl874t2atnlh3 t463 = F.l5;
                    gm_b16_8 t464;
                    GM_ST(void *, (uint8_t *)&t464, (void *)(gm_sjrfhni982v07));
                    GM_ST(uintptr_t, (uint8_t *)&t464 + 8, (uintptr_t)(31));
                    gm_t39uai1ajk3qv t465;
                    gm_f_trap_jftbss6_sso7d0d((void *)&t465, (void *)NULL, cx, NULL, t462, t463, t464);
                    if (gm_unw.kind) {
                        return 1;
                    }
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t465);
                    return 2;
                }
                {
                    void * t466 = F.l0;
                    unsigned __int128 t467 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)));
                    void * t468 = F.l3;
                    gm_t88rcucg1b7uk t469 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t468));
                    unsigned __int128 t470 = gm_f_wrap_bt8r149(t466, t467, GM_CONV(gm_csguankko4lmhd, t469));
                    gm_t6evimt84lndq t471;
                    GM_ST(uint8_t, (uint8_t *)&t471 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t471 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t471 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t471 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t471 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t471 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t471 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t471 + 16), t470);
                    memset(&F.l147, 0, sizeof F.l147);
                    ((uint8_t *)&F.l147)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l147 + 16), t471);
                }
                goto gm_lb38;
            }
gm_lb39:;
            {
                {
                    void * t472 = F.l0;
                    gm_tl874t2atnlh3 t473 = F.l5;
                    gm_b16_8 t474;
                    GM_ST(void *, (uint8_t *)&t474, (void *)(gm_smr3su985na96));
                    GM_ST(uintptr_t, (uint8_t *)&t474 + 8, (uintptr_t)(15));
                    gm_t39uai1ajk3qv t475;
                    gm_f_unsupported_2seq49l((void *)&t475, t472, GM_CONV(gm_cseahvg8v7p0vs, t473), t474);
                    GM_ST(uint8_t, (uint8_t *)&F.l147 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l147 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l147 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l147 + 8, 0);
                    ((uint8_t *)&F.l147)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l147 + 16), t475);
                }
                goto gm_lb38;
            }
gm_lb40:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 51, 20);
        }
gm_lb38:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l147), 112);
        return 3;
    }
gm_lb37:;
    {
        uint8_t t476 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t477 = (uint8_t)(t476 == ((uint8_t)6ULL));
        if (!t477) {
            goto gm_lb41;
        }
        {
            {
                {
                    void * t478 = F.l4;
                    void * t479 = F.l3;
                    gm_t88rcucg1b7uk t480 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t479));
                    gm_f_kind_jcnt4hm((void *)&F.l150, t478, GM_CONV(gm_csguankko4lmhd, t480));
                }
                uint8_t t481 = GM_LD(uint8_t, (((uint8_t *)&F.l150) + 0));
                uint8_t t482 = (uint8_t)(t481 == ((uint8_t)13ULL));
                if (!t482) {
                    goto gm_lb43;
                }
                gm_t88rcucg1b7uk t483 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l150) + 8));
                F.l23 = t483;
                {
                    {
                        uint8_t t484 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t485 = (uint8_t)(t484 == ((uint8_t)0ULL));
                        if (!t485) {
                            goto gm_lb45;
                        }
                        unsigned __int128 t486 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                        F.l24 = t486;
                        {
                            void * t487 = F.l0;
                            unsigned __int128 t488 = F.l24;
                            gm_t88rcucg1b7uk t489 = F.l11;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l25, (void *)NULL, cx, NULL, t487, t488, t489);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            void * t490 = F.l0;
                            gm_t88rcucg1b7uk t491 = F.l23;
                            gm_f_int_range_hue3vms_sso7d0d((void *)&F.l26, (void *)NULL, cx, NULL, t490, t491);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t492 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l25)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l26)));
                            uint8_t t493 = (t492 < ((int32_t)0LL));
                            if (t493) {
                                F.l152 = ((uint8_t)1);
                            } else {
                                int32_t t494 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l25)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l26) + 48)));
                                uint8_t t495 = (t494 > ((int32_t)0LL));
                                F.l152 = t495;
                            }
                        }
                        uint8_t t496 = F.l152;
                        if (t496) {
                            gm_t6evimt84lndq t497;
                            memset(&t497, 0, sizeof t497);
                            GM_ST(uint8_t, ((uint8_t *)&t497 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t497);
                            return 2;
                        }
                        {
                            void * t498 = F.l0;
                            unsigned __int128 t499 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l25)));
                            gm_t88rcucg1b7uk t500 = F.l23;
                            unsigned __int128 t501 = gm_f_wrap_bt8r149(t498, t499, GM_CONV(gm_csguankko4lmhd, t500));
                            gm_t6evimt84lndq t502;
                            GM_ST(uint8_t, (uint8_t *)&t502 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t502 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t502 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t502 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t502 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t502 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t502 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t502 + 16), t501);
                            void * t503 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t502, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k2ik5bo8hkp)));
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_t6evimt84lndq t504;
                            memset(&t504, 0, sizeof t504);
                            GM_ST(uint8_t, ((uint8_t *)&t504 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t504 + 16), t503);
                            memset(&F.l151, 0, sizeof F.l151);
                            ((uint8_t *)&F.l151)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l151 + 16), t504);
                        }
                        goto gm_lb44;
                    }
gm_lb45:;
                    {
                        uint8_t t505 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                        uint8_t t506 = (uint8_t)(t505 == ((uint8_t)1ULL));
                        if (!t506) {
                            goto gm_lb46;
                        }
                        double t507 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                        F.l27 = t507;
                        {
                            double t508 = F.l27;
                            gm_f_float_exact_1g17c6c_sso7d0d((void *)&F.l153, (void *)NULL, cx, NULL, t508);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t509 = (uint8_t)((((uint8_t *)&F.l153))[96] != 0);
                        if (t509) {
                            memmove(((uint8_t *)&F.l28), ((uint8_t *)&F.l153), 96);
                        } else {
                            gm_t6evimt84lndq t510;
                            memset(&t510, 0, sizeof t510);
                            GM_ST(uint8_t, ((uint8_t *)&t510 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t510);
                            return 2;
                        }
                        {
                            uint8_t t511 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l28)));
                            uint8_t t512 = (uint8_t)!t511;
                            if (t512) {
                                gm_t6evimt84lndq t513;
                                memset(&t513, 0, sizeof t513);
                                GM_ST(uint8_t, ((uint8_t *)&t513 + 0), ((uint8_t)6ULL));
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t513);
                                return 2;
                            }
                        }
                        {
                            void * t514 = F.l0;
                            gm_t88rcucg1b7uk t515 = F.l23;
                            gm_f_int_range_hue3vms_sso7d0d((void *)&F.l29, (void *)NULL, cx, NULL, t514, t515);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t516 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l29)));
                            uint8_t t517 = (t516 < ((int32_t)0LL));
                            if (t517) {
                                F.l154 = ((uint8_t)1);
                            } else {
                                int32_t t518 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l29) + 48)));
                                uint8_t t519 = (t518 > ((int32_t)0LL));
                                F.l154 = t519;
                            }
                        }
                        uint8_t t520 = F.l154;
                        if (t520) {
                            gm_t6evimt84lndq t521;
                            memset(&t521, 0, sizeof t521);
                            GM_ST(uint8_t, ((uint8_t *)&t521 + 0), ((uint8_t)6ULL));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t521);
                            return 2;
                        }
                        {
                            void * t522 = F.l0;
                            unsigned __int128 t523 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l28)));
                            gm_t88rcucg1b7uk t524 = F.l23;
                            unsigned __int128 t525 = gm_f_wrap_bt8r149(t522, t523, GM_CONV(gm_csguankko4lmhd, t524));
                            gm_t6evimt84lndq t526;
                            GM_ST(uint8_t, (uint8_t *)&t526 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t526 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t526 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t526 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t526 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t526 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t526 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t526 + 16), t525);
                            void * t527 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t526, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ks4ac8kcd11)));
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_t6evimt84lndq t528;
                            memset(&t528, 0, sizeof t528);
                            GM_ST(uint8_t, ((uint8_t *)&t528 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t528 + 16), t527);
                            memset(&F.l151, 0, sizeof F.l151);
                            ((uint8_t *)&F.l151)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l151 + 16), t528);
                        }
                        goto gm_lb44;
                    }
gm_lb46:;
                    {
                        {
                            void * t529 = F.l0;
                            gm_tl874t2atnlh3 t530 = F.l5;
                            gm_b16_8 t531;
                            GM_ST(void *, (uint8_t *)&t531, (void *)(gm_smr3su985na96));
                            GM_ST(uintptr_t, (uint8_t *)&t531 + 8, (uintptr_t)(15));
                            gm_t39uai1ajk3qv t532;
                            gm_f_unsupported_2seq49l((void *)&t532, t529, GM_CONV(gm_cseahvg8v7p0vs, t530), t531);
                            GM_ST(uint8_t, (uint8_t *)&F.l151 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&F.l151 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&F.l151 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&F.l151 + 8, 0);
                            ((uint8_t *)&F.l151)[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l151 + 16), t532);
                        }
                        goto gm_lb44;
                    }
gm_lb47:;
                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 62, 13);
                }
gm_lb44:;
                {
                    memmove(((uint8_t *)&F.l149), ((uint8_t *)&F.l151), 112);
                }
                goto gm_lb42;
            }
gm_lb43:;
            {
                void * t533 = F.l0;
                gm_tl874t2atnlh3 t534 = F.l5;
                gm_b16_8 t535;
                GM_ST(void *, (uint8_t *)&t535, (void *)(gm_smr3su985na96));
                GM_ST(uintptr_t, (uint8_t *)&t535 + 8, (uintptr_t)(15));
                gm_t39uai1ajk3qv t536;
                gm_f_unsupported_2seq49l((void *)&t536, t533, GM_CONV(gm_cseahvg8v7p0vs, t534), t535);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t536);
                return 2;
            }
            F.l149 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb42:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l149), 112);
        return 3;
    }
gm_lb41:;
    {
        uint8_t t537 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t538 = (uint8_t)(t537 == ((uint8_t)7ULL));
        if (!t538) {
            goto gm_lb48;
        }
        {
            void * t539 = F.l0;
            void * t540 = F.l3;
            gm_t88rcucg1b7uk t541 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t540));
            gm_f_int_range_hue3vms_sso7d0d((void *)&F.l30, (void *)NULL, cx, NULL, t539, t541);
            if (gm_unw.kind) {
                return 1;
            }
        }
        {
            gm_f_zero_s25l990_sso7d0d((void *)&F.l31, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                return 1;
            }
        }
        {
            {
                uint8_t t542 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t543 = (uint8_t)(t542 == ((uint8_t)0ULL));
                if (!t543) {
                    goto gm_lb50;
                }
                unsigned __int128 t544 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l32 = t544;
                void * t545 = F.l0;
                unsigned __int128 t546 = F.l32;
                gm_t88rcucg1b7uk t547 = F.l11;
                gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l31, (void *)NULL, cx, NULL, t545, t546, t547);
                if (gm_unw.kind) {
                    return 1;
                }
                goto gm_lb49;
            }
gm_lb50:;
            {
                uint8_t t548 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t549 = (uint8_t)(t548 == ((uint8_t)1ULL));
                if (!t549) {
                    goto gm_lb51;
                }
                double t550 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l33 = t550;
                double t551 = F.l33;
                double t552 = F.l33;
                uint8_t t553 = (!(t551 == t552));
                if (t553) {
                    gm_t6evimt84lndq t554;
                    GM_ST(uint8_t, (uint8_t *)&t554 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t554 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t554 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t554 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t554 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t554 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t554 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t554 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t554);
                    return 2;
                }
                {
                    {
                        {
                            double t555 = F.l33;
                            gm_f_float_exact_1g17c6c_sso7d0d((void *)&F.l155, (void *)NULL, cx, NULL, t555);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t556 = (uint8_t)((((uint8_t *)&F.l155))[96] != 0);
                        if (!t556) {
                            goto gm_lb53;
                        }
                        {
                            memmove(((uint8_t *)&F.l34), ((uint8_t *)&F.l155), 96);
                        }
                        {
                            gm_tbil905j7kv47 t557 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l34));
                            gm_tbil905j7kv47 t558 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l34) + 48));
                            gm_f_div_floor_u3mfihk_sso7d0d((void *)&F.l31, (void *)NULL, cx, NULL, &t557, &t558);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            {
                                {
                                    uint8_t t559 = gm_f_is_negative_rb46l9j(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l34)));
                                    if (!t559) {
                                        goto gm_lb55;
                                    }
                                }
                                {
                                    uint8_t t560 = gm_f_is_integer_ab2ohk2(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l34)));
                                    uint8_t t561 = (uint8_t)!t560;
                                    if (!t561) {
                                        goto gm_lb55;
                                    }
                                }
                                {
                                    gm_tbil905j7kv47 t562 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l31));
                                    gm_tbil905j7kv47 t563;
                                    gm_f_one_08qg1op_sso7d0d((void *)&t563, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    gm_f_add_420lj6o_sso7d0d((void *)&F.l31, (void *)NULL, cx, NULL, &t562, &t563);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                }
                                goto gm_lb54;
                            }
gm_lb55:;
                        }
gm_lb54:;
                        goto gm_lb52;
                    }
gm_lb53:;
                    double t564 = F.l33;
                    uint8_t t565 = (t564 < ((double)0e0));
                    if (t565) {
                        memmove(((uint8_t *)&F.l156), ((uint8_t *)&F.l30), 48);
                    } else {
                        memmove(((uint8_t *)&F.l156), (((uint8_t *)&F.l30) + 48), 48);
                    }
                    memmove(((uint8_t *)&F.l31), ((uint8_t *)&F.l156), 48);
                }
gm_lb52:;
                goto gm_lb49;
            }
gm_lb51:;
            {
                void * t566 = F.l0;
                gm_tl874t2atnlh3 t567 = F.l5;
                gm_b16_8 t568;
                GM_ST(void *, (uint8_t *)&t568, (void *)(gm_smr3su985na96));
                GM_ST(uintptr_t, (uint8_t *)&t568 + 8, (uintptr_t)(15));
                gm_t39uai1ajk3qv t569;
                gm_f_unsupported_2seq49l((void *)&t569, t566, GM_CONV(gm_cseahvg8v7p0vs, t567), t568);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t569);
                return 2;
            }
gm_lb56:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 82, 13);
        }
gm_lb49:;
        {
            int32_t t570 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l30)));
            uint8_t t571 = (t570 < ((int32_t)0LL));
            if (t571) {
                memmove(((uint8_t *)&F.l31), ((uint8_t *)&F.l30), 48);
            }
        }
        {
            int32_t t572 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l30) + 48)));
            uint8_t t573 = (t572 > ((int32_t)0LL));
            if (t573) {
                memmove(((uint8_t *)&F.l31), (((uint8_t *)&F.l30) + 48), 48);
            }
        }
        {
            void * t574 = F.l0;
            unsigned __int128 t575 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l31)));
            void * t576 = F.l3;
            gm_t88rcucg1b7uk t577 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t576));
            unsigned __int128 t578 = gm_f_wrap_bt8r149(t574, t575, GM_CONV(gm_csguankko4lmhd, t577));
            gm_t6evimt84lndq t579;
            GM_ST(uint8_t, (uint8_t *)&t579 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t579 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t579 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t579 + 8, 0);
            GM_ST(uint64_t, (uint8_t *)&t579 + 32, 0);
            GM_ST(uint64_t, (uint8_t *)&t579 + 40, 0);
            GM_ST(uint8_t, ((uint8_t *)&t579 + 0), ((uint8_t)0ULL));
            GM_ST(unsigned __int128, ((uint8_t *)&t579 + 16), t578);
            memset(&F.l133, 0, sizeof F.l133);
            ((uint8_t *)&F.l133)[0] = 0;
            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l133 + 16), t579);
        }
        return 3;
    }
gm_lb48:;
    return 0;
#undef F
}
GM_NOINLINE int gm_c_builtin_psq6ql3_sso7d0d_580(struct gm_fr_builtin_psq6ql3 *gm_Fp, void *env, gm_node *cx, gm_node *inst, void *gm_out) {
#define F (*gm_Fp)
    {
        {
            {
                uint8_t t581 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t582 = (uint8_t)(t581 == ((uint8_t)17ULL));
                if (!t582) {
                    goto gm_lb59;
                }
                goto gm_lb58;
            }
gm_lb59:;
            {
                uint8_t t583 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                uint8_t t584 = (uint8_t)(t583 == ((uint8_t)18ULL));
                if (!t584) {
                    goto gm_lb60;
                }
                goto gm_lb58;
            }
gm_lb60:;
            goto gm_lb57;
        }
gm_lb58:;
        {
            void * t585 = GM_LD(void *, ((uint8_t *)&F.l9));
            uint64_t t586 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t586)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t586, gm_srcicq0s9qknrke, 100, 18);
            memmove(((uint8_t *)&F.l35), (((uint8_t *)t585) + (uintptr_t)((uint64_t)1ULL) * 48), 48);
        }
        {
            {
                uint8_t t587 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t588 = (uint8_t)(t587 == ((uint8_t)0ULL));
                if (!t588) {
                    goto gm_lb62;
                }
                unsigned __int128 t589 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l36 = t589;
                {
                    {
                        uint8_t t590 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                        uint8_t t591 = (uint8_t)(t590 == ((uint8_t)0ULL));
                        if (!t591) {
                            goto gm_lb64;
                        }
                        unsigned __int128 t592 = GM_LD(unsigned __int128, (((uint8_t *)&F.l35) + 16));
                        F.l37 = t592;
                        {
                            void * t593 = F.l0;
                            unsigned __int128 t594 = F.l36;
                            gm_t88rcucg1b7uk t595 = F.l11;
                            gm_tbil905j7kv47 t596;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t596, (void *)NULL, cx, NULL, t593, t594, t595);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t597 = F.l0;
                            unsigned __int128 t598 = F.l37;
                            void * t599 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t600 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t600)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t600, gm_srcicq0s9qknrke, 104, 58);
                            gm_t88rcucg1b7uk t601 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t599) + (uintptr_t)((uint64_t)1ULL) * 88));
                            gm_tbil905j7kv47 t602;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t602, (void *)NULL, cx, NULL, t597, t598, t601);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            int32_t t603 = gm_f_cmp_i1knrgu(&t596, &t602);
                            F.l38 = t603;
                        }
                        int32_t t604 = F.l38;
                        uint8_t t605 = (t604 <= ((int32_t)0LL));
                        gm_t15hmfia7l7vj t606 = F.l1;
                        uint8_t t607 = GM_LD(uint8_t, (((uint8_t *)&t606) + 0));
                        uint8_t t608 = (uint8_t)((t607 == ((uint8_t)17ULL)));
                        uint8_t t609 = ((t605 == t608));
                        gm_t15hmfia7l7vj t610;
                        GM_ST(uint8_t, (uint8_t *)&t610 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t610 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t610 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t610 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t610 + 0), ((uint8_t)17ULL));
                        if (t609) {
                            gm_t6evimt84lndq t611 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&F.l159, 0, sizeof F.l159);
                            ((uint8_t *)&F.l159)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l159 + 16), t611);
                        } else {
                            gm_t6evimt84lndq t612 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                            memset(&F.l159, 0, sizeof F.l159);
                            ((uint8_t *)&F.l159)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l159 + 16), t612);
                        }
                        {
                            memmove(((uint8_t *)&F.l158), ((uint8_t *)&F.l159), 112);
                        }
                        goto gm_lb63;
                    }
gm_lb64:;
                    {
                        void * t613 = F.l0;
                        gm_tl874t2atnlh3 t614 = F.l5;
                        gm_b16_8 t615;
                        GM_ST(void *, (uint8_t *)&t615, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t615 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t616;
                        gm_f_unsupported_2seq49l((void *)&t616, t613, GM_CONV(gm_cseahvg8v7p0vs, t614), t615);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t616);
                        return 2;
                    }
                    F.l158 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb63:;
                memmove(((uint8_t *)&F.l157), ((uint8_t *)&F.l158), 112);
                goto gm_lb61;
            }
gm_lb62:;
            {
                uint8_t t617 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t618 = (uint8_t)(t617 == ((uint8_t)1ULL));
                if (!t618) {
                    goto gm_lb65;
                }
                double t619 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l39 = t619;
                {
                    {
                        uint8_t t620 = GM_LD(uint8_t, (((uint8_t *)&F.l35) + 0));
                        uint8_t t621 = (uint8_t)(t620 == ((uint8_t)1ULL));
                        if (!t621) {
                            goto gm_lb67;
                        }
                        double t622 = GM_LD(double, (((uint8_t *)&F.l35) + 16));
                        F.l40 = t622;
                        double t623 = F.l39;
                        double t624 = F.l39;
                        uint8_t t625 = (!(t623 == t624));
                        if (t625) {
                            gm_t6evimt84lndq t626 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t626);
                            return 2;
                        }
                        double t627 = F.l40;
                        double t628 = F.l40;
                        uint8_t t629 = (!(t627 == t628));
                        if (t629) {
                            gm_t6evimt84lndq t630 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t630);
                            return 2;
                        }
                        {
                            {
                                double t631 = F.l39;
                                uint8_t t632 = ((t631 == ((double)0e0)));
                                if (!t632) {
                                    goto gm_lb69;
                                }
                                double t633 = F.l40;
                                uint8_t t634 = ((t633 == ((double)0e0)));
                                if (!t634) {
                                    goto gm_lb69;
                                }
                                gm_t15hmfia7l7vj t635 = F.l1;
                                uint8_t t636 = GM_LD(uint8_t, (((uint8_t *)&t635) + 0));
                                uint8_t t637 = (uint8_t)((t636 == ((uint8_t)17ULL)));
                                gm_t15hmfia7l7vj t638;
                                GM_ST(uint8_t, (uint8_t *)&t638 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t638 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t638 + 4, 0);
                                GM_ST(uint32_t, (uint8_t *)&t638 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t638 + 0), ((uint8_t)17ULL));
                                if (t637) {
                                    double t639 = F.l39;
                                    uint8_t t640 = (uint8_t)(__builtin_signbit(t639) != 0);
                                    if (t640) {
                                        gm_t6evimt84lndq t641 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                        memset(&F.l161, 0, sizeof F.l161);
                                        ((uint8_t *)&F.l161)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l161 + 16), t641);
                                    } else {
                                        gm_t6evimt84lndq t642 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                                        memset(&F.l161, 0, sizeof F.l161);
                                        ((uint8_t *)&F.l161)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l161 + 16), t642);
                                    }
                                    memmove(gm_out, ((uint8_t *)&F.l161), 112);
                                    return 2;
                                }
                                double t643 = F.l39;
                                uint8_t t644 = (uint8_t)(__builtin_signbit(t643) != 0);
                                if (t644) {
                                    gm_t6evimt84lndq t645 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                                    memset(&F.l162, 0, sizeof F.l162);
                                    ((uint8_t *)&F.l162)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l162 + 16), t645);
                                } else {
                                    gm_t6evimt84lndq t646 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    memset(&F.l162, 0, sizeof F.l162);
                                    ((uint8_t *)&F.l162)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l162 + 16), t646);
                                }
                                memmove(gm_out, ((uint8_t *)&F.l162), 112);
                                return 2;
                            }
gm_lb69:;
                        }
gm_lb68:;
                        double t647 = F.l39;
                        double t648 = F.l40;
                        uint8_t t649 = (t647 < t648);
                        gm_t15hmfia7l7vj t650 = F.l1;
                        uint8_t t651 = GM_LD(uint8_t, (((uint8_t *)&t650) + 0));
                        uint8_t t652 = (uint8_t)((t651 == ((uint8_t)17ULL)));
                        uint8_t t653 = ((t649 == t652));
                        gm_t15hmfia7l7vj t654;
                        GM_ST(uint8_t, (uint8_t *)&t654 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t654 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t654 + 4, 0);
                        GM_ST(uint32_t, (uint8_t *)&t654 + 8, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t654 + 0), ((uint8_t)17ULL));
                        if (t653) {
                            gm_t6evimt84lndq t655 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                            memset(&F.l163, 0, sizeof F.l163);
                            ((uint8_t *)&F.l163)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l163 + 16), t655);
                        } else {
                            gm_t6evimt84lndq t656 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l35));
                            memset(&F.l163, 0, sizeof F.l163);
                            ((uint8_t *)&F.l163)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l163 + 16), t656);
                        }
                        memmove(((uint8_t *)&F.l160), ((uint8_t *)&F.l163), 112);
                        goto gm_lb66;
                    }
gm_lb67:;
                    {
                        void * t657 = F.l0;
                        gm_tl874t2atnlh3 t658 = F.l5;
                        gm_b16_8 t659;
                        GM_ST(void *, (uint8_t *)&t659, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t659 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t660;
                        gm_f_unsupported_2seq49l((void *)&t660, t657, GM_CONV(gm_cseahvg8v7p0vs, t658), t659);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t660);
                        return 2;
                    }
                    F.l160 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb66:;
                memmove(((uint8_t *)&F.l157), ((uint8_t *)&F.l160), 112);
                goto gm_lb61;
            }
gm_lb65:;
            {
                {
                    void * t661 = F.l0;
                    gm_tl874t2atnlh3 t662 = F.l5;
                    gm_b16_8 t663;
                    GM_ST(void *, (uint8_t *)&t663, (void *)(gm_sv7lsha1e0i8r));
                    GM_ST(uintptr_t, (uint8_t *)&t663 + 8, (uintptr_t)(12));
                    gm_t39uai1ajk3qv t664;
                    gm_f_unsupported_2seq49l((void *)&t664, t661, GM_CONV(gm_cseahvg8v7p0vs, t662), t663);
                    GM_ST(uint8_t, (uint8_t *)&F.l157 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l157 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l157 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l157 + 8, 0);
                    ((uint8_t *)&F.l157)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l157 + 16), t664);
                }
                goto gm_lb61;
            }
gm_lb70:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 101, 13);
        }
gm_lb61:;
        {
            memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l157), 112);
        }
        return 3;
    }
gm_lb57:;
    {
        uint8_t t665 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t666 = (uint8_t)(t665 == ((uint8_t)19ULL));
        if (!t666) {
            goto gm_lb71;
        }
        {
            {
                uint8_t t667 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t668 = (uint8_t)(t667 == ((uint8_t)0ULL));
                if (!t668) {
                    goto gm_lb73;
                }
                unsigned __int128 t669 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l41 = t669;
                {
                    {
                        void * t670 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t671 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t671)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t671, gm_srcicq0s9qknrke, 122, 24);
                        uint8_t t672 = GM_LD(uint8_t, ((((uint8_t *)t670) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t673 = (uint8_t)(t672 == ((uint8_t)0ULL));
                        if (!t673) {
                            goto gm_lb75;
                        }
                        unsigned __int128 t674 = GM_LD(unsigned __int128, ((((uint8_t *)t670) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l42 = t674;
                        {
                            {
                                void * t675 = GM_LD(void *, ((uint8_t *)&F.l9));
                                uint64_t t676 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t676)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t676, gm_srcicq0s9qknrke, 123, 24);
                                uint8_t t677 = GM_LD(uint8_t, ((((uint8_t *)t675) + (uintptr_t)((uint64_t)2ULL) * 48) + 0));
                                uint8_t t678 = (uint8_t)(t677 == ((uint8_t)0ULL));
                                if (!t678) {
                                    goto gm_lb77;
                                }
                                unsigned __int128 t679 = GM_LD(unsigned __int128, ((((uint8_t *)t675) + (uintptr_t)((uint64_t)2ULL) * 48) + 16));
                                F.l43 = t679;
                                {
                                    void * t680 = F.l0;
                                    unsigned __int128 t681 = F.l41;
                                    gm_t88rcucg1b7uk t682 = F.l11;
                                    gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l44, (void *)NULL, cx, NULL, t680, t681, t682);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                }
                                {
                                    void * t683 = F.l0;
                                    unsigned __int128 t684 = F.l42;
                                    gm_t88rcucg1b7uk t685 = F.l11;
                                    gm_tbil905j7kv47 t686 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l44));
                                    gm_tbil905j7kv47 t687;
                                    gm_f_big_of_1cq0qao_sso7d0d((void *)&t687, (void *)NULL, cx, NULL, t683, t684, t685);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    int32_t t688 = gm_f_cmp_i1knrgu(&t686, &t687);
                                    uint8_t t689 = (t688 < ((int32_t)0LL));
                                    if (t689) {
                                        void * t690 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t691 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t691)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t691, gm_srcicq0s9qknrke, 125, 53);
                                        gm_t6evimt84lndq t692 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t690) + (uintptr_t)((uint64_t)1ULL) * 48));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t692);
                                        return 2;
                                    }
                                }
                                {
                                    void * t693 = F.l0;
                                    unsigned __int128 t694 = F.l43;
                                    gm_t88rcucg1b7uk t695 = F.l11;
                                    gm_tbil905j7kv47 t696 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l44));
                                    gm_tbil905j7kv47 t697;
                                    gm_f_big_of_1cq0qao_sso7d0d((void *)&t697, (void *)NULL, cx, NULL, t693, t694, t695);
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    int32_t t698 = gm_f_cmp_i1knrgu(&t696, &t697);
                                    uint8_t t699 = (t698 > ((int32_t)0LL));
                                    if (t699) {
                                        void * t700 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t701 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)2ULL) >= (uintptr_t)(t701)) gm_trap_index((uintptr_t)((uint64_t)2ULL), t701, gm_srcicq0s9qknrke, 126, 53);
                                        gm_t6evimt84lndq t702 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t700) + (uintptr_t)((uint64_t)2ULL) * 48));
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t702);
                                        return 2;
                                    }
                                }
                                {
                                    gm_t6evimt84lndq t703 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    memset(&F.l166, 0, sizeof F.l166);
                                    ((uint8_t *)&F.l166)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l166 + 16), t703);
                                }
                                goto gm_lb76;
                            }
gm_lb77:;
                            {
                                void * t704 = F.l0;
                                gm_tl874t2atnlh3 t705 = F.l5;
                                gm_b16_8 t706;
                                GM_ST(void *, (uint8_t *)&t706, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t706 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t707;
                                gm_f_unsupported_2seq49l((void *)&t707, t704, GM_CONV(gm_cseahvg8v7p0vs, t705), t706);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t707);
                                return 2;
                            }
                            F.l166 = GM_ZERO(gm_ttk92ufj2f6eh);
                        }
gm_lb76:;
                        memmove(((uint8_t *)&F.l165), ((uint8_t *)&F.l166), 112);
                        goto gm_lb74;
                    }
gm_lb75:;
                    {
                        void * t708 = F.l0;
                        gm_tl874t2atnlh3 t709 = F.l5;
                        gm_b16_8 t710;
                        GM_ST(void *, (uint8_t *)&t710, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t710 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t711;
                        gm_f_unsupported_2seq49l((void *)&t711, t708, GM_CONV(gm_cseahvg8v7p0vs, t709), t710);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t711);
                        return 2;
                    }
                    F.l165 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb74:;
                memmove(((uint8_t *)&F.l164), ((uint8_t *)&F.l165), 112);
                goto gm_lb72;
            }
gm_lb73:;
            {
                void * t712 = F.l0;
                gm_tl874t2atnlh3 t713 = F.l5;
                gm_b16_8 t714;
                GM_ST(void *, (uint8_t *)&t714, (void *)(gm_seg4idqqmijmd));
                GM_ST(uintptr_t, (uint8_t *)&t714 + 8, (uintptr_t)(33));
                gm_t39uai1ajk3qv t715;
                gm_f_unsupported_2seq49l((void *)&t715, t712, GM_CONV(gm_cseahvg8v7p0vs, t713), t714);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t715);
                return 2;
            }
            F.l164 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb72:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l164), 112);
        return 3;
    }
gm_lb71:;
    {
        uint8_t t716 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t717 = (uint8_t)(t716 == ((uint8_t)20ULL));
        if (!t717) {
            goto gm_lb78;
        }
        {
            {
                uint8_t t718 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t719 = (uint8_t)(t718 == ((uint8_t)0ULL));
                if (!t719) {
                    goto gm_lb80;
                }
                unsigned __int128 t720 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l45 = t720;
                {
                    void * t721 = F.l0;
                    unsigned __int128 t722 = F.l45;
                    gm_t88rcucg1b7uk t723 = F.l11;
                    gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l46, (void *)NULL, cx, NULL, t721, t722, t723);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    void * t724 = F.l0;
                    void * t725 = F.l3;
                    gm_t88rcucg1b7uk t726 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t725));
                    gm_f_int_range_hue3vms_sso7d0d((void *)&F.l47, (void *)NULL, cx, NULL, t724, t726);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    gm_tbil905j7kv47 t727 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l46));
                    gm_f_abs_v7cf214_sso7d0d((void *)&F.l48, (void *)NULL, cx, NULL, &t727);
                    if (gm_unw.kind) {
                        return 1;
                    }
                }
                {
                    int32_t t728 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l48)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l47) + 48)));
                    uint8_t t729 = (t728 > ((int32_t)0LL));
                    if (t729) {
                        void * t730 = F.l0;
                        gm_tl874t2atnlh3 t731 = F.l5;
                        gm_b16_8 t732;
                        GM_ST(void *, (uint8_t *)&t732, (void *)(gm_sjn4krvshoajd));
                        GM_ST(uintptr_t, (uint8_t *)&t732 + 8, (uintptr_t)(25));
                        gm_t39uai1ajk3qv t733;
                        gm_f_trap_jftbss6_sso7d0d((void *)&t733, (void *)NULL, cx, NULL, t730, t731, t732);
                        if (gm_unw.kind) {
                            return 1;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t733);
                        return 2;
                    }
                }
                {
                    void * t734 = F.l0;
                    unsigned __int128 t735 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l48)));
                    void * t736 = F.l3;
                    gm_t88rcucg1b7uk t737 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t736));
                    unsigned __int128 t738 = gm_f_wrap_bt8r149(t734, t735, GM_CONV(gm_csguankko4lmhd, t737));
                    gm_t6evimt84lndq t739;
                    GM_ST(uint8_t, (uint8_t *)&t739 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t739 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t739 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&t739 + 8, 0);
                    GM_ST(uint64_t, (uint8_t *)&t739 + 32, 0);
                    GM_ST(uint64_t, (uint8_t *)&t739 + 40, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t739 + 0), ((uint8_t)0ULL));
                    GM_ST(unsigned __int128, ((uint8_t *)&t739 + 16), t738);
                    memset(&F.l167, 0, sizeof F.l167);
                    ((uint8_t *)&F.l167)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l167 + 16), t739);
                }
                goto gm_lb79;
            }
gm_lb80:;
            {
                uint8_t t740 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t741 = (uint8_t)(t740 == ((uint8_t)1ULL));
                if (!t741) {
                    goto gm_lb81;
                }
                double t742 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l49 = t742;
                double t743 = F.l49;
                uint8_t t744 = (t743 < ((double)0e0));
                if (t744) {
                    F.l169 = ((uint8_t)1);
                } else {
                    double t745 = F.l49;
                    uint8_t t746 = ((t745 == ((double)0e0)));
                    if (t746) {
                        double t747 = F.l49;
                        uint64_t t748;
                        memset(&t748, 0, sizeof t748); memcpy(&t748, ((uint8_t *)&t747), sizeof t748 < 8 ? sizeof t748 : 8);
                        unsigned __int128 n749 = (unsigned __int128)((uint64_t)63ULL);
                        if (n749 >= 64) gm_trap_shift((uint64_t)n749, "u64", gm_srcicq0s9qknrke, 137, 61);
                        uint64_t t750 = (uint64_t)(t748 >> (int)n749);
                        uint8_t t751 = ((t750 == ((uint64_t)1ULL)));
                        F.l170 = t751;
                    } else {
                        F.l170 = ((uint8_t)0);
                    }
                    uint8_t t752 = F.l170;
                    F.l169 = t752;
                }
                uint8_t t753 = F.l169;
                if (t753) {
                    double t754 = F.l49;
                    double t755 = -t754;
                    F.l168 = t755;
                } else {
                    double t756 = F.l49;
                    F.l168 = t756;
                }
                {
                    double t757 = F.l168;
                    gm_t6evimt84lndq t758;
                    memset(&t758, 0, sizeof t758);
                    GM_ST(uint8_t, ((uint8_t *)&t758 + 0), ((uint8_t)1ULL));
                    GM_ST(double, ((uint8_t *)&t758 + 16), t757);
                    memset(&F.l167, 0, sizeof F.l167);
                    ((uint8_t *)&F.l167)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l167 + 16), t758);
                }
                goto gm_lb79;
            }
gm_lb81:;
            {
                {
                    void * t759 = F.l0;
                    gm_tl874t2atnlh3 t760 = F.l5;
                    gm_b16_8 t761;
                    GM_ST(void *, (uint8_t *)&t761, (void *)(gm_sv7lsha1e0i8r));
                    GM_ST(uintptr_t, (uint8_t *)&t761 + 8, (uintptr_t)(12));
                    gm_t39uai1ajk3qv t762;
                    gm_f_unsupported_2seq49l((void *)&t762, t759, GM_CONV(gm_cseahvg8v7p0vs, t760), t761);
                    GM_ST(uint8_t, (uint8_t *)&F.l167 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&F.l167 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&F.l167 + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&F.l167 + 8, 0);
                    ((uint8_t *)&F.l167)[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l167 + 16), t762);
                }
                goto gm_lb79;
            }
gm_lb82:;
            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 129, 17);
        }
gm_lb79:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l167), 112);
        return 3;
    }
gm_lb78:;
    {
        uint8_t t763 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t764 = (uint8_t)(t763 == ((uint8_t)21ULL));
        if (!t764) {
            goto gm_lb83;
        }
        {
            {
                uint8_t t765 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t766 = (uint8_t)(t765 == ((uint8_t)0ULL));
                if (!t766) {
                    goto gm_lb85;
                }
                unsigned __int128 t767 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l50 = t767;
                {
                    {
                        void * t768 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t769 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t769)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t769, gm_srcicq0s9qknrke, 142, 23);
                        uint8_t t770 = GM_LD(uint8_t, ((((uint8_t *)t768) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t771 = (uint8_t)(t770 == ((uint8_t)0ULL));
                        if (!t771) {
                            goto gm_lb87;
                        }
                        unsigned __int128 t772 = GM_LD(unsigned __int128, ((((uint8_t *)t768) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l51 = t772;
                        {
                            void * t773 = F.l0;
                            unsigned __int128 t774 = F.l50;
                            gm_t88rcucg1b7uk t775 = F.l11;
                            gm_tbil905j7kv47 t776;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t776, (void *)NULL, cx, NULL, t773, t774, t775);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            void * t777 = F.l0;
                            unsigned __int128 t778 = F.l51;
                            void * t779 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t780 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t780)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t780, gm_srcicq0s9qknrke, 143, 50);
                            gm_t88rcucg1b7uk t781 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t779) + (uintptr_t)((uint64_t)1ULL) * 88));
                            gm_tbil905j7kv47 t782;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t782, (void *)NULL, cx, NULL, t777, t778, t781);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_tbil905j7kv47 t783;
                            gm_f_sub_pktm5cr_sso7d0d((void *)&t783, (void *)NULL, cx, NULL, &t776, &t782);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            gm_f_abs_v7cf214_sso7d0d((void *)&F.l52, (void *)NULL, cx, NULL, &t783);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            void * t784 = F.l0;
                            unsigned __int128 t785 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l52)));
                            void * t786 = F.l3;
                            gm_t88rcucg1b7uk t787 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t786));
                            unsigned __int128 t788 = gm_f_wrap_bt8r149(t784, t785, GM_CONV(gm_csguankko4lmhd, t787));
                            gm_t6evimt84lndq t789;
                            GM_ST(uint8_t, (uint8_t *)&t789 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t789 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t789 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t789 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t789 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t789 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t789 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t789 + 16), t788);
                            memset(&F.l172, 0, sizeof F.l172);
                            ((uint8_t *)&F.l172)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l172 + 16), t789);
                        }
                        goto gm_lb86;
                    }
gm_lb87:;
                    {
                        void * t790 = F.l0;
                        gm_tl874t2atnlh3 t791 = F.l5;
                        gm_b16_8 t792;
                        GM_ST(void *, (uint8_t *)&t792, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t792 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t793;
                        gm_f_unsupported_2seq49l((void *)&t793, t790, GM_CONV(gm_cseahvg8v7p0vs, t791), t792);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t793);
                        return 2;
                    }
                    F.l172 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb86:;
                memmove(((uint8_t *)&F.l171), ((uint8_t *)&F.l172), 112);
                goto gm_lb84;
            }
gm_lb85:;
            {
                void * t794 = F.l0;
                gm_tl874t2atnlh3 t795 = F.l5;
                gm_b16_8 t796;
                GM_ST(void *, (uint8_t *)&t796, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t796 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t797;
                gm_f_unsupported_2seq49l((void *)&t797, t794, GM_CONV(gm_cseahvg8v7p0vs, t795), t796);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t797);
                return 2;
            }
            F.l171 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb84:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l171), 112);
        return 3;
    }
gm_lb83:;
    {
        uint8_t t798 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t799 = (uint8_t)(t798 == ((uint8_t)22ULL));
        if (!t799) {
            goto gm_lb88;
        }
        gm_t9qkh0rsooc8d t800 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&F.l1) + 4));
        F.l53 = t800;
        {
            {
                uint8_t t801 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t802 = (uint8_t)(t801 == ((uint8_t)0ULL));
                if (!t802) {
                    goto gm_lb90;
                }
                unsigned __int128 t803 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                F.l54 = t803;
                {
                    {
                        void * t804 = GM_LD(void *, ((uint8_t *)&F.l9));
                        uint64_t t805 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t805)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t805, gm_srcicq0s9qknrke, 148, 23);
                        uint8_t t806 = GM_LD(uint8_t, ((((uint8_t *)t804) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                        uint8_t t807 = (uint8_t)(t806 == ((uint8_t)0ULL));
                        if (!t807) {
                            goto gm_lb92;
                        }
                        unsigned __int128 t808 = GM_LD(unsigned __int128, ((((uint8_t *)t804) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                        F.l55 = t808;
                        {
                            void * t809 = F.l0;
                            unsigned __int128 t810 = F.l54;
                            gm_t88rcucg1b7uk t811 = F.l11;
                            gm_tbil905j7kv47 t812;
                            gm_f_big_of_1cq0qao_sso7d0d((void *)&t812, (void *)NULL, cx, NULL, t809, t810, t811);
                            if (gm_unw.kind) {
                                return 1;
                            }
                            unsigned __int128 t813 = F.l55;
                            uint32_t t814 = (uint32_t)t813;
                            gm_f_pow_mhlb5fr_sso7d0d((void *)&F.l56, (void *)NULL, cx, NULL, &t812, t814);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        gm_t88rcucg1b7uk t815 = F.l11;
                        F.l57 = t815;
                        {
                            void * t816 = F.l0;
                            gm_t88rcucg1b7uk t817 = F.l57;
                            gm_f_int_range_hue3vms_sso7d0d((void *)&F.l58, (void *)NULL, cx, NULL, t816, t817);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        {
                            int32_t t818 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l56)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l58)));
                            uint8_t t819 = (t818 >= ((int32_t)0LL));
                            if (t819) {
                                int32_t t820 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l56)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l58) + 48)));
                                uint8_t t821 = (t820 <= ((int32_t)0LL));
                                F.l175 = t821;
                            } else {
                                F.l175 = ((uint8_t)0);
                            }
                        }
                        uint8_t t822 = F.l175;
                        F.l59 = t822;
                        {
                            {
                                uint8_t t823 = GM_LD(uint8_t, (((uint8_t *)&F.l53) + 0));
                                uint8_t t824 = (uint8_t)(t823 == ((uint8_t)3ULL));
                                if (!t824) {
                                    goto gm_lb94;
                                }
                                uint8_t t825 = F.l59;
                                if (t825) {
                                    void * t826 = F.l0;
                                    unsigned __int128 t827 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l56)));
                                    gm_t88rcucg1b7uk t828 = F.l57;
                                    unsigned __int128 t829 = gm_f_wrap_bt8r149(t826, t827, GM_CONV(gm_csguankko4lmhd, t828));
                                    gm_t6evimt84lndq t830;
                                    GM_ST(uint8_t, (uint8_t *)&t830 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t830 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t830 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t830 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t830 + 32, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t830 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t830 + 0), ((uint8_t)0ULL));
                                    GM_ST(unsigned __int128, ((uint8_t *)&t830 + 16), t829);
                                    void * t831 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t830, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k94t53tm0ps)));
                                    if (gm_unw.kind) {
                                        return 1;
                                    }
                                    gm_t6evimt84lndq t832;
                                    memset(&t832, 0, sizeof t832);
                                    GM_ST(uint8_t, ((uint8_t *)&t832 + 0), ((uint8_t)7ULL));
                                    GM_ST(void *, ((uint8_t *)&t832 + 16), t831);
                                    memset(&F.l176, 0, sizeof F.l176);
                                    ((uint8_t *)&F.l176)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l176 + 16), t832);
                                } else {
                                    gm_t6evimt84lndq t833;
                                    memset(&t833, 0, sizeof t833);
                                    GM_ST(uint8_t, ((uint8_t *)&t833 + 0), ((uint8_t)6ULL));
                                    memset(&F.l176, 0, sizeof F.l176);
                                    ((uint8_t *)&F.l176)[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l176 + 16), t833);
                                }
                                memmove(gm_out, ((uint8_t *)&F.l176), 112);
                                return 2;
                            }
gm_lb94:;
                            {
                                uint8_t t834 = GM_LD(uint8_t, (((uint8_t *)&F.l53) + 0));
                                uint8_t t835 = (uint8_t)(t834 == ((uint8_t)0ULL));
                                if (!t835) {
                                    goto gm_lb95;
                                }
                                uint8_t t836 = F.l59;
                                uint8_t t837 = (uint8_t)!t836;
                                if (t837) {
                                    {
                                        void * t838 = F.l0;
                                        unsigned __int128 t839 = F.l54;
                                        gm_t88rcucg1b7uk t840 = F.l11;
                                        gm_tbil905j7kv47 t841;
                                        gm_f_big_of_1cq0qao_sso7d0d((void *)&t841, (void *)NULL, cx, NULL, t838, t839, t840);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        gm_b16_8 t842 = gm_f_to_decimal_8bshn5b_sso7d0d((void *)NULL, cx, NULL, &t841);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        F.l60 = t842;
                                    }
                                    {
                                        void * t843 = F.l0;
                                        gm_tl874t2atnlh3 t844 = F.l5;
                                        gm_b16_8 t845 = F.l60;
                                        unsigned __int128 t846 = F.l55;
                                        gm_tou0girmhri5g t847;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t847 + 0), t845);
                                        GM_ST(unsigned __int128, ((uint8_t *)&t847 + 16), t846);
                                        gm_b16_8 t848 = gm_f_format_0sujqbp_sso7d0d((void *)NULL, cx, NULL, &t847);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        gm_b16_8 t849 = GM_LD(gm_b16_8, ((uint8_t *)&t848));
                                        gm_t39uai1ajk3qv t850;
                                        gm_f_trap_jftbss6_sso7d0d((void *)&t850, (void *)NULL, cx, NULL, t843, t844, t849);
                                        if (gm_unw.kind) {
                                            return 1;
                                        }
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t850);
                                        return 2;
                                    }
                                }
                                goto gm_lb93;
                            }
gm_lb95:;
                            {
                                goto gm_lb93;
                            }
gm_lb96:;
                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 153, 13);
                        }
gm_lb93:;
                        {
                            void * t851 = F.l0;
                            gm_t9qkh0rsooc8d t852 = F.l53;
                            gm_t88rcucg1b7uk t853 = F.l57;
                            gm_b16_8 t854;
                            GM_ST(void *, (uint8_t *)&t854, (void *)(gm_svpofgjtij7vj));
                            GM_ST(uintptr_t, (uint8_t *)&t854 + 8, (uintptr_t)(3));
                            gm_tl874t2atnlh3 t855 = F.l5;
                            gm_tbil905j7kv47 t856 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l56));
                            gm_f_fit_8hvi4bv_sso7d0d((void *)&F.l177, (void *)NULL, cx, NULL, t851, &t856, t852, t853, t854, t855);
                            if (gm_unw.kind) {
                                return 1;
                            }
                        }
                        uint8_t t857 = (uint8_t)!((((uint8_t *)&F.l177))[0] != 0);
                        if (t857) {
                        } else {
                            gm_t39uai1ajk3qv t858 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l177) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t858);
                            return 2;
                        }
                        {
                            unsigned __int128 t859 = GM_LD(unsigned __int128, (((uint8_t *)&F.l177) + 16));
                            gm_t6evimt84lndq t860;
                            GM_ST(uint8_t, (uint8_t *)&t860 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t860 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t860 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t860 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t860 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t860 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t860 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t860 + 16), t859);
                            memset(&F.l174, 0, sizeof F.l174);
                            ((uint8_t *)&F.l174)[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l174 + 16), t860);
                        }
                        goto gm_lb91;
                    }
gm_lb92:;
                    {
                        void * t861 = F.l0;
                        gm_tl874t2atnlh3 t862 = F.l5;
                        gm_b16_8 t863;
                        GM_ST(void *, (uint8_t *)&t863, (void *)(gm_sv7lsha1e0i8r));
                        GM_ST(uintptr_t, (uint8_t *)&t863 + 8, (uintptr_t)(12));
                        gm_t39uai1ajk3qv t864;
                        gm_f_unsupported_2seq49l((void *)&t864, t861, GM_CONV(gm_cseahvg8v7p0vs, t862), t863);
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t864);
                        return 2;
                    }
                    F.l174 = GM_ZERO(gm_ttk92ufj2f6eh);
                }
gm_lb91:;
                memmove(((uint8_t *)&F.l173), ((uint8_t *)&F.l174), 112);
                goto gm_lb89;
            }
gm_lb90:;
            {
                void * t865 = F.l0;
                gm_tl874t2atnlh3 t866 = F.l5;
                gm_b16_8 t867;
                GM_ST(void *, (uint8_t *)&t867, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t867 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t868;
                gm_f_unsupported_2seq49l((void *)&t868, t865, GM_CONV(gm_cseahvg8v7p0vs, t866), t867);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t868);
                return 2;
            }
            F.l173 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb89:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l173), 112);
        return 3;
    }
gm_lb88:;
    {
        uint8_t t869 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t870 = (uint8_t)(t869 == ((uint8_t)23ULL));
        if (!t870) {
            goto gm_lb97;
        }
        {
            {
                uint8_t t871 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t872 = (uint8_t)(t871 == ((uint8_t)1ULL));
                if (!t872) {
                    goto gm_lb99;
                }
                double t873 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l61 = t873;
                {
                    double t874 = F.l61;
                    double t875 = F.l61;
                    uint8_t t876 = (!(t874 == t875));
                    gm_t6evimt84lndq t877;
                    memset(&t877, 0, sizeof t877);
                    GM_ST(uint8_t, ((uint8_t *)&t877 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t877 + 16), t876);
                    memset(&F.l178, 0, sizeof F.l178);
                    ((uint8_t *)&F.l178)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l178 + 16), t877);
                }
                goto gm_lb98;
            }
gm_lb99:;
            {
                void * t878 = F.l0;
                gm_tl874t2atnlh3 t879 = F.l5;
                gm_b16_8 t880;
                GM_ST(void *, (uint8_t *)&t880, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t880 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t881;
                gm_f_unsupported_2seq49l((void *)&t881, t878, GM_CONV(gm_cseahvg8v7p0vs, t879), t880);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t881);
                return 2;
            }
            F.l178 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb98:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l178), 112);
        return 3;
    }
gm_lb97:;
    {
        uint8_t t882 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
        uint8_t t883 = (uint8_t)(t882 == ((uint8_t)24ULL));
        if (!t883) {
            goto gm_lb100;
        }
        {
            {
                uint8_t t884 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                uint8_t t885 = (uint8_t)(t884 == ((uint8_t)1ULL));
                if (!t885) {
                    goto gm_lb102;
                }
                double t886 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                F.l62 = t886;
                double t887 = F.l62;
                double t888 = F.l62;
                uint8_t t889 = ((t887 == t888));
                if (t889) {
                    double t890 = F.l62;
                    double t891 = F.l62;
                    double t892 = (t890 - t891);
                    uint8_t t893 = (!(t892 == ((double)0e0)));
                    F.l180 = t893;
                } else {
                    F.l180 = ((uint8_t)0);
                }
                {
                    uint8_t t894 = F.l180;
                    gm_t6evimt84lndq t895;
                    memset(&t895, 0, sizeof t895);
                    GM_ST(uint8_t, ((uint8_t *)&t895 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t895 + 16), t894);
                    memset(&F.l179, 0, sizeof F.l179);
                    ((uint8_t *)&F.l179)[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l179 + 16), t895);
                }
                goto gm_lb101;
            }
gm_lb102:;
            {
                void * t896 = F.l0;
                gm_tl874t2atnlh3 t897 = F.l5;
                gm_b16_8 t898;
                GM_ST(void *, (uint8_t *)&t898, (void *)(gm_sv7lsha1e0i8r));
                GM_ST(uintptr_t, (uint8_t *)&t898 + 8, (uintptr_t)(12));
                gm_t39uai1ajk3qv t899;
                gm_f_unsupported_2seq49l((void *)&t899, t896, GM_CONV(gm_cseahvg8v7p0vs, t897), t898);
                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t899);
                return 2;
            }
            F.l179 = GM_ZERO(gm_ttk92ufj2f6eh);
        }
gm_lb101:;
        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l179), 112);
        return 3;
    }
gm_lb100:;
    return 0;
#undef F
}
extern __attribute__((aligned(4))) uint8_t gm_f_bit_058dl43(void *env, gm_node *cx, gm_node *inst, uint32_t a0);
__attribute__((aligned(4))) void gm_f_builtin_psq6ql3(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_b16_8 a2, void * a3) {
    struct gm_fr_builtin_psq6ql3 F;
    GM_STACK_CHECK(&F, 17869u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    F.l3 = a3;
    switch (gm_c_builtin_psq6ql3_220(&F, env, cx, inst, gm_out)) {
    case 1:
        goto gm_lad;
    case 2:
        goto gm_fdone;
    }
    {
        {
            switch (gm_c_builtin_psq6ql3_293(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
            switch (gm_c_builtin_psq6ql3_580(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
            {
                {
                    uint8_t t900 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t901 = (uint8_t)(t900 == ((uint8_t)25ULL));
                    if (!t901) {
                        goto gm_lb103;
                    }
                    {
                        {
                            uint8_t t902 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t903 = (uint8_t)(t902 == ((uint8_t)1ULL));
                            if (!t903) {
                                goto gm_lb105;
                            }
                            double t904 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l63 = t904;
                            {
                                double t905 = F.l63;
                                double t906 = F.l63;
                                double t907 = (t905 - t906);
                                uint8_t t908 = ((t907 == ((double)0e0)));
                                gm_t6evimt84lndq t909;
                                memset(&t909, 0, sizeof t909);
                                GM_ST(uint8_t, ((uint8_t *)&t909 + 0), ((uint8_t)2ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t909 + 16), t908);
                                memset(&F.l181, 0, sizeof F.l181);
                                ((uint8_t *)&F.l181)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l181 + 16), t909);
                            }
                            goto gm_lb104;
                        }
gm_lb105:;
                        {
                            void * t910 = F.l0;
                            gm_tl874t2atnlh3 t911 = F.l5;
                            gm_b16_8 t912;
                            GM_ST(void *, (uint8_t *)&t912, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t912 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t913;
                            gm_f_unsupported_2seq49l((void *)&t913, t910, GM_CONV(gm_cseahvg8v7p0vs, t911), t912);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t913);
                            goto gm_fdone;
                        }
                        F.l181 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb104:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l181), 112);
                    goto gm_lb7;
                }
gm_lb103:;
                {
                    uint8_t t914 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t915 = (uint8_t)(t914 == ((uint8_t)26ULL));
                    if (!t915) {
                        goto gm_lb106;
                    }
                    {
                        {
                            uint8_t t916 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t917 = (uint8_t)(t916 == ((uint8_t)1ULL));
                            if (!t917) {
                                goto gm_lb108;
                            }
                            double t918 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l64 = t918;
                            {
                                double t919 = F.l64;
                                uint64_t t920;
                                memset(&t920, 0, sizeof t920); memcpy(&t920, ((uint8_t *)&t919), sizeof t920 < 8 ? sizeof t920 : 8);
                                unsigned __int128 n921 = (unsigned __int128)((uint64_t)63ULL);
                                if (n921 >= 64) gm_trap_shift((uint64_t)n921, "u64", gm_srcicq0s9qknrke, 177, 19);
                                uint64_t t922 = (uint64_t)(t920 >> (int)n921);
                                uint8_t t923 = ((t922 == ((uint64_t)1ULL)));
                                gm_t6evimt84lndq t924;
                                memset(&t924, 0, sizeof t924);
                                GM_ST(uint8_t, ((uint8_t *)&t924 + 0), ((uint8_t)2ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t924 + 16), t923);
                                memset(&F.l182, 0, sizeof F.l182);
                                ((uint8_t *)&F.l182)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l182 + 16), t924);
                            }
                            goto gm_lb107;
                        }
gm_lb108:;
                        {
                            void * t925 = F.l0;
                            gm_tl874t2atnlh3 t926 = F.l5;
                            gm_b16_8 t927;
                            GM_ST(void *, (uint8_t *)&t927, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t927 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t928;
                            gm_f_unsupported_2seq49l((void *)&t928, t925, GM_CONV(gm_cseahvg8v7p0vs, t926), t927);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t928);
                            goto gm_fdone;
                        }
                        F.l182 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb107:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l182), 112);
                    goto gm_lb7;
                }
gm_lb106:;
                {
                    uint8_t t929 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t930 = (uint8_t)(t929 == ((uint8_t)15ULL));
                    if (!t930) {
                        goto gm_lb109;
                    }
                    {
                        {
                            uint8_t t931 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t932 = (uint8_t)(t931 == ((uint8_t)10ULL));
                            if (!t932) {
                                goto gm_lb111;
                            }
                            uint32_t t933 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                            F.l65 = t933;
                            {
                                void * t934 = F.l0;
                                gm_t88rcucg1b7uk t935 = F.l11;
                                uint32_t t936 = F.l65;
                                gm_f_variant_tag_4pbamin((void *)&F.l184, t934, GM_CONV(gm_csguankko4lmhd, t935), t936);
                            }
                            uint8_t t937 = (uint8_t)((((uint8_t *)&F.l184))[48] != 0);
                            if (t937) {
                                memmove(((uint8_t *)&F.l66), ((uint8_t *)&F.l184), 48);
                            } else {
                                void * t938 = F.l0;
                                gm_tl874t2atnlh3 t939 = F.l5;
                                gm_b16_8 t940;
                                GM_ST(void *, (uint8_t *)&t940, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t940 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t941;
                                gm_f_unsupported_2seq49l((void *)&t941, t938, GM_CONV(gm_cseahvg8v7p0vs, t939), t940);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t941);
                                goto gm_fdone;
                            }
                            {
                                void * t942 = F.l0;
                                unsigned __int128 t943 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l66)));
                                void * t944 = F.l3;
                                gm_t88rcucg1b7uk t945 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t944));
                                unsigned __int128 t946 = gm_f_wrap_bt8r149(t942, t943, GM_CONV(gm_csguankko4lmhd, t945));
                                gm_t6evimt84lndq t947;
                                GM_ST(uint8_t, (uint8_t *)&t947 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t947 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t947 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t947 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t947 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t947 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t947 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t947 + 16), t946);
                                memset(&F.l183, 0, sizeof F.l183);
                                ((uint8_t *)&F.l183)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l183 + 16), t947);
                            }
                            goto gm_lb110;
                        }
gm_lb111:;
                        {
                            void * t948 = F.l0;
                            gm_tl874t2atnlh3 t949 = F.l5;
                            gm_b16_8 t950;
                            GM_ST(void *, (uint8_t *)&t950, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t950 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t951;
                            gm_f_unsupported_2seq49l((void *)&t951, t948, GM_CONV(gm_cseahvg8v7p0vs, t949), t950);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t951);
                            goto gm_fdone;
                        }
                        F.l183 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb110:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l183), 112);
                    goto gm_lb7;
                }
gm_lb109:;
                {
                    {
                        {
                            uint8_t t952 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t953 = (uint8_t)(t952 == ((uint8_t)37ULL));
                            if (!t953) {
                                goto gm_lb114;
                            }
                            goto gm_lb113;
                        }
gm_lb114:;
                        {
                            uint8_t t954 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t955 = (uint8_t)(t954 == ((uint8_t)38ULL));
                            if (!t955) {
                                goto gm_lb115;
                            }
                            goto gm_lb113;
                        }
gm_lb115:;
                        {
                            uint8_t t956 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t957 = (uint8_t)(t956 == ((uint8_t)39ULL));
                            if (!t957) {
                                goto gm_lb116;
                            }
                            goto gm_lb113;
                        }
gm_lb116:;
                        {
                            uint8_t t958 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t959 = (uint8_t)(t958 == ((uint8_t)40ULL));
                            if (!t959) {
                                goto gm_lb117;
                            }
                            goto gm_lb113;
                        }
gm_lb117:;
                        goto gm_lb112;
                    }
gm_lb113:;
                    F.l67 = ((uint64_t)0ULL);
                    {
                        memset(&F.l68, 0, sizeof F.l68);
                    }
                    {
                        {
                            uint8_t t960 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t961 = (uint8_t)(t960 == ((uint8_t)3ULL));
                            if (!t961) {
                                goto gm_lb119;
                            }
                            void * t962 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                            F.l69 = t962;
                            void * t963 = F.l69;
                            uint64_t t964 = GM_LD(uint64_t, (((uint8_t *)t963) + 8));
                            uint64_t t965 = (uint64_t)t964;
                            F.l67 = t965;
                            goto gm_lb118;
                        }
gm_lb119:;
                        {
                            uint8_t t966 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t967 = (uint8_t)(t966 == ((uint8_t)5ULL));
                            if (!t967) {
                                goto gm_lb120;
                            }
                            {
                                memmove(((uint8_t *)&F.l70), (((uint8_t *)&F.l10) + 16), 32);
                            }
                            uint64_t t968 = GM_LD(uint64_t, (((uint8_t *)&F.l70) + 24));
                            F.l67 = t968;
                            {
                                gm_tkaapcii86udk t969 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&F.l70));
                                GM_ST(uint8_t, (uint8_t *)&F.l68 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l68 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l68 + 28, 0);
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&F.l68), t969);
                                ((uint8_t *)&F.l68)[24] = 1;
                            }
                            goto gm_lb118;
                        }
gm_lb120:;
                        {
                            void * t970 = F.l0;
                            gm_tl874t2atnlh3 t971 = F.l5;
                            gm_b16_8 t972;
                            GM_ST(void *, (uint8_t *)&t972, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t972 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t973;
                            gm_f_unsupported_2seq49l((void *)&t973, t970, GM_CONV(gm_cseahvg8v7p0vs, t971), t972);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t973);
                            goto gm_fdone;
                        }
gm_lb121:;
                        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 187, 13);
                    }
gm_lb118:;
                    {
                        {
                            uint8_t t974 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t975 = (uint8_t)(t974 == ((uint8_t)39ULL));
                            if (!t975) {
                                goto gm_lb123;
                            }
                            F.l72 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            goto gm_lb122;
                        }
gm_lb123:;
                        {
                            uint8_t t976 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t977 = (uint8_t)(t976 == ((uint8_t)40ULL));
                            if (!t977) {
                                goto gm_lb124;
                            }
                            uint64_t t978 = F.l67;
                            __int128 t979 = (__int128)t978;
                            __int128 r980; bool o981 = __builtin_sub_overflow(t979, ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)), &r980);
                            if (o981) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 197, 26);
                            __int128 t982 = r980;
                            F.l72 = t982;
                            goto gm_lb122;
                        }
gm_lb124:;
                        {
                            {
                                {
                                    void * t983 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t984 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t984)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t984, gm_srcicq0s9qknrke, 199, 34);
                                    uint8_t t985 = GM_LD(uint8_t, ((((uint8_t *)t983) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                    uint8_t t986 = (uint8_t)(t985 == ((uint8_t)0ULL));
                                    if (!t986) {
                                        goto gm_lb127;
                                    }
                                    unsigned __int128 t987 = GM_LD(unsigned __int128, ((((uint8_t *)t983) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                                    F.l71 = t987;
                                    void * t988 = F.l0;
                                    unsigned __int128 t989 = F.l71;
                                    void * t990 = GM_LD(void *, ((uint8_t *)&F.l2));
                                    uint64_t t991 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t991)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t991, gm_srcicq0s9qknrke, 200, 39);
                                    gm_t88rcucg1b7uk t992 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t990) + (uintptr_t)((uint64_t)1ULL) * 88));
                                    __int128 t993 = gm_f_int_value_6hmh8tj(t988, t989, GM_CONV(gm_csguankko4lmhd, t992));
                                    F.l185 = t993;
                                    goto gm_lb126;
                                }
gm_lb127:;
                                {
                                    void * t994 = F.l0;
                                    gm_tl874t2atnlh3 t995 = F.l5;
                                    gm_b16_8 t996;
                                    GM_ST(void *, (uint8_t *)&t996, (void *)(gm_sv7lsha1e0i8r));
                                    GM_ST(uintptr_t, (uint8_t *)&t996 + 8, (uintptr_t)(12));
                                    gm_t39uai1ajk3qv t997;
                                    gm_f_unsupported_2seq49l((void *)&t997, t994, GM_CONV(gm_cseahvg8v7p0vs, t995), t996);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t997);
                                    goto gm_fdone;
                                }
                                F.l185 = ((__int128)0);
                            }
gm_lb126:;
                            __int128 t998 = F.l185;
                            F.l72 = t998;
                            goto gm_lb122;
                        }
gm_lb125:;
                        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 195, 23);
                    }
gm_lb122:;
                    __int128 t999 = F.l72;
                    uint8_t t1000 = (t999 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    if (t1000) {
                        F.l186 = ((uint8_t)1);
                    } else {
                        __int128 t1001 = F.l72;
                        uint64_t t1002 = F.l67;
                        __int128 t1003 = (__int128)t1002;
                        uint8_t t1004 = (t1001 >= t1003);
                        F.l186 = t1004;
                    }
                    uint8_t t1005 = F.l186;
                    if (t1005) {
                        gm_t6evimt84lndq t1006;
                        memset(&t1006, 0, sizeof t1006);
                        GM_ST(uint8_t, ((uint8_t *)&t1006 + 0), ((uint8_t)6ULL));
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1006);
                        goto gm_fdone;
                    }
                    __int128 t1007 = F.l72;
                    uint64_t t1008 = (uint64_t)t1007;
                    F.l73 = t1008;
                    gm_t15hmfia7l7vj t1009 = F.l1;
                    uint8_t t1010 = GM_LD(uint8_t, (((uint8_t *)&t1009) + 0));
                    uint8_t t1011 = (uint8_t)((t1010 == ((uint8_t)38ULL)));
                    gm_t15hmfia7l7vj t1012;
                    GM_ST(uint8_t, (uint8_t *)&t1012 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t1012 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1012 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1012 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t1012 + 0), ((uint8_t)38ULL));
                    if (t1011) {
                        {
                            {
                                uint8_t t1013 = (uint8_t)((((uint8_t *)&F.l68))[24] != 0);
                                if (!t1013) {
                                    goto gm_lb129;
                                }
                                {
                                    memmove(((uint8_t *)&F.l74), ((uint8_t *)&F.l68), 24);
                                }
                                {
                                    uint64_t t1014 = F.l73;
                                    gm_tkaapcii86udk t1015;
                                    gm_f_offset_nkn711s((void *)&t1015, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l74)), t1014);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6evimt84lndq t1016;
                                    GM_ST(uint8_t, (uint8_t *)&t1016 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t1016 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t1016 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1016 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1016 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t1016 + 0), ((uint8_t)4ULL));
                                    GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1016 + 16), t1015);
                                    void * t1017 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t1016, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kgmuvj46cmf)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6evimt84lndq t1018;
                                    memset(&t1018, 0, sizeof t1018);
                                    GM_ST(uint8_t, ((uint8_t *)&t1018 + 0), ((uint8_t)7ULL));
                                    GM_ST(void *, ((uint8_t *)&t1018 + 16), t1017);
                                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1018);
                                    goto gm_fdone;
                                }
                            }
gm_lb129:;
                        }
gm_lb128:;
                        {
                            void * t1019 = F.l0;
                            void * t1020 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t1021 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t1021)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t1021, gm_srcicq0s9qknrke, 207, 36);
                            void * t1022 = (void *)(((uint8_t *)t1020) + (uintptr_t)((uint64_t)0ULL) * 88);
                            gm_f_place_9889dgp((void *)&F.l187, (void *)NULL, cx, NULL, t1019, t1022);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t1023 = (uint8_t)!((((uint8_t *)&F.l187))[0] != 0);
                        if (t1023) {
                        } else {
                            gm_t39uai1ajk3qv t1024 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l187) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1024);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l75), (((uint8_t *)&F.l187) + 16), 24);
                        }
                        {
                            void * t1025 = GM_LD(void *, ((uint8_t *)&F.l75));
                            gm_b16_8 t1026 = GM_LD(gm_b16_8, (((uint8_t *)&F.l75) + 8));
                            uint64_t t1027 = F.l73;
                            gm_b16_8 t1028 = gm_f_append_sajo2rq((void *)NULL, cx, NULL, t1026, t1027);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tkaapcii86udk t1029;
                            GM_ST(void *, ((uint8_t *)&t1029 + 0), t1025);
                            GM_ST(gm_b16_8, ((uint8_t *)&t1029 + 8), t1028);
                            gm_t6evimt84lndq t1030;
                            GM_ST(uint8_t, (uint8_t *)&t1030 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1030 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t1030 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1030 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1030 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1030 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1030 + 16), t1029);
                            void * t1031 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t1030, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kptpc7q7hc4)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6evimt84lndq t1032;
                            memset(&t1032, 0, sizeof t1032);
                            GM_ST(uint8_t, ((uint8_t *)&t1032 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t1032 + 16), t1031);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1032);
                            goto gm_fdone;
                        }
                    }
                    {
                        {
                            uint8_t t1033 = (uint8_t)((((uint8_t *)&F.l68))[24] != 0);
                            if (!t1033) {
                                goto gm_lb131;
                            }
                            {
                                memmove(((uint8_t *)&F.l76), ((uint8_t *)&F.l68), 24);
                            }
                            {
                                void * t1034 = F.l0;
                                uint64_t t1035 = F.l73;
                                gm_tkaapcii86udk t1036;
                                gm_f_offset_nkn711s((void *)&t1036, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l76)), t1035);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_load_nf7o5kl((void *)&F.l78, t1034, &t1036);
                            }
                            goto gm_lb130;
                        }
gm_lb131:;
                        {
                            {
                                uint8_t t1037 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                uint8_t t1038 = (uint8_t)(t1037 == ((uint8_t)3ULL));
                                if (!t1038) {
                                    goto gm_lb133;
                                }
                                void * t1039 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                                F.l77 = t1039;
                                void * t1040 = F.l77;
                                void * t1041 = GM_LD(void *, ((uint8_t *)t1040));
                                uint64_t t1042 = GM_LD(uint64_t, (((uint8_t *)t1040) + 8));
                                uint64_t t1043 = F.l73;
                                uint64_t t1044 = (uint64_t)t1043;
                                if ((uintptr_t)t1044 >= (uintptr_t)(t1042)) gm_trap_index((uintptr_t)t1044, t1042, gm_srcicq0s9qknrke, 212, 17);
                                memmove(((uint8_t *)&F.l188), (((uint8_t *)t1041) + (uintptr_t)t1044 * 48), 48);
                                goto gm_lb132;
                            }
gm_lb133:;
                            {
                                void * t1045 = F.l0;
                                gm_tl874t2atnlh3 t1046 = F.l5;
                                gm_b16_8 t1047;
                                GM_ST(void *, (uint8_t *)&t1047, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t1047 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t1048;
                                gm_f_unsupported_2seq49l((void *)&t1048, t1045, GM_CONV(gm_cseahvg8v7p0vs, t1046), t1047);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1048);
                                goto gm_fdone;
                            }
                            F.l188 = GM_ZERO(gm_t6evimt84lndq);
                        }
gm_lb132:;
                        memmove(((uint8_t *)&F.l78), ((uint8_t *)&F.l188), 48);
                    }
gm_lb130:;
                    {
                        gm_t6evimt84lndq t1049;
                        gm_f_copy_nk4jid6((void *)&t1049, (void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)&F.l78)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t1050 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t1049, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kgmh5kmlumn)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6evimt84lndq t1051;
                        memset(&t1051, 0, sizeof t1051);
                        GM_ST(uint8_t, ((uint8_t *)&t1051 + 0), ((uint8_t)7ULL));
                        GM_ST(void *, ((uint8_t *)&t1051 + 16), t1050);
                        memset(&F.l133, 0, sizeof F.l133);
                        ((uint8_t *)&F.l133)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l133 + 16), t1051);
                    }
                    goto gm_lb7;
                }
gm_lb112:;
                {
                    uint8_t t1052 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1053 = (uint8_t)(t1052 == ((uint8_t)36ULL));
                    if (!t1053) {
                        goto gm_lb134;
                    }
                    {
                        gm_t6evimt84lndq t1054 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        memset(&F.l133, 0, sizeof F.l133);
                        ((uint8_t *)&F.l133)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l133 + 16), t1054);
                    }
                    goto gm_lb7;
                }
gm_lb134:;
                {
                    uint8_t t1055 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1056 = (uint8_t)(t1055 == ((uint8_t)86ULL));
                    if (!t1056) {
                        goto gm_lb135;
                    }
                    {
                        {
                            uint8_t t1057 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1058 = (uint8_t)(t1057 == ((uint8_t)5ULL));
                            if (!t1058) {
                                goto gm_lb137;
                            }
                            {
                                memmove(((uint8_t *)&F.l79), (((uint8_t *)&F.l10) + 16), 32);
                            }
                            {
                                {
                                    {
                                        void * t1059 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t1060 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1060)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1060, gm_srcicq0s9qknrke, 219, 25);
                                        uint8_t t1061 = GM_LD(uint8_t, ((((uint8_t *)t1059) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                        uint8_t t1062 = (uint8_t)(t1061 == ((uint8_t)5ULL));
                                        if (!t1062) {
                                            goto gm_lb139;
                                        }
                                        memmove(((uint8_t *)&F.l80), ((((uint8_t *)t1059) + (uintptr_t)((uint64_t)1ULL) * 48) + 16), 32);
                                    }
                                    {
                                        gm_trqfvmjtt4sij t1063;
                                        gm_f_list_0202sdh_2((void *)&t1063, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l81 = t1063;
                                    }
                                    F.l83 = ((uint64_t)0ULL);
                                    uint64_t t1064 = GM_LD(uint64_t, (((uint8_t *)&F.l80) + 24));
                                    F.l82 = t1064;
                                    {
                                        for (;;) {
                                            uint64_t t1066 = F.l83;
                                            uint64_t t1067 = F.l82;
                                            uint8_t t1068 = (t1066 < t1067);
                                            if (!t1068) {
                                                goto gm_lb140;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t1069 = F.l83;
                                                        F.l84 = t1069;
                                                        {
                                                            void * t1070 = (void *)((uint8_t *)&F.l81);
                                                            void * t1071 = F.l0;
                                                            uint64_t t1072 = F.l84;
                                                            gm_tkaapcii86udk t1073;
                                                            gm_f_offset_nkn711s((void *)&t1073, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l80)), t1072);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1065;
                                                            }
                                                            gm_t6evimt84lndq t1074;
                                                            gm_f_load_nf7o5kl((void *)&t1074, t1071, &t1073);
                                                            gm_t6evimt84lndq t1075;
                                                            gm_f_copy_nk4jid6((void *)&t1075, (void *)NULL, cx, NULL, &t1074);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1065;
                                                            }
                                                            gm_b0_1 t1076 = gm_f_push_0pgacsj_2((void *)NULL, cx, NULL, t1070, &t1075);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1065;
                                                            }
                                                        }
                                                        goto gm_lb143;
                                                    }
gm_lb144:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 222, 13);
                                                }
gm_lb143:;
                                            }
gm_lb142:;
                                            uint64_t t1077 = F.l83;
                                            uint64_t t1078 = (uint64_t)((uint64_t)t1077 + (uint64_t)((uint64_t)1ULL));
                                            F.l83 = t1078;
                                        }
                                    }
                                    goto gm_ls1079;
gm_ll1065:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb140; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb142; }
                                    }
                                    goto gm_lad;
gm_ls1079:;
gm_lb140:;
                                    gm_b16_8 t1080 = GM_LD(gm_b16_8, ((uint8_t *)&F.l81));
                                    gm_b16_8 t1081 = GM_LD(gm_b16_8, ((uint8_t *)&t1080));
                                    F.l85 = t1081;
                                    F.l86 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t1083 = F.l86;
                                            uint64_t t1084 = GM_LD(uint64_t, (((uint8_t *)&F.l85) + 8));
                                            uint8_t t1085 = (t1083 < t1084);
                                            if (!t1085) {
                                                goto gm_lb145;
                                            }
                                            {
                                                {
                                                    uint64_t t1086 = F.l86;
                                                    void * t1087 = GM_LD(void *, ((uint8_t *)&F.l85));
                                                    uint64_t t1088 = GM_LD(uint64_t, (((uint8_t *)&F.l85) + 8));
                                                    uint64_t t1089 = F.l86;
                                                    gm_t6evimt84lndq t1090 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t1087) + (uintptr_t)t1089 * 48));
                                                    GM_ST(uint64_t, (uint8_t *)&F.l191 + 8, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&F.l191 + 0), t1086);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l191 + 16), t1090);
                                                }
                                                {
                                                    {
                                                        uint64_t t1091 = GM_LD(uint64_t, ((uint8_t *)&F.l191));
                                                        F.l87 = t1091;
                                                        {
                                                            memmove(((uint8_t *)&F.l88), (((uint8_t *)&F.l191) + 16), 48);
                                                        }
                                                        {
                                                            void * t1092 = F.l0;
                                                            uint64_t t1093 = F.l87;
                                                            gm_tkaapcii86udk t1094 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&F.l79));
                                                            uint64_t t1095 = (uint64_t)t1093;
                                                            gm_tkaapcii86udk t1096;
                                                            gm_f_offset_nkn711s((void *)&t1096, (void *)NULL, cx, NULL, &t1094, t1095);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1082;
                                                            }
                                                            gm_tl874t2atnlh3 t1097 = F.l5;
                                                            gm_t6evimt84lndq t1098 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l88));
                                                            gm_f_store_kejn5q1((void *)&F.l192, (void *)NULL, cx, NULL, t1092, &t1096, &t1098, t1097);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1082;
                                                            }
                                                        }
                                                        uint8_t t1099 = (uint8_t)!((((uint8_t *)&F.l192))[0] != 0);
                                                        if (t1099) {
                                                        } else {
                                                            gm_t39uai1ajk3qv t1100 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l192) + 16));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1100);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb148;
                                                    }
gm_lb149:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 223, 13);
                                                }
gm_lb148:;
                                            }
gm_lb147:;
                                            uint64_t t1101 = F.l86;
                                            uint64_t t1102 = (uint64_t)((uint64_t)t1101 + (uint64_t)((uint64_t)1ULL));
                                            F.l86 = t1102;
                                        }
                                    }
                                    goto gm_ls1103;
gm_ll1082:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb145; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb147; }
                                    }
                                    goto gm_lad;
gm_ls1103:;
gm_lb145:;
                                    {
                                        gm_t6evimt84lndq t1104;
                                        gm_f_unit_value_evae6mr((void *)&t1104, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        memset(&F.l190, 0, sizeof F.l190);
                                        ((uint8_t *)&F.l190)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l190 + 16), t1104);
                                    }
                                    goto gm_lb138;
                                }
gm_lb139:;
                                {
                                    void * t1105 = F.l0;
                                    gm_tl874t2atnlh3 t1106 = F.l5;
                                    gm_b16_8 t1107;
                                    GM_ST(void *, (uint8_t *)&t1107, (void *)(gm_su1oqg46rlg2d));
                                    GM_ST(uintptr_t, (uint8_t *)&t1107 + 8, (uintptr_t)(9));
                                    gm_t39uai1ajk3qv t1108;
                                    gm_f_unsupported_2seq49l((void *)&t1108, t1105, GM_CONV(gm_cseahvg8v7p0vs, t1106), t1107);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1108);
                                    goto gm_fdone;
                                }
                                F.l190 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
gm_lb138:;
                            {
                                memmove(((uint8_t *)&F.l189), ((uint8_t *)&F.l190), 112);
                            }
                            goto gm_lb136;
                        }
gm_lb137:;
                        {
                            void * t1109 = F.l0;
                            gm_tl874t2atnlh3 t1110 = F.l5;
                            gm_b16_8 t1111;
                            GM_ST(void *, (uint8_t *)&t1111, (void *)(gm_su1oqg46rlg2d));
                            GM_ST(uintptr_t, (uint8_t *)&t1111 + 8, (uintptr_t)(9));
                            gm_t39uai1ajk3qv t1112;
                            gm_f_unsupported_2seq49l((void *)&t1112, t1109, GM_CONV(gm_cseahvg8v7p0vs, t1110), t1111);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1112);
                            goto gm_fdone;
                        }
                        F.l189 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb136:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l189), 112);
                    goto gm_lb7;
                }
gm_lb135:;
                {
                    uint8_t t1113 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1114 = (uint8_t)(t1113 == ((uint8_t)9ULL));
                    if (!t1114) {
                        goto gm_lb150;
                    }
                    {
                        gm_t6evimt84lndq t1115 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        memset(&F.l133, 0, sizeof F.l133);
                        ((uint8_t *)&F.l133)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l133 + 16), t1115);
                    }
                    goto gm_lb7;
                }
gm_lb150:;
                {
                    uint8_t t1116 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1117 = (uint8_t)(t1116 == ((uint8_t)10ULL));
                    if (!t1117) {
                        goto gm_lb151;
                    }
                    {
                        {
                            uint8_t t1118 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1119 = (uint8_t)(t1118 == ((uint8_t)7ULL));
                            if (!t1119) {
                                goto gm_lb153;
                            }
                            void * t1120 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                            F.l89 = t1120;
                            void * t1121 = F.l89;
                            memmove(((uint8_t *)&F.l90), ((uint8_t *)t1121), 48);
                            goto gm_lb152;
                        }
gm_lb153:;
                        memmove(((uint8_t *)&F.l90), ((uint8_t *)&F.l10), 48);
                    }
gm_lb152:;
                    {
                        {
                            uint8_t t1122 = GM_LD(uint8_t, (((uint8_t *)&F.l90) + 0));
                            uint8_t t1123 = (uint8_t)(t1122 == ((uint8_t)4ULL));
                            if (!t1123) {
                                goto gm_lb155;
                            }
                            {
                                memmove(((uint8_t *)&F.l91), (((uint8_t *)&F.l90) + 16), 24);
                            }
                            F.l92 = ((uint64_t)1ULL);
                            {
                                void * t1124 = F.l4;
                                gm_t88rcucg1b7uk t1125 = F.l11;
                                gm_f_kind_jcnt4hm((void *)&F.l194, t1124, GM_CONV(gm_csguankko4lmhd, t1125));
                            }
                            {
                                {
                                    {
                                        {
                                            uint8_t t1126 = GM_LD(uint8_t, (((uint8_t *)&F.l194) + 0));
                                            uint8_t t1127 = (uint8_t)(t1126 == ((uint8_t)8ULL));
                                            if (!t1127) {
                                                goto gm_lb159;
                                            }
                                            gm_t88rcucg1b7uk t1128 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l194) + 8) + 4));
                                            F.l93 = t1128;
                                            goto gm_lb158;
                                        }
gm_lb159:;
                                        {
                                            uint8_t t1129 = GM_LD(uint8_t, (((uint8_t *)&F.l194) + 0));
                                            uint8_t t1130 = (uint8_t)(t1129 == ((uint8_t)9ULL));
                                            if (!t1130) {
                                                goto gm_lb160;
                                            }
                                            gm_t88rcucg1b7uk t1131 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l194) + 8) + 4));
                                            F.l93 = t1131;
                                            goto gm_lb158;
                                        }
gm_lb160:;
                                        goto gm_lb157;
                                    }
gm_lb158:;
                                    void * t1132 = F.l0;
                                    void * t1133 = GM_LD(void *, ((uint8_t *)t1132));
                                    gm_t88rcucg1b7uk t1134 = F.l93;
                                    gm_f_layout_a5ovnrm((void *)&F.l195, (void *)NULL, cx, NULL, t1133, t1134);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t1135 = GM_LD(uint64_t, ((uint8_t *)&F.l195));
                                    uint64_t t1136 = (t1135 > ((uint64_t)1ULL) ? t1135 : ((uint64_t)1ULL));
                                    F.l92 = t1136;
                                    goto gm_lb156;
                                }
gm_lb157:;
                                {
                                    goto gm_lb156;
                                }
gm_lb161:;
                                gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 235, 13);
                            }
gm_lb156:;
                            uint64_t t1137 = GM_LD(uint64_t, ((((uint8_t *)&F.l91) + 8) + 8));
                            uint8_t t1138 = (t1137 > ((uint64_t)0ULL));
                            if (t1138) {
                                void * t1139 = GM_LD(void *, (((uint8_t *)&F.l91) + 8));
                                uint64_t t1140 = GM_LD(uint64_t, ((((uint8_t *)&F.l91) + 8) + 8));
                                uint64_t t1141 = GM_LD(uint64_t, ((((uint8_t *)&F.l91) + 8) + 8));
                                uint64_t x1144 = t1141;
                                uint64_t r1142 = (uint64_t)(x1144 - ((uint64_t)1ULL)); bool o1143 = r1142 > x1144;
                                if (o1143) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 239, 56);
                                uint64_t t1145 = r1142;
                                if ((uintptr_t)t1145 >= (uintptr_t)(t1140)) gm_trap_index((uintptr_t)t1145, t1140, gm_srcicq0s9qknrke, 239, 48);
                                uint64_t t1146 = GM_LD(uint64_t, (((uint8_t *)t1139) + (uintptr_t)t1145 * 8));
                                F.l95 = t1146;
                            } else {
                                F.l95 = ((uint64_t)0ULL);
                            }
                            void * t1147 = GM_LD(void *, ((uint8_t *)&F.l91));
                            void * t1148 = t1147;
                            uint64_t t1149 = (uintptr_t)t1148;
                            uint64_t t1150 = (uint64_t)t1149;
                            unsigned __int128 n1151 = (unsigned __int128)((uint64_t)12ULL);
                            if (n1151 >= 64) gm_trap_shift((uint64_t)n1151, "u64", gm_srcicq0s9qknrke, 240, 21);
                            uint64_t r1152 = (uint64_t)((uint64_t)t1150 << (int)n1151);
                            bool o1153 = (uint64_t)(r1152 >> (int)n1151) != t1150;
                            if (o1153) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 240, 21);
                            uint64_t t1154 = r1152;
                            F.l96 = t1154;
                            {
                                void * t1155 = F.l0;
                                uint64_t t1156 = F.l96;
                                uint64_t t1157 = F.l95;
                                uint64_t t1158 = F.l92;
                                uint64_t t1159 = (uint64_t)((uint64_t)t1157 * (uint64_t)t1158);
                                uint64_t t1160 = (uint64_t)((uint64_t)t1156 + (uint64_t)t1159);
                                unsigned __int128 t1161 = (unsigned __int128)t1160;
                                void * t1162 = F.l3;
                                gm_t88rcucg1b7uk t1163 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1162));
                                unsigned __int128 t1164 = gm_f_wrap_bt8r149(t1155, t1161, GM_CONV(gm_csguankko4lmhd, t1163));
                                gm_t6evimt84lndq t1165;
                                GM_ST(uint8_t, (uint8_t *)&t1165 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1165 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1165 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1165 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1165 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1165 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1165 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t1165 + 16), t1164);
                                memset(&F.l193, 0, sizeof F.l193);
                                ((uint8_t *)&F.l193)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l193 + 16), t1165);
                            }
                            goto gm_lb154;
                        }
gm_lb155:;
                        {
                            gm_t6evimt84lndq t1166;
                            GM_ST(uint8_t, (uint8_t *)&t1166 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1166 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t1166 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1166 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1166 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1166 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1166 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t1166 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1166);
                            goto gm_fdone;
                        }
                        F.l193 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb154:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l193), 112);
                    goto gm_lb7;
                }
gm_lb151:;
                {
                    uint8_t t1167 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1168 = (uint8_t)(t1167 == ((uint8_t)14ULL));
                    if (!t1168) {
                        goto gm_lb162;
                    }
                    {
                        {
                            uint8_t t1169 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1170 = (uint8_t)(t1169 == ((uint8_t)0ULL));
                            if (!t1170) {
                                goto gm_lb164;
                            }
                            unsigned __int128 t1171 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                            F.l97 = t1171;
                            unsigned __int128 t1172 = F.l97;
                            uint8_t t1173 = ((t1172 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                            if (t1173) {
                                gm_t6evimt84lndq t1174;
                                memset(&t1174, 0, sizeof t1174);
                                GM_ST(uint8_t, ((uint8_t *)&t1174 + 0), ((uint8_t)6ULL));
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1174);
                                goto gm_fdone;
                            }
                            {
                                gm_trqfvmjtt4sij t1175;
                                gm_f_list_kl0t9m0((void *)&t1175, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l98 = t1175;
                            }
                            void * t1176 = (void *)((uint8_t *)&F.l98);
                            gm_b0_1 t1177 = gm_f_push_7o6oubd((void *)NULL, cx, NULL, t1176, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                gm_t6evimt84lndq t1178;
                                gm_f_unit_value_evae6mr((void *)&t1178, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tjoi8o798ne9k t1179;
                                GM_ST(uint8_t, (uint8_t *)&t1179 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1179 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1179 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1179 + 56, 0);
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&t1179 + 0), t1178);
                                GM_ST(uint8_t, ((uint8_t *)&t1179 + 48), ((uint8_t)1));
                                void * t1180 = gm_f_new_15vqrvd((void *)NULL, cx, NULL, &t1179, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k3jlcpeg8b2)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t1181 = GM_LD(gm_b16_8, ((uint8_t *)&F.l98));
                                gm_b16_8 t1182 = GM_LD(gm_b16_8, ((uint8_t *)&t1181));
                                gm_tkaapcii86udk t1183;
                                GM_ST(void *, ((uint8_t *)&t1183 + 0), t1180);
                                GM_ST(gm_b16_8, ((uint8_t *)&t1183 + 8), t1182);
                                gm_t6evimt84lndq t1184;
                                GM_ST(uint8_t, (uint8_t *)&t1184 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1184 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1184 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1184 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1184 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1184 + 0), ((uint8_t)4ULL));
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1184 + 16), t1183);
                                void * t1185 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t1184, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k12a04tffoc)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6evimt84lndq t1186;
                                memset(&t1186, 0, sizeof t1186);
                                GM_ST(uint8_t, ((uint8_t *)&t1186 + 0), ((uint8_t)7ULL));
                                GM_ST(void *, ((uint8_t *)&t1186 + 16), t1185);
                                memset(&F.l196, 0, sizeof F.l196);
                                ((uint8_t *)&F.l196)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l196 + 16), t1186);
                            }
                            goto gm_lb163;
                        }
gm_lb164:;
                        {
                            void * t1187 = F.l0;
                            gm_tl874t2atnlh3 t1188 = F.l5;
                            gm_b16_8 t1189;
                            GM_ST(void *, (uint8_t *)&t1189, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1189 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1190;
                            gm_f_unsupported_2seq49l((void *)&t1190, t1187, GM_CONV(gm_cseahvg8v7p0vs, t1188), t1189);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1190);
                            goto gm_fdone;
                        }
                        F.l196 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb163:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l196), 112);
                    goto gm_lb7;
                }
gm_lb162:;
                {
                    uint8_t t1191 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1192 = (uint8_t)(t1191 == ((uint8_t)8ULL));
                    if (!t1192) {
                        goto gm_lb165;
                    }
                    {
                        void * t1193 = F.l0;
                        gm_t88rcucg1b7uk t1194 = F.l11;
                        void * t1195 = F.l3;
                        gm_t88rcucg1b7uk t1196 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1195));
                        gm_tl874t2atnlh3 t1197 = F.l5;
                        gm_t6evimt84lndq t1198 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        gm_f_reinterpret_jmr6jts((void *)&F.l133, (void *)NULL, cx, NULL, t1193, &t1198, t1194, t1196, t1197);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb7;
                }
gm_lb165:;
            }
            {
                {
                    uint8_t t1199 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1200 = (uint8_t)(t1199 == ((uint8_t)27ULL));
                    if (!t1200) {
                        goto gm_lb166;
                    }
                    {
                        {
                            uint8_t t1201 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1202 = (uint8_t)(t1201 == ((uint8_t)1ULL));
                            if (!t1202) {
                                goto gm_lb168;
                            }
                            double t1203 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l99 = t1203;
                            {
                                void * t1204 = F.l0;
                                double t1205 = F.l99;
                                double t1206 = (double)(__builtin_sqrt(t1205));
                                void * t1207 = F.l3;
                                gm_t88rcucg1b7uk t1208 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1207));
                                gm_f_round_float_saju9fu((void *)&F.l198, t1204, t1206, GM_CONV(gm_csguankko4lmhd, t1208));
                            }
                            uint8_t t1209 = (uint8_t)!((((uint8_t *)&F.l198))[0] != 0);
                            if (t1209) {
                            } else {
                                gm_t39uai1ajk3qv t1210 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l198) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1210);
                                goto gm_fdone;
                            }
                            {
                                double t1211 = GM_LD(double, (((uint8_t *)&F.l198) + 16));
                                gm_t6evimt84lndq t1212;
                                memset(&t1212, 0, sizeof t1212);
                                GM_ST(uint8_t, ((uint8_t *)&t1212 + 0), ((uint8_t)1ULL));
                                GM_ST(double, ((uint8_t *)&t1212 + 16), t1211);
                                memset(&F.l197, 0, sizeof F.l197);
                                ((uint8_t *)&F.l197)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l197 + 16), t1212);
                            }
                            goto gm_lb167;
                        }
gm_lb168:;
                        {
                            void * t1213 = F.l0;
                            gm_tl874t2atnlh3 t1214 = F.l5;
                            gm_b16_8 t1215;
                            GM_ST(void *, (uint8_t *)&t1215, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1215 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1216;
                            gm_f_unsupported_2seq49l((void *)&t1216, t1213, GM_CONV(gm_cseahvg8v7p0vs, t1214), t1215);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1216);
                            goto gm_fdone;
                        }
                        F.l197 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb167:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l197), 112);
                    goto gm_lb7;
                }
gm_lb166:;
                {
                    {
                        {
                            {
                                uint8_t t1217 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1218 = (uint8_t)(t1217 == ((uint8_t)29ULL));
                                if (!t1218) {
                                    goto gm_lb171;
                                }
                                goto gm_lb170;
                            }
gm_lb171:;
                            {
                                uint8_t t1219 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1220 = (uint8_t)(t1219 == ((uint8_t)30ULL));
                                if (!t1220) {
                                    goto gm_lb172;
                                }
                                goto gm_lb170;
                            }
gm_lb172:;
                            {
                                uint8_t t1221 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1222 = (uint8_t)(t1221 == ((uint8_t)31ULL));
                                if (!t1222) {
                                    goto gm_lb173;
                                }
                                goto gm_lb170;
                            }
gm_lb173:;
                            {
                                uint8_t t1223 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1224 = (uint8_t)(t1223 == ((uint8_t)32ULL));
                                if (!t1224) {
                                    goto gm_lb174;
                                }
                                goto gm_lb170;
                            }
gm_lb174:;
                            {
                                uint8_t t1225 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1226 = (uint8_t)(t1225 == ((uint8_t)35ULL));
                                if (!t1226) {
                                    goto gm_lb175;
                                }
                                goto gm_lb170;
                            }
gm_lb175:;
                            {
                                uint8_t t1227 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1228 = (uint8_t)(t1227 == ((uint8_t)33ULL));
                                if (!t1228) {
                                    goto gm_lb176;
                                }
                                goto gm_lb170;
                            }
gm_lb176:;
                            {
                                uint8_t t1229 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1230 = (uint8_t)(t1229 == ((uint8_t)34ULL));
                                if (!t1230) {
                                    goto gm_lb177;
                                }
                                goto gm_lb170;
                            }
gm_lb177:;
                            goto gm_lb169;
                        }
gm_lb170:;
                        {
                            {
                                {
                                    {
                                        uint8_t t1231 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                        uint8_t t1232 = (uint8_t)(t1231 == ((uint8_t)0ULL));
                                        if (!t1232) {
                                            goto gm_lb179;
                                        }
                                        unsigned __int128 t1233 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                                        F.l100 = t1233;
                                        void * t1234 = F.l0;
                                        gm_t88rcucg1b7uk t1235 = F.l11;
                                        gm_ttovhfee8mf28 t1236 = gm_f_int_info_2r9qb5n(t1234, GM_CONV(gm_csguankko4lmhd, t1235));
                                        F.l101 = t1236;
                                        uint32_t t1237 = GM_LD(uint32_t, (((uint8_t *)&F.l101) + 4));
                                        F.l102 = t1237;
                                        unsigned __int128 t1238 = F.l100;
                                        uint32_t t1239 = F.l102;
                                        unsigned __int128 t1240 = gm_f_mask_gbhl4hp(t1239);
                                        unsigned __int128 t1241 = (unsigned __int128)(t1238 & t1240);
                                        F.l103 = t1241;
                                        gm_closure t1242 = ((gm_closure){(void *)gm_f_bit_058dl43, (void *)&F.h, cx});
                                        F.l104 = t1242;
                                        F.l105 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                        {
                                            {
                                                {
                                                    uint8_t t1243 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1244 = (uint8_t)(t1243 == ((uint8_t)29ULL));
                                                    if (!t1244) {
                                                        goto gm_lb181;
                                                    }
                                                    F.l106 = ((uint32_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint32_t t1246 = F.l106;
                                                            uint32_t t1247 = F.l102;
                                                            uint8_t t1248 = (t1246 < t1247);
                                                            if (!t1248) {
                                                                goto gm_lb182;
                                                            }
                                                            gm_closure t1249 = F.l104;
                                                            uint32_t t1250 = F.l102;
                                                            uint32_t x1253 = t1250;
                                                            uint32_t r1251 = (uint32_t)(x1253 - ((uint32_t)1ULL)); bool o1252 = r1251 > x1253;
                                                            if (o1252) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 267, 45);
                                                            uint32_t t1254 = r1251;
                                                            uint32_t t1255 = F.l106;
                                                            uint32_t x1258 = t1254;
                                                            uint32_t r1256 = (uint32_t)(x1258 - t1255); bool o1257 = r1256 > x1258;
                                                            if (o1257) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 267, 45);
                                                            uint32_t t1259 = r1256;
                                                            gm_closure t1260 = t1249;
                                                            gm_node *ccx1261 = t1260.cx;
                                                            void * t1262 = t1260.code;
                                                            uint8_t t1263;
                                                            if (GM_PTR_TAGGED(t1262)) {
                                                                t1263 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1262))(t1259);
                                                            } else {
                                                                t1263 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1262)(t1260.env, ccx1261, NULL, t1259);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1245;
                                                            }
                                                            uint8_t t1264 = (uint8_t)!t1263;
                                                            if (!t1264) {
                                                                goto gm_lb182;
                                                            }
                                                            {
                                                                uint32_t t1265 = F.l106;
                                                                uint32_t r1266; bool o1267 = __builtin_add_overflow(t1265, ((uint32_t)1ULL), &r1266);
                                                                if (o1267) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 267, 58);
                                                                uint32_t t1268 = r1266;
                                                                F.l106 = t1268;
                                                            }
gm_lb184:;
                                                        }
                                                    }
                                                    goto gm_ls1269;
gm_ll1245:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb182; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb184; }
                                                    }
                                                    goto gm_lad;
gm_ls1269:;
gm_lb182:;
                                                    {
                                                        uint32_t t1270 = F.l106;
                                                        unsigned __int128 t1271 = (unsigned __int128)t1270;
                                                        gm_t6evimt84lndq t1272;
                                                        GM_ST(uint8_t, (uint8_t *)&t1272 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1272 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1272 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1272 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1272 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1272 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1272 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1272 + 16), t1271);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1272);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb181:;
                                                {
                                                    uint8_t t1273 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1274 = (uint8_t)(t1273 == ((uint8_t)30ULL));
                                                    if (!t1274) {
                                                        goto gm_lb185;
                                                    }
                                                    F.l107 = ((uint32_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint32_t t1276 = F.l107;
                                                            uint32_t t1277 = F.l102;
                                                            uint8_t t1278 = (t1276 < t1277);
                                                            if (!t1278) {
                                                                goto gm_lb186;
                                                            }
                                                            gm_closure t1279 = F.l104;
                                                            uint32_t t1280 = F.l107;
                                                            gm_closure t1281 = t1279;
                                                            gm_node *ccx1282 = t1281.cx;
                                                            void * t1283 = t1281.code;
                                                            uint8_t t1284;
                                                            if (GM_PTR_TAGGED(t1283)) {
                                                                t1284 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1283))(t1280);
                                                            } else {
                                                                t1284 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1283)(t1281.env, ccx1282, NULL, t1280);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1275;
                                                            }
                                                            uint8_t t1285 = (uint8_t)!t1284;
                                                            if (!t1285) {
                                                                goto gm_lb186;
                                                            }
                                                            {
                                                                uint32_t t1286 = F.l107;
                                                                uint32_t r1287; bool o1288 = __builtin_add_overflow(t1286, ((uint32_t)1ULL), &r1287);
                                                                if (o1288) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 272, 50);
                                                                uint32_t t1289 = r1287;
                                                                F.l107 = t1289;
                                                            }
gm_lb188:;
                                                        }
                                                    }
                                                    goto gm_ls1290;
gm_ll1275:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb186; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb188; }
                                                    }
                                                    goto gm_lad;
gm_ls1290:;
gm_lb186:;
                                                    {
                                                        uint32_t t1291 = F.l107;
                                                        unsigned __int128 t1292 = (unsigned __int128)t1291;
                                                        gm_t6evimt84lndq t1293;
                                                        GM_ST(uint8_t, (uint8_t *)&t1293 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1293 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1293 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1293 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1293 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1293 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1293 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1293 + 16), t1292);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1293);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb185:;
                                                {
                                                    uint8_t t1294 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1295 = (uint8_t)(t1294 == ((uint8_t)31ULL));
                                                    if (!t1295) {
                                                        goto gm_lb189;
                                                    }
                                                    F.l108 = ((uint32_t)0ULL);
                                                    F.l110 = ((uint32_t)0ULL);
                                                    uint32_t t1296 = F.l102;
                                                    F.l109 = t1296;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1298 = F.l110;
                                                            uint32_t t1299 = F.l109;
                                                            uint8_t t1300 = (t1298 < t1299);
                                                            if (!t1300) {
                                                                goto gm_lb190;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1301 = F.l110;
                                                                        F.l111 = t1301;
                                                                        gm_closure t1302 = F.l104;
                                                                        uint32_t t1303 = F.l111;
                                                                        gm_closure t1304 = t1302;
                                                                        gm_node *ccx1305 = t1304.cx;
                                                                        void * t1306 = t1304.code;
                                                                        uint8_t t1307;
                                                                        if (GM_PTR_TAGGED(t1306)) {
                                                                            t1307 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1306))(t1303);
                                                                        } else {
                                                                            t1307 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1306)(t1304.env, ccx1305, NULL, t1303);
                                                                        }
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll1297;
                                                                        }
                                                                        if (t1307) {
                                                                            uint32_t t1308 = F.l108;
                                                                            uint32_t r1309; bool o1310 = __builtin_add_overflow(t1308, ((uint32_t)1ULL), &r1309);
                                                                            if (o1310) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 278, 37);
                                                                            uint32_t t1311 = r1309;
                                                                            F.l108 = t1311;
                                                                        }
                                                                        goto gm_lb193;
                                                                    }
gm_lb194:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 277, 21);
                                                                }
gm_lb193:;
                                                            }
gm_lb192:;
                                                            uint32_t t1312 = F.l110;
                                                            uint32_t t1313 = (uint32_t)((uint32_t)t1312 + (uint32_t)((uint32_t)1ULL));
                                                            F.l110 = t1313;
                                                        }
                                                    }
                                                    goto gm_ls1314;
gm_ll1297:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb190; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb192; }
                                                    }
                                                    goto gm_lad;
gm_ls1314:;
gm_lb190:;
                                                    {
                                                        uint32_t t1315 = F.l108;
                                                        unsigned __int128 t1316 = (unsigned __int128)t1315;
                                                        gm_t6evimt84lndq t1317;
                                                        GM_ST(uint8_t, (uint8_t *)&t1317 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1317 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1317 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1317 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1317 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1317 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1317 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1317 + 16), t1316);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1317);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb189:;
                                                {
                                                    uint8_t t1318 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1319 = (uint8_t)(t1318 == ((uint8_t)32ULL));
                                                    if (!t1319) {
                                                        goto gm_lb195;
                                                    }
                                                    uint32_t t1320 = F.l102;
                                                    if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 283, 24);
                                                    uint32_t t1321 = (uint32_t)(t1320 % ((uint32_t)8ULL));
                                                    uint8_t t1322 = (!(t1321 == ((uint32_t)0ULL)));
                                                    if (t1322) {
                                                        void * t1323 = F.l0;
                                                        gm_tl874t2atnlh3 t1324 = F.l5;
                                                        uint32_t t1325 = F.l102;
                                                        gm_t88rcucg1b7uk t1326;
                                                        GM_ST(uint32_t, ((uint8_t *)&t1326 + 0), t1325);
                                                        gm_b16_8 t1327 = gm_f_format_ven7kt5((void *)NULL, cx, NULL, t1326);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t1328 = GM_LD(gm_b16_8, ((uint8_t *)&t1327));
                                                        gm_t39uai1ajk3qv t1329;
                                                        gm_f_trap_jftbss6((void *)&t1329, (void *)NULL, cx, NULL, t1323, t1324, t1328);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1329);
                                                        goto gm_fdone;
                                                    }
                                                    F.l113 = ((uint32_t)0ULL);
                                                    uint32_t t1330 = F.l102;
                                                    if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 284, 33);
                                                    uint32_t t1331 = (uint32_t)(t1330 / ((uint32_t)8ULL));
                                                    F.l112 = t1331;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1333 = F.l113;
                                                            uint32_t t1334 = F.l112;
                                                            uint8_t t1335 = (t1333 < t1334);
                                                            if (!t1335) {
                                                                goto gm_lb196;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1336 = F.l113;
                                                                        F.l114 = t1336;
                                                                        unsigned __int128 t1337 = F.l105;
                                                                        unsigned __int128 t1338 = F.l103;
                                                                        uint32_t t1339 = F.l114;
                                                                        uint32_t r1340; bool o1341 = __builtin_mul_overflow(t1339, ((uint32_t)8ULL), &r1340);
                                                                        if (o1341) gm_trap("integer overflow in `*`", gm_srcicq0s9qknrke, 284, 58);
                                                                        uint32_t t1342 = r1340;
                                                                        unsigned __int128 t1343 = (unsigned __int128)t1342;
                                                                        unsigned __int128 n1344 = (unsigned __int128)t1343;
                                                                        if (n1344 >= 128) gm_trap_shift((uint64_t)n1344, "u128", gm_srcicq0s9qknrke, 284, 48);
                                                                        unsigned __int128 t1345 = (unsigned __int128)(t1338 >> (int)n1344);
                                                                        unsigned __int128 t1346 = (unsigned __int128)(t1345 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 255ULL)));
                                                                        uint32_t t1347 = F.l102;
                                                                        if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 284, 83);
                                                                        uint32_t t1348 = (uint32_t)(t1347 / ((uint32_t)8ULL));
                                                                        uint32_t x1351 = t1348;
                                                                        uint32_t r1349 = (uint32_t)(x1351 - ((uint32_t)1ULL)); bool o1350 = r1349 > x1351;
                                                                        if (o1350) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 284, 83);
                                                                        uint32_t t1352 = r1349;
                                                                        uint32_t t1353 = F.l114;
                                                                        uint32_t x1356 = t1352;
                                                                        uint32_t r1354 = (uint32_t)(x1356 - t1353); bool o1355 = r1354 > x1356;
                                                                        if (o1355) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 284, 83);
                                                                        uint32_t t1357 = r1354;
                                                                        uint32_t r1358; bool o1359 = __builtin_mul_overflow(t1357, ((uint32_t)8ULL), &r1358);
                                                                        if (o1359) gm_trap("integer overflow in `*`", gm_srcicq0s9qknrke, 284, 82);
                                                                        uint32_t t1360 = r1358;
                                                                        unsigned __int128 t1361 = (unsigned __int128)t1360;
                                                                        unsigned __int128 n1362 = (unsigned __int128)t1361;
                                                                        if (n1362 >= 128) gm_trap_shift((uint64_t)n1362, "u128", gm_srcicq0s9qknrke, 284, 46);
                                                                        unsigned __int128 r1363 = (unsigned __int128)((unsigned __int128)t1346 << (int)n1362);
                                                                        bool o1364 = (unsigned __int128)(r1363 >> (int)n1362) != t1346;
                                                                        if (o1364) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 284, 46);
                                                                        unsigned __int128 t1365 = r1363;
                                                                        unsigned __int128 t1366 = (unsigned __int128)(t1337 | t1365);
                                                                        F.l105 = t1366;
                                                                        goto gm_lb199;
                                                                    }
gm_lb200:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 284, 21);
                                                                }
gm_lb199:;
                                                            }
gm_lb198:;
                                                            uint32_t t1367 = F.l113;
                                                            uint32_t t1368 = (uint32_t)((uint32_t)t1367 + (uint32_t)((uint32_t)1ULL));
                                                            F.l113 = t1368;
                                                        }
                                                    }
gm_lb196:;
                                                    goto gm_lb180;
                                                }
gm_lb195:;
                                                {
                                                    uint8_t t1369 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1370 = (uint8_t)(t1369 == ((uint8_t)35ULL));
                                                    if (!t1370) {
                                                        goto gm_lb201;
                                                    }
                                                    F.l116 = ((uint32_t)0ULL);
                                                    uint32_t t1371 = F.l102;
                                                    F.l115 = t1371;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1373 = F.l116;
                                                            uint32_t t1374 = F.l115;
                                                            uint8_t t1375 = (t1373 < t1374);
                                                            if (!t1375) {
                                                                goto gm_lb202;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1376 = F.l116;
                                                                        F.l117 = t1376;
                                                                        gm_closure t1377 = F.l104;
                                                                        uint32_t t1378 = F.l117;
                                                                        gm_closure t1379 = t1377;
                                                                        gm_node *ccx1380 = t1379.cx;
                                                                        void * t1381 = t1379.code;
                                                                        uint8_t t1382;
                                                                        if (GM_PTR_TAGGED(t1381)) {
                                                                            t1382 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1381))(t1378);
                                                                        } else {
                                                                            t1382 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1381)(t1379.env, ccx1380, NULL, t1378);
                                                                        }
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll1372;
                                                                        }
                                                                        if (t1382) {
                                                                            unsigned __int128 t1383 = F.l105;
                                                                            uint32_t t1384 = F.l102;
                                                                            uint32_t x1387 = t1384;
                                                                            uint32_t r1385 = (uint32_t)(x1387 - ((uint32_t)1ULL)); bool o1386 = r1385 > x1387;
                                                                            if (o1386) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 287, 54);
                                                                            uint32_t t1388 = r1385;
                                                                            uint32_t t1389 = F.l117;
                                                                            uint32_t x1392 = t1388;
                                                                            uint32_t r1390 = (uint32_t)(x1392 - t1389); bool o1391 = r1390 > x1392;
                                                                            if (o1391) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 287, 54);
                                                                            uint32_t t1393 = r1390;
                                                                            unsigned __int128 t1394 = (unsigned __int128)t1393;
                                                                            unsigned __int128 n1395 = (unsigned __int128)t1394;
                                                                            if (n1395 >= 128) gm_trap_shift((uint64_t)n1395, "u128", gm_srcicq0s9qknrke, 287, 38);
                                                                            unsigned __int128 r1396 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n1395);
                                                                            bool o1397 = (unsigned __int128)(r1396 >> (int)n1395) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                                            if (o1397) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 287, 38);
                                                                            unsigned __int128 t1398 = r1396;
                                                                            unsigned __int128 t1399 = (unsigned __int128)(t1383 | t1398);
                                                                            F.l105 = t1399;
                                                                        }
                                                                        goto gm_lb205;
                                                                    }
gm_lb206:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 286, 32);
                                                                }
gm_lb205:;
                                                            }
gm_lb204:;
                                                            uint32_t t1400 = F.l116;
                                                            uint32_t t1401 = (uint32_t)((uint32_t)t1400 + (uint32_t)((uint32_t)1ULL));
                                                            F.l116 = t1401;
                                                        }
                                                    }
                                                    goto gm_ls1402;
gm_ll1372:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb202; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb204; }
                                                    }
                                                    goto gm_lad;
gm_ls1402:;
gm_lb202:;
                                                    goto gm_lb180;
                                                }
gm_lb201:;
                                                {
                                                    {
                                                        {
                                                            void * t1403 = GM_LD(void *, ((uint8_t *)&F.l9));
                                                            uint64_t t1404 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1404)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1404, gm_srcicq0s9qknrke, 290, 41);
                                                            uint8_t t1405 = GM_LD(uint8_t, ((((uint8_t *)t1403) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                                            uint8_t t1406 = (uint8_t)(t1405 == ((uint8_t)0ULL));
                                                            if (!t1406) {
                                                                goto gm_lb209;
                                                            }
                                                            unsigned __int128 t1407 = GM_LD(unsigned __int128, ((((uint8_t *)t1403) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                                                            F.l118 = t1407;
                                                            {
                                                                void * t1408 = F.l0;
                                                                unsigned __int128 t1409 = F.l118;
                                                                void * t1410 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t1411 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1411)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1411, gm_srcicq0s9qknrke, 291, 53);
                                                                gm_t88rcucg1b7uk t1412 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1410) + (uintptr_t)((uint64_t)1ULL) * 88));
                                                                gm_f_big_of_1cq0qao((void *)&F.l119, (void *)NULL, cx, NULL, t1408, t1409, t1412);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            F.l120 = ((uint32_t)0ULL);
                                                            {
                                                                uint8_t t1413 = gm_f_is_negative_k87pp3n(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l119)));
                                                                uint8_t t1414 = (uint8_t)!t1413;
                                                                if (t1414) {
                                                                    {
                                                                        uint32_t t1415 = F.l102;
                                                                        uint64_t t1416 = (uint64_t)t1415;
                                                                        gm_tbil905j7kv47 t1417 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l119));
                                                                        gm_tbil905j7kv47 t1418;
                                                                        gm_f_from_u64_ud13q5v((void *)&t1418, (void *)NULL, cx, NULL, t1416);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tbil905j7kv47 t1419;
                                                                        gm_f_rem_ib4l1vl((void *)&t1419, (void *)NULL, cx, NULL, &t1417, &t1418);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tf5srh4mp4b3i t1420 = gm_f_to_u64_m01t1da(&t1419);
                                                                        F.l201 = t1420;
                                                                    }
                                                                    uint8_t t1421 = (uint8_t)((((uint8_t *)&F.l201))[8] != 0);
                                                                    if (t1421) {
                                                                        uint64_t t1422 = GM_LD(uint64_t, ((uint8_t *)&F.l201));
                                                                        F.l200 = t1422;
                                                                    } else {
                                                                        F.l200 = ((uint64_t)0ULL);
                                                                    }
                                                                    uint64_t t1423 = F.l200;
                                                                    uint32_t t1424 = (uint32_t)t1423;
                                                                    F.l120 = t1424;
                                                                }
                                                            }
                                                            gm_t15hmfia7l7vj t1425 = F.l1;
                                                            uint8_t t1426 = GM_LD(uint8_t, (((uint8_t *)&t1425) + 0));
                                                            uint8_t t1427 = (uint8_t)((t1426 == ((uint8_t)34ULL)));
                                                            gm_t15hmfia7l7vj t1428;
                                                            GM_ST(uint8_t, (uint8_t *)&t1428 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t1428 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t1428 + 4, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t1428 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t1428 + 0), ((uint8_t)34ULL));
                                                            if (t1427) {
                                                                uint32_t t1429 = F.l102;
                                                                uint32_t t1430 = F.l120;
                                                                uint32_t x1433 = t1429;
                                                                uint32_t r1431 = (uint32_t)(x1433 - t1430); bool o1432 = r1431 > x1433;
                                                                if (o1432) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 294, 43);
                                                                uint32_t t1434 = r1431;
                                                                uint32_t t1435 = F.l102;
                                                                if (t1435 == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 294, 42);
                                                                uint32_t t1436 = (uint32_t)(t1434 % t1435);
                                                                F.l120 = t1436;
                                                            }
                                                            F.l122 = ((uint32_t)0ULL);
                                                            uint32_t t1437 = F.l102;
                                                            F.l121 = t1437;
                                                            {
                                                                for (;;) {
                                                                    uint32_t t1439 = F.l122;
                                                                    uint32_t t1440 = F.l121;
                                                                    uint8_t t1441 = (t1439 < t1440);
                                                                    if (!t1441) {
                                                                        goto gm_lb210;
                                                                    }
                                                                    {
                                                                        {
                                                                            {
                                                                                uint32_t t1442 = F.l122;
                                                                                F.l123 = t1442;
                                                                                gm_closure t1443 = F.l104;
                                                                                uint32_t t1444 = F.l123;
                                                                                gm_closure t1445 = t1443;
                                                                                gm_node *ccx1446 = t1445.cx;
                                                                                void * t1447 = t1445.code;
                                                                                uint8_t t1448;
                                                                                if (GM_PTR_TAGGED(t1447)) {
                                                                                    t1448 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1447))(t1444);
                                                                                } else {
                                                                                    t1448 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1447)(t1445.env, ccx1446, NULL, t1444);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll1438;
                                                                                }
                                                                                if (t1448) {
                                                                                    unsigned __int128 t1449 = F.l105;
                                                                                    uint32_t t1450 = F.l123;
                                                                                    uint32_t t1451 = F.l120;
                                                                                    uint32_t r1452; bool o1453 = __builtin_add_overflow(t1450, t1451, &r1452);
                                                                                    if (o1453) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 297, 59);
                                                                                    uint32_t t1454 = r1452;
                                                                                    uint32_t t1455 = F.l102;
                                                                                    if (t1455 == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 297, 58);
                                                                                    uint32_t t1456 = (uint32_t)(t1454 % t1455);
                                                                                    unsigned __int128 t1457 = (unsigned __int128)t1456;
                                                                                    unsigned __int128 n1458 = (unsigned __int128)t1457;
                                                                                    if (n1458 >= 128) gm_trap_shift((uint64_t)n1458, "u128", gm_srcicq0s9qknrke, 297, 42);
                                                                                    unsigned __int128 r1459 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n1458);
                                                                                    bool o1460 = (unsigned __int128)(r1459 >> (int)n1458) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                                                    if (o1460) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 297, 42);
                                                                                    unsigned __int128 t1461 = r1459;
                                                                                    unsigned __int128 t1462 = (unsigned __int128)(t1449 | t1461);
                                                                                    F.l105 = t1462;
                                                                                }
                                                                                goto gm_lb213;
                                                                            }
gm_lb214:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 296, 21);
                                                                        }
gm_lb213:;
                                                                    }
gm_lb212:;
                                                                    uint32_t t1463 = F.l122;
                                                                    uint32_t t1464 = (uint32_t)((uint32_t)t1463 + (uint32_t)((uint32_t)1ULL));
                                                                    F.l122 = t1464;
                                                                }
                                                            }
                                                            goto gm_ls1465;
gm_ll1438:;
                                                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                            if (gm_unw.kind == GM_BREAK) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb210; }
                                                            if (gm_unw.kind == GM_CONTINUE) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb212; }
                                                            }
                                                            goto gm_lad;
gm_ls1465:;
gm_lb210:;
                                                            goto gm_lb208;
                                                        }
gm_lb209:;
                                                        {
                                                            void * t1466 = F.l0;
                                                            gm_tl874t2atnlh3 t1467 = F.l5;
                                                            gm_b16_8 t1468;
                                                            GM_ST(void *, (uint8_t *)&t1468, (void *)(gm_sv7lsha1e0i8r));
                                                            GM_ST(uintptr_t, (uint8_t *)&t1468 + 8, (uintptr_t)(12));
                                                            gm_t39uai1ajk3qv t1469;
                                                            gm_f_unsupported_2seq49l((void *)&t1469, t1466, GM_CONV(gm_cseahvg8v7p0vs, t1467), t1468);
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1469);
                                                            goto gm_fdone;
                                                        }
                                                    }
gm_lb208:;
                                                    goto gm_lb180;
                                                }
gm_lb207:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 264, 13);
                                            }
                                        }
gm_lb180:;
                                        void * t1470 = F.l0;
                                        unsigned __int128 t1471 = F.l105;
                                        gm_t88rcucg1b7uk t1472 = F.l11;
                                        unsigned __int128 t1473 = gm_f_wrap_bt8r149(t1470, t1471, GM_CONV(gm_csguankko4lmhd, t1472));
                                        gm_t6evimt84lndq t1474;
                                        GM_ST(uint8_t, (uint8_t *)&t1474 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t1474 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t1474 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1474 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1474 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1474 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t1474 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t1474 + 16), t1473);
                                        memset(&F.l199, 0, sizeof F.l199);
                                        ((uint8_t *)&F.l199)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l199 + 16), t1474);
                                        goto gm_lb178;
                                    }
                                }
gm_lb179:;
                                void * t1475 = F.l0;
                                gm_tl874t2atnlh3 t1476 = F.l5;
                                gm_b16_8 t1477;
                                GM_ST(void *, (uint8_t *)&t1477, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t1477 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t1478;
                                gm_f_unsupported_2seq49l((void *)&t1478, t1475, GM_CONV(gm_cseahvg8v7p0vs, t1476), t1477);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1478);
                                goto gm_fdone;
                                F.l199 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
                        }
gm_lb178:;
                        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l199), 112);
                        goto gm_lb7;
                    }
                }
gm_lb169:;
                {
                    uint8_t t1479 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1480 = (uint8_t)(t1479 == ((uint8_t)66ULL));
                    if (!t1480) {
                        goto gm_lb215;
                    }
                    {
                        {
                            void * t1481 = GM_LD(void *, ((uint8_t *)&F.l9));
                            uint64_t t1482 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1482)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1482, gm_srcicq0s9qknrke, 304, 26);
                            uint8_t t1483 = GM_LD(uint8_t, ((((uint8_t *)t1481) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                            uint8_t t1484 = (uint8_t)(t1483 == ((uint8_t)0ULL));
                            if (!t1484) {
                                goto gm_lb217;
                            }
                            unsigned __int128 t1485 = GM_LD(unsigned __int128, ((((uint8_t *)t1481) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                            F.l124 = t1485;
                            unsigned __int128 t1486 = F.l124;
                            uint64_t t1487 = (uint64_t)t1486;
                            uint64_t t1488 = (uint64_t)(((uint64_t)14695981039346656037ULL) ^ t1487);
                            F.l125 = t1488;
                            {
                                void * t1489 = F.l0;
                                gm_t88rcucg1b7uk t1490 = F.l11;
                                void * t1491 = (void *)((uint8_t *)&F.l125);
                                gm_tl874t2atnlh3 t1492 = F.l5;
                                gm_t6evimt84lndq t1493 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                gm_f_hash_value_j2e3sqh((void *)&F.l203, (void *)NULL, cx, NULL, t1489, &t1493, t1490, t1491, t1492);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t1494 = (uint8_t)!((((uint8_t *)&F.l203))[0] != 0);
                            if (t1494) {
                            } else {
                                gm_t39uai1ajk3qv t1495 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l203) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1495);
                                goto gm_fdone;
                            }
                            {
                                uint64_t t1496 = F.l125;
                                unsigned __int128 t1497 = (unsigned __int128)t1496;
                                gm_t6evimt84lndq t1498;
                                GM_ST(uint8_t, (uint8_t *)&t1498 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1498 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1498 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1498 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1498 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1498 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1498 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t1498 + 16), t1497);
                                memset(&F.l202, 0, sizeof F.l202);
                                ((uint8_t *)&F.l202)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l202 + 16), t1498);
                            }
                            goto gm_lb216;
                        }
gm_lb217:;
                        {
                            void * t1499 = F.l0;
                            gm_tl874t2atnlh3 t1500 = F.l5;
                            gm_b16_8 t1501;
                            GM_ST(void *, (uint8_t *)&t1501, (void *)(gm_srffcdgl461h6));
                            GM_ST(uintptr_t, (uint8_t *)&t1501 + 8, (uintptr_t)(14));
                            gm_t39uai1ajk3qv t1502;
                            gm_f_unsupported_2seq49l((void *)&t1502, t1499, GM_CONV(gm_cseahvg8v7p0vs, t1500), t1501);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1502);
                            goto gm_fdone;
                        }
                        F.l202 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb216:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l202), 112);
                    goto gm_lb7;
                }
gm_lb215:;
                {
                    gm_t15hmfia7l7vj t1503 = F.l1;
                    F.l126 = t1503;
                    {
                        void * t1504 = F.l0;
                        gm_tl874t2atnlh3 t1505 = F.l5;
                        gm_t15hmfia7l7vj t1506 = F.l126;
                        gm_t9qn66h8f0ski t1507;
                        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t1507 + 0), t1506);
                        gm_b16_8 t1508 = gm_f_format_o6d0gj1((void *)NULL, cx, NULL, t1507);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t1509 = GM_LD(gm_b16_8, ((uint8_t *)&t1508));
                        gm_t39uai1ajk3qv t1510;
                        gm_f_unsupported_2seq49l((void *)&t1510, t1504, GM_CONV(gm_cseahvg8v7p0vs, t1505), t1509);
                        GM_ST(uint8_t, (uint8_t *)&F.l133 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l133 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l133 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l133 + 8, 0);
                        ((uint8_t *)&F.l133)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l133 + 16), t1510);
                    }
                    goto gm_lb7;
                }
gm_lb218:;
                gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 24, 5);
            }
        }
gm_lb7:;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l133), 112);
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
__attribute__((aligned(4))) void gm_f_builtin_psq6ql3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t15hmfia7l7vj a1, gm_b16_8 a2, void * a3) {
    struct gm_fr_builtin_psq6ql3 F;
    GM_STACK_CHECK(&F, 17869u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    F.l2 = a2;
    F.l3 = a3;
    switch (gm_c_builtin_psq6ql3_sso7d0d_220(&F, env, cx, inst, gm_out)) {
    case 1:
        goto gm_lad;
    case 2:
        goto gm_fdone;
    }
    {
        {
            switch (gm_c_builtin_psq6ql3_sso7d0d_293(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
            switch (gm_c_builtin_psq6ql3_sso7d0d_580(&F, env, cx, inst, gm_out)) {
            case 1:
                goto gm_lad;
            case 2:
                goto gm_fdone;
            case 3:
                goto gm_lb7;
            }
            {
                {
                    uint8_t t900 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t901 = (uint8_t)(t900 == ((uint8_t)25ULL));
                    if (!t901) {
                        goto gm_lb103;
                    }
                    {
                        {
                            uint8_t t902 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t903 = (uint8_t)(t902 == ((uint8_t)1ULL));
                            if (!t903) {
                                goto gm_lb105;
                            }
                            double t904 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l63 = t904;
                            {
                                double t905 = F.l63;
                                double t906 = F.l63;
                                double t907 = (t905 - t906);
                                uint8_t t908 = ((t907 == ((double)0e0)));
                                gm_t6evimt84lndq t909;
                                memset(&t909, 0, sizeof t909);
                                GM_ST(uint8_t, ((uint8_t *)&t909 + 0), ((uint8_t)2ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t909 + 16), t908);
                                memset(&F.l181, 0, sizeof F.l181);
                                ((uint8_t *)&F.l181)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l181 + 16), t909);
                            }
                            goto gm_lb104;
                        }
gm_lb105:;
                        {
                            void * t910 = F.l0;
                            gm_tl874t2atnlh3 t911 = F.l5;
                            gm_b16_8 t912;
                            GM_ST(void *, (uint8_t *)&t912, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t912 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t913;
                            gm_f_unsupported_2seq49l((void *)&t913, t910, GM_CONV(gm_cseahvg8v7p0vs, t911), t912);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t913);
                            goto gm_fdone;
                        }
                        F.l181 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb104:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l181), 112);
                    goto gm_lb7;
                }
gm_lb103:;
                {
                    uint8_t t914 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t915 = (uint8_t)(t914 == ((uint8_t)26ULL));
                    if (!t915) {
                        goto gm_lb106;
                    }
                    {
                        {
                            uint8_t t916 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t917 = (uint8_t)(t916 == ((uint8_t)1ULL));
                            if (!t917) {
                                goto gm_lb108;
                            }
                            double t918 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l64 = t918;
                            {
                                double t919 = F.l64;
                                uint64_t t920;
                                memset(&t920, 0, sizeof t920); memcpy(&t920, ((uint8_t *)&t919), sizeof t920 < 8 ? sizeof t920 : 8);
                                unsigned __int128 n921 = (unsigned __int128)((uint64_t)63ULL);
                                if (n921 >= 64) gm_trap_shift((uint64_t)n921, "u64", gm_srcicq0s9qknrke, 177, 19);
                                uint64_t t922 = (uint64_t)(t920 >> (int)n921);
                                uint8_t t923 = ((t922 == ((uint64_t)1ULL)));
                                gm_t6evimt84lndq t924;
                                memset(&t924, 0, sizeof t924);
                                GM_ST(uint8_t, ((uint8_t *)&t924 + 0), ((uint8_t)2ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t924 + 16), t923);
                                memset(&F.l182, 0, sizeof F.l182);
                                ((uint8_t *)&F.l182)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l182 + 16), t924);
                            }
                            goto gm_lb107;
                        }
gm_lb108:;
                        {
                            void * t925 = F.l0;
                            gm_tl874t2atnlh3 t926 = F.l5;
                            gm_b16_8 t927;
                            GM_ST(void *, (uint8_t *)&t927, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t927 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t928;
                            gm_f_unsupported_2seq49l((void *)&t928, t925, GM_CONV(gm_cseahvg8v7p0vs, t926), t927);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t928);
                            goto gm_fdone;
                        }
                        F.l182 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb107:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l182), 112);
                    goto gm_lb7;
                }
gm_lb106:;
                {
                    uint8_t t929 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t930 = (uint8_t)(t929 == ((uint8_t)15ULL));
                    if (!t930) {
                        goto gm_lb109;
                    }
                    {
                        {
                            uint8_t t931 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t932 = (uint8_t)(t931 == ((uint8_t)10ULL));
                            if (!t932) {
                                goto gm_lb111;
                            }
                            uint32_t t933 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 16));
                            F.l65 = t933;
                            {
                                void * t934 = F.l0;
                                gm_t88rcucg1b7uk t935 = F.l11;
                                uint32_t t936 = F.l65;
                                gm_f_variant_tag_4pbamin((void *)&F.l184, t934, GM_CONV(gm_csguankko4lmhd, t935), t936);
                            }
                            uint8_t t937 = (uint8_t)((((uint8_t *)&F.l184))[48] != 0);
                            if (t937) {
                                memmove(((uint8_t *)&F.l66), ((uint8_t *)&F.l184), 48);
                            } else {
                                void * t938 = F.l0;
                                gm_tl874t2atnlh3 t939 = F.l5;
                                gm_b16_8 t940;
                                GM_ST(void *, (uint8_t *)&t940, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t940 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t941;
                                gm_f_unsupported_2seq49l((void *)&t941, t938, GM_CONV(gm_cseahvg8v7p0vs, t939), t940);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t941);
                                goto gm_fdone;
                            }
                            {
                                void * t942 = F.l0;
                                unsigned __int128 t943 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l66)));
                                void * t944 = F.l3;
                                gm_t88rcucg1b7uk t945 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t944));
                                unsigned __int128 t946 = gm_f_wrap_bt8r149(t942, t943, GM_CONV(gm_csguankko4lmhd, t945));
                                gm_t6evimt84lndq t947;
                                GM_ST(uint8_t, (uint8_t *)&t947 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t947 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t947 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t947 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t947 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t947 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t947 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t947 + 16), t946);
                                memset(&F.l183, 0, sizeof F.l183);
                                ((uint8_t *)&F.l183)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l183 + 16), t947);
                            }
                            goto gm_lb110;
                        }
gm_lb111:;
                        {
                            void * t948 = F.l0;
                            gm_tl874t2atnlh3 t949 = F.l5;
                            gm_b16_8 t950;
                            GM_ST(void *, (uint8_t *)&t950, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t950 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t951;
                            gm_f_unsupported_2seq49l((void *)&t951, t948, GM_CONV(gm_cseahvg8v7p0vs, t949), t950);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t951);
                            goto gm_fdone;
                        }
                        F.l183 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb110:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l183), 112);
                    goto gm_lb7;
                }
gm_lb109:;
                {
                    {
                        {
                            uint8_t t952 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t953 = (uint8_t)(t952 == ((uint8_t)37ULL));
                            if (!t953) {
                                goto gm_lb114;
                            }
                            goto gm_lb113;
                        }
gm_lb114:;
                        {
                            uint8_t t954 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t955 = (uint8_t)(t954 == ((uint8_t)38ULL));
                            if (!t955) {
                                goto gm_lb115;
                            }
                            goto gm_lb113;
                        }
gm_lb115:;
                        {
                            uint8_t t956 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t957 = (uint8_t)(t956 == ((uint8_t)39ULL));
                            if (!t957) {
                                goto gm_lb116;
                            }
                            goto gm_lb113;
                        }
gm_lb116:;
                        {
                            uint8_t t958 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t959 = (uint8_t)(t958 == ((uint8_t)40ULL));
                            if (!t959) {
                                goto gm_lb117;
                            }
                            goto gm_lb113;
                        }
gm_lb117:;
                        goto gm_lb112;
                    }
gm_lb113:;
                    F.l67 = ((uint64_t)0ULL);
                    {
                        memset(&F.l68, 0, sizeof F.l68);
                    }
                    {
                        {
                            uint8_t t960 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t961 = (uint8_t)(t960 == ((uint8_t)3ULL));
                            if (!t961) {
                                goto gm_lb119;
                            }
                            void * t962 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                            F.l69 = t962;
                            void * t963 = F.l69;
                            uint64_t t964 = GM_LD(uint64_t, (((uint8_t *)t963) + 8));
                            uint64_t t965 = (uint64_t)t964;
                            F.l67 = t965;
                            goto gm_lb118;
                        }
gm_lb119:;
                        {
                            uint8_t t966 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t967 = (uint8_t)(t966 == ((uint8_t)5ULL));
                            if (!t967) {
                                goto gm_lb120;
                            }
                            {
                                memmove(((uint8_t *)&F.l70), (((uint8_t *)&F.l10) + 16), 32);
                            }
                            uint64_t t968 = GM_LD(uint64_t, (((uint8_t *)&F.l70) + 24));
                            F.l67 = t968;
                            {
                                gm_tkaapcii86udk t969 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&F.l70));
                                GM_ST(uint8_t, (uint8_t *)&F.l68 + 25, 0);
                                GM_ST(uint16_t, (uint8_t *)&F.l68 + 26, 0);
                                GM_ST(uint32_t, (uint8_t *)&F.l68 + 28, 0);
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&F.l68), t969);
                                ((uint8_t *)&F.l68)[24] = 1;
                            }
                            goto gm_lb118;
                        }
gm_lb120:;
                        {
                            void * t970 = F.l0;
                            gm_tl874t2atnlh3 t971 = F.l5;
                            gm_b16_8 t972;
                            GM_ST(void *, (uint8_t *)&t972, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t972 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t973;
                            gm_f_unsupported_2seq49l((void *)&t973, t970, GM_CONV(gm_cseahvg8v7p0vs, t971), t972);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t973);
                            goto gm_fdone;
                        }
gm_lb121:;
                        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 187, 13);
                    }
gm_lb118:;
                    {
                        {
                            uint8_t t974 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t975 = (uint8_t)(t974 == ((uint8_t)39ULL));
                            if (!t975) {
                                goto gm_lb123;
                            }
                            F.l72 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                            goto gm_lb122;
                        }
gm_lb123:;
                        {
                            uint8_t t976 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                            uint8_t t977 = (uint8_t)(t976 == ((uint8_t)40ULL));
                            if (!t977) {
                                goto gm_lb124;
                            }
                            uint64_t t978 = F.l67;
                            __int128 t979 = (__int128)t978;
                            __int128 r980; bool o981 = __builtin_sub_overflow(t979, ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)), &r980);
                            if (o981) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 197, 26);
                            __int128 t982 = r980;
                            F.l72 = t982;
                            goto gm_lb122;
                        }
gm_lb124:;
                        {
                            {
                                {
                                    void * t983 = GM_LD(void *, ((uint8_t *)&F.l9));
                                    uint64_t t984 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t984)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t984, gm_srcicq0s9qknrke, 199, 34);
                                    uint8_t t985 = GM_LD(uint8_t, ((((uint8_t *)t983) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                    uint8_t t986 = (uint8_t)(t985 == ((uint8_t)0ULL));
                                    if (!t986) {
                                        goto gm_lb127;
                                    }
                                    unsigned __int128 t987 = GM_LD(unsigned __int128, ((((uint8_t *)t983) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                                    F.l71 = t987;
                                    void * t988 = F.l0;
                                    unsigned __int128 t989 = F.l71;
                                    void * t990 = GM_LD(void *, ((uint8_t *)&F.l2));
                                    uint64_t t991 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                    if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t991)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t991, gm_srcicq0s9qknrke, 200, 39);
                                    gm_t88rcucg1b7uk t992 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t990) + (uintptr_t)((uint64_t)1ULL) * 88));
                                    __int128 t993 = gm_f_int_value_6hmh8tj(t988, t989, GM_CONV(gm_csguankko4lmhd, t992));
                                    F.l185 = t993;
                                    goto gm_lb126;
                                }
gm_lb127:;
                                {
                                    void * t994 = F.l0;
                                    gm_tl874t2atnlh3 t995 = F.l5;
                                    gm_b16_8 t996;
                                    GM_ST(void *, (uint8_t *)&t996, (void *)(gm_sv7lsha1e0i8r));
                                    GM_ST(uintptr_t, (uint8_t *)&t996 + 8, (uintptr_t)(12));
                                    gm_t39uai1ajk3qv t997;
                                    gm_f_unsupported_2seq49l((void *)&t997, t994, GM_CONV(gm_cseahvg8v7p0vs, t995), t996);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t997);
                                    goto gm_fdone;
                                }
                                F.l185 = ((__int128)0);
                            }
gm_lb126:;
                            __int128 t998 = F.l185;
                            F.l72 = t998;
                            goto gm_lb122;
                        }
gm_lb125:;
                        gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 195, 23);
                    }
gm_lb122:;
                    __int128 t999 = F.l72;
                    uint8_t t1000 = (t999 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    if (t1000) {
                        F.l186 = ((uint8_t)1);
                    } else {
                        __int128 t1001 = F.l72;
                        uint64_t t1002 = F.l67;
                        __int128 t1003 = (__int128)t1002;
                        uint8_t t1004 = (t1001 >= t1003);
                        F.l186 = t1004;
                    }
                    uint8_t t1005 = F.l186;
                    if (t1005) {
                        gm_t6evimt84lndq t1006;
                        memset(&t1006, 0, sizeof t1006);
                        GM_ST(uint8_t, ((uint8_t *)&t1006 + 0), ((uint8_t)6ULL));
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1006);
                        goto gm_fdone;
                    }
                    __int128 t1007 = F.l72;
                    uint64_t t1008 = (uint64_t)t1007;
                    F.l73 = t1008;
                    gm_t15hmfia7l7vj t1009 = F.l1;
                    uint8_t t1010 = GM_LD(uint8_t, (((uint8_t *)&t1009) + 0));
                    uint8_t t1011 = (uint8_t)((t1010 == ((uint8_t)38ULL)));
                    gm_t15hmfia7l7vj t1012;
                    GM_ST(uint8_t, (uint8_t *)&t1012 + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&t1012 + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1012 + 4, 0);
                    GM_ST(uint32_t, (uint8_t *)&t1012 + 8, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t1012 + 0), ((uint8_t)38ULL));
                    if (t1011) {
                        {
                            {
                                uint8_t t1013 = (uint8_t)((((uint8_t *)&F.l68))[24] != 0);
                                if (!t1013) {
                                    goto gm_lb129;
                                }
                                {
                                    memmove(((uint8_t *)&F.l74), ((uint8_t *)&F.l68), 24);
                                }
                                {
                                    uint64_t t1014 = F.l73;
                                    gm_tkaapcii86udk t1015;
                                    gm_f_offset_nkn711s_sso7d0d((void *)&t1015, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l74)), t1014);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6evimt84lndq t1016;
                                    GM_ST(uint8_t, (uint8_t *)&t1016 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t1016 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&t1016 + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1016 + 8, 0);
                                    GM_ST(uint64_t, (uint8_t *)&t1016 + 40, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&t1016 + 0), ((uint8_t)4ULL));
                                    GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1016 + 16), t1015);
                                    void * t1017 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t1016, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kgmuvj46cmf)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6evimt84lndq t1018;
                                    memset(&t1018, 0, sizeof t1018);
                                    GM_ST(uint8_t, ((uint8_t *)&t1018 + 0), ((uint8_t)7ULL));
                                    GM_ST(void *, ((uint8_t *)&t1018 + 16), t1017);
                                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1018);
                                    goto gm_fdone;
                                }
                            }
gm_lb129:;
                        }
gm_lb128:;
                        {
                            void * t1019 = F.l0;
                            void * t1020 = GM_LD(void *, ((uint8_t *)&F.l2));
                            uint64_t t1021 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t1021)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t1021, gm_srcicq0s9qknrke, 207, 36);
                            void * t1022 = (void *)(((uint8_t *)t1020) + (uintptr_t)((uint64_t)0ULL) * 88);
                            gm_f_place_9889dgp_sso7d0d((void *)&F.l187, (void *)NULL, cx, NULL, t1019, t1022);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t1023 = (uint8_t)!((((uint8_t *)&F.l187))[0] != 0);
                        if (t1023) {
                        } else {
                            gm_t39uai1ajk3qv t1024 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l187) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1024);
                            goto gm_fdone;
                        }
                        {
                            memmove(((uint8_t *)&F.l75), (((uint8_t *)&F.l187) + 16), 24);
                        }
                        {
                            void * t1025 = GM_LD(void *, ((uint8_t *)&F.l75));
                            gm_b16_8 t1026 = GM_LD(gm_b16_8, (((uint8_t *)&F.l75) + 8));
                            uint64_t t1027 = F.l73;
                            gm_b16_8 t1028 = gm_f_append_sajo2rq_sso7d0d((void *)NULL, cx, NULL, t1026, t1027);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tkaapcii86udk t1029;
                            GM_ST(void *, ((uint8_t *)&t1029 + 0), t1025);
                            GM_ST(gm_b16_8, ((uint8_t *)&t1029 + 8), t1028);
                            gm_t6evimt84lndq t1030;
                            GM_ST(uint8_t, (uint8_t *)&t1030 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1030 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t1030 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1030 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1030 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1030 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1030 + 16), t1029);
                            void * t1031 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t1030, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kptpc7q7hc4)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t6evimt84lndq t1032;
                            memset(&t1032, 0, sizeof t1032);
                            GM_ST(uint8_t, ((uint8_t *)&t1032 + 0), ((uint8_t)7ULL));
                            GM_ST(void *, ((uint8_t *)&t1032 + 16), t1031);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1032);
                            goto gm_fdone;
                        }
                    }
                    {
                        {
                            uint8_t t1033 = (uint8_t)((((uint8_t *)&F.l68))[24] != 0);
                            if (!t1033) {
                                goto gm_lb131;
                            }
                            {
                                memmove(((uint8_t *)&F.l76), ((uint8_t *)&F.l68), 24);
                            }
                            {
                                void * t1034 = F.l0;
                                uint64_t t1035 = F.l73;
                                gm_tkaapcii86udk t1036;
                                gm_f_offset_nkn711s_sso7d0d((void *)&t1036, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l76)), t1035);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_f_load_nf7o5kl((void *)&F.l78, t1034, &t1036);
                            }
                            goto gm_lb130;
                        }
gm_lb131:;
                        {
                            {
                                uint8_t t1037 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                uint8_t t1038 = (uint8_t)(t1037 == ((uint8_t)3ULL));
                                if (!t1038) {
                                    goto gm_lb133;
                                }
                                void * t1039 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                                F.l77 = t1039;
                                void * t1040 = F.l77;
                                void * t1041 = GM_LD(void *, ((uint8_t *)t1040));
                                uint64_t t1042 = GM_LD(uint64_t, (((uint8_t *)t1040) + 8));
                                uint64_t t1043 = F.l73;
                                uint64_t t1044 = (uint64_t)t1043;
                                if ((uintptr_t)t1044 >= (uintptr_t)(t1042)) gm_trap_index((uintptr_t)t1044, t1042, gm_srcicq0s9qknrke, 212, 17);
                                memmove(((uint8_t *)&F.l188), (((uint8_t *)t1041) + (uintptr_t)t1044 * 48), 48);
                                goto gm_lb132;
                            }
gm_lb133:;
                            {
                                void * t1045 = F.l0;
                                gm_tl874t2atnlh3 t1046 = F.l5;
                                gm_b16_8 t1047;
                                GM_ST(void *, (uint8_t *)&t1047, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t1047 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t1048;
                                gm_f_unsupported_2seq49l((void *)&t1048, t1045, GM_CONV(gm_cseahvg8v7p0vs, t1046), t1047);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1048);
                                goto gm_fdone;
                            }
                            F.l188 = GM_ZERO(gm_t6evimt84lndq);
                        }
gm_lb132:;
                        memmove(((uint8_t *)&F.l78), ((uint8_t *)&F.l188), 48);
                    }
gm_lb130:;
                    {
                        gm_t6evimt84lndq t1049;
                        gm_f_copy_nk4jid6_sso7d0d((void *)&t1049, (void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)&F.l78)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t1050 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t1049, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kgmh5kmlumn)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6evimt84lndq t1051;
                        memset(&t1051, 0, sizeof t1051);
                        GM_ST(uint8_t, ((uint8_t *)&t1051 + 0), ((uint8_t)7ULL));
                        GM_ST(void *, ((uint8_t *)&t1051 + 16), t1050);
                        memset(&F.l133, 0, sizeof F.l133);
                        ((uint8_t *)&F.l133)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l133 + 16), t1051);
                    }
                    goto gm_lb7;
                }
gm_lb112:;
                {
                    uint8_t t1052 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1053 = (uint8_t)(t1052 == ((uint8_t)36ULL));
                    if (!t1053) {
                        goto gm_lb134;
                    }
                    {
                        gm_t6evimt84lndq t1054 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        memset(&F.l133, 0, sizeof F.l133);
                        ((uint8_t *)&F.l133)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l133 + 16), t1054);
                    }
                    goto gm_lb7;
                }
gm_lb134:;
                {
                    uint8_t t1055 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1056 = (uint8_t)(t1055 == ((uint8_t)86ULL));
                    if (!t1056) {
                        goto gm_lb135;
                    }
                    {
                        {
                            uint8_t t1057 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1058 = (uint8_t)(t1057 == ((uint8_t)5ULL));
                            if (!t1058) {
                                goto gm_lb137;
                            }
                            {
                                memmove(((uint8_t *)&F.l79), (((uint8_t *)&F.l10) + 16), 32);
                            }
                            {
                                {
                                    {
                                        void * t1059 = GM_LD(void *, ((uint8_t *)&F.l9));
                                        uint64_t t1060 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                        if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1060)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1060, gm_srcicq0s9qknrke, 219, 25);
                                        uint8_t t1061 = GM_LD(uint8_t, ((((uint8_t *)t1059) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                        uint8_t t1062 = (uint8_t)(t1061 == ((uint8_t)5ULL));
                                        if (!t1062) {
                                            goto gm_lb139;
                                        }
                                        memmove(((uint8_t *)&F.l80), ((((uint8_t *)t1059) + (uintptr_t)((uint64_t)1ULL) * 48) + 16), 32);
                                    }
                                    {
                                        gm_trqfvmjtt4sij t1063;
                                        gm_f_list_0202sdh_2_sso7d0d((void *)&t1063, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l81 = t1063;
                                    }
                                    F.l83 = ((uint64_t)0ULL);
                                    uint64_t t1064 = GM_LD(uint64_t, (((uint8_t *)&F.l80) + 24));
                                    F.l82 = t1064;
                                    {
                                        for (;;) {
                                            uint64_t t1066 = F.l83;
                                            uint64_t t1067 = F.l82;
                                            uint8_t t1068 = (t1066 < t1067);
                                            if (!t1068) {
                                                goto gm_lb140;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t1069 = F.l83;
                                                        F.l84 = t1069;
                                                        {
                                                            void * t1070 = (void *)((uint8_t *)&F.l81);
                                                            void * t1071 = F.l0;
                                                            uint64_t t1072 = F.l84;
                                                            gm_tkaapcii86udk t1073;
                                                            gm_f_offset_nkn711s_sso7d0d((void *)&t1073, (void *)NULL, cx, NULL, &(*(gm_tkaapcii86udk *)((uint8_t *)&F.l80)), t1072);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1065;
                                                            }
                                                            gm_t6evimt84lndq t1074;
                                                            gm_f_load_nf7o5kl((void *)&t1074, t1071, &t1073);
                                                            gm_t6evimt84lndq t1075;
                                                            gm_f_copy_nk4jid6_sso7d0d((void *)&t1075, (void *)NULL, cx, NULL, &t1074);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1065;
                                                            }
                                                            gm_b0_1 t1076 = gm_f_push_0pgacsj_2_sso7d0d((void *)NULL, cx, NULL, t1070, &t1075);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1065;
                                                            }
                                                        }
                                                        goto gm_lb143;
                                                    }
gm_lb144:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 222, 13);
                                                }
gm_lb143:;
                                            }
gm_lb142:;
                                            uint64_t t1077 = F.l83;
                                            uint64_t t1078 = (uint64_t)((uint64_t)t1077 + (uint64_t)((uint64_t)1ULL));
                                            F.l83 = t1078;
                                        }
                                    }
                                    goto gm_ls1079;
gm_ll1065:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb140; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb142; }
                                    }
                                    goto gm_lad;
gm_ls1079:;
gm_lb140:;
                                    gm_b16_8 t1080 = GM_LD(gm_b16_8, ((uint8_t *)&F.l81));
                                    gm_b16_8 t1081 = GM_LD(gm_b16_8, ((uint8_t *)&t1080));
                                    F.l85 = t1081;
                                    F.l86 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t1083 = F.l86;
                                            uint64_t t1084 = GM_LD(uint64_t, (((uint8_t *)&F.l85) + 8));
                                            uint8_t t1085 = (t1083 < t1084);
                                            if (!t1085) {
                                                goto gm_lb145;
                                            }
                                            {
                                                {
                                                    uint64_t t1086 = F.l86;
                                                    void * t1087 = GM_LD(void *, ((uint8_t *)&F.l85));
                                                    uint64_t t1088 = GM_LD(uint64_t, (((uint8_t *)&F.l85) + 8));
                                                    uint64_t t1089 = F.l86;
                                                    gm_t6evimt84lndq t1090 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t1087) + (uintptr_t)t1089 * 48));
                                                    GM_ST(uint64_t, (uint8_t *)&F.l191 + 8, 0);
                                                    GM_ST(uint64_t, ((uint8_t *)&F.l191 + 0), t1086);
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l191 + 16), t1090);
                                                }
                                                {
                                                    {
                                                        uint64_t t1091 = GM_LD(uint64_t, ((uint8_t *)&F.l191));
                                                        F.l87 = t1091;
                                                        {
                                                            memmove(((uint8_t *)&F.l88), (((uint8_t *)&F.l191) + 16), 48);
                                                        }
                                                        {
                                                            void * t1092 = F.l0;
                                                            uint64_t t1093 = F.l87;
                                                            gm_tkaapcii86udk t1094 = GM_LD(gm_tkaapcii86udk, ((uint8_t *)&F.l79));
                                                            uint64_t t1095 = (uint64_t)t1093;
                                                            gm_tkaapcii86udk t1096;
                                                            gm_f_offset_nkn711s_sso7d0d((void *)&t1096, (void *)NULL, cx, NULL, &t1094, t1095);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1082;
                                                            }
                                                            gm_tl874t2atnlh3 t1097 = F.l5;
                                                            gm_t6evimt84lndq t1098 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l88));
                                                            gm_f_store_kejn5q1_sso7d0d((void *)&F.l192, (void *)NULL, cx, NULL, t1092, &t1096, &t1098, t1097);
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1082;
                                                            }
                                                        }
                                                        uint8_t t1099 = (uint8_t)!((((uint8_t *)&F.l192))[0] != 0);
                                                        if (t1099) {
                                                        } else {
                                                            gm_t39uai1ajk3qv t1100 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l192) + 16));
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1100);
                                                            goto gm_fdone;
                                                        }
                                                        goto gm_lb148;
                                                    }
gm_lb149:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 223, 13);
                                                }
gm_lb148:;
                                            }
gm_lb147:;
                                            uint64_t t1101 = F.l86;
                                            uint64_t t1102 = (uint64_t)((uint64_t)t1101 + (uint64_t)((uint64_t)1ULL));
                                            F.l86 = t1102;
                                        }
                                    }
                                    goto gm_ls1103;
gm_ll1082:;
                                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                                    if (gm_unw.kind == GM_BREAK) {
                                    gm_unw.kind = GM_NONE; goto gm_lb145; }
                                    if (gm_unw.kind == GM_CONTINUE) {
                                    gm_unw.kind = GM_NONE; goto gm_lb147; }
                                    }
                                    goto gm_lad;
gm_ls1103:;
gm_lb145:;
                                    {
                                        gm_t6evimt84lndq t1104;
                                        gm_f_unit_value_evae6mr_sso7d0d((void *)&t1104, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        memset(&F.l190, 0, sizeof F.l190);
                                        ((uint8_t *)&F.l190)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l190 + 16), t1104);
                                    }
                                    goto gm_lb138;
                                }
gm_lb139:;
                                {
                                    void * t1105 = F.l0;
                                    gm_tl874t2atnlh3 t1106 = F.l5;
                                    gm_b16_8 t1107;
                                    GM_ST(void *, (uint8_t *)&t1107, (void *)(gm_su1oqg46rlg2d));
                                    GM_ST(uintptr_t, (uint8_t *)&t1107 + 8, (uintptr_t)(9));
                                    gm_t39uai1ajk3qv t1108;
                                    gm_f_unsupported_2seq49l((void *)&t1108, t1105, GM_CONV(gm_cseahvg8v7p0vs, t1106), t1107);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1108);
                                    goto gm_fdone;
                                }
                                F.l190 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
gm_lb138:;
                            {
                                memmove(((uint8_t *)&F.l189), ((uint8_t *)&F.l190), 112);
                            }
                            goto gm_lb136;
                        }
gm_lb137:;
                        {
                            void * t1109 = F.l0;
                            gm_tl874t2atnlh3 t1110 = F.l5;
                            gm_b16_8 t1111;
                            GM_ST(void *, (uint8_t *)&t1111, (void *)(gm_su1oqg46rlg2d));
                            GM_ST(uintptr_t, (uint8_t *)&t1111 + 8, (uintptr_t)(9));
                            gm_t39uai1ajk3qv t1112;
                            gm_f_unsupported_2seq49l((void *)&t1112, t1109, GM_CONV(gm_cseahvg8v7p0vs, t1110), t1111);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1112);
                            goto gm_fdone;
                        }
                        F.l189 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb136:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l189), 112);
                    goto gm_lb7;
                }
gm_lb135:;
                {
                    uint8_t t1113 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1114 = (uint8_t)(t1113 == ((uint8_t)9ULL));
                    if (!t1114) {
                        goto gm_lb150;
                    }
                    {
                        gm_t6evimt84lndq t1115 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        memset(&F.l133, 0, sizeof F.l133);
                        ((uint8_t *)&F.l133)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l133 + 16), t1115);
                    }
                    goto gm_lb7;
                }
gm_lb150:;
                {
                    uint8_t t1116 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1117 = (uint8_t)(t1116 == ((uint8_t)10ULL));
                    if (!t1117) {
                        goto gm_lb151;
                    }
                    {
                        {
                            uint8_t t1118 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1119 = (uint8_t)(t1118 == ((uint8_t)7ULL));
                            if (!t1119) {
                                goto gm_lb153;
                            }
                            void * t1120 = GM_LD(void *, (((uint8_t *)&F.l10) + 16));
                            F.l89 = t1120;
                            void * t1121 = F.l89;
                            memmove(((uint8_t *)&F.l90), ((uint8_t *)t1121), 48);
                            goto gm_lb152;
                        }
gm_lb153:;
                        memmove(((uint8_t *)&F.l90), ((uint8_t *)&F.l10), 48);
                    }
gm_lb152:;
                    {
                        {
                            uint8_t t1122 = GM_LD(uint8_t, (((uint8_t *)&F.l90) + 0));
                            uint8_t t1123 = (uint8_t)(t1122 == ((uint8_t)4ULL));
                            if (!t1123) {
                                goto gm_lb155;
                            }
                            {
                                memmove(((uint8_t *)&F.l91), (((uint8_t *)&F.l90) + 16), 24);
                            }
                            F.l92 = ((uint64_t)1ULL);
                            {
                                void * t1124 = F.l4;
                                gm_t88rcucg1b7uk t1125 = F.l11;
                                gm_f_kind_jcnt4hm((void *)&F.l194, t1124, GM_CONV(gm_csguankko4lmhd, t1125));
                            }
                            {
                                {
                                    {
                                        {
                                            uint8_t t1126 = GM_LD(uint8_t, (((uint8_t *)&F.l194) + 0));
                                            uint8_t t1127 = (uint8_t)(t1126 == ((uint8_t)8ULL));
                                            if (!t1127) {
                                                goto gm_lb159;
                                            }
                                            gm_t88rcucg1b7uk t1128 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l194) + 8) + 4));
                                            F.l93 = t1128;
                                            goto gm_lb158;
                                        }
gm_lb159:;
                                        {
                                            uint8_t t1129 = GM_LD(uint8_t, (((uint8_t *)&F.l194) + 0));
                                            uint8_t t1130 = (uint8_t)(t1129 == ((uint8_t)9ULL));
                                            if (!t1130) {
                                                goto gm_lb160;
                                            }
                                            gm_t88rcucg1b7uk t1131 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&F.l194) + 8) + 4));
                                            F.l93 = t1131;
                                            goto gm_lb158;
                                        }
gm_lb160:;
                                        goto gm_lb157;
                                    }
gm_lb158:;
                                    void * t1132 = F.l0;
                                    void * t1133 = GM_LD(void *, ((uint8_t *)t1132));
                                    gm_t88rcucg1b7uk t1134 = F.l93;
                                    gm_f_layout_a5ovnrm_sso7d0d((void *)&F.l195, (void *)NULL, cx, NULL, t1133, t1134);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint64_t t1135 = GM_LD(uint64_t, ((uint8_t *)&F.l195));
                                    uint64_t t1136 = (t1135 > ((uint64_t)1ULL) ? t1135 : ((uint64_t)1ULL));
                                    F.l92 = t1136;
                                    goto gm_lb156;
                                }
gm_lb157:;
                                {
                                    goto gm_lb156;
                                }
gm_lb161:;
                                gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 235, 13);
                            }
gm_lb156:;
                            uint64_t t1137 = GM_LD(uint64_t, ((((uint8_t *)&F.l91) + 8) + 8));
                            uint8_t t1138 = (t1137 > ((uint64_t)0ULL));
                            if (t1138) {
                                void * t1139 = GM_LD(void *, (((uint8_t *)&F.l91) + 8));
                                uint64_t t1140 = GM_LD(uint64_t, ((((uint8_t *)&F.l91) + 8) + 8));
                                uint64_t t1141 = GM_LD(uint64_t, ((((uint8_t *)&F.l91) + 8) + 8));
                                uint64_t x1144 = t1141;
                                uint64_t r1142 = (uint64_t)(x1144 - ((uint64_t)1ULL)); bool o1143 = r1142 > x1144;
                                if (o1143) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 239, 56);
                                uint64_t t1145 = r1142;
                                if ((uintptr_t)t1145 >= (uintptr_t)(t1140)) gm_trap_index((uintptr_t)t1145, t1140, gm_srcicq0s9qknrke, 239, 48);
                                uint64_t t1146 = GM_LD(uint64_t, (((uint8_t *)t1139) + (uintptr_t)t1145 * 8));
                                F.l95 = t1146;
                            } else {
                                F.l95 = ((uint64_t)0ULL);
                            }
                            void * t1147 = GM_LD(void *, ((uint8_t *)&F.l91));
                            void * t1148 = t1147;
                            uint64_t t1149 = (uintptr_t)t1148;
                            uint64_t t1150 = (uint64_t)t1149;
                            unsigned __int128 n1151 = (unsigned __int128)((uint64_t)12ULL);
                            if (n1151 >= 64) gm_trap_shift((uint64_t)n1151, "u64", gm_srcicq0s9qknrke, 240, 21);
                            uint64_t r1152 = (uint64_t)((uint64_t)t1150 << (int)n1151);
                            bool o1153 = (uint64_t)(r1152 >> (int)n1151) != t1150;
                            if (o1153) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 240, 21);
                            uint64_t t1154 = r1152;
                            F.l96 = t1154;
                            {
                                void * t1155 = F.l0;
                                uint64_t t1156 = F.l96;
                                uint64_t t1157 = F.l95;
                                uint64_t t1158 = F.l92;
                                uint64_t t1159 = (uint64_t)((uint64_t)t1157 * (uint64_t)t1158);
                                uint64_t t1160 = (uint64_t)((uint64_t)t1156 + (uint64_t)t1159);
                                unsigned __int128 t1161 = (unsigned __int128)t1160;
                                void * t1162 = F.l3;
                                gm_t88rcucg1b7uk t1163 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1162));
                                unsigned __int128 t1164 = gm_f_wrap_bt8r149(t1155, t1161, GM_CONV(gm_csguankko4lmhd, t1163));
                                gm_t6evimt84lndq t1165;
                                GM_ST(uint8_t, (uint8_t *)&t1165 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1165 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1165 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1165 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1165 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1165 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1165 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t1165 + 16), t1164);
                                memset(&F.l193, 0, sizeof F.l193);
                                ((uint8_t *)&F.l193)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l193 + 16), t1165);
                            }
                            goto gm_lb154;
                        }
gm_lb155:;
                        {
                            gm_t6evimt84lndq t1166;
                            GM_ST(uint8_t, (uint8_t *)&t1166 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t1166 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t1166 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1166 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1166 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t1166 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t1166 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t1166 + 16), ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1166);
                            goto gm_fdone;
                        }
                        F.l193 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb154:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l193), 112);
                    goto gm_lb7;
                }
gm_lb151:;
                {
                    uint8_t t1167 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1168 = (uint8_t)(t1167 == ((uint8_t)14ULL));
                    if (!t1168) {
                        goto gm_lb162;
                    }
                    {
                        {
                            uint8_t t1169 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1170 = (uint8_t)(t1169 == ((uint8_t)0ULL));
                            if (!t1170) {
                                goto gm_lb164;
                            }
                            unsigned __int128 t1171 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                            F.l97 = t1171;
                            unsigned __int128 t1172 = F.l97;
                            uint8_t t1173 = ((t1172 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                            if (t1173) {
                                gm_t6evimt84lndq t1174;
                                memset(&t1174, 0, sizeof t1174);
                                GM_ST(uint8_t, ((uint8_t *)&t1174 + 0), ((uint8_t)6ULL));
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1174);
                                goto gm_fdone;
                            }
                            {
                                gm_trqfvmjtt4sij t1175;
                                gm_f_list_kl0t9m0_sso7d0d((void *)&t1175, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l98 = t1175;
                            }
                            void * t1176 = (void *)((uint8_t *)&F.l98);
                            gm_b0_1 t1177 = gm_f_push_7o6oubd_sso7d0d((void *)NULL, cx, NULL, t1176, ((uint64_t)0ULL));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                gm_t6evimt84lndq t1178;
                                gm_f_unit_value_evae6mr_sso7d0d((void *)&t1178, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tjoi8o798ne9k t1179;
                                GM_ST(uint8_t, (uint8_t *)&t1179 + 49, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1179 + 50, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1179 + 52, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1179 + 56, 0);
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&t1179 + 0), t1178);
                                GM_ST(uint8_t, ((uint8_t *)&t1179 + 48), ((uint8_t)1));
                                void * t1180 = gm_f_new_15vqrvd_sso7d0d((void *)NULL, cx, NULL, &t1179, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k3jlcpeg8b2)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t1181 = GM_LD(gm_b16_8, ((uint8_t *)&F.l98));
                                gm_b16_8 t1182 = GM_LD(gm_b16_8, ((uint8_t *)&t1181));
                                gm_tkaapcii86udk t1183;
                                GM_ST(void *, ((uint8_t *)&t1183 + 0), t1180);
                                GM_ST(gm_b16_8, ((uint8_t *)&t1183 + 8), t1182);
                                gm_t6evimt84lndq t1184;
                                GM_ST(uint8_t, (uint8_t *)&t1184 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1184 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1184 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1184 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1184 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1184 + 0), ((uint8_t)4ULL));
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t1184 + 16), t1183);
                                void * t1185 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t1184, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k12a04tffoc)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6evimt84lndq t1186;
                                memset(&t1186, 0, sizeof t1186);
                                GM_ST(uint8_t, ((uint8_t *)&t1186 + 0), ((uint8_t)7ULL));
                                GM_ST(void *, ((uint8_t *)&t1186 + 16), t1185);
                                memset(&F.l196, 0, sizeof F.l196);
                                ((uint8_t *)&F.l196)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l196 + 16), t1186);
                            }
                            goto gm_lb163;
                        }
gm_lb164:;
                        {
                            void * t1187 = F.l0;
                            gm_tl874t2atnlh3 t1188 = F.l5;
                            gm_b16_8 t1189;
                            GM_ST(void *, (uint8_t *)&t1189, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1189 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1190;
                            gm_f_unsupported_2seq49l((void *)&t1190, t1187, GM_CONV(gm_cseahvg8v7p0vs, t1188), t1189);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1190);
                            goto gm_fdone;
                        }
                        F.l196 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb163:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l196), 112);
                    goto gm_lb7;
                }
gm_lb162:;
                {
                    uint8_t t1191 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1192 = (uint8_t)(t1191 == ((uint8_t)8ULL));
                    if (!t1192) {
                        goto gm_lb165;
                    }
                    {
                        void * t1193 = F.l0;
                        gm_t88rcucg1b7uk t1194 = F.l11;
                        void * t1195 = F.l3;
                        gm_t88rcucg1b7uk t1196 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1195));
                        gm_tl874t2atnlh3 t1197 = F.l5;
                        gm_t6evimt84lndq t1198 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                        gm_f_reinterpret_jmr6jts_sso7d0d((void *)&F.l133, (void *)NULL, cx, NULL, t1193, &t1198, t1194, t1196, t1197);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb7;
                }
gm_lb165:;
            }
            {
                {
                    uint8_t t1199 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1200 = (uint8_t)(t1199 == ((uint8_t)27ULL));
                    if (!t1200) {
                        goto gm_lb166;
                    }
                    {
                        {
                            uint8_t t1201 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                            uint8_t t1202 = (uint8_t)(t1201 == ((uint8_t)1ULL));
                            if (!t1202) {
                                goto gm_lb168;
                            }
                            double t1203 = GM_LD(double, (((uint8_t *)&F.l10) + 16));
                            F.l99 = t1203;
                            {
                                void * t1204 = F.l0;
                                double t1205 = F.l99;
                                double t1206 = (double)(__builtin_sqrt(t1205));
                                void * t1207 = F.l3;
                                gm_t88rcucg1b7uk t1208 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t1207));
                                gm_f_round_float_saju9fu((void *)&F.l198, t1204, t1206, GM_CONV(gm_csguankko4lmhd, t1208));
                            }
                            uint8_t t1209 = (uint8_t)!((((uint8_t *)&F.l198))[0] != 0);
                            if (t1209) {
                            } else {
                                gm_t39uai1ajk3qv t1210 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l198) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1210);
                                goto gm_fdone;
                            }
                            {
                                double t1211 = GM_LD(double, (((uint8_t *)&F.l198) + 16));
                                gm_t6evimt84lndq t1212;
                                memset(&t1212, 0, sizeof t1212);
                                GM_ST(uint8_t, ((uint8_t *)&t1212 + 0), ((uint8_t)1ULL));
                                GM_ST(double, ((uint8_t *)&t1212 + 16), t1211);
                                memset(&F.l197, 0, sizeof F.l197);
                                ((uint8_t *)&F.l197)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l197 + 16), t1212);
                            }
                            goto gm_lb167;
                        }
gm_lb168:;
                        {
                            void * t1213 = F.l0;
                            gm_tl874t2atnlh3 t1214 = F.l5;
                            gm_b16_8 t1215;
                            GM_ST(void *, (uint8_t *)&t1215, (void *)(gm_sv7lsha1e0i8r));
                            GM_ST(uintptr_t, (uint8_t *)&t1215 + 8, (uintptr_t)(12));
                            gm_t39uai1ajk3qv t1216;
                            gm_f_unsupported_2seq49l((void *)&t1216, t1213, GM_CONV(gm_cseahvg8v7p0vs, t1214), t1215);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1216);
                            goto gm_fdone;
                        }
                        F.l197 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb167:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l197), 112);
                    goto gm_lb7;
                }
gm_lb166:;
                {
                    {
                        {
                            {
                                uint8_t t1217 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1218 = (uint8_t)(t1217 == ((uint8_t)29ULL));
                                if (!t1218) {
                                    goto gm_lb171;
                                }
                                goto gm_lb170;
                            }
gm_lb171:;
                            {
                                uint8_t t1219 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1220 = (uint8_t)(t1219 == ((uint8_t)30ULL));
                                if (!t1220) {
                                    goto gm_lb172;
                                }
                                goto gm_lb170;
                            }
gm_lb172:;
                            {
                                uint8_t t1221 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1222 = (uint8_t)(t1221 == ((uint8_t)31ULL));
                                if (!t1222) {
                                    goto gm_lb173;
                                }
                                goto gm_lb170;
                            }
gm_lb173:;
                            {
                                uint8_t t1223 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1224 = (uint8_t)(t1223 == ((uint8_t)32ULL));
                                if (!t1224) {
                                    goto gm_lb174;
                                }
                                goto gm_lb170;
                            }
gm_lb174:;
                            {
                                uint8_t t1225 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1226 = (uint8_t)(t1225 == ((uint8_t)35ULL));
                                if (!t1226) {
                                    goto gm_lb175;
                                }
                                goto gm_lb170;
                            }
gm_lb175:;
                            {
                                uint8_t t1227 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1228 = (uint8_t)(t1227 == ((uint8_t)33ULL));
                                if (!t1228) {
                                    goto gm_lb176;
                                }
                                goto gm_lb170;
                            }
gm_lb176:;
                            {
                                uint8_t t1229 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                uint8_t t1230 = (uint8_t)(t1229 == ((uint8_t)34ULL));
                                if (!t1230) {
                                    goto gm_lb177;
                                }
                                goto gm_lb170;
                            }
gm_lb177:;
                            goto gm_lb169;
                        }
gm_lb170:;
                        {
                            {
                                {
                                    {
                                        uint8_t t1231 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                        uint8_t t1232 = (uint8_t)(t1231 == ((uint8_t)0ULL));
                                        if (!t1232) {
                                            goto gm_lb179;
                                        }
                                        unsigned __int128 t1233 = GM_LD(unsigned __int128, (((uint8_t *)&F.l10) + 16));
                                        F.l100 = t1233;
                                        void * t1234 = F.l0;
                                        gm_t88rcucg1b7uk t1235 = F.l11;
                                        gm_ttovhfee8mf28 t1236 = gm_f_int_info_2r9qb5n(t1234, GM_CONV(gm_csguankko4lmhd, t1235));
                                        F.l101 = t1236;
                                        uint32_t t1237 = GM_LD(uint32_t, (((uint8_t *)&F.l101) + 4));
                                        F.l102 = t1237;
                                        unsigned __int128 t1238 = F.l100;
                                        uint32_t t1239 = F.l102;
                                        unsigned __int128 t1240 = gm_f_mask_gbhl4hp(t1239);
                                        unsigned __int128 t1241 = (unsigned __int128)(t1238 & t1240);
                                        F.l103 = t1241;
                                        gm_closure t1242 = ((gm_closure){(void *)gm_f_bit_058dl43, (void *)&F.h, cx});
                                        F.l104 = t1242;
                                        F.l105 = ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
                                        {
                                            {
                                                {
                                                    uint8_t t1243 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1244 = (uint8_t)(t1243 == ((uint8_t)29ULL));
                                                    if (!t1244) {
                                                        goto gm_lb181;
                                                    }
                                                    F.l106 = ((uint32_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint32_t t1246 = F.l106;
                                                            uint32_t t1247 = F.l102;
                                                            uint8_t t1248 = (t1246 < t1247);
                                                            if (!t1248) {
                                                                goto gm_lb182;
                                                            }
                                                            gm_closure t1249 = F.l104;
                                                            uint32_t t1250 = F.l102;
                                                            uint32_t x1253 = t1250;
                                                            uint32_t r1251 = (uint32_t)(x1253 - ((uint32_t)1ULL)); bool o1252 = r1251 > x1253;
                                                            if (o1252) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 267, 45);
                                                            uint32_t t1254 = r1251;
                                                            uint32_t t1255 = F.l106;
                                                            uint32_t x1258 = t1254;
                                                            uint32_t r1256 = (uint32_t)(x1258 - t1255); bool o1257 = r1256 > x1258;
                                                            if (o1257) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 267, 45);
                                                            uint32_t t1259 = r1256;
                                                            gm_closure t1260 = t1249;
                                                            gm_node *ccx1261 = t1260.cx;
                                                            void * t1262 = t1260.code;
                                                            uint8_t t1263;
                                                            if (GM_PTR_TAGGED(t1262)) {
                                                                t1263 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1262))(t1259);
                                                            } else {
                                                                t1263 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1262)(t1260.env, ccx1261, NULL, t1259);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1245;
                                                            }
                                                            uint8_t t1264 = (uint8_t)!t1263;
                                                            if (!t1264) {
                                                                goto gm_lb182;
                                                            }
                                                            {
                                                                uint32_t t1265 = F.l106;
                                                                uint32_t r1266; bool o1267 = __builtin_add_overflow(t1265, ((uint32_t)1ULL), &r1266);
                                                                if (o1267) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 267, 58);
                                                                uint32_t t1268 = r1266;
                                                                F.l106 = t1268;
                                                            }
gm_lb184:;
                                                        }
                                                    }
                                                    goto gm_ls1269;
gm_ll1245:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb182; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb184; }
                                                    }
                                                    goto gm_lad;
gm_ls1269:;
gm_lb182:;
                                                    {
                                                        uint32_t t1270 = F.l106;
                                                        unsigned __int128 t1271 = (unsigned __int128)t1270;
                                                        gm_t6evimt84lndq t1272;
                                                        GM_ST(uint8_t, (uint8_t *)&t1272 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1272 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1272 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1272 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1272 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1272 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1272 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1272 + 16), t1271);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1272);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb181:;
                                                {
                                                    uint8_t t1273 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1274 = (uint8_t)(t1273 == ((uint8_t)30ULL));
                                                    if (!t1274) {
                                                        goto gm_lb185;
                                                    }
                                                    F.l107 = ((uint32_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint32_t t1276 = F.l107;
                                                            uint32_t t1277 = F.l102;
                                                            uint8_t t1278 = (t1276 < t1277);
                                                            if (!t1278) {
                                                                goto gm_lb186;
                                                            }
                                                            gm_closure t1279 = F.l104;
                                                            uint32_t t1280 = F.l107;
                                                            gm_closure t1281 = t1279;
                                                            gm_node *ccx1282 = t1281.cx;
                                                            void * t1283 = t1281.code;
                                                            uint8_t t1284;
                                                            if (GM_PTR_TAGGED(t1283)) {
                                                                t1284 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1283))(t1280);
                                                            } else {
                                                                t1284 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1283)(t1281.env, ccx1282, NULL, t1280);
                                                            }
                                                            if (gm_unw.kind) {
                                                                goto gm_ll1275;
                                                            }
                                                            uint8_t t1285 = (uint8_t)!t1284;
                                                            if (!t1285) {
                                                                goto gm_lb186;
                                                            }
                                                            {
                                                                uint32_t t1286 = F.l107;
                                                                uint32_t r1287; bool o1288 = __builtin_add_overflow(t1286, ((uint32_t)1ULL), &r1287);
                                                                if (o1288) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 272, 50);
                                                                uint32_t t1289 = r1287;
                                                                F.l107 = t1289;
                                                            }
gm_lb188:;
                                                        }
                                                    }
                                                    goto gm_ls1290;
gm_ll1275:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 3) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb186; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb188; }
                                                    }
                                                    goto gm_lad;
gm_ls1290:;
gm_lb186:;
                                                    {
                                                        uint32_t t1291 = F.l107;
                                                        unsigned __int128 t1292 = (unsigned __int128)t1291;
                                                        gm_t6evimt84lndq t1293;
                                                        GM_ST(uint8_t, (uint8_t *)&t1293 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1293 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1293 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1293 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1293 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1293 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1293 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1293 + 16), t1292);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1293);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb185:;
                                                {
                                                    uint8_t t1294 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1295 = (uint8_t)(t1294 == ((uint8_t)31ULL));
                                                    if (!t1295) {
                                                        goto gm_lb189;
                                                    }
                                                    F.l108 = ((uint32_t)0ULL);
                                                    F.l110 = ((uint32_t)0ULL);
                                                    uint32_t t1296 = F.l102;
                                                    F.l109 = t1296;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1298 = F.l110;
                                                            uint32_t t1299 = F.l109;
                                                            uint8_t t1300 = (t1298 < t1299);
                                                            if (!t1300) {
                                                                goto gm_lb190;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1301 = F.l110;
                                                                        F.l111 = t1301;
                                                                        gm_closure t1302 = F.l104;
                                                                        uint32_t t1303 = F.l111;
                                                                        gm_closure t1304 = t1302;
                                                                        gm_node *ccx1305 = t1304.cx;
                                                                        void * t1306 = t1304.code;
                                                                        uint8_t t1307;
                                                                        if (GM_PTR_TAGGED(t1306)) {
                                                                            t1307 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1306))(t1303);
                                                                        } else {
                                                                            t1307 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1306)(t1304.env, ccx1305, NULL, t1303);
                                                                        }
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll1297;
                                                                        }
                                                                        if (t1307) {
                                                                            uint32_t t1308 = F.l108;
                                                                            uint32_t r1309; bool o1310 = __builtin_add_overflow(t1308, ((uint32_t)1ULL), &r1309);
                                                                            if (o1310) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 278, 37);
                                                                            uint32_t t1311 = r1309;
                                                                            F.l108 = t1311;
                                                                        }
                                                                        goto gm_lb193;
                                                                    }
gm_lb194:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 277, 21);
                                                                }
gm_lb193:;
                                                            }
gm_lb192:;
                                                            uint32_t t1312 = F.l110;
                                                            uint32_t t1313 = (uint32_t)((uint32_t)t1312 + (uint32_t)((uint32_t)1ULL));
                                                            F.l110 = t1313;
                                                        }
                                                    }
                                                    goto gm_ls1314;
gm_ll1297:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 4) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb190; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb192; }
                                                    }
                                                    goto gm_lad;
gm_ls1314:;
gm_lb190:;
                                                    {
                                                        uint32_t t1315 = F.l108;
                                                        unsigned __int128 t1316 = (unsigned __int128)t1315;
                                                        gm_t6evimt84lndq t1317;
                                                        GM_ST(uint8_t, (uint8_t *)&t1317 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t1317 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t1317 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1317 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1317 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t1317 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t1317 + 0), ((uint8_t)0ULL));
                                                        GM_ST(unsigned __int128, ((uint8_t *)&t1317 + 16), t1316);
                                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1317);
                                                        goto gm_fdone;
                                                    }
                                                }
gm_lb189:;
                                                {
                                                    uint8_t t1318 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1319 = (uint8_t)(t1318 == ((uint8_t)32ULL));
                                                    if (!t1319) {
                                                        goto gm_lb195;
                                                    }
                                                    uint32_t t1320 = F.l102;
                                                    if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 283, 24);
                                                    uint32_t t1321 = (uint32_t)(t1320 % ((uint32_t)8ULL));
                                                    uint8_t t1322 = (!(t1321 == ((uint32_t)0ULL)));
                                                    if (t1322) {
                                                        void * t1323 = F.l0;
                                                        gm_tl874t2atnlh3 t1324 = F.l5;
                                                        uint32_t t1325 = F.l102;
                                                        gm_t88rcucg1b7uk t1326;
                                                        GM_ST(uint32_t, ((uint8_t *)&t1326 + 0), t1325);
                                                        gm_b16_8 t1327 = gm_f_format_ven7kt5_sso7d0d((void *)NULL, cx, NULL, t1326);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b16_8 t1328 = GM_LD(gm_b16_8, ((uint8_t *)&t1327));
                                                        gm_t39uai1ajk3qv t1329;
                                                        gm_f_trap_jftbss6_sso7d0d((void *)&t1329, (void *)NULL, cx, NULL, t1323, t1324, t1328);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1329);
                                                        goto gm_fdone;
                                                    }
                                                    F.l113 = ((uint32_t)0ULL);
                                                    uint32_t t1330 = F.l102;
                                                    if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 284, 33);
                                                    uint32_t t1331 = (uint32_t)(t1330 / ((uint32_t)8ULL));
                                                    F.l112 = t1331;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1333 = F.l113;
                                                            uint32_t t1334 = F.l112;
                                                            uint8_t t1335 = (t1333 < t1334);
                                                            if (!t1335) {
                                                                goto gm_lb196;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1336 = F.l113;
                                                                        F.l114 = t1336;
                                                                        unsigned __int128 t1337 = F.l105;
                                                                        unsigned __int128 t1338 = F.l103;
                                                                        uint32_t t1339 = F.l114;
                                                                        uint32_t r1340; bool o1341 = __builtin_mul_overflow(t1339, ((uint32_t)8ULL), &r1340);
                                                                        if (o1341) gm_trap("integer overflow in `*`", gm_srcicq0s9qknrke, 284, 58);
                                                                        uint32_t t1342 = r1340;
                                                                        unsigned __int128 t1343 = (unsigned __int128)t1342;
                                                                        unsigned __int128 n1344 = (unsigned __int128)t1343;
                                                                        if (n1344 >= 128) gm_trap_shift((uint64_t)n1344, "u128", gm_srcicq0s9qknrke, 284, 48);
                                                                        unsigned __int128 t1345 = (unsigned __int128)(t1338 >> (int)n1344);
                                                                        unsigned __int128 t1346 = (unsigned __int128)(t1345 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 255ULL)));
                                                                        uint32_t t1347 = F.l102;
                                                                        if (((uint32_t)8ULL) == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 284, 83);
                                                                        uint32_t t1348 = (uint32_t)(t1347 / ((uint32_t)8ULL));
                                                                        uint32_t x1351 = t1348;
                                                                        uint32_t r1349 = (uint32_t)(x1351 - ((uint32_t)1ULL)); bool o1350 = r1349 > x1351;
                                                                        if (o1350) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 284, 83);
                                                                        uint32_t t1352 = r1349;
                                                                        uint32_t t1353 = F.l114;
                                                                        uint32_t x1356 = t1352;
                                                                        uint32_t r1354 = (uint32_t)(x1356 - t1353); bool o1355 = r1354 > x1356;
                                                                        if (o1355) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 284, 83);
                                                                        uint32_t t1357 = r1354;
                                                                        uint32_t r1358; bool o1359 = __builtin_mul_overflow(t1357, ((uint32_t)8ULL), &r1358);
                                                                        if (o1359) gm_trap("integer overflow in `*`", gm_srcicq0s9qknrke, 284, 82);
                                                                        uint32_t t1360 = r1358;
                                                                        unsigned __int128 t1361 = (unsigned __int128)t1360;
                                                                        unsigned __int128 n1362 = (unsigned __int128)t1361;
                                                                        if (n1362 >= 128) gm_trap_shift((uint64_t)n1362, "u128", gm_srcicq0s9qknrke, 284, 46);
                                                                        unsigned __int128 r1363 = (unsigned __int128)((unsigned __int128)t1346 << (int)n1362);
                                                                        bool o1364 = (unsigned __int128)(r1363 >> (int)n1362) != t1346;
                                                                        if (o1364) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 284, 46);
                                                                        unsigned __int128 t1365 = r1363;
                                                                        unsigned __int128 t1366 = (unsigned __int128)(t1337 | t1365);
                                                                        F.l105 = t1366;
                                                                        goto gm_lb199;
                                                                    }
gm_lb200:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 284, 21);
                                                                }
gm_lb199:;
                                                            }
gm_lb198:;
                                                            uint32_t t1367 = F.l113;
                                                            uint32_t t1368 = (uint32_t)((uint32_t)t1367 + (uint32_t)((uint32_t)1ULL));
                                                            F.l113 = t1368;
                                                        }
                                                    }
gm_lb196:;
                                                    goto gm_lb180;
                                                }
gm_lb195:;
                                                {
                                                    uint8_t t1369 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                                                    uint8_t t1370 = (uint8_t)(t1369 == ((uint8_t)35ULL));
                                                    if (!t1370) {
                                                        goto gm_lb201;
                                                    }
                                                    F.l116 = ((uint32_t)0ULL);
                                                    uint32_t t1371 = F.l102;
                                                    F.l115 = t1371;
                                                    {
                                                        for (;;) {
                                                            uint32_t t1373 = F.l116;
                                                            uint32_t t1374 = F.l115;
                                                            uint8_t t1375 = (t1373 < t1374);
                                                            if (!t1375) {
                                                                goto gm_lb202;
                                                            }
                                                            {
                                                                {
                                                                    {
                                                                        uint32_t t1376 = F.l116;
                                                                        F.l117 = t1376;
                                                                        gm_closure t1377 = F.l104;
                                                                        uint32_t t1378 = F.l117;
                                                                        gm_closure t1379 = t1377;
                                                                        gm_node *ccx1380 = t1379.cx;
                                                                        void * t1381 = t1379.code;
                                                                        uint8_t t1382;
                                                                        if (GM_PTR_TAGGED(t1381)) {
                                                                            t1382 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1381))(t1378);
                                                                        } else {
                                                                            t1382 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1381)(t1379.env, ccx1380, NULL, t1378);
                                                                        }
                                                                        if (gm_unw.kind) {
                                                                            goto gm_ll1372;
                                                                        }
                                                                        if (t1382) {
                                                                            unsigned __int128 t1383 = F.l105;
                                                                            uint32_t t1384 = F.l102;
                                                                            uint32_t x1387 = t1384;
                                                                            uint32_t r1385 = (uint32_t)(x1387 - ((uint32_t)1ULL)); bool o1386 = r1385 > x1387;
                                                                            if (o1386) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 287, 54);
                                                                            uint32_t t1388 = r1385;
                                                                            uint32_t t1389 = F.l117;
                                                                            uint32_t x1392 = t1388;
                                                                            uint32_t r1390 = (uint32_t)(x1392 - t1389); bool o1391 = r1390 > x1392;
                                                                            if (o1391) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 287, 54);
                                                                            uint32_t t1393 = r1390;
                                                                            unsigned __int128 t1394 = (unsigned __int128)t1393;
                                                                            unsigned __int128 n1395 = (unsigned __int128)t1394;
                                                                            if (n1395 >= 128) gm_trap_shift((uint64_t)n1395, "u128", gm_srcicq0s9qknrke, 287, 38);
                                                                            unsigned __int128 r1396 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n1395);
                                                                            bool o1397 = (unsigned __int128)(r1396 >> (int)n1395) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                                            if (o1397) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 287, 38);
                                                                            unsigned __int128 t1398 = r1396;
                                                                            unsigned __int128 t1399 = (unsigned __int128)(t1383 | t1398);
                                                                            F.l105 = t1399;
                                                                        }
                                                                        goto gm_lb205;
                                                                    }
gm_lb206:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 286, 32);
                                                                }
gm_lb205:;
                                                            }
gm_lb204:;
                                                            uint32_t t1400 = F.l116;
                                                            uint32_t t1401 = (uint32_t)((uint32_t)t1400 + (uint32_t)((uint32_t)1ULL));
                                                            F.l116 = t1401;
                                                        }
                                                    }
                                                    goto gm_ls1402;
gm_ll1372:;
                                                    if (gm_unw.frame == &F.h && gm_unw.label == 6) {
                                                    if (gm_unw.kind == GM_BREAK) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb202; }
                                                    if (gm_unw.kind == GM_CONTINUE) {
                                                    gm_unw.kind = GM_NONE; goto gm_lb204; }
                                                    }
                                                    goto gm_lad;
gm_ls1402:;
gm_lb202:;
                                                    goto gm_lb180;
                                                }
gm_lb201:;
                                                {
                                                    {
                                                        {
                                                            void * t1403 = GM_LD(void *, ((uint8_t *)&F.l9));
                                                            uint64_t t1404 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                                                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1404)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1404, gm_srcicq0s9qknrke, 290, 41);
                                                            uint8_t t1405 = GM_LD(uint8_t, ((((uint8_t *)t1403) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                                                            uint8_t t1406 = (uint8_t)(t1405 == ((uint8_t)0ULL));
                                                            if (!t1406) {
                                                                goto gm_lb209;
                                                            }
                                                            unsigned __int128 t1407 = GM_LD(unsigned __int128, ((((uint8_t *)t1403) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                                                            F.l118 = t1407;
                                                            {
                                                                void * t1408 = F.l0;
                                                                unsigned __int128 t1409 = F.l118;
                                                                void * t1410 = GM_LD(void *, ((uint8_t *)&F.l2));
                                                                uint64_t t1411 = GM_LD(uint64_t, (((uint8_t *)&F.l2) + 8));
                                                                if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1411)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1411, gm_srcicq0s9qknrke, 291, 53);
                                                                gm_t88rcucg1b7uk t1412 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t1410) + (uintptr_t)((uint64_t)1ULL) * 88));
                                                                gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l119, (void *)NULL, cx, NULL, t1408, t1409, t1412);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            F.l120 = ((uint32_t)0ULL);
                                                            {
                                                                uint8_t t1413 = gm_f_is_negative_k87pp3n(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l119)));
                                                                uint8_t t1414 = (uint8_t)!t1413;
                                                                if (t1414) {
                                                                    {
                                                                        uint32_t t1415 = F.l102;
                                                                        uint64_t t1416 = (uint64_t)t1415;
                                                                        gm_tbil905j7kv47 t1417 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l119));
                                                                        gm_tbil905j7kv47 t1418;
                                                                        gm_f_from_u64_ud13q5v_sso7d0d((void *)&t1418, (void *)NULL, cx, NULL, t1416);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tbil905j7kv47 t1419;
                                                                        gm_f_rem_ib4l1vl_sso7d0d((void *)&t1419, (void *)NULL, cx, NULL, &t1417, &t1418);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_tf5srh4mp4b3i t1420 = gm_f_to_u64_m01t1da(&t1419);
                                                                        F.l201 = t1420;
                                                                    }
                                                                    uint8_t t1421 = (uint8_t)((((uint8_t *)&F.l201))[8] != 0);
                                                                    if (t1421) {
                                                                        uint64_t t1422 = GM_LD(uint64_t, ((uint8_t *)&F.l201));
                                                                        F.l200 = t1422;
                                                                    } else {
                                                                        F.l200 = ((uint64_t)0ULL);
                                                                    }
                                                                    uint64_t t1423 = F.l200;
                                                                    uint32_t t1424 = (uint32_t)t1423;
                                                                    F.l120 = t1424;
                                                                }
                                                            }
                                                            gm_t15hmfia7l7vj t1425 = F.l1;
                                                            uint8_t t1426 = GM_LD(uint8_t, (((uint8_t *)&t1425) + 0));
                                                            uint8_t t1427 = (uint8_t)((t1426 == ((uint8_t)34ULL)));
                                                            gm_t15hmfia7l7vj t1428;
                                                            GM_ST(uint8_t, (uint8_t *)&t1428 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t1428 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t1428 + 4, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t1428 + 8, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t1428 + 0), ((uint8_t)34ULL));
                                                            if (t1427) {
                                                                uint32_t t1429 = F.l102;
                                                                uint32_t t1430 = F.l120;
                                                                uint32_t x1433 = t1429;
                                                                uint32_t r1431 = (uint32_t)(x1433 - t1430); bool o1432 = r1431 > x1433;
                                                                if (o1432) gm_trap("integer overflow in `-`", gm_srcicq0s9qknrke, 294, 43);
                                                                uint32_t t1434 = r1431;
                                                                uint32_t t1435 = F.l102;
                                                                if (t1435 == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 294, 42);
                                                                uint32_t t1436 = (uint32_t)(t1434 % t1435);
                                                                F.l120 = t1436;
                                                            }
                                                            F.l122 = ((uint32_t)0ULL);
                                                            uint32_t t1437 = F.l102;
                                                            F.l121 = t1437;
                                                            {
                                                                for (;;) {
                                                                    uint32_t t1439 = F.l122;
                                                                    uint32_t t1440 = F.l121;
                                                                    uint8_t t1441 = (t1439 < t1440);
                                                                    if (!t1441) {
                                                                        goto gm_lb210;
                                                                    }
                                                                    {
                                                                        {
                                                                            {
                                                                                uint32_t t1442 = F.l122;
                                                                                F.l123 = t1442;
                                                                                gm_closure t1443 = F.l104;
                                                                                uint32_t t1444 = F.l123;
                                                                                gm_closure t1445 = t1443;
                                                                                gm_node *ccx1446 = t1445.cx;
                                                                                void * t1447 = t1445.code;
                                                                                uint8_t t1448;
                                                                                if (GM_PTR_TAGGED(t1447)) {
                                                                                    t1448 = ((uint8_t (*)(uint32_t))GM_PTR_UNTAG(t1447))(t1444);
                                                                                } else {
                                                                                    t1448 = ((uint8_t (*)(void *, gm_node *, gm_node *, uint32_t))t1447)(t1445.env, ccx1446, NULL, t1444);
                                                                                }
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_ll1438;
                                                                                }
                                                                                if (t1448) {
                                                                                    unsigned __int128 t1449 = F.l105;
                                                                                    uint32_t t1450 = F.l123;
                                                                                    uint32_t t1451 = F.l120;
                                                                                    uint32_t r1452; bool o1453 = __builtin_add_overflow(t1450, t1451, &r1452);
                                                                                    if (o1453) gm_trap("integer overflow in `+`", gm_srcicq0s9qknrke, 297, 59);
                                                                                    uint32_t t1454 = r1452;
                                                                                    uint32_t t1455 = F.l102;
                                                                                    if (t1455 == 0) gm_trap("division by zero", gm_srcicq0s9qknrke, 297, 58);
                                                                                    uint32_t t1456 = (uint32_t)(t1454 % t1455);
                                                                                    unsigned __int128 t1457 = (unsigned __int128)t1456;
                                                                                    unsigned __int128 n1458 = (unsigned __int128)t1457;
                                                                                    if (n1458 >= 128) gm_trap_shift((uint64_t)n1458, "u128", gm_srcicq0s9qknrke, 297, 42);
                                                                                    unsigned __int128 r1459 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n1458);
                                                                                    bool o1460 = (unsigned __int128)(r1459 >> (int)n1458) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
                                                                                    if (o1460) gm_trap("integer overflow in `<<`", gm_srcicq0s9qknrke, 297, 42);
                                                                                    unsigned __int128 t1461 = r1459;
                                                                                    unsigned __int128 t1462 = (unsigned __int128)(t1449 | t1461);
                                                                                    F.l105 = t1462;
                                                                                }
                                                                                goto gm_lb213;
                                                                            }
gm_lb214:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 296, 21);
                                                                        }
gm_lb213:;
                                                                    }
gm_lb212:;
                                                                    uint32_t t1463 = F.l122;
                                                                    uint32_t t1464 = (uint32_t)((uint32_t)t1463 + (uint32_t)((uint32_t)1ULL));
                                                                    F.l122 = t1464;
                                                                }
                                                            }
                                                            goto gm_ls1465;
gm_ll1438:;
                                                            if (gm_unw.frame == &F.h && gm_unw.label == 7) {
                                                            if (gm_unw.kind == GM_BREAK) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb210; }
                                                            if (gm_unw.kind == GM_CONTINUE) {
                                                            gm_unw.kind = GM_NONE; goto gm_lb212; }
                                                            }
                                                            goto gm_lad;
gm_ls1465:;
gm_lb210:;
                                                            goto gm_lb208;
                                                        }
gm_lb209:;
                                                        {
                                                            void * t1466 = F.l0;
                                                            gm_tl874t2atnlh3 t1467 = F.l5;
                                                            gm_b16_8 t1468;
                                                            GM_ST(void *, (uint8_t *)&t1468, (void *)(gm_sv7lsha1e0i8r));
                                                            GM_ST(uintptr_t, (uint8_t *)&t1468 + 8, (uintptr_t)(12));
                                                            gm_t39uai1ajk3qv t1469;
                                                            gm_f_unsupported_2seq49l((void *)&t1469, t1466, GM_CONV(gm_cseahvg8v7p0vs, t1467), t1468);
                                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1469);
                                                            goto gm_fdone;
                                                        }
                                                    }
gm_lb208:;
                                                    goto gm_lb180;
                                                }
gm_lb207:;
                                                gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 264, 13);
                                            }
                                        }
gm_lb180:;
                                        void * t1470 = F.l0;
                                        unsigned __int128 t1471 = F.l105;
                                        gm_t88rcucg1b7uk t1472 = F.l11;
                                        unsigned __int128 t1473 = gm_f_wrap_bt8r149(t1470, t1471, GM_CONV(gm_csguankko4lmhd, t1472));
                                        gm_t6evimt84lndq t1474;
                                        GM_ST(uint8_t, (uint8_t *)&t1474 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t1474 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t1474 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1474 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1474 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t1474 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t1474 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t1474 + 16), t1473);
                                        memset(&F.l199, 0, sizeof F.l199);
                                        ((uint8_t *)&F.l199)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l199 + 16), t1474);
                                        goto gm_lb178;
                                    }
                                }
gm_lb179:;
                                void * t1475 = F.l0;
                                gm_tl874t2atnlh3 t1476 = F.l5;
                                gm_b16_8 t1477;
                                GM_ST(void *, (uint8_t *)&t1477, (void *)(gm_sv7lsha1e0i8r));
                                GM_ST(uintptr_t, (uint8_t *)&t1477 + 8, (uintptr_t)(12));
                                gm_t39uai1ajk3qv t1478;
                                gm_f_unsupported_2seq49l((void *)&t1478, t1475, GM_CONV(gm_cseahvg8v7p0vs, t1476), t1477);
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1478);
                                goto gm_fdone;
                                F.l199 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
                        }
gm_lb178:;
                        memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l199), 112);
                        goto gm_lb7;
                    }
                }
gm_lb169:;
                {
                    uint8_t t1479 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
                    uint8_t t1480 = (uint8_t)(t1479 == ((uint8_t)66ULL));
                    if (!t1480) {
                        goto gm_lb215;
                    }
                    {
                        {
                            void * t1481 = GM_LD(void *, ((uint8_t *)&F.l9));
                            uint64_t t1482 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                            if ((uintptr_t)((uint64_t)1ULL) >= (uintptr_t)(t1482)) gm_trap_index((uintptr_t)((uint64_t)1ULL), t1482, gm_srcicq0s9qknrke, 304, 26);
                            uint8_t t1483 = GM_LD(uint8_t, ((((uint8_t *)t1481) + (uintptr_t)((uint64_t)1ULL) * 48) + 0));
                            uint8_t t1484 = (uint8_t)(t1483 == ((uint8_t)0ULL));
                            if (!t1484) {
                                goto gm_lb217;
                            }
                            unsigned __int128 t1485 = GM_LD(unsigned __int128, ((((uint8_t *)t1481) + (uintptr_t)((uint64_t)1ULL) * 48) + 16));
                            F.l124 = t1485;
                            unsigned __int128 t1486 = F.l124;
                            uint64_t t1487 = (uint64_t)t1486;
                            uint64_t t1488 = (uint64_t)(((uint64_t)14695981039346656037ULL) ^ t1487);
                            F.l125 = t1488;
                            {
                                void * t1489 = F.l0;
                                gm_t88rcucg1b7uk t1490 = F.l11;
                                void * t1491 = (void *)((uint8_t *)&F.l125);
                                gm_tl874t2atnlh3 t1492 = F.l5;
                                gm_t6evimt84lndq t1493 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                gm_f_hash_value_j2e3sqh_sso7d0d((void *)&F.l203, (void *)NULL, cx, NULL, t1489, &t1493, t1490, t1491, t1492);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t1494 = (uint8_t)!((((uint8_t *)&F.l203))[0] != 0);
                            if (t1494) {
                            } else {
                                gm_t39uai1ajk3qv t1495 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&F.l203) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1495);
                                goto gm_fdone;
                            }
                            {
                                uint64_t t1496 = F.l125;
                                unsigned __int128 t1497 = (unsigned __int128)t1496;
                                gm_t6evimt84lndq t1498;
                                GM_ST(uint8_t, (uint8_t *)&t1498 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t1498 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t1498 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1498 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1498 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t1498 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t1498 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t1498 + 16), t1497);
                                memset(&F.l202, 0, sizeof F.l202);
                                ((uint8_t *)&F.l202)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&F.l202 + 16), t1498);
                            }
                            goto gm_lb216;
                        }
gm_lb217:;
                        {
                            void * t1499 = F.l0;
                            gm_tl874t2atnlh3 t1500 = F.l5;
                            gm_b16_8 t1501;
                            GM_ST(void *, (uint8_t *)&t1501, (void *)(gm_srffcdgl461h6));
                            GM_ST(uintptr_t, (uint8_t *)&t1501 + 8, (uintptr_t)(14));
                            gm_t39uai1ajk3qv t1502;
                            gm_f_unsupported_2seq49l((void *)&t1502, t1499, GM_CONV(gm_cseahvg8v7p0vs, t1500), t1501);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t1502);
                            goto gm_fdone;
                        }
                        F.l202 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb216:;
                    memmove(((uint8_t *)&F.l133), ((uint8_t *)&F.l202), 112);
                    goto gm_lb7;
                }
gm_lb215:;
                {
                    gm_t15hmfia7l7vj t1503 = F.l1;
                    F.l126 = t1503;
                    {
                        void * t1504 = F.l0;
                        gm_tl874t2atnlh3 t1505 = F.l5;
                        gm_t15hmfia7l7vj t1506 = F.l126;
                        gm_t9qn66h8f0ski t1507;
                        GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t1507 + 0), t1506);
                        gm_b16_8 t1508 = gm_f_format_o6d0gj1_sso7d0d((void *)NULL, cx, NULL, t1507);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t1509 = GM_LD(gm_b16_8, ((uint8_t *)&t1508));
                        gm_t39uai1ajk3qv t1510;
                        gm_f_unsupported_2seq49l((void *)&t1510, t1504, GM_CONV(gm_cseahvg8v7p0vs, t1505), t1509);
                        GM_ST(uint8_t, (uint8_t *)&F.l133 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&F.l133 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&F.l133 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&F.l133 + 8, 0);
                        ((uint8_t *)&F.l133)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&F.l133 + 16), t1510);
                    }
                    goto gm_lb7;
                }
gm_lb218:;
                gm_trap("no match arm matched the scrutinee", gm_srcicq0s9qknrke, 24, 5);
            }
        }
gm_lb7:;
    }
    {
        memmove(gm_out, ((uint8_t *)&F.l133), 112);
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
