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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ka98seaqmbc_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kf9so0oab5o_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kj45892ulfh_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; void * f2; } gm_ta612fil812pm;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint8_t f2; uint8_t pe[7]; } gm_tlcl4u558l6p5;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint64_t f0; uint32_t f1; uint8_t pe[4]; } gm_tn68el8d14vku;
typedef struct { uint8_t f0; uint8_t f1; uint8_t f2; } gm_toh0ootodhjue;
typedef struct { void * f0; uint8_t f1; uint8_t pe[7]; } gm_tsplfr33dsvji;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { void * f0; gm_t9805qtonbsag f1; uint32_t f2; uint8_t pe[4]; } gm_t083kd7b1kkag;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
typedef struct { gm_b16_8 f0; uint64_t f1; } gm_t3877pk7lv748;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t pe[3]; } gm_t3rcjibl8kkg4;
typedef struct { gm_tl874t2atnlh3 f0; uint32_t f1; } gm_t4p2m3in7evmc;
typedef struct { uint32_t f0; gm_tl874t2atnlh3 f1; void * f2; } gm_t6f9getr6gcpr;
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
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_tcc1rq4n1avb2 v0; } f1; } gm_te9hrk0u35rev;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tep2drsl9408b;
typedef struct { uint8_t f0; union { gm_toh0ootodhjue v0; } f1; } gm_tesaltf0mhcki;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; uint64_t f1; } gm_tfbnciphf3261;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; } gm_tfeab279c16rr;
typedef struct { gm_b16_8 f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tgabaikr08mjg;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; gm_b16_8 f5; gm_b16_8 f6; } gm_th2d9c7aju8hp;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { void * f0; uint64_t f1; gm_t88rcucg1b7uk f2; uint8_t pe[4]; } gm_thmtnsd6bt9t0;
typedef struct { gm_b16_8 f0; gm_t9qkh0rsooc8d f1; uint8_t pe[7]; } gm_tibupt4dmcqai;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_tf5srh4mp4b3i f1; uint8_t f2; uint8_t pe[7]; } gm_tjpqvfd72o62u;
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t f1; uint8_t pe[3]; } gm_tkn42u7na3t81;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_tlcl4u558l6p5) == 24 && _Alignof(gm_tlcl4u558l6p5) == 8 && offsetof(gm_tlcl4u558l6p5, f0) == 0 && offsetof(gm_tlcl4u558l6p5, f1) == 8 && offsetof(gm_tlcl4u558l6p5, f2) == 16, "layout of `(lo: ^Expr, hi: ^Expr, inclusive: bool)`");
typedef struct { void * f0; gm_b16_8 f1; uint8_t f2; uint8_t pe[7]; } gm_tlljg61a2ctgq;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
_Static_assert(sizeof(gm_tn68el8d14vku) == 16 && _Alignof(gm_tn68el8d14vku) == 8 && offsetof(gm_tn68el8d14vku, f0) == 0 && offsetof(gm_tn68el8d14vku, f1) == 8, "layout of `(usize, u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
_Static_assert(sizeof(gm_toh0ootodhjue) == 3 && _Alignof(gm_toh0ootodhjue) == 1 && offsetof(gm_toh0ootodhjue, f0) == 0 && offsetof(gm_toh0ootodhjue, f1) == 1 && offsetof(gm_toh0ootodhjue, f2) == 2, "layout of `Restr`");
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; } gm_tplpbqf3duvn3;
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_tl874t2atnlh3 f0; gm_t88rcucg1b7uk f1; } gm_trlabqsjjp0ds;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_tsplfr33dsvji) == 16 && _Alignof(gm_tsplfr33dsvji) == 8 && offsetof(gm_tsplfr33dsvji, f0) == 0 && offsetof(gm_tsplfr33dsvji, f1) == 8, "layout of `(expr: ^Expr, is_result: bool)`");
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_b16_8 f4; } gm_tud7oovfvnf43;
typedef struct { void * f0; uint32_t f1; gm_tl874t2atnlh3 f2; } gm_tupk62cr6lbdu;
_Static_assert(sizeof(gm_t083kd7b1kkag) == 24 && _Alignof(gm_t083kd7b1kkag) == 8 && offsetof(gm_t083kd7b1kkag, f0) == 0 && offsetof(gm_t083kd7b1kkag, f1) == 8 && offsetof(gm_t083kd7b1kkag, f2) == 16, "layout of `TryExpr`");
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { gm_t08olq97rscn3 f0; uint8_t f1; uint8_t pe[7]; } gm_t1s75i08qtptd;
_Static_assert(sizeof(gm_t3877pk7lv748) == 24 && _Alignof(gm_t3877pk7lv748) == 8 && offsetof(gm_t3877pk7lv748, f0) == 0 && offsetof(gm_t3877pk7lv748, f1) == 16, "layout of `(string, usize)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
_Static_assert(sizeof(gm_t3rcjibl8kkg4) == 12 && _Alignof(gm_t3rcjibl8kkg4) == 4 && offsetof(gm_t3rcjibl8kkg4, f0) == 0 && offsetof(gm_t3rcjibl8kkg4, f1) == 4 && offsetof(gm_t3rcjibl8kkg4, f2) == 8, "layout of `(a: Ty, b: Ty, negated: bool)`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[7]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_trqfvmjtt4sij f5; gm_th2lqbo77pvsc f6; } gm_t4gut2c9fj1kt;
_Static_assert(sizeof(gm_t4p2m3in7evmc) == 16 && _Alignof(gm_t4p2m3in7evmc) == 4 && offsetof(gm_t4p2m3in7evmc, f0) == 0 && offsetof(gm_t4p2m3in7evmc, f1) == 12, "layout of `(Span, u32)`");
_Static_assert(sizeof(gm_t6f9getr6gcpr) == 24 && _Alignof(gm_t6f9getr6gcpr) == 8 && offsetof(gm_t6f9getr6gcpr, f0) == 0 && offsetof(gm_t6f9getr6gcpr, f1) == 4 && offsetof(gm_t6f9getr6gcpr, f2) == 16, "layout of `Prechecked`");
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { gm_t6f9getr6gcpr f0; uint8_t f1; uint8_t pe[7]; } gm_t6o9qfcuqmagd;
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t79rbdv4rafe5) == 40 && _Alignof(gm_t79rbdv4rafe5) == 8 && offsetof(gm_t79rbdv4rafe5, f0) == 0 && offsetof(gm_t79rbdv4rafe5, f1) == 8 && offsetof(gm_t79rbdv4rafe5, f2) == 24, "layout of `Block`");
typedef struct { gm_tjpqvfd72o62u f0; uint8_t f1; uint8_t pe[7]; } gm_t8cc1mtbrhlpt;
_Static_assert(sizeof(gm_t8ghgl2jj0qha) == 16 && _Alignof(gm_t8ghgl2jj0qha) == 8 && offsetof(gm_t8ghgl2jj0qha, f0) == 0 && offsetof(gm_t8ghgl2jj0qha, f1) == 8, "layout of `(op: UnOp, operand: ^Expr)`");
_Static_assert(sizeof(gm_t8jsc4n9vp2ib) == 16 && _Alignof(gm_t8jsc4n9vp2ib) == 8 && offsetof(gm_t8jsc4n9vp2ib, f0) == 0 && offsetof(gm_t8jsc4n9vp2ib, f1) == 8, "layout of `(kind: Coercion, expr: ^Expr)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint64_t f0; gm_t0mglksrkfa5e f1; } gm_t8ta482bl6be0;
typedef struct { gm_tesaltf0mhcki f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tandvbt63uk7n;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
typedef struct { gm_b16_8 f0; gm_trqfvmjtt4sij f1; gm_trqfvmjtt4sij f2; gm_tl874t2atnlh3 f3; uint8_t f4; uint8_t p5[3]; void * f5; gm_b16_8 f6; void * f7; } gm_tblkd491pk4cr;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
typedef struct { gm_tnnjeerolos0a f0; gm_tnnjeerolos0a f1; } gm_tcf2f71ra2nps;
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
typedef struct { gm_tep2drsl9408b f0; uint8_t f1; uint8_t pe[7]; } gm_tdlpv0q69lov1;
_Static_assert(sizeof(gm_te9hrk0u35rev) == 12 && _Alignof(gm_te9hrk0u35rev) == 4 && offsetof(gm_te9hrk0u35rev, f0) == 0 && offsetof(gm_te9hrk0u35rev, f1) == 4, "layout of `Target`");
typedef struct { gm_te9hrk0u35rev f0; uint8_t p1[4]; void * f1; } gm_teo9d4mncjfdu;
_Static_assert(sizeof(gm_tep2drsl9408b) == 24 && _Alignof(gm_tep2drsl9408b) == 8 && offsetof(gm_tep2drsl9408b, f0) == 0 && offsetof(gm_tep2drsl9408b, f1) == 16, "layout of `(addr: string, t: Ty)`");
_Static_assert(sizeof(gm_tesaltf0mhcki) == 4 && _Alignof(gm_tesaltf0mhcki) == 1 && offsetof(gm_tesaltf0mhcki, f0) == 0 && offsetof(gm_tesaltf0mhcki, f1) == 1, "layout of `SoaOp`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; } gm_tet9guhev5r4u;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tfbnciphf3261) == 16 && _Alignof(gm_tfbnciphf3261) == 8 && offsetof(gm_tfbnciphf3261, f0) == 0 && offsetof(gm_tfbnciphf3261, f1) == 8, "layout of `(ty: Ty, bits: u64)`");
_Static_assert(sizeof(gm_tfeab279c16rr) == 48 && _Alignof(gm_tfeab279c16rr) == 8 && offsetof(gm_tfeab279c16rr, f0) == 0 && offsetof(gm_tfeab279c16rr, f1) == 16 && offsetof(gm_tfeab279c16rr, f2) == 32, "layout of `(string, []u8, string)`");
_Static_assert(sizeof(gm_tgabaikr08mjg) == 40 && _Alignof(gm_tgabaikr08mjg) == 8 && offsetof(gm_tgabaikr08mjg, f0) == 0 && offsetof(gm_tgabaikr08mjg, f1) == 16 && offsetof(gm_tgabaikr08mjg, f2) == 24, "layout of `Block`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2d9c7aju8hp) == 112 && _Alignof(gm_th2d9c7aju8hp) == 8 && offsetof(gm_th2d9c7aju8hp, f0) == 0 && offsetof(gm_th2d9c7aju8hp, f1) == 16 && offsetof(gm_th2d9c7aju8hp, f2) == 32 && offsetof(gm_th2d9c7aju8hp, f3) == 48 && offsetof(gm_th2d9c7aju8hp, f4) == 64 && offsetof(gm_th2d9c7aju8hp, f5) == 80 && offsetof(gm_th2d9c7aju8hp, f6) == 96, "layout of `(string, string, string, string, string, string, string)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_thmtnsd6bt9t0) == 24 && _Alignof(gm_thmtnsd6bt9t0) == 8 && offsetof(gm_thmtnsd6bt9t0, f0) == 0 && offsetof(gm_thmtnsd6bt9t0, f1) == 8 && offsetof(gm_thmtnsd6bt9t0, f2) == 16, "layout of `(d: ^const Expr, module: usize, struct_ty: Ty)`");
_Static_assert(sizeof(gm_tibupt4dmcqai) == 24 && _Alignof(gm_tibupt4dmcqai) == 8 && offsetof(gm_tibupt4dmcqai, f0) == 0 && offsetof(gm_tibupt4dmcqai, f1) == 16, "layout of `StrLit`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
typedef struct { void * f0; gm_t08olq97rscn3 f1; } gm_tioie2ju3q4ul;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t88rcucg1b7uk f2; uint64_t f3; void * f4; gm_tkn42u7na3t81 f5; uint64_t f6; void * f7; gm_t9qkh0rsooc8d f8; uint8_t p9[7]; void * f9; } gm_tjcptv9sagfq8;
_Static_assert(sizeof(gm_tjpqvfd72o62u) == 32 && _Alignof(gm_tjpqvfd72o62u) == 8 && offsetof(gm_tjpqvfd72o62u, f0) == 0 && offsetof(gm_tjpqvfd72o62u, f1) == 8 && offsetof(gm_tjpqvfd72o62u, f2) == 24, "layout of `SoaInfo`");
typedef struct { uint64_t f0; gm_tep2drsl9408b f1; } gm_tjvm1fbs3qbum;
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tkn42u7na3t81) == 8 && _Alignof(gm_tkn42u7na3t81) == 4 && offsetof(gm_tkn42u7na3t81, f0) == 0 && offsetof(gm_tkn42u7na3t81, f1) == 4, "layout of `?Ty`");
typedef struct { gm_t15hmfia7l7vj f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tljc3t68rn7vt;
_Static_assert(sizeof(gm_tlljg61a2ctgq) == 32 && _Alignof(gm_tlljg61a2ctgq) == 8 && offsetof(gm_tlljg61a2ctgq, f0) == 0 && offsetof(gm_tlljg61a2ctgq, f1) == 8 && offsetof(gm_tlljg61a2ctgq, f2) == 24, "layout of `(callee: ^Expr, args: []Arg, trailing_comma: bool)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
typedef struct { gm_th2lqbo77pvsc f0; void * f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tm7a6rksvs6n5;
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_tkaapcii86udk f0; uint64_t f1; } gm_to6glrduves6o;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t p2[7]; gm_tf5srh4mp4b3i f2; gm_tkn42u7na3t81 f3; } gm_tpautr4br7h3l;
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_tplpbqf3duvn3) == 8 && _Alignof(gm_tplpbqf3duvn3) == 4 && offsetof(gm_tplpbqf3duvn3, f0) == 0 && offsetof(gm_tplpbqf3duvn3, f1) == 4, "layout of `WithSlot`");
typedef struct { gm_th2lqbo77pvsc f0; void * f1; } gm_tpouv9r7lrri2;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
typedef struct { gm_ts6oqppjh0ba3 f0; uint8_t p1[6]; void * f1; void * f2; } gm_trl9d7m1k5lbd;
_Static_assert(sizeof(gm_trlabqsjjp0ds) == 16 && _Alignof(gm_trlabqsjjp0ds) == 4 && offsetof(gm_trlabqsjjp0ds, f0) == 0 && offsetof(gm_trlabqsjjp0ds, f1) == 12, "layout of `(Span, Ty)`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
typedef struct { gm_t6j6smj7qoctu f0; uint8_t f1; uint8_t pe[7]; } gm_ttu09lij36f8c;
_Static_assert(sizeof(gm_tud7oovfvnf43) == 80 && _Alignof(gm_tud7oovfvnf43) == 8 && offsetof(gm_tud7oovfvnf43, f0) == 0 && offsetof(gm_tud7oovfvnf43, f1) == 16 && offsetof(gm_tud7oovfvnf43, f2) == 32 && offsetof(gm_tud7oovfvnf43, f3) == 48 && offsetof(gm_tud7oovfvnf43, f4) == 64, "layout of `(string, string, string, string, string)`");
_Static_assert(sizeof(gm_tupk62cr6lbdu) == 24 && _Alignof(gm_tupk62cr6lbdu) == 8 && offsetof(gm_tupk62cr6lbdu, f0) == 0 && offsetof(gm_tupk62cr6lbdu, f1) == 8 && offsetof(gm_tupk62cr6lbdu, f2) == 12, "layout of `(base: ^Expr, index: u32, index_span: Span)`");
_Static_assert(sizeof(gm_t1s75i08qtptd) == 40 && _Alignof(gm_t1s75i08qtptd) == 8 && offsetof(gm_t1s75i08qtptd, f0) == 0 && offsetof(gm_t1s75i08qtptd, f1) == 32, "layout of `?Ident`");
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t4gut2c9fj1kt) == 184 && _Alignof(gm_t4gut2c9fj1kt) == 8 && offsetof(gm_t4gut2c9fj1kt, f0) == 0 && offsetof(gm_t4gut2c9fj1kt, f1) == 8 && offsetof(gm_t4gut2c9fj1kt, f2) == 24 && offsetof(gm_t4gut2c9fj1kt, f3) == 40 && offsetof(gm_t4gut2c9fj1kt, f4) == 80 && offsetof(gm_t4gut2c9fj1kt, f5) == 120 && offsetof(gm_t4gut2c9fj1kt, f6) == 160, "layout of `Diagnostic`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { unsigned __int128 v0; double v1; uint8_t v2; void * v3; gm_tkaapcii86udk v4; gm_to6glrduves6o v5; void * v6; void * v7; void * v8; gm_ttggq7ng4kp3p v9; uint32_t v10; gm_ttggq7ng4kp3p v11; gm_ttggq7ng4kp3p v12; } f1; } gm_t6evimt84lndq;
_Static_assert(sizeof(gm_t6o9qfcuqmagd) == 32 && _Alignof(gm_t6o9qfcuqmagd) == 8 && offsetof(gm_t6o9qfcuqmagd, f0) == 0 && offsetof(gm_t6o9qfcuqmagd, f1) == 24, "layout of `?Prechecked`");
_Static_assert(sizeof(gm_t8cc1mtbrhlpt) == 40 && _Alignof(gm_t8cc1mtbrhlpt) == 8 && offsetof(gm_t8cc1mtbrhlpt, f0) == 0 && offsetof(gm_t8cc1mtbrhlpt, f1) == 32, "layout of `?SoaInfo`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8ta482bl6be0) == 48 && _Alignof(gm_t8ta482bl6be0) == 8 && offsetof(gm_t8ta482bl6be0, f0) == 0 && offsetof(gm_t8ta482bl6be0, f1) == 8, "layout of `(usize, FieldDef)`");
_Static_assert(sizeof(gm_tandvbt63uk7n) == 24 && _Alignof(gm_tandvbt63uk7n) == 8 && offsetof(gm_tandvbt63uk7n, f0) == 0 && offsetof(gm_tandvbt63uk7n, f1) == 8, "layout of `(op: SoaOp, args: []Expr)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tblkd491pk4cr) == 144 && _Alignof(gm_tblkd491pk4cr) == 8 && offsetof(gm_tblkd491pk4cr, f0) == 0 && offsetof(gm_tblkd491pk4cr, f1) == 16 && offsetof(gm_tblkd491pk4cr, f2) == 56 && offsetof(gm_tblkd491pk4cr, f3) == 96 && offsetof(gm_tblkd491pk4cr, f4) == 108 && offsetof(gm_tblkd491pk4cr, f5) == 112 && offsetof(gm_tblkd491pk4cr, f6) == 120 && offsetof(gm_tblkd491pk4cr, f7) == 136, "layout of `MonoCx`");
_Static_assert(sizeof(gm_tcf2f71ra2nps) == 16 && _Alignof(gm_tcf2f71ra2nps) == 4 && offsetof(gm_tcf2f71ra2nps, f0) == 0 && offsetof(gm_tcf2f71ra2nps, f1) == 8, "layout of `(ArrayKind, ArrayKind)`");
typedef struct { gm_t1s75i08qtptd f0; void * f1; } gm_tchr52g0ema53;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdlpv0q69lov1) == 32 && _Alignof(gm_tdlpv0q69lov1) == 8 && offsetof(gm_tdlpv0q69lov1, f0) == 0 && offsetof(gm_tdlpv0q69lov1, f1) == 24, "layout of `?(variants: []VariantDef, tag: Ty)`");
_Static_assert(sizeof(gm_teo9d4mncjfdu) == 24 && _Alignof(gm_teo9d4mncjfdu) == 8 && offsetof(gm_teo9d4mncjfdu, f0) == 0 && offsetof(gm_teo9d4mncjfdu, f1) == 16, "layout of `BreakExpr`");
_Static_assert(sizeof(gm_tet9guhev5r4u) == 56 && _Alignof(gm_tet9guhev5r4u) == 8 && offsetof(gm_tet9guhev5r4u, f0) == 0 && offsetof(gm_tet9guhev5r4u, f1) == 32, "layout of `IntrinsicExpr`");
_Static_assert(sizeof(gm_tioie2ju3q4ul) == 40 && _Alignof(gm_tioie2ju3q4ul) == 8 && offsetof(gm_tioie2ju3q4ul, f0) == 0 && offsetof(gm_tioie2ju3q4ul, f1) == 8, "layout of `(base: ^Expr, name: Ident)`");
_Static_assert(sizeof(gm_tjcptv9sagfq8) == 88 && _Alignof(gm_tjcptv9sagfq8) == 8 && offsetof(gm_tjcptv9sagfq8, f0) == 0 && offsetof(gm_tjcptv9sagfq8, f1) == 16 && offsetof(gm_tjcptv9sagfq8, f2) == 28 && offsetof(gm_tjcptv9sagfq8, f3) == 32 && offsetof(gm_tjcptv9sagfq8, f4) == 40 && offsetof(gm_tjcptv9sagfq8, f5) == 48 && offsetof(gm_tjcptv9sagfq8, f6) == 56 && offsetof(gm_tjcptv9sagfq8, f7) == 64 && offsetof(gm_tjcptv9sagfq8, f8) == 72 && offsetof(gm_tjcptv9sagfq8, f9) == 80, "layout of `ConstDef`");
typedef struct { void * f0; gm_t1s75i08qtptd f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tjmgfr376jbv2;
_Static_assert(sizeof(gm_tjvm1fbs3qbum) == 32 && _Alignof(gm_tjvm1fbs3qbum) == 8 && offsetof(gm_tjvm1fbs3qbum, f0) == 0 && offsetof(gm_tjvm1fbs3qbum, f1) == 8, "layout of `(usize, SourceField)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tljc3t68rn7vt) == 32 && _Alignof(gm_tljc3t68rn7vt) == 8 && offsetof(gm_tljc3t68rn7vt, f0) == 0 && offsetof(gm_tljc3t68rn7vt, f1) == 16, "layout of `(op: Builtin, args: []Expr)`");
_Static_assert(sizeof(gm_tm7a6rksvs6n5) == 48 && _Alignof(gm_tm7a6rksvs6n5) == 8 && offsetof(gm_tm7a6rksvs6n5, f0) == 0 && offsetof(gm_tm7a6rksvs6n5, f1) == 24 && offsetof(gm_tm7a6rksvs6n5, f2) == 32, "layout of `TuplePart`");
_Static_assert(sizeof(gm_to6glrduves6o) == 32 && _Alignof(gm_to6glrduves6o) == 8 && offsetof(gm_to6glrduves6o, f0) == 0 && offsetof(gm_to6glrduves6o, f1) == 24, "layout of `(start: Place, len: u64)`");
_Static_assert(sizeof(gm_tpautr4br7h3l) == 48 && _Alignof(gm_tpautr4br7h3l) == 8 && offsetof(gm_tpautr4br7h3l, f0) == 0 && offsetof(gm_tpautr4br7h3l, f1) == 16 && offsetof(gm_tpautr4br7h3l, f2) == 24 && offsetof(gm_tpautr4br7h3l, f3) == 40, "layout of `StructDef`");
_Static_assert(sizeof(gm_tpouv9r7lrri2) == 32 && _Alignof(gm_tpouv9r7lrri2) == 8 && offsetof(gm_tpouv9r7lrri2, f0) == 0 && offsetof(gm_tpouv9r7lrri2, f1) == 24, "layout of `SpreadPart`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
_Static_assert(sizeof(gm_trl9d7m1k5lbd) == 24 && _Alignof(gm_trl9d7m1k5lbd) == 8 && offsetof(gm_trl9d7m1k5lbd, f0) == 0 && offsetof(gm_trl9d7m1k5lbd, f1) == 8 && offsetof(gm_trl9d7m1k5lbd, f2) == 16, "layout of `(op: BinOp, lhs: ^Expr, rhs: ^Expr)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_ttu09lij36f8c) == 40 && _Alignof(gm_ttu09lij36f8c) == 8 && offsetof(gm_ttu09lij36f8c, f0) == 0 && offsetof(gm_ttu09lij36f8c, f1) == 32, "layout of `?Split`");
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_t6evimt84lndq) == 48 && _Alignof(gm_t6evimt84lndq) == 16 && offsetof(gm_t6evimt84lndq, f0) == 0 && offsetof(gm_t6evimt84lndq, f1) == 16, "layout of `Value`");
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tchr52g0ema53) == 48 && _Alignof(gm_tchr52g0ema53) == 8 && offsetof(gm_tchr52g0ema53, f0) == 0 && offsetof(gm_tchr52g0ema53, f1) == 40, "layout of `BreakExpr`");
typedef struct { gm_tlehlk3mrhb8h f0; gm_tlehlk3mrhb8h f1; } gm_tgepqu6jc57fg;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; void * v1; gm_tibupt4dmcqai v2; uint8_t v3; gm_t08olq97rscn3 v4; gm_t08olq97rscn3 v5; void * v6; gm_b16_8 v7; void * v8; gm_t8ghgl2jj0qha v9; gm_trl9d7m1k5lbd v10; gm_tjmgfr376jbv2 v11; void * v12; gm_t3mf58gv9kf3n v13; void * v14; gm_tlljg61a2ctgq v15; gm_t3mf58gv9kf3n v16; gm_tao63pk3r18v5 v17; gm_tioie2ju3q4ul v18; gm_tupk62cr6lbdu v19; void * v20; gm_tgtub0v94d5u5 v21; gm_tgtub0v94d5u5 v22; gm_tgtub0v94d5u5 v23; gm_t3mf58gv9kf3n v24; gm_t3mf58gv9kf3n v25; void * v26; void * v27; void * v28; void * v29; void * v30; gm_tpe1hv3fekn05 v31; void * v32; void * v33; gm_tibupt4dmcqai v34; void * v35; void * v36; void * v37; void * v38; void * v39; gm_t79rbdv4rafe5 v40; void * v41; gm_tchr52g0ema53 v42; gm_t1s75i08qtptd v43; gm_t3mf58gv9kf3n v44; gm_tet9guhev5r4u v45; } f1; } gm_tgred596vnmpr;
_Static_assert(sizeof(gm_tjmgfr376jbv2) == 64 && _Alignof(gm_tjmgfr376jbv2) == 8 && offsetof(gm_tjmgfr376jbv2, f0) == 0 && offsetof(gm_tjmgfr376jbv2, f1) == 8 && offsetof(gm_tjmgfr376jbv2, f2) == 48 && offsetof(gm_tjmgfr376jbv2, f3) == 56, "layout of `ElseExpr`");
typedef struct { gm_t6evimt84lndq f0; uint8_t f1; uint8_t pe[15]; } gm_tjoi8o798ne9k;
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { gm_b16_8 f0; gm_tkn42u7na3t81 f1; gm_tbil905j7kv47 f2; } gm_tn8h8p6g79tcs;
typedef struct { gm_tsth9qu1dv0g3 f0; gm_b16_8 f1; } gm_to76jli3bqddq;
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
typedef struct { gm_tbil905j7kv47 f0; uint8_t f1; uint8_t pe[7]; } gm_tttf9il9dihkp;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; double v1; void * v2; uint8_t v3; gm_b16_8 v4; gm_b16_8 v5; uint32_t v6; gm_tkn42u7na3t81 v7; gm_tfbnciphf3261 v8; gm_tkn42u7na3t81 v9; gm_t88rcucg1b7uk v10; gm_t3rcjibl8kkg4 v11; gm_t08olq97rscn3 v12; uint32_t v13; gm_tcc1rq4n1avb2 v14; gm_t3877pk7lv748 v15; void * v16; gm_tbl8il92l97ut v17; gm_tlcl4u558l6p5 v18; gm_tao63pk3r18v5 v19; void * v20; void * v21; void * v22; void * v23; void * v24; uint32_t v25; uint32_t v26; uint32_t v27; gm_t8ghgl2jj0qha v28; gm_trl9d7m1k5lbd v29; gm_ta612fil812pm v30; gm_t8jsc4n9vp2ib v31; gm_tljc3t68rn7vt v32; gm_to76jli3bqddq v33; gm_b16_8 v34; gm_b16_8 v35; void * v36; gm_ttggq7ng4kp3p v37; void * v38; gm_tsplfr33dsvji v39; gm_t3dcoc7077t1q v40; gm_t083kd7b1kkag v41; gm_tlcl4u558l6p5 v42; gm_tkaapcii86udk v43; gm_tlcl4u558l6p5 v44; void * v45; gm_trl2khmuphncd v46; gm_t710lsrq1m8gk v47; gm_teo9d4mncjfdu v48; gm_te9hrk0u35rev v49; gm_ttggq7ng4kp3p v50; void * v51; gm_t3mf58gv9kf3n v52; void * v53; void * v54; void * v55; void * v56; gm_tandvbt63uk7n v57; gm_t710lsrq1m8gk v58; } f1; } gm_t2utdmquh0c0o;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_tgred596vnmpr f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_t5si4verbkncp;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
_Static_assert(sizeof(gm_tgepqu6jc57fg) == 112 && _Alignof(gm_tgepqu6jc57fg) == 8 && offsetof(gm_tgepqu6jc57fg, f0) == 0 && offsetof(gm_tgepqu6jc57fg, f1) == 56, "layout of `(TyKind, TyKind)`");
_Static_assert(sizeof(gm_tgred596vnmpr) == 72 && _Alignof(gm_tgred596vnmpr) == 8 && offsetof(gm_tgred596vnmpr, f0) == 0 && offsetof(gm_tgred596vnmpr, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_tjoi8o798ne9k) == 64 && _Alignof(gm_tjoi8o798ne9k) == 16 && offsetof(gm_tjoi8o798ne9k, f0) == 0 && offsetof(gm_tjoi8o798ne9k, f1) == 48, "layout of `?Value`");
_Static_assert(sizeof(gm_tn8h8p6g79tcs) == 72 && _Alignof(gm_tn8h8p6g79tcs) == 8 && offsetof(gm_tn8h8p6g79tcs, f0) == 0 && offsetof(gm_tn8h8p6g79tcs, f1) == 16 && offsetof(gm_tn8h8p6g79tcs, f2) == 24, "layout of `VariantDef`");
_Static_assert(sizeof(gm_to76jli3bqddq) == 56 && _Alignof(gm_to76jli3bqddq) == 8 && offsetof(gm_to76jli3bqddq, f0) == 0 && offsetof(gm_to76jli3bqddq, f1) == 40, "layout of `(callee: Callee, args: []Expr)`");
typedef struct { uint64_t f0; gm_tn8h8p6g79tcs f1; } gm_tr07c0cocqm1g;
_Static_assert(sizeof(gm_tttf9il9dihkp) == 56 && _Alignof(gm_tttf9il9dihkp) == 8 && offsetof(gm_tttf9il9dihkp, f0) == 0 && offsetof(gm_tttf9il9dihkp, f1) == 48, "layout of `?Int`");
_Static_assert(sizeof(gm_t2utdmquh0c0o) == 64 && _Alignof(gm_t2utdmquh0c0o) == 8 && offsetof(gm_t2utdmquh0c0o, f0) == 0 && offsetof(gm_t2utdmquh0c0o, f1) == 8, "layout of `ExprKind`");
_Static_assert(sizeof(gm_t5si4verbkncp) == 96 && _Alignof(gm_t5si4verbkncp) == 8 && offsetof(gm_t5si4verbkncp, f0) == 0 && offsetof(gm_t5si4verbkncp, f1) == 8 && offsetof(gm_t5si4verbkncp, f2) == 80, "layout of `Expr`");
typedef struct { gm_t08olq97rscn3 f0; gm_t5si4verbkncp f1; } gm_tjtk8h3nu7tan;
_Static_assert(sizeof(gm_tr07c0cocqm1g) == 80 && _Alignof(gm_tr07c0cocqm1g) == 8 && offsetof(gm_tr07c0cocqm1g, f0) == 0 && offsetof(gm_tr07c0cocqm1g, f1) == 8, "layout of `(usize, VariantDef)`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t2utdmquh0c0o f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tu9od693vb52r;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t5si4verbkncp v0; gm_tjtk8h3nu7tan v1; gm_t5si4verbkncp v2; } f1; } gm_t7gks08e82ne4;
_Static_assert(sizeof(gm_tjtk8h3nu7tan) == 128 && _Alignof(gm_tjtk8h3nu7tan) == 8 && offsetof(gm_tjtk8h3nu7tan, f0) == 0 && offsetof(gm_tjtk8h3nu7tan, f1) == 32, "layout of `(name: Ident, value: Expr)`");
_Static_assert(sizeof(gm_tu9od693vb52r) == 88 && _Alignof(gm_tu9od693vb52r) == 8 && offsetof(gm_tu9od693vb52r, f0) == 0 && offsetof(gm_tu9od693vb52r, f1) == 8 && offsetof(gm_tu9od693vb52r, f2) == 72, "layout of `Expr`");
_Static_assert(sizeof(gm_t7gks08e82ne4) == 136 && _Alignof(gm_t7gks08e82ne4) == 8 && offsetof(gm_t7gks08e82ne4, f0) == 0 && offsetof(gm_t7gks08e82ne4, f1) == 8, "layout of `ArgKind`");
typedef struct { gm_t7gks08e82ne4 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_tghiimnea794m;
_Static_assert(sizeof(gm_tghiimnea794m) == 152 && _Alignof(gm_tghiimnea794m) == 8 && offsetof(gm_tghiimnea794m, f0) == 0 && offsetof(gm_tghiimnea794m, f1) == 136, "layout of `Arg`");
struct gm_fr_bind_temp_sa5rcbr {
    gm_frame h;
    void * ret;
};
struct gm_fr_block_typed_e7svg7n {
    gm_frame h;
    void * ret;
};
struct gm_fr_clear_4qp22g2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_coercion_steps_ibqvhta {
    gm_frame h;
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_const_id_2mlh0og {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_construct_struct_ve6tb88 {
    gm_frame h;
    gm_trqfvmjtt4sij l9; /* stmts */
    gm_trqfvmjtt4sij l10; /* slots */
    gm_trqfvmjtt4sij l11; /* explicit */
    gm_trqfvmjtt4sij l14; /* written */
    gm_tghiimnea794m l18; /* arg */
    gm_t5si4verbkncp l19; /* e */
    gm_t5si4verbkncp l21; /* e */
    gm_t0mglksrkfa5e l26; /* f */
    gm_t5si4verbkncp l29; /* e */
    gm_t0mglksrkfa5e l46; /* f */
    gm_trqfvmjtt4sij l57; /* values */
    void * ret;
};
struct gm_fr_construct_tuple_6ee5ejf {
    gm_frame h;
    gm_trqfvmjtt4sij l6; /* slots */
    gm_tghiimnea794m l13; /* a */
    gm_trqfvmjtt4sij l14; /* stmts */
    gm_t5si4verbkncp l16; /* e */
    gm_tghiimnea794m l24; /* arg */
    gm_trqfvmjtt4sij l25; /* parts */
    gm_t5si4verbkncp l26; /* e */
    gm_t5si4verbkncp l28; /* e */
    gm_t5si4verbkncp l30; /* e */
    gm_tm7a6rksvs6n5 l37; /* part */
    gm_trqfvmjtt4sij l41; /* values */
    void * ret;
};
struct gm_fr_construct_variant_o6is81c {
    gm_frame h;
    gm_tn8h8p6g79tcs l10; /* v */
    gm_t5si4verbkncp l18; /* x */
    void * ret;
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
struct gm_fr_default_for_instance_hujhr3b {
    gm_frame h;
    gm_t6evimt84lndq l8; /* value */
    void * ret;
};
struct gm_fr_default_value_lo723gi {
    gm_frame h;
    gm_tbil905j7kv47 l11; /* v */
    gm_t5sshbe29di0m l13; /* r */
    void * ret;
};
struct gm_fr_emit_dph5v1e {
    gm_frame h;
    gm_t4gut2c9fj1kt l1; /* d */
    gm_b0_1 ret;
};
struct gm_fr_empty_slice_3bkup2l {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_6trg8r7 {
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
struct gm_fr_empty_slice_8fnsr5h {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_8q3kspo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_b8btuen {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_crpekm1 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_dtfif5p {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_g3tddrb_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ose1ba9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s1lbe5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s65n31g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_vj3ckdj_2 {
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
struct gm_fr_error_expr_o6qt7e2 {
    gm_frame h;
    void * ret;
};
struct gm_fr_error_ki8i3k6 {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_field_default_4ssmakm {
    gm_frame h;
    gm_tpautr4br7h3l l9; /* def */
    void * ret;
};
struct gm_fr_field_default_expr_tqfuiff {
    gm_frame h;
    void * ret;
};
struct gm_fr_field_value_19vleud {
    gm_frame h;
    void * ret;
};
struct gm_fr_file_o15fqku {
    gm_frame h;
    void * ret;
};
struct gm_fr_float_value_cr4h9gi {
    gm_frame h;
    gm_t5sshbe29di0m l1; /* r */
    void * ret;
};
struct gm_fr_format_08c4erh {
    gm_frame h;
    gm_tud7oovfvnf43 l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_0o3uitj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_0o67o8r {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_1e409ou {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_3tnlp8q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_56u2kan {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6fdilsr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_6nmb3uf {
    gm_frame h;
    gm_tfeab279c16rr l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_7her5m9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_843cvhd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9i81nmj {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_9tg469g {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_a07tfib {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_adtncrl {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ahgk48j {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bbsjt91 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_bm4rhr0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_e1r9br2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_i5q75si {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_j4le8o0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ktbu9b9 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_l002mid {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_lc07prd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_s1oodgm {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_ska3sag {
    gm_frame h;
    gm_th2d9c7aju8hp l0; /* args */
    gm_b16_8 ret;
};
struct gm_fr_format_t8pf89n {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_from_int_ofjuoqh {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* i */
    gm_t5sshbe29di0m ret;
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
struct gm_fr_get_70u6hjs {
    gm_frame h;
    void * ret;
};
struct gm_fr_get_pk8ncss {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_has_infer_3o82a0b {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_has_param_u9t0efs {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_instance_default_1g2i0um {
    gm_frame h;
    gm_trqfvmjtt4sij l9; /* map */
    gm_trqfvmjtt4sij l14; /* locals */
    gm_tblkd491pk4cr l15; /* mc */
    void * ret;
};
struct gm_fr_integer_limit_60t3fsg {
    gm_frame h;
    gm_tlehlk3mrhb8h l5; /* kind */
    gm_tbil905j7kv47 l9; /* v */
    gm_t4gut2c9fj1kt l12; /* e */
    gm_t4gut2c9fj1kt l14; /* e */
    gm_t4gut2c9fj1kt l15; /* d */
    void * ret;
};
struct gm_fr_is_error_8k27gd1 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_plain_data_ej4mh2m {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_zero_5aept6u {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    uint8_t ret;
};
struct gm_fr_is_zero_8tcct9o {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint8_t ret;
};
struct gm_fr_is_zero_clc4rna {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_5dhgg4i {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_5kthfl8 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7gsrufb {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7l73vjb {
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
struct gm_fr_list_oalq03d {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_p9s2t99 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_pmp06kq {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s83jn2q {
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
struct gm_fr_literal_default_b5porrp {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_mentions_error_37knu7r {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_mk_9bc97fd {
    gm_frame h;
    gm_t2utdmquh0c0o l1; /* kind */
    void * ret;
};
struct gm_fr_neg_0u9uqg6 {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    gm_t5sshbe29di0m ret;
};
struct gm_fr_neg_agd5c5k {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_neg_qphmfdv {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_one_expr_q6kn0hn {
    gm_frame h;
    gm_trqfvmjtt4sij l1; /* l */
    gm_b16_8 ret;
};
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_push_9a0n4ld {
    gm_frame h;
    gm_tm7a6rksvs6n5 l1; /* x */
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
struct gm_fr_push_h69n5fi {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_lh6r7ic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_lnebar3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_r2k6rjf {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_ucgmlo2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vd1290p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_1sqb3ir {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_52486fh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_61fb705_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_gp456bk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h08har5_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j7fb9h1 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_r58peti {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_report_eardf07 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_same_kind_i0329tq {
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
struct gm_fr_spread_fill_c0kc3v9 {
    gm_frame h;
    gm_t5si4verbkncp l3; /* x */
    void * ret;
};
struct gm_fr_spread_source_fields_5csral7 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_t0mglksrkfa5e l13; /* f */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_strip_wrappers_e5thpib {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_temp_ilbvj8q {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_template_9o92cvv {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_to_float_o1iop8t {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* r */
    double ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqb2ul45tidi(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) uint32_t gm_f_add_const_8u8b1ja(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_add_const_8u8b1ja_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_fix_0gkcr4c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_tl874t2atnlh3 a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_adt_instance_args_umks9ut(void *gm_out, void * a0, uint32_t a1);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_tkn42u7na3t81 gm_f_bits_struct_ty_l1kjtap(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_block_typed_e7svg7n_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, gm_b16_8 a1, void * a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) void gm_f_clear_4qp22g2(void * a0);
__attribute__((aligned(4))) void * gm_f_clone_expr_af0u1qc(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_clone_expr_af0u1qc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_coerce_sudc6c1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_coercion_steps_ibqvhta_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) void * gm_f_construct_struct_ve6tb88(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_construct_struct_ve6tb88_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_construct_tuple_6ee5ejf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_construct_tuple_6ee5ejf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void * gm_f_construct_variant_o6is81c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, const void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_construct_variant_o6is81c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, const void * a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) uint8_t gm_f_default_const_k60bpu4(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) uint8_t gm_f_default_const_k60bpu4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_default_for_instance_hujhr3b(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint32_t a3, void * a4);
__attribute__((aligned(4))) void * gm_f_default_for_instance_hujhr3b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint32_t a3, void * a4);
__attribute__((aligned(4))) void * gm_f_default_value_lo723gi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_default_value_lo723gi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_emit_dph5v1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3bkup2l(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6trg8r7(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8fnsr5h(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8q3kspo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_b8btuen(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_crpekm1(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dtfif5p(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_g3tddrb_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ose1ba9(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s65n31g(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_vj3ckdj_2(void);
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
__attribute__((aligned(4))) void gm_f_evaluate_ukvgal2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) void gm_f_evaluate_ukvgal2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) void * gm_f_expr_vmp704u_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_tkn42u7na3t81 a2);
__attribute__((aligned(4))) void * gm_f_field_default_4ssmakm(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void * gm_f_field_default_4ssmakm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) void * gm_f_field_default_expr_tqfuiff(void * a0, uint32_t a1, uint64_t a2);
__attribute__((aligned(4))) void * gm_f_field_value_19vleud(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_field_value_19vleud_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void * gm_f_file_o15fqku(void * a0, uint32_t a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_15hbnq8(void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_8gjlcrm(void * a0, void * a1);
__attribute__((aligned(4))) void * gm_f_float_value_cr4h9gi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
__attribute__((aligned(4))) void * gm_f_float_value_cr4h9gi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08c4erh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08c4erh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o3uitj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o3uitj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o67o8r(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o67o8r_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1e409ou(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1e409ou_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3tnlp8q(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3tnlp8q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_56u2kan(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_56u2kan_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_65ee4ra_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6fdilsr(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6fdilsr_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6nmb3uf(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6nmb3uf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7her5m9(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7her5m9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_843cvhd(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_843cvhd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i81nmj(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i81nmj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9tg469g(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9tg469g_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_9u9ohk5_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a07tfib(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a07tfib_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_adtncrl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_adtncrl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bbsjt91(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bbsjt91_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bm4rhr0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bm4rhr0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e1r9br2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e1r9br2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i5q75si(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i5q75si_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j4le8o0(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j4le8o0_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_jah3ip3(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_jah3ip3_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktbu9b9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktbu9b9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l002mid(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l002mid_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lc07prd(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lc07prd_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rkil4k4(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_rkil4k4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s1oodgm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s1oodgm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ska3sag(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ska3sag_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t8pf89n(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t8pf89n_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_int_ofjuoqh_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) void * gm_f_generic_default_q9pl1b6(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3, gm_t88rcucg1b7uk a4);
__attribute__((aligned(4))) void * gm_f_generic_default_q9pl1b6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, void * a3, gm_t88rcucg1b7uk a4);
inline __attribute__((aligned(4))) void * gm_f_get_70u6hjs(void * a0, gm_t4p2m3in7evmc a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_infer_3o82a0b(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_hidden_field_u7uao2s(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_index_of_o9r57ha(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void * gm_f_instance_default_1g2i0um(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, void * a3, void * a4);
__attribute__((aligned(4))) void * gm_f_instance_default_1g2i0um_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, void * a3, void * a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_instantiate_adt_lbjcui1(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_instantiate_adt_lbjcui1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_int_limit_nncqn56(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2);
__attribute__((aligned(4))) void gm_f_int_limit_nncqn56_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint8_t a2);
__attribute__((aligned(4))) void * gm_f_integer_limit_60t3fsg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, const void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_integer_limit_60t3fsg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, const void * a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_intern_ia19mhl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_error_8k27gd1(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_plain_data_ej4mh2m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_plain_data_ej4mh2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) uint8_t gm_f_is_plain_n60iihm(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_5aept6u(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_8tcct9o(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_clc4rna(const void * a0);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_lift_temps_7c6gk6l(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_lift_temps_7c6gk6l_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5kthfl8(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5kthfl8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7gsrufb(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7gsrufb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7l73vjb(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7l73vjb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ir0h3tc_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_oalq03d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_oalq03d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pmp06kq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_pmp06kq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_vp1djv1_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_literal_default_b5porrp(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_mentions_error_37knu7r(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) void * gm_f_mk_9bc97fd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_tl874t2atnlh3 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_mono_expr_p8qb7fe(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_mono_expr_p8qb7fe_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) uint8_t gm_f_names_params_oiufeim(void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_neg_0u9uqg6(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_0u9uqg6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_qphmfdv(void * a0);
__attribute__((aligned(4))) void * gm_f_new_15vqrvd(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_15vqrvd_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void * gm_f_new_dsbahke(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) uint32_t gm_f_new_local_003h9es_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2, uint8_t a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_ve8bb01_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_norm_2c73j8u(void * a0);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9a0n4ld(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9a0n4ld_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d6c76ud_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_d943vgp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lh6r7ic(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lh6r7ic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lnebar3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lnebar3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_push_o4ckdr1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r2k6rjf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r2k6rjf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_puv637q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4p2m3in7evmc a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_puv637q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t4p2m3in7evmc a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_52486fh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_52486fh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_61fb705_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gp456bk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gp456bk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h08har5_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j7fb9h1(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j7fb9h1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r58peti(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r58peti_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_report_eardf07_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) gm_t88rcucg1b7uk gm_f_resolve_t2kal61_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) uint8_t gm_f_same_kind_i0329tq(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_fsnl6fa_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void * gm_f_soa_construct_8nun9tl(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void * gm_f_soa_construct_8nun9tl_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, gm_b16_8 a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_soa_info_pq4q43l(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void * gm_f_spread_fill_c0kc3v9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_spread_fill_c0kc3v9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void gm_f_spread_parts_e62q2l2(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_spread_parts_e62q2l2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2);
__attribute__((aligned(4))) void gm_f_spread_source_fields_5csral7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2);
__attribute__((aligned(4))) void gm_f_spread_source_fields_5csral7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
__attribute__((aligned(4))) void gm_f_steps_for_768gb3b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_t88rcucg1b7uk a2, uint8_t a3);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_strip_wrappers_e5thpib(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_struct_fields_chqu3it(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) uint32_t gm_f_temp_ilbvj8q_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_tl874t2atnlh3 a2);
inline __attribute__((aligned(4))) uint32_t gm_f_template_9o92cvv(void * a0, uint32_t a1);
__attribute__((aligned(4))) double gm_f_to_f16_0pcu0pq(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) double gm_f_to_f16_0pcu0pq_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) float gm_f_to_f32_8bnhsji(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) float gm_f_to_f32_8bnhsji_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1);
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_uninit_message_u2c3peu(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_uninit_message_u2c3peu_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_union_variants_a7khaqp(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern const gm_ka98seaqmbc_t gm_ka98seaqmbc[1] __attribute__((aligned(8)));
extern const gm_kf9so0oab5o_t gm_kf9so0oab5o[1] __attribute__((aligned(8)));
extern const gm_kj45892ulfh_t gm_kj45892ulfh[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0pkba3mf607h[69];
extern const uint8_t gm_s0uum3co6vapt[23];
extern const uint8_t gm_s187rb18i1kgk[4];
extern const uint8_t gm_s1em47ck0102g[9];
extern const uint8_t gm_s1lj31vo6lvqe[26];
extern const uint8_t gm_s227chtk543nk[56];
extern const uint8_t gm_s2haaj13v41fd[25];
extern const uint8_t gm_s2mtoab140jp6[4];
extern const uint8_t gm_s323uftq8kr36[49];
extern const uint8_t gm_s3m5ql5voef28[6];
extern const uint8_t gm_s454sq1vshj3e[77];
extern const uint8_t gm_s4to5figdcmmn[8];
extern const uint8_t gm_s6ommaq7bo382[4];
extern const uint8_t gm_s7bgih11drnlr[66];
extern const uint8_t gm_s802sbfa6mtsg[27];
extern const uint8_t gm_s9pf9com5692e[39];
extern const uint8_t gm_sbapuchngtvak[28];
extern const uint8_t gm_sbdqlrmtee4eo[66];
extern const uint8_t gm_sbg8fmrcjudlj[22];
extern const uint8_t gm_sc6uqn3rvm1p8[56];
extern const uint8_t gm_ser747td9jt8d[41];
extern const uint8_t gm_setofg57no9qt[34];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfdj0c5vltira[31];
extern const uint8_t gm_sglgjrjci6t1d[25];
extern const uint8_t gm_sgo00f0mafbnd[4];
extern const uint8_t gm_shi1s7rq8m35t[40];
extern const uint8_t gm_shv1k5m05egbe[6];
extern const uint8_t gm_sida59h6mlkuj[32];
extern const uint8_t gm_sknpneumdgqfs[38];
extern const uint8_t gm_skqd6sribr4qj[32];
extern const uint8_t gm_slpi6dabivg2e[29];
extern const uint8_t gm_sm3o0uerjumpm[4];
extern const uint8_t gm_smrla0cd2esrp[14];
extern const uint8_t gm_sna4vk4o059d0[10];
extern const uint8_t gm_so1m4qmhi2fvm[93];
extern const uint8_t gm_spsmb3vs9hclh[14];
extern const uint8_t gm_sr2ptnspelf8s[98];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src7nt72u848oha[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcv1nri2247d2r[];
extern const uint8_t gm_srrqh3pev0igg[9];
extern const uint8_t gm_ssodrg3kfal6u[4];
extern const uint8_t gm_sto8li44rv2ou[8];
extern const gm_tmpl gm_tpl0c6dqa77t4d7;
extern const gm_tmpl gm_tpl1g1lh0kp24oa;
extern const gm_tmpl gm_tpl3mqfas2fo4ue;
extern const gm_tmpl gm_tpl56vg2jjplgvg;
extern const gm_tmpl gm_tpl5hraomijgptv;
extern const gm_tmpl gm_tpl9vu8tqcv1d9s;
extern const gm_tmpl gm_tpld7c5g4bvnev2;
extern const gm_tmpl gm_tpldp3bk13rlc44;
extern const gm_tmpl gm_tple75bobdc6q0g;
extern const gm_tmpl gm_tplful0p0r5pifs;
extern const gm_tmpl gm_tplg575kk57c4i8;
extern const gm_tmpl gm_tplh6c513o0038j;
extern const gm_tmpl gm_tplir6i0jod9ogg;
extern const gm_tmpl gm_tplk7hjamhd5jcl;
extern const gm_tmpl gm_tplpf7ckn15kjth;
extern const gm_tmpl gm_tplq5eond7ctc71;
extern const gm_tmpl gm_tplqbtvqd3a4g25;
extern const gm_tmpl gm_tplqjfk6t5rn06e;
extern const gm_tmpl gm_tplr869c1s382eh;
extern const gm_tmpl gm_tplre5cfbnr7ltv;
extern const gm_tmpl gm_tplrivm1rlf1ps3;
extern const gm_tmpl gm_tpls3402qmr7otb;
extern const gm_tmpl gm_tplsnlr78cvfrao;
extern const gm_tmpl gm_tplsqibbtt8789o;
extern const gm_tmpl gm_tplt71r3qrvms75;
extern const gm_tmpl gm_tpltvrl7dp7h9m1;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
}
inline bool gm_eqb2ul45tidi(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)1) return gm_eq9m6mvtmgde(a + 4, b + 4);
    return true;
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
inline __attribute__((aligned(4))) void gm_f_clear_4qp22g2(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_clear_4qp22g2 F;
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
    GM_ST(void *, (uint8_t *)&t9, (void *)(((uint8_t *)t4 + (uintptr_t)((uint64_t)0ULL) * 8)));
    GM_ST(uintptr_t, (uint8_t *)&t9 + 8, (uintptr_t)(t8));
    GM_ST(gm_b16_8, ((uint8_t *)t2), t9);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_const_id_2mlh0og(void * a0, gm_cseahvg8v7p0vs a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_const_id_2mlh0og F;
    void * gm_l0; /* s */
    gm_tl874t2atnlh3 gm_l1; /* span */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    void * t2 = gm_l0;
    void * t3 = (void *)(((uint8_t *)t2) + 2272);
    gm_tl874t2atnlh3 t4 = gm_l1;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_trlabqsjjp0ds t6;
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t6 + 0), t4);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t6 + 12), t5);
    gm_t9805qtonbsag t7 = gm_f_get_pk8ncss(t3, t6);
    F.ret = t7;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_3bkup2l(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_3bkup2l F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6trg8r7(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_6trg8r7 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8fnsr5h(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8fnsr5h F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_8q3kspo(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_8q3kspo F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_b8btuen(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_b8btuen F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_crpekm1(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_crpekm1 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_dtfif5p(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_dtfif5p F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ose1ba9(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_ose1ba9 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s1lbe5s F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s65n31g(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_s65n31g F;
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
inline __attribute__((aligned(4))) void * gm_f_field_default_expr_tqfuiff(void * a0, uint32_t a1, uint64_t a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_field_default_expr_tqfuiff F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* id */
    uint64_t gm_l2; /* i */
    gm_b16_8 gm_l3; /* exprs */
    GM_STACK_CHECK_SHALLOW(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 1184));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 1184) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_srclv0dcbbfhves, 804, 14);
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((((uint8_t *)t3) + (uintptr_t)t5 * 208) + 96));
    gm_l3 = t6;
    uint64_t t7 = gm_l2;
    uint64_t t8 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint8_t t9 = (t7 >= t8);
    if (t9) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t10 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t12 = gm_l2;
    void * t13 = GM_LD(void *, (((uint8_t *)t10) + (uintptr_t)t12 * 8));
    F.ret = t13;
    goto gm_fret;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08c4erh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_08c4erh F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7bgih11drnlr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_65ee4ra((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tplir6i0jod9ogg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08c4erh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_08c4erh F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s7bgih11drnlr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_65ee4ra_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tud7oovfvnf43 *)((uint8_t *)a0)), ((void *)&gm_tplir6i0jod9ogg), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o3uitj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0o3uitj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spsmb3vs9hclh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0c6dqa77t4d7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o3uitj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0o3uitj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_spsmb3vs9hclh));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl0c6dqa77t4d7), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o67o8r(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0o67o8r F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s454sq1vshj3e));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(76));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpltvrl7dp7h9m1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0o67o8r_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0o67o8r F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s454sq1vshj3e));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(76));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tpltvrl7dp7h9m1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1e409ou(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_1e409ou F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbdqlrmtee4eo));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplr869c1s382eh), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_1e409ou_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_1e409ou F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbdqlrmtee4eo));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(65));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplr869c1s382eh), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3tnlp8q(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3tnlp8q F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sfdj0c5vltira));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpls3402qmr7otb), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_3tnlp8q_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_3tnlp8q F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sfdj0c5vltira));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(30));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpls3402qmr7otb), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_56u2kan(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_56u2kan F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s227chtk543nk));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(55));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl3mqfas2fo4ue), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_56u2kan_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_56u2kan F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s227chtk543nk));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(55));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl3mqfas2fo4ue), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6fdilsr(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6fdilsr F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s323uftq8kr36));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(48));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplre5cfbnr7ltv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6fdilsr_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6fdilsr F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s323uftq8kr36));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(48));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplre5cfbnr7ltv), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6nmb3uf(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6nmb3uf F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_so1m4qmhi2fvm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(92));
    gm_b16_8 t3 = gm_f_format_9u9ohk5((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplk7hjamhd5jcl), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_6nmb3uf_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_6nmb3uf F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_so1m4qmhi2fvm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(92));
    gm_b16_8 t3 = gm_f_format_9u9ohk5_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tfeab279c16rr *)((uint8_t *)a0)), ((void *)&gm_tplk7hjamhd5jcl), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7her5m9(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7her5m9 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smrla0cd2esrp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqjfk6t5rn06e), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_7her5m9_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_7her5m9 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smrla0cd2esrp));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(13));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplqjfk6t5rn06e), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_843cvhd(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_843cvhd F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9pf9com5692e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsnlr78cvfrao), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_843cvhd_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_843cvhd F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s9pf9com5692e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(38));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsnlr78cvfrao), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i81nmj(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9i81nmj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ser747td9jt8d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1g1lh0kp24oa), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9i81nmj_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_9i81nmj F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_ser747td9jt8d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(40));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl1g1lh0kp24oa), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9tg469g(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9tg469g F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sknpneumdgqfs));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldp3bk13rlc44), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_9tg469g_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_9tg469g F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sknpneumdgqfs));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(37));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldp3bk13rlc44), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a07tfib(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_a07tfib F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc6uqn3rvm1p8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(55));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplh6c513o0038j), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_a07tfib_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_a07tfib F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sc6uqn3rvm1p8));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(55));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplh6c513o0038j), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_adtncrl(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_adtncrl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slpi6dabivg2e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpf7ckn15kjth), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_adtncrl_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_adtncrl F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_slpi6dabivg2e));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(28));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplpf7ckn15kjth), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ahgk48j F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3m5ql5voef28));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tple75bobdc6q0g), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ahgk48j_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ahgk48j F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s3m5ql5voef28));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(5));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tple75bobdc6q0g), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bbsjt91(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bbsjt91 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1lj31vo6lvqe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl56vg2jjplgvg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bbsjt91_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bbsjt91 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s1lj31vo6lvqe));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(25));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl56vg2jjplgvg), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bm4rhr0(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bm4rhr0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2haaj13v41fd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqbtvqd3a4g25), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_bm4rhr0_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_bm4rhr0 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s2haaj13v41fd));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqbtvqd3a4g25), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e1r9br2(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_e1r9br2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shi1s7rq8m35t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5hraomijgptv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_e1r9br2_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_e1r9br2 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shi1s7rq8m35t));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(39));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl5hraomijgptv), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i5q75si(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_i5q75si F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbg8fmrcjudlj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplt71r3qrvms75), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i5q75si_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_i5q75si F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sbg8fmrcjudlj));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(21));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplt71r3qrvms75), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j4le8o0(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_j4le8o0 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s802sbfa6mtsg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_rkil4k4((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplful0p0r5pifs), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_j4le8o0_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_j4le8o0 F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s802sbfa6mtsg));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(26));
    gm_b16_8 t3 = gm_f_format_rkil4k4_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplful0p0r5pifs), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktbu9b9(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ktbu9b9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbapuchngtvak));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq5eond7ctc71), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ktbu9b9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_ktbu9b9 F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sbapuchngtvak));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(27));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplq5eond7ctc71), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l002mid(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l002mid F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sglgjrjci6t1d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplg575kk57c4i8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_l002mid_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_l002mid F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sglgjrjci6t1d));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(24));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplg575kk57c4i8), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lc07prd(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lc07prd F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0uum3co6vapt));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9vu8tqcv1d9s), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_lc07prd_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_lc07prd F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0uum3co6vapt));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(22));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl9vu8tqcv1d9s), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s1oodgm(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_s1oodgm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr2ptnspelf8s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(97));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsqibbtt8789o), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_s1oodgm_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_s1oodgm F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_sr2ptnspelf8s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(97));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplsqibbtt8789o), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ska3sag(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ska3sag F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0pkba3mf607h));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(68));
    gm_b16_8 t3 = gm_f_format_jah3ip3((void *)NULL, cx, NULL, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a0)), ((void *)&gm_tpld7c5g4bvnev2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_ska3sag_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_ska3sag F;
    GM_STACK_CHECK(&F, 64u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0pkba3mf607h));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(68));
    gm_b16_8 t3 = gm_f_format_jah3ip3_sso7d0d((void *)NULL, cx, NULL, &(*(gm_th2d9c7aju8hp *)((uint8_t *)a0)), ((void *)&gm_tpld7c5g4bvnev2), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t8pf89n(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_t8pf89n F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_setofg57no9qt));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_rkil4k4((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplrivm1rlf1ps3), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_t8pf89n_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_t8pf89n F;
    gm_tf1bjg81u0glv gm_l0; /* args */
    GM_STACK_CHECK(&F, 88u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_setofg57no9qt));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(33));
    gm_b16_8 t3 = gm_f_format_rkil4k4_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tf1bjg81u0glv *)((uint8_t *)a0)), ((void *)&gm_tplrivm1rlf1ps3), t2);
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
inline __attribute__((aligned(4))) void * gm_f_get_70u6hjs(void * a0, gm_t4p2m3in7evmc a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_70u6hjs F;
    void * gm_l0; /* m */
    gm_t4p2m3in7evmc gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 145u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_15hbnq8(t2, t3);
    gm_l3 = t4;
    uint8_t t5 = (uint8_t)((((uint8_t *)&gm_l3))[8] != 0);
    if (t5) {
        uint64_t t6 = GM_LD(uint64_t, ((uint8_t *)&gm_l3));
        gm_l2 = t6;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)t7) + 8));
    uint64_t t10 = gm_l2;
    if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcbsc23is03ttm, 145, 12);
    void * t11 = GM_LD(void *, ((((uint8_t *)t8) + (uintptr_t)t10 * 32) + 24));
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_pk8ncss(void * a0, gm_trlabqsjjp0ds a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_pk8ncss F;
    void * gm_l0; /* m */
    gm_trlabqsjjp0ds gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 157u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_8gjlcrm(t2, t3);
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
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 24) + 20));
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
inline __attribute__((aligned(4))) uint8_t gm_f_has_param_u9t0efs(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_param_u9t0efs F;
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 265, 57);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)1ULL));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_plain_data_ej4mh2m(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_is_plain_data_ej4mh2m F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_error_8k27gd1(t4, GM_CONV(gm_csguankko4lmhd, t5));
    if (t6) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
        gm_t88rcucg1b7uk t9 = gm_l1;
        uint8_t t10 = gm_f_is_plain_n60iihm(t8, GM_CONV(gm_csguankko4lmhd, t9));
        gm_l2 = t10;
    }
    uint8_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_plain_data_ej4mh2m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_is_plain_data_ej4mh2m F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK(&F, 66u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 384));
    void * t4 = (void *)(((uint8_t *)t3) + 8);
    gm_t88rcucg1b7uk t5 = gm_l1;
    uint8_t t6 = gm_f_is_error_8k27gd1(t4, GM_CONV(gm_csguankko4lmhd, t5));
    if (t6) {
        gm_l2 = ((uint8_t)1);
    } else {
        void * t7 = gm_l0;
        void * t8 = GM_LD(void *, (((uint8_t *)t7) + 384));
        gm_t88rcucg1b7uk t9 = gm_l1;
        uint8_t t10 = gm_f_is_plain_n60iihm(t8, GM_CONV(gm_csguankko4lmhd, t9));
        gm_l2 = t10;
    }
    uint8_t t11 = gm_l2;
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_5aept6u(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_zero_5aept6u F;
    GM_STACK_CHECK_SHALLOW(&F, 3u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = gm_f_is_zero_8tcct9o(&(*(gm_tbil905j7kv47 *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_8tcct9o(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_zero_8tcct9o F;
    GM_STACK_CHECK_SHALLOW(&F, 3u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = gm_f_is_zero_clc4rna(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_clc4rna(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_zero_clc4rna F;
    GM_STACK_CHECK_SHALLOW(&F, 11u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    F.ret = t3;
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
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5dhgg4i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5dhgg4i F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_73v4ttb();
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
inline __attribute__((aligned(4))) void gm_f_list_5kthfl8(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5kthfl8 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_b8btuen();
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
inline __attribute__((aligned(4))) void gm_f_list_5kthfl8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_5kthfl8 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_b8btuen();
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
inline __attribute__((aligned(4))) void gm_f_list_7gsrufb(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7gsrufb F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dtfif5p();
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
inline __attribute__((aligned(4))) void gm_f_list_7gsrufb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7gsrufb F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_dtfif5p();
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
inline __attribute__((aligned(4))) void gm_f_list_7l73vjb(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7l73vjb F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_crpekm1();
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
inline __attribute__((aligned(4))) void gm_f_list_7l73vjb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7l73vjb F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_crpekm1();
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
inline __attribute__((aligned(4))) void gm_f_list_oalq03d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_oalq03d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8fnsr5h();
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
inline __attribute__((aligned(4))) void gm_f_list_oalq03d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_oalq03d F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8fnsr5h();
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
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p9s2t99 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6trg8r7();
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
inline __attribute__((aligned(4))) void gm_f_list_p9s2t99_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_p9s2t99 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6trg8r7();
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
inline __attribute__((aligned(4))) void gm_f_list_pmp06kq(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_pmp06kq F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8q3kspo();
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
inline __attribute__((aligned(4))) void gm_f_list_pmp06kq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_pmp06kq F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_8q3kspo();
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
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s83jn2q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s1lbe5s();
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
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_s83jn2q F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_s1lbe5s();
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
inline __attribute__((aligned(4))) uint8_t gm_f_mentions_error_37knu7r(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mentions_error_37knu7r F;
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
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 271, 62);
    uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t3) + (uintptr_t)t5 * 1));
    uint8_t t7 = (uint8_t)(t6 & ((uint8_t)4ULL));
    uint8_t t8 = (!(t7 == ((uint8_t)0ULL)));
    F.ret = t8;
    goto gm_fret;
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
inline __attribute__((aligned(4))) void gm_f_neg_0u9uqg6(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_0u9uqg6 F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2;
    gm_f_neg_agd5c5k((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l0) + 48));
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
inline __attribute__((aligned(4))) void gm_f_neg_0u9uqg6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_0u9uqg6 F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_tbil905j7kv47 t2;
    gm_f_neg_agd5c5k_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l0) + 48));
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
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_agd5c5k F;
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
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_neg_qphmfdv(t3);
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
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_neg_agd5c5k F;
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
        F.l1 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l1);
    gm_f_neg_qphmfdv(t3);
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
inline __attribute__((aligned(4))) void gm_f_neg_qphmfdv(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_neg_qphmfdv F;
    void * gm_l0; /* z */
    GM_STACK_CHECK_SHALLOW(&F, 34u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    void * t3 = gm_l0;
    uint8_t t4 = GM_LD(uint8_t, ((uint8_t *)t3));
    uint8_t t5 = (uint8_t)!t4;
    GM_ST(uint8_t, ((uint8_t *)t2), t5);
    void * t6 = gm_l0;
    gm_f_norm_2c73j8u(t6);
    F.ret = GM_ZERO(gm_b0_1);
    goto gm_fret;
gm_fret:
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_one_expr_q6kn0hn F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_vp1djv1_2((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        void * t4 = gm_l0;
        gm_b0_1 t5 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t3, &(*(gm_tu9od693vb52r *)((uint8_t *)t4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_one_expr_q6kn0hn_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_one_expr_q6kn0hn F;
    void * gm_l0; /* e */
    GM_STACK_CHECK(&F, 112u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        gm_trqfvmjtt4sij t2;
        gm_f_list_vp1djv1_2_sso7d0d((void *)&t2, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l1 = t2;
    }
    {
        void * t3 = (void *)((uint8_t *)&F.l1);
        void * t4 = gm_l0;
        gm_b0_1 t5 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tu9od693vb52r *)((uint8_t *)t4)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    gm_b16_8 t6 = GM_LD(gm_b16_8, ((uint8_t *)&F.l1));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9a0n4ld(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_9a0n4ld F;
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
        gm_b16_8 t9 = gm_f_empty_slice_b8btuen();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_52486fh((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_9a0n4ld_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_9a0n4ld F;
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
        gm_b16_8 t9 = gm_f_empty_slice_b8btuen();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_52486fh_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1) {
    struct gm_fr_push_h69n5fi F;
    void * gm_l0; /* l */
    gm_tplpbqf3duvn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_8fnsr5h();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1sqb3ir((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tplpbqf3duvn3 t15 = gm_l1;
    GM_ST(gm_tplpbqf3duvn3, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h69n5fi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tplpbqf3duvn3 a1) {
    struct gm_fr_push_h69n5fi F;
    void * gm_l0; /* l */
    gm_tplpbqf3duvn3 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_8fnsr5h();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1sqb3ir_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tplpbqf3duvn3 t15 = gm_l1;
    GM_ST(gm_tplpbqf3duvn3, (((uint8_t *)t13) + (uintptr_t)t14 * 8), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lh6r7ic(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_lh6r7ic F;
    void * gm_l0; /* l */
    gm_thmtnsd6bt9t0 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3bkup2l();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_r58peti((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lh6r7ic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_lh6r7ic F;
    void * gm_l0; /* l */
    gm_thmtnsd6bt9t0 gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_3bkup2l();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_r58peti_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lnebar3(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_lnebar3 F;
    void * gm_l0; /* l */
    gm_tep2drsl9408b gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_dtfif5p();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_gp456bk((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_lnebar3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_lnebar3 F;
    void * gm_l0; /* l */
    gm_tep2drsl9408b gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_dtfif5p();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_gp456bk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r2k6rjf(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_r2k6rjf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_8q3kspo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j7fb9h1((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_r2k6rjf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_push_r2k6rjf F;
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
        gm_b16_8 t9 = gm_f_empty_slice_8q3kspo();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_j7fb9h1_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1) {
    struct gm_fr_push_vd1290p F;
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
        gm_b16_8 t9 = gm_f_empty_slice_s1lbe5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_hkmvuvc_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1sqb3ir F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1sqb3ir_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1sqb3ir F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)8ULL), ((uint64_t)4ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_52486fh(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_52486fh F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_52486fh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_52486fh F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gp456bk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_gp456bk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_gp456bk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_gp456bk F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_hkmvuvc F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j7fb9h1(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j7fb9h1 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j7fb9h1_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_j7fb9h1 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r58peti(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_r58peti F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_r58peti_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_r58peti F;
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
inline __attribute__((aligned(4))) uint32_t gm_f_template_9o92cvv(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_template_9o92cvv F;
    void * gm_l0; /* t */
    uint32_t gm_l1; /* id */
    GM_STACK_CHECK_SHALLOW(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = GM_LD(void *, (((uint8_t *)t2) + 176));
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t2) + 176) + 8));
    uint32_t t5 = gm_l1;
    if ((uintptr_t)t5 >= (uintptr_t)(t4)) gm_trap_index((uintptr_t)t5, t4, gm_src0ih77f43mhf2, 292, 56);
    uint32_t t6 = GM_LD(uint32_t, (((uint8_t *)t3) + (uintptr_t)t5 * 4));
    F.ret = t6;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1) {
    struct gm_fr_to_float_o1iop8t F;
    uint16_t gm_l1; /* bits */
    GM_STACK_CHECK(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint16_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint16_t)16ULL)));
    if (t3) {
        double t4 = gm_f_to_f16_0pcu0pq((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t4;
        goto gm_fret;
    }
    uint16_t t5 = gm_l1;
    uint8_t t6 = ((t5 == ((uint16_t)32ULL)));
    if (t6) {
        float t7 = gm_f_to_f32_8bnhsji((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        double t8 = (double)t7;
        F.ret = t8;
        goto gm_fret;
    }
    double t9 = gm_f_to_f64_4avhrht((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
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
inline __attribute__((aligned(4))) double gm_f_to_float_o1iop8t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, uint16_t a1) {
    struct gm_fr_to_float_o1iop8t F;
    uint16_t gm_l1; /* bits */
    GM_STACK_CHECK(&F, 52u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    uint16_t t2 = gm_l1;
    uint8_t t3 = ((t2 == ((uint16_t)16ULL)));
    if (t3) {
        double t4 = gm_f_to_f16_0pcu0pq_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t4;
        goto gm_fret;
    }
    uint16_t t5 = gm_l1;
    uint8_t t6 = ((t5 == ((uint16_t)32ULL)));
    if (t6) {
        float t7 = gm_f_to_f32_8bnhsji_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        double t8 = (double)t7;
        F.ret = t8;
        goto gm_fret;
    }
    double t9 = gm_f_to_f64_4avhrht_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l0)));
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
inline __attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_bind_temp_sa5rcbr F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    void * gm_l2; /* stmts */
    uint32_t gm_l3; /* t */
    GM_STACK_CHECK(&F, 322u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l4;
    void * t12 = gm_l1;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)0ULL));
            if (!t14) {
                goto gm_lb2;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)1ULL));
            if (!t16) {
                goto gm_lb3;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)2ULL));
            if (!t18) {
                goto gm_lb4;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)3ULL));
            if (!t20) {
                goto gm_lb5;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)4ULL));
            if (!t22) {
                goto gm_lb6;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)6ULL));
            if (!t24) {
                goto gm_lb7;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)7ULL));
            if (!t26) {
                goto gm_lb8;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)14ULL));
            if (!t28) {
                goto gm_lb9;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb9:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 473, 8);
    }
gm_lb1:;
    uint8_t t29 = gm_l4;
    if (t29) {
        void * t30 = gm_l1;
        F.ret = t30;
        goto gm_fret;
    }
    void * t31 = gm_l0;
    void * t32 = gm_l1;
    void * t33 = gm_l2;
    gm_b0_1 t34 = gm_f_lift_temps_7c6gk6l((void *)NULL, cx, NULL, t31, t32, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t35 = gm_l0;
    void * t36 = gm_l1;
    gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t36));
    void * t38 = gm_l1;
    gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t38) + 72));
    uint32_t t40 = gm_f_temp_ilbvj8q((void *)NULL, cx, NULL, t35, t37, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t40;
    {
        void * t41 = gm_l2;
        uint32_t t42 = gm_l3;
        void * t43 = gm_l1;
        gm_ttggq7ng4kp3p t44;
        GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t44 + 0), t42);
        GM_ST(void *, ((uint8_t *)&t44 + 8), t43);
        gm_trcmmd12cefb1 t45;
        GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t45 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t45 + 8), t44);
        gm_b0_1 t46 = gm_f_push_d6c76ud_2((void *)NULL, cx, NULL, t41, &t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t47 = gm_l1;
        gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t47));
        uint32_t t49 = gm_l3;
        void * t50 = gm_l1;
        gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t50) + 72));
        gm_t2utdmquh0c0o t52;
        memset(&t52, 0, sizeof t52);
        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)15ULL));
        GM_ST(uint32_t, ((uint8_t *)&t52 + 8), t49);
        void * t53 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t48, &t52, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t53;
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
inline __attribute__((aligned(4))) void * gm_f_bind_temp_sa5rcbr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, void * a2) {
    struct gm_fr_bind_temp_sa5rcbr F;
    void * gm_l0; /* cx */
    void * gm_l1; /* v */
    void * gm_l2; /* stmts */
    uint32_t gm_l3; /* t */
    GM_STACK_CHECK(&F, 322u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l4;
    void * t12 = gm_l1;
    {
        {
            uint8_t t13 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)0ULL));
            if (!t14) {
                goto gm_lb2;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)1ULL));
            if (!t16) {
                goto gm_lb3;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)2ULL));
            if (!t18) {
                goto gm_lb4;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)3ULL));
            if (!t20) {
                goto gm_lb5;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t21 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t22 = (uint8_t)(t21 == ((uint8_t)4ULL));
            if (!t22) {
                goto gm_lb6;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)6ULL));
            if (!t24) {
                goto gm_lb7;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t25 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)7ULL));
            if (!t26) {
                goto gm_lb8;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t12) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)14ULL));
            if (!t28) {
                goto gm_lb9;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb9:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb10:;
        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 473, 8);
    }
gm_lb1:;
    uint8_t t29 = gm_l4;
    if (t29) {
        void * t30 = gm_l1;
        F.ret = t30;
        goto gm_fret;
    }
    void * t31 = gm_l0;
    void * t32 = gm_l1;
    void * t33 = gm_l2;
    gm_b0_1 t34 = gm_f_lift_temps_7c6gk6l_sso7d0d((void *)NULL, cx, NULL, t31, t32, t33);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t35 = gm_l0;
    void * t36 = gm_l1;
    gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t36));
    void * t38 = gm_l1;
    gm_tl874t2atnlh3 t39 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t38) + 72));
    uint32_t t40 = gm_f_temp_ilbvj8q_sso7d0d((void *)NULL, cx, NULL, t35, t37, t39);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t40;
    {
        void * t41 = gm_l2;
        uint32_t t42 = gm_l3;
        void * t43 = gm_l1;
        gm_ttggq7ng4kp3p t44;
        GM_ST(uint32_t, (uint8_t *)&t44 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t44 + 0), t42);
        GM_ST(void *, ((uint8_t *)&t44 + 8), t43);
        gm_trcmmd12cefb1 t45;
        GM_ST(uint8_t, (uint8_t *)&t45 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t45 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t45 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t45 + 24, 0);
        GM_ST(uint8_t, ((uint8_t *)&t45 + 0), ((uint8_t)0ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t45 + 8), t44);
        gm_b0_1 t46 = gm_f_push_d6c76ud_2_sso7d0d((void *)NULL, cx, NULL, t41, &t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t47 = gm_l1;
        gm_t88rcucg1b7uk t48 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t47));
        uint32_t t49 = gm_l3;
        void * t50 = gm_l1;
        gm_tl874t2atnlh3 t51 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t50) + 72));
        gm_t2utdmquh0c0o t52;
        memset(&t52, 0, sizeof t52);
        GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)15ULL));
        GM_ST(uint32_t, ((uint8_t *)&t52 + 8), t49);
        void * t53 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t48, &t52, t51);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t53;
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
__attribute__((aligned(4))) void * gm_f_construct_struct_ve6tb88(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_construct_struct_ve6tb88 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* id */
    gm_tjpqvfd72o62u gm_l5; /* info */
    gm_t6j6smj7qoctu gm_l6; /* h */
    gm_b16_8 gm_l7; /* fields */
    uint64_t gm_l8; /* n */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint8_t gm_l15; /* bad_args */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t08olq97rscn3 gm_l20; /* fname */
    gm_tf5srh4mp4b3i gm_l22; /* found */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* i */
    uint64_t gm_l27; /* i */
    void * gm_l28; /* v */
    void * gm_l30; /* v */
    gm_t88rcucg1b7uk gm_l31; /* vt */
    gm_b16_8 gm_l32; /* src */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* w */
    void * gm_l36; /* x */
    void * gm_l37; /* base */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    uint64_t gm_l40; /* k */
    gm_tep2drsl9408b gm_l41; /* sf */
    gm_tf5srh4mp4b3i gm_l42; /* found */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* i */
    uint64_t gm_l47; /* i */
    void * gm_l48; /* proj */
    uint8_t gm_l49; /* out_of_order */
    uint64_t gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    uint64_t gm_l52; /* k */
    gm_b16_8 gm_l53; /* <tmp> */
    uint64_t gm_l54; /* <tmp> */
    uint64_t gm_l55; /* w */
    void * gm_l56; /* v */
    uint64_t gm_l58; /* <tmp> */
    uint64_t gm_l59; /* <tmp> */
    uint64_t gm_l60; /* i */
    void * gm_l61; /* v */
    gm_t88rcucg1b7uk gm_l62; /* ft */
    void * gm_l63; /* d */
    void * gm_l64; /* agg */
    GM_STACK_CHECK(&F, 5231u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l65;
    gm_tlehlk3mrhb8h gm_l66;
    gm_t8cc1mtbrhlpt gm_l67;
    gm_ttu09lij36f8c gm_l68;
    gm_th2lqbo77pvsc gm_l69;
    gm_t8ta482bl6be0 gm_l70;
    gm_th2lqbo77pvsc gm_l71;
    gm_tjvm1fbs3qbum gm_l72;
    gm_t8ta482bl6be0 gm_l73;
    uint8_t gm_l74;
    uint8_t gm_l75;
    gm_tkn42u7na3t81 gm_l76;
    gm_tu9od693vb52r gm_l77;
    void * gm_l78;
    {
        {
            {
                {
                    {
                        void * t73 = gm_l0;
                        void * t74 = GM_LD(void *, (((uint8_t *)t73) + 384));
                        void * t75 = (void *)(((uint8_t *)t74) + 8);
                        gm_t88rcucg1b7uk t76 = gm_l1;
                        gm_f_kind_jcnt4hm((void *)&gm_l66, t75, GM_CONV(gm_csguankko4lmhd, t76));
                        uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l66) + 0));
                        uint8_t t78 = (uint8_t)(t77 == ((uint8_t)17ULL));
                        if (!t78) {
                            goto gm_lb2;
                        }
                        uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)&gm_l66) + 8));
                        gm_l4 = t79;
                        {
                            {
                                {
                                    void * t80 = gm_l0;
                                    void * t81 = GM_LD(void *, (((uint8_t *)t80) + 384));
                                    gm_t88rcucg1b7uk t82 = gm_l1;
                                    gm_f_soa_info_pq4q43l((void *)&gm_l67, t81, GM_CONV(gm_csguankko4lmhd, t82));
                                }
                                uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l67))[32] != 0);
                                if (!t83) {
                                    goto gm_lb4;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l67), 32);
                                }
                                {
                                    void * t84 = gm_l0;
                                    gm_t88rcucg1b7uk t85 = gm_l1;
                                    gm_b16_8 t86 = gm_l2;
                                    gm_tl874t2atnlh3 t87 = gm_l3;
                                    void * t88 = gm_f_soa_construct_8nun9tl((void *)NULL, cx, NULL, t84, t85, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l5)), t86, t87);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t88;
                                    goto gm_fret;
                                }
                            }
gm_lb4:;
                        }
gm_lb3:;
                        {
                            {
                                {
                                    void * t89 = gm_l0;
                                    gm_t88rcucg1b7uk t90 = gm_l1;
                                    gm_f_hidden_field_u7uao2s((void *)&gm_l68, t89, GM_CONV(gm_csguankko4lmhd, t90));
                                }
                                uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l68))[32] != 0);
                                if (!t91) {
                                    goto gm_lb6;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l68), 32);
                                }
                                {
                                    void * t92 = gm_l0;
                                    gm_tl874t2atnlh3 t93 = gm_l3;
                                    void * t94 = gm_l0;
                                    gm_t88rcucg1b7uk t95 = gm_l1;
                                    gm_b16_8 t96 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t94, t95);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 16));
                                    gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                                    gm_tfeab279c16rr t99;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t99 + 0), t96);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t99 + 16), t97);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t99 + 32), t98);
                                    gm_b16_8 t100 = gm_f_format_0o67o8r((void *)NULL, cx, NULL, &t99);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&t100));
                                    gm_b0_1 t102 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t92, t93, t101);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t103 = gm_l0;
                                void * t104 = GM_LD(void *, (((uint8_t *)t103) + 384));
                                gm_tl874t2atnlh3 t105 = gm_l3;
                                void * t106 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t104, t105);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t106;
                                goto gm_fret;
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint32_t t107 = gm_l4;
                        void * t108 = gm_l0;
                        void * t109 = GM_LD(void *, (((uint8_t *)t108) + 384));
                        gm_b16_8 t110 = GM_LD(gm_b16_8, (((uint8_t *)t109) + 1992));
                        uint8_t t111 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t110) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t110))) + i * 4, ((uint8_t *)&t107))) { t111 = 1; break; }
                        uint8_t t112 = (uint8_t)(t111);
                        if (t112) {
                            void * t113 = gm_l0;
                            gm_tl874t2atnlh3 t114 = gm_l3;
                            void * t115 = gm_l0;
                            gm_t88rcucg1b7uk t116 = gm_l1;
                            gm_b16_8 t117 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t115, t116);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t118;
                            GM_ST(gm_b16_8, ((uint8_t *)&t118 + 0), t117);
                            gm_b16_8 t119 = gm_f_format_s1oodgm((void *)NULL, cx, NULL, t118);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
                            gm_b0_1 t121 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t113, t114, t120);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t122 = gm_l0;
                            void * t123 = GM_LD(void *, (((uint8_t *)t122) + 384));
                            gm_tl874t2atnlh3 t124 = gm_l3;
                            void * t125 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t123, t124);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t125;
                            goto gm_fret;
                        }
                    }
                    {
                        void * t126 = gm_l0;
                        void * t127 = GM_LD(void *, (((uint8_t *)t126) + 384));
                        gm_t88rcucg1b7uk t128 = gm_l1;
                        gm_f_struct_fields_chqu3it((void *)&gm_l69, t127, GM_CONV(gm_csguankko4lmhd, t128));
                        uint8_t t129 = (uint8_t)((((uint8_t *)&gm_l69))[16] != 0);
                        if (t129) {
                            gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l69));
                            gm_l7 = t130;
                        } else {
                            gm_b16_8 t131 = gm_f_empty_slice_ose1ba9();
                            gm_l7 = t131;
                        }
                        uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        gm_l8 = t132;
                        gm_trqfvmjtt4sij t133;
                        gm_f_list_ir0h3tc_2((void *)&t133, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l9 = t133;
                        gm_trqfvmjtt4sij t134;
                        gm_f_list_pmp06kq((void *)&t134, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l10 = t134;
                        gm_trqfvmjtt4sij t135;
                        gm_f_list_s83jn2q((void *)&t135, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l11 = t135;
                        gm_l13 = ((uint64_t)0ULL);
                        uint64_t t136 = gm_l8;
                        gm_l12 = t136;
                        {
                            for (;;) {
                                uint64_t t137 = gm_l13;
                                uint64_t t138 = gm_l12;
                                uint8_t t139 = (t137 < t138);
                                if (!t139) {
                                    goto gm_lb7;
                                }
                                {
                                    {
                                        {
                                            void * t140 = (void *)((uint8_t *)&F.l10);
                                            gm_b0_1 t141 = gm_f_push_r2k6rjf((void *)NULL, cx, NULL, t140, ((void *)0));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t142 = (void *)((uint8_t *)&F.l11);
                                            gm_b0_1 t143 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t142, ((uint8_t)0));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb10;
                                        }
gm_lb11:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 244, 5);
                                    }
gm_lb10:;
                                }
gm_lb9:;
                                uint64_t t144 = gm_l13;
                                uint64_t t145 = (uint64_t)((uint64_t)t144 + (uint64_t)((uint64_t)1ULL));
                                gm_l13 = t145;
                            }
                        }
gm_lb7:;
                        gm_trqfvmjtt4sij t146;
                        gm_f_list_5dhgg4i((void *)&t146, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l14 = t146;
                        gm_l15 = ((uint8_t)0);
                        gm_b16_8 t147 = gm_l2;
                        gm_l16 = t147;
                        gm_l17 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                {
                                    uint64_t t148 = gm_l17;
                                    uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint8_t t150 = (t148 < t149);
                                    if (!t150) {
                                        goto gm_lb12;
                                    }
                                    {
                                        {
                                            void * t151 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                            uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                            uint64_t t153 = gm_l17;
                                            {
                                                {
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&F.l18), (((uint8_t *)t151) + (uintptr_t)t153 * 152), 152);
                                                            {
                                                                {
                                                                    {
                                                                        uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                                                        uint8_t t155 = (uint8_t)(t154 == ((uint8_t)0ULL));
                                                                        if (!t155) {
                                                                            goto gm_lb18;
                                                                        }
                                                                        memmove(((uint8_t *)&F.l19), (((uint8_t *)&F.l18) + 8), 96);
                                                                        uint8_t t156 = gm_l15;
                                                                        uint8_t t157 = (uint8_t)!t156;
                                                                        if (t157) {
                                                                            void * t158 = gm_l0;
                                                                            gm_tl874t2atnlh3 t159 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l19) + 80));
                                                                            void * t160 = gm_l0;
                                                                            gm_t88rcucg1b7uk t161 = gm_l1;
                                                                            gm_b16_8 t162 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t160, t161);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            void * t163 = gm_l0;
                                                                            gm_t88rcucg1b7uk t164 = gm_l1;
                                                                            gm_b16_8 t165 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t163, t164);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_t6j6smj7qoctu t166;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t166 + 0), t162);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t166 + 16), t165);
                                                                            gm_b16_8 t167 = gm_f_format_1e409ou((void *)NULL, cx, NULL, &t166);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t168 = GM_LD(gm_b16_8, ((uint8_t *)&t167));
                                                                            gm_b0_1 t169 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t158, t159, t168);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        gm_l15 = ((uint8_t)1);
                                                                        goto gm_lb17;
                                                                    }
gm_lb18:;
                                                                    {
                                                                        uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                                                        uint8_t t171 = (uint8_t)(t170 == ((uint8_t)1ULL));
                                                                        if (!t171) {
                                                                            goto gm_lb19;
                                                                        }
                                                                        {
                                                                            memmove(((uint8_t *)&gm_l20), (((uint8_t *)&F.l18) + 8), 32);
                                                                        }
                                                                        {
                                                                            memmove(((uint8_t *)&F.l21), ((((uint8_t *)&F.l18) + 8) + 32), 96);
                                                                        }
                                                                        gm_tf5srh4mp4b3i t172;
                                                                        memset(&t172, 0, sizeof t172);
                                                                        gm_l22 = t172;
                                                                        gm_b16_8 t173 = gm_l7;
                                                                        gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
                                                                        gm_l23 = t174;
                                                                        gm_l24 = ((uint64_t)0ULL);
                                                                        {
                                                                            for (;;) {
                                                                                uint64_t t175 = gm_l24;
                                                                                uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                                                uint8_t t177 = (t175 < t176);
                                                                                if (!t177) {
                                                                                    goto gm_lb20;
                                                                                }
                                                                                {
                                                                                    {
                                                                                        uint64_t t178 = gm_l24;
                                                                                        void * t179 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                                                        uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                                                        uint64_t t181 = gm_l24;
                                                                                        gm_t0mglksrkfa5e t182 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t179) + (uintptr_t)t181 * 40));
                                                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l70 + 0), t178);
                                                                                        GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l70 + 8), t182);
                                                                                    }
                                                                                    {
                                                                                        {
                                                                                            uint64_t t183 = GM_LD(uint64_t, ((uint8_t *)&gm_l70));
                                                                                            gm_l25 = t183;
                                                                                            memmove(((uint8_t *)&F.l26), (((uint8_t *)&gm_l70) + 8), 40);
                                                                                            gm_b16_8 t184 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                                                                            gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                                                                                            uint8_t t186 = (gm_eq0iqiubfm7e(((uint8_t *)&t184), ((uint8_t *)&t185)));
                                                                                            if (t186) {
                                                                                                uint64_t t187 = gm_l25;
                                                                                                gm_tf5srh4mp4b3i t188;
                                                                                                GM_ST(uint8_t, (uint8_t *)&t188 + 9, 0);
                                                                                                GM_ST(uint16_t, (uint8_t *)&t188 + 10, 0);
                                                                                                GM_ST(uint32_t, (uint8_t *)&t188 + 12, 0);
                                                                                                GM_ST(uint64_t, ((uint8_t *)&t188), t187);
                                                                                                ((uint8_t *)&t188)[8] = 1;
                                                                                                gm_l22 = t188;
                                                                                                goto gm_lb20;
                                                                                            }
                                                                                            goto gm_lb23;
                                                                                        }
gm_lb24:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 260, 17);
                                                                                    }
gm_lb23:;
                                                                                }
gm_lb22:;
                                                                                uint64_t t189 = gm_l24;
                                                                                uint64_t t190 = (uint64_t)((uint64_t)t189 + (uint64_t)((uint64_t)1ULL));
                                                                                gm_l24 = t190;
                                                                            }
                                                                        }
gm_lb20:;
                                                                        uint8_t t191 = (uint8_t)((((uint8_t *)&gm_l22))[8] != 0);
                                                                        if (t191) {
                                                                            uint64_t t192 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                                                                            gm_l27 = t192;
                                                                        } else {
                                                                            void * t193 = gm_l0;
                                                                            gm_tl874t2atnlh3 t194 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l20) + 16));
                                                                            void * t195 = gm_l0;
                                                                            gm_t88rcucg1b7uk t196 = gm_l1;
                                                                            gm_b16_8 t197 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t195, t196);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t198 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                                                                            gm_t6j6smj7qoctu t199;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t199 + 0), t197);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t199 + 16), t198);
                                                                            gm_b16_8 t200 = gm_f_format_lc07prd((void *)NULL, cx, NULL, &t199);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t201 = GM_LD(gm_b16_8, ((uint8_t *)&t200));
                                                                            gm_b0_1 t202 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t193, t194, t201);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            void * t203 = gm_l0;
                                                                            void * t204 = (void *)((uint8_t *)&F.l21);
                                                                            gm_tkn42u7na3t81 t205;
                                                                            memset(&t205, 0, sizeof t205);
                                                                            void * t206 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t203, t204, t205);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            goto gm_lb14;
                                                                        }
                                                                        void * t207 = GM_LD(void *, ((uint8_t *)&F.l11));
                                                                        uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                                                        uint64_t t209 = gm_l27;
                                                                        if ((uintptr_t)t209 >= (uintptr_t)(t208)) gm_trap_index((uintptr_t)t209, t208, gm_src7nt72u848oha, 271, 20);
                                                                        uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)t207) + (uintptr_t)t209 * 1));
                                                                        if (t210) {
                                                                            void * t211 = gm_l0;
                                                                            gm_tl874t2atnlh3 t212 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l20) + 16));
                                                                            gm_b16_8 t213 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                                                                            gm_tnpifv20irnph t214;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t214 + 0), t213);
                                                                            gm_b16_8 t215 = gm_f_format_bbsjt91((void *)NULL, cx, NULL, t214);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t216 = GM_LD(gm_b16_8, ((uint8_t *)&t215));
                                                                            gm_b0_1 t217 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t211, t212, t216);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        void * t218 = GM_LD(void *, ((uint8_t *)&F.l11));
                                                                        uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                                                        uint64_t t220 = gm_l27;
                                                                        if ((uintptr_t)t220 >= (uintptr_t)(t219)) gm_trap_index((uintptr_t)t220, t219, gm_src7nt72u848oha, 272, 17);
                                                                        GM_ST(uint8_t, (((uint8_t *)t218) + (uintptr_t)t220 * 1), ((uint8_t)1));
                                                                        void * t221 = gm_l0;
                                                                        void * t222 = (void *)((uint8_t *)&F.l21);
                                                                        void * t223 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                                        uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                                        uint64_t t225 = gm_l27;
                                                                        if ((uintptr_t)t225 >= (uintptr_t)(t224)) gm_trap_index((uintptr_t)t225, t224, gm_src7nt72u848oha, 273, 41);
                                                                        gm_t88rcucg1b7uk t226 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t223) + (uintptr_t)t225 * 40) + 16));
                                                                        void * t227 = gm_f_field_value_19vleud((void *)NULL, cx, NULL, t221, t222, t226);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l28 = t227;
                                                                        void * t228 = (void *)((uint8_t *)&F.l14);
                                                                        uint64_t t229 = gm_l27;
                                                                        gm_b0_1 t230 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t228, t229);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        void * t231 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                        uint64_t t232 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                        uint64_t t233 = gm_l27;
                                                                        if ((uintptr_t)t233 >= (uintptr_t)(t232)) gm_trap_index((uintptr_t)t233, t232, gm_src7nt72u848oha, 275, 17);
                                                                        void * t234 = gm_l28;
                                                                        GM_ST(void *, (((uint8_t *)t231) + (uintptr_t)t233 * 8), t234);
                                                                        goto gm_lb17;
                                                                    }
gm_lb19:;
                                                                }
                                                                {
                                                                    {
                                                                        uint8_t t235 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                                                        uint8_t t236 = (uint8_t)(t235 == ((uint8_t)2ULL));
                                                                        if (!t236) {
                                                                            goto gm_lb25;
                                                                        }
                                                                        {
                                                                            memmove(((uint8_t *)&F.l29), (((uint8_t *)&F.l18) + 8), 96);
                                                                        }
                                                                        void * t237 = gm_l0;
                                                                        void * t238 = (void *)((uint8_t *)&F.l29);
                                                                        gm_tkn42u7na3t81 t239;
                                                                        memset(&t239, 0, sizeof t239);
                                                                        void * t240 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t237, t238, t239);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l30 = t240;
                                                                        void * t241 = gm_l0;
                                                                        void * t242 = (void *)(((uint8_t *)t241) + 440);
                                                                        void * t243 = gm_l0;
                                                                        void * t244 = GM_LD(void *, (((uint8_t *)t243) + 384));
                                                                        void * t245 = gm_l30;
                                                                        gm_t88rcucg1b7uk t246 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t245));
                                                                        gm_t88rcucg1b7uk t247 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t242, t244, t246);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l31 = t247;
                                                                        {
                                                                            void * t248 = gm_l0;
                                                                            gm_t88rcucg1b7uk t249 = gm_l31;
                                                                            void * t250 = (void *)((uint8_t *)&F.l29);
                                                                            gm_f_spread_source_fields_5csral7((void *)&gm_l71, (void *)NULL, cx, NULL, t248, t249, t250);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        uint8_t t251 = (uint8_t)((((uint8_t *)&gm_l71))[16] != 0);
                                                                        if (t251) {
                                                                            gm_b16_8 t252 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l71));
                                                                            gm_l32 = t252;
                                                                        } else {
                                                                            goto gm_lb14;
                                                                        }
                                                                        gm_b16_8 t253 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                                                        gm_l33 = t253;
                                                                        gm_l34 = ((uint64_t)0ULL);
                                                                        {
                                                                            for (;;) {
                                                                                uint64_t t254 = gm_l34;
                                                                                uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                                uint8_t t256 = (t254 < t255);
                                                                                if (!t256) {
                                                                                    goto gm_lb26;
                                                                                }
                                                                                {
                                                                                    void * t257 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                                                    uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                                    uint64_t t259 = gm_l34;
                                                                                    {
                                                                                        {
                                                                                            uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)t257) + (uintptr_t)t259 * 8));
                                                                                            gm_l35 = t260;
                                                                                            {
                                                                                                {
                                                                                                    void * t261 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                                                    uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                                                    uint64_t t263 = gm_l35;
                                                                                                    if ((uintptr_t)t263 >= (uintptr_t)(t262)) gm_trap_index((uintptr_t)t263, t262, gm_src7nt72u848oha, 283, 29);
                                                                                                    uint8_t t264 = (uint8_t)(GM_LD(void *, (((uint8_t *)t261) + (uintptr_t)t263 * 8)) != 0);
                                                                                                    if (!t264) {
                                                                                                        goto gm_lb32;
                                                                                                    }
                                                                                                    void * t265 = GM_LD(void *, (((uint8_t *)t261) + (uintptr_t)t263 * 8));
                                                                                                    gm_l36 = t265;
                                                                                                    void * t266 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                                                    uint64_t t267 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                                                    uint64_t t268 = gm_l35;
                                                                                                    if ((uintptr_t)t268 >= (uintptr_t)(t267)) gm_trap_index((uintptr_t)t268, t267, gm_src7nt72u848oha, 283, 40);
                                                                                                    void * t269 = gm_l0;
                                                                                                    void * t270 = gm_l36;
                                                                                                    void * t271 = (void *)((uint8_t *)&F.l9);
                                                                                                    void * t272 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t269, t270, t271);
                                                                                                    if (gm_unw.kind) {
                                                                                                        goto gm_lad;
                                                                                                    }
                                                                                                    GM_ST(void *, (((uint8_t *)t266) + (uintptr_t)t268 * 8), t272);
                                                                                                    goto gm_lb31;
                                                                                                }
gm_lb32:;
                                                                                            }
gm_lb31:;
                                                                                            goto gm_lb29;
                                                                                        }
gm_lb30:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 282, 17);
                                                                                    }
gm_lb29:;
                                                                                }
gm_lb28:;
                                                                                uint64_t t273 = gm_l34;
                                                                                uint64_t t274 = (uint64_t)((uint64_t)t273 + (uint64_t)((uint64_t)1ULL));
                                                                                gm_l34 = t274;
                                                                            }
                                                                        }
gm_lb26:;
                                                                        void * t275 = (void *)((uint8_t *)&F.l14);
                                                                        gm_f_clear_4qp22g2(t275);
                                                                        void * t276 = gm_l0;
                                                                        void * t277 = gm_l30;
                                                                        void * t278 = (void *)((uint8_t *)&F.l9);
                                                                        void * t279 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t276, t277, t278);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l37 = t279;
                                                                        gm_b16_8 t280 = gm_l32;
                                                                        gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&t280));
                                                                        gm_l38 = t281;
                                                                        gm_l39 = ((uint64_t)0ULL);
                                                                        {
                                                                            for (;;) {
                                                                                uint64_t t282 = gm_l39;
                                                                                uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                                                                uint8_t t284 = (t282 < t283);
                                                                                if (!t284) {
                                                                                    goto gm_lb33;
                                                                                }
                                                                                {
                                                                                    {
                                                                                        uint64_t t285 = gm_l39;
                                                                                        void * t286 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                                                                        uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                                                                        uint64_t t288 = gm_l39;
                                                                                        gm_tep2drsl9408b t289 = GM_LD(gm_tep2drsl9408b, (((uint8_t *)t286) + (uintptr_t)t288 * 24));
                                                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l72 + 0), t285);
                                                                                        GM_ST(gm_tep2drsl9408b, ((uint8_t *)&gm_l72 + 8), t289);
                                                                                    }
                                                                                    {
                                                                                        {
                                                                                            uint64_t t290 = GM_LD(uint64_t, ((uint8_t *)&gm_l72));
                                                                                            gm_l40 = t290;
                                                                                            {
                                                                                                memmove(((uint8_t *)&gm_l41), (((uint8_t *)&gm_l72) + 8), 24);
                                                                                            }
                                                                                            gm_tf5srh4mp4b3i t291;
                                                                                            memset(&t291, 0, sizeof t291);
                                                                                            gm_l42 = t291;
                                                                                            gm_b16_8 t292 = gm_l7;
                                                                                            gm_b16_8 t293 = GM_LD(gm_b16_8, ((uint8_t *)&t292));
                                                                                            gm_l43 = t293;
                                                                                            gm_l44 = ((uint64_t)0ULL);
                                                                                            {
                                                                                                for (;;) {
                                                                                                    uint64_t t294 = gm_l44;
                                                                                                    uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                                                                                    uint8_t t296 = (t294 < t295);
                                                                                                    if (!t296) {
                                                                                                        goto gm_lb38;
                                                                                                    }
                                                                                                    {
                                                                                                        {
                                                                                                            uint64_t t297 = gm_l44;
                                                                                                            void * t298 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                                                                                            uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                                                                                            uint64_t t300 = gm_l44;
                                                                                                            gm_t0mglksrkfa5e t301 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t298) + (uintptr_t)t300 * 40));
                                                                                                            GM_ST(uint64_t, ((uint8_t *)&gm_l73 + 0), t297);
                                                                                                            GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l73 + 8), t301);
                                                                                                        }
                                                                                                        {
                                                                                                            {
                                                                                                                uint64_t t302 = GM_LD(uint64_t, ((uint8_t *)&gm_l73));
                                                                                                                gm_l45 = t302;
                                                                                                                memmove(((uint8_t *)&F.l46), (((uint8_t *)&gm_l73) + 8), 40);
                                                                                                                gm_b16_8 t303 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                                                                                gm_b16_8 t304 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                                                                                                                uint8_t t305 = (gm_eq0iqiubfm7e(((uint8_t *)&t303), ((uint8_t *)&t304)));
                                                                                                                if (t305) {
                                                                                                                    uint64_t t306 = gm_l45;
                                                                                                                    gm_tf5srh4mp4b3i t307;
                                                                                                                    GM_ST(uint8_t, (uint8_t *)&t307 + 9, 0);
                                                                                                                    GM_ST(uint16_t, (uint8_t *)&t307 + 10, 0);
                                                                                                                    GM_ST(uint32_t, (uint8_t *)&t307 + 12, 0);
                                                                                                                    GM_ST(uint64_t, ((uint8_t *)&t307), t306);
                                                                                                                    ((uint8_t *)&t307)[8] = 1;
                                                                                                                    gm_l42 = t307;
                                                                                                                    goto gm_lb38;
                                                                                                                }
                                                                                                                goto gm_lb41;
                                                                                                            }
gm_lb42:;
                                                                                                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 289, 21);
                                                                                                        }
gm_lb41:;
                                                                                                    }
gm_lb40:;
                                                                                                    uint64_t t308 = gm_l44;
                                                                                                    uint64_t t309 = (uint64_t)((uint64_t)t308 + (uint64_t)((uint64_t)1ULL));
                                                                                                    gm_l44 = t309;
                                                                                                }
                                                                                            }
gm_lb38:;
                                                                                            uint8_t t310 = (uint8_t)((((uint8_t *)&gm_l42))[8] != 0);
                                                                                            if (t310) {
                                                                                                uint64_t t311 = GM_LD(uint64_t, ((uint8_t *)&gm_l42));
                                                                                                gm_l47 = t311;
                                                                                            } else {
                                                                                                void * t312 = gm_l0;
                                                                                                gm_tl874t2atnlh3 t313 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l29) + 80));
                                                                                                void * t314 = gm_l0;
                                                                                                gm_t88rcucg1b7uk t315 = gm_l1;
                                                                                                gm_b16_8 t316 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t314, t315);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_b16_8 t317 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                                                                                                gm_t6j6smj7qoctu t318;
                                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t318 + 0), t316);
                                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t318 + 16), t317);
                                                                                                gm_b16_8 t319 = gm_f_format_6fdilsr((void *)NULL, cx, NULL, &t318);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_b16_8 t320 = GM_LD(gm_b16_8, ((uint8_t *)&t319));
                                                                                                gm_b0_1 t321 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t312, t313, t320);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                goto gm_lb35;
                                                                                            }
                                                                                            void * t322 = GM_LD(void *, ((uint8_t *)&F.l11));
                                                                                            uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                                                                            uint64_t t324 = gm_l47;
                                                                                            if ((uintptr_t)t324 >= (uintptr_t)(t323)) gm_trap_index((uintptr_t)t324, t323, gm_src7nt72u848oha, 299, 24);
                                                                                            uint8_t t325 = GM_LD(uint8_t, (((uint8_t *)t322) + (uintptr_t)t324 * 1));
                                                                                            if (t325) {
                                                                                                void * t326 = gm_l0;
                                                                                                gm_tl874t2atnlh3 t327 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l29) + 80));
                                                                                                gm_b16_8 t328 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                                                                                                gm_tnpifv20irnph t329;
                                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t329 + 0), t328);
                                                                                                gm_b16_8 t330 = gm_f_format_adtncrl((void *)NULL, cx, NULL, t329);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&t330));
                                                                                                gm_b0_1 t332 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t326, t327, t331);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                goto gm_lb35;
                                                                                            }
                                                                                            void * t333 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                                            uint64_t t334 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                                            uint64_t t335 = gm_l47;
                                                                                            if ((uintptr_t)t335 >= (uintptr_t)(t334)) gm_trap_index((uintptr_t)t335, t334, gm_src7nt72u848oha, 305, 24);
                                                                                            {
                                                                                                {
                                                                                                    uint8_t t336 = (uint8_t)(GM_LD(void *, (((uint8_t *)t333) + (uintptr_t)t335 * 8)) != 0);
                                                                                                    if (t336) {
                                                                                                        goto gm_lb44;
                                                                                                    }
                                                                                                    gm_l74 = ((uint8_t)0);
                                                                                                    goto gm_lb43;
                                                                                                }
gm_lb44:;
                                                                                                {
                                                                                                    gm_l74 = ((uint8_t)1);
                                                                                                    goto gm_lb43;
                                                                                                }
gm_lb45:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 305, 24);
                                                                                            }
gm_lb43:;
                                                                                            uint8_t t337 = gm_l74;
                                                                                            if (t337) {
                                                                                                void * t338 = gm_l0;
                                                                                                gm_tl874t2atnlh3 t339 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l29) + 80));
                                                                                                gm_b16_8 t340 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                                                                                                gm_tnpifv20irnph t341;
                                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t341 + 0), t340);
                                                                                                gm_b16_8 t342 = gm_f_format_9tg469g((void *)NULL, cx, NULL, t341);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_b16_8 t343 = GM_LD(gm_b16_8, ((uint8_t *)&t342));
                                                                                                gm_b0_1 t344 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t338, t339, t343);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                            }
                                                                                            {
                                                                                                gm_t88rcucg1b7uk t345 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l41) + 16));
                                                                                                void * t346 = gm_l37;
                                                                                                uint64_t t347 = gm_l40;
                                                                                                if (!((uint64_t)(t347) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nt72u848oha, 306, 56);
                                                                                                uint32_t t348 = (uint32_t)t347;
                                                                                                gm_tbl8il92l97ut t349;
                                                                                                GM_ST(uint32_t, (uint8_t *)&t349 + 12, 0);
                                                                                                GM_ST(void *, ((uint8_t *)&t349 + 0), t346);
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t349 + 8), t348);
                                                                                                gm_tl874t2atnlh3 t350 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l29) + 80));
                                                                                                gm_t2utdmquh0c0o t351;
                                                                                                memset(&t351, 0, sizeof t351);
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t351 + 0), ((uint8_t)19ULL));
                                                                                                GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t351 + 8), t349);
                                                                                                void * t352 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t345, &t351, t350);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_l48 = t352;
                                                                                            }
                                                                                            void * t353 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                                            uint64_t t354 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                                            uint64_t t355 = gm_l47;
                                                                                            if ((uintptr_t)t355 >= (uintptr_t)(t354)) gm_trap_index((uintptr_t)t355, t354, gm_src7nt72u848oha, 307, 21);
                                                                                            void * t356 = gm_l0;
                                                                                            void * t357 = gm_l48;
                                                                                            void * t358 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                                                            uint64_t t359 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                                                            uint64_t t360 = gm_l47;
                                                                                            if ((uintptr_t)t360 >= (uintptr_t)(t359)) gm_trap_index((uintptr_t)t360, t359, gm_src7nt72u848oha, 307, 48);
                                                                                            gm_t88rcucg1b7uk t361 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t358) + (uintptr_t)t360 * 40) + 16));
                                                                                            void * t362 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t356, t357, t361);
                                                                                            if (gm_unw.kind) {
                                                                                                goto gm_lad;
                                                                                            }
                                                                                            GM_ST(void *, (((uint8_t *)t353) + (uintptr_t)t355 * 8), t362);
                                                                                            goto gm_lb36;
                                                                                        }
gm_lb37:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 287, 17);
                                                                                    }
gm_lb36:;
                                                                                }
gm_lb35:;
                                                                                uint64_t t363 = gm_l39;
                                                                                uint64_t t364 = (uint64_t)((uint64_t)t363 + (uint64_t)((uint64_t)1ULL));
                                                                                gm_l39 = t364;
                                                                            }
                                                                        }
gm_lb33:;
                                                                        goto gm_lb17;
                                                                    }
gm_lb25:;
                                                                }
                                                                {
                                                                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 251, 9);
                                                                }
                                                            }
gm_lb17:;
                                                        }
                                                        {
                                                            goto gm_lb15;
                                                        }
                                                    }
gm_lb16:;
                                                }
                                                {
                                                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 250, 5);
                                                }
                                            }
gm_lb15:;
                                        }
                                    }
gm_lb14:;
                                }
                                {
                                    uint64_t t365 = gm_l17;
                                    uint64_t t366 = (uint64_t)((uint64_t)t365 + (uint64_t)((uint64_t)1ULL));
                                    gm_l17 = t366;
                                }
                            }
                        }
gm_lb12:;
                    }
                    {
                        gm_l49 = ((uint8_t)0);
                        gm_l51 = ((uint64_t)1ULL);
                        uint64_t t367 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                        uint64_t t368 = (t367 > ((uint64_t)1ULL) ? t367 : ((uint64_t)1ULL));
                        gm_l50 = t368;
                        {
                            for (;;) {
                                uint64_t t369 = gm_l51;
                                uint64_t t370 = gm_l50;
                                uint8_t t371 = (t369 < t370);
                                if (!t371) {
                                    goto gm_lb46;
                                }
                                {
                                    {
                                        {
                                            uint64_t t372 = gm_l51;
                                            gm_l52 = t372;
                                            void * t373 = GM_LD(void *, ((uint8_t *)&F.l14));
                                            uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                            uint64_t t375 = gm_l52;
                                            uint64_t x378 = t375;
                                            uint64_t r376 = (uint64_t)(x378 - ((uint64_t)1ULL)); bool o377 = r376 > x378;
                                            if (o377) gm_trap("integer overflow in `-`", gm_src7nt72u848oha, 316, 20);
                                            uint64_t t379 = r376;
                                            if ((uintptr_t)t379 >= (uintptr_t)(t374)) gm_trap_index((uintptr_t)t379, t374, gm_src7nt72u848oha, 316, 12);
                                            uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)t373) + (uintptr_t)t379 * 8));
                                            void * t381 = GM_LD(void *, ((uint8_t *)&F.l14));
                                            uint64_t t382 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                            uint64_t t383 = gm_l52;
                                            if ((uintptr_t)t383 >= (uintptr_t)(t382)) gm_trap_index((uintptr_t)t383, t382, gm_src7nt72u848oha, 316, 29);
                                            uint64_t t384 = GM_LD(uint64_t, (((uint8_t *)t381) + (uintptr_t)t383 * 8));
                                            uint8_t t385 = (t380 > t384);
                                            if (t385) {
                                                gm_l49 = ((uint8_t)1);
                                            }
                                            goto gm_lb49;
                                        }
gm_lb50:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 315, 5);
                                    }
gm_lb49:;
                                }
gm_lb48:;
                                uint64_t t386 = gm_l51;
                                uint64_t t387 = (uint64_t)((uint64_t)t386 + (uint64_t)((uint64_t)1ULL));
                                gm_l51 = t387;
                            }
                        }
gm_lb46:;
                        uint8_t t388 = gm_l49;
                        if (t388) {
                            gm_b16_8 t389 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                            gm_l53 = t389;
                            gm_l54 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t390 = gm_l54;
                                    uint64_t t391 = GM_LD(uint64_t, (((uint8_t *)&gm_l53) + 8));
                                    uint8_t t392 = (t390 < t391);
                                    if (!t392) {
                                        goto gm_lb51;
                                    }
                                    {
                                        void * t393 = GM_LD(void *, ((uint8_t *)&gm_l53));
                                        uint64_t t394 = GM_LD(uint64_t, (((uint8_t *)&gm_l53) + 8));
                                        uint64_t t395 = gm_l54;
                                        {
                                            {
                                                uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)t393) + (uintptr_t)t395 * 8));
                                                gm_l55 = t396;
                                                {
                                                    {
                                                        void * t397 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                        uint64_t t398 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                        uint64_t t399 = gm_l55;
                                                        if ((uintptr_t)t399 >= (uintptr_t)(t398)) gm_trap_index((uintptr_t)t399, t398, gm_src7nt72u848oha, 320, 21);
                                                        uint8_t t400 = (uint8_t)(GM_LD(void *, (((uint8_t *)t397) + (uintptr_t)t399 * 8)) != 0);
                                                        if (!t400) {
                                                            goto gm_lb57;
                                                        }
                                                        void * t401 = GM_LD(void *, (((uint8_t *)t397) + (uintptr_t)t399 * 8));
                                                        gm_l56 = t401;
                                                        void * t402 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                        uint64_t t403 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                        uint64_t t404 = gm_l55;
                                                        if ((uintptr_t)t404 >= (uintptr_t)(t403)) gm_trap_index((uintptr_t)t404, t403, gm_src7nt72u848oha, 320, 32);
                                                        void * t405 = gm_l0;
                                                        void * t406 = gm_l56;
                                                        void * t407 = (void *)((uint8_t *)&F.l9);
                                                        void * t408 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t405, t406, t407);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        GM_ST(void *, (((uint8_t *)t402) + (uintptr_t)t404 * 8), t408);
                                                        goto gm_lb56;
                                                    }
gm_lb57:;
                                                }
gm_lb56:;
                                                goto gm_lb54;
                                            }
gm_lb55:;
                                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 319, 9);
                                        }
gm_lb54:;
                                    }
gm_lb53:;
                                    uint64_t t409 = gm_l54;
                                    uint64_t t410 = (uint64_t)((uint64_t)t409 + (uint64_t)((uint64_t)1ULL));
                                    gm_l54 = t410;
                                }
                            }
gm_lb51:;
                        }
                    }
                    {
                        gm_trqfvmjtt4sij t411;
                        gm_f_list_vp1djv1_2((void *)&t411, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l57 = t411;
                        gm_l59 = ((uint64_t)0ULL);
                        uint64_t t412 = gm_l8;
                        gm_l58 = t412;
                        {
                            for (;;) {
                                uint64_t t413 = gm_l59;
                                uint64_t t414 = gm_l58;
                                uint8_t t415 = (t413 < t414);
                                if (!t415) {
                                    goto gm_lb58;
                                }
                                {
                                    {
                                        {
                                            uint64_t t416 = gm_l59;
                                            gm_l60 = t416;
                                            {
                                                {
                                                    void * t417 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                    uint64_t t418 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                    uint64_t t419 = gm_l60;
                                                    if ((uintptr_t)t419 >= (uintptr_t)(t418)) gm_trap_index((uintptr_t)t419, t418, gm_src7nt72u848oha, 325, 17);
                                                    uint8_t t420 = (uint8_t)(GM_LD(void *, (((uint8_t *)t417) + (uintptr_t)t419 * 8)) != 0);
                                                    if (!t420) {
                                                        goto gm_lb64;
                                                    }
                                                    void * t421 = GM_LD(void *, (((uint8_t *)t417) + (uintptr_t)t419 * 8));
                                                    gm_l61 = t421;
                                                    void * t422 = (void *)((uint8_t *)&F.l57);
                                                    void * t423 = gm_l61;
                                                    gm_b0_1 t424 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t422, &(*(gm_tu9od693vb52r *)((uint8_t *)t423)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb60;
                                                }
gm_lb64:;
                                            }
gm_lb63:;
                                            {
                                                {
                                                    void * t425 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t426 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t427 = gm_l60;
                                                    gm_b16_8 t428 = GM_LD(gm_b16_8, (((uint8_t *)t425) + (uintptr_t)t427 * 40));
                                                    gm_b16_8 t429;
                                                    GM_ST(void *, (uint8_t *)&t429, (void *)(gm_sfdbfrv46lihd));
                                                    GM_ST(uintptr_t, (uint8_t *)&t429 + 8, (uintptr_t)(1));
                                                    uint8_t t430 = (gm_eq0iqiubfm7e(((uint8_t *)&t428), ((uint8_t *)&t429)));
                                                    if (!t430) {
                                                        goto gm_lb66;
                                                    }
                                                    void * t431 = gm_l0;
                                                    void * t432 = GM_LD(void *, (((uint8_t *)t431) + 384));
                                                    gm_t88rcucg1b7uk t433 = gm_l1;
                                                    gm_tkn42u7na3t81 t434 = gm_f_bits_struct_ty_l1kjtap(t432, GM_CONV(gm_csguankko4lmhd, t433));
                                                    gm_l76 = t434;
                                                    {
                                                        {
                                                            uint8_t t435 = (uint8_t)((((uint8_t *)&gm_l76))[4] != 0);
                                                            if (t435) {
                                                                goto gm_lb68;
                                                            }
                                                            gm_l75 = ((uint8_t)0);
                                                            goto gm_lb67;
                                                        }
gm_lb68:;
                                                        {
                                                            gm_l75 = ((uint8_t)1);
                                                            goto gm_lb67;
                                                        }
gm_lb69:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 330, 38);
                                                    }
gm_lb67:;
                                                    uint8_t t436 = gm_l75;
                                                    if (!t436) {
                                                        goto gm_lb66;
                                                    }
                                                    void * t437 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t438 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t439 = gm_l60;
                                                    gm_t88rcucg1b7uk t440 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t437) + (uintptr_t)t439 * 40) + 16));
                                                    gm_l62 = t440;
                                                    {
                                                        void * t441 = (void *)((uint8_t *)&F.l57);
                                                        void * t442 = gm_l0;
                                                        void * t443 = GM_LD(void *, (((uint8_t *)t442) + 384));
                                                        void * t444 = (void *)(((uint8_t *)t443) + 8);
                                                        gm_t88rcucg1b7uk t445 = gm_l62;
                                                        gm_tlehlk3mrhb8h t446;
                                                        gm_f_kind_jcnt4hm((void *)&t446, t444, GM_CONV(gm_csguankko4lmhd, t445));
                                                        uint8_t t447 = GM_LD(uint8_t, (((uint8_t *)&t446) + 0));
                                                        uint8_t t448 = (uint8_t)((t447 == ((uint8_t)4ULL)));
                                                        gm_tlehlk3mrhb8h t449;
                                                        memset(&t449, 0, sizeof t449);
                                                        GM_ST(uint8_t, ((uint8_t *)&t449 + 0), ((uint8_t)4ULL));
                                                        if (t448) {
                                                            gm_t88rcucg1b7uk t450 = gm_l62;
                                                            gm_tl874t2atnlh3 t451 = gm_l3;
                                                            gm_t2utdmquh0c0o t452;
                                                            memset(&t452, 0, sizeof t452);
                                                            GM_ST(uint8_t, ((uint8_t *)&t452 + 0), ((uint8_t)3ULL));
                                                            GM_ST(uint8_t, ((uint8_t *)&t452 + 8), ((uint8_t)0));
                                                            void * t453 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t450, &t452, t451);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            memmove(((uint8_t *)&gm_l77), ((uint8_t *)t453), 88);
                                                        } else {
                                                            gm_t88rcucg1b7uk t454 = gm_l62;
                                                            gm_tbil905j7kv47 t455;
                                                            gm_f_zero_s25l990((void *)&t455, (void *)NULL, cx, NULL);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_tl874t2atnlh3 t456 = gm_l3;
                                                            gm_t2utdmquh0c0o t457;
                                                            GM_ST(uint8_t, (uint8_t *)&t457 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t457 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t457 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t457 + 56, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t457 + 0), ((uint8_t)0ULL));
                                                            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t457 + 8), t455);
                                                            void * t458 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t454, &t457, t456);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            memmove(((uint8_t *)&gm_l77), ((uint8_t *)t458), 88);
                                                        }
                                                        gm_b0_1 t459 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t441, &(*(gm_tu9od693vb52r *)((uint8_t *)&gm_l77)));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb60;
                                                }
gm_lb66:;
                                            }
gm_lb65:;
                                            {
                                                {
                                                    void * t460 = gm_l0;
                                                    uint32_t t461 = gm_l4;
                                                    uint64_t t462 = gm_l60;
                                                    void * t463 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t464 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t465 = gm_l60;
                                                    gm_t88rcucg1b7uk t466 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t463) + (uintptr_t)t465 * 40) + 16));
                                                    void * t467 = gm_f_field_default_4ssmakm((void *)NULL, cx, NULL, t460, t461, t462, t466);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l78 = t467;
                                                    uint8_t t468 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l78)) != 0);
                                                    if (!t468) {
                                                        goto gm_lb71;
                                                    }
                                                    void * t469 = GM_LD(void *, ((uint8_t *)&gm_l78));
                                                    gm_l63 = t469;
                                                    void * t470 = (void *)((uint8_t *)&F.l57);
                                                    void * t471 = gm_l63;
                                                    gm_b0_1 t472 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t470, &(*(gm_tu9od693vb52r *)((uint8_t *)t471)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb70;
                                                }
gm_lb71:;
                                                uint8_t t473 = gm_l15;
                                                uint8_t t474 = (uint8_t)!t473;
                                                if (t474) {
                                                    void * t475 = gm_l0;
                                                    gm_tl874t2atnlh3 t476 = gm_l3;
                                                    void * t477 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t478 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t479 = gm_l60;
                                                    gm_b16_8 t480 = GM_LD(gm_b16_8, (((uint8_t *)t477) + (uintptr_t)t479 * 40));
                                                    gm_tnpifv20irnph t481;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t481 + 0), t480);
                                                    gm_b16_8 t482 = gm_f_format_843cvhd((void *)NULL, cx, NULL, t481);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t483 = GM_LD(gm_b16_8, ((uint8_t *)&t482));
                                                    gm_b0_1 t484 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t475, t476, t483);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                void * t485 = (void *)((uint8_t *)&F.l57);
                                                void * t486 = gm_l0;
                                                void * t487 = GM_LD(void *, (((uint8_t *)t486) + 384));
                                                gm_tl874t2atnlh3 t488 = gm_l3;
                                                void * t489 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t487, t488);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b0_1 t490 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t485, &(*(gm_tu9od693vb52r *)((uint8_t *)t489)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
gm_lb70:;
                                            goto gm_lb61;
                                        }
gm_lb62:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 324, 5);
                                    }
gm_lb61:;
                                }
gm_lb60:;
                                uint64_t t491 = gm_l59;
                                uint64_t t492 = (uint64_t)((uint64_t)t491 + (uint64_t)((uint64_t)1ULL));
                                gm_l59 = t492;
                            }
                        }
gm_lb58:;
                    }
                    {
                        gm_t88rcucg1b7uk t493 = gm_l1;
                        gm_b16_8 t494 = GM_LD(gm_b16_8, ((uint8_t *)&F.l57));
                        gm_tl874t2atnlh3 t495 = gm_l3;
                        gm_t2utdmquh0c0o t496;
                        memset(&t496, 0, sizeof t496);
                        GM_ST(uint8_t, ((uint8_t *)&t496 + 0), ((uint8_t)36ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t496 + 8), t494);
                        void * t497 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t493, &t496, t495);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l64 = t497;
                        uint64_t t498 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        uint8_t t499 = ((t498 == ((uint64_t)0ULL)));
                        if (t499) {
                            void * t500 = gm_l64;
                            F.ret = t500;
                            goto gm_fret;
                        }
                        gm_t88rcucg1b7uk t501 = gm_l1;
                        gm_b16_8 t502 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                        void * t503 = gm_l64;
                        gm_tl874t2atnlh3 t504 = gm_l3;
                        void * t505 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t501, t502, t503, t504);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l65 = t505;
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                void * t506 = gm_l0;
                void * t507 = GM_LD(void *, (((uint8_t *)t506) + 384));
                gm_tl874t2atnlh3 t508 = gm_l3;
                void * t509 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t507, t508);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t509;
                goto gm_fret;
                gm_l65 = ((void *)0);
            }
        }
gm_lb1:;
    }
    {
        void * t510 = gm_l65;
        F.ret = t510;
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
__attribute__((aligned(4))) void * gm_f_construct_struct_ve6tb88_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_construct_struct_ve6tb88 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* args */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint32_t gm_l4; /* id */
    gm_tjpqvfd72o62u gm_l5; /* info */
    gm_t6j6smj7qoctu gm_l6; /* h */
    gm_b16_8 gm_l7; /* fields */
    uint64_t gm_l8; /* n */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint8_t gm_l15; /* bad_args */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_t08olq97rscn3 gm_l20; /* fname */
    gm_tf5srh4mp4b3i gm_l22; /* found */
    gm_b16_8 gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* i */
    uint64_t gm_l27; /* i */
    void * gm_l28; /* v */
    void * gm_l30; /* v */
    gm_t88rcucg1b7uk gm_l31; /* vt */
    gm_b16_8 gm_l32; /* src */
    gm_b16_8 gm_l33; /* <tmp> */
    uint64_t gm_l34; /* <tmp> */
    uint64_t gm_l35; /* w */
    void * gm_l36; /* x */
    void * gm_l37; /* base */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    uint64_t gm_l40; /* k */
    gm_tep2drsl9408b gm_l41; /* sf */
    gm_tf5srh4mp4b3i gm_l42; /* found */
    gm_b16_8 gm_l43; /* <tmp> */
    uint64_t gm_l44; /* <tmp> */
    uint64_t gm_l45; /* i */
    uint64_t gm_l47; /* i */
    void * gm_l48; /* proj */
    uint8_t gm_l49; /* out_of_order */
    uint64_t gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    uint64_t gm_l52; /* k */
    gm_b16_8 gm_l53; /* <tmp> */
    uint64_t gm_l54; /* <tmp> */
    uint64_t gm_l55; /* w */
    void * gm_l56; /* v */
    uint64_t gm_l58; /* <tmp> */
    uint64_t gm_l59; /* <tmp> */
    uint64_t gm_l60; /* i */
    void * gm_l61; /* v */
    gm_t88rcucg1b7uk gm_l62; /* ft */
    void * gm_l63; /* d */
    void * gm_l64; /* agg */
    GM_STACK_CHECK(&F, 5231u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l65;
    gm_tlehlk3mrhb8h gm_l66;
    gm_t8cc1mtbrhlpt gm_l67;
    gm_ttu09lij36f8c gm_l68;
    gm_th2lqbo77pvsc gm_l69;
    gm_t8ta482bl6be0 gm_l70;
    gm_th2lqbo77pvsc gm_l71;
    gm_tjvm1fbs3qbum gm_l72;
    gm_t8ta482bl6be0 gm_l73;
    uint8_t gm_l74;
    uint8_t gm_l75;
    gm_tkn42u7na3t81 gm_l76;
    gm_tu9od693vb52r gm_l77;
    void * gm_l78;
    {
        {
            {
                {
                    {
                        void * t73 = gm_l0;
                        void * t74 = GM_LD(void *, (((uint8_t *)t73) + 384));
                        void * t75 = (void *)(((uint8_t *)t74) + 8);
                        gm_t88rcucg1b7uk t76 = gm_l1;
                        gm_f_kind_jcnt4hm((void *)&gm_l66, t75, GM_CONV(gm_csguankko4lmhd, t76));
                        uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l66) + 0));
                        uint8_t t78 = (uint8_t)(t77 == ((uint8_t)17ULL));
                        if (!t78) {
                            goto gm_lb2;
                        }
                        uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)&gm_l66) + 8));
                        gm_l4 = t79;
                        {
                            {
                                {
                                    void * t80 = gm_l0;
                                    void * t81 = GM_LD(void *, (((uint8_t *)t80) + 384));
                                    gm_t88rcucg1b7uk t82 = gm_l1;
                                    gm_f_soa_info_pq4q43l((void *)&gm_l67, t81, GM_CONV(gm_csguankko4lmhd, t82));
                                }
                                uint8_t t83 = (uint8_t)((((uint8_t *)&gm_l67))[32] != 0);
                                if (!t83) {
                                    goto gm_lb4;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l67), 32);
                                }
                                {
                                    void * t84 = gm_l0;
                                    gm_t88rcucg1b7uk t85 = gm_l1;
                                    gm_b16_8 t86 = gm_l2;
                                    gm_tl874t2atnlh3 t87 = gm_l3;
                                    void * t88 = gm_f_soa_construct_8nun9tl_sso7d0d((void *)NULL, cx, NULL, t84, t85, &(*(gm_tjpqvfd72o62u *)((uint8_t *)&gm_l5)), t86, t87);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.ret = t88;
                                    goto gm_fret;
                                }
                            }
gm_lb4:;
                        }
gm_lb3:;
                        {
                            {
                                {
                                    void * t89 = gm_l0;
                                    gm_t88rcucg1b7uk t90 = gm_l1;
                                    gm_f_hidden_field_u7uao2s((void *)&gm_l68, t89, GM_CONV(gm_csguankko4lmhd, t90));
                                }
                                uint8_t t91 = (uint8_t)((((uint8_t *)&gm_l68))[32] != 0);
                                if (!t91) {
                                    goto gm_lb6;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l6), ((uint8_t *)&gm_l68), 32);
                                }
                                {
                                    void * t92 = gm_l0;
                                    gm_tl874t2atnlh3 t93 = gm_l3;
                                    void * t94 = gm_l0;
                                    gm_t88rcucg1b7uk t95 = gm_l1;
                                    gm_b16_8 t96 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t94, t95);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l6) + 16));
                                    gm_b16_8 t98 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l6));
                                    gm_tfeab279c16rr t99;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t99 + 0), t96);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t99 + 16), t97);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t99 + 32), t98);
                                    gm_b16_8 t100 = gm_f_format_0o67o8r_sso7d0d((void *)NULL, cx, NULL, &t99);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&t100));
                                    gm_b0_1 t102 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t92, t93, t101);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t103 = gm_l0;
                                void * t104 = GM_LD(void *, (((uint8_t *)t103) + 384));
                                gm_tl874t2atnlh3 t105 = gm_l3;
                                void * t106 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t104, t105);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.ret = t106;
                                goto gm_fret;
                            }
gm_lb6:;
                        }
gm_lb5:;
                        uint32_t t107 = gm_l4;
                        void * t108 = gm_l0;
                        void * t109 = GM_LD(void *, (((uint8_t *)t108) + 384));
                        gm_b16_8 t110 = GM_LD(gm_b16_8, (((uint8_t *)t109) + 1992));
                        uint8_t t111 = 0;
                        for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t110) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t110))) + i * 4, ((uint8_t *)&t107))) { t111 = 1; break; }
                        uint8_t t112 = (uint8_t)(t111);
                        if (t112) {
                            void * t113 = gm_l0;
                            gm_tl874t2atnlh3 t114 = gm_l3;
                            void * t115 = gm_l0;
                            gm_t88rcucg1b7uk t116 = gm_l1;
                            gm_b16_8 t117 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t115, t116);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_tnpifv20irnph t118;
                            GM_ST(gm_b16_8, ((uint8_t *)&t118 + 0), t117);
                            gm_b16_8 t119 = gm_f_format_s1oodgm_sso7d0d((void *)NULL, cx, NULL, t118);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&t119));
                            gm_b0_1 t121 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t113, t114, t120);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            void * t122 = gm_l0;
                            void * t123 = GM_LD(void *, (((uint8_t *)t122) + 384));
                            gm_tl874t2atnlh3 t124 = gm_l3;
                            void * t125 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t123, t124);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t125;
                            goto gm_fret;
                        }
                    }
                    {
                        void * t126 = gm_l0;
                        void * t127 = GM_LD(void *, (((uint8_t *)t126) + 384));
                        gm_t88rcucg1b7uk t128 = gm_l1;
                        gm_f_struct_fields_chqu3it((void *)&gm_l69, t127, GM_CONV(gm_csguankko4lmhd, t128));
                        uint8_t t129 = (uint8_t)((((uint8_t *)&gm_l69))[16] != 0);
                        if (t129) {
                            gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l69));
                            gm_l7 = t130;
                        } else {
                            gm_b16_8 t131 = gm_f_empty_slice_ose1ba9();
                            gm_l7 = t131;
                        }
                        uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        gm_l8 = t132;
                        gm_trqfvmjtt4sij t133;
                        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t133, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l9 = t133;
                        gm_trqfvmjtt4sij t134;
                        gm_f_list_pmp06kq_sso7d0d((void *)&t134, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l10 = t134;
                        gm_trqfvmjtt4sij t135;
                        gm_f_list_s83jn2q_sso7d0d((void *)&t135, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l11 = t135;
                        gm_l13 = ((uint64_t)0ULL);
                        uint64_t t136 = gm_l8;
                        gm_l12 = t136;
                        {
                            for (;;) {
                                uint64_t t137 = gm_l13;
                                uint64_t t138 = gm_l12;
                                uint8_t t139 = (t137 < t138);
                                if (!t139) {
                                    goto gm_lb7;
                                }
                                {
                                    {
                                        {
                                            void * t140 = (void *)((uint8_t *)&F.l10);
                                            gm_b0_1 t141 = gm_f_push_r2k6rjf_sso7d0d((void *)NULL, cx, NULL, t140, ((void *)0));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            void * t142 = (void *)((uint8_t *)&F.l11);
                                            gm_b0_1 t143 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t142, ((uint8_t)0));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb10;
                                        }
gm_lb11:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 244, 5);
                                    }
gm_lb10:;
                                }
gm_lb9:;
                                uint64_t t144 = gm_l13;
                                uint64_t t145 = (uint64_t)((uint64_t)t144 + (uint64_t)((uint64_t)1ULL));
                                gm_l13 = t145;
                            }
                        }
gm_lb7:;
                        gm_trqfvmjtt4sij t146;
                        gm_f_list_5dhgg4i_sso7d0d((void *)&t146, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l14 = t146;
                        gm_l15 = ((uint8_t)0);
                        gm_b16_8 t147 = gm_l2;
                        gm_l16 = t147;
                        gm_l17 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                {
                                    uint64_t t148 = gm_l17;
                                    uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint8_t t150 = (t148 < t149);
                                    if (!t150) {
                                        goto gm_lb12;
                                    }
                                    {
                                        {
                                            void * t151 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                            uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                            uint64_t t153 = gm_l17;
                                            {
                                                {
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&F.l18), (((uint8_t *)t151) + (uintptr_t)t153 * 152), 152);
                                                            {
                                                                {
                                                                    {
                                                                        uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                                                        uint8_t t155 = (uint8_t)(t154 == ((uint8_t)0ULL));
                                                                        if (!t155) {
                                                                            goto gm_lb18;
                                                                        }
                                                                        memmove(((uint8_t *)&F.l19), (((uint8_t *)&F.l18) + 8), 96);
                                                                        uint8_t t156 = gm_l15;
                                                                        uint8_t t157 = (uint8_t)!t156;
                                                                        if (t157) {
                                                                            void * t158 = gm_l0;
                                                                            gm_tl874t2atnlh3 t159 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l19) + 80));
                                                                            void * t160 = gm_l0;
                                                                            gm_t88rcucg1b7uk t161 = gm_l1;
                                                                            gm_b16_8 t162 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t160, t161);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            void * t163 = gm_l0;
                                                                            gm_t88rcucg1b7uk t164 = gm_l1;
                                                                            gm_b16_8 t165 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t163, t164);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_t6j6smj7qoctu t166;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t166 + 0), t162);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t166 + 16), t165);
                                                                            gm_b16_8 t167 = gm_f_format_1e409ou_sso7d0d((void *)NULL, cx, NULL, &t166);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t168 = GM_LD(gm_b16_8, ((uint8_t *)&t167));
                                                                            gm_b0_1 t169 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t158, t159, t168);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        gm_l15 = ((uint8_t)1);
                                                                        goto gm_lb17;
                                                                    }
gm_lb18:;
                                                                    {
                                                                        uint8_t t170 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                                                        uint8_t t171 = (uint8_t)(t170 == ((uint8_t)1ULL));
                                                                        if (!t171) {
                                                                            goto gm_lb19;
                                                                        }
                                                                        {
                                                                            memmove(((uint8_t *)&gm_l20), (((uint8_t *)&F.l18) + 8), 32);
                                                                        }
                                                                        {
                                                                            memmove(((uint8_t *)&F.l21), ((((uint8_t *)&F.l18) + 8) + 32), 96);
                                                                        }
                                                                        gm_tf5srh4mp4b3i t172;
                                                                        memset(&t172, 0, sizeof t172);
                                                                        gm_l22 = t172;
                                                                        gm_b16_8 t173 = gm_l7;
                                                                        gm_b16_8 t174 = GM_LD(gm_b16_8, ((uint8_t *)&t173));
                                                                        gm_l23 = t174;
                                                                        gm_l24 = ((uint64_t)0ULL);
                                                                        {
                                                                            for (;;) {
                                                                                uint64_t t175 = gm_l24;
                                                                                uint64_t t176 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                                                uint8_t t177 = (t175 < t176);
                                                                                if (!t177) {
                                                                                    goto gm_lb20;
                                                                                }
                                                                                {
                                                                                    {
                                                                                        uint64_t t178 = gm_l24;
                                                                                        void * t179 = GM_LD(void *, ((uint8_t *)&gm_l23));
                                                                                        uint64_t t180 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                                                        uint64_t t181 = gm_l24;
                                                                                        gm_t0mglksrkfa5e t182 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t179) + (uintptr_t)t181 * 40));
                                                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l70 + 0), t178);
                                                                                        GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l70 + 8), t182);
                                                                                    }
                                                                                    {
                                                                                        {
                                                                                            uint64_t t183 = GM_LD(uint64_t, ((uint8_t *)&gm_l70));
                                                                                            gm_l25 = t183;
                                                                                            memmove(((uint8_t *)&F.l26), (((uint8_t *)&gm_l70) + 8), 40);
                                                                                            gm_b16_8 t184 = GM_LD(gm_b16_8, ((uint8_t *)&F.l26));
                                                                                            gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                                                                                            uint8_t t186 = (gm_eq0iqiubfm7e(((uint8_t *)&t184), ((uint8_t *)&t185)));
                                                                                            if (t186) {
                                                                                                uint64_t t187 = gm_l25;
                                                                                                gm_tf5srh4mp4b3i t188;
                                                                                                GM_ST(uint8_t, (uint8_t *)&t188 + 9, 0);
                                                                                                GM_ST(uint16_t, (uint8_t *)&t188 + 10, 0);
                                                                                                GM_ST(uint32_t, (uint8_t *)&t188 + 12, 0);
                                                                                                GM_ST(uint64_t, ((uint8_t *)&t188), t187);
                                                                                                ((uint8_t *)&t188)[8] = 1;
                                                                                                gm_l22 = t188;
                                                                                                goto gm_lb20;
                                                                                            }
                                                                                            goto gm_lb23;
                                                                                        }
gm_lb24:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 260, 17);
                                                                                    }
gm_lb23:;
                                                                                }
gm_lb22:;
                                                                                uint64_t t189 = gm_l24;
                                                                                uint64_t t190 = (uint64_t)((uint64_t)t189 + (uint64_t)((uint64_t)1ULL));
                                                                                gm_l24 = t190;
                                                                            }
                                                                        }
gm_lb20:;
                                                                        uint8_t t191 = (uint8_t)((((uint8_t *)&gm_l22))[8] != 0);
                                                                        if (t191) {
                                                                            uint64_t t192 = GM_LD(uint64_t, ((uint8_t *)&gm_l22));
                                                                            gm_l27 = t192;
                                                                        } else {
                                                                            void * t193 = gm_l0;
                                                                            gm_tl874t2atnlh3 t194 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l20) + 16));
                                                                            void * t195 = gm_l0;
                                                                            gm_t88rcucg1b7uk t196 = gm_l1;
                                                                            gm_b16_8 t197 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t195, t196);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t198 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                                                                            gm_t6j6smj7qoctu t199;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t199 + 0), t197);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t199 + 16), t198);
                                                                            gm_b16_8 t200 = gm_f_format_lc07prd_sso7d0d((void *)NULL, cx, NULL, &t199);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t201 = GM_LD(gm_b16_8, ((uint8_t *)&t200));
                                                                            gm_b0_1 t202 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t193, t194, t201);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            void * t203 = gm_l0;
                                                                            void * t204 = (void *)((uint8_t *)&F.l21);
                                                                            gm_tkn42u7na3t81 t205;
                                                                            memset(&t205, 0, sizeof t205);
                                                                            void * t206 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t203, t204, t205);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            goto gm_lb14;
                                                                        }
                                                                        void * t207 = GM_LD(void *, ((uint8_t *)&F.l11));
                                                                        uint64_t t208 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                                                        uint64_t t209 = gm_l27;
                                                                        if ((uintptr_t)t209 >= (uintptr_t)(t208)) gm_trap_index((uintptr_t)t209, t208, gm_src7nt72u848oha, 271, 20);
                                                                        uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)t207) + (uintptr_t)t209 * 1));
                                                                        if (t210) {
                                                                            void * t211 = gm_l0;
                                                                            gm_tl874t2atnlh3 t212 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l20) + 16));
                                                                            gm_b16_8 t213 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                                                                            gm_tnpifv20irnph t214;
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t214 + 0), t213);
                                                                            gm_b16_8 t215 = gm_f_format_bbsjt91_sso7d0d((void *)NULL, cx, NULL, t214);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                            gm_b16_8 t216 = GM_LD(gm_b16_8, ((uint8_t *)&t215));
                                                                            gm_b0_1 t217 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t211, t212, t216);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        void * t218 = GM_LD(void *, ((uint8_t *)&F.l11));
                                                                        uint64_t t219 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                                                        uint64_t t220 = gm_l27;
                                                                        if ((uintptr_t)t220 >= (uintptr_t)(t219)) gm_trap_index((uintptr_t)t220, t219, gm_src7nt72u848oha, 272, 17);
                                                                        GM_ST(uint8_t, (((uint8_t *)t218) + (uintptr_t)t220 * 1), ((uint8_t)1));
                                                                        void * t221 = gm_l0;
                                                                        void * t222 = (void *)((uint8_t *)&F.l21);
                                                                        void * t223 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                                        uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                                        uint64_t t225 = gm_l27;
                                                                        if ((uintptr_t)t225 >= (uintptr_t)(t224)) gm_trap_index((uintptr_t)t225, t224, gm_src7nt72u848oha, 273, 41);
                                                                        gm_t88rcucg1b7uk t226 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t223) + (uintptr_t)t225 * 40) + 16));
                                                                        void * t227 = gm_f_field_value_19vleud_sso7d0d((void *)NULL, cx, NULL, t221, t222, t226);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l28 = t227;
                                                                        void * t228 = (void *)((uint8_t *)&F.l14);
                                                                        uint64_t t229 = gm_l27;
                                                                        gm_b0_1 t230 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t228, t229);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        void * t231 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                        uint64_t t232 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                        uint64_t t233 = gm_l27;
                                                                        if ((uintptr_t)t233 >= (uintptr_t)(t232)) gm_trap_index((uintptr_t)t233, t232, gm_src7nt72u848oha, 275, 17);
                                                                        void * t234 = gm_l28;
                                                                        GM_ST(void *, (((uint8_t *)t231) + (uintptr_t)t233 * 8), t234);
                                                                        goto gm_lb17;
                                                                    }
gm_lb19:;
                                                                }
                                                                {
                                                                    {
                                                                        uint8_t t235 = GM_LD(uint8_t, (((uint8_t *)&F.l18) + 0));
                                                                        uint8_t t236 = (uint8_t)(t235 == ((uint8_t)2ULL));
                                                                        if (!t236) {
                                                                            goto gm_lb25;
                                                                        }
                                                                        {
                                                                            memmove(((uint8_t *)&F.l29), (((uint8_t *)&F.l18) + 8), 96);
                                                                        }
                                                                        void * t237 = gm_l0;
                                                                        void * t238 = (void *)((uint8_t *)&F.l29);
                                                                        gm_tkn42u7na3t81 t239;
                                                                        memset(&t239, 0, sizeof t239);
                                                                        void * t240 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t237, t238, t239);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l30 = t240;
                                                                        void * t241 = gm_l0;
                                                                        void * t242 = (void *)(((uint8_t *)t241) + 440);
                                                                        void * t243 = gm_l0;
                                                                        void * t244 = GM_LD(void *, (((uint8_t *)t243) + 384));
                                                                        void * t245 = gm_l30;
                                                                        gm_t88rcucg1b7uk t246 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t245));
                                                                        gm_t88rcucg1b7uk t247 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t242, t244, t246);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l31 = t247;
                                                                        {
                                                                            void * t248 = gm_l0;
                                                                            gm_t88rcucg1b7uk t249 = gm_l31;
                                                                            void * t250 = (void *)((uint8_t *)&F.l29);
                                                                            gm_f_spread_source_fields_5csral7_sso7d0d((void *)&gm_l71, (void *)NULL, cx, NULL, t248, t249, t250);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_lad;
                                                                            }
                                                                        }
                                                                        uint8_t t251 = (uint8_t)((((uint8_t *)&gm_l71))[16] != 0);
                                                                        if (t251) {
                                                                            gm_b16_8 t252 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l71));
                                                                            gm_l32 = t252;
                                                                        } else {
                                                                            goto gm_lb14;
                                                                        }
                                                                        gm_b16_8 t253 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                                                                        gm_l33 = t253;
                                                                        gm_l34 = ((uint64_t)0ULL);
                                                                        {
                                                                            for (;;) {
                                                                                uint64_t t254 = gm_l34;
                                                                                uint64_t t255 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                                uint8_t t256 = (t254 < t255);
                                                                                if (!t256) {
                                                                                    goto gm_lb26;
                                                                                }
                                                                                {
                                                                                    void * t257 = GM_LD(void *, ((uint8_t *)&gm_l33));
                                                                                    uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)&gm_l33) + 8));
                                                                                    uint64_t t259 = gm_l34;
                                                                                    {
                                                                                        {
                                                                                            uint64_t t260 = GM_LD(uint64_t, (((uint8_t *)t257) + (uintptr_t)t259 * 8));
                                                                                            gm_l35 = t260;
                                                                                            {
                                                                                                {
                                                                                                    void * t261 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                                                    uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                                                    uint64_t t263 = gm_l35;
                                                                                                    if ((uintptr_t)t263 >= (uintptr_t)(t262)) gm_trap_index((uintptr_t)t263, t262, gm_src7nt72u848oha, 283, 29);
                                                                                                    uint8_t t264 = (uint8_t)(GM_LD(void *, (((uint8_t *)t261) + (uintptr_t)t263 * 8)) != 0);
                                                                                                    if (!t264) {
                                                                                                        goto gm_lb32;
                                                                                                    }
                                                                                                    void * t265 = GM_LD(void *, (((uint8_t *)t261) + (uintptr_t)t263 * 8));
                                                                                                    gm_l36 = t265;
                                                                                                    void * t266 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                                                    uint64_t t267 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                                                    uint64_t t268 = gm_l35;
                                                                                                    if ((uintptr_t)t268 >= (uintptr_t)(t267)) gm_trap_index((uintptr_t)t268, t267, gm_src7nt72u848oha, 283, 40);
                                                                                                    void * t269 = gm_l0;
                                                                                                    void * t270 = gm_l36;
                                                                                                    void * t271 = (void *)((uint8_t *)&F.l9);
                                                                                                    void * t272 = gm_f_bind_temp_sa5rcbr_sso7d0d((void *)NULL, cx, NULL, t269, t270, t271);
                                                                                                    if (gm_unw.kind) {
                                                                                                        goto gm_lad;
                                                                                                    }
                                                                                                    GM_ST(void *, (((uint8_t *)t266) + (uintptr_t)t268 * 8), t272);
                                                                                                    goto gm_lb31;
                                                                                                }
gm_lb32:;
                                                                                            }
gm_lb31:;
                                                                                            goto gm_lb29;
                                                                                        }
gm_lb30:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 282, 17);
                                                                                    }
gm_lb29:;
                                                                                }
gm_lb28:;
                                                                                uint64_t t273 = gm_l34;
                                                                                uint64_t t274 = (uint64_t)((uint64_t)t273 + (uint64_t)((uint64_t)1ULL));
                                                                                gm_l34 = t274;
                                                                            }
                                                                        }
gm_lb26:;
                                                                        void * t275 = (void *)((uint8_t *)&F.l14);
                                                                        gm_f_clear_4qp22g2(t275);
                                                                        void * t276 = gm_l0;
                                                                        void * t277 = gm_l30;
                                                                        void * t278 = (void *)((uint8_t *)&F.l9);
                                                                        void * t279 = gm_f_bind_temp_sa5rcbr_sso7d0d((void *)NULL, cx, NULL, t276, t277, t278);
                                                                        if (gm_unw.kind) {
                                                                            goto gm_lad;
                                                                        }
                                                                        gm_l37 = t279;
                                                                        gm_b16_8 t280 = gm_l32;
                                                                        gm_b16_8 t281 = GM_LD(gm_b16_8, ((uint8_t *)&t280));
                                                                        gm_l38 = t281;
                                                                        gm_l39 = ((uint64_t)0ULL);
                                                                        {
                                                                            for (;;) {
                                                                                uint64_t t282 = gm_l39;
                                                                                uint64_t t283 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                                                                uint8_t t284 = (t282 < t283);
                                                                                if (!t284) {
                                                                                    goto gm_lb33;
                                                                                }
                                                                                {
                                                                                    {
                                                                                        uint64_t t285 = gm_l39;
                                                                                        void * t286 = GM_LD(void *, ((uint8_t *)&gm_l38));
                                                                                        uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                                                                                        uint64_t t288 = gm_l39;
                                                                                        gm_tep2drsl9408b t289 = GM_LD(gm_tep2drsl9408b, (((uint8_t *)t286) + (uintptr_t)t288 * 24));
                                                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l72 + 0), t285);
                                                                                        GM_ST(gm_tep2drsl9408b, ((uint8_t *)&gm_l72 + 8), t289);
                                                                                    }
                                                                                    {
                                                                                        {
                                                                                            uint64_t t290 = GM_LD(uint64_t, ((uint8_t *)&gm_l72));
                                                                                            gm_l40 = t290;
                                                                                            {
                                                                                                memmove(((uint8_t *)&gm_l41), (((uint8_t *)&gm_l72) + 8), 24);
                                                                                            }
                                                                                            gm_tf5srh4mp4b3i t291;
                                                                                            memset(&t291, 0, sizeof t291);
                                                                                            gm_l42 = t291;
                                                                                            gm_b16_8 t292 = gm_l7;
                                                                                            gm_b16_8 t293 = GM_LD(gm_b16_8, ((uint8_t *)&t292));
                                                                                            gm_l43 = t293;
                                                                                            gm_l44 = ((uint64_t)0ULL);
                                                                                            {
                                                                                                for (;;) {
                                                                                                    uint64_t t294 = gm_l44;
                                                                                                    uint64_t t295 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                                                                                    uint8_t t296 = (t294 < t295);
                                                                                                    if (!t296) {
                                                                                                        goto gm_lb38;
                                                                                                    }
                                                                                                    {
                                                                                                        {
                                                                                                            uint64_t t297 = gm_l44;
                                                                                                            void * t298 = GM_LD(void *, ((uint8_t *)&gm_l43));
                                                                                                            uint64_t t299 = GM_LD(uint64_t, (((uint8_t *)&gm_l43) + 8));
                                                                                                            uint64_t t300 = gm_l44;
                                                                                                            gm_t0mglksrkfa5e t301 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t298) + (uintptr_t)t300 * 40));
                                                                                                            GM_ST(uint64_t, ((uint8_t *)&gm_l73 + 0), t297);
                                                                                                            GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l73 + 8), t301);
                                                                                                        }
                                                                                                        {
                                                                                                            {
                                                                                                                uint64_t t302 = GM_LD(uint64_t, ((uint8_t *)&gm_l73));
                                                                                                                gm_l45 = t302;
                                                                                                                memmove(((uint8_t *)&F.l46), (((uint8_t *)&gm_l73) + 8), 40);
                                                                                                                gm_b16_8 t303 = GM_LD(gm_b16_8, ((uint8_t *)&F.l46));
                                                                                                                gm_b16_8 t304 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                                                                                                                uint8_t t305 = (gm_eq0iqiubfm7e(((uint8_t *)&t303), ((uint8_t *)&t304)));
                                                                                                                if (t305) {
                                                                                                                    uint64_t t306 = gm_l45;
                                                                                                                    gm_tf5srh4mp4b3i t307;
                                                                                                                    GM_ST(uint8_t, (uint8_t *)&t307 + 9, 0);
                                                                                                                    GM_ST(uint16_t, (uint8_t *)&t307 + 10, 0);
                                                                                                                    GM_ST(uint32_t, (uint8_t *)&t307 + 12, 0);
                                                                                                                    GM_ST(uint64_t, ((uint8_t *)&t307), t306);
                                                                                                                    ((uint8_t *)&t307)[8] = 1;
                                                                                                                    gm_l42 = t307;
                                                                                                                    goto gm_lb38;
                                                                                                                }
                                                                                                                goto gm_lb41;
                                                                                                            }
gm_lb42:;
                                                                                                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 289, 21);
                                                                                                        }
gm_lb41:;
                                                                                                    }
gm_lb40:;
                                                                                                    uint64_t t308 = gm_l44;
                                                                                                    uint64_t t309 = (uint64_t)((uint64_t)t308 + (uint64_t)((uint64_t)1ULL));
                                                                                                    gm_l44 = t309;
                                                                                                }
                                                                                            }
gm_lb38:;
                                                                                            uint8_t t310 = (uint8_t)((((uint8_t *)&gm_l42))[8] != 0);
                                                                                            if (t310) {
                                                                                                uint64_t t311 = GM_LD(uint64_t, ((uint8_t *)&gm_l42));
                                                                                                gm_l47 = t311;
                                                                                            } else {
                                                                                                void * t312 = gm_l0;
                                                                                                gm_tl874t2atnlh3 t313 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l29) + 80));
                                                                                                void * t314 = gm_l0;
                                                                                                gm_t88rcucg1b7uk t315 = gm_l1;
                                                                                                gm_b16_8 t316 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t314, t315);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_b16_8 t317 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                                                                                                gm_t6j6smj7qoctu t318;
                                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t318 + 0), t316);
                                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t318 + 16), t317);
                                                                                                gm_b16_8 t319 = gm_f_format_6fdilsr_sso7d0d((void *)NULL, cx, NULL, &t318);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_b16_8 t320 = GM_LD(gm_b16_8, ((uint8_t *)&t319));
                                                                                                gm_b0_1 t321 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t312, t313, t320);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                goto gm_lb35;
                                                                                            }
                                                                                            void * t322 = GM_LD(void *, ((uint8_t *)&F.l11));
                                                                                            uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)&F.l11) + 8));
                                                                                            uint64_t t324 = gm_l47;
                                                                                            if ((uintptr_t)t324 >= (uintptr_t)(t323)) gm_trap_index((uintptr_t)t324, t323, gm_src7nt72u848oha, 299, 24);
                                                                                            uint8_t t325 = GM_LD(uint8_t, (((uint8_t *)t322) + (uintptr_t)t324 * 1));
                                                                                            if (t325) {
                                                                                                void * t326 = gm_l0;
                                                                                                gm_tl874t2atnlh3 t327 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l29) + 80));
                                                                                                gm_b16_8 t328 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                                                                                                gm_tnpifv20irnph t329;
                                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t329 + 0), t328);
                                                                                                gm_b16_8 t330 = gm_f_format_adtncrl_sso7d0d((void *)NULL, cx, NULL, t329);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_b16_8 t331 = GM_LD(gm_b16_8, ((uint8_t *)&t330));
                                                                                                gm_b0_1 t332 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t326, t327, t331);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                goto gm_lb35;
                                                                                            }
                                                                                            void * t333 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                                            uint64_t t334 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                                            uint64_t t335 = gm_l47;
                                                                                            if ((uintptr_t)t335 >= (uintptr_t)(t334)) gm_trap_index((uintptr_t)t335, t334, gm_src7nt72u848oha, 305, 24);
                                                                                            {
                                                                                                {
                                                                                                    uint8_t t336 = (uint8_t)(GM_LD(void *, (((uint8_t *)t333) + (uintptr_t)t335 * 8)) != 0);
                                                                                                    if (t336) {
                                                                                                        goto gm_lb44;
                                                                                                    }
                                                                                                    gm_l74 = ((uint8_t)0);
                                                                                                    goto gm_lb43;
                                                                                                }
gm_lb44:;
                                                                                                {
                                                                                                    gm_l74 = ((uint8_t)1);
                                                                                                    goto gm_lb43;
                                                                                                }
gm_lb45:;
                                                                                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 305, 24);
                                                                                            }
gm_lb43:;
                                                                                            uint8_t t337 = gm_l74;
                                                                                            if (t337) {
                                                                                                void * t338 = gm_l0;
                                                                                                gm_tl874t2atnlh3 t339 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l29) + 80));
                                                                                                gm_b16_8 t340 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l41));
                                                                                                gm_tnpifv20irnph t341;
                                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t341 + 0), t340);
                                                                                                gm_b16_8 t342 = gm_f_format_9tg469g_sso7d0d((void *)NULL, cx, NULL, t341);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_b16_8 t343 = GM_LD(gm_b16_8, ((uint8_t *)&t342));
                                                                                                gm_b0_1 t344 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t338, t339, t343);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                            }
                                                                                            {
                                                                                                gm_t88rcucg1b7uk t345 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l41) + 16));
                                                                                                void * t346 = gm_l37;
                                                                                                uint64_t t347 = gm_l40;
                                                                                                if (!((uint64_t)(t347) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nt72u848oha, 306, 56);
                                                                                                uint32_t t348 = (uint32_t)t347;
                                                                                                gm_tbl8il92l97ut t349;
                                                                                                GM_ST(uint32_t, (uint8_t *)&t349 + 12, 0);
                                                                                                GM_ST(void *, ((uint8_t *)&t349 + 0), t346);
                                                                                                GM_ST(uint32_t, ((uint8_t *)&t349 + 8), t348);
                                                                                                gm_tl874t2atnlh3 t350 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l29) + 80));
                                                                                                gm_t2utdmquh0c0o t351;
                                                                                                memset(&t351, 0, sizeof t351);
                                                                                                GM_ST(uint8_t, ((uint8_t *)&t351 + 0), ((uint8_t)19ULL));
                                                                                                GM_ST(gm_tbl8il92l97ut, ((uint8_t *)&t351 + 8), t349);
                                                                                                void * t352 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t345, &t351, t350);
                                                                                                if (gm_unw.kind) {
                                                                                                    goto gm_lad;
                                                                                                }
                                                                                                gm_l48 = t352;
                                                                                            }
                                                                                            void * t353 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                                                            uint64_t t354 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                                                            uint64_t t355 = gm_l47;
                                                                                            if ((uintptr_t)t355 >= (uintptr_t)(t354)) gm_trap_index((uintptr_t)t355, t354, gm_src7nt72u848oha, 307, 21);
                                                                                            void * t356 = gm_l0;
                                                                                            void * t357 = gm_l48;
                                                                                            void * t358 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                                                            uint64_t t359 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                                                            uint64_t t360 = gm_l47;
                                                                                            if ((uintptr_t)t360 >= (uintptr_t)(t359)) gm_trap_index((uintptr_t)t360, t359, gm_src7nt72u848oha, 307, 48);
                                                                                            gm_t88rcucg1b7uk t361 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t358) + (uintptr_t)t360 * 40) + 16));
                                                                                            void * t362 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t356, t357, t361);
                                                                                            if (gm_unw.kind) {
                                                                                                goto gm_lad;
                                                                                            }
                                                                                            GM_ST(void *, (((uint8_t *)t353) + (uintptr_t)t355 * 8), t362);
                                                                                            goto gm_lb36;
                                                                                        }
gm_lb37:;
                                                                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 287, 17);
                                                                                    }
gm_lb36:;
                                                                                }
gm_lb35:;
                                                                                uint64_t t363 = gm_l39;
                                                                                uint64_t t364 = (uint64_t)((uint64_t)t363 + (uint64_t)((uint64_t)1ULL));
                                                                                gm_l39 = t364;
                                                                            }
                                                                        }
gm_lb33:;
                                                                        goto gm_lb17;
                                                                    }
gm_lb25:;
                                                                }
                                                                {
                                                                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 251, 9);
                                                                }
                                                            }
gm_lb17:;
                                                        }
                                                        {
                                                            goto gm_lb15;
                                                        }
                                                    }
gm_lb16:;
                                                }
                                                {
                                                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 250, 5);
                                                }
                                            }
gm_lb15:;
                                        }
                                    }
gm_lb14:;
                                }
                                {
                                    uint64_t t365 = gm_l17;
                                    uint64_t t366 = (uint64_t)((uint64_t)t365 + (uint64_t)((uint64_t)1ULL));
                                    gm_l17 = t366;
                                }
                            }
                        }
gm_lb12:;
                    }
                    {
                        gm_l49 = ((uint8_t)0);
                        gm_l51 = ((uint64_t)1ULL);
                        uint64_t t367 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                        uint64_t t368 = (t367 > ((uint64_t)1ULL) ? t367 : ((uint64_t)1ULL));
                        gm_l50 = t368;
                        {
                            for (;;) {
                                uint64_t t369 = gm_l51;
                                uint64_t t370 = gm_l50;
                                uint8_t t371 = (t369 < t370);
                                if (!t371) {
                                    goto gm_lb46;
                                }
                                {
                                    {
                                        {
                                            uint64_t t372 = gm_l51;
                                            gm_l52 = t372;
                                            void * t373 = GM_LD(void *, ((uint8_t *)&F.l14));
                                            uint64_t t374 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                            uint64_t t375 = gm_l52;
                                            uint64_t x378 = t375;
                                            uint64_t r376 = (uint64_t)(x378 - ((uint64_t)1ULL)); bool o377 = r376 > x378;
                                            if (o377) gm_trap("integer overflow in `-`", gm_src7nt72u848oha, 316, 20);
                                            uint64_t t379 = r376;
                                            if ((uintptr_t)t379 >= (uintptr_t)(t374)) gm_trap_index((uintptr_t)t379, t374, gm_src7nt72u848oha, 316, 12);
                                            uint64_t t380 = GM_LD(uint64_t, (((uint8_t *)t373) + (uintptr_t)t379 * 8));
                                            void * t381 = GM_LD(void *, ((uint8_t *)&F.l14));
                                            uint64_t t382 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
                                            uint64_t t383 = gm_l52;
                                            if ((uintptr_t)t383 >= (uintptr_t)(t382)) gm_trap_index((uintptr_t)t383, t382, gm_src7nt72u848oha, 316, 29);
                                            uint64_t t384 = GM_LD(uint64_t, (((uint8_t *)t381) + (uintptr_t)t383 * 8));
                                            uint8_t t385 = (t380 > t384);
                                            if (t385) {
                                                gm_l49 = ((uint8_t)1);
                                            }
                                            goto gm_lb49;
                                        }
gm_lb50:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 315, 5);
                                    }
gm_lb49:;
                                }
gm_lb48:;
                                uint64_t t386 = gm_l51;
                                uint64_t t387 = (uint64_t)((uint64_t)t386 + (uint64_t)((uint64_t)1ULL));
                                gm_l51 = t387;
                            }
                        }
gm_lb46:;
                        uint8_t t388 = gm_l49;
                        if (t388) {
                            gm_b16_8 t389 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
                            gm_l53 = t389;
                            gm_l54 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t390 = gm_l54;
                                    uint64_t t391 = GM_LD(uint64_t, (((uint8_t *)&gm_l53) + 8));
                                    uint8_t t392 = (t390 < t391);
                                    if (!t392) {
                                        goto gm_lb51;
                                    }
                                    {
                                        void * t393 = GM_LD(void *, ((uint8_t *)&gm_l53));
                                        uint64_t t394 = GM_LD(uint64_t, (((uint8_t *)&gm_l53) + 8));
                                        uint64_t t395 = gm_l54;
                                        {
                                            {
                                                uint64_t t396 = GM_LD(uint64_t, (((uint8_t *)t393) + (uintptr_t)t395 * 8));
                                                gm_l55 = t396;
                                                {
                                                    {
                                                        void * t397 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                        uint64_t t398 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                        uint64_t t399 = gm_l55;
                                                        if ((uintptr_t)t399 >= (uintptr_t)(t398)) gm_trap_index((uintptr_t)t399, t398, gm_src7nt72u848oha, 320, 21);
                                                        uint8_t t400 = (uint8_t)(GM_LD(void *, (((uint8_t *)t397) + (uintptr_t)t399 * 8)) != 0);
                                                        if (!t400) {
                                                            goto gm_lb57;
                                                        }
                                                        void * t401 = GM_LD(void *, (((uint8_t *)t397) + (uintptr_t)t399 * 8));
                                                        gm_l56 = t401;
                                                        void * t402 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                        uint64_t t403 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                        uint64_t t404 = gm_l55;
                                                        if ((uintptr_t)t404 >= (uintptr_t)(t403)) gm_trap_index((uintptr_t)t404, t403, gm_src7nt72u848oha, 320, 32);
                                                        void * t405 = gm_l0;
                                                        void * t406 = gm_l56;
                                                        void * t407 = (void *)((uint8_t *)&F.l9);
                                                        void * t408 = gm_f_bind_temp_sa5rcbr_sso7d0d((void *)NULL, cx, NULL, t405, t406, t407);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        GM_ST(void *, (((uint8_t *)t402) + (uintptr_t)t404 * 8), t408);
                                                        goto gm_lb56;
                                                    }
gm_lb57:;
                                                }
gm_lb56:;
                                                goto gm_lb54;
                                            }
gm_lb55:;
                                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 319, 9);
                                        }
gm_lb54:;
                                    }
gm_lb53:;
                                    uint64_t t409 = gm_l54;
                                    uint64_t t410 = (uint64_t)((uint64_t)t409 + (uint64_t)((uint64_t)1ULL));
                                    gm_l54 = t410;
                                }
                            }
gm_lb51:;
                        }
                    }
                    {
                        gm_trqfvmjtt4sij t411;
                        gm_f_list_vp1djv1_2_sso7d0d((void *)&t411, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l57 = t411;
                        gm_l59 = ((uint64_t)0ULL);
                        uint64_t t412 = gm_l8;
                        gm_l58 = t412;
                        {
                            for (;;) {
                                uint64_t t413 = gm_l59;
                                uint64_t t414 = gm_l58;
                                uint8_t t415 = (t413 < t414);
                                if (!t415) {
                                    goto gm_lb58;
                                }
                                {
                                    {
                                        {
                                            uint64_t t416 = gm_l59;
                                            gm_l60 = t416;
                                            {
                                                {
                                                    void * t417 = GM_LD(void *, ((uint8_t *)&F.l10));
                                                    uint64_t t418 = GM_LD(uint64_t, (((uint8_t *)&F.l10) + 8));
                                                    uint64_t t419 = gm_l60;
                                                    if ((uintptr_t)t419 >= (uintptr_t)(t418)) gm_trap_index((uintptr_t)t419, t418, gm_src7nt72u848oha, 325, 17);
                                                    uint8_t t420 = (uint8_t)(GM_LD(void *, (((uint8_t *)t417) + (uintptr_t)t419 * 8)) != 0);
                                                    if (!t420) {
                                                        goto gm_lb64;
                                                    }
                                                    void * t421 = GM_LD(void *, (((uint8_t *)t417) + (uintptr_t)t419 * 8));
                                                    gm_l61 = t421;
                                                    void * t422 = (void *)((uint8_t *)&F.l57);
                                                    void * t423 = gm_l61;
                                                    gm_b0_1 t424 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t422, &(*(gm_tu9od693vb52r *)((uint8_t *)t423)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb60;
                                                }
gm_lb64:;
                                            }
gm_lb63:;
                                            {
                                                {
                                                    void * t425 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t426 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t427 = gm_l60;
                                                    gm_b16_8 t428 = GM_LD(gm_b16_8, (((uint8_t *)t425) + (uintptr_t)t427 * 40));
                                                    gm_b16_8 t429;
                                                    GM_ST(void *, (uint8_t *)&t429, (void *)(gm_sfdbfrv46lihd));
                                                    GM_ST(uintptr_t, (uint8_t *)&t429 + 8, (uintptr_t)(1));
                                                    uint8_t t430 = (gm_eq0iqiubfm7e(((uint8_t *)&t428), ((uint8_t *)&t429)));
                                                    if (!t430) {
                                                        goto gm_lb66;
                                                    }
                                                    void * t431 = gm_l0;
                                                    void * t432 = GM_LD(void *, (((uint8_t *)t431) + 384));
                                                    gm_t88rcucg1b7uk t433 = gm_l1;
                                                    gm_tkn42u7na3t81 t434 = gm_f_bits_struct_ty_l1kjtap(t432, GM_CONV(gm_csguankko4lmhd, t433));
                                                    gm_l76 = t434;
                                                    {
                                                        {
                                                            uint8_t t435 = (uint8_t)((((uint8_t *)&gm_l76))[4] != 0);
                                                            if (t435) {
                                                                goto gm_lb68;
                                                            }
                                                            gm_l75 = ((uint8_t)0);
                                                            goto gm_lb67;
                                                        }
gm_lb68:;
                                                        {
                                                            gm_l75 = ((uint8_t)1);
                                                            goto gm_lb67;
                                                        }
gm_lb69:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 330, 38);
                                                    }
gm_lb67:;
                                                    uint8_t t436 = gm_l75;
                                                    if (!t436) {
                                                        goto gm_lb66;
                                                    }
                                                    void * t437 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t438 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t439 = gm_l60;
                                                    gm_t88rcucg1b7uk t440 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t437) + (uintptr_t)t439 * 40) + 16));
                                                    gm_l62 = t440;
                                                    {
                                                        void * t441 = (void *)((uint8_t *)&F.l57);
                                                        void * t442 = gm_l0;
                                                        void * t443 = GM_LD(void *, (((uint8_t *)t442) + 384));
                                                        void * t444 = (void *)(((uint8_t *)t443) + 8);
                                                        gm_t88rcucg1b7uk t445 = gm_l62;
                                                        gm_tlehlk3mrhb8h t446;
                                                        gm_f_kind_jcnt4hm((void *)&t446, t444, GM_CONV(gm_csguankko4lmhd, t445));
                                                        uint8_t t447 = GM_LD(uint8_t, (((uint8_t *)&t446) + 0));
                                                        uint8_t t448 = (uint8_t)((t447 == ((uint8_t)4ULL)));
                                                        gm_tlehlk3mrhb8h t449;
                                                        memset(&t449, 0, sizeof t449);
                                                        GM_ST(uint8_t, ((uint8_t *)&t449 + 0), ((uint8_t)4ULL));
                                                        if (t448) {
                                                            gm_t88rcucg1b7uk t450 = gm_l62;
                                                            gm_tl874t2atnlh3 t451 = gm_l3;
                                                            gm_t2utdmquh0c0o t452;
                                                            memset(&t452, 0, sizeof t452);
                                                            GM_ST(uint8_t, ((uint8_t *)&t452 + 0), ((uint8_t)3ULL));
                                                            GM_ST(uint8_t, ((uint8_t *)&t452 + 8), ((uint8_t)0));
                                                            void * t453 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t450, &t452, t451);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            memmove(((uint8_t *)&gm_l77), ((uint8_t *)t453), 88);
                                                        } else {
                                                            gm_t88rcucg1b7uk t454 = gm_l62;
                                                            gm_tbil905j7kv47 t455;
                                                            gm_f_zero_s25l990_sso7d0d((void *)&t455, (void *)NULL, cx, NULL);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_tl874t2atnlh3 t456 = gm_l3;
                                                            gm_t2utdmquh0c0o t457;
                                                            GM_ST(uint8_t, (uint8_t *)&t457 + 1, 0);
                                                            GM_ST(uint16_t, (uint8_t *)&t457 + 2, 0);
                                                            GM_ST(uint32_t, (uint8_t *)&t457 + 4, 0);
                                                            GM_ST(uint64_t, (uint8_t *)&t457 + 56, 0);
                                                            GM_ST(uint8_t, ((uint8_t *)&t457 + 0), ((uint8_t)0ULL));
                                                            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t457 + 8), t455);
                                                            void * t458 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t454, &t457, t456);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            memmove(((uint8_t *)&gm_l77), ((uint8_t *)t458), 88);
                                                        }
                                                        gm_b0_1 t459 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t441, &(*(gm_tu9od693vb52r *)((uint8_t *)&gm_l77)));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    goto gm_lb60;
                                                }
gm_lb66:;
                                            }
gm_lb65:;
                                            {
                                                {
                                                    void * t460 = gm_l0;
                                                    uint32_t t461 = gm_l4;
                                                    uint64_t t462 = gm_l60;
                                                    void * t463 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t464 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t465 = gm_l60;
                                                    gm_t88rcucg1b7uk t466 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t463) + (uintptr_t)t465 * 40) + 16));
                                                    void * t467 = gm_f_field_default_4ssmakm_sso7d0d((void *)NULL, cx, NULL, t460, t461, t462, t466);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l78 = t467;
                                                    uint8_t t468 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l78)) != 0);
                                                    if (!t468) {
                                                        goto gm_lb71;
                                                    }
                                                    void * t469 = GM_LD(void *, ((uint8_t *)&gm_l78));
                                                    gm_l63 = t469;
                                                    void * t470 = (void *)((uint8_t *)&F.l57);
                                                    void * t471 = gm_l63;
                                                    gm_b0_1 t472 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t470, &(*(gm_tu9od693vb52r *)((uint8_t *)t471)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb70;
                                                }
gm_lb71:;
                                                uint8_t t473 = gm_l15;
                                                uint8_t t474 = (uint8_t)!t473;
                                                if (t474) {
                                                    void * t475 = gm_l0;
                                                    gm_tl874t2atnlh3 t476 = gm_l3;
                                                    void * t477 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                                    uint64_t t478 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                                                    uint64_t t479 = gm_l60;
                                                    gm_b16_8 t480 = GM_LD(gm_b16_8, (((uint8_t *)t477) + (uintptr_t)t479 * 40));
                                                    gm_tnpifv20irnph t481;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t481 + 0), t480);
                                                    gm_b16_8 t482 = gm_f_format_843cvhd_sso7d0d((void *)NULL, cx, NULL, t481);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b16_8 t483 = GM_LD(gm_b16_8, ((uint8_t *)&t482));
                                                    gm_b0_1 t484 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t475, t476, t483);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                void * t485 = (void *)((uint8_t *)&F.l57);
                                                void * t486 = gm_l0;
                                                void * t487 = GM_LD(void *, (((uint8_t *)t486) + 384));
                                                gm_tl874t2atnlh3 t488 = gm_l3;
                                                void * t489 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t487, t488);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b0_1 t490 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t485, &(*(gm_tu9od693vb52r *)((uint8_t *)t489)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
gm_lb70:;
                                            goto gm_lb61;
                                        }
gm_lb62:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 324, 5);
                                    }
gm_lb61:;
                                }
gm_lb60:;
                                uint64_t t491 = gm_l59;
                                uint64_t t492 = (uint64_t)((uint64_t)t491 + (uint64_t)((uint64_t)1ULL));
                                gm_l59 = t492;
                            }
                        }
gm_lb58:;
                    }
                    {
                        gm_t88rcucg1b7uk t493 = gm_l1;
                        gm_b16_8 t494 = GM_LD(gm_b16_8, ((uint8_t *)&F.l57));
                        gm_tl874t2atnlh3 t495 = gm_l3;
                        gm_t2utdmquh0c0o t496;
                        memset(&t496, 0, sizeof t496);
                        GM_ST(uint8_t, ((uint8_t *)&t496 + 0), ((uint8_t)36ULL));
                        GM_ST(gm_b16_8, ((uint8_t *)&t496 + 8), t494);
                        void * t497 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t493, &t496, t495);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l64 = t497;
                        uint64_t t498 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                        uint8_t t499 = ((t498 == ((uint64_t)0ULL)));
                        if (t499) {
                            void * t500 = gm_l64;
                            F.ret = t500;
                            goto gm_fret;
                        }
                        gm_t88rcucg1b7uk t501 = gm_l1;
                        gm_b16_8 t502 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                        void * t503 = gm_l64;
                        gm_tl874t2atnlh3 t504 = gm_l3;
                        void * t505 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t501, t502, t503, t504);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l65 = t505;
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                void * t506 = gm_l0;
                void * t507 = GM_LD(void *, (((uint8_t *)t506) + 384));
                gm_tl874t2atnlh3 t508 = gm_l3;
                void * t509 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t507, t508);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t509;
                goto gm_fret;
                gm_l65 = ((void *)0);
            }
        }
gm_lb1:;
    }
    {
        void * t510 = gm_l65;
        F.ret = t510;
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
__attribute__((aligned(4))) void * gm_f_construct_tuple_6ee5ejf(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_construct_tuple_6ee5ejf F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* elems */
    gm_b16_8 gm_l3; /* names */
    gm_b16_8 gm_l4; /* args */
    gm_tl874t2atnlh3 gm_l5; /* span */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* next */
    uint8_t gm_l10; /* spreading */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint8_t gm_l15; /* spread_failed */
    void * gm_l17; /* v */
    gm_t88rcucg1b7uk gm_l18; /* vt */
    gm_tnnjeerolos0a gm_l19; /* kind */
    gm_th2lqbo77pvsc gm_l20; /* what */
    gm_b16_8 gm_l21; /* w */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    gm_t08olq97rscn3 gm_l27; /* n */
    uint64_t gm_l29; /* i */
    gm_b16_8 gm_l31; /* ps */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    gm_tpouv9r7lrri2 gm_l34; /* p */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l38; /* i */
    gm_b16_8 gm_l39; /* n */
    void * gm_l40; /* v */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint64_t gm_l44; /* i */
    void * gm_l45; /* v */
    void * gm_l46; /* agg */
    GM_STACK_CHECK(&F, 3500u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l47;
    gm_tlehlk3mrhb8h gm_l48;
    gm_th2lqbo77pvsc gm_l49;
    gm_tf5srh4mp4b3i gm_l50;
    gm_th2lqbo77pvsc gm_l51;
    uint64_t gm_l52;
    gm_tf5srh4mp4b3i gm_l53;
    uint8_t gm_l54;
    void * gm_l55;
    {
        gm_trqfvmjtt4sij t54;
        gm_f_list_pmp06kq((void *)&t54, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t54;
        gm_b16_8 t55 = gm_l2;
        gm_l7 = t55;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t56 = gm_l8;
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t58 = (t56 < t57);
                if (!t58) {
                    goto gm_lb1;
                }
                {
                    void * t59 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t61 = gm_l8;
                    {
                        {
                            void * t62 = (void *)((uint8_t *)&F.l6);
                            gm_b0_1 t63 = gm_f_push_r2k6rjf((void *)NULL, cx, NULL, t62, ((void *)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 84, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t64 = gm_l8;
                uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t65;
            }
        }
gm_lb1:;
        gm_l9 = ((uint64_t)0ULL);
        gm_l10 = ((uint8_t)0);
        gm_b16_8 t66 = gm_l4;
        gm_l11 = t66;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t67 = gm_l12;
                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t69 = (t67 < t68);
                if (!t69) {
                    goto gm_lb6;
                }
                {
                    void * t70 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t72 = gm_l12;
                    {
                        {
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)t70) + (uintptr_t)t72 * 152), 152);
                            {
                                {
                                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)2ULL));
                                    if (!t74) {
                                        goto gm_lb12;
                                    }
                                    gm_l47 = ((uint8_t)1);
                                    goto gm_lb11;
                                }
gm_lb12:;
                                {
                                    gm_l47 = ((uint8_t)0);
                                    goto gm_lb11;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 89, 12);
                            }
gm_lb11:;
                            uint8_t t75 = gm_l47;
                            if (t75) {
                                gm_l10 = ((uint8_t)1);
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 88, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t76 = gm_l12;
                uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t77;
            }
        }
gm_lb6:;
        gm_trqfvmjtt4sij t78;
        gm_f_list_ir0h3tc_2((void *)&t78, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t78;
        gm_l15 = ((uint8_t)0);
    }
    {
        {
            {
                uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t80 = ((t79 == ((uint64_t)1ULL)));
                if (!t80) {
                    goto gm_lb15;
                }
                uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t82 = (!(t81 == ((uint64_t)1ULL)));
                if (!t82) {
                    goto gm_lb15;
                }
                {
                    void * t83 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t84, gm_src7nt72u848oha, 96, 66);
                    uint8_t t85 = GM_LD(uint8_t, ((((uint8_t *)t83) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)0ULL));
                    if (!t86) {
                        goto gm_lb15;
                    }
                    memmove(((uint8_t *)&F.l16), ((((uint8_t *)t83) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                }
                void * t87 = gm_l0;
                void * t88 = (void *)((uint8_t *)&F.l16);
                gm_tkn42u7na3t81 t89;
                memset(&t89, 0, sizeof t89);
                void * t90 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t87, t88, t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l17 = t90;
                void * t91 = gm_l0;
                void * t92 = (void *)(((uint8_t *)t91) + 440);
                void * t93 = gm_l0;
                void * t94 = GM_LD(void *, (((uint8_t *)t93) + 384));
                void * t95 = gm_l17;
                gm_t88rcucg1b7uk t96 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t95));
                gm_t88rcucg1b7uk t97 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t92, t94, t96);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l18 = t97;
                {
                    void * t98 = gm_l0;
                    void * t99 = GM_LD(void *, (((uint8_t *)t98) + 384));
                    void * t100 = (void *)(((uint8_t *)t99) + 8);
                    gm_t88rcucg1b7uk t101 = gm_l18;
                    gm_f_kind_jcnt4hm((void *)&gm_l48, t100, GM_CONV(gm_csguankko4lmhd, t101));
                }
                {
                    {
                        uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l48) + 0));
                        uint8_t t103 = (uint8_t)(t102 == ((uint8_t)12ULL));
                        if (!t103) {
                            goto gm_lb17;
                        }
                        gm_b16_8 t104;
                        GM_ST(void *, (uint8_t *)&t104, (void *)(gm_sto8li44rv2ou));
                        GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(7));
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l20), t104);
                        ((uint8_t *)&gm_l20)[16] = 1;
                        goto gm_lb16;
                    }
gm_lb17:;
                    {
                        uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l48) + 0));
                        uint8_t t106 = (uint8_t)(t105 == ((uint8_t)11ULL));
                        if (!t106) {
                            goto gm_lb18;
                        }
                        gm_tnnjeerolos0a t107 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l48) + 8) + 12));
                        gm_l19 = t107;
                        gm_tnnjeerolos0a t108 = gm_l19;
                        gm_tnnjeerolos0a t109;
                        GM_ST(uint8_t, (uint8_t *)&t109 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t109 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t109 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)0ULL));
                        gm_tnnjeerolos0a t110;
                        GM_ST(uint8_t, (uint8_t *)&t110 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t110 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t110 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)2ULL));
                        gm_tcf2f71ra2nps t111;
                        GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t111 + 0), t109);
                        GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t111 + 8), t110);
                        uint8_t t112 = 0;
                        if (gm_eqb2ul45tidi(((uint8_t *)&t111) + 0, ((uint8_t *)&t108))) t112 = 1;
                        if (gm_eqb2ul45tidi(((uint8_t *)&t111) + 8, ((uint8_t *)&t108))) t112 = 1;
                        uint8_t t113 = (uint8_t)(t112);
                        if (t113) {
                            gm_b16_8 t114;
                            GM_ST(void *, (uint8_t *)&t114, (void *)(gm_srrqh3pev0igg));
                            GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(8));
                            GM_ST(uint8_t, (uint8_t *)&gm_l49 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l49 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l49 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l49), t114);
                            ((uint8_t *)&gm_l49)[16] = 1;
                        } else {
                            memset(&gm_l49, 0, sizeof gm_l49);
                        }
                        memmove(((uint8_t *)&gm_l20), ((uint8_t *)&gm_l49), 24);
                        goto gm_lb16;
                    }
gm_lb18:;
                    {
                        memset(&gm_l20, 0, sizeof gm_l20);
                        goto gm_lb16;
                    }
gm_lb19:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 99, 25);
                }
gm_lb16:;
                {
                    {
                        uint8_t t115 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                        if (!t115) {
                            goto gm_lb21;
                        }
                        gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                        gm_l21 = t116;
                        void * t117 = gm_l0;
                        gm_tl874t2atnlh3 t118 = gm_l5;
                        void * t119 = gm_l0;
                        gm_t88rcucg1b7uk t120 = gm_l1;
                        gm_b16_8 t121 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t119, t120);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t122 = gm_l21;
                        void * t123 = gm_l0;
                        gm_t88rcucg1b7uk t124 = gm_l1;
                        gm_b16_8 t125 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t123, t124);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t126;
                        GM_ST(gm_b16_8, ((uint8_t *)&t126 + 0), t121);
                        GM_ST(gm_b16_8, ((uint8_t *)&t126 + 16), t122);
                        GM_ST(gm_b16_8, ((uint8_t *)&t126 + 32), t125);
                        gm_b16_8 t127 = gm_f_format_6nmb3uf((void *)NULL, cx, NULL, &t126);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
                        gm_b0_1 t129 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t117, t118, t128);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t130 = gm_l0;
                        void * t131 = GM_LD(void *, (((uint8_t *)t130) + 384));
                        gm_tl874t2atnlh3 t132 = gm_l5;
                        void * t133 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t131, t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t133;
                        goto gm_fret;
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t135 = (t134 > ((uint64_t)0ULL));
                if (t135) {
                    void * t136 = GM_LD(void *, ((uint8_t *)&F.l6));
                    uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t137)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t137, gm_src7nt72u848oha, 109, 13);
                    void * t138 = gm_l0;
                    void * t139 = gm_l17;
                    void * t140 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    gm_t88rcucg1b7uk t142 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t140) + (uintptr_t)((uint64_t)0ULL) * 4));
                    void * t143 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t138, t139, t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(void *, (((uint8_t *)t136) + (uintptr_t)((uint64_t)0ULL) * 8), t143);
                    gm_l9 = ((uint64_t)1ULL);
                }
                goto gm_lb14;
            }
gm_lb15:;
        }
gm_lb14:;
    }
    {
        void * t144 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t146 = gm_l9;
        uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t148 = (t146 < t147 ? t146 : t147);
        uint64_t t149 = (uintptr_t)t148;
        uint64_t t150 = (uintptr_t)t145;
        if (t149 > t150 || t150 > (uintptr_t)t145) gm_trap_slice(t149, t150, t145, gm_src7nt72u848oha, 113, 16);
        uint64_t t151 = ((uintptr_t)t145) - (uintptr_t)t148;
        gm_b16_8 t152;
        GM_ST(void *, (uint8_t *)&t152, (void *)(((uint8_t *)t144 + (uintptr_t)t148 * 152)));
        GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(t151));
        gm_l22 = t152;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t153 = gm_l23;
                    uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint8_t t155 = (t153 < t154);
                    if (!t155) {
                        goto gm_lb22;
                    }
                    {
                        {
                            void * t156 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t158 = gm_l23;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l24), (((uint8_t *)t156) + (uintptr_t)t158 * 152), 152);
                                    }
                                    {
                                        gm_trqfvmjtt4sij t159;
                                        gm_f_list_5kthfl8((void *)&t159, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l25 = t159;
                                    }
                                    {
                                        {
                                            uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                                            uint8_t t161 = (uint8_t)(t160 == ((uint8_t)0ULL));
                                            if (!t161) {
                                                goto gm_lb28;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l26), (((uint8_t *)&F.l24) + 8), 96);
                                            }
                                            uint64_t t162 = gm_l9;
                                            uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                            uint8_t t164 = (t162 >= t163);
                                            if (t164) {
                                                void * t165 = gm_l0;
                                                gm_tl874t2atnlh3 t166 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l26) + 80));
                                                void * t167 = gm_l0;
                                                gm_t88rcucg1b7uk t168 = gm_l1;
                                                gm_b16_8 t169 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t167, t168);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tnpifv20irnph t170;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t170 + 0), t169);
                                                gm_b16_8 t171 = gm_f_format_bm4rhr0((void *)NULL, cx, NULL, t170);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t172 = GM_LD(gm_b16_8, ((uint8_t *)&t171));
                                                gm_b0_1 t173 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t165, t166, t172);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb24;
                                            }
                                            {
                                                void * t174 = (void *)((uint8_t *)&F.l25);
                                                gm_th2lqbo77pvsc t175;
                                                memset(&t175, 0, sizeof t175);
                                                void * t176 = gm_l0;
                                                void * t177 = (void *)((uint8_t *)&F.l26);
                                                void * t178 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                uint64_t t180 = gm_l9;
                                                gm_t88rcucg1b7uk t181 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t178) + (uintptr_t)t180 * 4));
                                                void * t182 = gm_f_field_value_19vleud((void *)NULL, cx, NULL, t176, t177, t181);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tl874t2atnlh3 t183 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l26) + 80));
                                                gm_tm7a6rksvs6n5 t184;
                                                GM_ST(uint32_t, (uint8_t *)&t184 + 44, 0);
                                                GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t184 + 0), t175);
                                                GM_ST(void *, ((uint8_t *)&t184 + 24), t182);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t184 + 32), t183);
                                                gm_b0_1 t185 = gm_f_push_9a0n4ld((void *)NULL, cx, NULL, t174, &t184);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb27;
                                        }
gm_lb28:;
                                        {
                                            uint8_t t186 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                                            uint8_t t187 = (uint8_t)(t186 == ((uint8_t)1ULL));
                                            if (!t187) {
                                                goto gm_lb29;
                                            }
                                            {
                                                memmove(((uint8_t *)&gm_l27), (((uint8_t *)&F.l24) + 8), 32);
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l28), ((((uint8_t *)&F.l24) + 8) + 32), 96);
                                            }
                                            gm_b16_8 t188 = gm_l3;
                                            gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                            gm_tf5srh4mp4b3i t190 = gm_f_index_of_o9r57ha(t188, t189);
                                            gm_l50 = t190;
                                            uint8_t t191 = (uint8_t)((((uint8_t *)&gm_l50))[8] != 0);
                                            if (t191) {
                                                uint64_t t192 = GM_LD(uint64_t, ((uint8_t *)&gm_l50));
                                                gm_l29 = t192;
                                            } else {
                                                void * t193 = gm_l0;
                                                gm_tl874t2atnlh3 t194 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l27) + 16));
                                                void * t195 = gm_l0;
                                                gm_t88rcucg1b7uk t196 = gm_l1;
                                                gm_b16_8 t197 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t195, t196);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t198 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                gm_t6j6smj7qoctu t199;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t199 + 0), t197);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t199 + 16), t198);
                                                gm_b16_8 t200 = gm_f_format_3tnlp8q((void *)NULL, cx, NULL, &t199);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t201 = GM_LD(gm_b16_8, ((uint8_t *)&t200));
                                                gm_b0_1 t202 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t193, t194, t201);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb24;
                                            }
                                            {
                                                void * t203 = (void *)((uint8_t *)&F.l25);
                                                gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                gm_th2lqbo77pvsc t205;
                                                GM_ST(uint8_t, (uint8_t *)&t205 + 17, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t205 + 18, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t205 + 20, 0);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t205), t204);
                                                ((uint8_t *)&t205)[16] = 1;
                                                void * t206 = gm_l0;
                                                void * t207 = (void *)((uint8_t *)&F.l28);
                                                void * t208 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                uint64_t t209 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                uint64_t t210 = gm_l29;
                                                if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_src7nt72u848oha, 128, 78);
                                                gm_t88rcucg1b7uk t211 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t208) + (uintptr_t)t210 * 4));
                                                void * t212 = gm_f_field_value_19vleud((void *)NULL, cx, NULL, t206, t207, t211);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tl874t2atnlh3 t213 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l27) + 16));
                                                gm_tm7a6rksvs6n5 t214;
                                                GM_ST(uint32_t, (uint8_t *)&t214 + 44, 0);
                                                GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t214 + 0), t205);
                                                GM_ST(void *, ((uint8_t *)&t214 + 24), t212);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t214 + 32), t213);
                                                gm_b0_1 t215 = gm_f_push_9a0n4ld((void *)NULL, cx, NULL, t203, &t214);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb27;
                                        }
gm_lb29:;
                                        {
                                            uint8_t t216 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                                            uint8_t t217 = (uint8_t)(t216 == ((uint8_t)2ULL));
                                            if (!t217) {
                                                goto gm_lb30;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l30), (((uint8_t *)&F.l24) + 8), 96);
                                            }
                                            {
                                                void * t218 = gm_l0;
                                                void * t219 = (void *)((uint8_t *)&F.l30);
                                                void * t220 = (void *)((uint8_t *)&F.l14);
                                                gm_f_spread_parts_e62q2l2((void *)&gm_l51, (void *)NULL, cx, NULL, t218, t219, t220);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint8_t t221 = (uint8_t)((((uint8_t *)&gm_l51))[16] != 0);
                                            if (t221) {
                                                gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l51));
                                                gm_l31 = t222;
                                            } else {
                                                gm_l15 = ((uint8_t)1);
                                                goto gm_lb24;
                                            }
                                            gm_b16_8 t223 = gm_l31;
                                            gm_l32 = t223;
                                            gm_l33 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t224 = gm_l33;
                                                    uint64_t t225 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                                    uint8_t t226 = (t224 < t225);
                                                    if (!t226) {
                                                        goto gm_lb31;
                                                    }
                                                    {
                                                        void * t227 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                                        uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                                        uint64_t t229 = gm_l33;
                                                        {
                                                            {
                                                                {
                                                                    memmove(((uint8_t *)&gm_l34), (((uint8_t *)t227) + (uintptr_t)t229 * 32), 32);
                                                                }
                                                                {
                                                                    void * t230 = (void *)((uint8_t *)&F.l25);
                                                                    void * t231 = GM_LD(void *, (((uint8_t *)&gm_l34) + 24));
                                                                    gm_tl874t2atnlh3 t232 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l30) + 80));
                                                                    gm_th2lqbo77pvsc t233 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l34));
                                                                    gm_tm7a6rksvs6n5 t234;
                                                                    GM_ST(uint32_t, (uint8_t *)&t234 + 44, 0);
                                                                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t234 + 0), t233);
                                                                    GM_ST(void *, ((uint8_t *)&t234 + 24), t231);
                                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t234 + 32), t232);
                                                                    gm_b0_1 t235 = gm_f_push_9a0n4ld((void *)NULL, cx, NULL, t230, &t234);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                goto gm_lb34;
                                                            }
gm_lb35:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 135, 17);
                                                        }
gm_lb34:;
                                                    }
gm_lb33:;
                                                    uint64_t t236 = gm_l33;
                                                    uint64_t t237 = (uint64_t)((uint64_t)t236 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l33 = t237;
                                                }
                                            }
gm_lb31:;
                                            goto gm_lb27;
                                        }
gm_lb30:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 115, 9);
                                    }
gm_lb27:;
                                    gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                    gm_l35 = t238;
                                    gm_l36 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t239 = gm_l36;
                                            uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                            uint8_t t241 = (t239 < t240);
                                            if (!t241) {
                                                goto gm_lb36;
                                            }
                                            {
                                                void * t242 = GM_LD(void *, ((uint8_t *)&gm_l35));
                                                uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                uint64_t t244 = gm_l36;
                                                {
                                                    {
                                                        memmove(((uint8_t *)&F.l37), (((uint8_t *)t242) + (uintptr_t)t244 * 48), 48);
                                                        gm_l38 = ((uint64_t)0ULL);
                                                        {
                                                            {
                                                                uint8_t t245 = (uint8_t)((((uint8_t *)&F.l37))[16] != 0);
                                                                if (!t245) {
                                                                    goto gm_lb42;
                                                                }
                                                                gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&F.l37));
                                                                gm_l39 = t246;
                                                                gm_b16_8 t247 = gm_l3;
                                                                gm_b16_8 t248 = gm_l39;
                                                                gm_tf5srh4mp4b3i t249 = gm_f_index_of_o9r57ha(t247, t248);
                                                                gm_l53 = t249;
                                                                uint8_t t250 = (uint8_t)((((uint8_t *)&gm_l53))[8] != 0);
                                                                if (t250) {
                                                                    uint64_t t251 = GM_LD(uint64_t, ((uint8_t *)&gm_l53));
                                                                    gm_l52 = t251;
                                                                } else {
                                                                    void * t252 = gm_l0;
                                                                    gm_tl874t2atnlh3 t253 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l37) + 32));
                                                                    void * t254 = gm_l0;
                                                                    gm_t88rcucg1b7uk t255 = gm_l1;
                                                                    gm_b16_8 t256 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t254, t255);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_b16_8 t257 = gm_l39;
                                                                    gm_t6j6smj7qoctu t258;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t258 + 0), t256);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t258 + 16), t257);
                                                                    gm_b16_8 t259 = gm_f_format_3tnlp8q((void *)NULL, cx, NULL, &t258);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&t259));
                                                                    gm_b0_1 t261 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t252, t253, t260);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    goto gm_lb38;
                                                                }
                                                                uint64_t t262 = gm_l52;
                                                                gm_l38 = t262;
                                                                goto gm_lb41;
                                                            }
gm_lb42:;
                                                            uint64_t t263 = gm_l9;
                                                            uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                            uint8_t t265 = (t263 >= t264);
                                                            if (t265) {
                                                                void * t266 = gm_l0;
                                                                gm_tl874t2atnlh3 t267 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l37) + 32));
                                                                void * t268 = gm_l0;
                                                                gm_t88rcucg1b7uk t269 = gm_l1;
                                                                gm_b16_8 t270 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t268, t269);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_tnpifv20irnph t271;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t271 + 0), t270);
                                                                gm_b16_8 t272 = gm_f_format_bm4rhr0((void *)NULL, cx, NULL, t271);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t273 = GM_LD(gm_b16_8, ((uint8_t *)&t272));
                                                                gm_b0_1 t274 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t266, t267, t273);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                goto gm_lb36;
                                                            }
                                                            uint64_t t275 = gm_l9;
                                                            gm_l38 = t275;
                                                            uint64_t t276 = gm_l9;
                                                            uint64_t r277; bool o278 = __builtin_add_overflow(t276, ((uint64_t)1ULL), &r277);
                                                            if (o278) gm_trap("integer overflow in `+`", gm_src7nt72u848oha, 151, 17);
                                                            uint64_t t279 = r277;
                                                            gm_l9 = t279;
                                                        }
gm_lb41:;
                                                        void * t280 = GM_LD(void *, ((uint8_t *)&F.l6));
                                                        uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                        uint64_t t282 = gm_l38;
                                                        if ((uintptr_t)t282 >= (uintptr_t)(t281)) gm_trap_index((uintptr_t)t282, t281, gm_src7nt72u848oha, 153, 16);
                                                        {
                                                            {
                                                                uint8_t t283 = (uint8_t)(GM_LD(void *, (((uint8_t *)t280) + (uintptr_t)t282 * 8)) != 0);
                                                                if (t283) {
                                                                    goto gm_lb44;
                                                                }
                                                                gm_l54 = ((uint8_t)0);
                                                                goto gm_lb43;
                                                            }
gm_lb44:;
                                                            {
                                                                gm_l54 = ((uint8_t)1);
                                                                goto gm_lb43;
                                                            }
gm_lb45:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 153, 16);
                                                        }
gm_lb43:;
                                                        uint8_t t284 = gm_l54;
                                                        if (t284) {
                                                            void * t285 = gm_l0;
                                                            gm_tl874t2atnlh3 t286 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l37) + 32));
                                                            uint64_t t287 = gm_l38;
                                                            void * t288 = gm_l0;
                                                            gm_t88rcucg1b7uk t289 = gm_l1;
                                                            gm_b16_8 t290 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t288, t289);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_tf1bjg81u0glv t291;
                                                            GM_ST(uint64_t, ((uint8_t *)&t291 + 0), t287);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t291 + 8), t290);
                                                            gm_b16_8 t292 = gm_f_format_t8pf89n((void *)NULL, cx, NULL, &t291);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t293 = GM_LD(gm_b16_8, ((uint8_t *)&t292));
                                                            gm_b0_1 t294 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t285, t286, t293);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        void * t295 = gm_l0;
                                                        void * t296 = GM_LD(void *, (((uint8_t *)&F.l37) + 24));
                                                        void * t297 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                        uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                        uint64_t t299 = gm_l38;
                                                        if ((uintptr_t)t299 >= (uintptr_t)(t298)) gm_trap_index((uintptr_t)t299, t298, gm_src7nt72u848oha, 154, 40);
                                                        gm_t88rcucg1b7uk t300 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t297) + (uintptr_t)t299 * 4));
                                                        void * t301 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t295, t296, t300);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l40 = t301;
                                                        void * t302 = GM_LD(void *, ((uint8_t *)&F.l6));
                                                        uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                        uint64_t t304 = gm_l38;
                                                        if ((uintptr_t)t304 >= (uintptr_t)(t303)) gm_trap_index((uintptr_t)t304, t303, gm_src7nt72u848oha, 155, 13);
                                                        uint8_t t305 = gm_l10;
                                                        if (t305) {
                                                            void * t306 = gm_l0;
                                                            void * t307 = gm_l40;
                                                            void * t308 = (void *)((uint8_t *)&F.l14);
                                                            void * t309 = gm_f_bind_temp_sa5rcbr((void *)NULL, cx, NULL, t306, t307, t308);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l55 = t309;
                                                        } else {
                                                            void * t310 = gm_l40;
                                                            gm_l55 = t310;
                                                        }
                                                        void * t311 = gm_l55;
                                                        GM_ST(void *, (((uint8_t *)t302) + (uintptr_t)t304 * 8), t311);
                                                        goto gm_lb39;
                                                    }
gm_lb40:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 138, 9);
                                                }
gm_lb39:;
                                            }
gm_lb38:;
                                            uint64_t t312 = gm_l36;
                                            uint64_t t313 = (uint64_t)((uint64_t)t312 + (uint64_t)((uint64_t)1ULL));
                                            gm_l36 = t313;
                                        }
                                    }
gm_lb36:;
                                    goto gm_lb25;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 113, 5);
                            }
gm_lb25:;
                        }
                    }
gm_lb24:;
                }
                {
                    uint64_t t314 = gm_l23;
                    uint64_t t315 = (uint64_t)((uint64_t)t314 + (uint64_t)((uint64_t)1ULL));
                    gm_l23 = t315;
                }
            }
        }
gm_lb22:;
    }
    {
        gm_trqfvmjtt4sij t316;
        gm_f_list_vp1djv1_2((void *)&t316, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l41 = t316;
        gm_l43 = ((uint64_t)0ULL);
        uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_l42 = t317;
        {
            for (;;) {
                uint64_t t318 = gm_l43;
                uint64_t t319 = gm_l42;
                uint8_t t320 = (t318 < t319);
                if (!t320) {
                    goto gm_lb46;
                }
                {
                    {
                        {
                            uint64_t t321 = gm_l43;
                            gm_l44 = t321;
                            {
                                {
                                    void * t322 = GM_LD(void *, ((uint8_t *)&F.l6));
                                    uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                    uint64_t t324 = gm_l44;
                                    if ((uintptr_t)t324 >= (uintptr_t)(t323)) gm_trap_index((uintptr_t)t324, t323, gm_src7nt72u848oha, 160, 17);
                                    uint8_t t325 = (uint8_t)(GM_LD(void *, (((uint8_t *)t322) + (uintptr_t)t324 * 8)) != 0);
                                    if (!t325) {
                                        goto gm_lb52;
                                    }
                                    void * t326 = GM_LD(void *, (((uint8_t *)t322) + (uintptr_t)t324 * 8));
                                    gm_l45 = t326;
                                    void * t327 = (void *)((uint8_t *)&F.l41);
                                    void * t328 = gm_l45;
                                    gm_b0_1 t329 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t327, &(*(gm_tu9od693vb52r *)((uint8_t *)t328)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb51;
                                }
gm_lb52:;
                                uint8_t t330 = gm_l15;
                                uint8_t t331 = (uint8_t)!t330;
                                if (t331) {
                                    void * t332 = gm_l0;
                                    gm_tl874t2atnlh3 t333 = gm_l5;
                                    uint64_t t334 = gm_l44;
                                    void * t335 = gm_l0;
                                    gm_t88rcucg1b7uk t336 = gm_l1;
                                    gm_b16_8 t337 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t335, t336);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tf1bjg81u0glv t338;
                                    GM_ST(uint64_t, ((uint8_t *)&t338 + 0), t334);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t338 + 8), t337);
                                    gm_b16_8 t339 = gm_f_format_j4le8o0((void *)NULL, cx, NULL, &t338);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t340 = GM_LD(gm_b16_8, ((uint8_t *)&t339));
                                    gm_b0_1 t341 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t332, t333, t340);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t342 = (void *)((uint8_t *)&F.l41);
                                void * t343 = gm_l0;
                                void * t344 = GM_LD(void *, (((uint8_t *)t343) + 384));
                                gm_tl874t2atnlh3 t345 = gm_l5;
                                void * t346 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t344, t345);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t347 = gm_f_push_d943vgp_2((void *)NULL, cx, NULL, t342, &(*(gm_tu9od693vb52r *)((uint8_t *)t346)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
gm_lb51:;
                            goto gm_lb49;
                        }
gm_lb50:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 159, 5);
                    }
gm_lb49:;
                }
gm_lb48:;
                uint64_t t348 = gm_l43;
                uint64_t t349 = (uint64_t)((uint64_t)t348 + (uint64_t)((uint64_t)1ULL));
                gm_l43 = t349;
            }
        }
gm_lb46:;
        gm_t88rcucg1b7uk t350 = gm_l1;
        gm_b16_8 t351 = GM_LD(gm_b16_8, ((uint8_t *)&F.l41));
        gm_tl874t2atnlh3 t352 = gm_l5;
        gm_t2utdmquh0c0o t353;
        memset(&t353, 0, sizeof t353);
        GM_ST(uint8_t, ((uint8_t *)&t353 + 0), ((uint8_t)36ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t353 + 8), t351);
        void * t354 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t350, &t353, t352);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l46 = t354;
        uint64_t t355 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
        uint8_t t356 = ((t355 == ((uint64_t)0ULL)));
        if (t356) {
            void * t357 = gm_l46;
            F.ret = t357;
            goto gm_fret;
        }
    }
    {
        gm_t88rcucg1b7uk t358 = gm_l1;
        gm_b16_8 t359 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
        void * t360 = gm_l46;
        gm_tl874t2atnlh3 t361 = gm_l5;
        void * t362 = gm_f_block_typed_e7svg7n((void *)NULL, cx, NULL, t358, t359, t360, t361);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t362;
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
__attribute__((aligned(4))) void * gm_f_construct_tuple_6ee5ejf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_construct_tuple_6ee5ejf F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* elems */
    gm_b16_8 gm_l3; /* names */
    gm_b16_8 gm_l4; /* args */
    gm_tl874t2atnlh3 gm_l5; /* span */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* next */
    uint8_t gm_l10; /* spreading */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    uint8_t gm_l15; /* spread_failed */
    void * gm_l17; /* v */
    gm_t88rcucg1b7uk gm_l18; /* vt */
    gm_tnnjeerolos0a gm_l19; /* kind */
    gm_th2lqbo77pvsc gm_l20; /* what */
    gm_b16_8 gm_l21; /* w */
    gm_b16_8 gm_l22; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    gm_t08olq97rscn3 gm_l27; /* n */
    uint64_t gm_l29; /* i */
    gm_b16_8 gm_l31; /* ps */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    gm_tpouv9r7lrri2 gm_l34; /* p */
    gm_b16_8 gm_l35; /* <tmp> */
    uint64_t gm_l36; /* <tmp> */
    uint64_t gm_l38; /* i */
    gm_b16_8 gm_l39; /* n */
    void * gm_l40; /* v */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* <tmp> */
    uint64_t gm_l44; /* i */
    void * gm_l45; /* v */
    void * gm_l46; /* agg */
    GM_STACK_CHECK(&F, 3500u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    uint8_t gm_l47;
    gm_tlehlk3mrhb8h gm_l48;
    gm_th2lqbo77pvsc gm_l49;
    gm_tf5srh4mp4b3i gm_l50;
    gm_th2lqbo77pvsc gm_l51;
    uint64_t gm_l52;
    gm_tf5srh4mp4b3i gm_l53;
    uint8_t gm_l54;
    void * gm_l55;
    {
        gm_trqfvmjtt4sij t54;
        gm_f_list_pmp06kq_sso7d0d((void *)&t54, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l6 = t54;
        gm_b16_8 t55 = gm_l2;
        gm_l7 = t55;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t56 = gm_l8;
                uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t58 = (t56 < t57);
                if (!t58) {
                    goto gm_lb1;
                }
                {
                    void * t59 = GM_LD(void *, ((uint8_t *)&gm_l7));
                    uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                    uint64_t t61 = gm_l8;
                    {
                        {
                            void * t62 = (void *)((uint8_t *)&F.l6);
                            gm_b0_1 t63 = gm_f_push_r2k6rjf_sso7d0d((void *)NULL, cx, NULL, t62, ((void *)0));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 84, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t64 = gm_l8;
                uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t65;
            }
        }
gm_lb1:;
        gm_l9 = ((uint64_t)0ULL);
        gm_l10 = ((uint8_t)0);
        gm_b16_8 t66 = gm_l4;
        gm_l11 = t66;
        gm_l12 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t67 = gm_l12;
                uint64_t t68 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint8_t t69 = (t67 < t68);
                if (!t69) {
                    goto gm_lb6;
                }
                {
                    void * t70 = GM_LD(void *, ((uint8_t *)&gm_l11));
                    uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                    uint64_t t72 = gm_l12;
                    {
                        {
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)t70) + (uintptr_t)t72 * 152), 152);
                            {
                                {
                                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)2ULL));
                                    if (!t74) {
                                        goto gm_lb12;
                                    }
                                    gm_l47 = ((uint8_t)1);
                                    goto gm_lb11;
                                }
gm_lb12:;
                                {
                                    gm_l47 = ((uint8_t)0);
                                    goto gm_lb11;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 89, 12);
                            }
gm_lb11:;
                            uint8_t t75 = gm_l47;
                            if (t75) {
                                gm_l10 = ((uint8_t)1);
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 88, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t76 = gm_l12;
                uint64_t t77 = (uint64_t)((uint64_t)t76 + (uint64_t)((uint64_t)1ULL));
                gm_l12 = t77;
            }
        }
gm_lb6:;
        gm_trqfvmjtt4sij t78;
        gm_f_list_ir0h3tc_2_sso7d0d((void *)&t78, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t78;
        gm_l15 = ((uint8_t)0);
    }
    {
        {
            {
                uint64_t t79 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint8_t t80 = ((t79 == ((uint64_t)1ULL)));
                if (!t80) {
                    goto gm_lb15;
                }
                uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t82 = (!(t81 == ((uint64_t)1ULL)));
                if (!t82) {
                    goto gm_lb15;
                }
                {
                    void * t83 = GM_LD(void *, ((uint8_t *)&gm_l4));
                    uint64_t t84 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t84)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t84, gm_src7nt72u848oha, 96, 66);
                    uint8_t t85 = GM_LD(uint8_t, ((((uint8_t *)t83) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                    uint8_t t86 = (uint8_t)(t85 == ((uint8_t)0ULL));
                    if (!t86) {
                        goto gm_lb15;
                    }
                    memmove(((uint8_t *)&F.l16), ((((uint8_t *)t83) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                }
                void * t87 = gm_l0;
                void * t88 = (void *)((uint8_t *)&F.l16);
                gm_tkn42u7na3t81 t89;
                memset(&t89, 0, sizeof t89);
                void * t90 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t87, t88, t89);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l17 = t90;
                void * t91 = gm_l0;
                void * t92 = (void *)(((uint8_t *)t91) + 440);
                void * t93 = gm_l0;
                void * t94 = GM_LD(void *, (((uint8_t *)t93) + 384));
                void * t95 = gm_l17;
                gm_t88rcucg1b7uk t96 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t95));
                gm_t88rcucg1b7uk t97 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t92, t94, t96);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l18 = t97;
                {
                    void * t98 = gm_l0;
                    void * t99 = GM_LD(void *, (((uint8_t *)t98) + 384));
                    void * t100 = (void *)(((uint8_t *)t99) + 8);
                    gm_t88rcucg1b7uk t101 = gm_l18;
                    gm_f_kind_jcnt4hm((void *)&gm_l48, t100, GM_CONV(gm_csguankko4lmhd, t101));
                }
                {
                    {
                        uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)&gm_l48) + 0));
                        uint8_t t103 = (uint8_t)(t102 == ((uint8_t)12ULL));
                        if (!t103) {
                            goto gm_lb17;
                        }
                        gm_b16_8 t104;
                        GM_ST(void *, (uint8_t *)&t104, (void *)(gm_sto8li44rv2ou));
                        GM_ST(uintptr_t, (uint8_t *)&t104 + 8, (uintptr_t)(7));
                        GM_ST(uint8_t, (uint8_t *)&gm_l20 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l20 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l20 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l20), t104);
                        ((uint8_t *)&gm_l20)[16] = 1;
                        goto gm_lb16;
                    }
gm_lb17:;
                    {
                        uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&gm_l48) + 0));
                        uint8_t t106 = (uint8_t)(t105 == ((uint8_t)11ULL));
                        if (!t106) {
                            goto gm_lb18;
                        }
                        gm_tnnjeerolos0a t107 = GM_LD(gm_tnnjeerolos0a, ((((uint8_t *)&gm_l48) + 8) + 12));
                        gm_l19 = t107;
                        gm_tnnjeerolos0a t108 = gm_l19;
                        gm_tnnjeerolos0a t109;
                        GM_ST(uint8_t, (uint8_t *)&t109 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t109 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t109 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)0ULL));
                        gm_tnnjeerolos0a t110;
                        GM_ST(uint8_t, (uint8_t *)&t110 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t110 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t110 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t110 + 0), ((uint8_t)2ULL));
                        gm_tcf2f71ra2nps t111;
                        GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t111 + 0), t109);
                        GM_ST(gm_tnnjeerolos0a, ((uint8_t *)&t111 + 8), t110);
                        uint8_t t112 = 0;
                        if (gm_eqb2ul45tidi(((uint8_t *)&t111) + 0, ((uint8_t *)&t108))) t112 = 1;
                        if (gm_eqb2ul45tidi(((uint8_t *)&t111) + 8, ((uint8_t *)&t108))) t112 = 1;
                        uint8_t t113 = (uint8_t)(t112);
                        if (t113) {
                            gm_b16_8 t114;
                            GM_ST(void *, (uint8_t *)&t114, (void *)(gm_srrqh3pev0igg));
                            GM_ST(uintptr_t, (uint8_t *)&t114 + 8, (uintptr_t)(8));
                            GM_ST(uint8_t, (uint8_t *)&gm_l49 + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&gm_l49 + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&gm_l49 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&gm_l49), t114);
                            ((uint8_t *)&gm_l49)[16] = 1;
                        } else {
                            memset(&gm_l49, 0, sizeof gm_l49);
                        }
                        memmove(((uint8_t *)&gm_l20), ((uint8_t *)&gm_l49), 24);
                        goto gm_lb16;
                    }
gm_lb18:;
                    {
                        memset(&gm_l20, 0, sizeof gm_l20);
                        goto gm_lb16;
                    }
gm_lb19:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 99, 25);
                }
gm_lb16:;
                {
                    {
                        uint8_t t115 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                        if (!t115) {
                            goto gm_lb21;
                        }
                        gm_b16_8 t116 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l20));
                        gm_l21 = t116;
                        void * t117 = gm_l0;
                        gm_tl874t2atnlh3 t118 = gm_l5;
                        void * t119 = gm_l0;
                        gm_t88rcucg1b7uk t120 = gm_l1;
                        gm_b16_8 t121 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t119, t120);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t122 = gm_l21;
                        void * t123 = gm_l0;
                        gm_t88rcucg1b7uk t124 = gm_l1;
                        gm_b16_8 t125 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t123, t124);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tfeab279c16rr t126;
                        GM_ST(gm_b16_8, ((uint8_t *)&t126 + 0), t121);
                        GM_ST(gm_b16_8, ((uint8_t *)&t126 + 16), t122);
                        GM_ST(gm_b16_8, ((uint8_t *)&t126 + 32), t125);
                        gm_b16_8 t127 = gm_f_format_6nmb3uf_sso7d0d((void *)NULL, cx, NULL, &t126);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t128 = GM_LD(gm_b16_8, ((uint8_t *)&t127));
                        gm_b0_1 t129 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t117, t118, t128);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t130 = gm_l0;
                        void * t131 = GM_LD(void *, (((uint8_t *)t130) + 384));
                        gm_tl874t2atnlh3 t132 = gm_l5;
                        void * t133 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t131, t132);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t133;
                        goto gm_fret;
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t134 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint8_t t135 = (t134 > ((uint64_t)0ULL));
                if (t135) {
                    void * t136 = GM_LD(void *, ((uint8_t *)&F.l6));
                    uint64_t t137 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t137)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t137, gm_src7nt72u848oha, 109, 13);
                    void * t138 = gm_l0;
                    void * t139 = gm_l17;
                    void * t140 = GM_LD(void *, ((uint8_t *)&gm_l2));
                    uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                    gm_t88rcucg1b7uk t142 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t140) + (uintptr_t)((uint64_t)0ULL) * 4));
                    void * t143 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t138, t139, t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    GM_ST(void *, (((uint8_t *)t136) + (uintptr_t)((uint64_t)0ULL) * 8), t143);
                    gm_l9 = ((uint64_t)1ULL);
                }
                goto gm_lb14;
            }
gm_lb15:;
        }
gm_lb14:;
    }
    {
        void * t144 = GM_LD(void *, ((uint8_t *)&gm_l4));
        uint64_t t145 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t146 = gm_l9;
        uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
        uint64_t t148 = (t146 < t147 ? t146 : t147);
        uint64_t t149 = (uintptr_t)t148;
        uint64_t t150 = (uintptr_t)t145;
        if (t149 > t150 || t150 > (uintptr_t)t145) gm_trap_slice(t149, t150, t145, gm_src7nt72u848oha, 113, 16);
        uint64_t t151 = ((uintptr_t)t145) - (uintptr_t)t148;
        gm_b16_8 t152;
        GM_ST(void *, (uint8_t *)&t152, (void *)(((uint8_t *)t144 + (uintptr_t)t148 * 152)));
        GM_ST(uintptr_t, (uint8_t *)&t152 + 8, (uintptr_t)(t151));
        gm_l22 = t152;
        gm_l23 = ((uint64_t)0ULL);
        {
            for (;;) {
                {
                    uint64_t t153 = gm_l23;
                    uint64_t t154 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                    uint8_t t155 = (t153 < t154);
                    if (!t155) {
                        goto gm_lb22;
                    }
                    {
                        {
                            void * t156 = GM_LD(void *, ((uint8_t *)&gm_l22));
                            uint64_t t157 = GM_LD(uint64_t, (((uint8_t *)&gm_l22) + 8));
                            uint64_t t158 = gm_l23;
                            {
                                {
                                    {
                                        memmove(((uint8_t *)&F.l24), (((uint8_t *)t156) + (uintptr_t)t158 * 152), 152);
                                    }
                                    {
                                        gm_trqfvmjtt4sij t159;
                                        gm_f_list_5kthfl8_sso7d0d((void *)&t159, (void *)NULL, cx, NULL);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.l25 = t159;
                                    }
                                    {
                                        {
                                            uint8_t t160 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                                            uint8_t t161 = (uint8_t)(t160 == ((uint8_t)0ULL));
                                            if (!t161) {
                                                goto gm_lb28;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l26), (((uint8_t *)&F.l24) + 8), 96);
                                            }
                                            uint64_t t162 = gm_l9;
                                            uint64_t t163 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                            uint8_t t164 = (t162 >= t163);
                                            if (t164) {
                                                void * t165 = gm_l0;
                                                gm_tl874t2atnlh3 t166 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l26) + 80));
                                                void * t167 = gm_l0;
                                                gm_t88rcucg1b7uk t168 = gm_l1;
                                                gm_b16_8 t169 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t167, t168);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tnpifv20irnph t170;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t170 + 0), t169);
                                                gm_b16_8 t171 = gm_f_format_bm4rhr0_sso7d0d((void *)NULL, cx, NULL, t170);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t172 = GM_LD(gm_b16_8, ((uint8_t *)&t171));
                                                gm_b0_1 t173 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t165, t166, t172);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb24;
                                            }
                                            {
                                                void * t174 = (void *)((uint8_t *)&F.l25);
                                                gm_th2lqbo77pvsc t175;
                                                memset(&t175, 0, sizeof t175);
                                                void * t176 = gm_l0;
                                                void * t177 = (void *)((uint8_t *)&F.l26);
                                                void * t178 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                uint64_t t179 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                uint64_t t180 = gm_l9;
                                                gm_t88rcucg1b7uk t181 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t178) + (uintptr_t)t180 * 4));
                                                void * t182 = gm_f_field_value_19vleud_sso7d0d((void *)NULL, cx, NULL, t176, t177, t181);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tl874t2atnlh3 t183 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l26) + 80));
                                                gm_tm7a6rksvs6n5 t184;
                                                GM_ST(uint32_t, (uint8_t *)&t184 + 44, 0);
                                                GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t184 + 0), t175);
                                                GM_ST(void *, ((uint8_t *)&t184 + 24), t182);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t184 + 32), t183);
                                                gm_b0_1 t185 = gm_f_push_9a0n4ld_sso7d0d((void *)NULL, cx, NULL, t174, &t184);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb27;
                                        }
gm_lb28:;
                                        {
                                            uint8_t t186 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                                            uint8_t t187 = (uint8_t)(t186 == ((uint8_t)1ULL));
                                            if (!t187) {
                                                goto gm_lb29;
                                            }
                                            {
                                                memmove(((uint8_t *)&gm_l27), (((uint8_t *)&F.l24) + 8), 32);
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l28), ((((uint8_t *)&F.l24) + 8) + 32), 96);
                                            }
                                            gm_b16_8 t188 = gm_l3;
                                            gm_b16_8 t189 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                            gm_tf5srh4mp4b3i t190 = gm_f_index_of_o9r57ha(t188, t189);
                                            gm_l50 = t190;
                                            uint8_t t191 = (uint8_t)((((uint8_t *)&gm_l50))[8] != 0);
                                            if (t191) {
                                                uint64_t t192 = GM_LD(uint64_t, ((uint8_t *)&gm_l50));
                                                gm_l29 = t192;
                                            } else {
                                                void * t193 = gm_l0;
                                                gm_tl874t2atnlh3 t194 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l27) + 16));
                                                void * t195 = gm_l0;
                                                gm_t88rcucg1b7uk t196 = gm_l1;
                                                gm_b16_8 t197 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t195, t196);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t198 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                gm_t6j6smj7qoctu t199;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t199 + 0), t197);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t199 + 16), t198);
                                                gm_b16_8 t200 = gm_f_format_3tnlp8q_sso7d0d((void *)NULL, cx, NULL, &t199);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t201 = GM_LD(gm_b16_8, ((uint8_t *)&t200));
                                                gm_b0_1 t202 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t193, t194, t201);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb24;
                                            }
                                            {
                                                void * t203 = (void *)((uint8_t *)&F.l25);
                                                gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l27));
                                                gm_th2lqbo77pvsc t205;
                                                GM_ST(uint8_t, (uint8_t *)&t205 + 17, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t205 + 18, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t205 + 20, 0);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t205), t204);
                                                ((uint8_t *)&t205)[16] = 1;
                                                void * t206 = gm_l0;
                                                void * t207 = (void *)((uint8_t *)&F.l28);
                                                void * t208 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                uint64_t t209 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                uint64_t t210 = gm_l29;
                                                if ((uintptr_t)t210 >= (uintptr_t)(t209)) gm_trap_index((uintptr_t)t210, t209, gm_src7nt72u848oha, 128, 78);
                                                gm_t88rcucg1b7uk t211 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t208) + (uintptr_t)t210 * 4));
                                                void * t212 = gm_f_field_value_19vleud_sso7d0d((void *)NULL, cx, NULL, t206, t207, t211);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tl874t2atnlh3 t213 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&gm_l27) + 16));
                                                gm_tm7a6rksvs6n5 t214;
                                                GM_ST(uint32_t, (uint8_t *)&t214 + 44, 0);
                                                GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t214 + 0), t205);
                                                GM_ST(void *, ((uint8_t *)&t214 + 24), t212);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t214 + 32), t213);
                                                gm_b0_1 t215 = gm_f_push_9a0n4ld_sso7d0d((void *)NULL, cx, NULL, t203, &t214);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            goto gm_lb27;
                                        }
gm_lb29:;
                                        {
                                            uint8_t t216 = GM_LD(uint8_t, (((uint8_t *)&F.l24) + 0));
                                            uint8_t t217 = (uint8_t)(t216 == ((uint8_t)2ULL));
                                            if (!t217) {
                                                goto gm_lb30;
                                            }
                                            {
                                                memmove(((uint8_t *)&F.l30), (((uint8_t *)&F.l24) + 8), 96);
                                            }
                                            {
                                                void * t218 = gm_l0;
                                                void * t219 = (void *)((uint8_t *)&F.l30);
                                                void * t220 = (void *)((uint8_t *)&F.l14);
                                                gm_f_spread_parts_e62q2l2_sso7d0d((void *)&gm_l51, (void *)NULL, cx, NULL, t218, t219, t220);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint8_t t221 = (uint8_t)((((uint8_t *)&gm_l51))[16] != 0);
                                            if (t221) {
                                                gm_b16_8 t222 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l51));
                                                gm_l31 = t222;
                                            } else {
                                                gm_l15 = ((uint8_t)1);
                                                goto gm_lb24;
                                            }
                                            gm_b16_8 t223 = gm_l31;
                                            gm_l32 = t223;
                                            gm_l33 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t224 = gm_l33;
                                                    uint64_t t225 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                                    uint8_t t226 = (t224 < t225);
                                                    if (!t226) {
                                                        goto gm_lb31;
                                                    }
                                                    {
                                                        void * t227 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                                        uint64_t t228 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                                        uint64_t t229 = gm_l33;
                                                        {
                                                            {
                                                                {
                                                                    memmove(((uint8_t *)&gm_l34), (((uint8_t *)t227) + (uintptr_t)t229 * 32), 32);
                                                                }
                                                                {
                                                                    void * t230 = (void *)((uint8_t *)&F.l25);
                                                                    void * t231 = GM_LD(void *, (((uint8_t *)&gm_l34) + 24));
                                                                    gm_tl874t2atnlh3 t232 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l30) + 80));
                                                                    gm_th2lqbo77pvsc t233 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l34));
                                                                    gm_tm7a6rksvs6n5 t234;
                                                                    GM_ST(uint32_t, (uint8_t *)&t234 + 44, 0);
                                                                    GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&t234 + 0), t233);
                                                                    GM_ST(void *, ((uint8_t *)&t234 + 24), t231);
                                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t234 + 32), t232);
                                                                    gm_b0_1 t235 = gm_f_push_9a0n4ld_sso7d0d((void *)NULL, cx, NULL, t230, &t234);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                }
                                                                goto gm_lb34;
                                                            }
gm_lb35:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 135, 17);
                                                        }
gm_lb34:;
                                                    }
gm_lb33:;
                                                    uint64_t t236 = gm_l33;
                                                    uint64_t t237 = (uint64_t)((uint64_t)t236 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l33 = t237;
                                                }
                                            }
gm_lb31:;
                                            goto gm_lb27;
                                        }
gm_lb30:;
                                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 115, 9);
                                    }
gm_lb27:;
                                    gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&F.l25));
                                    gm_l35 = t238;
                                    gm_l36 = ((uint64_t)0ULL);
                                    {
                                        for (;;) {
                                            uint64_t t239 = gm_l36;
                                            uint64_t t240 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                            uint8_t t241 = (t239 < t240);
                                            if (!t241) {
                                                goto gm_lb36;
                                            }
                                            {
                                                void * t242 = GM_LD(void *, ((uint8_t *)&gm_l35));
                                                uint64_t t243 = GM_LD(uint64_t, (((uint8_t *)&gm_l35) + 8));
                                                uint64_t t244 = gm_l36;
                                                {
                                                    {
                                                        memmove(((uint8_t *)&F.l37), (((uint8_t *)t242) + (uintptr_t)t244 * 48), 48);
                                                        gm_l38 = ((uint64_t)0ULL);
                                                        {
                                                            {
                                                                uint8_t t245 = (uint8_t)((((uint8_t *)&F.l37))[16] != 0);
                                                                if (!t245) {
                                                                    goto gm_lb42;
                                                                }
                                                                gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&F.l37));
                                                                gm_l39 = t246;
                                                                gm_b16_8 t247 = gm_l3;
                                                                gm_b16_8 t248 = gm_l39;
                                                                gm_tf5srh4mp4b3i t249 = gm_f_index_of_o9r57ha(t247, t248);
                                                                gm_l53 = t249;
                                                                uint8_t t250 = (uint8_t)((((uint8_t *)&gm_l53))[8] != 0);
                                                                if (t250) {
                                                                    uint64_t t251 = GM_LD(uint64_t, ((uint8_t *)&gm_l53));
                                                                    gm_l52 = t251;
                                                                } else {
                                                                    void * t252 = gm_l0;
                                                                    gm_tl874t2atnlh3 t253 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l37) + 32));
                                                                    void * t254 = gm_l0;
                                                                    gm_t88rcucg1b7uk t255 = gm_l1;
                                                                    gm_b16_8 t256 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t254, t255);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_b16_8 t257 = gm_l39;
                                                                    gm_t6j6smj7qoctu t258;
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t258 + 0), t256);
                                                                    GM_ST(gm_b16_8, ((uint8_t *)&t258 + 16), t257);
                                                                    gm_b16_8 t259 = gm_f_format_3tnlp8q_sso7d0d((void *)NULL, cx, NULL, &t258);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&t259));
                                                                    gm_b0_1 t261 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t252, t253, t260);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    goto gm_lb38;
                                                                }
                                                                uint64_t t262 = gm_l52;
                                                                gm_l38 = t262;
                                                                goto gm_lb41;
                                                            }
gm_lb42:;
                                                            uint64_t t263 = gm_l9;
                                                            uint64_t t264 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                            uint8_t t265 = (t263 >= t264);
                                                            if (t265) {
                                                                void * t266 = gm_l0;
                                                                gm_tl874t2atnlh3 t267 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l37) + 32));
                                                                void * t268 = gm_l0;
                                                                gm_t88rcucg1b7uk t269 = gm_l1;
                                                                gm_b16_8 t270 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t268, t269);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_tnpifv20irnph t271;
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t271 + 0), t270);
                                                                gm_b16_8 t272 = gm_f_format_bm4rhr0_sso7d0d((void *)NULL, cx, NULL, t271);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                gm_b16_8 t273 = GM_LD(gm_b16_8, ((uint8_t *)&t272));
                                                                gm_b0_1 t274 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t266, t267, t273);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                goto gm_lb36;
                                                            }
                                                            uint64_t t275 = gm_l9;
                                                            gm_l38 = t275;
                                                            uint64_t t276 = gm_l9;
                                                            uint64_t r277; bool o278 = __builtin_add_overflow(t276, ((uint64_t)1ULL), &r277);
                                                            if (o278) gm_trap("integer overflow in `+`", gm_src7nt72u848oha, 151, 17);
                                                            uint64_t t279 = r277;
                                                            gm_l9 = t279;
                                                        }
gm_lb41:;
                                                        void * t280 = GM_LD(void *, ((uint8_t *)&F.l6));
                                                        uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                        uint64_t t282 = gm_l38;
                                                        if ((uintptr_t)t282 >= (uintptr_t)(t281)) gm_trap_index((uintptr_t)t282, t281, gm_src7nt72u848oha, 153, 16);
                                                        {
                                                            {
                                                                uint8_t t283 = (uint8_t)(GM_LD(void *, (((uint8_t *)t280) + (uintptr_t)t282 * 8)) != 0);
                                                                if (t283) {
                                                                    goto gm_lb44;
                                                                }
                                                                gm_l54 = ((uint8_t)0);
                                                                goto gm_lb43;
                                                            }
gm_lb44:;
                                                            {
                                                                gm_l54 = ((uint8_t)1);
                                                                goto gm_lb43;
                                                            }
gm_lb45:;
                                                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 153, 16);
                                                        }
gm_lb43:;
                                                        uint8_t t284 = gm_l54;
                                                        if (t284) {
                                                            void * t285 = gm_l0;
                                                            gm_tl874t2atnlh3 t286 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l37) + 32));
                                                            uint64_t t287 = gm_l38;
                                                            void * t288 = gm_l0;
                                                            gm_t88rcucg1b7uk t289 = gm_l1;
                                                            gm_b16_8 t290 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t288, t289);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_tf1bjg81u0glv t291;
                                                            GM_ST(uint64_t, ((uint8_t *)&t291 + 0), t287);
                                                            GM_ST(gm_b16_8, ((uint8_t *)&t291 + 8), t290);
                                                            gm_b16_8 t292 = gm_f_format_t8pf89n_sso7d0d((void *)NULL, cx, NULL, &t291);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_b16_8 t293 = GM_LD(gm_b16_8, ((uint8_t *)&t292));
                                                            gm_b0_1 t294 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t285, t286, t293);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        void * t295 = gm_l0;
                                                        void * t296 = GM_LD(void *, (((uint8_t *)&F.l37) + 24));
                                                        void * t297 = GM_LD(void *, ((uint8_t *)&gm_l2));
                                                        uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                                                        uint64_t t299 = gm_l38;
                                                        if ((uintptr_t)t299 >= (uintptr_t)(t298)) gm_trap_index((uintptr_t)t299, t298, gm_src7nt72u848oha, 154, 40);
                                                        gm_t88rcucg1b7uk t300 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t297) + (uintptr_t)t299 * 4));
                                                        void * t301 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t295, t296, t300);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_l40 = t301;
                                                        void * t302 = GM_LD(void *, ((uint8_t *)&F.l6));
                                                        uint64_t t303 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                                        uint64_t t304 = gm_l38;
                                                        if ((uintptr_t)t304 >= (uintptr_t)(t303)) gm_trap_index((uintptr_t)t304, t303, gm_src7nt72u848oha, 155, 13);
                                                        uint8_t t305 = gm_l10;
                                                        if (t305) {
                                                            void * t306 = gm_l0;
                                                            void * t307 = gm_l40;
                                                            void * t308 = (void *)((uint8_t *)&F.l14);
                                                            void * t309 = gm_f_bind_temp_sa5rcbr_sso7d0d((void *)NULL, cx, NULL, t306, t307, t308);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            gm_l55 = t309;
                                                        } else {
                                                            void * t310 = gm_l40;
                                                            gm_l55 = t310;
                                                        }
                                                        void * t311 = gm_l55;
                                                        GM_ST(void *, (((uint8_t *)t302) + (uintptr_t)t304 * 8), t311);
                                                        goto gm_lb39;
                                                    }
gm_lb40:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 138, 9);
                                                }
gm_lb39:;
                                            }
gm_lb38:;
                                            uint64_t t312 = gm_l36;
                                            uint64_t t313 = (uint64_t)((uint64_t)t312 + (uint64_t)((uint64_t)1ULL));
                                            gm_l36 = t313;
                                        }
                                    }
gm_lb36:;
                                    goto gm_lb25;
                                }
gm_lb26:;
                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 113, 5);
                            }
gm_lb25:;
                        }
                    }
gm_lb24:;
                }
                {
                    uint64_t t314 = gm_l23;
                    uint64_t t315 = (uint64_t)((uint64_t)t314 + (uint64_t)((uint64_t)1ULL));
                    gm_l23 = t315;
                }
            }
        }
gm_lb22:;
    }
    {
        gm_trqfvmjtt4sij t316;
        gm_f_list_vp1djv1_2_sso7d0d((void *)&t316, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l41 = t316;
        gm_l43 = ((uint64_t)0ULL);
        uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        gm_l42 = t317;
        {
            for (;;) {
                uint64_t t318 = gm_l43;
                uint64_t t319 = gm_l42;
                uint8_t t320 = (t318 < t319);
                if (!t320) {
                    goto gm_lb46;
                }
                {
                    {
                        {
                            uint64_t t321 = gm_l43;
                            gm_l44 = t321;
                            {
                                {
                                    void * t322 = GM_LD(void *, ((uint8_t *)&F.l6));
                                    uint64_t t323 = GM_LD(uint64_t, (((uint8_t *)&F.l6) + 8));
                                    uint64_t t324 = gm_l44;
                                    if ((uintptr_t)t324 >= (uintptr_t)(t323)) gm_trap_index((uintptr_t)t324, t323, gm_src7nt72u848oha, 160, 17);
                                    uint8_t t325 = (uint8_t)(GM_LD(void *, (((uint8_t *)t322) + (uintptr_t)t324 * 8)) != 0);
                                    if (!t325) {
                                        goto gm_lb52;
                                    }
                                    void * t326 = GM_LD(void *, (((uint8_t *)t322) + (uintptr_t)t324 * 8));
                                    gm_l45 = t326;
                                    void * t327 = (void *)((uint8_t *)&F.l41);
                                    void * t328 = gm_l45;
                                    gm_b0_1 t329 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t327, &(*(gm_tu9od693vb52r *)((uint8_t *)t328)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    goto gm_lb51;
                                }
gm_lb52:;
                                uint8_t t330 = gm_l15;
                                uint8_t t331 = (uint8_t)!t330;
                                if (t331) {
                                    void * t332 = gm_l0;
                                    gm_tl874t2atnlh3 t333 = gm_l5;
                                    uint64_t t334 = gm_l44;
                                    void * t335 = gm_l0;
                                    gm_t88rcucg1b7uk t336 = gm_l1;
                                    gm_b16_8 t337 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t335, t336);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tf1bjg81u0glv t338;
                                    GM_ST(uint64_t, ((uint8_t *)&t338 + 0), t334);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t338 + 8), t337);
                                    gm_b16_8 t339 = gm_f_format_j4le8o0_sso7d0d((void *)NULL, cx, NULL, &t338);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t340 = GM_LD(gm_b16_8, ((uint8_t *)&t339));
                                    gm_b0_1 t341 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t332, t333, t340);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                void * t342 = (void *)((uint8_t *)&F.l41);
                                void * t343 = gm_l0;
                                void * t344 = GM_LD(void *, (((uint8_t *)t343) + 384));
                                gm_tl874t2atnlh3 t345 = gm_l5;
                                void * t346 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t344, t345);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b0_1 t347 = gm_f_push_d943vgp_2_sso7d0d((void *)NULL, cx, NULL, t342, &(*(gm_tu9od693vb52r *)((uint8_t *)t346)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
gm_lb51:;
                            goto gm_lb49;
                        }
gm_lb50:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 159, 5);
                    }
gm_lb49:;
                }
gm_lb48:;
                uint64_t t348 = gm_l43;
                uint64_t t349 = (uint64_t)((uint64_t)t348 + (uint64_t)((uint64_t)1ULL));
                gm_l43 = t349;
            }
        }
gm_lb46:;
        gm_t88rcucg1b7uk t350 = gm_l1;
        gm_b16_8 t351 = GM_LD(gm_b16_8, ((uint8_t *)&F.l41));
        gm_tl874t2atnlh3 t352 = gm_l5;
        gm_t2utdmquh0c0o t353;
        memset(&t353, 0, sizeof t353);
        GM_ST(uint8_t, ((uint8_t *)&t353 + 0), ((uint8_t)36ULL));
        GM_ST(gm_b16_8, ((uint8_t *)&t353 + 8), t351);
        void * t354 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t350, &t353, t352);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l46 = t354;
        uint64_t t355 = GM_LD(uint64_t, (((uint8_t *)&F.l14) + 8));
        uint8_t t356 = ((t355 == ((uint64_t)0ULL)));
        if (t356) {
            void * t357 = gm_l46;
            F.ret = t357;
            goto gm_fret;
        }
    }
    {
        gm_t88rcucg1b7uk t358 = gm_l1;
        gm_b16_8 t359 = GM_LD(gm_b16_8, ((uint8_t *)&F.l14));
        void * t360 = gm_l46;
        gm_tl874t2atnlh3 t361 = gm_l5;
        void * t362 = gm_f_block_typed_e7svg7n_sso7d0d((void *)NULL, cx, NULL, t358, t359, t360, t361);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t362;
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
__attribute__((aligned(4))) void * gm_f_construct_variant_o6is81c(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, const void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_construct_variant_o6is81c F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* u */
    gm_t08olq97rscn3 gm_l2; /* name */
    gm_th2lqbo77pvsc gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_tep2drsl9408b gm_l5; /* vs */
    gm_tf5srh4mp4b3i gm_l6; /* idx */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint64_t gm_l11; /* i */
    gm_tkn42u7na3t81 gm_l12; /* payload_ty */
    void * gm_l13; /* payload */
    gm_t88rcucg1b7uk gm_l14; /* pt */
    gm_b16_8 gm_l15; /* a */
    gm_b16_8 gm_l16; /* elems */
    gm_b16_8 gm_l17; /* names */
    GM_STACK_CHECK(&F, 2026u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l3, a3, sizeof gm_l3);
    gm_l4 = a4;
    gm_tdlpv0q69lov1 gm_l19;
    gm_tr07c0cocqm1g gm_l20;
    gm_tlehlk3mrhb8h gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    {
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 384));
        gm_t88rcucg1b7uk t24 = gm_l1;
        gm_f_union_variants_a7khaqp((void *)&gm_l19, t23, GM_CONV(gm_csguankko4lmhd, t24));
        uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l19))[24] != 0);
        if (t25) {
            memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l19), 24);
        } else {
            void * t26 = gm_l0;
            gm_tl874t2atnlh3 t27 = gm_l4;
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            void * t29 = gm_l0;
            gm_t88rcucg1b7uk t30 = gm_l1;
            gm_b16_8 t31 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t29, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t32;
            GM_ST(gm_b16_8, ((uint8_t *)&t32 + 0), t28);
            GM_ST(gm_b16_8, ((uint8_t *)&t32 + 16), t31);
            gm_b16_8 t33 = gm_f_format_56u2kan((void *)NULL, cx, NULL, &t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
            gm_b0_1 t35 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t26, t27, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t36 = gm_l0;
            void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
            gm_tl874t2atnlh3 t38 = gm_l4;
            void * t39 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t37, t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t39;
            goto gm_fret;
        }
        gm_tf5srh4mp4b3i t40;
        memset(&t40, 0, sizeof t40);
        gm_l6 = t40;
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
        gm_l7 = t42;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t43 = gm_l8;
                uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t45 = (t43 < t44);
                if (!t45) {
                    goto gm_lb1;
                }
                {
                    {
                        uint64_t t46 = gm_l8;
                        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t49 = gm_l8;
                        gm_tn8h8p6g79tcs t50 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t47) + (uintptr_t)t49 * 72));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l20 + 0), t46);
                        GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l20 + 8), t50);
                    }
                    {
                        {
                            uint64_t t51 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
                            gm_l9 = t51;
                            memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l20) + 8), 72);
                            gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                            uint8_t t54 = (gm_eq0iqiubfm7e(((uint8_t *)&t52), ((uint8_t *)&t53)));
                            if (t54) {
                                uint64_t t55 = gm_l9;
                                gm_tf5srh4mp4b3i t56;
                                GM_ST(uint8_t, (uint8_t *)&t56 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t56 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t56 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t56), t55);
                                ((uint8_t *)&t56)[8] = 1;
                                gm_l6 = t56;
                                goto gm_lb1;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 24, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t57 = gm_l8;
                uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t58;
            }
        }
gm_lb1:;
    }
    {
        uint8_t t59 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
        if (t59) {
            uint64_t t60 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
            gm_l11 = t60;
        } else {
            void * t61 = gm_l0;
            gm_tl874t2atnlh3 t62 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
            void * t63 = gm_l0;
            gm_t88rcucg1b7uk t64 = gm_l1;
            gm_b16_8 t65 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t63, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            gm_t6j6smj7qoctu t67;
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t65);
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 16), t66);
            gm_b16_8 t68 = gm_f_format_l002mid((void *)NULL, cx, NULL, &t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
            gm_b0_1 t70 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t61, t62, t69);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t71 = gm_l0;
            void * t72 = GM_LD(void *, (((uint8_t *)t71) + 384));
            gm_tl874t2atnlh3 t73 = gm_l4;
            void * t74 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t72, t73);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t74;
            goto gm_fret;
        }
        void * t75 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t77 = gm_l11;
        if ((uintptr_t)t77 >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)t77, t76, gm_src7nt72u848oha, 34, 19);
        gm_tkn42u7na3t81 t78 = GM_LD(gm_tkn42u7na3t81, ((((uint8_t *)t75) + (uintptr_t)t77 * 72) + 16));
        gm_l12 = t78;
        gm_l13 = ((void *)0);
        {
            {
                uint8_t t79 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                if (!t79) {
                    goto gm_lb7;
                }
                gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l12));
                gm_l14 = t80;
                uint8_t t81 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                if (t81) {
                    gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_l15 = t82;
                } else {
                    void * t83 = gm_l0;
                    gm_tl874t2atnlh3 t84 = gm_l4;
                    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_t6j6smj7qoctu t87;
                    GM_ST(gm_b16_8, ((uint8_t *)&t87 + 0), t85);
                    GM_ST(gm_b16_8, ((uint8_t *)&t87 + 16), t86);
                    gm_b16_8 t88 = gm_f_format_9i81nmj((void *)NULL, cx, NULL, &t87);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                    gm_b0_1 t90 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t83, t84, t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t91 = gm_l0;
                    void * t92 = GM_LD(void *, (((uint8_t *)t91) + 384));
                    gm_tl874t2atnlh3 t93 = gm_l4;
                    void * t94 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t92, t93);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t94;
                    goto gm_fret;
                }
                {
                    {
                        void * t95 = gm_l0;
                        void * t96 = GM_LD(void *, (((uint8_t *)t95) + 384));
                        void * t97 = (void *)(((uint8_t *)t96) + 8);
                        gm_t88rcucg1b7uk t98 = gm_l14;
                        gm_f_kind_jcnt4hm((void *)&gm_l21, t97, GM_CONV(gm_csguankko4lmhd, t98));
                        uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                        uint8_t t100 = (uint8_t)(t99 == ((uint8_t)12ULL));
                        if (!t100) {
                            goto gm_lb9;
                        }
                        gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l21) + 8));
                        gm_l16 = t101;
                        gm_b16_8 t102 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l21) + 8) + 16));
                        gm_l17 = t102;
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        uint8_t t104 = (!(t103 == ((uint64_t)1ULL)));
                        if (t104) {
                            gm_l23 = ((uint8_t)1);
                        } else {
                            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t106 = (!(t105 == ((uint64_t)1ULL)));
                            gm_l23 = t106;
                        }
                        uint8_t t107 = gm_l23;
                        if (t107) {
                            gm_l22 = ((uint8_t)1);
                        } else {
                            void * t108 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t109, gm_src7nt72u848oha, 43, 56);
                            {
                                {
                                    uint8_t t110 = GM_LD(uint8_t, ((((uint8_t *)t108) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)1ULL));
                                    if (!t111) {
                                        goto gm_lb11;
                                    }
                                    gm_l24 = ((uint8_t)1);
                                    goto gm_lb10;
                                }
gm_lb11:;
                                {
                                    gm_l24 = ((uint8_t)0);
                                    goto gm_lb10;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 43, 56);
                            }
gm_lb10:;
                            uint8_t t112 = gm_l24;
                            gm_l22 = t112;
                        }
                        uint8_t t113 = gm_l22;
                        if (t113) {
                            void * t114 = gm_l0;
                            gm_t88rcucg1b7uk t115 = gm_l14;
                            gm_b16_8 t116 = gm_l16;
                            gm_b16_8 t117 = gm_l17;
                            gm_b16_8 t118 = gm_l15;
                            gm_tl874t2atnlh3 t119 = gm_l4;
                            void * t120 = gm_f_construct_tuple_6ee5ejf((void *)NULL, cx, NULL, t114, t115, t116, t117, t118, t119);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l13 = t120;
                            gm_t88rcucg1b7uk t121 = gm_l1;
                            uint64_t t122 = gm_l11;
                            if (!((uint64_t)(t122) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nt72u848oha, 45, 68);
                            uint32_t t123 = (uint32_t)t122;
                            void * t124 = gm_l13;
                            gm_ttggq7ng4kp3p t125;
                            GM_ST(uint32_t, (uint8_t *)&t125 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t125 + 0), t123);
                            GM_ST(void *, ((uint8_t *)&t125 + 8), t124);
                            gm_tl874t2atnlh3 t126 = gm_l4;
                            gm_t2utdmquh0c0o t127;
                            memset(&t127, 0, sizeof t127);
                            GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t127 + 8), t125);
                            void * t128 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t121, &t127, t126);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t128;
                            goto gm_fret;
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint8_t t130 = (!(t129 == ((uint64_t)1ULL)));
                if (t130) {
                    gm_l25 = ((uint8_t)1);
                } else {
                    void * t131 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t132)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t132, gm_src7nt72u848oha, 48, 30);
                    {
                        {
                            uint8_t t133 = GM_LD(uint8_t, ((((uint8_t *)t131) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                            uint8_t t134 = (uint8_t)(t133 == ((uint8_t)0ULL));
                            if (!t134) {
                                goto gm_lb14;
                            }
                            gm_l26 = ((uint8_t)0);
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            gm_l26 = ((uint8_t)1);
                            goto gm_lb13;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 48, 30);
                    }
gm_lb13:;
                    uint8_t t135 = gm_l26;
                    gm_l25 = t135;
                }
                uint8_t t136 = gm_l25;
                if (t136) {
                    void * t137 = gm_l0;
                    gm_tl874t2atnlh3 t138 = gm_l4;
                    void * t139 = gm_l0;
                    gm_t88rcucg1b7uk t140 = gm_l14;
                    gm_b16_8 t141 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t139, t140);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t142;
                    GM_ST(gm_b16_8, ((uint8_t *)&t142 + 0), t141);
                    gm_b16_8 t143 = gm_f_format_e1r9br2((void *)NULL, cx, NULL, t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&t143));
                    gm_b0_1 t145 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t137, t138, t144);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t146 = gm_l0;
                    void * t147 = GM_LD(void *, (((uint8_t *)t146) + 384));
                    gm_tl874t2atnlh3 t148 = gm_l4;
                    void * t149 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t147, t148);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t149;
                    goto gm_fret;
                }
                {
                    {
                        void * t150 = GM_LD(void *, ((uint8_t *)&gm_l15));
                        uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t151, gm_src7nt72u848oha, 52, 26);
                        uint8_t t152 = GM_LD(uint8_t, ((((uint8_t *)t150) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                        uint8_t t153 = (uint8_t)(t152 == ((uint8_t)0ULL));
                        if (!t153) {
                            goto gm_lb17;
                        }
                        memmove(((uint8_t *)&F.l18), ((((uint8_t *)t150) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                        void * t154 = gm_l0;
                        void * t155 = (void *)((uint8_t *)&F.l18);
                        gm_t88rcucg1b7uk t156 = gm_l14;
                        void * t157 = gm_f_field_value_19vleud((void *)NULL, cx, NULL, t154, t155, t156);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t157;
                        goto gm_lb16;
                    }
gm_lb17:;
                    void * t158 = gm_l0;
                    void * t159 = GM_LD(void *, (((uint8_t *)t158) + 384));
                    gm_tl874t2atnlh3 t160 = gm_l4;
                    void * t161 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t159, t160);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t161;
                    goto gm_fret;
                }
gm_lb16:;
                goto gm_lb6;
            }
gm_lb7:;
            {
                {
                    uint8_t t162 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                    if (t162) {
                        goto gm_lb19;
                    }
                    gm_l27 = ((uint8_t)0);
                    goto gm_lb18;
                }
gm_lb19:;
                {
                    gm_l27 = ((uint8_t)1);
                    goto gm_lb18;
                }
gm_lb20:;
                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 54, 15);
            }
gm_lb18:;
            uint8_t t163 = gm_l27;
            if (t163) {
                void * t164 = gm_l0;
                gm_tl874t2atnlh3 t165 = gm_l4;
                gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_tnpifv20irnph t167;
                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 0), t166);
                gm_b16_8 t168 = gm_f_format_ktbu9b9((void *)NULL, cx, NULL, t167);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t169 = GM_LD(gm_b16_8, ((uint8_t *)&t168));
                gm_b0_1 t170 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t164, t165, t169);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t171 = gm_l0;
                void * t172 = GM_LD(void *, (((uint8_t *)t171) + 384));
                gm_tl874t2atnlh3 t173 = gm_l4;
                void * t174 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t172, t173);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t174;
                goto gm_fret;
            }
        }
gm_lb6:;
    }
    {
        gm_t88rcucg1b7uk t175 = gm_l1;
        uint64_t t176 = gm_l11;
        if (!((uint64_t)(t176) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nt72u848oha, 58, 49);
        uint32_t t177 = (uint32_t)t176;
        void * t178 = gm_l13;
        gm_ttggq7ng4kp3p t179;
        GM_ST(uint32_t, (uint8_t *)&t179 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t179 + 0), t177);
        GM_ST(void *, ((uint8_t *)&t179 + 8), t178);
        gm_tl874t2atnlh3 t180 = gm_l4;
        gm_t2utdmquh0c0o t181;
        memset(&t181, 0, sizeof t181);
        GM_ST(uint8_t, ((uint8_t *)&t181 + 0), ((uint8_t)39ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t181 + 8), t179);
        void * t182 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t175, &t181, t180);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t182;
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
__attribute__((aligned(4))) void * gm_f_construct_variant_o6is81c_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, const void * a2, const void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_construct_variant_o6is81c F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* u */
    gm_t08olq97rscn3 gm_l2; /* name */
    gm_th2lqbo77pvsc gm_l3; /* args */
    gm_tl874t2atnlh3 gm_l4; /* span */
    gm_tep2drsl9408b gm_l5; /* vs */
    gm_tf5srh4mp4b3i gm_l6; /* idx */
    gm_b16_8 gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint64_t gm_l11; /* i */
    gm_tkn42u7na3t81 gm_l12; /* payload_ty */
    void * gm_l13; /* payload */
    gm_t88rcucg1b7uk gm_l14; /* pt */
    gm_b16_8 gm_l15; /* a */
    gm_b16_8 gm_l16; /* elems */
    gm_b16_8 gm_l17; /* names */
    GM_STACK_CHECK(&F, 2026u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&gm_l3, a3, sizeof gm_l3);
    gm_l4 = a4;
    gm_tdlpv0q69lov1 gm_l19;
    gm_tr07c0cocqm1g gm_l20;
    gm_tlehlk3mrhb8h gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    {
        void * t22 = gm_l0;
        void * t23 = GM_LD(void *, (((uint8_t *)t22) + 384));
        gm_t88rcucg1b7uk t24 = gm_l1;
        gm_f_union_variants_a7khaqp((void *)&gm_l19, t23, GM_CONV(gm_csguankko4lmhd, t24));
        uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l19))[24] != 0);
        if (t25) {
            memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l19), 24);
        } else {
            void * t26 = gm_l0;
            gm_tl874t2atnlh3 t27 = gm_l4;
            gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            void * t29 = gm_l0;
            gm_t88rcucg1b7uk t30 = gm_l1;
            gm_b16_8 t31 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t29, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t6j6smj7qoctu t32;
            GM_ST(gm_b16_8, ((uint8_t *)&t32 + 0), t28);
            GM_ST(gm_b16_8, ((uint8_t *)&t32 + 16), t31);
            gm_b16_8 t33 = gm_f_format_56u2kan_sso7d0d((void *)NULL, cx, NULL, &t32);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)&t33));
            gm_b0_1 t35 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t26, t27, t34);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t36 = gm_l0;
            void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
            gm_tl874t2atnlh3 t38 = gm_l4;
            void * t39 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t37, t38);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t39;
            goto gm_fret;
        }
        gm_tf5srh4mp4b3i t40;
        memset(&t40, 0, sizeof t40);
        gm_l6 = t40;
        gm_b16_8 t41 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l5));
        gm_b16_8 t42 = GM_LD(gm_b16_8, ((uint8_t *)&t41));
        gm_l7 = t42;
        gm_l8 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t43 = gm_l8;
                uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                uint8_t t45 = (t43 < t44);
                if (!t45) {
                    goto gm_lb1;
                }
                {
                    {
                        uint64_t t46 = gm_l8;
                        void * t47 = GM_LD(void *, ((uint8_t *)&gm_l7));
                        uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l7) + 8));
                        uint64_t t49 = gm_l8;
                        gm_tn8h8p6g79tcs t50 = GM_LD(gm_tn8h8p6g79tcs, (((uint8_t *)t47) + (uintptr_t)t49 * 72));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l20 + 0), t46);
                        GM_ST(gm_tn8h8p6g79tcs, ((uint8_t *)&gm_l20 + 8), t50);
                    }
                    {
                        {
                            uint64_t t51 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
                            gm_l9 = t51;
                            memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l20) + 8), 72);
                            gm_b16_8 t52 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                            gm_b16_8 t53 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                            uint8_t t54 = (gm_eq0iqiubfm7e(((uint8_t *)&t52), ((uint8_t *)&t53)));
                            if (t54) {
                                uint64_t t55 = gm_l9;
                                gm_tf5srh4mp4b3i t56;
                                GM_ST(uint8_t, (uint8_t *)&t56 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t56 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t56 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t56), t55);
                                ((uint8_t *)&t56)[8] = 1;
                                gm_l6 = t56;
                                goto gm_lb1;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 24, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t57 = gm_l8;
                uint64_t t58 = (uint64_t)((uint64_t)t57 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t58;
            }
        }
gm_lb1:;
    }
    {
        uint8_t t59 = (uint8_t)((((uint8_t *)&gm_l6))[8] != 0);
        if (t59) {
            uint64_t t60 = GM_LD(uint64_t, ((uint8_t *)&gm_l6));
            gm_l11 = t60;
        } else {
            void * t61 = gm_l0;
            gm_tl874t2atnlh3 t62 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)a2) + 16));
            void * t63 = gm_l0;
            gm_t88rcucg1b7uk t64 = gm_l1;
            gm_b16_8 t65 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t63, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)a2));
            gm_t6j6smj7qoctu t67;
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t65);
            GM_ST(gm_b16_8, ((uint8_t *)&t67 + 16), t66);
            gm_b16_8 t68 = gm_f_format_l002mid_sso7d0d((void *)NULL, cx, NULL, &t67);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
            gm_b0_1 t70 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t61, t62, t69);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            void * t71 = gm_l0;
            void * t72 = GM_LD(void *, (((uint8_t *)t71) + 384));
            gm_tl874t2atnlh3 t73 = gm_l4;
            void * t74 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t72, t73);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t74;
            goto gm_fret;
        }
        void * t75 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t77 = gm_l11;
        if ((uintptr_t)t77 >= (uintptr_t)(t76)) gm_trap_index((uintptr_t)t77, t76, gm_src7nt72u848oha, 34, 19);
        gm_tkn42u7na3t81 t78 = GM_LD(gm_tkn42u7na3t81, ((((uint8_t *)t75) + (uintptr_t)t77 * 72) + 16));
        gm_l12 = t78;
        gm_l13 = ((void *)0);
        {
            {
                uint8_t t79 = (uint8_t)((((uint8_t *)&gm_l12))[4] != 0);
                if (!t79) {
                    goto gm_lb7;
                }
                gm_t88rcucg1b7uk t80 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)&gm_l12));
                gm_l14 = t80;
                uint8_t t81 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                if (t81) {
                    gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l3));
                    gm_l15 = t82;
                } else {
                    void * t83 = gm_l0;
                    gm_tl874t2atnlh3 t84 = gm_l4;
                    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                    gm_t6j6smj7qoctu t87;
                    GM_ST(gm_b16_8, ((uint8_t *)&t87 + 0), t85);
                    GM_ST(gm_b16_8, ((uint8_t *)&t87 + 16), t86);
                    gm_b16_8 t88 = gm_f_format_9i81nmj_sso7d0d((void *)NULL, cx, NULL, &t87);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t89 = GM_LD(gm_b16_8, ((uint8_t *)&t88));
                    gm_b0_1 t90 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t83, t84, t89);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t91 = gm_l0;
                    void * t92 = GM_LD(void *, (((uint8_t *)t91) + 384));
                    gm_tl874t2atnlh3 t93 = gm_l4;
                    void * t94 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t92, t93);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t94;
                    goto gm_fret;
                }
                {
                    {
                        void * t95 = gm_l0;
                        void * t96 = GM_LD(void *, (((uint8_t *)t95) + 384));
                        void * t97 = (void *)(((uint8_t *)t96) + 8);
                        gm_t88rcucg1b7uk t98 = gm_l14;
                        gm_f_kind_jcnt4hm((void *)&gm_l21, t97, GM_CONV(gm_csguankko4lmhd, t98));
                        uint8_t t99 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                        uint8_t t100 = (uint8_t)(t99 == ((uint8_t)12ULL));
                        if (!t100) {
                            goto gm_lb9;
                        }
                        gm_b16_8 t101 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l21) + 8));
                        gm_l16 = t101;
                        gm_b16_8 t102 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l21) + 8) + 16));
                        gm_l17 = t102;
                        uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        uint8_t t104 = (!(t103 == ((uint64_t)1ULL)));
                        if (t104) {
                            gm_l23 = ((uint8_t)1);
                        } else {
                            uint64_t t105 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                            uint8_t t106 = (!(t105 == ((uint64_t)1ULL)));
                            gm_l23 = t106;
                        }
                        uint8_t t107 = gm_l23;
                        if (t107) {
                            gm_l22 = ((uint8_t)1);
                        } else {
                            void * t108 = GM_LD(void *, ((uint8_t *)&gm_l15));
                            uint64_t t109 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t109)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t109, gm_src7nt72u848oha, 43, 56);
                            {
                                {
                                    uint8_t t110 = GM_LD(uint8_t, ((((uint8_t *)t108) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)1ULL));
                                    if (!t111) {
                                        goto gm_lb11;
                                    }
                                    gm_l24 = ((uint8_t)1);
                                    goto gm_lb10;
                                }
gm_lb11:;
                                {
                                    gm_l24 = ((uint8_t)0);
                                    goto gm_lb10;
                                }
gm_lb12:;
                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 43, 56);
                            }
gm_lb10:;
                            uint8_t t112 = gm_l24;
                            gm_l22 = t112;
                        }
                        uint8_t t113 = gm_l22;
                        if (t113) {
                            void * t114 = gm_l0;
                            gm_t88rcucg1b7uk t115 = gm_l14;
                            gm_b16_8 t116 = gm_l16;
                            gm_b16_8 t117 = gm_l17;
                            gm_b16_8 t118 = gm_l15;
                            gm_tl874t2atnlh3 t119 = gm_l4;
                            void * t120 = gm_f_construct_tuple_6ee5ejf_sso7d0d((void *)NULL, cx, NULL, t114, t115, t116, t117, t118, t119);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_l13 = t120;
                            gm_t88rcucg1b7uk t121 = gm_l1;
                            uint64_t t122 = gm_l11;
                            if (!((uint64_t)(t122) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nt72u848oha, 45, 68);
                            uint32_t t123 = (uint32_t)t122;
                            void * t124 = gm_l13;
                            gm_ttggq7ng4kp3p t125;
                            GM_ST(uint32_t, (uint8_t *)&t125 + 4, 0);
                            GM_ST(uint32_t, ((uint8_t *)&t125 + 0), t123);
                            GM_ST(void *, ((uint8_t *)&t125 + 8), t124);
                            gm_tl874t2atnlh3 t126 = gm_l4;
                            gm_t2utdmquh0c0o t127;
                            memset(&t127, 0, sizeof t127);
                            GM_ST(uint8_t, ((uint8_t *)&t127 + 0), ((uint8_t)39ULL));
                            GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t127 + 8), t125);
                            void * t128 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t121, &t127, t126);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t128;
                            goto gm_fret;
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t129 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                uint8_t t130 = (!(t129 == ((uint64_t)1ULL)));
                if (t130) {
                    gm_l25 = ((uint8_t)1);
                } else {
                    void * t131 = GM_LD(void *, ((uint8_t *)&gm_l15));
                    uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t132)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t132, gm_src7nt72u848oha, 48, 30);
                    {
                        {
                            uint8_t t133 = GM_LD(uint8_t, ((((uint8_t *)t131) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                            uint8_t t134 = (uint8_t)(t133 == ((uint8_t)0ULL));
                            if (!t134) {
                                goto gm_lb14;
                            }
                            gm_l26 = ((uint8_t)0);
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            gm_l26 = ((uint8_t)1);
                            goto gm_lb13;
                        }
gm_lb15:;
                        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 48, 30);
                    }
gm_lb13:;
                    uint8_t t135 = gm_l26;
                    gm_l25 = t135;
                }
                uint8_t t136 = gm_l25;
                if (t136) {
                    void * t137 = gm_l0;
                    gm_tl874t2atnlh3 t138 = gm_l4;
                    void * t139 = gm_l0;
                    gm_t88rcucg1b7uk t140 = gm_l14;
                    gm_b16_8 t141 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t139, t140);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tnpifv20irnph t142;
                    GM_ST(gm_b16_8, ((uint8_t *)&t142 + 0), t141);
                    gm_b16_8 t143 = gm_f_format_e1r9br2_sso7d0d((void *)NULL, cx, NULL, t142);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t144 = GM_LD(gm_b16_8, ((uint8_t *)&t143));
                    gm_b0_1 t145 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t137, t138, t144);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t146 = gm_l0;
                    void * t147 = GM_LD(void *, (((uint8_t *)t146) + 384));
                    gm_tl874t2atnlh3 t148 = gm_l4;
                    void * t149 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t147, t148);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t149;
                    goto gm_fret;
                }
                {
                    {
                        void * t150 = GM_LD(void *, ((uint8_t *)&gm_l15));
                        uint64_t t151 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t151)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t151, gm_src7nt72u848oha, 52, 26);
                        uint8_t t152 = GM_LD(uint8_t, ((((uint8_t *)t150) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                        uint8_t t153 = (uint8_t)(t152 == ((uint8_t)0ULL));
                        if (!t153) {
                            goto gm_lb17;
                        }
                        memmove(((uint8_t *)&F.l18), ((((uint8_t *)t150) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
                        void * t154 = gm_l0;
                        void * t155 = (void *)((uint8_t *)&F.l18);
                        gm_t88rcucg1b7uk t156 = gm_l14;
                        void * t157 = gm_f_field_value_19vleud_sso7d0d((void *)NULL, cx, NULL, t154, t155, t156);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l13 = t157;
                        goto gm_lb16;
                    }
gm_lb17:;
                    void * t158 = gm_l0;
                    void * t159 = GM_LD(void *, (((uint8_t *)t158) + 384));
                    gm_tl874t2atnlh3 t160 = gm_l4;
                    void * t161 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t159, t160);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t161;
                    goto gm_fret;
                }
gm_lb16:;
                goto gm_lb6;
            }
gm_lb7:;
            {
                {
                    uint8_t t162 = (uint8_t)((((uint8_t *)&gm_l3))[16] != 0);
                    if (t162) {
                        goto gm_lb19;
                    }
                    gm_l27 = ((uint8_t)0);
                    goto gm_lb18;
                }
gm_lb19:;
                {
                    gm_l27 = ((uint8_t)1);
                    goto gm_lb18;
                }
gm_lb20:;
                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 54, 15);
            }
gm_lb18:;
            uint8_t t163 = gm_l27;
            if (t163) {
                void * t164 = gm_l0;
                gm_tl874t2atnlh3 t165 = gm_l4;
                gm_b16_8 t166 = GM_LD(gm_b16_8, ((uint8_t *)a2));
                gm_tnpifv20irnph t167;
                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 0), t166);
                gm_b16_8 t168 = gm_f_format_ktbu9b9_sso7d0d((void *)NULL, cx, NULL, t167);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t169 = GM_LD(gm_b16_8, ((uint8_t *)&t168));
                gm_b0_1 t170 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t164, t165, t169);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                void * t171 = gm_l0;
                void * t172 = GM_LD(void *, (((uint8_t *)t171) + 384));
                gm_tl874t2atnlh3 t173 = gm_l4;
                void * t174 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t172, t173);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t174;
                goto gm_fret;
            }
        }
gm_lb6:;
    }
    {
        gm_t88rcucg1b7uk t175 = gm_l1;
        uint64_t t176 = gm_l11;
        if (!((uint64_t)(t176) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nt72u848oha, 58, 49);
        uint32_t t177 = (uint32_t)t176;
        void * t178 = gm_l13;
        gm_ttggq7ng4kp3p t179;
        GM_ST(uint32_t, (uint8_t *)&t179 + 4, 0);
        GM_ST(uint32_t, ((uint8_t *)&t179 + 0), t177);
        GM_ST(void *, ((uint8_t *)&t179 + 8), t178);
        gm_tl874t2atnlh3 t180 = gm_l4;
        gm_t2utdmquh0c0o t181;
        memset(&t181, 0, sizeof t181);
        GM_ST(uint8_t, ((uint8_t *)&t181 + 0), ((uint8_t)39ULL));
        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t181 + 8), t179);
        void * t182 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t175, &t181, t180);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t182;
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
__attribute__((aligned(4))) void * gm_f_default_for_instance_hujhr3b(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint32_t a3, void * a4) {
    struct gm_fr_default_for_instance_hujhr3b F;
    void * gm_l0; /* s */
    void * gm_l1; /* d */
    uint64_t gm_l2; /* module */
    uint32_t gm_l3; /* inst */
    void * gm_l4; /* v */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* known */
    void * gm_l7; /* result */
    uint32_t gm_l9; /* c */
    GM_STACK_CHECK(&F, 1011u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l10;
    gm_tjoi8o798ne9k gm_l11;
    uint8_t gm_l12;
    gm_t9805qtonbsag gm_l13;
    void * t9 = gm_l1;
    gm_tl874t2atnlh3 t10 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t9) + 80));
    gm_l5 = t10;
    {
        {
            void * t11 = gm_l0;
            void * t12 = (void *)(((uint8_t *)t11) + 2760);
            gm_tl874t2atnlh3 t13 = gm_l5;
            uint32_t t14 = gm_l3;
            gm_t4p2m3in7evmc t15;
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t15 + 0), t13);
            GM_ST(uint32_t, ((uint8_t *)&t15 + 12), t14);
            void * t16 = gm_f_get_70u6hjs(t12, t15);
            gm_l10 = t16;
            uint8_t t17 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l10)) != 0);
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = GM_LD(void *, ((uint8_t *)&gm_l10));
            gm_l6 = t18;
            void * t19 = gm_l6;
            void * t20 = gm_f_clone_expr_af0u1qc((void *)NULL, cx, NULL, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t20;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t21 = gm_l4;
    gm_l7 = t21;
    void * t22 = gm_l0;
    void * t23 = (void *)(((uint8_t *)t22) + 8);
    void * t24 = gm_l4;
    gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t24));
    uint8_t t26 = gm_f_mentions_error_37knu7r(t23, GM_CONV(gm_csguankko4lmhd, t25));
    if (t26) {
        void * t27 = gm_l0;
        gm_tl874t2atnlh3 t28 = gm_l5;
        void * t29 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t29;
    } else {
        {
            {
                {
                    void * t30 = gm_l0;
                    void * t31 = gm_l4;
                    void * t32 = gm_l0;
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 2896));
                    gm_f_evaluate_ukvgal2((void *)&gm_l11, (void *)NULL, cx, NULL, t30, t31, t33);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l11))[48] != 0);
                if (!t34) {
                    goto gm_lb4;
                }
                {
                    memmove(((uint8_t *)&F.l8), ((uint8_t *)&gm_l11), 48);
                }
                void * t35 = gm_l0;
                gm_tl874t2atnlh3 t36 = gm_l5;
                void * t37 = gm_l4;
                gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t37));
                gm_t9805qtonbsag t39 = gm_f_const_id_2mlh0og(t35, GM_CONV(gm_cseahvg8v7p0vs, t36), GM_CONV(gm_csguankko4lmhd, t38));
                gm_l13 = t39;
                {
                    {
                        uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l13))[4] != 0);
                        if (t40) {
                            goto gm_lb6;
                        }
                        gm_l12 = ((uint8_t)1);
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        gm_l12 = ((uint8_t)0);
                        goto gm_lb5;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 414, 12);
                }
gm_lb5:;
                uint8_t t41 = gm_l12;
                if (t41) {
                    {
                        void * t42 = gm_l0;
                        gm_b16_8 t43;
                        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sna4vk4o059d0));
                        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(9));
                        gm_tl874t2atnlh3 t44 = gm_l5;
                        void * t45 = gm_l4;
                        gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t45));
                        uint64_t t47 = gm_l2;
                        void * t48 = gm_l1;
                        void * t49 = gm_l4;
                        gm_t88rcucg1b7uk t50 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t49));
                        gm_tkn42u7na3t81 t51;
                        GM_ST(uint8_t, (uint8_t *)&t51 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t51 + 6, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t51), t50);
                        ((uint8_t *)&t51)[4] = 1;
                        void * t52 = gm_l0;
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t52) + 2896));
                        void * t54 = gm_l4;
                        gm_t9qkh0rsooc8d t55;
                        GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)2ULL));
                        gm_tjcptv9sagfq8 t56;
                        GM_ST(uint8_t, (uint8_t *)&t56 + 73, 0);
                        GM_ST(uint16_t, (uint8_t *)&t56 + 74, 0);
                        GM_ST(uint32_t, (uint8_t *)&t56 + 76, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t43);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t56 + 16), t44);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t56 + 28), t46);
                        GM_ST(uint64_t, ((uint8_t *)&t56 + 32), t47);
                        GM_ST(void *, ((uint8_t *)&t56 + 40), t48);
                        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t56 + 48), t51);
                        GM_ST(uint64_t, ((uint8_t *)&t56 + 56), t53);
                        GM_ST(void *, ((uint8_t *)&t56 + 64), t54);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 72), t55);
                        GM_ST(void *, ((uint8_t *)&t56 + 80), ((void *)0));
                        uint32_t t57 = gm_f_add_const_8u8b1ja((void *)NULL, cx, NULL, t42, &t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l9 = t57;
                    }
                    {
                        void * t58 = gm_l0;
                        void * t59 = GM_LD(void *, (((uint8_t *)t58) + 2232));
                        uint64_t t60 = GM_LD(uint64_t, ((((uint8_t *)t58) + 2232) + 8));
                        uint32_t t61 = gm_l9;
                        if ((uintptr_t)t61 >= (uintptr_t)(t60)) gm_trap_index((uintptr_t)t61, t60, gm_src7nt72u848oha, 416, 13);
                        gm_t6evimt84lndq t62 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l8));
                        gm_tjoi8o798ne9k t63;
                        GM_ST(uint8_t, (uint8_t *)&t63 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t63 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t63 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t63 + 56, 0);
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&t63 + 0), t62);
                        GM_ST(uint8_t, ((uint8_t *)&t63 + 48), ((uint8_t)1));
                        void * t64 = gm_f_new_15vqrvd((void *)NULL, cx, NULL, &t63, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ka98seaqmbc)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(void *, ((((uint8_t *)t59) + (uintptr_t)t61 * 88) + 80), t64);
                    }
                    {
                        void * t65 = gm_l4;
                        gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t65));
                        gm_b16_8 t67;
                        GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sna4vk4o059d0));
                        GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(9));
                        gm_tl874t2atnlh3 t68 = gm_l5;
                        gm_t08olq97rscn3 t69;
                        GM_ST(uint32_t, (uint8_t *)&t69 + 28, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t67);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t69 + 16), t68);
                        gm_tl874t2atnlh3 t70 = gm_l5;
                        gm_t2utdmquh0c0o t71;
                        GM_ST(uint8_t, (uint8_t *)&t71 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t71 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t71 + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&t71 + 48, 0);
                        GM_ST(uint64_t, (uint8_t *)&t71 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)14ULL));
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t71 + 8), t69);
                        void * t72 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t66, &t71, t70);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l7 = t72;
                    }
                }
                goto gm_lb3;
            }
gm_lb4:;
            void * t73 = gm_l0;
            gm_tl874t2atnlh3 t74 = gm_l5;
            void * t75 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t73, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t75;
        }
gm_lb3:;
    }
    void * t76 = gm_l0;
    void * t77 = (void *)(((uint8_t *)t76) + 2760);
    gm_tl874t2atnlh3 t78 = gm_l5;
    uint32_t t79 = gm_l3;
    gm_t4p2m3in7evmc t80;
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t80 + 0), t78);
    GM_ST(uint32_t, ((uint8_t *)&t80 + 12), t79);
    void * t81 = gm_l7;
    gm_b0_1 t82 = gm_f_put_puv637q((void *)NULL, cx, NULL, t77, t80, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t83 = gm_l7;
    void * t84 = gm_f_clone_expr_af0u1qc((void *)NULL, cx, NULL, t83);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) void * gm_f_default_for_instance_hujhr3b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, uint64_t a2, uint32_t a3, void * a4) {
    struct gm_fr_default_for_instance_hujhr3b F;
    void * gm_l0; /* s */
    void * gm_l1; /* d */
    uint64_t gm_l2; /* module */
    uint32_t gm_l3; /* inst */
    void * gm_l4; /* v */
    gm_tl874t2atnlh3 gm_l5; /* span */
    void * gm_l6; /* known */
    void * gm_l7; /* result */
    uint32_t gm_l9; /* c */
    GM_STACK_CHECK(&F, 1011u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l10;
    gm_tjoi8o798ne9k gm_l11;
    uint8_t gm_l12;
    gm_t9805qtonbsag gm_l13;
    void * t9 = gm_l1;
    gm_tl874t2atnlh3 t10 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t9) + 80));
    gm_l5 = t10;
    {
        {
            void * t11 = gm_l0;
            void * t12 = (void *)(((uint8_t *)t11) + 2760);
            gm_tl874t2atnlh3 t13 = gm_l5;
            uint32_t t14 = gm_l3;
            gm_t4p2m3in7evmc t15;
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t15 + 0), t13);
            GM_ST(uint32_t, ((uint8_t *)&t15 + 12), t14);
            void * t16 = gm_f_get_70u6hjs(t12, t15);
            gm_l10 = t16;
            uint8_t t17 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l10)) != 0);
            if (!t17) {
                goto gm_lb2;
            }
            void * t18 = GM_LD(void *, ((uint8_t *)&gm_l10));
            gm_l6 = t18;
            void * t19 = gm_l6;
            void * t20 = gm_f_clone_expr_af0u1qc_sso7d0d((void *)NULL, cx, NULL, t19);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t20;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t21 = gm_l4;
    gm_l7 = t21;
    void * t22 = gm_l0;
    void * t23 = (void *)(((uint8_t *)t22) + 8);
    void * t24 = gm_l4;
    gm_t88rcucg1b7uk t25 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t24));
    uint8_t t26 = gm_f_mentions_error_37knu7r(t23, GM_CONV(gm_csguankko4lmhd, t25));
    if (t26) {
        void * t27 = gm_l0;
        gm_tl874t2atnlh3 t28 = gm_l5;
        void * t29 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_l7 = t29;
    } else {
        {
            {
                {
                    void * t30 = gm_l0;
                    void * t31 = gm_l4;
                    void * t32 = gm_l0;
                    uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)t32) + 2896));
                    gm_f_evaluate_ukvgal2_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t30, t31, t33);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint8_t t34 = (uint8_t)((((uint8_t *)&gm_l11))[48] != 0);
                if (!t34) {
                    goto gm_lb4;
                }
                {
                    memmove(((uint8_t *)&F.l8), ((uint8_t *)&gm_l11), 48);
                }
                void * t35 = gm_l0;
                gm_tl874t2atnlh3 t36 = gm_l5;
                void * t37 = gm_l4;
                gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t37));
                gm_t9805qtonbsag t39 = gm_f_const_id_2mlh0og(t35, GM_CONV(gm_cseahvg8v7p0vs, t36), GM_CONV(gm_csguankko4lmhd, t38));
                gm_l13 = t39;
                {
                    {
                        uint8_t t40 = (uint8_t)((((uint8_t *)&gm_l13))[4] != 0);
                        if (t40) {
                            goto gm_lb6;
                        }
                        gm_l12 = ((uint8_t)1);
                        goto gm_lb5;
                    }
gm_lb6:;
                    {
                        gm_l12 = ((uint8_t)0);
                        goto gm_lb5;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 414, 12);
                }
gm_lb5:;
                uint8_t t41 = gm_l12;
                if (t41) {
                    {
                        void * t42 = gm_l0;
                        gm_b16_8 t43;
                        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sna4vk4o059d0));
                        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(9));
                        gm_tl874t2atnlh3 t44 = gm_l5;
                        void * t45 = gm_l4;
                        gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t45));
                        uint64_t t47 = gm_l2;
                        void * t48 = gm_l1;
                        void * t49 = gm_l4;
                        gm_t88rcucg1b7uk t50 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t49));
                        gm_tkn42u7na3t81 t51;
                        GM_ST(uint8_t, (uint8_t *)&t51 + 5, 0);
                        GM_ST(uint16_t, (uint8_t *)&t51 + 6, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t51), t50);
                        ((uint8_t *)&t51)[4] = 1;
                        void * t52 = gm_l0;
                        uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)t52) + 2896));
                        void * t54 = gm_l4;
                        gm_t9qkh0rsooc8d t55;
                        GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)2ULL));
                        gm_tjcptv9sagfq8 t56;
                        GM_ST(uint8_t, (uint8_t *)&t56 + 73, 0);
                        GM_ST(uint16_t, (uint8_t *)&t56 + 74, 0);
                        GM_ST(uint32_t, (uint8_t *)&t56 + 76, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 0), t43);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t56 + 16), t44);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t56 + 28), t46);
                        GM_ST(uint64_t, ((uint8_t *)&t56 + 32), t47);
                        GM_ST(void *, ((uint8_t *)&t56 + 40), t48);
                        GM_ST(gm_tkn42u7na3t81, ((uint8_t *)&t56 + 48), t51);
                        GM_ST(uint64_t, ((uint8_t *)&t56 + 56), t53);
                        GM_ST(void *, ((uint8_t *)&t56 + 64), t54);
                        GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t56 + 72), t55);
                        GM_ST(void *, ((uint8_t *)&t56 + 80), ((void *)0));
                        uint32_t t57 = gm_f_add_const_8u8b1ja_sso7d0d((void *)NULL, cx, NULL, t42, &t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l9 = t57;
                    }
                    {
                        void * t58 = gm_l0;
                        void * t59 = GM_LD(void *, (((uint8_t *)t58) + 2232));
                        uint64_t t60 = GM_LD(uint64_t, ((((uint8_t *)t58) + 2232) + 8));
                        uint32_t t61 = gm_l9;
                        if ((uintptr_t)t61 >= (uintptr_t)(t60)) gm_trap_index((uintptr_t)t61, t60, gm_src7nt72u848oha, 416, 13);
                        gm_t6evimt84lndq t62 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l8));
                        gm_tjoi8o798ne9k t63;
                        GM_ST(uint8_t, (uint8_t *)&t63 + 49, 0);
                        GM_ST(uint16_t, (uint8_t *)&t63 + 50, 0);
                        GM_ST(uint32_t, (uint8_t *)&t63 + 52, 0);
                        GM_ST(uint64_t, (uint8_t *)&t63 + 56, 0);
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&t63 + 0), t62);
                        GM_ST(uint8_t, ((uint8_t *)&t63 + 48), ((uint8_t)1));
                        void * t64 = gm_f_new_15vqrvd_sso7d0d((void *)NULL, cx, NULL, &t63, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ka98seaqmbc)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(void *, ((((uint8_t *)t59) + (uintptr_t)t61 * 88) + 80), t64);
                    }
                    {
                        void * t65 = gm_l4;
                        gm_t88rcucg1b7uk t66 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t65));
                        gm_b16_8 t67;
                        GM_ST(void *, (uint8_t *)&t67, (void *)(gm_sna4vk4o059d0));
                        GM_ST(uintptr_t, (uint8_t *)&t67 + 8, (uintptr_t)(9));
                        gm_tl874t2atnlh3 t68 = gm_l5;
                        gm_t08olq97rscn3 t69;
                        GM_ST(uint32_t, (uint8_t *)&t69 + 28, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&t69 + 0), t67);
                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t69 + 16), t68);
                        gm_tl874t2atnlh3 t70 = gm_l5;
                        gm_t2utdmquh0c0o t71;
                        GM_ST(uint8_t, (uint8_t *)&t71 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t71 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t71 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t71 + 40, 0);
                        GM_ST(uint64_t, (uint8_t *)&t71 + 48, 0);
                        GM_ST(uint64_t, (uint8_t *)&t71 + 56, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)14ULL));
                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t71 + 8), t69);
                        void * t72 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t66, &t71, t70);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l7 = t72;
                    }
                }
                goto gm_lb3;
            }
gm_lb4:;
            void * t73 = gm_l0;
            gm_tl874t2atnlh3 t74 = gm_l5;
            void * t75 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t73, t74);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l7 = t75;
        }
gm_lb3:;
    }
    void * t76 = gm_l0;
    void * t77 = (void *)(((uint8_t *)t76) + 2760);
    gm_tl874t2atnlh3 t78 = gm_l5;
    uint32_t t79 = gm_l3;
    gm_t4p2m3in7evmc t80;
    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t80 + 0), t78);
    GM_ST(uint32_t, ((uint8_t *)&t80 + 12), t79);
    void * t81 = gm_l7;
    gm_b0_1 t82 = gm_f_put_puv637q_sso7d0d((void *)NULL, cx, NULL, t77, t80, t81);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t83 = gm_l7;
    void * t84 = gm_f_clone_expr_af0u1qc_sso7d0d((void *)NULL, cx, NULL, t83);
    if (gm_unw.kind) {
        goto gm_lad;
    }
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
__attribute__((aligned(4))) void * gm_f_default_value_lo723gi(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_default_value_lo723gi F;
    void * gm_l0; /* cx */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* d */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    void * gm_l4; /* tys */
    void * gm_l5; /* e */
    void * gm_l6; /* inner */
    uint8_t gm_l7; /* negative */
    void * gm_l8; /* x */
    uint8_t gm_l9; /* numeric */
    void * gm_l10; /* lit */
    void * gm_l12; /* lit */
    uint8_t gm_l14; /* b */
    GM_STACK_CHECK(&F, 1789u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_tlehlk3mrhb8h gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    gm_tlehlk3mrhb8h gm_l24;
    {
        void * t36 = gm_l0;
        void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
        void * t38 = (void *)(((uint8_t *)t37) + 8);
        gm_l4 = t38;
        void * t39 = gm_l2;
        gm_l5 = t39;
        {
            for (;;) {
                void * t40 = gm_l5;
                uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t40) + 8) + 0));
                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)9ULL));
                if (!t42) {
                    goto gm_lb1;
                }
                void * t43 = GM_LD(void *, ((((uint8_t *)t40) + 8) + 8));
                gm_l6 = t43;
                {
                    void * t44 = gm_l6;
                    gm_l5 = t44;
                }
gm_lb3:;
            }
        }
gm_lb1:;
        gm_l7 = ((uint8_t)0);
        {
            {
                void * t45 = gm_l5;
                uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)t45) + 8) + 0));
                uint8_t t47 = (uint8_t)(t46 == ((uint8_t)12ULL));
                if (!t47) {
                    goto gm_lb5;
                }
                uint8_t t48 = GM_LD(uint8_t, (((((uint8_t *)t45) + 8) + 8) + 0));
                uint8_t t49 = (uint8_t)(t48 == ((uint8_t)0ULL));
                if (!t49) {
                    goto gm_lb5;
                }
                void * t50 = GM_LD(void *, (((((uint8_t *)t45) + 8) + 8) + 8));
                gm_l8 = t50;
                void * t51 = gm_l8;
                {
                    {
                        uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t51) + 8) + 0));
                        uint8_t t53 = (uint8_t)(t52 == ((uint8_t)0ULL));
                        if (!t53) {
                            goto gm_lb7;
                        }
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t51) + 8) + 0));
                        uint8_t t55 = (uint8_t)(t54 == ((uint8_t)1ULL));
                        if (!t55) {
                            goto gm_lb8;
                        }
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb8:;
                    {
                        gm_l15 = ((uint8_t)0);
                        goto gm_lb6;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 432, 37);
                }
gm_lb6:;
                uint8_t t56 = gm_l15;
                if (!t56) {
                    goto gm_lb5;
                }
                gm_l7 = ((uint8_t)1);
                void * t57 = gm_l8;
                gm_l5 = t57;
                goto gm_lb4;
            }
gm_lb5:;
        }
gm_lb4:;
        void * t58 = gm_l4;
        gm_t88rcucg1b7uk t59 = gm_l3;
        uint8_t t60 = gm_f_is_integer_8d4f9ek(t58, GM_CONV(gm_csguankko4lmhd, t59));
        if (t60) {
            gm_l16 = ((uint8_t)1);
        } else {
            void * t61 = gm_l4;
            gm_t88rcucg1b7uk t62 = gm_l3;
            gm_f_kind_jcnt4hm((void *)&gm_l18, t61, GM_CONV(gm_csguankko4lmhd, t62));
            {
                {
                    uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t64 = (uint8_t)(t63 == ((uint8_t)3ULL));
                    if (!t64) {
                        goto gm_lb11;
                    }
                    gm_l17 = ((uint8_t)1);
                    goto gm_lb10;
                }
gm_lb11:;
                {
                    gm_l17 = ((uint8_t)0);
                    goto gm_lb10;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 436, 38);
            }
gm_lb10:;
            uint8_t t65 = gm_l17;
            gm_l16 = t65;
        }
    }
    {
        uint8_t t66 = gm_l16;
        gm_l9 = t66;
        void * t67 = gm_l5;
        {
            {
                uint8_t t68 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                uint8_t t69 = (uint8_t)(t68 == ((uint8_t)0ULL));
                if (!t69) {
                    goto gm_lb14;
                }
                void * t70 = GM_LD(void *, ((((uint8_t *)t67) + 8) + 8));
                gm_l10 = t70;
                {
                    {
                        uint8_t t71 = gm_l9;
                        if (!t71) {
                            goto gm_lb16;
                        }
                        void * t72 = gm_l10;
                        {
                            {
                                uint8_t t73 = (uint8_t)(((((uint8_t *)t72) + 48))[8] != 0);
                                if (t73) {
                                    goto gm_lb18;
                                }
                                gm_l19 = ((uint8_t)1);
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                gm_l19 = ((uint8_t)0);
                                goto gm_lb17;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 438, 37);
                        }
gm_lb17:;
                        uint8_t t74 = gm_l19;
                        if (!t74) {
                            goto gm_lb16;
                        }
                        {
                            void * t75 = gm_l10;
                            memmove(((uint8_t *)&F.l11), ((uint8_t *)t75), 48);
                        }
                        uint8_t t76 = gm_l7;
                        if (t76) {
                            gm_tbil905j7kv47 t77 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l11));
                            gm_f_neg_agd5c5k((void *)&F.l11, (void *)NULL, cx, NULL, &t77);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t78 = gm_l4;
                        gm_t88rcucg1b7uk t79 = gm_l3;
                        uint8_t t80 = gm_f_is_integer_8d4f9ek(t78, GM_CONV(gm_csguankko4lmhd, t79));
                        if (t80) {
                            gm_t88rcucg1b7uk t81 = gm_l3;
                            gm_tbil905j7kv47 t82 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l11));
                            void * t83 = gm_l2;
                            gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t83) + 80));
                            gm_t2utdmquh0c0o t85;
                            GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t85 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t85 + 8), t82);
                            void * t86 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t81, &t85, t84);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t86;
                            goto gm_fret;
                        }
                        {
                            void * t87 = gm_l0;
                            gm_t5sshbe29di0m t88;
                            gm_f_from_int_ofjuoqh((void *)&t88, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l11)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t89 = gm_l3;
                            void * t90 = gm_l2;
                            gm_tl874t2atnlh3 t91 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t90) + 80));
                            void * t92 = gm_f_float_value_cr4h9gi((void *)NULL, cx, NULL, t87, &t88, t89, t91);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t92;
                            goto gm_fret;
                        }
                    }
gm_lb16:;
                }
gm_lb15:;
                goto gm_lb13;
            }
gm_lb14:;
            {
                uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                uint8_t t94 = (uint8_t)(t93 == ((uint8_t)1ULL));
                if (!t94) {
                    goto gm_lb20;
                }
                void * t95 = GM_LD(void *, ((((uint8_t *)t67) + 8) + 8));
                gm_l12 = t95;
                {
                    {
                        {
                            void * t96 = gm_l4;
                            gm_t88rcucg1b7uk t97 = gm_l3;
                            gm_f_kind_jcnt4hm((void *)&gm_l21, t96, GM_CONV(gm_csguankko4lmhd, t97));
                        }
                        {
                            {
                                uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                uint8_t t99 = (uint8_t)(t98 == ((uint8_t)3ULL));
                                if (!t99) {
                                    goto gm_lb24;
                                }
                                gm_l20 = ((uint8_t)1);
                                goto gm_lb23;
                            }
gm_lb24:;
                            {
                                gm_l20 = ((uint8_t)0);
                                goto gm_lb23;
                            }
gm_lb25:;
                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 444, 27);
                        }
gm_lb23:;
                        uint8_t t100 = gm_l20;
                        if (!t100) {
                            goto gm_lb22;
                        }
                        void * t101 = gm_l12;
                        {
                            {
                                uint8_t t102 = (uint8_t)(((((uint8_t *)t101) + 96))[1] != 0);
                                if (t102) {
                                    goto gm_lb27;
                                }
                                gm_l22 = ((uint8_t)1);
                                goto gm_lb26;
                            }
gm_lb27:;
                            {
                                gm_l22 = ((uint8_t)0);
                                goto gm_lb26;
                            }
gm_lb28:;
                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 444, 57);
                        }
gm_lb26:;
                        uint8_t t103 = gm_l22;
                        if (!t103) {
                            goto gm_lb22;
                        }
                        {
                            void * t104 = gm_l12;
                            memmove(((uint8_t *)&F.l13), ((uint8_t *)t104), 96);
                        }
                        uint8_t t105 = gm_l7;
                        if (t105) {
                            {
                                uint8_t t106 = gm_f_is_zero_5aept6u(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l13)));
                                if (t106) {
                                    void * t107 = gm_l0;
                                    void * t108 = GM_LD(void *, (((uint8_t *)t107) + 384));
                                    uint64_t t109 = gm_l1;
                                    void * t110 = gm_l2;
                                    gm_t88rcucg1b7uk t111 = gm_l3;
                                    uint8_t t112 = gm_f_default_const_k60bpu4((void *)NULL, cx, NULL, t108, t109, t110, t111);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t113 = (uint8_t)!t112;
                                    if (t113) {
                                        void * t114 = gm_l0;
                                        void * t115 = GM_LD(void *, (((uint8_t *)t114) + 384));
                                        void * t116 = gm_l2;
                                        gm_tl874t2atnlh3 t117 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t116) + 80));
                                        void * t118 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t115, t117);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t118;
                                        goto gm_fret;
                                    }
                                    {
                                        gm_t88rcucg1b7uk t119 = gm_l3;
                                        gm_b16_8 t120;
                                        GM_ST(void *, (uint8_t *)&t120, (void *)(gm_sna4vk4o059d0));
                                        GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(9));
                                        void * t121 = gm_l2;
                                        gm_tl874t2atnlh3 t122 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t121) + 80));
                                        gm_t08olq97rscn3 t123;
                                        GM_ST(uint32_t, (uint8_t *)&t123 + 28, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t123 + 0), t120);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t123 + 16), t122);
                                        void * t124 = gm_l2;
                                        gm_tl874t2atnlh3 t125 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t124) + 80));
                                        gm_t2utdmquh0c0o t126;
                                        GM_ST(uint8_t, (uint8_t *)&t126 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t126 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t126 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t126 + 40, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t126 + 48, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t126 + 56, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)14ULL));
                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t126 + 8), t123);
                                        void * t127 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t119, &t126, t125);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t127;
                                        goto gm_fret;
                                    }
                                }
                            }
                            {
                                gm_t5sshbe29di0m t128 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l13));
                                gm_f_neg_0u9uqg6((void *)&F.l13, (void *)NULL, cx, NULL, &t128);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        {
                            void * t129 = gm_l0;
                            gm_t88rcucg1b7uk t130 = gm_l3;
                            void * t131 = gm_l2;
                            gm_tl874t2atnlh3 t132 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t131) + 80));
                            void * t133 = gm_f_float_value_cr4h9gi((void *)NULL, cx, NULL, t129, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l13)), t130, t132);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t133;
                            goto gm_fret;
                        }
                    }
gm_lb22:;
                }
gm_lb21:;
                goto gm_lb13;
            }
gm_lb20:;
            {
                uint8_t t134 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                uint8_t t135 = (uint8_t)(t134 == ((uint8_t)3ULL));
                if (!t135) {
                    goto gm_lb29;
                }
                uint8_t t136 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 8));
                gm_l14 = t136;
                {
                    void * t137 = gm_l4;
                    gm_t88rcucg1b7uk t138 = gm_l3;
                    gm_tlehlk3mrhb8h t139;
                    gm_f_kind_jcnt4hm((void *)&t139, t137, GM_CONV(gm_csguankko4lmhd, t138));
                    uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&t139) + 0));
                    uint8_t t141 = (uint8_t)((t140 == ((uint8_t)4ULL)));
                    gm_tlehlk3mrhb8h t142;
                    memset(&t142, 0, sizeof t142);
                    GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)4ULL));
                    if (t141) {
                        gm_t88rcucg1b7uk t143 = gm_l3;
                        uint8_t t144 = gm_l14;
                        void * t145 = gm_l2;
                        gm_tl874t2atnlh3 t146 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t145) + 80));
                        gm_t2utdmquh0c0o t147;
                        memset(&t147, 0, sizeof t147);
                        GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)3ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t147 + 8), t144);
                        void * t148 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t143, &t147, t146);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t148;
                        goto gm_fret;
                    }
                }
                goto gm_lb13;
            }
gm_lb29:;
            {
                uint8_t t149 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                uint8_t t150 = (uint8_t)(t149 == ((uint8_t)4ULL));
                if (!t150) {
                    goto gm_lb30;
                }
                void * t151 = gm_l4;
                gm_t88rcucg1b7uk t152 = gm_l3;
                gm_f_kind_jcnt4hm((void *)&gm_l24, t151, GM_CONV(gm_csguankko4lmhd, t152));
                {
                    {
                        uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                        uint8_t t154 = (uint8_t)(t153 == ((uint8_t)13ULL));
                        if (!t154) {
                            goto gm_lb32;
                        }
                        gm_l23 = ((uint8_t)1);
                        goto gm_lb31;
                    }
gm_lb32:;
                    {
                        gm_l23 = ((uint8_t)0);
                        goto gm_lb31;
                    }
gm_lb33:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 456, 21);
                }
gm_lb31:;
                uint8_t t155 = gm_l23;
                if (t155) {
                    gm_t88rcucg1b7uk t156 = gm_l3;
                    void * t157 = gm_l2;
                    gm_tl874t2atnlh3 t158 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t157) + 80));
                    gm_t2utdmquh0c0o t159;
                    memset(&t159, 0, sizeof t159);
                    GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)6ULL));
                    void * t160 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t156, &t159, t158);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t160;
                    goto gm_fret;
                }
                goto gm_lb13;
            }
gm_lb30:;
            {
                goto gm_lb13;
            }
gm_lb34:;
            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 437, 5);
        }
gm_lb13:;
    }
    {
        void * t161 = gm_l0;
        void * t162 = GM_LD(void *, (((uint8_t *)t161) + 384));
        uint64_t t163 = gm_l1;
        void * t164 = gm_l2;
        gm_t88rcucg1b7uk t165 = gm_l3;
        uint8_t t166 = gm_f_default_const_k60bpu4((void *)NULL, cx, NULL, t162, t163, t164, t165);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t167 = (uint8_t)!t166;
        if (t167) {
            void * t168 = gm_l0;
            void * t169 = GM_LD(void *, (((uint8_t *)t168) + 384));
            void * t170 = gm_l2;
            gm_tl874t2atnlh3 t171 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t170) + 80));
            void * t172 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t169, t171);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t172;
            goto gm_fret;
        }
        gm_t88rcucg1b7uk t173 = gm_l3;
        gm_b16_8 t174;
        GM_ST(void *, (uint8_t *)&t174, (void *)(gm_sna4vk4o059d0));
        GM_ST(uintptr_t, (uint8_t *)&t174 + 8, (uintptr_t)(9));
        void * t175 = gm_l2;
        gm_tl874t2atnlh3 t176 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t175) + 80));
        gm_t08olq97rscn3 t177;
        GM_ST(uint32_t, (uint8_t *)&t177 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t177 + 0), t174);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t177 + 16), t176);
        void * t178 = gm_l2;
        gm_tl874t2atnlh3 t179 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t178) + 80));
        gm_t2utdmquh0c0o t180;
        GM_ST(uint8_t, (uint8_t *)&t180 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t180 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t180 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t180 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t180 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t180 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t180 + 0), ((uint8_t)14ULL));
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t180 + 8), t177);
        void * t181 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t173, &t180, t179);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t181;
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
__attribute__((aligned(4))) void * gm_f_default_value_lo723gi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_default_value_lo723gi F;
    void * gm_l0; /* cx */
    uint64_t gm_l1; /* module */
    void * gm_l2; /* d */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    void * gm_l4; /* tys */
    void * gm_l5; /* e */
    void * gm_l6; /* inner */
    uint8_t gm_l7; /* negative */
    void * gm_l8; /* x */
    uint8_t gm_l9; /* numeric */
    void * gm_l10; /* lit */
    void * gm_l12; /* lit */
    uint8_t gm_l14; /* b */
    GM_STACK_CHECK(&F, 1789u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_tlehlk3mrhb8h gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_tlehlk3mrhb8h gm_l21;
    uint8_t gm_l22;
    uint8_t gm_l23;
    gm_tlehlk3mrhb8h gm_l24;
    {
        void * t36 = gm_l0;
        void * t37 = GM_LD(void *, (((uint8_t *)t36) + 384));
        void * t38 = (void *)(((uint8_t *)t37) + 8);
        gm_l4 = t38;
        void * t39 = gm_l2;
        gm_l5 = t39;
        {
            for (;;) {
                void * t40 = gm_l5;
                uint8_t t41 = GM_LD(uint8_t, ((((uint8_t *)t40) + 8) + 0));
                uint8_t t42 = (uint8_t)(t41 == ((uint8_t)9ULL));
                if (!t42) {
                    goto gm_lb1;
                }
                void * t43 = GM_LD(void *, ((((uint8_t *)t40) + 8) + 8));
                gm_l6 = t43;
                {
                    void * t44 = gm_l6;
                    gm_l5 = t44;
                }
gm_lb3:;
            }
        }
gm_lb1:;
        gm_l7 = ((uint8_t)0);
        {
            {
                void * t45 = gm_l5;
                uint8_t t46 = GM_LD(uint8_t, ((((uint8_t *)t45) + 8) + 0));
                uint8_t t47 = (uint8_t)(t46 == ((uint8_t)12ULL));
                if (!t47) {
                    goto gm_lb5;
                }
                uint8_t t48 = GM_LD(uint8_t, (((((uint8_t *)t45) + 8) + 8) + 0));
                uint8_t t49 = (uint8_t)(t48 == ((uint8_t)0ULL));
                if (!t49) {
                    goto gm_lb5;
                }
                void * t50 = GM_LD(void *, (((((uint8_t *)t45) + 8) + 8) + 8));
                gm_l8 = t50;
                void * t51 = gm_l8;
                {
                    {
                        uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t51) + 8) + 0));
                        uint8_t t53 = (uint8_t)(t52 == ((uint8_t)0ULL));
                        if (!t53) {
                            goto gm_lb7;
                        }
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        uint8_t t54 = GM_LD(uint8_t, ((((uint8_t *)t51) + 8) + 0));
                        uint8_t t55 = (uint8_t)(t54 == ((uint8_t)1ULL));
                        if (!t55) {
                            goto gm_lb8;
                        }
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb8:;
                    {
                        gm_l15 = ((uint8_t)0);
                        goto gm_lb6;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 432, 37);
                }
gm_lb6:;
                uint8_t t56 = gm_l15;
                if (!t56) {
                    goto gm_lb5;
                }
                gm_l7 = ((uint8_t)1);
                void * t57 = gm_l8;
                gm_l5 = t57;
                goto gm_lb4;
            }
gm_lb5:;
        }
gm_lb4:;
        void * t58 = gm_l4;
        gm_t88rcucg1b7uk t59 = gm_l3;
        uint8_t t60 = gm_f_is_integer_8d4f9ek(t58, GM_CONV(gm_csguankko4lmhd, t59));
        if (t60) {
            gm_l16 = ((uint8_t)1);
        } else {
            void * t61 = gm_l4;
            gm_t88rcucg1b7uk t62 = gm_l3;
            gm_f_kind_jcnt4hm((void *)&gm_l18, t61, GM_CONV(gm_csguankko4lmhd, t62));
            {
                {
                    uint8_t t63 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 0));
                    uint8_t t64 = (uint8_t)(t63 == ((uint8_t)3ULL));
                    if (!t64) {
                        goto gm_lb11;
                    }
                    gm_l17 = ((uint8_t)1);
                    goto gm_lb10;
                }
gm_lb11:;
                {
                    gm_l17 = ((uint8_t)0);
                    goto gm_lb10;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 436, 38);
            }
gm_lb10:;
            uint8_t t65 = gm_l17;
            gm_l16 = t65;
        }
    }
    {
        uint8_t t66 = gm_l16;
        gm_l9 = t66;
        void * t67 = gm_l5;
        {
            {
                uint8_t t68 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                uint8_t t69 = (uint8_t)(t68 == ((uint8_t)0ULL));
                if (!t69) {
                    goto gm_lb14;
                }
                void * t70 = GM_LD(void *, ((((uint8_t *)t67) + 8) + 8));
                gm_l10 = t70;
                {
                    {
                        uint8_t t71 = gm_l9;
                        if (!t71) {
                            goto gm_lb16;
                        }
                        void * t72 = gm_l10;
                        {
                            {
                                uint8_t t73 = (uint8_t)(((((uint8_t *)t72) + 48))[8] != 0);
                                if (t73) {
                                    goto gm_lb18;
                                }
                                gm_l19 = ((uint8_t)1);
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                gm_l19 = ((uint8_t)0);
                                goto gm_lb17;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 438, 37);
                        }
gm_lb17:;
                        uint8_t t74 = gm_l19;
                        if (!t74) {
                            goto gm_lb16;
                        }
                        {
                            void * t75 = gm_l10;
                            memmove(((uint8_t *)&F.l11), ((uint8_t *)t75), 48);
                        }
                        uint8_t t76 = gm_l7;
                        if (t76) {
                            gm_tbil905j7kv47 t77 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l11));
                            gm_f_neg_agd5c5k_sso7d0d((void *)&F.l11, (void *)NULL, cx, NULL, &t77);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t78 = gm_l4;
                        gm_t88rcucg1b7uk t79 = gm_l3;
                        uint8_t t80 = gm_f_is_integer_8d4f9ek(t78, GM_CONV(gm_csguankko4lmhd, t79));
                        if (t80) {
                            gm_t88rcucg1b7uk t81 = gm_l3;
                            gm_tbil905j7kv47 t82 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l11));
                            void * t83 = gm_l2;
                            gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t83) + 80));
                            gm_t2utdmquh0c0o t85;
                            GM_ST(uint8_t, (uint8_t *)&t85 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t85 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t85 + 56, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t85 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t85 + 8), t82);
                            void * t86 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t81, &t85, t84);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t86;
                            goto gm_fret;
                        }
                        {
                            void * t87 = gm_l0;
                            gm_t5sshbe29di0m t88;
                            gm_f_from_int_ofjuoqh_sso7d0d((void *)&t88, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l11)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            gm_t88rcucg1b7uk t89 = gm_l3;
                            void * t90 = gm_l2;
                            gm_tl874t2atnlh3 t91 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t90) + 80));
                            void * t92 = gm_f_float_value_cr4h9gi_sso7d0d((void *)NULL, cx, NULL, t87, &t88, t89, t91);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t92;
                            goto gm_fret;
                        }
                    }
gm_lb16:;
                }
gm_lb15:;
                goto gm_lb13;
            }
gm_lb14:;
            {
                uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                uint8_t t94 = (uint8_t)(t93 == ((uint8_t)1ULL));
                if (!t94) {
                    goto gm_lb20;
                }
                void * t95 = GM_LD(void *, ((((uint8_t *)t67) + 8) + 8));
                gm_l12 = t95;
                {
                    {
                        {
                            void * t96 = gm_l4;
                            gm_t88rcucg1b7uk t97 = gm_l3;
                            gm_f_kind_jcnt4hm((void *)&gm_l21, t96, GM_CONV(gm_csguankko4lmhd, t97));
                        }
                        {
                            {
                                uint8_t t98 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                uint8_t t99 = (uint8_t)(t98 == ((uint8_t)3ULL));
                                if (!t99) {
                                    goto gm_lb24;
                                }
                                gm_l20 = ((uint8_t)1);
                                goto gm_lb23;
                            }
gm_lb24:;
                            {
                                gm_l20 = ((uint8_t)0);
                                goto gm_lb23;
                            }
gm_lb25:;
                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 444, 27);
                        }
gm_lb23:;
                        uint8_t t100 = gm_l20;
                        if (!t100) {
                            goto gm_lb22;
                        }
                        void * t101 = gm_l12;
                        {
                            {
                                uint8_t t102 = (uint8_t)(((((uint8_t *)t101) + 96))[1] != 0);
                                if (t102) {
                                    goto gm_lb27;
                                }
                                gm_l22 = ((uint8_t)1);
                                goto gm_lb26;
                            }
gm_lb27:;
                            {
                                gm_l22 = ((uint8_t)0);
                                goto gm_lb26;
                            }
gm_lb28:;
                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 444, 57);
                        }
gm_lb26:;
                        uint8_t t103 = gm_l22;
                        if (!t103) {
                            goto gm_lb22;
                        }
                        {
                            void * t104 = gm_l12;
                            memmove(((uint8_t *)&F.l13), ((uint8_t *)t104), 96);
                        }
                        uint8_t t105 = gm_l7;
                        if (t105) {
                            {
                                uint8_t t106 = gm_f_is_zero_5aept6u(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l13)));
                                if (t106) {
                                    void * t107 = gm_l0;
                                    void * t108 = GM_LD(void *, (((uint8_t *)t107) + 384));
                                    uint64_t t109 = gm_l1;
                                    void * t110 = gm_l2;
                                    gm_t88rcucg1b7uk t111 = gm_l3;
                                    uint8_t t112 = gm_f_default_const_k60bpu4_sso7d0d((void *)NULL, cx, NULL, t108, t109, t110, t111);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t113 = (uint8_t)!t112;
                                    if (t113) {
                                        void * t114 = gm_l0;
                                        void * t115 = GM_LD(void *, (((uint8_t *)t114) + 384));
                                        void * t116 = gm_l2;
                                        gm_tl874t2atnlh3 t117 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t116) + 80));
                                        void * t118 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t115, t117);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t118;
                                        goto gm_fret;
                                    }
                                    {
                                        gm_t88rcucg1b7uk t119 = gm_l3;
                                        gm_b16_8 t120;
                                        GM_ST(void *, (uint8_t *)&t120, (void *)(gm_sna4vk4o059d0));
                                        GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(9));
                                        void * t121 = gm_l2;
                                        gm_tl874t2atnlh3 t122 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t121) + 80));
                                        gm_t08olq97rscn3 t123;
                                        GM_ST(uint32_t, (uint8_t *)&t123 + 28, 0);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t123 + 0), t120);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t123 + 16), t122);
                                        void * t124 = gm_l2;
                                        gm_tl874t2atnlh3 t125 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t124) + 80));
                                        gm_t2utdmquh0c0o t126;
                                        GM_ST(uint8_t, (uint8_t *)&t126 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t126 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t126 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t126 + 40, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t126 + 48, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t126 + 56, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t126 + 0), ((uint8_t)14ULL));
                                        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t126 + 8), t123);
                                        void * t127 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t119, &t126, t125);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        F.ret = t127;
                                        goto gm_fret;
                                    }
                                }
                            }
                            {
                                gm_t5sshbe29di0m t128 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l13));
                                gm_f_neg_0u9uqg6_sso7d0d((void *)&F.l13, (void *)NULL, cx, NULL, &t128);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                        }
                        {
                            void * t129 = gm_l0;
                            gm_t88rcucg1b7uk t130 = gm_l3;
                            void * t131 = gm_l2;
                            gm_tl874t2atnlh3 t132 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t131) + 80));
                            void * t133 = gm_f_float_value_cr4h9gi_sso7d0d((void *)NULL, cx, NULL, t129, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l13)), t130, t132);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.ret = t133;
                            goto gm_fret;
                        }
                    }
gm_lb22:;
                }
gm_lb21:;
                goto gm_lb13;
            }
gm_lb20:;
            {
                uint8_t t134 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                uint8_t t135 = (uint8_t)(t134 == ((uint8_t)3ULL));
                if (!t135) {
                    goto gm_lb29;
                }
                uint8_t t136 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 8));
                gm_l14 = t136;
                {
                    void * t137 = gm_l4;
                    gm_t88rcucg1b7uk t138 = gm_l3;
                    gm_tlehlk3mrhb8h t139;
                    gm_f_kind_jcnt4hm((void *)&t139, t137, GM_CONV(gm_csguankko4lmhd, t138));
                    uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&t139) + 0));
                    uint8_t t141 = (uint8_t)((t140 == ((uint8_t)4ULL)));
                    gm_tlehlk3mrhb8h t142;
                    memset(&t142, 0, sizeof t142);
                    GM_ST(uint8_t, ((uint8_t *)&t142 + 0), ((uint8_t)4ULL));
                    if (t141) {
                        gm_t88rcucg1b7uk t143 = gm_l3;
                        uint8_t t144 = gm_l14;
                        void * t145 = gm_l2;
                        gm_tl874t2atnlh3 t146 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t145) + 80));
                        gm_t2utdmquh0c0o t147;
                        memset(&t147, 0, sizeof t147);
                        GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)3ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t147 + 8), t144);
                        void * t148 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t143, &t147, t146);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t148;
                        goto gm_fret;
                    }
                }
                goto gm_lb13;
            }
gm_lb29:;
            {
                uint8_t t149 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                uint8_t t150 = (uint8_t)(t149 == ((uint8_t)4ULL));
                if (!t150) {
                    goto gm_lb30;
                }
                void * t151 = gm_l4;
                gm_t88rcucg1b7uk t152 = gm_l3;
                gm_f_kind_jcnt4hm((void *)&gm_l24, t151, GM_CONV(gm_csguankko4lmhd, t152));
                {
                    {
                        uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 0));
                        uint8_t t154 = (uint8_t)(t153 == ((uint8_t)13ULL));
                        if (!t154) {
                            goto gm_lb32;
                        }
                        gm_l23 = ((uint8_t)1);
                        goto gm_lb31;
                    }
gm_lb32:;
                    {
                        gm_l23 = ((uint8_t)0);
                        goto gm_lb31;
                    }
gm_lb33:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 456, 21);
                }
gm_lb31:;
                uint8_t t155 = gm_l23;
                if (t155) {
                    gm_t88rcucg1b7uk t156 = gm_l3;
                    void * t157 = gm_l2;
                    gm_tl874t2atnlh3 t158 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t157) + 80));
                    gm_t2utdmquh0c0o t159;
                    memset(&t159, 0, sizeof t159);
                    GM_ST(uint8_t, ((uint8_t *)&t159 + 0), ((uint8_t)6ULL));
                    void * t160 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t156, &t159, t158);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    F.ret = t160;
                    goto gm_fret;
                }
                goto gm_lb13;
            }
gm_lb30:;
            {
                goto gm_lb13;
            }
gm_lb34:;
            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 437, 5);
        }
gm_lb13:;
    }
    {
        void * t161 = gm_l0;
        void * t162 = GM_LD(void *, (((uint8_t *)t161) + 384));
        uint64_t t163 = gm_l1;
        void * t164 = gm_l2;
        gm_t88rcucg1b7uk t165 = gm_l3;
        uint8_t t166 = gm_f_default_const_k60bpu4_sso7d0d((void *)NULL, cx, NULL, t162, t163, t164, t165);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t167 = (uint8_t)!t166;
        if (t167) {
            void * t168 = gm_l0;
            void * t169 = GM_LD(void *, (((uint8_t *)t168) + 384));
            void * t170 = gm_l2;
            gm_tl874t2atnlh3 t171 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t170) + 80));
            void * t172 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t169, t171);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t172;
            goto gm_fret;
        }
        gm_t88rcucg1b7uk t173 = gm_l3;
        gm_b16_8 t174;
        GM_ST(void *, (uint8_t *)&t174, (void *)(gm_sna4vk4o059d0));
        GM_ST(uintptr_t, (uint8_t *)&t174 + 8, (uintptr_t)(9));
        void * t175 = gm_l2;
        gm_tl874t2atnlh3 t176 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t175) + 80));
        gm_t08olq97rscn3 t177;
        GM_ST(uint32_t, (uint8_t *)&t177 + 28, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t177 + 0), t174);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t177 + 16), t176);
        void * t178 = gm_l2;
        gm_tl874t2atnlh3 t179 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t178) + 80));
        gm_t2utdmquh0c0o t180;
        GM_ST(uint8_t, (uint8_t *)&t180 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t180 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t180 + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&t180 + 40, 0);
        GM_ST(uint64_t, (uint8_t *)&t180 + 48, 0);
        GM_ST(uint64_t, (uint8_t *)&t180 + 56, 0);
        GM_ST(uint8_t, ((uint8_t *)&t180 + 0), ((uint8_t)14ULL));
        GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t180 + 8), t177);
        void * t181 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t173, &t180, t179);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t181;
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
__attribute__((aligned(4))) void * gm_f_field_default_4ssmakm(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_field_default_4ssmakm F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* id */
    uint64_t gm_l2; /* i */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    void * gm_l4; /* s */
    gm_b16_8 gm_l5; /* defaults */
    void * gm_l6; /* d */
    uint64_t gm_l7; /* module */
    uint32_t gm_l8; /* tid */
    gm_t88rcucg1b7uk gm_l10; /* decl_ty */
    void * gm_l11; /* ex */
    GM_STACK_CHECK(&F, 681u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l12;
    void * gm_l13;
    void * gm_l14;
    uint8_t gm_l15;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, (((uint8_t *)t6) + 384));
    gm_l4 = t7;
    void * t8 = gm_l4;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 1184));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 1184) + 8));
    uint32_t t11 = gm_l1;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_src7nt72u848oha, 352, 17);
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((((uint8_t *)t9) + (uintptr_t)t11 * 208) + 80));
    gm_l5 = t12;
    uint64_t t13 = gm_l2;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint8_t t15 = (t13 >= t14);
    if (t15) {
        gm_l12 = ((uint8_t)1);
    } else {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t18 = gm_l2;
        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
        uint8_t t20 = (uint8_t)!t19;
        gm_l12 = t20;
    }
    uint8_t t21 = gm_l12;
    if (t21) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t22 = gm_l4;
    uint32_t t23 = gm_l1;
    uint64_t t24 = gm_l2;
    void * t25 = gm_f_field_default_expr_tqfuiff(t22, t23, t24);
    gm_l13 = t25;
    uint8_t t26 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l13)) != 0);
    if (t26) {
        void * t27 = GM_LD(void *, ((uint8_t *)&gm_l13));
        gm_l6 = t27;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t28 = gm_l4;
    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 1184));
    uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 1184) + 8));
    uint32_t t31 = gm_l1;
    if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_src7nt72u848oha, 355, 15);
    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t29) + (uintptr_t)t31 * 208) + 16));
    gm_l7 = t32;
    void * t33 = gm_l4;
    void * t34 = (void *)(((uint8_t *)t33) + 8);
    uint32_t t35 = gm_l1;
    uint32_t t36 = gm_f_template_9o92cvv(t34, t35);
    gm_l8 = t36;
    {
        {
            uint32_t t37 = gm_l8;
            uint32_t t38 = gm_l1;
            uint8_t t39 = (!(t37 == t38));
            if (!t39) {
                goto gm_lb2;
            }
            void * t40 = gm_l6;
            uint8_t t41 = gm_f_literal_default_b5porrp(t40);
            uint8_t t42 = (uint8_t)!t41;
            if (!t42) {
                goto gm_lb2;
            }
            {
                {
                    void * t43 = gm_l4;
                    void * t44 = GM_LD(void *, (((uint8_t *)t43) + 1184));
                    uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t43) + 1184) + 8));
                    uint32_t t46 = gm_l8;
                    if ((uintptr_t)t46 >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)t46, t45, gm_src7nt72u848oha, 360, 24);
                    uint8_t t47 = GM_LD(uint8_t, (((((uint8_t *)t44) + (uintptr_t)t46 * 208) + 24) + 0));
                    uint8_t t48 = (uint8_t)(t47 == ((uint8_t)0ULL));
                    if (!t48) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&F.l9), (((((uint8_t *)t44) + (uintptr_t)t46 * 208) + 24) + 8), 48);
                    uint64_t t49 = gm_l2;
                    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                    uint8_t t51 = (t49 >= t50);
                    if (t51) {
                        void * t52 = gm_l4;
                        void * t53 = gm_l6;
                        gm_tl874t2atnlh3 t54 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t53) + 80));
                        void * t55 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t52, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t55;
                        goto gm_fret;
                    }
                    void * t56 = GM_LD(void *, ((uint8_t *)&F.l9));
                    uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                    uint64_t t58 = gm_l2;
                    gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 16));
                    gm_l10 = t59;
                    void * t60 = gm_l4;
                    uint32_t t61 = gm_l8;
                    uint64_t t62 = gm_l7;
                    void * t63 = gm_l6;
                    gm_t88rcucg1b7uk t64 = gm_l10;
                    void * t65 = gm_f_generic_default_q9pl1b6((void *)NULL, cx, NULL, t60, t61, t62, t63, t64);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t65;
                    uint8_t t66 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                    if (t66) {
                        void * t67 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        gm_l11 = t67;
                    } else {
                        void * t68 = gm_l4;
                        void * t69 = gm_l6;
                        gm_tl874t2atnlh3 t70 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t69) + 80));
                        void * t71 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t68, t70);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t71;
                        goto gm_fret;
                    }
                    void * t72 = gm_l4;
                    void * t73 = gm_l11;
                    uint8_t t74 = gm_f_names_params_oiufeim(t72, t73);
                    if (t74) {
                        gm_l15 = ((uint8_t)1);
                    } else {
                        void * t75 = gm_l4;
                        void * t76 = (void *)(((uint8_t *)t75) + 8);
                        gm_t88rcucg1b7uk t77 = gm_l10;
                        uint8_t t78 = gm_f_has_param_u9t0efs(t76, GM_CONV(gm_csguankko4lmhd, t77));
                        gm_l15 = t78;
                    }
                    uint8_t t79 = gm_l15;
                    if (t79) {
                        void * t80 = gm_l0;
                        uint32_t t81 = gm_l1;
                        uint32_t t82 = gm_l8;
                        void * t83 = gm_l6;
                        void * t84 = gm_l11;
                        void * t85 = gm_f_instance_default_1g2i0um((void *)NULL, cx, NULL, t80, t81, t82, t83, t84);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t85;
                        goto gm_fret;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                void * t86 = gm_l4;
                void * t87 = gm_l6;
                gm_tl874t2atnlh3 t88 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t87) + 80));
                void * t89 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t86, t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t89;
                goto gm_fret;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t90 = gm_l0;
    uint64_t t91 = gm_l7;
    void * t92 = gm_l6;
    gm_t88rcucg1b7uk t93 = gm_l3;
    void * t94 = gm_f_default_value_lo723gi((void *)NULL, cx, NULL, t90, t91, t92, t93);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t94;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_field_default_4ssmakm_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint64_t a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_field_default_4ssmakm F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* id */
    uint64_t gm_l2; /* i */
    gm_t88rcucg1b7uk gm_l3; /* ty */
    void * gm_l4; /* s */
    gm_b16_8 gm_l5; /* defaults */
    void * gm_l6; /* d */
    uint64_t gm_l7; /* module */
    uint32_t gm_l8; /* tid */
    gm_t88rcucg1b7uk gm_l10; /* decl_ty */
    void * gm_l11; /* ex */
    GM_STACK_CHECK(&F, 681u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    uint8_t gm_l12;
    void * gm_l13;
    void * gm_l14;
    uint8_t gm_l15;
    void * t6 = gm_l0;
    void * t7 = GM_LD(void *, (((uint8_t *)t6) + 384));
    gm_l4 = t7;
    void * t8 = gm_l4;
    void * t9 = GM_LD(void *, (((uint8_t *)t8) + 1184));
    uint64_t t10 = GM_LD(uint64_t, ((((uint8_t *)t8) + 1184) + 8));
    uint32_t t11 = gm_l1;
    if ((uintptr_t)t11 >= (uintptr_t)(t10)) gm_trap_index((uintptr_t)t11, t10, gm_src7nt72u848oha, 352, 17);
    gm_b16_8 t12 = GM_LD(gm_b16_8, ((((uint8_t *)t9) + (uintptr_t)t11 * 208) + 80));
    gm_l5 = t12;
    uint64_t t13 = gm_l2;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
    uint8_t t15 = (t13 >= t14);
    if (t15) {
        gm_l12 = ((uint8_t)1);
    } else {
        void * t16 = GM_LD(void *, ((uint8_t *)&gm_l5));
        uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
        uint64_t t18 = gm_l2;
        uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + (uintptr_t)t18 * 1));
        uint8_t t20 = (uint8_t)!t19;
        gm_l12 = t20;
    }
    uint8_t t21 = gm_l12;
    if (t21) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t22 = gm_l4;
    uint32_t t23 = gm_l1;
    uint64_t t24 = gm_l2;
    void * t25 = gm_f_field_default_expr_tqfuiff(t22, t23, t24);
    gm_l13 = t25;
    uint8_t t26 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l13)) != 0);
    if (t26) {
        void * t27 = GM_LD(void *, ((uint8_t *)&gm_l13));
        gm_l6 = t27;
    } else {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    void * t28 = gm_l4;
    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 1184));
    uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 1184) + 8));
    uint32_t t31 = gm_l1;
    if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_src7nt72u848oha, 355, 15);
    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t29) + (uintptr_t)t31 * 208) + 16));
    gm_l7 = t32;
    void * t33 = gm_l4;
    void * t34 = (void *)(((uint8_t *)t33) + 8);
    uint32_t t35 = gm_l1;
    uint32_t t36 = gm_f_template_9o92cvv(t34, t35);
    gm_l8 = t36;
    {
        {
            uint32_t t37 = gm_l8;
            uint32_t t38 = gm_l1;
            uint8_t t39 = (!(t37 == t38));
            if (!t39) {
                goto gm_lb2;
            }
            void * t40 = gm_l6;
            uint8_t t41 = gm_f_literal_default_b5porrp(t40);
            uint8_t t42 = (uint8_t)!t41;
            if (!t42) {
                goto gm_lb2;
            }
            {
                {
                    void * t43 = gm_l4;
                    void * t44 = GM_LD(void *, (((uint8_t *)t43) + 1184));
                    uint64_t t45 = GM_LD(uint64_t, ((((uint8_t *)t43) + 1184) + 8));
                    uint32_t t46 = gm_l8;
                    if ((uintptr_t)t46 >= (uintptr_t)(t45)) gm_trap_index((uintptr_t)t46, t45, gm_src7nt72u848oha, 360, 24);
                    uint8_t t47 = GM_LD(uint8_t, (((((uint8_t *)t44) + (uintptr_t)t46 * 208) + 24) + 0));
                    uint8_t t48 = (uint8_t)(t47 == ((uint8_t)0ULL));
                    if (!t48) {
                        goto gm_lb4;
                    }
                    memmove(((uint8_t *)&F.l9), (((((uint8_t *)t44) + (uintptr_t)t46 * 208) + 24) + 8), 48);
                    uint64_t t49 = gm_l2;
                    uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                    uint8_t t51 = (t49 >= t50);
                    if (t51) {
                        void * t52 = gm_l4;
                        void * t53 = gm_l6;
                        gm_tl874t2atnlh3 t54 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t53) + 80));
                        void * t55 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t52, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t55;
                        goto gm_fret;
                    }
                    void * t56 = GM_LD(void *, ((uint8_t *)&F.l9));
                    uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&F.l9) + 8));
                    uint64_t t58 = gm_l2;
                    gm_t88rcucg1b7uk t59 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t56) + (uintptr_t)t58 * 40) + 16));
                    gm_l10 = t59;
                    void * t60 = gm_l4;
                    uint32_t t61 = gm_l8;
                    uint64_t t62 = gm_l7;
                    void * t63 = gm_l6;
                    gm_t88rcucg1b7uk t64 = gm_l10;
                    void * t65 = gm_f_generic_default_q9pl1b6_sso7d0d((void *)NULL, cx, NULL, t60, t61, t62, t63, t64);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l14 = t65;
                    uint8_t t66 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l14)) != 0);
                    if (t66) {
                        void * t67 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        gm_l11 = t67;
                    } else {
                        void * t68 = gm_l4;
                        void * t69 = gm_l6;
                        gm_tl874t2atnlh3 t70 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t69) + 80));
                        void * t71 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t68, t70);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t71;
                        goto gm_fret;
                    }
                    void * t72 = gm_l4;
                    void * t73 = gm_l11;
                    uint8_t t74 = gm_f_names_params_oiufeim(t72, t73);
                    if (t74) {
                        gm_l15 = ((uint8_t)1);
                    } else {
                        void * t75 = gm_l4;
                        void * t76 = (void *)(((uint8_t *)t75) + 8);
                        gm_t88rcucg1b7uk t77 = gm_l10;
                        uint8_t t78 = gm_f_has_param_u9t0efs(t76, GM_CONV(gm_csguankko4lmhd, t77));
                        gm_l15 = t78;
                    }
                    uint8_t t79 = gm_l15;
                    if (t79) {
                        void * t80 = gm_l0;
                        uint32_t t81 = gm_l1;
                        uint32_t t82 = gm_l8;
                        void * t83 = gm_l6;
                        void * t84 = gm_l11;
                        void * t85 = gm_f_instance_default_1g2i0um_sso7d0d((void *)NULL, cx, NULL, t80, t81, t82, t83, t84);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.ret = t85;
                        goto gm_fret;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                void * t86 = gm_l4;
                void * t87 = gm_l6;
                gm_tl874t2atnlh3 t88 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t87) + 80));
                void * t89 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t86, t88);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t89;
                goto gm_fret;
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t90 = gm_l0;
    uint64_t t91 = gm_l7;
    void * t92 = gm_l6;
    gm_t88rcucg1b7uk t93 = gm_l3;
    void * t94 = gm_f_default_value_lo723gi_sso7d0d((void *)NULL, cx, NULL, t90, t91, t92, t93);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t94;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_field_value_19vleud(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_field_value_19vleud F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    void * gm_l3; /* v */
    GM_STACK_CHECK(&F, 436u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        void * t2 = gm_l1;
        gm_tgred596vnmpr t3 = GM_LD(gm_tgred596vnmpr, (((uint8_t *)t2) + 8));
        uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
        uint8_t t5 = (uint8_t)((t4 == ((uint8_t)5ULL)));
        gm_tgred596vnmpr t6;
        memset(&t6, 0, sizeof t6);
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)5ULL));
        if (t5) {
            void * t7 = gm_l0;
            gm_t88rcucg1b7uk t8 = gm_l2;
            uint8_t t9 = gm_f_is_plain_data_ej4mh2m((void *)NULL, cx, NULL, t7, t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t10 = (uint8_t)!t9;
            if (t10) {
                void * t11 = gm_l0;
                void * t12 = gm_l1;
                gm_tl874t2atnlh3 t13 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t12) + 80));
                void * t14 = gm_l0;
                void * t15 = GM_LD(void *, (((uint8_t *)t14) + 384));
                gm_t88rcucg1b7uk t16 = gm_l2;
                gm_b16_8 t17 = gm_f_uninit_message_u2c3peu((void *)NULL, cx, NULL, t15, t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t18 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t11, t13, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_t88rcucg1b7uk t19 = gm_l2;
            void * t20 = gm_l1;
            gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 80));
            gm_t2utdmquh0c0o t22;
            memset(&t22, 0, sizeof t22);
            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)7ULL));
            void * t23 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t19, &t22, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t23;
            goto gm_fret;
        }
    }
    void * t24 = gm_l0;
    void * t25 = gm_l1;
    gm_t88rcucg1b7uk t26 = gm_l2;
    gm_tkn42u7na3t81 t27;
    GM_ST(uint8_t, (uint8_t *)&t27 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t27 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t27), t26);
    ((uint8_t *)&t27)[4] = 1;
    void * t28 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t24, t25, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t28;
    void * t29 = gm_l0;
    void * t30 = gm_l3;
    gm_t88rcucg1b7uk t31 = gm_l2;
    void * t32 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t29, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t32;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_field_value_19vleud_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_field_value_19vleud F;
    void * gm_l0; /* cx */
    void * gm_l1; /* e */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    void * gm_l3; /* v */
    GM_STACK_CHECK(&F, 436u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    {
        void * t2 = gm_l1;
        gm_tgred596vnmpr t3 = GM_LD(gm_tgred596vnmpr, (((uint8_t *)t2) + 8));
        uint8_t t4 = GM_LD(uint8_t, (((uint8_t *)&t3) + 0));
        uint8_t t5 = (uint8_t)((t4 == ((uint8_t)5ULL)));
        gm_tgred596vnmpr t6;
        memset(&t6, 0, sizeof t6);
        GM_ST(uint8_t, ((uint8_t *)&t6 + 0), ((uint8_t)5ULL));
        if (t5) {
            void * t7 = gm_l0;
            gm_t88rcucg1b7uk t8 = gm_l2;
            uint8_t t9 = gm_f_is_plain_data_ej4mh2m_sso7d0d((void *)NULL, cx, NULL, t7, t8);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint8_t t10 = (uint8_t)!t9;
            if (t10) {
                void * t11 = gm_l0;
                void * t12 = gm_l1;
                gm_tl874t2atnlh3 t13 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t12) + 80));
                void * t14 = gm_l0;
                void * t15 = GM_LD(void *, (((uint8_t *)t14) + 384));
                gm_t88rcucg1b7uk t16 = gm_l2;
                gm_b16_8 t17 = gm_f_uninit_message_u2c3peu_sso7d0d((void *)NULL, cx, NULL, t15, t16);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b0_1 t18 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t11, t13, t17);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            gm_t88rcucg1b7uk t19 = gm_l2;
            void * t20 = gm_l1;
            gm_tl874t2atnlh3 t21 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t20) + 80));
            gm_t2utdmquh0c0o t22;
            memset(&t22, 0, sizeof t22);
            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)7ULL));
            void * t23 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t19, &t22, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t23;
            goto gm_fret;
        }
    }
    void * t24 = gm_l0;
    void * t25 = gm_l1;
    gm_t88rcucg1b7uk t26 = gm_l2;
    gm_tkn42u7na3t81 t27;
    GM_ST(uint8_t, (uint8_t *)&t27 + 5, 0);
    GM_ST(uint16_t, (uint8_t *)&t27 + 6, 0);
    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t27), t26);
    ((uint8_t *)&t27)[4] = 1;
    void * t28 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t24, t25, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t28;
    void * t29 = gm_l0;
    void * t30 = gm_l3;
    gm_t88rcucg1b7uk t31 = gm_l2;
    void * t32 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t29, t30, t31);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t32;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_float_value_cr4h9gi(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_float_value_cr4h9gi F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint16_t gm_l4; /* bits */
    double gm_l5; /* x */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l6;
    gm_tlehlk3mrhb8h gm_l7;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
                void * t6 = (void *)(((uint8_t *)t5) + 8);
                gm_t88rcucg1b7uk t7 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l7, t6, GM_CONV(gm_csguankko4lmhd, t7));
            }
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)3ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint16_t t10 = GM_LD(uint16_t, (((uint8_t *)&gm_l7) + 8));
            gm_l4 = t10;
            {
                uint16_t t11 = gm_l4;
                double t12 = gm_f_to_float_o1iop8t((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l1)), t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l5 = t12;
            }
            {
                gm_t88rcucg1b7uk t13 = gm_l2;
                double t14 = gm_l5;
                gm_tl874t2atnlh3 t15 = gm_l3;
                gm_t2utdmquh0c0o t16;
                memset(&t16, 0, sizeof t16);
                GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)1ULL));
                GM_ST(double, ((uint8_t *)&t16 + 8), t14);
                void * t17 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t13, &t16, t15);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t17;
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t18 = gm_l0;
        void * t19 = GM_LD(void *, (((uint8_t *)t18) + 384));
        gm_tl874t2atnlh3 t20 = gm_l3;
        void * t21 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t21;
        goto gm_fret;
        gm_l6 = ((void *)0);
    }
gm_lb1:;
    void * t22 = gm_l6;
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
inline __attribute__((aligned(4))) void * gm_f_float_value_cr4h9gi_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_tl874t2atnlh3 a3) {
    struct gm_fr_float_value_cr4h9gi F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_tl874t2atnlh3 gm_l3; /* span */
    uint16_t gm_l4; /* bits */
    double gm_l5; /* x */
    GM_STACK_CHECK(&F, 296u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    void * gm_l6;
    gm_tlehlk3mrhb8h gm_l7;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = GM_LD(void *, (((uint8_t *)t4) + 384));
                void * t6 = (void *)(((uint8_t *)t5) + 8);
                gm_t88rcucg1b7uk t7 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l7, t6, GM_CONV(gm_csguankko4lmhd, t7));
            }
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l7) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)3ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint16_t t10 = GM_LD(uint16_t, (((uint8_t *)&gm_l7) + 8));
            gm_l4 = t10;
            {
                uint16_t t11 = gm_l4;
                double t12 = gm_f_to_float_o1iop8t_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l1)), t11);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l5 = t12;
            }
            {
                gm_t88rcucg1b7uk t13 = gm_l2;
                double t14 = gm_l5;
                gm_tl874t2atnlh3 t15 = gm_l3;
                gm_t2utdmquh0c0o t16;
                memset(&t16, 0, sizeof t16);
                GM_ST(uint8_t, ((uint8_t *)&t16 + 0), ((uint8_t)1ULL));
                GM_ST(double, ((uint8_t *)&t16 + 8), t14);
                void * t17 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t13, &t16, t15);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l6 = t17;
            }
            goto gm_lb1;
        }
gm_lb2:;
        void * t18 = gm_l0;
        void * t19 = GM_LD(void *, (((uint8_t *)t18) + 384));
        gm_tl874t2atnlh3 t20 = gm_l3;
        void * t21 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t19, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t21;
        goto gm_fret;
        gm_l6 = ((void *)0);
    }
gm_lb1:;
    void * t22 = gm_l6;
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
__attribute__((aligned(4))) void * gm_f_instance_default_1g2i0um(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, void * a3, void * a4) {
    struct gm_fr_instance_default_1g2i0um F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* inst */
    uint32_t gm_l2; /* tid */
    void * gm_l3; /* d */
    void * gm_l4; /* ex */
    void * gm_l5; /* s */
    gm_tl874t2atnlh3 gm_l6; /* span */
    void * gm_l7; /* known */
    gm_b16_8 gm_l8; /* args */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* j */
    uint32_t gm_l13; /* p */
    void * gm_l16; /* v */
    uint32_t gm_l17; /* id */
    GM_STACK_CHECK(&F, 1405u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l18;
    gm_th2lqbo77pvsc gm_l19;
    gm_tn68el8d14vku gm_l20;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 384));
    gm_l5 = t10;
    void * t11 = gm_l3;
    gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t11) + 80));
    gm_l6 = t12;
    {
        {
            void * t13 = gm_l5;
            void * t14 = (void *)(((uint8_t *)t13) + 2760);
            gm_tl874t2atnlh3 t15 = gm_l6;
            uint32_t t16 = gm_l1;
            gm_t4p2m3in7evmc t17;
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t17 + 0), t15);
            GM_ST(uint32_t, ((uint8_t *)&t17 + 12), t16);
            void * t18 = gm_f_get_70u6hjs(t14, t17);
            gm_l18 = t18;
            uint8_t t19 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l18)) != 0);
            if (!t19) {
                goto gm_lb2;
            }
            void * t20 = GM_LD(void *, ((uint8_t *)&gm_l18));
            gm_l7 = t20;
            void * t21 = gm_l7;
            void * t22 = gm_f_clone_expr_af0u1qc((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t22;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t23 = gm_l5;
        uint32_t t24 = gm_l1;
        gm_f_adt_instance_args_umks9ut((void *)&gm_l19, t23, t24);
    }
    uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
    if (t25) {
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
        gm_l8 = t26;
    } else {
        void * t27 = gm_l5;
        gm_tl874t2atnlh3 t28 = gm_l6;
        void * t29 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t29;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t30;
        gm_f_list_oalq03d((void *)&t30, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t30;
    }
    void * t31 = gm_l5;
    void * t32 = GM_LD(void *, (((uint8_t *)t31) + 1184));
    uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t31) + 1184) + 8));
    uint32_t t34 = gm_l2;
    if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_src7nt72u848oha, 388, 27);
    gm_b16_8 t35 = GM_LD(gm_b16_8, ((((uint8_t *)t32) + (uintptr_t)t34 * 208) + 120));
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
    gm_l10 = t36;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t37 = gm_l11;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t39 = (t37 < t38);
            if (!t39) {
                goto gm_lb3;
            }
            {
                uint64_t t40 = gm_l11;
                void * t41 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t43 = gm_l11;
                uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4));
                gm_tn68el8d14vku t45;
                GM_ST(uint32_t, (uint8_t *)&t45 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t45 + 0), t40);
                GM_ST(uint32_t, ((uint8_t *)&t45 + 8), t44);
                gm_l20 = t45;
                {
                    {
                        uint64_t t46 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
                        gm_l12 = t46;
                        uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)&gm_l20) + 8));
                        gm_l13 = t47;
                        uint64_t t48 = gm_l12;
                        uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint8_t t50 = (t48 < t49);
                        if (t50) {
                            void * t51 = (void *)((uint8_t *)&F.l9);
                            uint32_t t52 = gm_l13;
                            void * t53 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t55 = gm_l12;
                            gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t53) + (uintptr_t)t55 * 4));
                            gm_tplpbqf3duvn3 t57;
                            GM_ST(uint32_t, ((uint8_t *)&t57 + 0), t52);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t57 + 4), t56);
                            gm_b0_1 t58 = gm_f_push_h69n5fi((void *)NULL, cx, NULL, t51, t57);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 388, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t59 = gm_l11;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t60;
        }
    }
gm_lb3:;
    {
        gm_trqfvmjtt4sij t61;
        gm_f_list_p9s2t99((void *)&t61, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t61;
    }
    {
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
        gm_trqfvmjtt4sij t64;
        gm_f_list_7l73vjb((void *)&t64, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t65;
        gm_f_list_7l73vjb((void *)&t65, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)&F.l14);
        gm_b16_8 t68 = gm_f_empty_slice_s65n31g();
        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
        gm_tblkd491pk4cr t70;
        GM_ST(uint8_t, (uint8_t *)&t70 + 109, 0);
        GM_ST(uint16_t, (uint8_t *)&t70 + 110, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t63);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t70 + 16), t64);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t70 + 56), t65);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t70 + 96), t66);
        GM_ST(uint8_t, ((uint8_t *)&t70 + 108), ((uint8_t)0));
        GM_ST(void *, ((uint8_t *)&t70 + 112), t67);
        GM_ST(gm_b16_8, ((uint8_t *)&t70 + 120), t69);
        GM_ST(void *, ((uint8_t *)&t70 + 136), ((void *)0));
        F.l15 = t70;
    }
    void * t71 = gm_l4;
    void * t72 = gm_f_clone_expr_af0u1qc((void *)NULL, cx, NULL, t71);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t72;
    void * t73 = gm_l5;
    void * t74 = (void *)((uint8_t *)&F.l15);
    void * t75 = gm_l16;
    gm_b0_1 t76 = gm_f_mono_expr_p8qb7fe((void *)NULL, cx, NULL, t73, t74, t75);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t77 = gm_l5;
    void * t78 = gm_l16;
    uint8_t t79 = gm_f_names_params_oiufeim(t77, t78);
    if (t79) {
        void * t80 = gm_l5;
        uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)t80) + 2816) + 8));
        if (!((uint64_t)(t81) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nt72u848oha, 396, 15);
        uint32_t t82 = (uint32_t)t81;
        gm_l17 = t82;
        {
            void * t83 = gm_l5;
            void * t84 = (void *)(((uint8_t *)t83) + 2816);
            void * t85 = gm_l3;
            void * t86 = gm_l5;
            void * t87 = GM_LD(void *, (((uint8_t *)t86) + 1184));
            uint64_t t88 = GM_LD(uint64_t, ((((uint8_t *)t86) + 1184) + 8));
            uint32_t t89 = gm_l1;
            if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_src7nt72u848oha, 397, 49);
            uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)t87) + (uintptr_t)t89 * 208) + 16));
            void * t91 = gm_l5;
            uint32_t t92 = gm_l2;
            gm_b16_8 t93 = gm_l8;
            gm_t88rcucg1b7uk t94 = gm_f_instantiate_adt_lbjcui1((void *)NULL, cx, NULL, t91, t92, t93);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_thmtnsd6bt9t0 t95;
            GM_ST(uint32_t, (uint8_t *)&t95 + 20, 0);
            GM_ST(void *, ((uint8_t *)&t95 + 0), t85);
            GM_ST(uint64_t, ((uint8_t *)&t95 + 8), t90);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t95 + 16), t94);
            gm_b0_1 t96 = gm_f_push_lh6r7ic((void *)NULL, cx, NULL, t84, &t95);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t97 = gm_l16;
            gm_t88rcucg1b7uk t98 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t97));
            uint32_t t99 = gm_l17;
            void * t100 = gm_l16;
            gm_t15hmfia7l7vj t101;
            GM_ST(uint8_t, (uint8_t *)&t101 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t101 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t101 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)89ULL));
            GM_ST(uint32_t, ((uint8_t *)&t101 + 4), t99);
            gm_b16_8 t102 = gm_f_one_expr_q6kn0hn((void *)NULL, cx, NULL, t100);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tljc3t68rn7vt t103;
            GM_ST(uint32_t, (uint8_t *)&t103 + 12, 0);
            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t103 + 0), t101);
            GM_ST(gm_b16_8, ((uint8_t *)&t103 + 16), t102);
            gm_tl874t2atnlh3 t104 = gm_l6;
            gm_t2utdmquh0c0o t105;
            GM_ST(uint8_t, (uint8_t *)&t105 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t105 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t105 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t105 + 40, 0);
            GM_ST(uint64_t, (uint8_t *)&t105 + 48, 0);
            GM_ST(uint64_t, (uint8_t *)&t105 + 56, 0);
            GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)34ULL));
            GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t105 + 8), t103);
            void * t106 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t98, &t105, t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t106;
            goto gm_fret;
        }
    }
    void * t107 = gm_l5;
    void * t108 = gm_l3;
    void * t109 = gm_l5;
    void * t110 = GM_LD(void *, (((uint8_t *)t109) + 1184));
    uint64_t t111 = GM_LD(uint64_t, ((((uint8_t *)t109) + 1184) + 8));
    uint32_t t112 = gm_l1;
    if ((uintptr_t)t112 >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)t112, t111, gm_src7nt72u848oha, 400, 32);
    uint64_t t113 = GM_LD(uint64_t, ((((uint8_t *)t110) + (uintptr_t)t112 * 208) + 16));
    uint32_t t114 = gm_l1;
    void * t115 = gm_l16;
    void * t116 = gm_f_default_for_instance_hujhr3b((void *)NULL, cx, NULL, t107, t108, t113, t114, t115);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t116;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_instance_default_1g2i0um_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, uint32_t a2, void * a3, void * a4) {
    struct gm_fr_instance_default_1g2i0um F;
    void * gm_l0; /* cx */
    uint32_t gm_l1; /* inst */
    uint32_t gm_l2; /* tid */
    void * gm_l3; /* d */
    void * gm_l4; /* ex */
    void * gm_l5; /* s */
    gm_tl874t2atnlh3 gm_l6; /* span */
    void * gm_l7; /* known */
    gm_b16_8 gm_l8; /* args */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* j */
    uint32_t gm_l13; /* p */
    void * gm_l16; /* v */
    uint32_t gm_l17; /* id */
    GM_STACK_CHECK(&F, 1405u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    void * gm_l18;
    gm_th2lqbo77pvsc gm_l19;
    gm_tn68el8d14vku gm_l20;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, (((uint8_t *)t9) + 384));
    gm_l5 = t10;
    void * t11 = gm_l3;
    gm_tl874t2atnlh3 t12 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t11) + 80));
    gm_l6 = t12;
    {
        {
            void * t13 = gm_l5;
            void * t14 = (void *)(((uint8_t *)t13) + 2760);
            gm_tl874t2atnlh3 t15 = gm_l6;
            uint32_t t16 = gm_l1;
            gm_t4p2m3in7evmc t17;
            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t17 + 0), t15);
            GM_ST(uint32_t, ((uint8_t *)&t17 + 12), t16);
            void * t18 = gm_f_get_70u6hjs(t14, t17);
            gm_l18 = t18;
            uint8_t t19 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l18)) != 0);
            if (!t19) {
                goto gm_lb2;
            }
            void * t20 = GM_LD(void *, ((uint8_t *)&gm_l18));
            gm_l7 = t20;
            void * t21 = gm_l7;
            void * t22 = gm_f_clone_expr_af0u1qc_sso7d0d((void *)NULL, cx, NULL, t21);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t22;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t23 = gm_l5;
        uint32_t t24 = gm_l1;
        gm_f_adt_instance_args_umks9ut((void *)&gm_l19, t23, t24);
    }
    uint8_t t25 = (uint8_t)((((uint8_t *)&gm_l19))[16] != 0);
    if (t25) {
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l19));
        gm_l8 = t26;
    } else {
        void * t27 = gm_l5;
        gm_tl874t2atnlh3 t28 = gm_l6;
        void * t29 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t27, t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t29;
        goto gm_fret;
    }
    {
        gm_trqfvmjtt4sij t30;
        gm_f_list_oalq03d_sso7d0d((void *)&t30, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l9 = t30;
    }
    void * t31 = gm_l5;
    void * t32 = GM_LD(void *, (((uint8_t *)t31) + 1184));
    uint64_t t33 = GM_LD(uint64_t, ((((uint8_t *)t31) + 1184) + 8));
    uint32_t t34 = gm_l2;
    if ((uintptr_t)t34 >= (uintptr_t)(t33)) gm_trap_index((uintptr_t)t34, t33, gm_src7nt72u848oha, 388, 27);
    gm_b16_8 t35 = GM_LD(gm_b16_8, ((((uint8_t *)t32) + (uintptr_t)t34 * 208) + 120));
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
    gm_l10 = t36;
    gm_l11 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t37 = gm_l11;
            uint64_t t38 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
            uint8_t t39 = (t37 < t38);
            if (!t39) {
                goto gm_lb3;
            }
            {
                uint64_t t40 = gm_l11;
                void * t41 = GM_LD(void *, ((uint8_t *)&gm_l10));
                uint64_t t42 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint64_t t43 = gm_l11;
                uint32_t t44 = GM_LD(uint32_t, (((uint8_t *)t41) + (uintptr_t)t43 * 4));
                gm_tn68el8d14vku t45;
                GM_ST(uint32_t, (uint8_t *)&t45 + 12, 0);
                GM_ST(uint64_t, ((uint8_t *)&t45 + 0), t40);
                GM_ST(uint32_t, ((uint8_t *)&t45 + 8), t44);
                gm_l20 = t45;
                {
                    {
                        uint64_t t46 = GM_LD(uint64_t, ((uint8_t *)&gm_l20));
                        gm_l12 = t46;
                        uint32_t t47 = GM_LD(uint32_t, (((uint8_t *)&gm_l20) + 8));
                        gm_l13 = t47;
                        uint64_t t48 = gm_l12;
                        uint64_t t49 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint8_t t50 = (t48 < t49);
                        if (t50) {
                            void * t51 = (void *)((uint8_t *)&F.l9);
                            uint32_t t52 = gm_l13;
                            void * t53 = GM_LD(void *, ((uint8_t *)&gm_l8));
                            uint64_t t54 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint64_t t55 = gm_l12;
                            gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t53) + (uintptr_t)t55 * 4));
                            gm_tplpbqf3duvn3 t57;
                            GM_ST(uint32_t, ((uint8_t *)&t57 + 0), t52);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t57 + 4), t56);
                            gm_b0_1 t58 = gm_f_push_h69n5fi_sso7d0d((void *)NULL, cx, NULL, t51, t57);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb6;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 388, 5);
                }
gm_lb6:;
            }
gm_lb5:;
            uint64_t t59 = gm_l11;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l11 = t60;
        }
    }
gm_lb3:;
    {
        gm_trqfvmjtt4sij t61;
        gm_f_list_p9s2t99_sso7d0d((void *)&t61, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l14 = t61;
    }
    {
        gm_b16_8 t62 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
        gm_b16_8 t63 = GM_LD(gm_b16_8, ((uint8_t *)&t62));
        gm_trqfvmjtt4sij t64;
        gm_f_list_7l73vjb_sso7d0d((void *)&t64, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t65;
        gm_f_list_7l73vjb_sso7d0d((void *)&t65, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tl874t2atnlh3 t66 = gm_l6;
        void * t67 = (void *)((uint8_t *)&F.l14);
        gm_b16_8 t68 = gm_f_empty_slice_s65n31g();
        gm_b16_8 t69 = GM_LD(gm_b16_8, ((uint8_t *)&t68));
        gm_tblkd491pk4cr t70;
        GM_ST(uint8_t, (uint8_t *)&t70 + 109, 0);
        GM_ST(uint16_t, (uint8_t *)&t70 + 110, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&t70 + 0), t63);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t70 + 16), t64);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t70 + 56), t65);
        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t70 + 96), t66);
        GM_ST(uint8_t, ((uint8_t *)&t70 + 108), ((uint8_t)0));
        GM_ST(void *, ((uint8_t *)&t70 + 112), t67);
        GM_ST(gm_b16_8, ((uint8_t *)&t70 + 120), t69);
        GM_ST(void *, ((uint8_t *)&t70 + 136), ((void *)0));
        F.l15 = t70;
    }
    void * t71 = gm_l4;
    void * t72 = gm_f_clone_expr_af0u1qc_sso7d0d((void *)NULL, cx, NULL, t71);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l16 = t72;
    void * t73 = gm_l5;
    void * t74 = (void *)((uint8_t *)&F.l15);
    void * t75 = gm_l16;
    gm_b0_1 t76 = gm_f_mono_expr_p8qb7fe_sso7d0d((void *)NULL, cx, NULL, t73, t74, t75);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t77 = gm_l5;
    void * t78 = gm_l16;
    uint8_t t79 = gm_f_names_params_oiufeim(t77, t78);
    if (t79) {
        void * t80 = gm_l5;
        uint64_t t81 = GM_LD(uint64_t, ((((uint8_t *)t80) + 2816) + 8));
        if (!((uint64_t)(t81) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src7nt72u848oha, 396, 15);
        uint32_t t82 = (uint32_t)t81;
        gm_l17 = t82;
        {
            void * t83 = gm_l5;
            void * t84 = (void *)(((uint8_t *)t83) + 2816);
            void * t85 = gm_l3;
            void * t86 = gm_l5;
            void * t87 = GM_LD(void *, (((uint8_t *)t86) + 1184));
            uint64_t t88 = GM_LD(uint64_t, ((((uint8_t *)t86) + 1184) + 8));
            uint32_t t89 = gm_l1;
            if ((uintptr_t)t89 >= (uintptr_t)(t88)) gm_trap_index((uintptr_t)t89, t88, gm_src7nt72u848oha, 397, 49);
            uint64_t t90 = GM_LD(uint64_t, ((((uint8_t *)t87) + (uintptr_t)t89 * 208) + 16));
            void * t91 = gm_l5;
            uint32_t t92 = gm_l2;
            gm_b16_8 t93 = gm_l8;
            gm_t88rcucg1b7uk t94 = gm_f_instantiate_adt_lbjcui1_sso7d0d((void *)NULL, cx, NULL, t91, t92, t93);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_thmtnsd6bt9t0 t95;
            GM_ST(uint32_t, (uint8_t *)&t95 + 20, 0);
            GM_ST(void *, ((uint8_t *)&t95 + 0), t85);
            GM_ST(uint64_t, ((uint8_t *)&t95 + 8), t90);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t95 + 16), t94);
            gm_b0_1 t96 = gm_f_push_lh6r7ic_sso7d0d((void *)NULL, cx, NULL, t84, &t95);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            void * t97 = gm_l16;
            gm_t88rcucg1b7uk t98 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t97));
            uint32_t t99 = gm_l17;
            void * t100 = gm_l16;
            gm_t15hmfia7l7vj t101;
            GM_ST(uint8_t, (uint8_t *)&t101 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t101 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t101 + 8, 0);
            GM_ST(uint8_t, ((uint8_t *)&t101 + 0), ((uint8_t)89ULL));
            GM_ST(uint32_t, ((uint8_t *)&t101 + 4), t99);
            gm_b16_8 t102 = gm_f_one_expr_q6kn0hn_sso7d0d((void *)NULL, cx, NULL, t100);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tljc3t68rn7vt t103;
            GM_ST(uint32_t, (uint8_t *)&t103 + 12, 0);
            GM_ST(gm_t15hmfia7l7vj, ((uint8_t *)&t103 + 0), t101);
            GM_ST(gm_b16_8, ((uint8_t *)&t103 + 16), t102);
            gm_tl874t2atnlh3 t104 = gm_l6;
            gm_t2utdmquh0c0o t105;
            GM_ST(uint8_t, (uint8_t *)&t105 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t105 + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&t105 + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&t105 + 40, 0);
            GM_ST(uint64_t, (uint8_t *)&t105 + 48, 0);
            GM_ST(uint64_t, (uint8_t *)&t105 + 56, 0);
            GM_ST(uint8_t, ((uint8_t *)&t105 + 0), ((uint8_t)34ULL));
            GM_ST(gm_tljc3t68rn7vt, ((uint8_t *)&t105 + 8), t103);
            void * t106 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t98, &t105, t104);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.ret = t106;
            goto gm_fret;
        }
    }
    void * t107 = gm_l5;
    void * t108 = gm_l3;
    void * t109 = gm_l5;
    void * t110 = GM_LD(void *, (((uint8_t *)t109) + 1184));
    uint64_t t111 = GM_LD(uint64_t, ((((uint8_t *)t109) + 1184) + 8));
    uint32_t t112 = gm_l1;
    if ((uintptr_t)t112 >= (uintptr_t)(t111)) gm_trap_index((uintptr_t)t112, t111, gm_src7nt72u848oha, 400, 32);
    uint64_t t113 = GM_LD(uint64_t, ((((uint8_t *)t110) + (uintptr_t)t112 * 208) + 16));
    uint32_t t114 = gm_l1;
    void * t115 = gm_l16;
    void * t116 = gm_f_default_for_instance_hujhr3b_sso7d0d((void *)NULL, cx, NULL, t107, t108, t113, t114, t115);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t116;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_integer_limit_60t3fsg(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, const void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_integer_limit_60t3fsg F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    void * gm_l2; /* base */
    gm_t08olq97rscn3 gm_l3; /* name */
    gm_tl874t2atnlh3 gm_l4; /* span */
    uint8_t gm_l6; /* param */
    gm_b16_8 gm_l7; /* lower */
    uint8_t gm_l8; /* fixed */
    gm_b16_8 gm_l10; /* text */
    gm_b16_8 gm_l11; /* word */
    gm_b16_8 gm_l13; /* why */
    GM_STACK_CHECK(&F, 2357u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = a4;
    gm_b16_8 gm_l16;
    gm_tttf9il9dihkp gm_l17;
    {
        void * t12 = gm_l0;
        void * t13 = GM_LD(void *, (((uint8_t *)t12) + 384));
        void * t14 = (void *)(((uint8_t *)t13) + 8);
        gm_t88rcucg1b7uk t15 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&F.l5, t14, GM_CONV(gm_csguankko4lmhd, t15));
    }
    {
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)19ULL));
            if (!t17) {
                goto gm_lb2;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 488, 14);
    }
gm_lb1:;
    {
        {
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, (((uint8_t *)t18) + 384));
            void * t20 = (void *)(((uint8_t *)t19) + 8);
            gm_t88rcucg1b7uk t21 = gm_l1;
            uint8_t t22 = gm_f_is_integer_8d4f9ek(t20, GM_CONV(gm_csguankko4lmhd, t21));
            uint8_t t23 = (uint8_t)!t22;
            if (!t23) {
                goto gm_lb5;
            }
            uint8_t t24 = gm_l6;
            uint8_t t25 = (uint8_t)!t24;
            if (!t25) {
                goto gm_lb5;
            }
            F.ret = ((void *)0);
            goto gm_fret;
        }
gm_lb5:;
    }
gm_lb4:;
    {
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)a3));
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_s6ommaq7bo382));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(3));
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_s2mtoab140jp6));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(3));
        gm_b16_8 t29;
        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sgo00f0mafbnd));
        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(3));
        gm_tfeab279c16rr t30;
        GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t30 + 16), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t30 + 32), t29);
        uint8_t t31 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t30) + 0, ((uint8_t *)&t26))) t31 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t30) + 16, ((uint8_t *)&t26))) t31 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t30) + 32, ((uint8_t *)&t26))) t31 = 1;
        uint8_t t32 = (uint8_t)(t31);
        if (t32) {
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s2mtoab140jp6));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(3));
            gm_l7 = t33;
        } else {
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_b16_8 t35;
            GM_ST(void *, (uint8_t *)&t35, (void *)(gm_ssodrg3kfal6u));
            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(3));
            gm_b16_8 t36;
            GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sm3o0uerjumpm));
            GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(3));
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s187rb18i1kgk));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
            gm_tfeab279c16rr t38;
            GM_ST(gm_b16_8, ((uint8_t *)&t38 + 0), t35);
            GM_ST(gm_b16_8, ((uint8_t *)&t38 + 16), t36);
            GM_ST(gm_b16_8, ((uint8_t *)&t38 + 32), t37);
            uint8_t t39 = 0;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t38) + 0, ((uint8_t *)&t34))) t39 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t38) + 16, ((uint8_t *)&t34))) t39 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t38) + 32, ((uint8_t *)&t34))) t39 = 1;
            uint8_t t40 = (uint8_t)(t39);
            if (t40) {
                gm_b16_8 t41;
                GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sm3o0uerjumpm));
                GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(3));
                gm_l16 = t41;
            } else {
                F.ret = ((void *)0);
                goto gm_fret;
                gm_l16 = GM_ZERO(gm_b16_8);
            }
            gm_b16_8 t42 = gm_l16;
            gm_l7 = t42;
        }
    }
    {
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)0ULL));
            if (!t44) {
                goto gm_lb7;
            }
            gm_l8 = ((uint8_t)1);
            goto gm_lb6;
        }
gm_lb7:;
        {
            gm_l8 = ((uint8_t)0);
            goto gm_lb6;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 491, 14);
    }
gm_lb6:;
    {
        {
            uint8_t t45 = gm_l8;
            if (!t45) {
                goto gm_lb10;
            }
            gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_b16_8 t47 = gm_l7;
            uint8_t t48 = (gm_eq0iqiubfm7e(((uint8_t *)&t46), ((uint8_t *)&t47)));
            if (!t48) {
                goto gm_lb10;
            }
            {
                void * t49 = gm_l0;
                void * t50 = GM_LD(void *, (((uint8_t *)t49) + 384));
                gm_t88rcucg1b7uk t51 = gm_l1;
                gm_b16_8 t52 = gm_l7;
                gm_b16_8 t53;
                GM_ST(void *, (uint8_t *)&t53, (void *)(gm_s2mtoab140jp6));
                GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(3));
                uint8_t t54 = (gm_eq0iqiubfm7e(((uint8_t *)&t52), ((uint8_t *)&t53)));
                gm_f_int_limit_nncqn56((void *)&gm_l17, (void *)NULL, cx, NULL, t50, t51, t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l17))[48] != 0);
            if (t55) {
                memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l17), 48);
            } else {
                void * t56 = gm_l0;
                void * t57 = GM_LD(void *, (((uint8_t *)t56) + 384));
                gm_tl874t2atnlh3 t58 = gm_l4;
                void * t59 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t57, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t59;
                goto gm_fret;
            }
            {
                gm_t88rcucg1b7uk t60 = gm_l1;
                gm_tbil905j7kv47 t61 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l9));
                gm_tl874t2atnlh3 t62 = gm_l4;
                gm_t2utdmquh0c0o t63;
                GM_ST(uint8_t, (uint8_t *)&t63 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t63 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t63 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t63 + 8), t61);
                void * t64 = gm_f_mk_9bc97fd((void *)NULL, cx, NULL, t60, &t63, t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t64;
                goto gm_fret;
            }
        }
gm_lb10:;
    }
gm_lb9:;
    void * t65 = gm_l0;
    void * t66 = GM_LD(void *, (((uint8_t *)t65) + 384));
    void * t67 = GM_LD(void *, ((uint8_t *)t66));
    void * t68 = GM_LD(void *, ((uint8_t *)t67));
    uint32_t t69 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    void * t70 = gm_f_file_o15fqku(t68, t69);
    void * t71 = GM_LD(void *, (((uint8_t *)t70) + 16));
    uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t70) + 16) + 8));
    void * t73 = gm_l2;
    uint32_t t74 = GM_LD(uint32_t, ((((uint8_t *)t73) + 80) + 4));
    void * t75 = gm_l2;
    uint32_t t76 = GM_LD(uint32_t, ((((uint8_t *)t75) + 80) + 8));
    uint64_t t77 = (uintptr_t)t74;
    uint64_t t78 = (uintptr_t)t76;
    if (t77 > t78 || t78 > (uintptr_t)t72) gm_trap_slice(t77, t78, t72, gm_src7nt72u848oha, 496, 13);
    uint64_t t79 = ((uintptr_t)t76) - (uintptr_t)t74;
    gm_b16_8 t80;
    GM_ST(void *, (uint8_t *)&t80, (void *)(((uint8_t *)t71 + (uintptr_t)t74 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(t79));
    gm_l10 = t80;
    gm_b16_8 t81 = gm_l7;
    gm_b16_8 t82;
    GM_ST(void *, (uint8_t *)&t82, (void *)(gm_s2mtoab140jp6));
    GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(3));
    uint8_t t83 = (gm_eq0iqiubfm7e(((uint8_t *)&t81), ((uint8_t *)&t82)));
    if (t83) {
        gm_b16_8 t84;
        GM_ST(void *, (uint8_t *)&t84, (void *)(gm_s4to5figdcmmn));
        GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(7));
        gm_l11 = t84;
    } else {
        gm_b16_8 t85;
        GM_ST(void *, (uint8_t *)&t85, (void *)(gm_s1em47ck0102g));
        GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(8));
        gm_l11 = t85;
    }
    uint8_t t86 = gm_l8;
    if (t86) {
        {
            gm_tl874t2atnlh3 t87 = gm_l4;
            gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_b16_8 t89 = gm_l11;
            gm_b16_8 t90 = gm_l10;
            gm_b16_8 t91 = gm_l10;
            gm_b16_8 t92 = gm_l7;
            gm_tud7oovfvnf43 t93;
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t88);
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t89);
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 32), t90);
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 48), t91);
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 64), t92);
            gm_b16_8 t94 = gm_f_format_08c4erh((void *)NULL, cx, NULL, &t93);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&t94));
            gm_t4gut2c9fj1kt t96;
            gm_f_error_s6hn871((void *)&t96, (void *)NULL, cx, NULL, t87, t95);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l12 = t96;
        }
        {
            void * t97 = (void *)((uint8_t *)&F.l12);
            gm_b16_8 t98 = gm_l10;
            gm_b16_8 t99 = gm_l7;
            gm_t6j6smj7qoctu t100;
            GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t98);
            GM_ST(gm_b16_8, ((uint8_t *)&t100 + 16), t99);
            gm_b16_8 t101 = gm_f_format_7her5m9((void *)NULL, cx, NULL, &t100);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
            gm_tl874t2atnlh3 t103 = gm_l4;
            gm_b16_8 t104 = gm_l10;
            gm_b16_8 t105 = gm_l7;
            gm_t6j6smj7qoctu t106;
            GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t104);
            GM_ST(gm_b16_8, ((uint8_t *)&t106 + 16), t105);
            gm_b16_8 t107 = gm_f_format_ahgk48j((void *)NULL, cx, NULL, &t106);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
            gm_b0_1 t109 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t97, t102, t103, t108);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memmove(((uint8_t *)&F.l15), ((uint8_t *)&F.l12), 184);
        }
    } else {
        uint8_t t110 = gm_l6;
        if (t110) {
            gm_b16_8 t111;
            GM_ST(void *, (uint8_t *)&t111, (void *)(gm_sida59h6mlkuj));
            GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(31));
            gm_l13 = t111;
        } else {
            gm_b16_8 t112;
            GM_ST(void *, (uint8_t *)&t112, (void *)(gm_skqd6sribr4qj));
            GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(31));
            gm_l13 = t112;
        }
        {
            gm_tl874t2atnlh3 t113 = gm_l4;
            gm_b16_8 t114 = gm_l10;
            gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_b16_8 t116 = gm_l13;
            gm_b16_8 t117 = gm_l11;
            gm_b16_8 t118 = gm_l10;
            gm_b16_8 t119 = gm_l7;
            gm_b16_8 t120 = gm_l10;
            gm_th2d9c7aju8hp t121;
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 0), t114);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 16), t115);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 32), t116);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 48), t117);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 64), t118);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 80), t119);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 96), t120);
            gm_b16_8 t122 = gm_f_format_ska3sag((void *)NULL, cx, NULL, &t121);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t123 = GM_LD(gm_b16_8, ((uint8_t *)&t122));
            gm_t4gut2c9fj1kt t124;
            gm_f_error_s6hn871((void *)&t124, (void *)NULL, cx, NULL, t113, t123);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l14 = t124;
        }
        {
            void * t125 = (void *)((uint8_t *)&F.l14);
            gm_b16_8 t126 = gm_l7;
            gm_b16_8 t127 = gm_l10;
            gm_t6j6smj7qoctu t128;
            GM_ST(gm_b16_8, ((uint8_t *)&t128 + 0), t126);
            GM_ST(gm_b16_8, ((uint8_t *)&t128 + 16), t127);
            gm_b16_8 t129 = gm_f_format_i5q75si((void *)NULL, cx, NULL, &t128);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
            gm_tl874t2atnlh3 t131 = gm_l4;
            gm_b16_8 t132 = gm_l7;
            gm_b16_8 t133 = gm_l10;
            gm_t6j6smj7qoctu t134;
            GM_ST(gm_b16_8, ((uint8_t *)&t134 + 0), t132);
            GM_ST(gm_b16_8, ((uint8_t *)&t134 + 16), t133);
            gm_b16_8 t135 = gm_f_format_0o3uitj((void *)NULL, cx, NULL, &t134);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&t135));
            gm_b0_1 t137 = gm_f_add_fix_0gkcr4c((void *)NULL, cx, NULL, t125, t130, t131, t136);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memmove(((uint8_t *)&F.l15), ((uint8_t *)&F.l14), 184);
        }
    }
    {
        memmove(((uint8_t *)&F.l15), ((uint8_t *)&F.l15), 184);
    }
    {
        void * t138 = gm_l0;
        void * t139 = GM_LD(void *, (((uint8_t *)t138) + 384));
        gm_b0_1 t140 = gm_f_emit_dph5v1e((void *)NULL, cx, NULL, t139, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l15)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t141 = gm_l0;
    void * t142 = GM_LD(void *, (((uint8_t *)t141) + 384));
    gm_tl874t2atnlh3 t143 = gm_l4;
    void * t144 = gm_f_error_expr_o6qt7e2((void *)NULL, cx, NULL, t142, t143);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t144;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_integer_limit_60t3fsg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2, const void * a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_integer_limit_60t3fsg F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t */
    void * gm_l2; /* base */
    gm_t08olq97rscn3 gm_l3; /* name */
    gm_tl874t2atnlh3 gm_l4; /* span */
    uint8_t gm_l6; /* param */
    gm_b16_8 gm_l7; /* lower */
    uint8_t gm_l8; /* fixed */
    gm_b16_8 gm_l10; /* text */
    gm_b16_8 gm_l11; /* word */
    gm_b16_8 gm_l13; /* why */
    GM_STACK_CHECK(&F, 2357u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l4 = a4;
    gm_b16_8 gm_l16;
    gm_tttf9il9dihkp gm_l17;
    {
        void * t12 = gm_l0;
        void * t13 = GM_LD(void *, (((uint8_t *)t12) + 384));
        void * t14 = (void *)(((uint8_t *)t13) + 8);
        gm_t88rcucg1b7uk t15 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&F.l5, t14, GM_CONV(gm_csguankko4lmhd, t15));
    }
    {
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)19ULL));
            if (!t17) {
                goto gm_lb2;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 488, 14);
    }
gm_lb1:;
    {
        {
            void * t18 = gm_l0;
            void * t19 = GM_LD(void *, (((uint8_t *)t18) + 384));
            void * t20 = (void *)(((uint8_t *)t19) + 8);
            gm_t88rcucg1b7uk t21 = gm_l1;
            uint8_t t22 = gm_f_is_integer_8d4f9ek(t20, GM_CONV(gm_csguankko4lmhd, t21));
            uint8_t t23 = (uint8_t)!t22;
            if (!t23) {
                goto gm_lb5;
            }
            uint8_t t24 = gm_l6;
            uint8_t t25 = (uint8_t)!t24;
            if (!t25) {
                goto gm_lb5;
            }
            F.ret = ((void *)0);
            goto gm_fret;
        }
gm_lb5:;
    }
gm_lb4:;
    {
        gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)a3));
        gm_b16_8 t27;
        GM_ST(void *, (uint8_t *)&t27, (void *)(gm_s6ommaq7bo382));
        GM_ST(uintptr_t, (uint8_t *)&t27 + 8, (uintptr_t)(3));
        gm_b16_8 t28;
        GM_ST(void *, (uint8_t *)&t28, (void *)(gm_s2mtoab140jp6));
        GM_ST(uintptr_t, (uint8_t *)&t28 + 8, (uintptr_t)(3));
        gm_b16_8 t29;
        GM_ST(void *, (uint8_t *)&t29, (void *)(gm_sgo00f0mafbnd));
        GM_ST(uintptr_t, (uint8_t *)&t29 + 8, (uintptr_t)(3));
        gm_tfeab279c16rr t30;
        GM_ST(gm_b16_8, ((uint8_t *)&t30 + 0), t27);
        GM_ST(gm_b16_8, ((uint8_t *)&t30 + 16), t28);
        GM_ST(gm_b16_8, ((uint8_t *)&t30 + 32), t29);
        uint8_t t31 = 0;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t30) + 0, ((uint8_t *)&t26))) t31 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t30) + 16, ((uint8_t *)&t26))) t31 = 1;
        if (gm_eq0iqiubfm7e(((uint8_t *)&t30) + 32, ((uint8_t *)&t26))) t31 = 1;
        uint8_t t32 = (uint8_t)(t31);
        if (t32) {
            gm_b16_8 t33;
            GM_ST(void *, (uint8_t *)&t33, (void *)(gm_s2mtoab140jp6));
            GM_ST(uintptr_t, (uint8_t *)&t33 + 8, (uintptr_t)(3));
            gm_l7 = t33;
        } else {
            gm_b16_8 t34 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_b16_8 t35;
            GM_ST(void *, (uint8_t *)&t35, (void *)(gm_ssodrg3kfal6u));
            GM_ST(uintptr_t, (uint8_t *)&t35 + 8, (uintptr_t)(3));
            gm_b16_8 t36;
            GM_ST(void *, (uint8_t *)&t36, (void *)(gm_sm3o0uerjumpm));
            GM_ST(uintptr_t, (uint8_t *)&t36 + 8, (uintptr_t)(3));
            gm_b16_8 t37;
            GM_ST(void *, (uint8_t *)&t37, (void *)(gm_s187rb18i1kgk));
            GM_ST(uintptr_t, (uint8_t *)&t37 + 8, (uintptr_t)(3));
            gm_tfeab279c16rr t38;
            GM_ST(gm_b16_8, ((uint8_t *)&t38 + 0), t35);
            GM_ST(gm_b16_8, ((uint8_t *)&t38 + 16), t36);
            GM_ST(gm_b16_8, ((uint8_t *)&t38 + 32), t37);
            uint8_t t39 = 0;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t38) + 0, ((uint8_t *)&t34))) t39 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t38) + 16, ((uint8_t *)&t34))) t39 = 1;
            if (gm_eq0iqiubfm7e(((uint8_t *)&t38) + 32, ((uint8_t *)&t34))) t39 = 1;
            uint8_t t40 = (uint8_t)(t39);
            if (t40) {
                gm_b16_8 t41;
                GM_ST(void *, (uint8_t *)&t41, (void *)(gm_sm3o0uerjumpm));
                GM_ST(uintptr_t, (uint8_t *)&t41 + 8, (uintptr_t)(3));
                gm_l16 = t41;
            } else {
                F.ret = ((void *)0);
                goto gm_fret;
                gm_l16 = GM_ZERO(gm_b16_8);
            }
            gm_b16_8 t42 = gm_l16;
            gm_l7 = t42;
        }
    }
    {
        {
            uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
            uint8_t t44 = (uint8_t)(t43 == ((uint8_t)0ULL));
            if (!t44) {
                goto gm_lb7;
            }
            gm_l8 = ((uint8_t)1);
            goto gm_lb6;
        }
gm_lb7:;
        {
            gm_l8 = ((uint8_t)0);
            goto gm_lb6;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 491, 14);
    }
gm_lb6:;
    {
        {
            uint8_t t45 = gm_l8;
            if (!t45) {
                goto gm_lb10;
            }
            gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_b16_8 t47 = gm_l7;
            uint8_t t48 = (gm_eq0iqiubfm7e(((uint8_t *)&t46), ((uint8_t *)&t47)));
            if (!t48) {
                goto gm_lb10;
            }
            {
                void * t49 = gm_l0;
                void * t50 = GM_LD(void *, (((uint8_t *)t49) + 384));
                gm_t88rcucg1b7uk t51 = gm_l1;
                gm_b16_8 t52 = gm_l7;
                gm_b16_8 t53;
                GM_ST(void *, (uint8_t *)&t53, (void *)(gm_s2mtoab140jp6));
                GM_ST(uintptr_t, (uint8_t *)&t53 + 8, (uintptr_t)(3));
                uint8_t t54 = (gm_eq0iqiubfm7e(((uint8_t *)&t52), ((uint8_t *)&t53)));
                gm_f_int_limit_nncqn56_sso7d0d((void *)&gm_l17, (void *)NULL, cx, NULL, t50, t51, t54);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t55 = (uint8_t)((((uint8_t *)&gm_l17))[48] != 0);
            if (t55) {
                memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l17), 48);
            } else {
                void * t56 = gm_l0;
                void * t57 = GM_LD(void *, (((uint8_t *)t56) + 384));
                gm_tl874t2atnlh3 t58 = gm_l4;
                void * t59 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t57, t58);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t59;
                goto gm_fret;
            }
            {
                gm_t88rcucg1b7uk t60 = gm_l1;
                gm_tbil905j7kv47 t61 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l9));
                gm_tl874t2atnlh3 t62 = gm_l4;
                gm_t2utdmquh0c0o t63;
                GM_ST(uint8_t, (uint8_t *)&t63 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t63 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t63 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t63 + 56, 0);
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)0ULL));
                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t63 + 8), t61);
                void * t64 = gm_f_mk_9bc97fd_sso7d0d((void *)NULL, cx, NULL, t60, &t63, t62);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.ret = t64;
                goto gm_fret;
            }
        }
gm_lb10:;
    }
gm_lb9:;
    void * t65 = gm_l0;
    void * t66 = GM_LD(void *, (((uint8_t *)t65) + 384));
    void * t67 = GM_LD(void *, ((uint8_t *)t66));
    void * t68 = GM_LD(void *, ((uint8_t *)t67));
    uint32_t t69 = GM_LD(uint32_t, ((uint8_t *)&gm_l4));
    void * t70 = gm_f_file_o15fqku(t68, t69);
    void * t71 = GM_LD(void *, (((uint8_t *)t70) + 16));
    uint64_t t72 = GM_LD(uint64_t, ((((uint8_t *)t70) + 16) + 8));
    void * t73 = gm_l2;
    uint32_t t74 = GM_LD(uint32_t, ((((uint8_t *)t73) + 80) + 4));
    void * t75 = gm_l2;
    uint32_t t76 = GM_LD(uint32_t, ((((uint8_t *)t75) + 80) + 8));
    uint64_t t77 = (uintptr_t)t74;
    uint64_t t78 = (uintptr_t)t76;
    if (t77 > t78 || t78 > (uintptr_t)t72) gm_trap_slice(t77, t78, t72, gm_src7nt72u848oha, 496, 13);
    uint64_t t79 = ((uintptr_t)t76) - (uintptr_t)t74;
    gm_b16_8 t80;
    GM_ST(void *, (uint8_t *)&t80, (void *)(((uint8_t *)t71 + (uintptr_t)t74 * 1)));
    GM_ST(uintptr_t, (uint8_t *)&t80 + 8, (uintptr_t)(t79));
    gm_l10 = t80;
    gm_b16_8 t81 = gm_l7;
    gm_b16_8 t82;
    GM_ST(void *, (uint8_t *)&t82, (void *)(gm_s2mtoab140jp6));
    GM_ST(uintptr_t, (uint8_t *)&t82 + 8, (uintptr_t)(3));
    uint8_t t83 = (gm_eq0iqiubfm7e(((uint8_t *)&t81), ((uint8_t *)&t82)));
    if (t83) {
        gm_b16_8 t84;
        GM_ST(void *, (uint8_t *)&t84, (void *)(gm_s4to5figdcmmn));
        GM_ST(uintptr_t, (uint8_t *)&t84 + 8, (uintptr_t)(7));
        gm_l11 = t84;
    } else {
        gm_b16_8 t85;
        GM_ST(void *, (uint8_t *)&t85, (void *)(gm_s1em47ck0102g));
        GM_ST(uintptr_t, (uint8_t *)&t85 + 8, (uintptr_t)(8));
        gm_l11 = t85;
    }
    uint8_t t86 = gm_l8;
    if (t86) {
        {
            gm_tl874t2atnlh3 t87 = gm_l4;
            gm_b16_8 t88 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_b16_8 t89 = gm_l11;
            gm_b16_8 t90 = gm_l10;
            gm_b16_8 t91 = gm_l10;
            gm_b16_8 t92 = gm_l7;
            gm_tud7oovfvnf43 t93;
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t88);
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t89);
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 32), t90);
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 48), t91);
            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 64), t92);
            gm_b16_8 t94 = gm_f_format_08c4erh_sso7d0d((void *)NULL, cx, NULL, &t93);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t95 = GM_LD(gm_b16_8, ((uint8_t *)&t94));
            gm_t4gut2c9fj1kt t96;
            gm_f_error_s6hn871_sso7d0d((void *)&t96, (void *)NULL, cx, NULL, t87, t95);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l12 = t96;
        }
        {
            void * t97 = (void *)((uint8_t *)&F.l12);
            gm_b16_8 t98 = gm_l10;
            gm_b16_8 t99 = gm_l7;
            gm_t6j6smj7qoctu t100;
            GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t98);
            GM_ST(gm_b16_8, ((uint8_t *)&t100 + 16), t99);
            gm_b16_8 t101 = gm_f_format_7her5m9_sso7d0d((void *)NULL, cx, NULL, &t100);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
            gm_tl874t2atnlh3 t103 = gm_l4;
            gm_b16_8 t104 = gm_l10;
            gm_b16_8 t105 = gm_l7;
            gm_t6j6smj7qoctu t106;
            GM_ST(gm_b16_8, ((uint8_t *)&t106 + 0), t104);
            GM_ST(gm_b16_8, ((uint8_t *)&t106 + 16), t105);
            gm_b16_8 t107 = gm_f_format_ahgk48j_sso7d0d((void *)NULL, cx, NULL, &t106);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t108 = GM_LD(gm_b16_8, ((uint8_t *)&t107));
            gm_b0_1 t109 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t97, t102, t103, t108);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memmove(((uint8_t *)&F.l15), ((uint8_t *)&F.l12), 184);
        }
    } else {
        uint8_t t110 = gm_l6;
        if (t110) {
            gm_b16_8 t111;
            GM_ST(void *, (uint8_t *)&t111, (void *)(gm_sida59h6mlkuj));
            GM_ST(uintptr_t, (uint8_t *)&t111 + 8, (uintptr_t)(31));
            gm_l13 = t111;
        } else {
            gm_b16_8 t112;
            GM_ST(void *, (uint8_t *)&t112, (void *)(gm_skqd6sribr4qj));
            GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(31));
            gm_l13 = t112;
        }
        {
            gm_tl874t2atnlh3 t113 = gm_l4;
            gm_b16_8 t114 = gm_l10;
            gm_b16_8 t115 = GM_LD(gm_b16_8, ((uint8_t *)a3));
            gm_b16_8 t116 = gm_l13;
            gm_b16_8 t117 = gm_l11;
            gm_b16_8 t118 = gm_l10;
            gm_b16_8 t119 = gm_l7;
            gm_b16_8 t120 = gm_l10;
            gm_th2d9c7aju8hp t121;
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 0), t114);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 16), t115);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 32), t116);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 48), t117);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 64), t118);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 80), t119);
            GM_ST(gm_b16_8, ((uint8_t *)&t121 + 96), t120);
            gm_b16_8 t122 = gm_f_format_ska3sag_sso7d0d((void *)NULL, cx, NULL, &t121);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t123 = GM_LD(gm_b16_8, ((uint8_t *)&t122));
            gm_t4gut2c9fj1kt t124;
            gm_f_error_s6hn871_sso7d0d((void *)&t124, (void *)NULL, cx, NULL, t113, t123);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l14 = t124;
        }
        {
            void * t125 = (void *)((uint8_t *)&F.l14);
            gm_b16_8 t126 = gm_l7;
            gm_b16_8 t127 = gm_l10;
            gm_t6j6smj7qoctu t128;
            GM_ST(gm_b16_8, ((uint8_t *)&t128 + 0), t126);
            GM_ST(gm_b16_8, ((uint8_t *)&t128 + 16), t127);
            gm_b16_8 t129 = gm_f_format_i5q75si_sso7d0d((void *)NULL, cx, NULL, &t128);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&t129));
            gm_tl874t2atnlh3 t131 = gm_l4;
            gm_b16_8 t132 = gm_l7;
            gm_b16_8 t133 = gm_l10;
            gm_t6j6smj7qoctu t134;
            GM_ST(gm_b16_8, ((uint8_t *)&t134 + 0), t132);
            GM_ST(gm_b16_8, ((uint8_t *)&t134 + 16), t133);
            gm_b16_8 t135 = gm_f_format_0o3uitj_sso7d0d((void *)NULL, cx, NULL, &t134);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&t135));
            gm_b0_1 t137 = gm_f_add_fix_0gkcr4c_sso7d0d((void *)NULL, cx, NULL, t125, t130, t131, t136);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            memmove(((uint8_t *)&F.l15), ((uint8_t *)&F.l14), 184);
        }
    }
    {
        memmove(((uint8_t *)&F.l15), ((uint8_t *)&F.l15), 184);
    }
    {
        void * t138 = gm_l0;
        void * t139 = GM_LD(void *, (((uint8_t *)t138) + 384));
        gm_b0_1 t140 = gm_f_emit_dph5v1e_sso7d0d((void *)NULL, cx, NULL, t139, &(*(gm_t4gut2c9fj1kt *)((uint8_t *)&F.l15)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t141 = gm_l0;
    void * t142 = GM_LD(void *, (((uint8_t *)t141) + 384));
    gm_tl874t2atnlh3 t143 = gm_l4;
    void * t144 = gm_f_error_expr_o6qt7e2_sso7d0d((void *)NULL, cx, NULL, t142, t143);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t144;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_literal_default_b5porrp(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_literal_default_b5porrp F;
    void * gm_l0; /* d */
    void * gm_l1; /* e */
    void * gm_l2; /* inner */
    void * gm_l3; /* x */
    GM_STACK_CHECK_SHALLOW(&F, 114u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    void * t13 = gm_l0;
    gm_l1 = t13;
    {
        for (;;) {
            void * t14 = gm_l1;
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t14) + 8) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)9ULL));
            if (!t16) {
                goto gm_lb1;
            }
            void * t17 = GM_LD(void *, ((((uint8_t *)t14) + 8) + 8));
            gm_l2 = t17;
            {
                void * t18 = gm_l2;
                gm_l1 = t18;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        {
            void * t19 = gm_l1;
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)12ULL));
            if (!t21) {
                goto gm_lb5;
            }
            uint8_t t22 = GM_LD(uint8_t, (((((uint8_t *)t19) + 8) + 8) + 0));
            uint8_t t23 = (uint8_t)(t22 == ((uint8_t)0ULL));
            if (!t23) {
                goto gm_lb5;
            }
            void * t24 = GM_LD(void *, (((((uint8_t *)t19) + 8) + 8) + 8));
            gm_l3 = t24;
            void * t25 = gm_l3;
            gm_l1 = t25;
            goto gm_lb4;
        }
gm_lb5:;
    }
gm_lb4:;
    void * t26 = gm_l1;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)0ULL));
            if (!t28) {
                goto gm_lb7;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb6;
        }
gm_lb7:;
        {
            uint8_t t29 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)1ULL));
            if (!t30) {
                goto gm_lb8;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb6;
        }
gm_lb8:;
        {
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)3ULL));
            if (!t32) {
                goto gm_lb9;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb6;
        }
gm_lb9:;
        {
            uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)4ULL));
            if (!t34) {
                goto gm_lb10;
            }
            gm_l4 = ((uint8_t)1);
            goto gm_lb6;
        }
gm_lb10:;
        {
            gm_l4 = ((uint8_t)0);
            goto gm_lb6;
        }
gm_lb11:;
        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 375, 5);
    }
gm_lb6:;
    uint8_t t35 = gm_l4;
    F.ret = t35;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_same_kind_i0329tq(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_same_kind_i0329tq F;
    void * gm_l0; /* tys */
    gm_t88rcucg1b7uk gm_l1; /* a */
    gm_t88rcucg1b7uk gm_l2; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 288u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    uint8_t gm_l3;
    gm_tgepqu6jc57fg gm_l4;
    {
        void * t11 = gm_l0;
        gm_t88rcucg1b7uk t12 = gm_l1;
        gm_tlehlk3mrhb8h t13;
        gm_f_kind_jcnt4hm((void *)&t13, t11, GM_CONV(gm_csguankko4lmhd, t12));
        void * t14 = gm_l0;
        gm_t88rcucg1b7uk t15 = gm_l2;
        gm_tlehlk3mrhb8h t16;
        gm_f_kind_jcnt4hm((void *)&t16, t14, GM_CONV(gm_csguankko4lmhd, t15));
        GM_ST(gm_tlehlk3mrhb8h, ((uint8_t *)&gm_l4 + 0), t13);
        GM_ST(gm_tlehlk3mrhb8h, ((uint8_t *)&gm_l4 + 56), t16);
    }
    {
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)12ULL));
            if (!t18) {
                goto gm_lb2;
            }
            uint8_t t19 = GM_LD(uint8_t, ((((uint8_t *)&gm_l4) + 56) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)12ULL));
            if (!t20) {
                goto gm_lb2;
            }
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            {
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)11ULL));
                    if (!t22) {
                        goto gm_lb5;
                    }
                    uint8_t t23 = GM_LD(uint8_t, ((((uint8_t *)&gm_l4) + 56) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)11ULL));
                    if (!t24) {
                        goto gm_lb5;
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t26 = (uint8_t)(t25 == ((uint8_t)20ULL));
                    if (!t26) {
                        goto gm_lb6;
                    }
                    uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)&gm_l4) + 56) + 0));
                    uint8_t t28 = (uint8_t)(t27 == ((uint8_t)20ULL));
                    if (!t28) {
                        goto gm_lb6;
                    }
                    goto gm_lb4;
                }
gm_lb6:;
                {
                    uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t30 = (uint8_t)(t29 == ((uint8_t)11ULL));
                    if (!t30) {
                        goto gm_lb7;
                    }
                    uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)&gm_l4) + 56) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)20ULL));
                    if (!t32) {
                        goto gm_lb7;
                    }
                    goto gm_lb4;
                }
gm_lb7:;
                {
                    uint8_t t33 = GM_LD(uint8_t, (((uint8_t *)&gm_l4) + 0));
                    uint8_t t34 = (uint8_t)(t33 == ((uint8_t)20ULL));
                    if (!t34) {
                        goto gm_lb8;
                    }
                    uint8_t t35 = GM_LD(uint8_t, ((((uint8_t *)&gm_l4) + 56) + 0));
                    uint8_t t36 = (uint8_t)(t35 == ((uint8_t)11ULL));
                    if (!t36) {
                        goto gm_lb8;
                    }
                    goto gm_lb4;
                }
gm_lb8:;
                goto gm_lb3;
            }
gm_lb4:;
            gm_l3 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            gm_l3 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb9:;
        gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 219, 57);
    }
gm_lb1:;
    uint8_t t37 = gm_l3;
    F.ret = t37;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_spread_fill_c0kc3v9(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_spread_fill_c0kc3v9 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    void * gm_l4; /* tys */
    void * gm_l5; /* v */
    gm_t88rcucg1b7uk gm_l6; /* vt */
    uint8_t gm_l7; /* spreads */
    GM_STACK_CHECK(&F, 494u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    gm_th2lqbo77pvsc gm_l13;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t15 = (!(t14 == ((uint64_t)1ULL)));
    if (t15) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        {
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t17, gm_src7nt72u848oha, 195, 18);
                uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t16) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                uint8_t t19 = (uint8_t)(t18 == ((uint8_t)2ULL));
                if (!t19) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)t16) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            }
            void * t20 = gm_l0;
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
            void * t22 = (void *)(((uint8_t *)t21) + 8);
            gm_l4 = t22;
            void * t23 = gm_l0;
            void * t24 = (void *)((uint8_t *)&F.l3);
            gm_t88rcucg1b7uk t25 = gm_l2;
            gm_tkn42u7na3t81 t26;
            GM_ST(uint8_t, (uint8_t *)&t26 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t26 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t26), t25);
            ((uint8_t *)&t26)[4] = 1;
            void * t27 = gm_f_expr_vmp704u((void *)NULL, cx, NULL, t23, t24, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t27;
            void * t28 = gm_l0;
            void * t29 = (void *)(((uint8_t *)t28) + 440);
            void * t30 = gm_l0;
            void * t31 = GM_LD(void *, (((uint8_t *)t30) + 384));
            void * t32 = gm_l5;
            gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t32));
            gm_t88rcucg1b7uk t34 = gm_f_resolve_t2kal61((void *)NULL, cx, NULL, t29, t31, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t34;
            {
                void * t35 = gm_l4;
                gm_t88rcucg1b7uk t36 = gm_l6;
                gm_f_kind_jcnt4hm((void *)&gm_l9, t35, GM_CONV(gm_csguankko4lmhd, t36));
            }
            {
                {
                    {
                        {
                            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)12ULL));
                            if (!t38) {
                                goto gm_lb6;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)11ULL));
                            if (!t40) {
                                goto gm_lb7;
                            }
                            goto gm_lb5;
                        }
gm_lb7:;
                        {
                            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)20ULL));
                            if (!t42) {
                                goto gm_lb8;
                            }
                            goto gm_lb5;
                        }
gm_lb8:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t43 = gm_l4;
                    gm_t88rcucg1b7uk t44 = gm_l6;
                    uint8_t t45 = gm_f_has_infer_3o82a0b(t43, GM_CONV(gm_csguankko4lmhd, t44));
                    if (t45) {
                        void * t46 = gm_l4;
                        gm_t88rcucg1b7uk t47 = gm_l6;
                        gm_t88rcucg1b7uk t48 = gm_l2;
                        uint8_t t49 = gm_f_same_kind_i0329tq(t46, GM_CONV(gm_csguankko4lmhd, t47), GM_CONV(gm_csguankko4lmhd, t48));
                        uint8_t t50 = (uint8_t)!t49;
                        gm_l10 = t50;
                    } else {
                        gm_t88rcucg1b7uk t51 = gm_l6;
                        gm_t88rcucg1b7uk t52 = gm_l2;
                        uint8_t t53 = (!gm_eq9m6mvtmgde(((uint8_t *)&t51), ((uint8_t *)&t52)));
                        if (t53) {
                            void * t54 = gm_l0;
                            gm_t88rcucg1b7uk t55 = gm_l6;
                            gm_t88rcucg1b7uk t56 = gm_l2;
                            gm_f_coercion_steps_ibqvhta((void *)&gm_l13, (void *)NULL, cx, NULL, t54, t55, t56);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                {
                                    uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                                    if (t57) {
                                        goto gm_lb10;
                                    }
                                    gm_l12 = ((uint8_t)1);
                                    goto gm_lb9;
                                }
gm_lb10:;
                                {
                                    gm_l12 = ((uint8_t)0);
                                    goto gm_lb9;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 206, 36);
                            }
gm_lb9:;
                            uint8_t t58 = gm_l12;
                            gm_l11 = t58;
                        } else {
                            gm_l11 = ((uint8_t)0);
                        }
                        uint8_t t59 = gm_l11;
                        gm_l10 = t59;
                    }
                    uint8_t t60 = gm_l10;
                    gm_l7 = t60;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l7 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 199, 16);
            }
gm_lb3:;
            uint8_t t61 = gm_l7;
            if (t61) {
                {
                    void * t62 = gm_l0;
                    uint32_t t63 = GM_LD(uint32_t, ((uint8_t *)&F.l3));
                    gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l3) + 80));
                    void * t65 = gm_l5;
                    gm_t6f9getr6gcpr t66;
                    GM_ST(uint32_t, ((uint8_t *)&t66 + 0), t63);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t66 + 4), t64);
                    GM_ST(void *, ((uint8_t *)&t66 + 16), t65);
                    gm_t6o9qfcuqmagd t67;
                    GM_ST(uint8_t, (uint8_t *)&t67 + 25, 0);
                    GM_ST(uint16_t, (uint8_t *)&t67 + 26, 0);
                    GM_ST(uint32_t, (uint8_t *)&t67 + 28, 0);
                    GM_ST(gm_t6f9getr6gcpr, ((uint8_t *)&t67), t66);
                    ((uint8_t *)&t67)[24] = 1;
                    GM_ST(gm_t6o9qfcuqmagd, (((uint8_t *)t62) + 728), t67);
                }
                F.ret = ((void *)0);
                goto gm_fret;
            }
            void * t68 = gm_l0;
            void * t69 = gm_l5;
            gm_t88rcucg1b7uk t70 = gm_l2;
            void * t71 = gm_f_coerce_sudc6c1((void *)NULL, cx, NULL, t68, t69, t70);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t71;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((void *)0);
        goto gm_fret;
        gm_l8 = ((void *)0);
    }
gm_lb1:;
    void * t72 = gm_l8;
    F.ret = t72;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void * gm_f_spread_fill_c0kc3v9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_t88rcucg1b7uk a2) {
    struct gm_fr_spread_fill_c0kc3v9 F;
    void * gm_l0; /* cx */
    gm_b16_8 gm_l1; /* args */
    gm_t88rcucg1b7uk gm_l2; /* elem */
    void * gm_l4; /* tys */
    void * gm_l5; /* v */
    gm_t88rcucg1b7uk gm_l6; /* vt */
    uint8_t gm_l7; /* spreads */
    GM_STACK_CHECK(&F, 494u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    void * gm_l8;
    gm_tlehlk3mrhb8h gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    gm_th2lqbo77pvsc gm_l13;
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
    uint8_t t15 = (!(t14 == ((uint64_t)1ULL)));
    if (t15) {
        F.ret = ((void *)0);
        goto gm_fret;
    }
    {
        {
            {
                void * t16 = GM_LD(void *, ((uint8_t *)&gm_l1));
                uint64_t t17 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
                if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t17)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t17, gm_src7nt72u848oha, 195, 18);
                uint8_t t18 = GM_LD(uint8_t, ((((uint8_t *)t16) + (uintptr_t)((uint64_t)0ULL) * 152) + 0));
                uint8_t t19 = (uint8_t)(t18 == ((uint8_t)2ULL));
                if (!t19) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)t16) + (uintptr_t)((uint64_t)0ULL) * 152) + 8), 96);
            }
            void * t20 = gm_l0;
            void * t21 = GM_LD(void *, (((uint8_t *)t20) + 384));
            void * t22 = (void *)(((uint8_t *)t21) + 8);
            gm_l4 = t22;
            void * t23 = gm_l0;
            void * t24 = (void *)((uint8_t *)&F.l3);
            gm_t88rcucg1b7uk t25 = gm_l2;
            gm_tkn42u7na3t81 t26;
            GM_ST(uint8_t, (uint8_t *)&t26 + 5, 0);
            GM_ST(uint16_t, (uint8_t *)&t26 + 6, 0);
            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t26), t25);
            ((uint8_t *)&t26)[4] = 1;
            void * t27 = gm_f_expr_vmp704u_sso7d0d((void *)NULL, cx, NULL, t23, t24, t26);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l5 = t27;
            void * t28 = gm_l0;
            void * t29 = (void *)(((uint8_t *)t28) + 440);
            void * t30 = gm_l0;
            void * t31 = GM_LD(void *, (((uint8_t *)t30) + 384));
            void * t32 = gm_l5;
            gm_t88rcucg1b7uk t33 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t32));
            gm_t88rcucg1b7uk t34 = gm_f_resolve_t2kal61_sso7d0d((void *)NULL, cx, NULL, t29, t31, t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l6 = t34;
            {
                void * t35 = gm_l4;
                gm_t88rcucg1b7uk t36 = gm_l6;
                gm_f_kind_jcnt4hm((void *)&gm_l9, t35, GM_CONV(gm_csguankko4lmhd, t36));
            }
            {
                {
                    {
                        {
                            uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)12ULL));
                            if (!t38) {
                                goto gm_lb6;
                            }
                            goto gm_lb5;
                        }
gm_lb6:;
                        {
                            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)11ULL));
                            if (!t40) {
                                goto gm_lb7;
                            }
                            goto gm_lb5;
                        }
gm_lb7:;
                        {
                            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l9) + 0));
                            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)20ULL));
                            if (!t42) {
                                goto gm_lb8;
                            }
                            goto gm_lb5;
                        }
gm_lb8:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    void * t43 = gm_l4;
                    gm_t88rcucg1b7uk t44 = gm_l6;
                    uint8_t t45 = gm_f_has_infer_3o82a0b(t43, GM_CONV(gm_csguankko4lmhd, t44));
                    if (t45) {
                        void * t46 = gm_l4;
                        gm_t88rcucg1b7uk t47 = gm_l6;
                        gm_t88rcucg1b7uk t48 = gm_l2;
                        uint8_t t49 = gm_f_same_kind_i0329tq(t46, GM_CONV(gm_csguankko4lmhd, t47), GM_CONV(gm_csguankko4lmhd, t48));
                        uint8_t t50 = (uint8_t)!t49;
                        gm_l10 = t50;
                    } else {
                        gm_t88rcucg1b7uk t51 = gm_l6;
                        gm_t88rcucg1b7uk t52 = gm_l2;
                        uint8_t t53 = (!gm_eq9m6mvtmgde(((uint8_t *)&t51), ((uint8_t *)&t52)));
                        if (t53) {
                            void * t54 = gm_l0;
                            gm_t88rcucg1b7uk t55 = gm_l6;
                            gm_t88rcucg1b7uk t56 = gm_l2;
                            gm_f_coercion_steps_ibqvhta_sso7d0d((void *)&gm_l13, (void *)NULL, cx, NULL, t54, t55, t56);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                {
                                    uint8_t t57 = (uint8_t)((((uint8_t *)&gm_l13))[16] != 0);
                                    if (t57) {
                                        goto gm_lb10;
                                    }
                                    gm_l12 = ((uint8_t)1);
                                    goto gm_lb9;
                                }
gm_lb10:;
                                {
                                    gm_l12 = ((uint8_t)0);
                                    goto gm_lb9;
                                }
gm_lb11:;
                                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 206, 36);
                            }
gm_lb9:;
                            uint8_t t58 = gm_l12;
                            gm_l11 = t58;
                        } else {
                            gm_l11 = ((uint8_t)0);
                        }
                        uint8_t t59 = gm_l11;
                        gm_l10 = t59;
                    }
                    uint8_t t60 = gm_l10;
                    gm_l7 = t60;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    gm_l7 = ((uint8_t)0);
                    goto gm_lb3;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 199, 16);
            }
gm_lb3:;
            uint8_t t61 = gm_l7;
            if (t61) {
                {
                    void * t62 = gm_l0;
                    uint32_t t63 = GM_LD(uint32_t, ((uint8_t *)&F.l3));
                    gm_tl874t2atnlh3 t64 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l3) + 80));
                    void * t65 = gm_l5;
                    gm_t6f9getr6gcpr t66;
                    GM_ST(uint32_t, ((uint8_t *)&t66 + 0), t63);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t66 + 4), t64);
                    GM_ST(void *, ((uint8_t *)&t66 + 16), t65);
                    gm_t6o9qfcuqmagd t67;
                    GM_ST(uint8_t, (uint8_t *)&t67 + 25, 0);
                    GM_ST(uint16_t, (uint8_t *)&t67 + 26, 0);
                    GM_ST(uint32_t, (uint8_t *)&t67 + 28, 0);
                    GM_ST(gm_t6f9getr6gcpr, ((uint8_t *)&t67), t66);
                    ((uint8_t *)&t67)[24] = 1;
                    GM_ST(gm_t6o9qfcuqmagd, (((uint8_t *)t62) + 728), t67);
                }
                F.ret = ((void *)0);
                goto gm_fret;
            }
            void * t68 = gm_l0;
            void * t69 = gm_l5;
            gm_t88rcucg1b7uk t70 = gm_l2;
            void * t71 = gm_f_coerce_sudc6c1_sso7d0d((void *)NULL, cx, NULL, t68, t69, t70);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l8 = t71;
            goto gm_lb1;
        }
gm_lb2:;
        F.ret = ((void *)0);
        goto gm_fret;
        gm_l8 = ((void *)0);
    }
gm_lb1:;
    void * t72 = gm_l8;
    F.ret = t72;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_spread_source_fields_5csral7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2) {
    struct gm_fr_spread_source_fields_5csral7 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* vt */
    void * gm_l2; /* e */
    gm_b16_8 gm_l4; /* elems */
    gm_b16_8 gm_l5; /* names */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    gm_b16_8 gm_l9; /* n */
    gm_b16_8 gm_l10; /* fs */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 880u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l14;
    gm_tf1bjg81u0glv gm_l15;
    gm_th2lqbo77pvsc gm_l16;
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_7gsrufb((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t14;
    }
    {
        {
            {
                void * t15 = gm_l0;
                void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
                void * t17 = (void *)(((uint8_t *)t16) + 8);
                gm_t88rcucg1b7uk t18 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l14, t17, GM_CONV(gm_csguankko4lmhd, t18));
            }
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)12ULL));
            if (!t20) {
                goto gm_lb2;
            }
            gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
            gm_l4 = t21;
            gm_b16_8 t22 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l14) + 8) + 16));
            gm_l5 = t22;
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t24 = (t23 > ((uint64_t)0ULL));
            if (!t24) {
                goto gm_lb2;
            }
            gm_b16_8 t25 = gm_l5;
            gm_l6 = t25;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t26 = gm_l7;
                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t28 = (t26 < t27);
                    if (!t28) {
                        goto gm_lb3;
                    }
                    {
                        uint64_t t29 = gm_l7;
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t32 = gm_l7;
                        gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t30) + (uintptr_t)t32 * 16));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l15 + 0), t29);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l15 + 8), t33);
                        {
                            {
                                uint64_t t34 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                                gm_l8 = t34;
                                gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                                gm_l9 = t35;
                                void * t36 = (void *)((uint8_t *)&F.l3);
                                gm_b16_8 t37 = gm_l9;
                                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t40 = gm_l8;
                                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_src7nt72u848oha, 65, 74);
                                gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t38) + (uintptr_t)t40 * 4));
                                gm_tep2drsl9408b t42;
                                GM_ST(uint32_t, (uint8_t *)&t42 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t37);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t42 + 16), t41);
                                gm_b0_1 t43 = gm_f_push_lnebar3((void *)NULL, cx, NULL, t36, &t42);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 65, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t44 = gm_l7;
                    uint64_t t45 = (uint64_t)((uint64_t)t44 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t45;
                }
            }
gm_lb3:;
            {
                gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t46);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t47 = gm_l0;
        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 384));
        gm_t88rcucg1b7uk t49 = gm_l1;
        gm_f_struct_fields_chqu3it((void *)&gm_l16, t48, GM_CONV(gm_csguankko4lmhd, t49));
    }
    uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
    if (t50) {
        gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
        gm_l10 = t51;
    } else {
        void * t52 = gm_l0;
        void * t53 = GM_LD(void *, (((uint8_t *)t52) + 384));
        void * t54 = (void *)(((uint8_t *)t53) + 8);
        gm_t88rcucg1b7uk t55 = gm_l1;
        uint8_t t56 = gm_f_is_error_8k27gd1(t54, GM_CONV(gm_csguankko4lmhd, t55));
        uint8_t t57 = (uint8_t)!t56;
        if (t57) {
            void * t58 = gm_l0;
            void * t59 = gm_l2;
            gm_tl874t2atnlh3 t60 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t59) + 80));
            void * t61 = gm_l0;
            gm_t88rcucg1b7uk t62 = gm_l1;
            gm_b16_8 t63 = gm_f_show_fsnl6fa((void *)NULL, cx, NULL, t61, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t64;
            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t63);
            gm_b16_8 t65 = gm_f_format_a07tfib((void *)NULL, cx, NULL, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
            gm_b0_1 t67 = gm_f_error_9huj44a((void *)NULL, cx, NULL, t58, t60, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    gm_b16_8 t68 = gm_l10;
    gm_l11 = t68;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t69 = gm_l12;
            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t71 = (t69 < t70);
            if (!t71) {
                goto gm_lb8;
            }
            {
                void * t72 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t74 = gm_l12;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)t72) + (uintptr_t)t74 * 40), 40);
                        }
                        {
                            void * t75 = (void *)((uint8_t *)&F.l3);
                            gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                            gm_t88rcucg1b7uk t77 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l13) + 16));
                            gm_tep2drsl9408b t78;
                            GM_ST(uint32_t, (uint8_t *)&t78 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t78 + 0), t76);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t78 + 16), t77);
                            gm_b0_1 t79 = gm_f_push_lnebar3((void *)NULL, cx, NULL, t75, &t78);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 72, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t80 = gm_l12;
            uint64_t t81 = (uint64_t)((uint64_t)t80 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t81;
        }
    }
gm_lb8:;
    {
        gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t82);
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
__attribute__((aligned(4))) void gm_f_spread_source_fields_5csral7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2) {
    struct gm_fr_spread_source_fields_5csral7 F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* vt */
    void * gm_l2; /* e */
    gm_b16_8 gm_l4; /* elems */
    gm_b16_8 gm_l5; /* names */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    gm_b16_8 gm_l9; /* n */
    gm_b16_8 gm_l10; /* fs */
    gm_b16_8 gm_l11; /* <tmp> */
    uint64_t gm_l12; /* <tmp> */
    GM_STACK_CHECK(&F, 880u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l14;
    gm_tf1bjg81u0glv gm_l15;
    gm_th2lqbo77pvsc gm_l16;
    {
        gm_trqfvmjtt4sij t14;
        gm_f_list_7gsrufb_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t14;
    }
    {
        {
            {
                void * t15 = gm_l0;
                void * t16 = GM_LD(void *, (((uint8_t *)t15) + 384));
                void * t17 = (void *)(((uint8_t *)t16) + 8);
                gm_t88rcucg1b7uk t18 = gm_l1;
                gm_f_kind_jcnt4hm((void *)&gm_l14, t17, GM_CONV(gm_csguankko4lmhd, t18));
            }
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l14) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)12ULL));
            if (!t20) {
                goto gm_lb2;
            }
            gm_b16_8 t21 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l14) + 8));
            gm_l4 = t21;
            gm_b16_8 t22 = GM_LD(gm_b16_8, ((((uint8_t *)&gm_l14) + 8) + 16));
            gm_l5 = t22;
            uint64_t t23 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
            uint8_t t24 = (t23 > ((uint64_t)0ULL));
            if (!t24) {
                goto gm_lb2;
            }
            gm_b16_8 t25 = gm_l5;
            gm_l6 = t25;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t26 = gm_l7;
                    uint64_t t27 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t28 = (t26 < t27);
                    if (!t28) {
                        goto gm_lb3;
                    }
                    {
                        uint64_t t29 = gm_l7;
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t32 = gm_l7;
                        gm_b16_8 t33 = GM_LD(gm_b16_8, (((uint8_t *)t30) + (uintptr_t)t32 * 16));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l15 + 0), t29);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l15 + 8), t33);
                        {
                            {
                                uint64_t t34 = GM_LD(uint64_t, ((uint8_t *)&gm_l15));
                                gm_l8 = t34;
                                gm_b16_8 t35 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                                gm_l9 = t35;
                                void * t36 = (void *)((uint8_t *)&F.l3);
                                gm_b16_8 t37 = gm_l9;
                                void * t38 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                uint64_t t39 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                uint64_t t40 = gm_l8;
                                if ((uintptr_t)t40 >= (uintptr_t)(t39)) gm_trap_index((uintptr_t)t40, t39, gm_src7nt72u848oha, 65, 74);
                                gm_t88rcucg1b7uk t41 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t38) + (uintptr_t)t40 * 4));
                                gm_tep2drsl9408b t42;
                                GM_ST(uint32_t, (uint8_t *)&t42 + 20, 0);
                                GM_ST(gm_b16_8, ((uint8_t *)&t42 + 0), t37);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t42 + 16), t41);
                                gm_b0_1 t43 = gm_f_push_lnebar3_sso7d0d((void *)NULL, cx, NULL, t36, &t42);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 65, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t44 = gm_l7;
                    uint64_t t45 = (uint64_t)((uint64_t)t44 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t45;
                }
            }
gm_lb3:;
            {
                gm_b16_8 t46 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t46);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t47 = gm_l0;
        void * t48 = GM_LD(void *, (((uint8_t *)t47) + 384));
        gm_t88rcucg1b7uk t49 = gm_l1;
        gm_f_struct_fields_chqu3it((void *)&gm_l16, t48, GM_CONV(gm_csguankko4lmhd, t49));
    }
    uint8_t t50 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
    if (t50) {
        gm_b16_8 t51 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
        gm_l10 = t51;
    } else {
        void * t52 = gm_l0;
        void * t53 = GM_LD(void *, (((uint8_t *)t52) + 384));
        void * t54 = (void *)(((uint8_t *)t53) + 8);
        gm_t88rcucg1b7uk t55 = gm_l1;
        uint8_t t56 = gm_f_is_error_8k27gd1(t54, GM_CONV(gm_csguankko4lmhd, t55));
        uint8_t t57 = (uint8_t)!t56;
        if (t57) {
            void * t58 = gm_l0;
            void * t59 = gm_l2;
            gm_tl874t2atnlh3 t60 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t59) + 80));
            void * t61 = gm_l0;
            gm_t88rcucg1b7uk t62 = gm_l1;
            gm_b16_8 t63 = gm_f_show_fsnl6fa_sso7d0d((void *)NULL, cx, NULL, t61, t62);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tnpifv20irnph t64;
            GM_ST(gm_b16_8, ((uint8_t *)&t64 + 0), t63);
            gm_b16_8 t65 = gm_f_format_a07tfib_sso7d0d((void *)NULL, cx, NULL, t64);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&t65));
            gm_b0_1 t67 = gm_f_error_9huj44a_sso7d0d((void *)NULL, cx, NULL, t58, t60, t66);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    gm_b16_8 t68 = gm_l10;
    gm_l11 = t68;
    gm_l12 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t69 = gm_l12;
            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
            uint8_t t71 = (t69 < t70);
            if (!t71) {
                goto gm_lb8;
            }
            {
                void * t72 = GM_LD(void *, ((uint8_t *)&gm_l11));
                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l11) + 8));
                uint64_t t74 = gm_l12;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l13), (((uint8_t *)t72) + (uintptr_t)t74 * 40), 40);
                        }
                        {
                            void * t75 = (void *)((uint8_t *)&F.l3);
                            gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                            gm_t88rcucg1b7uk t77 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l13) + 16));
                            gm_tep2drsl9408b t78;
                            GM_ST(uint32_t, (uint8_t *)&t78 + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&t78 + 0), t76);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t78 + 16), t77);
                            gm_b0_1 t79 = gm_f_push_lnebar3_sso7d0d((void *)NULL, cx, NULL, t75, &t78);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb11;
                    }
gm_lb12:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 72, 5);
                }
gm_lb11:;
            }
gm_lb10:;
            uint64_t t80 = gm_l12;
            uint64_t t81 = (uint64_t)((uint64_t)t80 + (uint64_t)((uint64_t)1ULL));
            gm_l12 = t81;
        }
    }
gm_lb8:;
    {
        gm_b16_8 t82 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t82);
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
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_strip_wrappers_e5thpib(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_strip_wrappers_e5thpib F;
    void * gm_l0; /* cx */
    gm_t88rcucg1b7uk gm_l1; /* t0 */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t88rcucg1b7uk gm_l3; /* i */
    gm_t88rcucg1b7uk gm_l4; /* ok */
    GM_STACK_CHECK_SHALLOW(&F, 144u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_tlehlk3mrhb8h gm_l5;
    gm_t88rcucg1b7uk t9 = gm_l1;
    gm_l2 = t9;
    {
        for (;;) {
            if (!((uint8_t)1)) {
                goto gm_lb1;
            }
            {
                void * t10 = gm_l0;
                void * t11 = GM_LD(void *, (((uint8_t *)t10) + 384));
                void * t12 = (void *)(((uint8_t *)t11) + 8);
                gm_t88rcucg1b7uk t13 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l5, t12, GM_CONV(gm_csguankko4lmhd, t13));
                {
                    {
                        uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t15 = (uint8_t)(t14 == ((uint8_t)13ULL));
                        if (!t15) {
                            goto gm_lb5;
                        }
                        gm_t88rcucg1b7uk t16 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l5) + 8));
                        gm_l3 = t16;
                        gm_t88rcucg1b7uk t17 = gm_l3;
                        gm_l2 = t17;
                        goto gm_lb4;
                    }
gm_lb5:;
                    {
                        uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                        uint8_t t19 = (uint8_t)(t18 == ((uint8_t)14ULL));
                        if (!t19) {
                            goto gm_lb6;
                        }
                        gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l5) + 8) + 4));
                        gm_l4 = t20;
                        gm_t88rcucg1b7uk t21 = gm_l4;
                        gm_l2 = t21;
                        goto gm_lb4;
                    }
gm_lb6:;
                    {
                        gm_t88rcucg1b7uk t22 = gm_l2;
                        F.ret = t22;
                        goto gm_fret;
                    }
gm_lb7:;
                    gm_trap("no match arm matched the scrutinee", gm_src7nt72u848oha, 9, 9);
                }
gm_lb4:;
            }
gm_lb3:;
        }
    }
gm_lb1:;
gm_fret:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
gm_fprop:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
}
