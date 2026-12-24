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
typedef struct gm_cseahvg8v7p0vs { uint32_t f0; uint32_t f1; uint32_t f2; } gm_cseahvg8v7p0vs;
typedef struct gm_csguankko4lmhd { uint32_t f0; } gm_csguankko4lmhd;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint32_t f0; uint8_t f1; uint8_t pe[3]; } gm_t9805qtonbsag;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { void * f0; void * f1; void * f2; uint8_t f3; uint8_t pe[7]; } gm_tao63pk3r18v5;
typedef struct { void * f0; void * f1; void * f2; } gm_tbbqefuhv2r8h;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[7]; void * f1; } gm_tgtub0v94d5u5;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint8_t f0; uint8_t f1; } gm_tqs5p4n2tq19v;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t pe[4]; } gm_t08olq97rscn3;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_b16_8 f3; } gm_t26d2uc07m5o2;
typedef struct { gm_tl874t2atnlh3 f0; gm_tl874t2atnlh3 f1; } gm_t2p74ki8sl4an;
typedef struct { void * f0; gm_t9805qtonbsag f1; void * f2; } gm_t3dcoc7077t1q;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; uint64_t f1; uint64_t f2; uint64_t f3; gm_t3mf58gv9kf3n f4; } gm_t4c7ipjj9s3fp;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_tl874t2atnlh3 f2; void * f3; gm_t9805qtonbsag f4; uint8_t f5; uint8_t pe[7]; } gm_t5v0c8ia6a5mo;
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; void * f3; } gm_t710lsrq1m8gk;
typedef struct { gm_tcc1rq4n1avb2 f0; uint8_t f1; uint8_t pe[3]; } gm_t736djc66po0l;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9805qtonbsag) == 8 && _Alignof(gm_t9805qtonbsag) == 4 && offsetof(gm_t9805qtonbsag, f0) == 0 && offsetof(gm_t9805qtonbsag, f1) == 4, "layout of `?u32`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_tao63pk3r18v5) == 32 && _Alignof(gm_tao63pk3r18v5) == 8 && offsetof(gm_tao63pk3r18v5, f0) == 0 && offsetof(gm_tao63pk3r18v5, f1) == 8 && offsetof(gm_tao63pk3r18v5, f2) == 16 && offsetof(gm_tao63pk3r18v5, f3) == 24, "layout of `SliceExpr`");
_Static_assert(sizeof(gm_tbbqefuhv2r8h) == 24 && _Alignof(gm_tbbqefuhv2r8h) == 8 && offsetof(gm_tbbqefuhv2r8h, f0) == 0 && offsetof(gm_tbbqefuhv2r8h, f1) == 8 && offsetof(gm_tbbqefuhv2r8h, f2) == 16, "layout of `Arm`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { uint64_t f0; gm_b16_8 f1; } gm_tf1bjg81u0glv;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_b16_8 f3; uint8_t f4; uint8_t pe[7]; } gm_tg9l3k9j9m9b9;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
_Static_assert(sizeof(gm_tgtub0v94d5u5) == 16 && _Alignof(gm_tgtub0v94d5u5) == 8 && offsetof(gm_tgtub0v94d5u5, f0) == 0 && offsetof(gm_tgtub0v94d5u5, f1) == 8, "layout of `(is_const: bool, inner: ^Expr)`");
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; gm_tl874t2atnlh3 f3; } gm_tis7ttivmj935;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_tl874t2atnlh3 f2; uint8_t p3[4]; gm_b16_8 f3; } gm_tllos8achgacq;
typedef struct { uint8_t f0; uint8_t p1[7]; union { void * v0; gm_t3mf58gv9kf3n v1; } f1; } gm_tlr9dp305htm7;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t f2; uint8_t p3[3]; gm_tl874t2atnlh3 f3; gm_t9qkh0rsooc8d f4; uint8_t pe[3]; } gm_tmb01slovb6mb;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
typedef struct { gm_b16_8 f0; void * f1; } gm_tpe1hv3fekn05;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t f2; uint8_t f3; uint8_t pe[2]; } gm_tppdoi1slt2pr;
_Static_assert(sizeof(gm_tqs5p4n2tq19v) == 2 && _Alignof(gm_tqs5p4n2tq19v) == 1 && offsetof(gm_tqs5p4n2tq19v, f0) == 0 && offsetof(gm_tqs5p4n2tq19v, f1) == 1, "layout of `(u8, u8)`");
typedef struct { gm_b16_8 f0; void * f1; void * f2; } gm_trl2khmuphncd;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; gm_tl874t2atnlh3 f2; gm_b16_8 f3; } gm_tt384v6n8ojib;
typedef struct { gm_tl874t2atnlh3 f0; gm_tl874t2atnlh3 f1; uint8_t f2; uint8_t pe[3]; } gm_tt7dbdq4n1egc;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; gm_b16_8 f2; gm_b16_8 f3; gm_tl874t2atnlh3 f4; uint8_t f5; uint8_t pe[3]; } gm_ttdo9s41hoeoa;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; void * f2; gm_t9qkh0rsooc8d f3; uint8_t p4[7]; void * f4; gm_tl874t2atnlh3 f5; uint8_t pe[4]; } gm_tv2uf4leil5hq;
_Static_assert(sizeof(gm_t08olq97rscn3) == 32 && _Alignof(gm_t08olq97rscn3) == 8 && offsetof(gm_t08olq97rscn3, f0) == 0 && offsetof(gm_t08olq97rscn3, f1) == 16, "layout of `File`");
_Static_assert(sizeof(gm_t26d2uc07m5o2) == 48 && _Alignof(gm_t26d2uc07m5o2) == 8 && offsetof(gm_t26d2uc07m5o2, f0) == 0 && offsetof(gm_t26d2uc07m5o2, f1) == 16 && offsetof(gm_t26d2uc07m5o2, f2) == 28 && offsetof(gm_t26d2uc07m5o2, f3) == 32, "layout of `(name: string, span: Span, vis: Visibility, what: string)`");
_Static_assert(sizeof(gm_t2p74ki8sl4an) == 24 && _Alignof(gm_t2p74ki8sl4an) == 4 && offsetof(gm_t2p74ki8sl4an, f0) == 0 && offsetof(gm_t2p74ki8sl4an, f1) == 12, "layout of `(Span, Span)`");
_Static_assert(sizeof(gm_t3dcoc7077t1q) == 24 && _Alignof(gm_t3dcoc7077t1q) == 8 && offsetof(gm_t3dcoc7077t1q, f0) == 0 && offsetof(gm_t3dcoc7077t1q, f1) == 8 && offsetof(gm_t3dcoc7077t1q, f2) == 16, "layout of `ElseExpr`");
typedef struct { gm_tiilmfd16v3fc f0; uint32_t f1; uint8_t pe[4]; } gm_t419mo45g7j0a;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t4c7ipjj9s3fp) == 56 && _Alignof(gm_t4c7ipjj9s3fp) == 8 && offsetof(gm_t4c7ipjj9s3fp, f0) == 0 && offsetof(gm_t4c7ipjj9s3fp, f1) == 16 && offsetof(gm_t4c7ipjj9s3fp, f2) == 24 && offsetof(gm_t4c7ipjj9s3fp, f3) == 32 && offsetof(gm_t4c7ipjj9s3fp, f4) == 40, "layout of `HashMap(TyKind, u32, null, null)`");
_Static_assert(sizeof(gm_t5v0c8ia6a5mo) == 56 && _Alignof(gm_t5v0c8ia6a5mo) == 8 && offsetof(gm_t5v0c8ia6a5mo, f0) == 0 && offsetof(gm_t5v0c8ia6a5mo, f1) == 16 && offsetof(gm_t5v0c8ia6a5mo, f2) == 20 && offsetof(gm_t5v0c8ia6a5mo, f3) == 32 && offsetof(gm_t5v0c8ia6a5mo, f4) == 40 && offsetof(gm_t5v0c8ia6a5mo, f5) == 48, "layout of `ParamInfo`");
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; gm_ts6oqppjh0ba3 f2; gm_ts6oqppjh0ba3 f3; } gm_t6htphat2tk14;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t710lsrq1m8gk) == 40 && _Alignof(gm_t710lsrq1m8gk) == 8 && offsetof(gm_t710lsrq1m8gk, f0) == 0 && offsetof(gm_t710lsrq1m8gk, f1) == 8 && offsetof(gm_t710lsrq1m8gk, f2) == 24 && offsetof(gm_t710lsrq1m8gk, f3) == 32, "layout of `WithExpr`");
_Static_assert(sizeof(gm_t736djc66po0l) == 12 && _Alignof(gm_t736djc66po0l) == 4 && offsetof(gm_t736djc66po0l, f0) == 0 && offsetof(gm_t736djc66po0l, f1) == 8, "layout of `?TermSize`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; } gm_t9ldr1q5hn9fq;
typedef struct { void * f0; uint8_t f1; uint8_t p2[7]; gm_t4c7ipjj9s3fp f2; gm_trqfvmjtt4sij f3; gm_trqfvmjtt4sij f4; gm_t4c7ipjj9s3fp f5; gm_trqfvmjtt4sij f6; } gm_tad8216qc9dro;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tf1bjg81u0glv) == 24 && _Alignof(gm_tf1bjg81u0glv) == 8 && offsetof(gm_tf1bjg81u0glv, f0) == 0 && offsetof(gm_tf1bjg81u0glv, f1) == 8, "layout of `(usize, string)`");
_Static_assert(sizeof(gm_tg9l3k9j9m9b9) == 72 && _Alignof(gm_tg9l3k9j9m9b9) == 8 && offsetof(gm_tg9l3k9j9m9b9, f0) == 0 && offsetof(gm_tg9l3k9j9m9b9, f1) == 16 && offsetof(gm_tg9l3k9j9m9b9, f2) == 32 && offsetof(gm_tg9l3k9j9m9b9, f3) == 48 && offsetof(gm_tg9l3k9j9m9b9, f4) == 64, "layout of `Dangling`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
typedef struct { uint64_t f0; gm_t5v0c8ia6a5mo f1; } gm_tgsvmddj3e85e;
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tis7ttivmj935) == 56 && _Alignof(gm_tis7ttivmj935) == 8 && offsetof(gm_tis7ttivmj935, f0) == 0 && offsetof(gm_tis7ttivmj935, f1) == 16 && offsetof(gm_tis7ttivmj935, f2) == 32 && offsetof(gm_tis7ttivmj935, f3) == 44, "layout of `(span: Span, name: string, local: Span, origin: Span)`");
typedef struct { gm_t08olq97rscn3 f0; gm_th2lqbo77pvsc f1; gm_tl874t2atnlh3 f2; uint8_t pe[4]; } gm_tkacitepg5fk0;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tppdoi1slt2pr v0; gm_t08olq97rscn3 v1; gm_tt384v6n8ojib v2; gm_tt7dbdq4n1egc v3; gm_toceffb697p0u v4; gm_tl874t2atnlh3 v5; gm_t26d2uc07m5o2 v6; gm_tllos8achgacq v7; gm_tis7ttivmj935 v8; gm_ttdo9s41hoeoa v9; gm_tt384v6n8ojib v10; gm_tt384v6n8ojib v11; gm_tl874t2atnlh3 v12; gm_t2p74ki8sl4an v13; gm_t2p74ki8sl4an v14; } f1; } gm_tkl42p4l412kq;
_Static_assert(sizeof(gm_tllos8achgacq) == 64 && _Alignof(gm_tllos8achgacq) == 8 && offsetof(gm_tllos8achgacq, f0) == 0 && offsetof(gm_tllos8achgacq, f1) == 16 && offsetof(gm_tllos8achgacq, f2) == 32 && offsetof(gm_tllos8achgacq, f3) == 48, "layout of `DvError`");
_Static_assert(sizeof(gm_tlr9dp305htm7) == 24 && _Alignof(gm_tlr9dp305htm7) == 8 && offsetof(gm_tlr9dp305htm7, f0) == 0 && offsetof(gm_tlr9dp305htm7, f1) == 8, "layout of `CondPart`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tmb01slovb6mb) == 40 && _Alignof(gm_tmb01slovb6mb) == 8 && offsetof(gm_tmb01slovb6mb, f0) == 0 && offsetof(gm_tmb01slovb6mb, f1) == 16 && offsetof(gm_tmb01slovb6mb, f2) == 20 && offsetof(gm_tmb01slovb6mb, f3) == 24 && offsetof(gm_tmb01slovb6mb, f4) == 36, "layout of `LocalDecl`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
_Static_assert(sizeof(gm_tpe1hv3fekn05) == 24 && _Alignof(gm_tpe1hv3fekn05) == 8 && offsetof(gm_tpe1hv3fekn05, f0) == 0 && offsetof(gm_tpe1hv3fekn05, f1) == 16, "layout of `(attrs: []Attribute, inner: ^Expr)`");
_Static_assert(sizeof(gm_tppdoi1slt2pr) == 32 && _Alignof(gm_tppdoi1slt2pr) == 8 && offsetof(gm_tppdoi1slt2pr, f0) == 0 && offsetof(gm_tppdoi1slt2pr, f1) == 16 && offsetof(gm_tppdoi1slt2pr, f2) == 28 && offsetof(gm_tppdoi1slt2pr, f3) == 29, "layout of `(name: string, span: Span, param: bool, assigned: bool)`");
typedef struct { gm_trqfvmjtt4sij f0; uint8_t f1; uint8_t pe[7]; } gm_tqetrgo0q24b5;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_ttggq7ng4kp3p v0; gm_tpe1hv3fekn05 v1; gm_t3mf58gv9kf3n v2; gm_tpe1hv3fekn05 v3; void * v4; gm_tgtub0v94d5u5 v5; } f1; } gm_trcmmd12cefb1;
_Static_assert(sizeof(gm_trl2khmuphncd) == 32 && _Alignof(gm_trl2khmuphncd) == 8 && offsetof(gm_trl2khmuphncd, f0) == 0 && offsetof(gm_trl2khmuphncd, f1) == 16 && offsetof(gm_trl2khmuphncd, f2) == 24, "layout of `IfExpr`");
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_tt384v6n8ojib) == 56 && _Alignof(gm_tt384v6n8ojib) == 8 && offsetof(gm_tt384v6n8ojib, f0) == 0 && offsetof(gm_tt384v6n8ojib, f1) == 16 && offsetof(gm_tt384v6n8ojib, f2) == 28 && offsetof(gm_tt384v6n8ojib, f3) == 40, "layout of `(name: string, span: Span, item: Span, what: string)`");
_Static_assert(sizeof(gm_tt7dbdq4n1egc) == 28 && _Alignof(gm_tt7dbdq4n1egc) == 4 && offsetof(gm_tt7dbdq4n1egc, f0) == 0 && offsetof(gm_tt7dbdq4n1egc, f1) == 12 && offsetof(gm_tt7dbdq4n1egc, f2) == 24, "layout of `(span: Span, operand: Span, same: bool)`");
_Static_assert(sizeof(gm_ttdo9s41hoeoa) == 80 && _Alignof(gm_ttdo9s41hoeoa) == 8 && offsetof(gm_ttdo9s41hoeoa, f0) == 0 && offsetof(gm_ttdo9s41hoeoa, f1) == 16 && offsetof(gm_ttdo9s41hoeoa, f2) == 32 && offsetof(gm_ttdo9s41hoeoa, f3) == 48 && offsetof(gm_ttdo9s41hoeoa, f4) == 64 && offsetof(gm_ttdo9s41hoeoa, f5) == 76, "layout of `DvFinding`");
_Static_assert(sizeof(gm_tv2uf4leil5hq) == 64 && _Alignof(gm_tv2uf4leil5hq) == 8 && offsetof(gm_tv2uf4leil5hq, f0) == 0 && offsetof(gm_tv2uf4leil5hq, f1) == 8 && offsetof(gm_tv2uf4leil5hq, f2) == 24 && offsetof(gm_tv2uf4leil5hq, f3) == 32 && offsetof(gm_tv2uf4leil5hq, f4) == 40 && offsetof(gm_tv2uf4leil5hq, f5) == 48, "layout of `Binding`");
typedef struct { uint64_t f0; gm_tmb01slovb6mb f1; } gm_tv6kfc58ckdtk;
_Static_assert(sizeof(gm_t419mo45g7j0a) == 32 && _Alignof(gm_t419mo45g7j0a) == 8 && offsetof(gm_t419mo45g7j0a, f0) == 0 && offsetof(gm_t419mo45g7j0a, f1) == 24, "layout of `(effect_: EffectRef, op: u32)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t6htphat2tk14) == 8 && _Alignof(gm_t6htphat2tk14) == 1 && offsetof(gm_t6htphat2tk14, f0) == 0 && offsetof(gm_t6htphat2tk14, f1) == 2 && offsetof(gm_t6htphat2tk14, f2) == 4 && offsetof(gm_t6htphat2tk14, f3) == 6, "layout of `(BinOp, BinOp, BinOp, BinOp)`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t9ldr1q5hn9fq) == 4 && _Alignof(gm_t9ldr1q5hn9fq) == 1 && offsetof(gm_t9ldr1q5hn9fq, f0) == 0 && offsetof(gm_t9ldr1q5hn9fq, f1) == 2, "layout of `(BinOp, BinOp)`");
_Static_assert(sizeof(gm_tad8216qc9dro) == 248 && _Alignof(gm_tad8216qc9dro) == 8 && offsetof(gm_tad8216qc9dro, f0) == 0 && offsetof(gm_tad8216qc9dro, f1) == 8 && offsetof(gm_tad8216qc9dro, f2) == 16 && offsetof(gm_tad8216qc9dro, f3) == 72 && offsetof(gm_tad8216qc9dro, f4) == 112 && offsetof(gm_tad8216qc9dro, f5) == 152 && offsetof(gm_tad8216qc9dro, f6) == 208, "layout of `Checked`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tgsvmddj3e85e) == 64 && _Alignof(gm_tgsvmddj3e85e) == 8 && offsetof(gm_tgsvmddj3e85e, f0) == 0 && offsetof(gm_tgsvmddj3e85e, f1) == 8, "layout of `(usize, ParamInfo)`");
_Static_assert(sizeof(gm_tkacitepg5fk0) == 72 && _Alignof(gm_tkacitepg5fk0) == 8 && offsetof(gm_tkacitepg5fk0, f0) == 0 && offsetof(gm_tkacitepg5fk0, f1) == 32 && offsetof(gm_tkacitepg5fk0, f2) == 56, "layout of `Attribute`");
_Static_assert(sizeof(gm_tkl42p4l412kq) == 88 && _Alignof(gm_tkl42p4l412kq) == 8 && offsetof(gm_tkl42p4l412kq, f0) == 0 && offsetof(gm_tkl42p4l412kq, f1) == 8, "layout of `Finding`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tqetrgo0q24b5) == 48 && _Alignof(gm_tqetrgo0q24b5) == 8 && offsetof(gm_tqetrgo0q24b5, f0) == 0 && offsetof(gm_tqetrgo0q24b5, f1) == 40, "layout of `?List(usize)`");
_Static_assert(sizeof(gm_trcmmd12cefb1) == 32 && _Alignof(gm_trcmmd12cefb1) == 8 && offsetof(gm_trcmmd12cefb1, f0) == 0 && offsetof(gm_trcmmd12cefb1, f1) == 8, "layout of `Stmt`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint32_t v0; gm_t419mo45g7j0a v1; void * v2; } f1; } gm_tsth9qu1dv0g3;
_Static_assert(sizeof(gm_tv6kfc58ckdtk) == 48 && _Alignof(gm_tv6kfc58ckdtk) == 8 && offsetof(gm_tv6kfc58ckdtk, f0) == 0 && offsetof(gm_tv6kfc58ckdtk, f1) == 8, "layout of `(usize, LocalDecl)`");
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
_Static_assert(sizeof(gm_tsth9qu1dv0g3) == 40 && _Alignof(gm_tsth9qu1dv0g3) == 8 && offsetof(gm_tsth9qu1dv0g3, f0) == 0 && offsetof(gm_tsth9qu1dv0g3, f1) == 8, "layout of `Callee`");
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tbil905j7kv47 v0; gm_t5sshbe29di0m v1; uint8_t v2; } f1; } gm_thpk8dcp27dtj;
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; uint32_t v1; uint32_t v2; uint32_t v3; gm_tiilmfd16v3fc v4; gm_tnpifv20irnph v5; uint32_t v6; gm_tcc1rq4n1avb2 v7; gm_t88rcucg1b7uk v8; gm_thpk8dcp27dtj v9; uint64_t v10; gm_t88rcucg1b7uk v11; } f1; } gm_t6c63nqn0p47o;
_Static_assert(sizeof(gm_thpk8dcp27dtj) == 104 && _Alignof(gm_thpk8dcp27dtj) == 8 && offsetof(gm_thpk8dcp27dtj, f0) == 0 && offsetof(gm_thpk8dcp27dtj, f1) == 8, "layout of `Untyped`");
_Static_assert(sizeof(gm_t6c63nqn0p47o) == 112 && _Alignof(gm_t6c63nqn0p47o) == 8 && offsetof(gm_t6c63nqn0p47o, f0) == 0 && offsetof(gm_t6c63nqn0p47o, f1) == 8, "layout of `DeclValue`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t6c63nqn0p47o v0; } f1; } gm_tpvb4j5d0u97f;
_Static_assert(sizeof(gm_tpvb4j5d0u97f) == 120 && _Alignof(gm_tpvb4j5d0u97f) == 8 && offsetof(gm_tpvb4j5d0u97f, f0) == 0 && offsetof(gm_tpvb4j5d0u97f, f1) == 8, "layout of `DeclState`");
struct gm_fr_analyze_np1m50h {
    gm_frame h;
    gm_tad8216qc9dro l4; /* c */
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_assigned_53ipnmg {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_binds_busqeo0 {
    gm_frame h;
    void * l0; /* c */
    uint32_t l1; /* f */
    gm_b0_1 ret;
};
struct gm_fr_block_stmts_c2nnk6m {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_bool_lit_q44074e {
    gm_frame h;
    gm_tqs5p4n2tq19v ret;
};
struct gm_fr_compare_uncu8t8 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    int32_t ret;
};
struct gm_fr_contains_14ai471 {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_behvl9q {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_d914i5u {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_gk4cjgd {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_gm6v230 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_otc7v7a {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_r81t436 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s1lbe5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_eq_60fjn21 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    uint8_t ret;
};
struct gm_fr_equal_78mfdqc {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    uint8_t ret;
};
struct gm_fr_file_ok_10cjeqm {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_fn_mr2g07f {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fn_o40bhnh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_generic_of_1861hm9 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_get_ptr_1a4voen {
    gm_frame h;
    void * ret;
};
struct gm_fr_get_q3uemcr {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_get_rlnefnq {
    gm_frame h;
    gm_t9805qtonbsag ret;
};
struct gm_fr_hash_map_t9h7o8p {
    gm_frame h;
    gm_t4c7ipjj9s3fp ret;
};
struct gm_fr_hash_map_tvpcibu {
    gm_frame h;
    gm_t4c7ipjj9s3fp ret;
};
struct gm_fr_is_array_p7ehais {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_decl_used_oldf2ja {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_is_used_outside_tbk81ks {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_kind_jcnt4hm {
    gm_frame h;
    gm_tlehlk3mrhb8h ret;
};
struct gm_fr_list_1aqn740 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_7s4om10 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_fsi5en1 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_go2qg0b {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_s83jn2q {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_mutate_oi1s4vs {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_needless_pub_jqsnq13 {
    gm_frame h;
    gm_tkacitepg5fk0 l11; /* a */
    gm_tv2uf4leil5hq l12; /* b */
    gm_tpvb4j5d0u97f l13; /* state */
    gm_t6c63nqn0p47o l14; /* v */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_path_eq_l3qbb7v {
    gm_frame h;
    gm_tbil905j7kv47 l20; /* x */
    gm_tbil905j7kv47 l21; /* y */
    uint8_t ret;
};
struct gm_fr_push_0mk7udh {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_im9d4ro {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_rqlbv1e {
    gm_frame h;
    gm_tkl42p4l412kq l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_s4q134v {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_vd1290p {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_2onqfca {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_3n5udep {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_v0p8ic9 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_vm8t3ct {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_root_oq23mha {
    gm_frame h;
    gm_t736djc66po0l ret;
};
struct gm_fr_run_checks_c17ks6r {
    gm_frame h;
    gm_b16_8 l1; /* scoped */
    gm_trqfvmjtt4sij l4; /* fn_decl */
    gm_t6c63nqn0p47o l10; /* v */
    gm_trqfvmjtt4sij l17; /* calls */
    gm_trqfvmjtt4sij l29; /* calls */
    gm_ttdo9s41hoeoa l40; /* x */
    gm_t6c63nqn0p47o l45; /* v */
    gm_trqfvmjtt4sij l49; /* missing */
    gm_t5v0c8ia6a5mo l58; /* q */
    gm_trqfvmjtt4sij l64; /* dangling */
    gm_tg9l3k9j9m9b9 l67; /* d */
    gm_tmb01slovb6mb l73; /* l */
    gm_tv2uf4leil5hq l87; /* b */
    gm_tkacitepg5fk0 l91; /* a */
    gm_tpvb4j5d0u97f l92; /* state */
    gm_t6c63nqn0p47o l95; /* v */
    gm_trqfvmjtt4sij l107; /* kept */
    gm_tkl42p4l412kq l110; /* f */
    gm_b0_1 ret;
};
struct gm_fr_same_value_7pehjnc {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_starts_with_6vvt01e {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_use_of_q9agaul {
    gm_frame h;
    void * ret;
};
struct gm_fr_visit_unu9ms6 {
    gm_frame h;
    void * l0; /* c */
    uint32_t l1; /* f */
    void * l3; /* calls */
    gm_tsth9qu1dv0g3 l9; /* callee */
    gm_t710lsrq1m8gk l23; /* x */
    gm_t710lsrq1m8gk l40; /* x */
    gm_b0_1 ret;
};
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b);
inline bool gm_eq7mri15hk78(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92_2(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b);
__attribute__((aligned(4))) void gm_f_analyze_np1m50h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_analyze_np1m50h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_assigned_53ipnmg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_assigned_53ipnmg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_binds_busqeo0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_binds_busqeo0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_stmts_c2nnk6m(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_block_stmts_c2nnk6m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_bool_lit_q44074e(void * a0);
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_const_value_fr4coi4(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
__attribute__((aligned(4))) void * gm_f_const_value_fr4coi4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) uint8_t gm_f_contains_14ai471(void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_dv_param_name_71qd3qp(void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_behvl9q(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_d914i5u(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gk4cjgd(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gm6v230(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_otc7v7a(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_r81t436(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_equal_78mfdqc(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_file_ok_10cjeqm(void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_c753csd(void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_dlnutct(void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_efqiqfc(void * a0, void * a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_find_iegifbl(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_mr2g07f(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_o40bhnh(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_for_each_child_fm49s73(void * a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_for_each_subpat_arlrtrm(void * a0, gm_closure a1);
__attribute__((aligned(4))) gm_t9805qtonbsag gm_f_frame_up_h0ddp1d(void * a0, uint32_t a1, uint32_t a2);
inline __attribute__((aligned(4))) uint32_t gm_f_generic_of_1861hm9(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) void * gm_f_get_ptr_1a4voen(void * a0, gm_tcc1rq4n1avb2 a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_q3uemcr(void * a0, uint32_t a1);
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_rlnefnq(void * a0, gm_cseahvg8v7p0vs a1);
inline __attribute__((aligned(4))) void gm_f_hash_map_t9h7o8p(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_hash_map_t9h7o8p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_hash_map_tvpcibu(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_hash_map_tvpcibu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) uint8_t gm_f_is_array_p7ehais(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_decl_used_oldf2ja(void * a0, uint64_t a1);
__attribute__((aligned(4))) uint8_t gm_f_is_integer_8d4f9ek(void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) uint8_t gm_f_is_used_outside_tbk81ks(void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_1aqn740(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_1aqn740_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_7s4om10_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_go2qg0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_4n5ua3o(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_mutated_copies_vc6lpss(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_mutated_copies_vc6lpss_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_needless_pub_jqsnq13(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_needless_pub_jqsnq13_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) uint8_t gm_f_path_eq_l3qbb7v(void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_possible_dangling_addres_d403vr0(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_possible_dangling_addres_d403vr0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_possible_dead_values_u67hk8d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_possible_dead_values_u67hk8d_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_0mk7udh_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_im9d4ro_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rqlbv1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rqlbv1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_3g1tdpr(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_3g1tdpr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, uint8_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_he2q4rq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, const void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_put_he2q4rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1, const void * a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_2onqfca_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3n5udep(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3n5udep_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_v0p8ic9_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_t736djc66po0l gm_f_root_oq23mha(void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_run_checks_c17ks6r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_run_checks_c17ks6r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint8_t gm_f_same_value_7pehjnc(void * a0, void * a1, void * a2);
inline __attribute__((aligned(4))) uint8_t gm_f_starts_with_6vvt01e(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_state_a5bnsjb(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) void gm_f_state_a5bnsjb_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_cseahvg8v7p0vs gm_f_to_c2nvemb(gm_cseahvg8v7p0vs a0, gm_cseahvg8v7p0vs a1);
__attribute__((aligned(4))) void * gm_f_use_of_q9agaul(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) void * gm_f_use_of_q9agaul_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_unu9ms6(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_unu9ms6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3);
extern const uint8_t gm_cejn1dj0054[12] __attribute__((aligned(4)));
extern const uint8_t gm_s1f440st4mnkp[2];
extern const uint8_t gm_s1ft2nrvnhcbp[10];
extern const uint8_t gm_s2737i1iq57nf[5];
extern const uint8_t gm_sa0amdcmvej1l[14];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sg3kpa3h16no3[7];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_skr6p9lfc5ftp[11];
extern const uint8_t gm_sog4rksrmsqd2[5];
extern const uint8_t gm_spe8t3e79vnal[7];
extern const uint8_t gm_sptnm8c6c52dr[7];
extern const uint8_t gm_sq0dqiq83b924[9];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src6lm8esmv16p1[];
extern const char gm_srcbsc23is03ttm[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srclv0dcbbfhves[];
extern const char gm_srco9vbah234t6e[];
extern const char gm_srcoov8ipalkii5[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_svklio0qebpog[9];
extern const uint8_t gm_svqdrhms9i231[7];
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
}
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq6groq37ram(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint64_t, a) == GM_LD(uint64_t, b);
}
inline bool gm_eq7mri15hk78(const uint8_t *a, const uint8_t *b) {
    if (a[8] != b[8]) return false;
    return !a[8] || gm_eq6groq37ram(a, b);
}
inline bool gm_eqbqb4gb1d92_2(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    if (ta == (uint8_t)0) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)1) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)2) return gm_eqehhdtpeti1(a + 1, b + 1);
    if (ta == (uint8_t)3) return gm_eqehhdtpeti1(a + 1, b + 1);
    return true;
}
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b) {
    uint8_t ta = GM_LD(uint8_t, a + 0), tb = GM_LD(uint8_t, b + 0);
    if (ta != tb) return false;
    return true;
}
inline bool gm_eqff85ac10o3(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    if (!gm_eq467d5cm1d5(a + 4, b + 4)) return false;
    if (!gm_eq467d5cm1d5(a + 8, b + 8)) return false;
    return true;
}
inline __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_bool_lit_q44074e(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bool_lit_q44074e F;
    void * gm_l0; /* x */
    uint8_t gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 29u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    {
        {
            void * t4 = gm_l0;
            uint8_t t5 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 0));
            uint8_t t6 = (uint8_t)(t5 == ((uint8_t)3ULL));
            if (!t6) {
                goto gm_lb2;
            }
            uint8_t t7 = GM_LD(uint8_t, ((((uint8_t *)t4) + 8) + 8));
            gm_l1 = t7;
            uint8_t t8 = gm_l1;
            gm_tqs5p4n2tq19v t9;
            GM_ST(uint8_t, ((uint8_t *)&t9), t8);
            ((uint8_t *)&t9)[1] = 1;
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    gm_tqs5p4n2tq19v t10;
    memset(&t10, 0, sizeof t10);
    F.ret = t10;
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
        if (t13 == ((int32_t)-2147483648LL)) gm_trap("integer overflow in `-`", gm_srcoov8ipalkii5, 171, 22);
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
inline __attribute__((aligned(4))) uint8_t gm_f_contains_14ai471(void * a0, gm_tcc1rq4n1avb2 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_contains_14ai471 F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    GM_STACK_CHECK(&F, 69u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    gm_tf5srh4mp4b3i gm_l3;
    void * t5 = gm_l0;
    void * t6 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t7 = gm_f_find_efqiqfc(t5, t6);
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
        gm_trap("no match arm matched the scrutinee", gm_srcbsc23is03ttm, 217, 12);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_behvl9q(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_behvl9q F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gk4cjgd(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_gk4cjgd F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 64)));
    GM_ST(uintptr_t, (uint8_t *)&t7 + 8, (uintptr_t)(t6));
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_gm6v230(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_gm6v230 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_otc7v7a(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_otc7v7a F;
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
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_eq_60fjn21 F;
    GM_STACK_CHECK_SHALLOW(&F, 3u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = gm_f_equal_78mfdqc(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_equal_78mfdqc(const void * a0, const void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_equal_78mfdqc F;
    GM_STACK_CHECK_SHALLOW(&F, 7u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    int32_t t2 = gm_f_compare_uncu8t8(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)), &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
    uint8_t t3 = ((t2 == ((int32_t)0LL)));
    F.ret = t3;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_mr2g07f(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_mr2g07f F;
    void * gm_l0; /* child */
    GM_STACK_CHECK(&F, 36u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_visit_unu9ms6 *)((&F.h)->up))->l0));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_visit_unu9ms6 *)((&F.h)->up))->l1));
    void * t4 = gm_l0;
    void * t5 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_visit_unu9ms6 *)((&F.h)->up))->l3));
    gm_b0_1 t6 = gm_f_visit_unu9ms6((void *)NULL, cx, NULL, t2, t3, t4, t5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_fn_o40bhnh(void *env, gm_node *cx, gm_node *inst, void * a0) {
    struct gm_fr_fn_o40bhnh F;
    void * gm_l0; /* q */
    GM_STACK_CHECK(&F, 28u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_binds_busqeo0 *)((&F.h)->up))->l0));
    uint32_t t3 = GM_LD(uint32_t, ((uint8_t *)&((struct gm_fr_binds_busqeo0 *)((&F.h)->up))->l1));
    void * t4 = gm_l0;
    gm_b0_1 t5 = gm_f_binds_busqeo0((void *)NULL, cx, NULL, t2, t3, t4);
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
inline __attribute__((aligned(4))) uint32_t gm_f_generic_of_1861hm9(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_generic_of_1861hm9 F;
    void * gm_l0; /* s */
    uint32_t gm_l1; /* f */
    gm_tiilmfd16v3fc gm_l2; /* inst */
    GM_STACK_CHECK_SHALLOW(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t4 = gm_l0;
            void * t5 = GM_LD(void *, (((uint8_t *)t4) + 440));
            uint64_t t6 = GM_LD(uint64_t, ((((uint8_t *)t4) + 440) + 8));
            uint32_t t7 = gm_l1;
            if ((uintptr_t)t7 >= (uintptr_t)(t6)) gm_trap_index((uintptr_t)t7, t6, gm_srclv0dcbbfhves, 689, 16);
            uint8_t t8 = (uint8_t)((((((uint8_t *)t5) + (uintptr_t)t7 * 200) + 96))[24] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            memmove(((uint8_t *)&gm_l2), ((((uint8_t *)t5) + (uintptr_t)t7 * 200) + 96), 24);
            uint32_t t9 = GM_LD(uint32_t, ((uint8_t *)&gm_l2));
            F.ret = t9;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    uint32_t t10 = gm_l1;
    F.ret = t10;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_get_ptr_1a4voen(void * a0, gm_tcc1rq4n1avb2 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_ptr_1a4voen F;
    void * gm_l0; /* m */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 137u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_c753csd(t2, t3);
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
    if ((uintptr_t)t10 >= (uintptr_t)(t9)) gm_trap_index((uintptr_t)t10, t9, gm_srcbsc23is03ttm, 154, 13);
    void * t11 = (void *)((((uint8_t *)t8) + (uintptr_t)t10 * 64) + 16);
    F.ret = t11;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_q3uemcr(void * a0, uint32_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_q3uemcr F;
    void * gm_l0; /* m */
    uint32_t gm_l1; /* k */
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
    gm_tf5srh4mp4b3i t4 = gm_f_find_iegifbl(t2, t3);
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
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 12) + 8));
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
inline __attribute__((aligned(4))) gm_t9805qtonbsag gm_f_get_rlnefnq(void * a0, gm_cseahvg8v7p0vs a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_get_rlnefnq F;
    void * gm_l0; /* m */
    gm_tl874t2atnlh3 gm_l1; /* k */
    uint64_t gm_l2; /* i */
    GM_STACK_CHECK(&F, 153u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_tl874t2atnlh3, a1);
    gm_tf5srh4mp4b3i gm_l3;
    void * t2 = gm_l0;
    void * t3 = (void *)((uint8_t *)&gm_l1);
    gm_tf5srh4mp4b3i t4 = gm_f_find_dlnutct(t2, t3);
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
    uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + (uintptr_t)t11 * 20) + 16));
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
inline __attribute__((aligned(4))) void gm_f_hash_map_t9h7o8p(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_t9h7o8p F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_gm6v230();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcbsc23is03ttm, 39, 96);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), ((uint64_t)11400714819323198485ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t4);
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
inline __attribute__((aligned(4))) void gm_f_hash_map_t9h7o8p_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_t9h7o8p F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_gm6v230();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), ((uint64_t)11400714819323198485ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) void gm_f_hash_map_tvpcibu(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_tvpcibu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_gk4cjgd();
    gm_node *pn3 = gm_find(cx, 587034433);
    if (!pn3) gm_trap("no handler installed for effect `Alloc`", gm_srcbsc23is03ttm, 39, 96);
    gm_t3mf58gv9kf3n t4;
    t4 = ((gm_t3mf58gv9kf3n (*)(void *, gm_node *, gm_node *))pn3->clauses[0])(pn3->env, pn3->hctx, pn3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), ((uint64_t)11400714819323198485ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t4);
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
inline __attribute__((aligned(4))) void gm_f_hash_map_tvpcibu_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_hash_map_tvpcibu F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_gk4cjgd();
    gm_t3mf58gv9kf3n t3 = gm_f_current_3k4dvai(NULL, cx->hctx, cx, GM_LD(gm_t3mf58gv9kf3n, cx->env));
    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 0), t2);
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 16), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 24), ((uint64_t)0ULL));
    GM_ST(uint64_t, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 32), ((uint64_t)11400714819323198485ULL));
    GM_ST(gm_t3mf58gv9kf3n, ((uint8_t *)&(*(gm_t4c7ipjj9s3fp *)gm_out) + 40), t3);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_decl_used_oldf2ja(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_decl_used_oldf2ja F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t3) + 3248) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 3248));
        uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t6) + 3248) + 8));
        uint64_t t9 = gm_l1;
        if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_src6lm8esmv16p1, 61, 85);
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t7) + (uintptr_t)t9 * 1));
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_used_outside_tbk81ks(void * a0, uint64_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_used_outside_tbk81ks F;
    void * gm_l0; /* s */
    uint64_t gm_l1; /* d */
    GM_STACK_CHECK_SHALLOW(&F, 78u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    uint64_t t2 = gm_l1;
    void * t3 = gm_l0;
    uint64_t t4 = GM_LD(uint64_t, ((((uint8_t *)t3) + 3288) + 8));
    uint8_t t5 = (t2 < t4);
    if (t5) {
        void * t6 = gm_l0;
        void * t7 = GM_LD(void *, (((uint8_t *)t6) + 3288));
        uint64_t t8 = GM_LD(uint64_t, ((((uint8_t *)t6) + 3288) + 8));
        uint64_t t9 = gm_l1;
        if ((uintptr_t)t9 >= (uintptr_t)(t8)) gm_trap_index((uintptr_t)t9, t8, gm_src6lm8esmv16p1, 64, 91);
        uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t7) + (uintptr_t)t9 * 1));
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
inline __attribute__((aligned(4))) void gm_f_list_1aqn740(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1aqn740 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_behvl9q();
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
inline __attribute__((aligned(4))) void gm_f_list_1aqn740_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_1aqn740 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_behvl9q();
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
inline __attribute__((aligned(4))) void gm_f_list_7s4om10(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7s4om10 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r81t436();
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
inline __attribute__((aligned(4))) void gm_f_list_7s4om10_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_7s4om10 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_r81t436();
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
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fsi5en1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_otc7v7a();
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
inline __attribute__((aligned(4))) void gm_f_list_fsi5en1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_fsi5en1 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_otc7v7a();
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_mutate_oi1s4vs F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* place */
    gm_tcc1rq4n1avb2 gm_l3; /* k */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t736djc66po0l gm_l4;
    {
        {
            void * t4 = gm_l0;
            uint32_t t5 = gm_l1;
            void * t6 = gm_l2;
            gm_t736djc66po0l t7 = gm_f_root_oq23mha(t4, t5, t6);
            gm_l4 = t7;
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_tcc1rq4n1avb2 t9 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)&gm_l4));
            gm_l3 = t9;
            void * t10 = gm_l0;
            gm_tcc1rq4n1avb2 t11 = gm_l3;
            void * t12 = gm_f_use_of_q9agaul((void *)NULL, cx, NULL, t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (((uint8_t *)t12) + 40), ((uint8_t)1));
            goto gm_lb1;
        }
gm_lb2:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_mutate_oi1s4vs F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* place */
    gm_tcc1rq4n1avb2 gm_l3; /* k */
    GM_STACK_CHECK(&F, 105u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t736djc66po0l gm_l4;
    {
        {
            void * t4 = gm_l0;
            uint32_t t5 = gm_l1;
            void * t6 = gm_l2;
            gm_t736djc66po0l t7 = gm_f_root_oq23mha(t4, t5, t6);
            gm_l4 = t7;
            uint8_t t8 = (uint8_t)((((uint8_t *)&gm_l4))[8] != 0);
            if (!t8) {
                goto gm_lb2;
            }
            gm_tcc1rq4n1avb2 t9 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)&gm_l4));
            gm_l3 = t9;
            void * t10 = gm_l0;
            gm_tcc1rq4n1avb2 t11 = gm_l3;
            void * t12 = gm_f_use_of_q9agaul_sso7d0d((void *)NULL, cx, NULL, t10, t11);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(uint8_t, (((uint8_t *)t12) + 40), ((uint8_t)1));
            goto gm_lb1;
        }
gm_lb2:;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rqlbv1e(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_rqlbv1e F;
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
        gm_b16_8 t9 = gm_f_empty_slice_behvl9q();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3n5udep((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_rqlbv1e_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_rqlbv1e F;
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
        gm_b16_8 t9 = gm_f_empty_slice_behvl9q();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_3n5udep_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1) {
    struct gm_fr_push_s4q134v F;
    void * gm_l0; /* l */
    gm_tf5srh4mp4b3i gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_otc7v7a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vm8t3ct((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tf5srh4mp4b3i t15 = gm_l1;
    GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s4q134v_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tf5srh4mp4b3i a1) {
    struct gm_fr_push_s4q134v F;
    void * gm_l0; /* l */
    gm_tf5srh4mp4b3i gm_l1; /* x */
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
        gm_b16_8 t9 = gm_f_empty_slice_otc7v7a();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vm8t3ct_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    gm_tf5srh4mp4b3i t15 = gm_l1;
    GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t13) + (uintptr_t)t14 * 16), t15);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3n5udep(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3n5udep F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_3n5udep_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_3n5udep F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vm8t3ct F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vm8t3ct_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vm8t3ct F;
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
__attribute__((aligned(4))) void gm_f_analyze_np1m50h(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_analyze_np1m50h F;
    void * gm_l0; /* s */
    uint8_t gm_l1; /* program */
    gm_b16_8 gm_l2; /* scoped */
    uint64_t gm_l3; /* cn */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 873u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l3;
            void * t16 = gm_l0;
            uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t16) + 2232) + 8));
            uint8_t t18 = (t15 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = GM_LD(void *, (((uint8_t *)t19) + 2232));
                uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 2232) + 8));
                uint64_t t22 = gm_l3;
                if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srco9vbah234t6e, 88, 12);
                gm_t9qkh0rsooc8d t23 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t20) + (uintptr_t)t22 * 88) + 72));
                uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&t23) + 0));
                uint8_t t25 = (uint8_t)((t24 == ((uint8_t)0ULL)));
                gm_t9qkh0rsooc8d t26;
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0ULL));
                if (t25) {
                    void * t27 = gm_l0;
                    void * t28 = gm_l0;
                    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 2232));
                    uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 2232) + 8));
                    uint64_t t31 = gm_l3;
                    if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srco9vbah234t6e, 89, 38);
                    gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t29) + (uintptr_t)t31 * 88) + 16));
                    void * t33 = gm_l0;
                    void * t34 = GM_LD(void *, (((uint8_t *)t33) + 2232));
                    uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 2232) + 8));
                    uint64_t t36 = gm_l3;
                    if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srco9vbah234t6e, 89, 57);
                    gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t34) + (uintptr_t)t36 * 88) + 28));
                    void * t38 = gm_f_const_value_fr4coi4((void *)NULL, cx, NULL, t27, t32, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t39 = gm_l3;
                uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
                if (o41) gm_trap("integer overflow in `+`", gm_srco9vbah234t6e, 91, 9);
                uint64_t t42 = r40;
                gm_l3 = t42;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        void * t43 = gm_l0;
        uint8_t t44 = gm_l1;
        gm_t4c7ipjj9s3fp t45;
        gm_f_hash_map_tvpcibu((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t46;
        gm_f_list_s83jn2q((void *)&t46, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t47;
        gm_f_list_s83jn2q((void *)&t47, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t4c7ipjj9s3fp t48;
        gm_f_hash_map_t9h7o8p((void *)&t48, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t49;
        gm_f_list_1aqn740((void *)&t49, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tad8216qc9dro t50;
        GM_ST(uint8_t, (uint8_t *)&t50 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t50 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t50 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t50 + 0), t43);
        GM_ST(uint8_t, ((uint8_t *)&t50 + 8), t44);
        GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&t50 + 16), t45);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t50 + 72), t46);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t50 + 112), t47);
        GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&t50 + 152), t48);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t50 + 208), t49);
        F.l4 = t50;
    }
    gm_l6 = ((uint64_t)0ULL);
    void * t51 = gm_l0;
    void * t52 = GM_LD(void *, ((uint8_t *)t51));
    uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t52) + 240) + 8));
    gm_l5 = t53;
    {
        for (;;) {
            uint64_t t54 = gm_l6;
            uint64_t t55 = gm_l5;
            uint8_t t56 = (t54 < t55);
            if (!t56) {
                goto gm_lb4;
            }
            {
                {
                    {
                        void * t57 = (void *)(((uint8_t *)&F.l4) + 72);
                        gm_b0_1 t58 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t57, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 102, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t59 = gm_l6;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t60;
        }
    }
gm_lb4:;
    gm_l8 = ((uint64_t)0ULL);
    void * t61 = gm_l0;
    uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t61) + 440) + 8));
    gm_l7 = t62;
    {
        for (;;) {
            uint64_t t63 = gm_l8;
            uint64_t t64 = gm_l7;
            uint8_t t65 = (t63 < t64);
            if (!t65) {
                goto gm_lb9;
            }
            {
                {
                    {
                        void * t66 = (void *)(((uint8_t *)&F.l4) + 112);
                        gm_b0_1 t67 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t66, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 103, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t68 = gm_l8;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t69;
        }
    }
gm_lb9:;
    void * t70 = (void *)((uint8_t *)&F.l4);
    gm_b16_8 t71 = gm_l2;
    gm_b0_1 t72 = gm_f_run_checks_c17ks6r((void *)NULL, cx, NULL, t70, t71);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, (((uint8_t *)&F.l4) + 208), 40);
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
__attribute__((aligned(4))) void gm_f_analyze_np1m50h_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2) {
    struct gm_fr_analyze_np1m50h F;
    void * gm_l0; /* s */
    uint8_t gm_l1; /* program */
    gm_b16_8 gm_l2; /* scoped */
    uint64_t gm_l3; /* cn */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    GM_STACK_CHECK(&F, 873u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t15 = gm_l3;
            void * t16 = gm_l0;
            uint64_t t17 = GM_LD(uint64_t, ((((uint8_t *)t16) + 2232) + 8));
            uint8_t t18 = (t15 < t17);
            if (!t18) {
                goto gm_lb1;
            }
            {
                void * t19 = gm_l0;
                void * t20 = GM_LD(void *, (((uint8_t *)t19) + 2232));
                uint64_t t21 = GM_LD(uint64_t, ((((uint8_t *)t19) + 2232) + 8));
                uint64_t t22 = gm_l3;
                if ((uintptr_t)t22 >= (uintptr_t)(t21)) gm_trap_index((uintptr_t)t22, t21, gm_srco9vbah234t6e, 88, 12);
                gm_t9qkh0rsooc8d t23 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t20) + (uintptr_t)t22 * 88) + 72));
                uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&t23) + 0));
                uint8_t t25 = (uint8_t)((t24 == ((uint8_t)0ULL)));
                gm_t9qkh0rsooc8d t26;
                GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0ULL));
                if (t25) {
                    void * t27 = gm_l0;
                    void * t28 = gm_l0;
                    void * t29 = GM_LD(void *, (((uint8_t *)t28) + 2232));
                    uint64_t t30 = GM_LD(uint64_t, ((((uint8_t *)t28) + 2232) + 8));
                    uint64_t t31 = gm_l3;
                    if ((uintptr_t)t31 >= (uintptr_t)(t30)) gm_trap_index((uintptr_t)t31, t30, gm_srco9vbah234t6e, 89, 38);
                    gm_tl874t2atnlh3 t32 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t29) + (uintptr_t)t31 * 88) + 16));
                    void * t33 = gm_l0;
                    void * t34 = GM_LD(void *, (((uint8_t *)t33) + 2232));
                    uint64_t t35 = GM_LD(uint64_t, ((((uint8_t *)t33) + 2232) + 8));
                    uint64_t t36 = gm_l3;
                    if ((uintptr_t)t36 >= (uintptr_t)(t35)) gm_trap_index((uintptr_t)t36, t35, gm_srco9vbah234t6e, 89, 57);
                    gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t34) + (uintptr_t)t36 * 88) + 28));
                    void * t38 = gm_f_const_value_fr4coi4_sso7d0d((void *)NULL, cx, NULL, t27, t32, t37);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                uint64_t t39 = gm_l3;
                uint64_t r40; bool o41 = __builtin_add_overflow(t39, ((uint64_t)1ULL), &r40);
                if (o41) gm_trap("integer overflow in `+`", gm_srco9vbah234t6e, 91, 9);
                uint64_t t42 = r40;
                gm_l3 = t42;
            }
gm_lb3:;
        }
    }
gm_lb1:;
    {
        void * t43 = gm_l0;
        uint8_t t44 = gm_l1;
        gm_t4c7ipjj9s3fp t45;
        gm_f_hash_map_tvpcibu_sso7d0d((void *)&t45, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t46;
        gm_f_list_s83jn2q_sso7d0d((void *)&t46, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t47;
        gm_f_list_s83jn2q_sso7d0d((void *)&t47, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t4c7ipjj9s3fp t48;
        gm_f_hash_map_t9h7o8p_sso7d0d((void *)&t48, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_trqfvmjtt4sij t49;
        gm_f_list_1aqn740_sso7d0d((void *)&t49, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tad8216qc9dro t50;
        GM_ST(uint8_t, (uint8_t *)&t50 + 9, 0);
        GM_ST(uint16_t, (uint8_t *)&t50 + 10, 0);
        GM_ST(uint32_t, (uint8_t *)&t50 + 12, 0);
        GM_ST(void *, ((uint8_t *)&t50 + 0), t43);
        GM_ST(uint8_t, ((uint8_t *)&t50 + 8), t44);
        GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&t50 + 16), t45);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t50 + 72), t46);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t50 + 112), t47);
        GM_ST(gm_t4c7ipjj9s3fp, ((uint8_t *)&t50 + 152), t48);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t50 + 208), t49);
        F.l4 = t50;
    }
    gm_l6 = ((uint64_t)0ULL);
    void * t51 = gm_l0;
    void * t52 = GM_LD(void *, ((uint8_t *)t51));
    uint64_t t53 = GM_LD(uint64_t, ((((uint8_t *)t52) + 240) + 8));
    gm_l5 = t53;
    {
        for (;;) {
            uint64_t t54 = gm_l6;
            uint64_t t55 = gm_l5;
            uint8_t t56 = (t54 < t55);
            if (!t56) {
                goto gm_lb4;
            }
            {
                {
                    {
                        void * t57 = (void *)(((uint8_t *)&F.l4) + 72);
                        gm_b0_1 t58 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t57, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb7;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 102, 5);
                }
gm_lb7:;
            }
gm_lb6:;
            uint64_t t59 = gm_l6;
            uint64_t t60 = (uint64_t)((uint64_t)t59 + (uint64_t)((uint64_t)1ULL));
            gm_l6 = t60;
        }
    }
gm_lb4:;
    gm_l8 = ((uint64_t)0ULL);
    void * t61 = gm_l0;
    uint64_t t62 = GM_LD(uint64_t, ((((uint8_t *)t61) + 440) + 8));
    gm_l7 = t62;
    {
        for (;;) {
            uint64_t t63 = gm_l8;
            uint64_t t64 = gm_l7;
            uint8_t t65 = (t63 < t64);
            if (!t65) {
                goto gm_lb9;
            }
            {
                {
                    {
                        void * t66 = (void *)(((uint8_t *)&F.l4) + 112);
                        gm_b0_1 t67 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t66, ((uint8_t)0));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb12;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 103, 5);
                }
gm_lb12:;
            }
gm_lb11:;
            uint64_t t68 = gm_l8;
            uint64_t t69 = (uint64_t)((uint64_t)t68 + (uint64_t)((uint64_t)1ULL));
            gm_l8 = t69;
        }
    }
gm_lb9:;
    void * t70 = (void *)((uint8_t *)&F.l4);
    gm_b16_8 t71 = gm_l2;
    gm_b0_1 t72 = gm_f_run_checks_c17ks6r_sso7d0d((void *)NULL, cx, NULL, t70, t71);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        memmove(gm_out, (((uint8_t *)&F.l4) + 208), 40);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_assigned_53ipnmg(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_assigned_53ipnmg F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* place */
    gm_tcc1rq4n1avb2 gm_l3; /* k */
    void * gm_l4; /* u */
    uint8_t gm_l5; /* seen */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tl874t2atnlh3 gm_l8; /* w */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    gm_t736djc66po0l gm_l12;
    void * t15 = gm_l0;
    uint32_t t16 = gm_l1;
    void * t17 = gm_l2;
    gm_b0_1 t18 = gm_f_mutate_oi1s4vs((void *)NULL, cx, NULL, t15, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l2;
    {
        {
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)15ULL));
            if (!t21) {
                goto gm_lb2;
            }
            gm_l10 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l10 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 420, 8);
    }
gm_lb1:;
    uint8_t t22 = gm_l10;
    if (t22) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t23 = gm_l2;
        {
            {
                uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
                uint8_t t25 = (uint8_t)(t24 == ((uint8_t)16ULL));
                if (!t25) {
                    goto gm_lb5;
                }
                gm_l11 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l11 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 420, 35);
        }
gm_lb4:;
        uint8_t t26 = gm_l11;
        gm_l9 = t26;
    }
    uint8_t t27 = gm_l9;
    if (t27) {
        {
            {
                void * t28 = gm_l0;
                uint32_t t29 = gm_l1;
                void * t30 = gm_l2;
                gm_t736djc66po0l t31 = gm_f_root_oq23mha(t28, t29, t30);
                gm_l12 = t31;
                uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
                if (!t32) {
                    goto gm_lb8;
                }
                gm_tcc1rq4n1avb2 t33 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)&gm_l12));
                gm_l3 = t33;
                void * t34 = gm_l0;
                gm_tcc1rq4n1avb2 t35 = gm_l3;
                void * t36 = gm_f_use_of_q9agaul((void *)NULL, cx, NULL, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t36;
                gm_l5 = ((uint8_t)0);
                void * t37 = gm_l4;
                gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)t37));
                gm_l6 = t38;
                gm_l7 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t39 = gm_l7;
                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t41 = (t39 < t40);
                        if (!t41) {
                            goto gm_lb9;
                        }
                        {
                            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t44 = gm_l7;
                            {
                                {
                                    gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t42) + (uintptr_t)t44 * 12));
                                    gm_l8 = t45;
                                    gm_tl874t2atnlh3 t46 = gm_l8;
                                    void * t47 = gm_l2;
                                    gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t47) + 72));
                                    uint8_t t49 = (gm_eqff85ac10o3(((uint8_t *)&t46), ((uint8_t *)&t48)));
                                    if (t49) {
                                        gm_l5 = ((uint8_t)1);
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 424, 13);
                            }
gm_lb12:;
                        }
gm_lb11:;
                        uint64_t t50 = gm_l7;
                        uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t51;
                    }
                }
gm_lb9:;
                uint8_t t52 = gm_l5;
                uint8_t t53 = (uint8_t)!t52;
                if (t53) {
                    void * t54 = gm_l4;
                    void * t55 = (void *)((uint8_t *)t54);
                    void * t56 = gm_l2;
                    gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 72));
                    gm_b0_1 t58 = gm_f_push_0mk7udh((void *)NULL, cx, NULL, t55, t57);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb7;
            }
gm_lb8:;
        }
gm_lb7:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_assigned_53ipnmg_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_assigned_53ipnmg F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* place */
    gm_tcc1rq4n1avb2 gm_l3; /* k */
    void * gm_l4; /* u */
    uint8_t gm_l5; /* seen */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_tl874t2atnlh3 gm_l8; /* w */
    GM_STACK_CHECK(&F, 360u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t gm_l11;
    gm_t736djc66po0l gm_l12;
    void * t15 = gm_l0;
    uint32_t t16 = gm_l1;
    void * t17 = gm_l2;
    gm_b0_1 t18 = gm_f_mutate_oi1s4vs_sso7d0d((void *)NULL, cx, NULL, t15, t16, t17);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    void * t19 = gm_l2;
    {
        {
            uint8_t t20 = GM_LD(uint8_t, ((((uint8_t *)t19) + 8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)15ULL));
            if (!t21) {
                goto gm_lb2;
            }
            gm_l10 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l10 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 420, 8);
    }
gm_lb1:;
    uint8_t t22 = gm_l10;
    if (t22) {
        gm_l9 = ((uint8_t)1);
    } else {
        void * t23 = gm_l2;
        {
            {
                uint8_t t24 = GM_LD(uint8_t, ((((uint8_t *)t23) + 8) + 0));
                uint8_t t25 = (uint8_t)(t24 == ((uint8_t)16ULL));
                if (!t25) {
                    goto gm_lb5;
                }
                gm_l11 = ((uint8_t)1);
                goto gm_lb4;
            }
gm_lb5:;
            {
                gm_l11 = ((uint8_t)0);
                goto gm_lb4;
            }
gm_lb6:;
            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 420, 35);
        }
gm_lb4:;
        uint8_t t26 = gm_l11;
        gm_l9 = t26;
    }
    uint8_t t27 = gm_l9;
    if (t27) {
        {
            {
                void * t28 = gm_l0;
                uint32_t t29 = gm_l1;
                void * t30 = gm_l2;
                gm_t736djc66po0l t31 = gm_f_root_oq23mha(t28, t29, t30);
                gm_l12 = t31;
                uint8_t t32 = (uint8_t)((((uint8_t *)&gm_l12))[8] != 0);
                if (!t32) {
                    goto gm_lb8;
                }
                gm_tcc1rq4n1avb2 t33 = GM_LD(gm_tcc1rq4n1avb2, ((uint8_t *)&gm_l12));
                gm_l3 = t33;
                void * t34 = gm_l0;
                gm_tcc1rq4n1avb2 t35 = gm_l3;
                void * t36 = gm_f_use_of_q9agaul_sso7d0d((void *)NULL, cx, NULL, t34, t35);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_l4 = t36;
                gm_l5 = ((uint8_t)0);
                void * t37 = gm_l4;
                gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)t37));
                gm_l6 = t38;
                gm_l7 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t39 = gm_l7;
                        uint64_t t40 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint8_t t41 = (t39 < t40);
                        if (!t41) {
                            goto gm_lb9;
                        }
                        {
                            void * t42 = GM_LD(void *, ((uint8_t *)&gm_l6));
                            uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint64_t t44 = gm_l7;
                            {
                                {
                                    gm_tl874t2atnlh3 t45 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t42) + (uintptr_t)t44 * 12));
                                    gm_l8 = t45;
                                    gm_tl874t2atnlh3 t46 = gm_l8;
                                    void * t47 = gm_l2;
                                    gm_tl874t2atnlh3 t48 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t47) + 72));
                                    uint8_t t49 = (gm_eqff85ac10o3(((uint8_t *)&t46), ((uint8_t *)&t48)));
                                    if (t49) {
                                        gm_l5 = ((uint8_t)1);
                                    }
                                    goto gm_lb12;
                                }
gm_lb13:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 424, 13);
                            }
gm_lb12:;
                        }
gm_lb11:;
                        uint64_t t50 = gm_l7;
                        uint64_t t51 = (uint64_t)((uint64_t)t50 + (uint64_t)((uint64_t)1ULL));
                        gm_l7 = t51;
                    }
                }
gm_lb9:;
                uint8_t t52 = gm_l5;
                uint8_t t53 = (uint8_t)!t52;
                if (t53) {
                    void * t54 = gm_l4;
                    void * t55 = (void *)((uint8_t *)t54);
                    void * t56 = gm_l2;
                    gm_tl874t2atnlh3 t57 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t56) + 72));
                    gm_b0_1 t58 = gm_f_push_0mk7udh_sso7d0d((void *)NULL, cx, NULL, t55, t57);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                goto gm_lb7;
            }
gm_lb8:;
        }
gm_lb7:;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_binds_busqeo0(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_binds_busqeo0 F;
    void * gm_l2; /* p */
    uint32_t gm_l3; /* l */
    GM_STACK_CHECK(&F, 90u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    void * t5 = gm_l2;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)t5) + 8) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)1ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)t5) + 8) + 8));
            gm_l3 = t8;
            void * t9 = F.l0;
            void * t10 = (void *)(((uint8_t *)t9) + 152);
            uint32_t t11 = F.l1;
            uint32_t t12 = gm_l3;
            gm_tcc1rq4n1avb2 t13;
            GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t11);
            GM_ST(uint32_t, ((uint8_t *)&t13 + 4), t12);
            gm_b0_1 t14 = gm_f_put_3g1tdpr((void *)NULL, cx, NULL, t10, t13, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            void * t15 = gm_l2;
            gm_closure t16 = ((gm_closure){(void *)gm_f_fn_o40bhnh, (void *)&F.h, cx});
            gm_f_for_each_subpat_arlrtrm(t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 386, 5);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_binds_busqeo0_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2) {
    struct gm_fr_binds_busqeo0 F;
    void * gm_l2; /* p */
    uint32_t gm_l3; /* l */
    GM_STACK_CHECK(&F, 90u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    void * t5 = gm_l2;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, ((((uint8_t *)t5) + 8) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)1ULL));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, ((((uint8_t *)t5) + 8) + 8));
            gm_l3 = t8;
            void * t9 = F.l0;
            void * t10 = (void *)(((uint8_t *)t9) + 152);
            uint32_t t11 = F.l1;
            uint32_t t12 = gm_l3;
            gm_tcc1rq4n1avb2 t13;
            GM_ST(uint32_t, ((uint8_t *)&t13 + 0), t11);
            GM_ST(uint32_t, ((uint8_t *)&t13 + 4), t12);
            gm_b0_1 t14 = gm_f_put_3g1tdpr_sso7d0d((void *)NULL, cx, NULL, t10, t13, ((uint8_t)1));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            void * t15 = gm_l2;
            gm_closure t16 = ((gm_closure){(void *)gm_f_fn_o40bhnh, (void *)&F.h, cx});
            gm_f_for_each_subpat_arlrtrm(t15, t16);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 386, 5);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_block_stmts_c2nnk6m(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_block_stmts_c2nnk6m F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l2; /* stmts */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_trcmmd12cefb1 gm_l5; /* st */
    uint32_t gm_l6; /* local */
    gm_b16_8 gm_l7; /* locals */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_t9805qtonbsag gm_l10; /* l */
    uint32_t gm_l11; /* id */
    void * gm_l12; /* place */
    void * gm_l13; /* value */
    gm_b16_8 gm_l14; /* places */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    void * gm_l17; /* p */
    void * gm_l18; /* x */
    GM_STACK_CHECK(&F, 872u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t29 = gm_l2;
    gm_l3 = t29;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l4;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t35 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t33) + (uintptr_t)t35 * 32), 32);
                        {
                            {
                                uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                                if (!t37) {
                                    goto gm_lb7;
                                }
                                uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 8));
                                gm_l6 = t38;
                                void * t39 = gm_l0;
                                void * t40 = (void *)(((uint8_t *)t39) + 152);
                                uint32_t t41 = gm_l1;
                                uint32_t t42 = gm_l6;
                                gm_tcc1rq4n1avb2 t43;
                                GM_ST(uint32_t, ((uint8_t *)&t43 + 0), t41);
                                GM_ST(uint32_t, ((uint8_t *)&t43 + 4), t42);
                                gm_b0_1 t44 = gm_f_put_3g1tdpr((void *)NULL, cx, NULL, t40, t43, ((uint8_t)1));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)1ULL));
                                if (!t46) {
                                    goto gm_lb8;
                                }
                                gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                                gm_l7 = t47;
                                gm_b16_8 t48 = gm_l7;
                                gm_l8 = t48;
                                gm_l9 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t49 = gm_l9;
                                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint8_t t51 = (t49 < t50);
                                        if (!t51) {
                                            goto gm_lb9;
                                        }
                                        {
                                            void * t52 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            uint64_t t54 = gm_l9;
                                            {
                                                {
                                                    gm_t9805qtonbsag t55 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t52) + (uintptr_t)t54 * 8));
                                                    gm_l10 = t55;
                                                    {
                                                        {
                                                            uint8_t t56 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
                                                            if (!t56) {
                                                                goto gm_lb15;
                                                            }
                                                            uint32_t t57 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                                            gm_l11 = t57;
                                                            void * t58 = gm_l0;
                                                            void * t59 = (void *)(((uint8_t *)t58) + 152);
                                                            uint32_t t60 = gm_l1;
                                                            uint32_t t61 = gm_l11;
                                                            gm_tcc1rq4n1avb2 t62;
                                                            GM_ST(uint32_t, ((uint8_t *)&t62 + 0), t60);
                                                            GM_ST(uint32_t, ((uint8_t *)&t62 + 4), t61);
                                                            gm_b0_1 t63 = gm_f_put_3g1tdpr((void *)NULL, cx, NULL, t59, t62, ((uint8_t)1));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb14;
                                                        }
gm_lb15:;
                                                    }
gm_lb14:;
                                                    goto gm_lb12;
                                                }
gm_lb13:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 398, 17);
                                            }
gm_lb12:;
                                        }
gm_lb11:;
                                        uint64_t t64 = gm_l9;
                                        uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                                        gm_l9 = t65;
                                    }
                                }
gm_lb9:;
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t67 = (uint8_t)(t66 == ((uint8_t)2ULL));
                                if (!t67) {
                                    goto gm_lb16;
                                }
                                void * t68 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                                gm_l12 = t68;
                                void * t69 = GM_LD(void *, ((((uint8_t *)&gm_l5) + 8) + 8));
                                gm_l13 = t69;
                                void * t70 = gm_l0;
                                uint32_t t71 = gm_l1;
                                void * t72 = gm_l12;
                                gm_b0_1 t73 = gm_f_assigned_53ipnmg((void *)NULL, cx, NULL, t70, t71, t72);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        void * t74 = gm_l0;
                                        void * t75 = gm_l12;
                                        void * t76 = gm_l13;
                                        uint8_t t77 = gm_f_same_value_7pehjnc(t74, t75, t76);
                                        if (!t77) {
                                            goto gm_lb18;
                                        }
                                        void * t78 = gm_l12;
                                        gm_tl874t2atnlh3 t79 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t78) + 72));
                                        gm_tl874t2atnlh3 t80 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                        uint8_t t81 = (!gm_eqff85ac10o3(((uint8_t *)&t79), ((uint8_t *)&t80)));
                                        if (!t81) {
                                            goto gm_lb18;
                                        }
                                        void * t82 = gm_l13;
                                        gm_tl874t2atnlh3 t83 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t82) + 72));
                                        gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                        uint8_t t85 = (!gm_eqff85ac10o3(((uint8_t *)&t83), ((uint8_t *)&t84)));
                                        if (!t85) {
                                            goto gm_lb18;
                                        }
                                        void * t86 = gm_l0;
                                        void * t87 = (void *)(((uint8_t *)t86) + 208);
                                        void * t88 = gm_l12;
                                        gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t88) + 72));
                                        void * t90 = gm_l13;
                                        gm_tl874t2atnlh3 t91 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t90) + 72));
                                        gm_tl874t2atnlh3 t92 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t89), GM_CONV(gm_cseahvg8v7p0vs, t91)));
                                        gm_tkl42p4l412kq t93;
                                        memset(&t93, 0, sizeof t93);
                                        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)5ULL));
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t93 + 8), t92);
                                        gm_b0_1 t94 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t87, &t93);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb17;
                                    }
gm_lb18:;
                                }
gm_lb17:;
                                goto gm_lb6;
                            }
gm_lb16:;
                            {
                                uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t96 = (uint8_t)(t95 == ((uint8_t)3ULL));
                                if (!t96) {
                                    goto gm_lb19;
                                }
                                gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                                gm_l14 = t97;
                                gm_b16_8 t98 = gm_l14;
                                gm_l15 = t98;
                                gm_l16 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t99 = gm_l16;
                                        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t101 = (t99 < t100);
                                        if (!t101) {
                                            goto gm_lb20;
                                        }
                                        {
                                            void * t102 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            uint64_t t104 = gm_l16;
                                            {
                                                {
                                                    void * t105 = GM_LD(void *, (((uint8_t *)t102) + (uintptr_t)t104 * 8));
                                                    gm_l17 = t105;
                                                    {
                                                        {
                                                            uint8_t t106 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l17)) != 0);
                                                            if (!t106) {
                                                                goto gm_lb26;
                                                            }
                                                            void * t107 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                                            gm_l18 = t107;
                                                            void * t108 = gm_l0;
                                                            uint32_t t109 = gm_l1;
                                                            void * t110 = gm_l18;
                                                            gm_b0_1 t111 = gm_f_assigned_53ipnmg((void *)NULL, cx, NULL, t108, t109, t110);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb25;
                                                        }
gm_lb26:;
                                                    }
gm_lb25:;
                                                    goto gm_lb23;
                                                }
gm_lb24:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 409, 17);
                                            }
gm_lb23:;
                                        }
gm_lb22:;
                                        uint64_t t112 = gm_l16;
                                        uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                                        gm_l16 = t113;
                                    }
                                }
gm_lb20:;
                                goto gm_lb6;
                            }
gm_lb19:;
                            {
                                goto gm_lb6;
                            }
gm_lb27:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 395, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 394, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t114 = gm_l4;
            uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t115;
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
__attribute__((aligned(4))) gm_b0_1 gm_f_block_stmts_c2nnk6m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, gm_b16_8 a2) {
    struct gm_fr_block_stmts_c2nnk6m F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    gm_b16_8 gm_l2; /* stmts */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    gm_trcmmd12cefb1 gm_l5; /* st */
    uint32_t gm_l6; /* local */
    gm_b16_8 gm_l7; /* locals */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_t9805qtonbsag gm_l10; /* l */
    uint32_t gm_l11; /* id */
    void * gm_l12; /* place */
    void * gm_l13; /* value */
    gm_b16_8 gm_l14; /* places */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    void * gm_l17; /* p */
    void * gm_l18; /* x */
    GM_STACK_CHECK(&F, 872u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_b16_8 t29 = gm_l2;
    gm_l3 = t29;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t30 = gm_l4;
            uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t32 = (t30 < t31);
            if (!t32) {
                goto gm_lb1;
            }
            {
                void * t33 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t35 = gm_l4;
                {
                    {
                        memmove(((uint8_t *)&gm_l5), (((uint8_t *)t33) + (uintptr_t)t35 * 32), 32);
                        {
                            {
                                uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t37 = (uint8_t)(t36 == ((uint8_t)0ULL));
                                if (!t37) {
                                    goto gm_lb7;
                                }
                                uint32_t t38 = GM_LD(uint32_t, (((uint8_t *)&gm_l5) + 8));
                                gm_l6 = t38;
                                void * t39 = gm_l0;
                                void * t40 = (void *)(((uint8_t *)t39) + 152);
                                uint32_t t41 = gm_l1;
                                uint32_t t42 = gm_l6;
                                gm_tcc1rq4n1avb2 t43;
                                GM_ST(uint32_t, ((uint8_t *)&t43 + 0), t41);
                                GM_ST(uint32_t, ((uint8_t *)&t43 + 4), t42);
                                gm_b0_1 t44 = gm_f_put_3g1tdpr_sso7d0d((void *)NULL, cx, NULL, t40, t43, ((uint8_t)1));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            {
                                uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t46 = (uint8_t)(t45 == ((uint8_t)1ULL));
                                if (!t46) {
                                    goto gm_lb8;
                                }
                                gm_b16_8 t47 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                                gm_l7 = t47;
                                gm_b16_8 t48 = gm_l7;
                                gm_l8 = t48;
                                gm_l9 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t49 = gm_l9;
                                        uint64_t t50 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                        uint8_t t51 = (t49 < t50);
                                        if (!t51) {
                                            goto gm_lb9;
                                        }
                                        {
                                            void * t52 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                            uint64_t t53 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                            uint64_t t54 = gm_l9;
                                            {
                                                {
                                                    gm_t9805qtonbsag t55 = GM_LD(gm_t9805qtonbsag, (((uint8_t *)t52) + (uintptr_t)t54 * 8));
                                                    gm_l10 = t55;
                                                    {
                                                        {
                                                            uint8_t t56 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
                                                            if (!t56) {
                                                                goto gm_lb15;
                                                            }
                                                            uint32_t t57 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                                                            gm_l11 = t57;
                                                            void * t58 = gm_l0;
                                                            void * t59 = (void *)(((uint8_t *)t58) + 152);
                                                            uint32_t t60 = gm_l1;
                                                            uint32_t t61 = gm_l11;
                                                            gm_tcc1rq4n1avb2 t62;
                                                            GM_ST(uint32_t, ((uint8_t *)&t62 + 0), t60);
                                                            GM_ST(uint32_t, ((uint8_t *)&t62 + 4), t61);
                                                            gm_b0_1 t63 = gm_f_put_3g1tdpr_sso7d0d((void *)NULL, cx, NULL, t59, t62, ((uint8_t)1));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb14;
                                                        }
gm_lb15:;
                                                    }
gm_lb14:;
                                                    goto gm_lb12;
                                                }
gm_lb13:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 398, 17);
                                            }
gm_lb12:;
                                        }
gm_lb11:;
                                        uint64_t t64 = gm_l9;
                                        uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                                        gm_l9 = t65;
                                    }
                                }
gm_lb9:;
                                goto gm_lb6;
                            }
gm_lb8:;
                            {
                                uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t67 = (uint8_t)(t66 == ((uint8_t)2ULL));
                                if (!t67) {
                                    goto gm_lb16;
                                }
                                void * t68 = GM_LD(void *, (((uint8_t *)&gm_l5) + 8));
                                gm_l12 = t68;
                                void * t69 = GM_LD(void *, ((((uint8_t *)&gm_l5) + 8) + 8));
                                gm_l13 = t69;
                                void * t70 = gm_l0;
                                uint32_t t71 = gm_l1;
                                void * t72 = gm_l12;
                                gm_b0_1 t73 = gm_f_assigned_53ipnmg_sso7d0d((void *)NULL, cx, NULL, t70, t71, t72);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                {
                                    {
                                        void * t74 = gm_l0;
                                        void * t75 = gm_l12;
                                        void * t76 = gm_l13;
                                        uint8_t t77 = gm_f_same_value_7pehjnc(t74, t75, t76);
                                        if (!t77) {
                                            goto gm_lb18;
                                        }
                                        void * t78 = gm_l12;
                                        gm_tl874t2atnlh3 t79 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t78) + 72));
                                        gm_tl874t2atnlh3 t80 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                        uint8_t t81 = (!gm_eqff85ac10o3(((uint8_t *)&t79), ((uint8_t *)&t80)));
                                        if (!t81) {
                                            goto gm_lb18;
                                        }
                                        void * t82 = gm_l13;
                                        gm_tl874t2atnlh3 t83 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t82) + 72));
                                        gm_tl874t2atnlh3 t84 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                        uint8_t t85 = (!gm_eqff85ac10o3(((uint8_t *)&t83), ((uint8_t *)&t84)));
                                        if (!t85) {
                                            goto gm_lb18;
                                        }
                                        void * t86 = gm_l0;
                                        void * t87 = (void *)(((uint8_t *)t86) + 208);
                                        void * t88 = gm_l12;
                                        gm_tl874t2atnlh3 t89 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t88) + 72));
                                        void * t90 = gm_l13;
                                        gm_tl874t2atnlh3 t91 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t90) + 72));
                                        gm_tl874t2atnlh3 t92 = GM_CONV(gm_tl874t2atnlh3, gm_f_to_c2nvemb(GM_CONV(gm_cseahvg8v7p0vs, t89), GM_CONV(gm_cseahvg8v7p0vs, t91)));
                                        gm_tkl42p4l412kq t93;
                                        memset(&t93, 0, sizeof t93);
                                        GM_ST(uint8_t, ((uint8_t *)&t93 + 0), ((uint8_t)5ULL));
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t93 + 8), t92);
                                        gm_b0_1 t94 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t87, &t93);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb17;
                                    }
gm_lb18:;
                                }
gm_lb17:;
                                goto gm_lb6;
                            }
gm_lb16:;
                            {
                                uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
                                uint8_t t96 = (uint8_t)(t95 == ((uint8_t)3ULL));
                                if (!t96) {
                                    goto gm_lb19;
                                }
                                gm_b16_8 t97 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                                gm_l14 = t97;
                                gm_b16_8 t98 = gm_l14;
                                gm_l15 = t98;
                                gm_l16 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t99 = gm_l16;
                                        uint64_t t100 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint8_t t101 = (t99 < t100);
                                        if (!t101) {
                                            goto gm_lb20;
                                        }
                                        {
                                            void * t102 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                            uint64_t t103 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                            uint64_t t104 = gm_l16;
                                            {
                                                {
                                                    void * t105 = GM_LD(void *, (((uint8_t *)t102) + (uintptr_t)t104 * 8));
                                                    gm_l17 = t105;
                                                    {
                                                        {
                                                            uint8_t t106 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l17)) != 0);
                                                            if (!t106) {
                                                                goto gm_lb26;
                                                            }
                                                            void * t107 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                                            gm_l18 = t107;
                                                            void * t108 = gm_l0;
                                                            uint32_t t109 = gm_l1;
                                                            void * t110 = gm_l18;
                                                            gm_b0_1 t111 = gm_f_assigned_53ipnmg_sso7d0d((void *)NULL, cx, NULL, t108, t109, t110);
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                            goto gm_lb25;
                                                        }
gm_lb26:;
                                                    }
gm_lb25:;
                                                    goto gm_lb23;
                                                }
gm_lb24:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 409, 17);
                                            }
gm_lb23:;
                                        }
gm_lb22:;
                                        uint64_t t112 = gm_l16;
                                        uint64_t t113 = (uint64_t)((uint64_t)t112 + (uint64_t)((uint64_t)1ULL));
                                        gm_l16 = t113;
                                    }
                                }
gm_lb20:;
                                goto gm_lb6;
                            }
gm_lb19:;
                            {
                                goto gm_lb6;
                            }
gm_lb27:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 395, 9);
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 394, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t114 = gm_l4;
            uint64_t t115 = (uint64_t)((uint64_t)t114 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t115;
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
extern __attribute__((aligned(4))) gm_tqs5p4n2tq19v gm_f_bool_lit_q44074e(void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_file_ok_10cjeqm(void *env, gm_node *cx, gm_node *inst, gm_tl874t2atnlh3 a0) {
    struct gm_fr_file_ok_10cjeqm F;
    gm_tl874t2atnlh3 gm_l0; /* span */
    GM_STACK_CHECK_SHALLOW(&F, 81u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l1;
    uint8_t gm_l2;
    gm_tl874t2atnlh3 t2 = gm_l0;
    gm_tl874t2atnlh3 t3 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t4 = (!gm_eqff85ac10o3(((uint8_t *)&t2), ((uint8_t *)&t3)));
    if (t4) {
        uint32_t t5 = GM_LD(uint32_t, ((uint8_t *)&gm_l0));
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_run_checks_c17ks6r *)((&F.h)->up))->l1) + 8));
        if (!((uint64_t)(t6) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 110, 90);
        uint32_t t7 = (uint32_t)t6;
        uint8_t t8 = (t5 < t7);
        gm_l2 = t8;
    } else {
        gm_l2 = ((uint8_t)0);
    }
    uint8_t t9 = gm_l2;
    if (t9) {
        void * t10 = GM_LD(void *, ((uint8_t *)&((struct gm_fr_run_checks_c17ks6r *)((&F.h)->up))->l1));
        uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&((struct gm_fr_run_checks_c17ks6r *)((&F.h)->up))->l1) + 8));
        uint32_t t12 = GM_LD(uint32_t, ((uint8_t *)&gm_l0));
        if ((uintptr_t)t12 >= (uintptr_t)(t11)) gm_trap_index((uintptr_t)t12, t11, gm_srco9vbah234t6e, 110, 113);
        uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)t10) + (uintptr_t)t12 * 1));
        gm_l1 = t13;
    } else {
        gm_l1 = ((uint8_t)0);
    }
    uint8_t t14 = gm_l1;
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_mr2g07f(void *env, gm_node *cx, gm_node *inst, void * a0);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_fn_o40bhnh(void *env, gm_node *cx, gm_node *inst, void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_array_p7ehais(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_array_p7ehais F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    uint8_t gm_l2;
    gm_tlehlk3mrhb8h gm_l3;
    void * t8 = gm_l0;
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l3, t9, GM_CONV(gm_csguankko4lmhd, t10));
    {
        {
            {
                {
                    uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t12 = (uint8_t)(t11 == ((uint8_t)11ULL));
                    if (!t12) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
                    uint8_t t14 = (uint8_t)(t13 == ((uint8_t)20ULL));
                    if (!t14) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 308, 61);
    }
gm_lb1:;
    uint8_t t15 = gm_l2;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
extern __attribute__((aligned(4))) gm_b0_1 gm_f_mutate_oi1s4vs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2);
__attribute__((aligned(4))) void gm_f_needless_pub_jqsnq13(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_needless_pub_jqsnq13 F;
    void * gm_l0; /* c */
    uint64_t gm_l1; /* d */
    gm_b16_8 gm_l2; /* scoped */
    void * gm_l3; /* s */
    void * gm_l4; /* decl */
    gm_b16_8 gm_l5; /* name */
    uint8_t gm_l6; /* candidate */
    gm_tl874t2atnlh3 gm_l7; /* span */
    uint8_t gm_l8; /* file_ok */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    GM_STACK_CHECK(&F, 708u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    gm_th2lqbo77pvsc gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    void * t27 = gm_l0;
    void * t28 = GM_LD(void *, ((uint8_t *)t27));
    gm_l3 = t28;
    void * t29 = gm_l3;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 240));
    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 240) + 8));
    uint64_t t33 = gm_l1;
    if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srco9vbah234t6e, 266, 14);
    void * t34 = (void *)(((uint8_t *)t31) + (uintptr_t)t33 * 216);
    gm_l4 = t34;
    void * t35 = gm_l4;
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)t35));
    gm_l5 = t36;
    void * t37 = gm_l4;
    {
        {
            uint8_t t38 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)0ULL));
            if (!t39) {
                goto gm_lb2;
            }
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
            if (!t41) {
                goto gm_lb3;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)2ULL));
            if (!t43) {
                goto gm_lb4;
            }
            void * t44 = gm_l0;
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t44) + 8));
            gm_l6 = t45;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 268, 18);
    }
gm_lb1:;
    void * t46 = gm_l4;
    gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t46) + 16));
    gm_l7 = t47;
    gm_tl874t2atnlh3 t48 = gm_l7;
    gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t50 = (!gm_eqff85ac10o3(((uint8_t *)&t48), ((uint8_t *)&t49)));
    if (t50) {
        uint32_t t51 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if (!((uint64_t)(t52) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 274, 57);
        uint32_t t53 = (uint32_t)t52;
        uint8_t t54 = (t51 < t53);
        gm_l16 = t54;
    } else {
        gm_l16 = ((uint8_t)0);
    }
    uint8_t t55 = gm_l16;
    if (t55) {
        void * t56 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint32_t t58 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
        if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srco9vbah234t6e, 274, 80);
        uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)t56) + (uintptr_t)t58 * 1));
        gm_l15 = t59;
    } else {
        gm_l15 = ((uint8_t)0);
    }
    uint8_t t60 = gm_l15;
    gm_l8 = t60;
    uint8_t t61 = gm_l6;
    uint8_t t62 = (uint8_t)!t61;
    if (t62) {
        gm_l20 = ((uint8_t)1);
    } else {
        gm_b16_8 t63 = gm_l5;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sog4rksrmsqd2));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(4));
        uint8_t t65 = (gm_eq0iqiubfm7e(((uint8_t *)&t63), ((uint8_t *)&t64)));
        gm_l20 = t65;
    }
    uint8_t t66 = gm_l20;
    if (t66) {
        gm_l19 = ((uint8_t)1);
    } else {
        void * t67 = gm_l3;
        void * t68 = GM_LD(void *, ((uint8_t *)t67));
        void * t69 = GM_LD(void *, (((uint8_t *)t68) + 200));
        uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 200) + 8));
        void * t71 = gm_l4;
        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)t71) + 32));
        if ((uintptr_t)t72 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t72, t70, gm_srco9vbah234t6e, 275, 43);
        uint8_t t73 = GM_LD(uint8_t, ((((uint8_t *)t69) + (uintptr_t)t72 * 184) + 112));
        gm_l19 = t73;
    }
    uint8_t t74 = gm_l19;
    if (t74) {
        gm_l18 = ((uint8_t)1);
    } else {
        uint8_t t75 = gm_l8;
        uint8_t t76 = (uint8_t)!t75;
        gm_l18 = t76;
    }
    uint8_t t77 = gm_l18;
    if (t77) {
        gm_l17 = ((uint8_t)1);
    } else {
        void * t78 = gm_l3;
        uint64_t t79 = gm_l1;
        uint8_t t80 = gm_f_is_used_outside_tbk81ks(t78, t79);
        gm_l17 = t80;
    }
    uint8_t t81 = gm_l17;
    if (t81) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t82 = gm_l4;
    gm_b16_8 t83 = GM_LD(gm_b16_8, ((((uint8_t *)t82) + 40) + 40));
    gm_l9 = t83;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t84 = gm_l10;
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t86 = (t84 < t85);
            if (!t86) {
                goto gm_lb5;
            }
            {
                void * t87 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t89 = gm_l10;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l11), (((uint8_t *)t87) + (uintptr_t)t89 * 72), 72);
                        }
                        {
                            gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                            gm_b16_8 t91;
                            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_spe8t3e79vnal));
                            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(6));
                            gm_b16_8 t92;
                            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_s1ft2nrvnhcbp));
                            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(9));
                            gm_t6j6smj7qoctu t93;
                            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t91);
                            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t92);
                            uint8_t t94 = 0;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t93) + 0, ((uint8_t *)&t90))) t94 = 1;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t93) + 16, ((uint8_t *)&t90))) t94 = 1;
                            uint8_t t95 = (uint8_t)(t94);
                            if (t95) {
                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                goto gm_fdone;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 278, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t96 = gm_l10;
            uint64_t t97 = (uint64_t)((uint64_t)t96 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t97;
        }
    }
gm_lb5:;
    {
        {
            {
                void * t98 = gm_l4;
                uint8_t t99 = GM_LD(uint8_t, (((((uint8_t *)t98) + 40) + 64) + 0));
                uint8_t t100 = (uint8_t)(t99 == ((uint8_t)0ULL));
                if (!t100) {
                    goto gm_lb11;
                }
                memmove(((uint8_t *)&F.l12), (((((uint8_t *)t98) + 40) + 64) + 8), 64);
            }
            {
                void * t101 = gm_l3;
                uint64_t t102 = gm_l1;
                gm_f_state_a5bnsjb((void *)&F.l13, (void *)NULL, cx, NULL, t101, t102);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)2ULL));
                    if (!t104) {
                        goto gm_lb13;
                    }
                    {
                        memmove(((uint8_t *)&F.l14), (((uint8_t *)&F.l13) + 8), 112);
                    }
                    void * t105 = GM_LD(void *, (((uint8_t *)&F.l12) + 40));
                    {
                        {
                            uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t105) + 8) + 0));
                            uint8_t t107 = (uint8_t)(t106 == ((uint8_t)35ULL));
                            if (!t107) {
                                goto gm_lb15;
                            }
                            gm_l23 = ((uint8_t)1);
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            gm_l23 = ((uint8_t)0);
                            goto gm_lb14;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 284, 8);
                    }
gm_lb14:;
                    uint8_t t108 = gm_l23;
                    if (t108) {
                        {
                            {
                                uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                                uint8_t t110 = (uint8_t)(t109 == ((uint8_t)6ULL));
                                if (!t110) {
                                    goto gm_lb18;
                                }
                                gm_l24 = ((uint8_t)1);
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                gm_l24 = ((uint8_t)0);
                                goto gm_lb17;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 285, 12);
                        }
gm_lb17:;
                        uint8_t t111 = gm_l24;
                        if (t111) {
                            gm_b16_8 t112;
                            GM_ST(void *, (uint8_t *)&t112, (void *)(gm_sq0dqiq83b924));
                            GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t112);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                    }
                    {
                        {
                            uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)8ULL));
                            if (!t114) {
                                goto gm_lb21;
                            }
                            gm_l26 = ((uint8_t)1);
                            goto gm_lb20;
                        }
gm_lb21:;
                        {
                            gm_l26 = ((uint8_t)0);
                            goto gm_lb20;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 287, 8);
                    }
gm_lb20:;
                    uint8_t t115 = gm_l26;
                    if (t115) {
                        gm_l25 = ((uint8_t)1);
                    } else {
                        {
                            {
                                uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                                uint8_t t117 = (uint8_t)(t116 == ((uint8_t)9ULL));
                                if (!t117) {
                                    goto gm_lb24;
                                }
                                gm_l27 = ((uint8_t)1);
                                goto gm_lb23;
                            }
gm_lb24:;
                            {
                                gm_l27 = ((uint8_t)0);
                                goto gm_lb23;
                            }
gm_lb25:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 287, 26);
                        }
gm_lb23:;
                        uint8_t t118 = gm_l27;
                        gm_l25 = t118;
                    }
                    uint8_t t119 = gm_l25;
                    if (t119) {
                        gm_b16_8 t120;
                        GM_ST(void *, (uint8_t *)&t120, (void *)(gm_svklio0qebpog));
                        GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t120);
                        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                        goto gm_fdone;
                    }
                    {
                        memset(&gm_l22, 0, sizeof gm_l22);
                    }
                    goto gm_lb12;
                }
gm_lb13:;
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
                gm_l22 = GM_ZERO(gm_th2lqbo77pvsc);
            }
gm_lb12:;
            {
                memmove(((uint8_t *)&gm_l21), ((uint8_t *)&gm_l22), 24);
            }
            goto gm_lb10;
        }
gm_lb11:;
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
        gm_l21 = GM_ZERO(gm_th2lqbo77pvsc);
    }
gm_lb10:;
    memmove(gm_out, ((uint8_t *)&gm_l21), 24);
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
__attribute__((aligned(4))) void gm_f_needless_pub_jqsnq13_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_needless_pub_jqsnq13 F;
    void * gm_l0; /* c */
    uint64_t gm_l1; /* d */
    gm_b16_8 gm_l2; /* scoped */
    void * gm_l3; /* s */
    void * gm_l4; /* decl */
    gm_b16_8 gm_l5; /* name */
    uint8_t gm_l6; /* candidate */
    gm_tl874t2atnlh3 gm_l7; /* span */
    uint8_t gm_l8; /* file_ok */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    GM_STACK_CHECK(&F, 708u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    uint8_t gm_l18;
    uint8_t gm_l19;
    uint8_t gm_l20;
    gm_th2lqbo77pvsc gm_l21;
    gm_th2lqbo77pvsc gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    uint8_t gm_l25;
    uint8_t gm_l26;
    uint8_t gm_l27;
    void * t27 = gm_l0;
    void * t28 = GM_LD(void *, ((uint8_t *)t27));
    gm_l3 = t28;
    void * t29 = gm_l3;
    void * t30 = GM_LD(void *, ((uint8_t *)t29));
    void * t31 = GM_LD(void *, (((uint8_t *)t30) + 240));
    uint64_t t32 = GM_LD(uint64_t, ((((uint8_t *)t30) + 240) + 8));
    uint64_t t33 = gm_l1;
    if ((uintptr_t)t33 >= (uintptr_t)(t32)) gm_trap_index((uintptr_t)t33, t32, gm_srco9vbah234t6e, 266, 14);
    void * t34 = (void *)(((uint8_t *)t31) + (uintptr_t)t33 * 216);
    gm_l4 = t34;
    void * t35 = gm_l4;
    gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)t35));
    gm_l5 = t36;
    void * t37 = gm_l4;
    {
        {
            uint8_t t38 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t39 = (uint8_t)(t38 == ((uint8_t)0ULL));
            if (!t39) {
                goto gm_lb2;
            }
            gm_l6 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t40 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)1ULL));
            if (!t41) {
                goto gm_lb3;
            }
            gm_l6 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((((uint8_t *)t37) + 40) + 56) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)2ULL));
            if (!t43) {
                goto gm_lb4;
            }
            void * t44 = gm_l0;
            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)t44) + 8));
            gm_l6 = t45;
            goto gm_lb1;
        }
gm_lb4:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 268, 18);
    }
gm_lb1:;
    void * t46 = gm_l4;
    gm_tl874t2atnlh3 t47 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t46) + 16));
    gm_l7 = t47;
    gm_tl874t2atnlh3 t48 = gm_l7;
    gm_tl874t2atnlh3 t49 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
    uint8_t t50 = (!gm_eqff85ac10o3(((uint8_t *)&t48), ((uint8_t *)&t49)));
    if (t50) {
        uint32_t t51 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
        uint64_t t52 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if (!((uint64_t)(t52) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 274, 57);
        uint32_t t53 = (uint32_t)t52;
        uint8_t t54 = (t51 < t53);
        gm_l16 = t54;
    } else {
        gm_l16 = ((uint8_t)0);
    }
    uint8_t t55 = gm_l16;
    if (t55) {
        void * t56 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t57 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint32_t t58 = GM_LD(uint32_t, ((uint8_t *)&gm_l7));
        if ((uintptr_t)t58 >= (uintptr_t)(t57)) gm_trap_index((uintptr_t)t58, t57, gm_srco9vbah234t6e, 274, 80);
        uint8_t t59 = GM_LD(uint8_t, (((uint8_t *)t56) + (uintptr_t)t58 * 1));
        gm_l15 = t59;
    } else {
        gm_l15 = ((uint8_t)0);
    }
    uint8_t t60 = gm_l15;
    gm_l8 = t60;
    uint8_t t61 = gm_l6;
    uint8_t t62 = (uint8_t)!t61;
    if (t62) {
        gm_l20 = ((uint8_t)1);
    } else {
        gm_b16_8 t63 = gm_l5;
        gm_b16_8 t64;
        GM_ST(void *, (uint8_t *)&t64, (void *)(gm_sog4rksrmsqd2));
        GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(4));
        uint8_t t65 = (gm_eq0iqiubfm7e(((uint8_t *)&t63), ((uint8_t *)&t64)));
        gm_l20 = t65;
    }
    uint8_t t66 = gm_l20;
    if (t66) {
        gm_l19 = ((uint8_t)1);
    } else {
        void * t67 = gm_l3;
        void * t68 = GM_LD(void *, ((uint8_t *)t67));
        void * t69 = GM_LD(void *, (((uint8_t *)t68) + 200));
        uint64_t t70 = GM_LD(uint64_t, ((((uint8_t *)t68) + 200) + 8));
        void * t71 = gm_l4;
        uint64_t t72 = GM_LD(uint64_t, (((uint8_t *)t71) + 32));
        if ((uintptr_t)t72 >= (uintptr_t)(t70)) gm_trap_index((uintptr_t)t72, t70, gm_srco9vbah234t6e, 275, 43);
        uint8_t t73 = GM_LD(uint8_t, ((((uint8_t *)t69) + (uintptr_t)t72 * 184) + 112));
        gm_l19 = t73;
    }
    uint8_t t74 = gm_l19;
    if (t74) {
        gm_l18 = ((uint8_t)1);
    } else {
        uint8_t t75 = gm_l8;
        uint8_t t76 = (uint8_t)!t75;
        gm_l18 = t76;
    }
    uint8_t t77 = gm_l18;
    if (t77) {
        gm_l17 = ((uint8_t)1);
    } else {
        void * t78 = gm_l3;
        uint64_t t79 = gm_l1;
        uint8_t t80 = gm_f_is_used_outside_tbk81ks(t78, t79);
        gm_l17 = t80;
    }
    uint8_t t81 = gm_l17;
    if (t81) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    void * t82 = gm_l4;
    gm_b16_8 t83 = GM_LD(gm_b16_8, ((((uint8_t *)t82) + 40) + 40));
    gm_l9 = t83;
    gm_l10 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t84 = gm_l10;
            uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
            uint8_t t86 = (t84 < t85);
            if (!t86) {
                goto gm_lb5;
            }
            {
                void * t87 = GM_LD(void *, ((uint8_t *)&gm_l9));
                uint64_t t88 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                uint64_t t89 = gm_l10;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l11), (((uint8_t *)t87) + (uintptr_t)t89 * 72), 72);
                        }
                        {
                            gm_b16_8 t90 = GM_LD(gm_b16_8, ((uint8_t *)&F.l11));
                            gm_b16_8 t91;
                            GM_ST(void *, (uint8_t *)&t91, (void *)(gm_spe8t3e79vnal));
                            GM_ST(uintptr_t, (uint8_t *)&t91 + 8, (uintptr_t)(6));
                            gm_b16_8 t92;
                            GM_ST(void *, (uint8_t *)&t92, (void *)(gm_s1ft2nrvnhcbp));
                            GM_ST(uintptr_t, (uint8_t *)&t92 + 8, (uintptr_t)(9));
                            gm_t6j6smj7qoctu t93;
                            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 0), t91);
                            GM_ST(gm_b16_8, ((uint8_t *)&t93 + 16), t92);
                            uint8_t t94 = 0;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t93) + 0, ((uint8_t *)&t90))) t94 = 1;
                            if (gm_eq0iqiubfm7e(((uint8_t *)&t93) + 16, ((uint8_t *)&t90))) t94 = 1;
                            uint8_t t95 = (uint8_t)(t94);
                            if (t95) {
                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                goto gm_fdone;
                            }
                        }
                        goto gm_lb8;
                    }
gm_lb9:;
                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 278, 5);
                }
gm_lb8:;
            }
gm_lb7:;
            uint64_t t96 = gm_l10;
            uint64_t t97 = (uint64_t)((uint64_t)t96 + (uint64_t)((uint64_t)1ULL));
            gm_l10 = t97;
        }
    }
gm_lb5:;
    {
        {
            {
                void * t98 = gm_l4;
                uint8_t t99 = GM_LD(uint8_t, (((((uint8_t *)t98) + 40) + 64) + 0));
                uint8_t t100 = (uint8_t)(t99 == ((uint8_t)0ULL));
                if (!t100) {
                    goto gm_lb11;
                }
                memmove(((uint8_t *)&F.l12), (((((uint8_t *)t98) + 40) + 64) + 8), 64);
            }
            {
                void * t101 = gm_l3;
                uint64_t t102 = gm_l1;
                gm_f_state_a5bnsjb_sso7d0d((void *)&F.l13, (void *)NULL, cx, NULL, t101, t102);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            {
                {
                    uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&F.l13) + 0));
                    uint8_t t104 = (uint8_t)(t103 == ((uint8_t)2ULL));
                    if (!t104) {
                        goto gm_lb13;
                    }
                    {
                        memmove(((uint8_t *)&F.l14), (((uint8_t *)&F.l13) + 8), 112);
                    }
                    void * t105 = GM_LD(void *, (((uint8_t *)&F.l12) + 40));
                    {
                        {
                            uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t105) + 8) + 0));
                            uint8_t t107 = (uint8_t)(t106 == ((uint8_t)35ULL));
                            if (!t107) {
                                goto gm_lb15;
                            }
                            gm_l23 = ((uint8_t)1);
                            goto gm_lb14;
                        }
gm_lb15:;
                        {
                            gm_l23 = ((uint8_t)0);
                            goto gm_lb14;
                        }
gm_lb16:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 284, 8);
                    }
gm_lb14:;
                    uint8_t t108 = gm_l23;
                    if (t108) {
                        {
                            {
                                uint8_t t109 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                                uint8_t t110 = (uint8_t)(t109 == ((uint8_t)6ULL));
                                if (!t110) {
                                    goto gm_lb18;
                                }
                                gm_l24 = ((uint8_t)1);
                                goto gm_lb17;
                            }
gm_lb18:;
                            {
                                gm_l24 = ((uint8_t)0);
                                goto gm_lb17;
                            }
gm_lb19:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 285, 12);
                        }
gm_lb17:;
                        uint8_t t111 = gm_l24;
                        if (t111) {
                            gm_b16_8 t112;
                            GM_ST(void *, (uint8_t *)&t112, (void *)(gm_sq0dqiq83b924));
                            GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(8));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                            GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t112);
                            ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                            goto gm_fdone;
                        }
                    }
                    {
                        {
                            uint8_t t113 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                            uint8_t t114 = (uint8_t)(t113 == ((uint8_t)8ULL));
                            if (!t114) {
                                goto gm_lb21;
                            }
                            gm_l26 = ((uint8_t)1);
                            goto gm_lb20;
                        }
gm_lb21:;
                        {
                            gm_l26 = ((uint8_t)0);
                            goto gm_lb20;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 287, 8);
                    }
gm_lb20:;
                    uint8_t t115 = gm_l26;
                    if (t115) {
                        gm_l25 = ((uint8_t)1);
                    } else {
                        {
                            {
                                uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)&F.l14) + 0));
                                uint8_t t117 = (uint8_t)(t116 == ((uint8_t)9ULL));
                                if (!t117) {
                                    goto gm_lb24;
                                }
                                gm_l27 = ((uint8_t)1);
                                goto gm_lb23;
                            }
gm_lb24:;
                            {
                                gm_l27 = ((uint8_t)0);
                                goto gm_lb23;
                            }
gm_lb25:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 287, 26);
                        }
gm_lb23:;
                        uint8_t t118 = gm_l27;
                        gm_l25 = t118;
                    }
                    uint8_t t119 = gm_l25;
                    if (t119) {
                        gm_b16_8 t120;
                        GM_ST(void *, (uint8_t *)&t120, (void *)(gm_svklio0qebpog));
                        GM_ST(uintptr_t, (uint8_t *)&t120 + 8, (uintptr_t)(8));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t120);
                        ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                        goto gm_fdone;
                    }
                    {
                        memset(&gm_l22, 0, sizeof gm_l22);
                    }
                    goto gm_lb12;
                }
gm_lb13:;
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
                gm_l22 = GM_ZERO(gm_th2lqbo77pvsc);
            }
gm_lb12:;
            {
                memmove(((uint8_t *)&gm_l21), ((uint8_t *)&gm_l22), 24);
            }
            goto gm_lb10;
        }
gm_lb11:;
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
        gm_l21 = GM_ZERO(gm_th2lqbo77pvsc);
    }
gm_lb10:;
    memmove(gm_out, ((uint8_t *)&gm_l21), 24);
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
__attribute__((aligned(4))) uint8_t gm_f_path_eq_l3qbb7v(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_path_eq_l3qbb7v F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    uint32_t gm_l2; /* x */
    uint32_t gm_l3; /* y */
    uint32_t gm_l4; /* l1 */
    uint32_t gm_l5; /* x */
    uint32_t gm_l6; /* l2 */
    uint32_t gm_l7; /* y */
    uint64_t gm_l8; /* x */
    uint64_t gm_l9; /* y */
    void * gm_l10; /* b1 */
    uint32_t gm_l11; /* x1 */
    void * gm_l12; /* b2 */
    uint32_t gm_l13; /* x2 */
    void * gm_l14; /* x */
    void * gm_l15; /* y */
    void * gm_l16; /* b1 */
    void * gm_l17; /* x1 */
    void * gm_l18; /* b2 */
    void * gm_l19; /* x2 */
    GM_STACK_CHECK(&F, 471u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l22;
    uint8_t gm_l23;
    uint8_t gm_l24;
    void * t26 = gm_l0;
    {
        {
            uint8_t t27 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)15ULL));
            if (!t28) {
                goto gm_lb2;
            }
            uint32_t t29 = GM_LD(uint32_t, ((((uint8_t *)t26) + 8) + 8));
            gm_l2 = t29;
            {
                {
                    void * t30 = gm_l1;
                    uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t30) + 8) + 0));
                    uint8_t t32 = (uint8_t)(t31 == ((uint8_t)15ULL));
                    if (!t32) {
                        goto gm_lb4;
                    }
                    uint32_t t33 = GM_LD(uint32_t, ((((uint8_t *)t30) + 8) + 8));
                    gm_l3 = t33;
                    uint32_t t34 = gm_l2;
                    uint32_t t35 = gm_l3;
                    uint8_t t36 = ((t34 == t35));
                    F.ret = t36;
                    goto gm_fret;
                }
gm_lb4:;
            }
gm_lb3:;
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t37 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t38 = (uint8_t)(t37 == ((uint8_t)16ULL));
            if (!t38) {
                goto gm_lb5;
            }
            uint32_t t39 = GM_LD(uint32_t, ((((uint8_t *)t26) + 8) + 8));
            gm_l4 = t39;
            uint32_t t40 = GM_LD(uint32_t, (((((uint8_t *)t26) + 8) + 8) + 4));
            gm_l5 = t40;
            {
                {
                    void * t41 = gm_l1;
                    uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t41) + 8) + 0));
                    uint8_t t43 = (uint8_t)(t42 == ((uint8_t)16ULL));
                    if (!t43) {
                        goto gm_lb7;
                    }
                    uint32_t t44 = GM_LD(uint32_t, ((((uint8_t *)t41) + 8) + 8));
                    gm_l6 = t44;
                    uint32_t t45 = GM_LD(uint32_t, (((((uint8_t *)t41) + 8) + 8) + 4));
                    gm_l7 = t45;
                    uint32_t t46 = gm_l4;
                    uint32_t t47 = gm_l6;
                    uint8_t t48 = ((t46 == t47));
                    if (t48) {
                        uint32_t t49 = gm_l5;
                        uint32_t t50 = gm_l7;
                        uint8_t t51 = ((t49 == t50));
                        gm_l23 = t51;
                    } else {
                        gm_l23 = ((uint8_t)0);
                    }
                    uint8_t t52 = gm_l23;
                    F.ret = t52;
                    goto gm_fret;
                }
gm_lb7:;
            }
gm_lb6:;
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t53 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t54 = (uint8_t)(t53 == ((uint8_t)17ULL));
            if (!t54) {
                goto gm_lb8;
            }
            uint64_t t55 = GM_LD(uint64_t, (((((uint8_t *)t26) + 8) + 8) + 16));
            gm_l8 = t55;
            {
                {
                    void * t56 = gm_l1;
                    uint8_t t57 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t58 = (uint8_t)(t57 == ((uint8_t)17ULL));
                    if (!t58) {
                        goto gm_lb10;
                    }
                    uint64_t t59 = GM_LD(uint64_t, (((((uint8_t *)t56) + 8) + 8) + 16));
                    gm_l9 = t59;
                    uint64_t t60 = gm_l8;
                    uint64_t t61 = gm_l9;
                    uint8_t t62 = ((t60 == t61));
                    F.ret = t62;
                    goto gm_fret;
                }
gm_lb10:;
            }
gm_lb9:;
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t63 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t64 = (uint8_t)(t63 == ((uint8_t)19ULL));
            if (!t64) {
                goto gm_lb11;
            }
            void * t65 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l10 = t65;
            uint32_t t66 = GM_LD(uint32_t, (((((uint8_t *)t26) + 8) + 8) + 8));
            gm_l11 = t66;
            {
                {
                    void * t67 = gm_l1;
                    uint8_t t68 = GM_LD(uint8_t, ((((uint8_t *)t67) + 8) + 0));
                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)19ULL));
                    if (!t69) {
                        goto gm_lb13;
                    }
                    void * t70 = GM_LD(void *, ((((uint8_t *)t67) + 8) + 8));
                    gm_l12 = t70;
                    uint32_t t71 = GM_LD(uint32_t, (((((uint8_t *)t67) + 8) + 8) + 8));
                    gm_l13 = t71;
                    uint32_t t72 = gm_l11;
                    uint32_t t73 = gm_l13;
                    uint8_t t74 = ((t72 == t73));
                    if (t74) {
                        void * t75 = gm_l10;
                        void * t76 = gm_l12;
                        uint8_t t77 = gm_f_path_eq_l3qbb7v(t75, t76);
                        gm_l24 = t77;
                    } else {
                        gm_l24 = ((uint8_t)0);
                    }
                    uint8_t t78 = gm_l24;
                    F.ret = t78;
                    goto gm_fret;
                }
gm_lb13:;
            }
gm_lb12:;
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb11:;
        {
            uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t80 = (uint8_t)(t79 == ((uint8_t)18ULL));
            if (!t80) {
                goto gm_lb14;
            }
            void * t81 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l14 = t81;
            {
                {
                    void * t82 = gm_l1;
                    uint8_t t83 = GM_LD(uint8_t, ((((uint8_t *)t82) + 8) + 0));
                    uint8_t t84 = (uint8_t)(t83 == ((uint8_t)18ULL));
                    if (!t84) {
                        goto gm_lb16;
                    }
                    void * t85 = GM_LD(void *, ((((uint8_t *)t82) + 8) + 8));
                    gm_l15 = t85;
                    void * t86 = gm_l14;
                    void * t87 = gm_l15;
                    uint8_t t88 = gm_f_path_eq_l3qbb7v(t86, t87);
                    F.ret = t88;
                    goto gm_fret;
                }
gm_lb16:;
            }
gm_lb15:;
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb14:;
        {
            uint8_t t89 = GM_LD(uint8_t, ((((uint8_t *)t26) + 8) + 0));
            uint8_t t90 = (uint8_t)(t89 == ((uint8_t)20ULL));
            if (!t90) {
                goto gm_lb17;
            }
            void * t91 = GM_LD(void *, ((((uint8_t *)t26) + 8) + 8));
            gm_l16 = t91;
            void * t92 = GM_LD(void *, (((((uint8_t *)t26) + 8) + 8) + 8));
            gm_l17 = t92;
            {
                {
                    void * t93 = gm_l1;
                    uint8_t t94 = GM_LD(uint8_t, ((((uint8_t *)t93) + 8) + 0));
                    uint8_t t95 = (uint8_t)(t94 == ((uint8_t)20ULL));
                    if (!t95) {
                        goto gm_lb19;
                    }
                    void * t96 = GM_LD(void *, ((((uint8_t *)t93) + 8) + 8));
                    gm_l18 = t96;
                    void * t97 = GM_LD(void *, (((((uint8_t *)t93) + 8) + 8) + 8));
                    gm_l19 = t97;
                    void * t98 = gm_l16;
                    void * t99 = gm_l18;
                    uint8_t t100 = gm_f_path_eq_l3qbb7v(t98, t99);
                    uint8_t t101 = (uint8_t)!t100;
                    if (t101) {
                        F.ret = ((uint8_t)0);
                        goto gm_fret;
                    }
                    {
                        {
                            void * t102 = gm_l17;
                            uint8_t t103 = GM_LD(uint8_t, ((((uint8_t *)t102) + 8) + 0));
                            uint8_t t104 = (uint8_t)(t103 == ((uint8_t)0ULL));
                            if (!t104) {
                                goto gm_lb21;
                            }
                            memmove(((uint8_t *)&F.l20), ((((uint8_t *)t102) + 8) + 8), 48);
                            {
                                {
                                    {
                                        void * t105 = gm_l19;
                                        uint8_t t106 = GM_LD(uint8_t, ((((uint8_t *)t105) + 8) + 0));
                                        uint8_t t107 = (uint8_t)(t106 == ((uint8_t)0ULL));
                                        if (!t107) {
                                            goto gm_lb23;
                                        }
                                        memmove(((uint8_t *)&F.l21), ((((uint8_t *)t105) + 8) + 8), 48);
                                    }
                                    {
                                        uint8_t t108 = gm_f_eq_60fjn21(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l20)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l21)));
                                        F.ret = t108;
                                        goto gm_fret;
                                    }
                                }
gm_lb23:;
                            }
gm_lb22:;
                            goto gm_lb20;
                        }
gm_lb21:;
                    }
gm_lb20:;
                    void * t109 = gm_l17;
                    void * t110 = gm_l19;
                    uint8_t t111 = gm_f_path_eq_l3qbb7v(t109, t110);
                    F.ret = t111;
                    goto gm_fret;
                }
gm_lb19:;
            }
gm_lb18:;
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb17:;
        {
            gm_l22 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb24:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 445, 58);
    }
gm_lb1:;
    uint8_t t112 = gm_l22;
    F.ret = t112;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_t736djc66po0l gm_f_root_oq23mha(void * a0, uint32_t a1, void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_root_oq23mha F;
    void * gm_l0; /* c */
    uint32_t gm_l1; /* f */
    void * gm_l2; /* e */
    uint32_t gm_l3; /* l */
    uint32_t gm_l4; /* levels */
    uint32_t gm_l5; /* local */
    uint32_t gm_l6; /* fr */
    void * gm_l7; /* base */
    void * gm_l8; /* base */
    gm_tao63pk3r18v5 gm_l9; /* sl */
    GM_STACK_CHECK(&F, 433u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_t9805qtonbsag gm_l10;
    void * t9 = gm_l2;
    {
        {
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)15ULL));
            if (!t11) {
                goto gm_lb2;
            }
            uint32_t t12 = GM_LD(uint32_t, ((((uint8_t *)t9) + 8) + 8));
            gm_l3 = t12;
            uint32_t t13 = gm_l1;
            uint32_t t14 = gm_l3;
            gm_tcc1rq4n1avb2 t15;
            GM_ST(uint32_t, ((uint8_t *)&t15 + 0), t13);
            GM_ST(uint32_t, ((uint8_t *)&t15 + 4), t14);
            gm_t736djc66po0l t16;
            GM_ST(uint8_t, (uint8_t *)&t16 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t16 + 10, 0);
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t16), t15);
            ((uint8_t *)&t16)[8] = 1;
            F.ret = t16;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t17 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)16ULL));
            if (!t18) {
                goto gm_lb3;
            }
            uint32_t t19 = GM_LD(uint32_t, ((((uint8_t *)t9) + 8) + 8));
            gm_l4 = t19;
            uint32_t t20 = GM_LD(uint32_t, (((((uint8_t *)t9) + 8) + 8) + 4));
            gm_l5 = t20;
            void * t21 = gm_l0;
            void * t22 = GM_LD(void *, ((uint8_t *)t21));
            uint32_t t23 = gm_l1;
            uint32_t t24 = gm_l4;
            gm_t9805qtonbsag t25 = gm_f_frame_up_h0ddp1d(t22, t23, t24);
            gm_l10 = t25;
            uint8_t t26 = (uint8_t)((((uint8_t *)&gm_l10))[4] != 0);
            if (t26) {
                uint32_t t27 = GM_LD(uint32_t, ((uint8_t *)&gm_l10));
                gm_l6 = t27;
            } else {
                gm_t736djc66po0l t28;
                memset(&t28, 0, sizeof t28);
                F.ret = t28;
                goto gm_fret;
            }
            uint32_t t29 = gm_l6;
            uint32_t t30 = gm_l5;
            gm_tcc1rq4n1avb2 t31;
            GM_ST(uint32_t, ((uint8_t *)&t31 + 0), t29);
            GM_ST(uint32_t, ((uint8_t *)&t31 + 4), t30);
            gm_t736djc66po0l t32;
            GM_ST(uint8_t, (uint8_t *)&t32 + 9, 0);
            GM_ST(uint16_t, (uint8_t *)&t32 + 10, 0);
            GM_ST(gm_tcc1rq4n1avb2, ((uint8_t *)&t32), t31);
            ((uint8_t *)&t32)[8] = 1;
            F.ret = t32;
            goto gm_fret;
        }
gm_lb3:;
        {
            uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t34 = (uint8_t)(t33 == ((uint8_t)19ULL));
            if (!t34) {
                goto gm_lb4;
            }
            void * t35 = GM_LD(void *, ((((uint8_t *)t9) + 8) + 8));
            gm_l7 = t35;
            void * t36 = gm_l0;
            uint32_t t37 = gm_l1;
            void * t38 = gm_l7;
            gm_t736djc66po0l t39 = gm_f_root_oq23mha(t36, t37, t38);
            F.ret = t39;
            goto gm_fret;
        }
gm_lb4:;
        {
            uint8_t t40 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t41 = (uint8_t)(t40 == ((uint8_t)20ULL));
            if (!t41) {
                goto gm_lb5;
            }
            void * t42 = GM_LD(void *, ((((uint8_t *)t9) + 8) + 8));
            gm_l8 = t42;
            void * t43 = gm_l0;
            void * t44 = GM_LD(void *, ((uint8_t *)t43));
            void * t45 = gm_l8;
            gm_t88rcucg1b7uk t46 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t45));
            uint8_t t47 = gm_f_is_array_p7ehais(t44, GM_CONV(gm_csguankko4lmhd, t46));
            if (t47) {
                void * t48 = gm_l0;
                uint32_t t49 = gm_l1;
                void * t50 = gm_l8;
                gm_t736djc66po0l t51 = gm_f_root_oq23mha(t48, t49, t50);
                F.ret = t51;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t52 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t53 = (uint8_t)(t52 == ((uint8_t)21ULL));
            if (!t53) {
                goto gm_lb6;
            }
            memmove(((uint8_t *)&gm_l9), ((((uint8_t *)t9) + 8) + 8), 32);
            void * t54 = gm_l0;
            void * t55 = GM_LD(void *, ((uint8_t *)t54));
            void * t56 = GM_LD(void *, ((uint8_t *)&gm_l9));
            gm_t88rcucg1b7uk t57 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t56));
            uint8_t t58 = gm_f_is_array_p7ehais(t55, GM_CONV(gm_csguankko4lmhd, t57));
            if (t58) {
                void * t59 = gm_l0;
                uint32_t t60 = gm_l1;
                void * t61 = GM_LD(void *, ((uint8_t *)&gm_l9));
                gm_t736djc66po0l t62 = gm_f_root_oq23mha(t59, t60, t61);
                F.ret = t62;
                goto gm_fret;
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 294, 5);
    }
gm_lb1:;
    gm_t736djc66po0l t63;
    memset(&t63, 0, sizeof t63);
    F.ret = t63;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b0_1 gm_f_run_checks_c17ks6r(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_run_checks_c17ks6r F;
    void * gm_l0; /* c */
    void * gm_l2; /* s */
    gm_closure gm_l3; /* file_ok */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint32_t gm_l11; /* f */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    uint32_t gm_l15; /* f */
    void * gm_l16; /* body */
    uint32_t gm_l18; /* outer */
    gm_tf5srh4mp4b3i gm_l19; /* me */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint32_t gm_l22; /* callee */
    uint32_t gm_l23; /* g */
    uint64_t gm_l24; /* d */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* k */
    void * gm_l28; /* init */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint32_t gm_l32; /* callee */
    uint64_t gm_l33; /* d */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint32_t gm_l36; /* f */
    gm_t6j6smj7qoctu gm_l37; /* may */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* i */
    void * gm_l44; /* d */
    uint32_t gm_l46; /* f */
    void * gm_l47; /* sum */
    void * gm_l48; /* sig */
    gm_b16_8 gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    gm_tf1bjg81u0glv gm_l52; /* x */
    gm_b16_8 gm_l53; /* name */
    uint8_t gm_l54; /* declared */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    uint64_t gm_l57; /* j */
    uint64_t gm_l59; /* t */
    uint64_t gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    uint64_t gm_l62; /* i */
    uint32_t gm_l63; /* f */
    gm_b16_8 gm_l65; /* <tmp> */
    uint64_t gm_l66; /* <tmp> */
    void * gm_l68; /* def */
    uint8_t gm_l69; /* own_params */
    gm_b16_8 gm_l70; /* <tmp> */
    uint64_t gm_l71; /* <tmp> */
    uint64_t gm_l72; /* j */
    uint32_t gm_l74; /* lid */
    uint8_t gm_l75; /* param */
    uint64_t gm_l76; /* writes */
    uint8_t gm_l77; /* mutated */
    void * gm_l78; /* u */
    uint64_t gm_l79; /* uses */
    uint32_t gm_l80; /* n */
    uint64_t gm_l81; /* <tmp> */
    uint64_t gm_l82; /* <tmp> */
    uint64_t gm_l83; /* i */
    void * gm_l84; /* d */
    gm_b16_8 gm_l85; /* name */
    gm_b16_8 gm_l86; /* what */
    uint8_t gm_l88; /* skip */
    gm_b16_8 gm_l89; /* <tmp> */
    uint64_t gm_l90; /* <tmp> */
    gm_b16_8 gm_l93; /* what */
    void * gm_l94; /* inner */
    gm_b16_8 gm_l96; /* <tmp> */
    uint64_t gm_l97; /* <tmp> */
    gm_tl874t2atnlh3 gm_l98; /* span */
    gm_b16_8 gm_l99; /* <tmp> */
    uint64_t gm_l100; /* <tmp> */
    gm_tl874t2atnlh3 gm_l101; /* span */
    gm_tl874t2atnlh3 gm_l102; /* arg */
    gm_b16_8 gm_l103; /* <tmp> */
    uint64_t gm_l104; /* <tmp> */
    gm_tl874t2atnlh3 gm_l105; /* span */
    gm_tl874t2atnlh3 gm_l106; /* qual */
    gm_b16_8 gm_l108; /* <tmp> */
    uint64_t gm_l109; /* <tmp> */
    gm_tl874t2atnlh3 gm_l111; /* span */
    gm_tl874t2atnlh3 gm_l112; /* span */
    gm_tl874t2atnlh3 gm_l113; /* span */
    gm_tl874t2atnlh3 gm_l114; /* span */
    gm_tl874t2atnlh3 gm_l115; /* span */
    gm_tl874t2atnlh3 gm_l116; /* span */
    uint8_t gm_l117; /* keep */
    GM_STACK_CHECK(&F, 8760u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_tpvb4j5d0u97f gm_l118;
    uint8_t gm_l119;
    uint8_t gm_l120;
    gm_t9805qtonbsag gm_l121;
    uint8_t gm_l122;
    gm_tpvb4j5d0u97f gm_l123;
    uint8_t gm_l124;
    uint8_t gm_l125;
    gm_tgsvmddj3e85e gm_l126;
    uint8_t gm_l127;
    uint8_t gm_l128;
    uint8_t gm_l129;
    uint8_t gm_l130;
    uint8_t gm_l131;
    uint8_t gm_l132;
    uint8_t gm_l133;
    gm_tv6kfc58ckdtk gm_l134;
    uint8_t gm_l135;
    uint8_t gm_l136;
    uint8_t gm_l137;
    void * gm_l138;
    gm_t9805qtonbsag gm_l139;
    gm_th2lqbo77pvsc gm_l140;
    uint8_t gm_l141;
    uint8_t gm_l142;
    uint8_t gm_l143;
    uint8_t gm_l144;
    uint8_t gm_l145;
    uint8_t gm_l146;
    uint8_t gm_l147;
    uint8_t gm_l148;
    uint8_t gm_l149;
    uint8_t gm_l150;
    {
        void * t192 = gm_l0;
        void * t193 = GM_LD(void *, ((uint8_t *)t192));
        gm_l2 = t193;
        gm_closure t194 = ((gm_closure){(void *)gm_f_file_ok_10cjeqm, (void *)&F.h, cx});
        gm_l3 = t194;
        gm_trqfvmjtt4sij t195;
        gm_f_list_fsi5en1((void *)&t195, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t195;
        gm_l6 = ((uint64_t)0ULL);
        void * t196 = gm_l2;
        uint64_t t197 = GM_LD(uint64_t, ((((uint8_t *)t196) + 440) + 8));
        gm_l5 = t197;
        {
            for (;;) {
                uint64_t t199 = gm_l6;
                uint64_t t200 = gm_l5;
                uint8_t t201 = (t199 < t200);
                if (!t201) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            void * t202 = (void *)((uint8_t *)&F.l4);
                            gm_tf5srh4mp4b3i t203;
                            memset(&t203, 0, sizeof t203);
                            gm_b0_1 t204 = gm_f_push_s4q134v((void *)NULL, cx, NULL, t202, t203);
                            if (gm_unw.kind) {
                                goto gm_ll198;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 112, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t205 = gm_l6;
                uint64_t t206 = (uint64_t)((uint64_t)t205 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t206;
            }
        }
        goto gm_ls207;
gm_ll198:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb1; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls207:;
gm_lb1:;
        gm_l8 = ((uint64_t)0ULL);
        void * t208 = gm_l2;
        void * t209 = GM_LD(void *, ((uint8_t *)t208));
        uint64_t t210 = GM_LD(uint64_t, ((((uint8_t *)t209) + 240) + 8));
        gm_l7 = t210;
        {
            for (;;) {
                uint64_t t212 = gm_l8;
                uint64_t t213 = gm_l7;
                uint8_t t214 = (t212 < t213);
                if (!t214) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t215 = gm_l8;
                            gm_l9 = t215;
                            {
                                {
                                    {
                                        void * t216 = gm_l2;
                                        uint64_t t217 = gm_l9;
                                        gm_f_state_a5bnsjb((void *)&gm_l118, (void *)NULL, cx, NULL, t216, t217);
                                        if (gm_unw.kind) {
                                            goto gm_ll211;
                                        }
                                    }
                                    uint8_t t218 = GM_LD(uint8_t, (((uint8_t *)&gm_l118) + 0));
                                    uint8_t t219 = (uint8_t)(t218 == ((uint8_t)2ULL));
                                    if (!t219) {
                                        goto gm_lb12;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l118) + 8), 112);
                                    }
                                    {
                                        {
                                            uint8_t t220 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                            uint8_t t221 = (uint8_t)(t220 == ((uint8_t)6ULL));
                                            if (!t221) {
                                                goto gm_lb14;
                                            }
                                            uint32_t t222 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 8));
                                            gm_l11 = t222;
                                            void * t223 = GM_LD(void *, ((uint8_t *)&F.l4));
                                            uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                            uint32_t t225 = gm_l11;
                                            if ((uintptr_t)t225 >= (uintptr_t)(t224)) gm_trap_index((uintptr_t)t225, t224, gm_srco9vbah234t6e, 116, 20);
                                            {
                                                {
                                                    uint8_t t226 = (uint8_t)(((((uint8_t *)t223) + (uintptr_t)t225 * 16))[8] != 0);
                                                    if (t226) {
                                                        goto gm_lb16;
                                                    }
                                                    gm_l119 = ((uint8_t)1);
                                                    goto gm_lb15;
                                                }
gm_lb16:;
                                                {
                                                    gm_l119 = ((uint8_t)0);
                                                    goto gm_lb15;
                                                }
gm_lb17:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 116, 20);
                                            }
gm_lb15:;
                                            uint8_t t227 = gm_l119;
                                            if (t227) {
                                                void * t228 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                uint32_t t230 = gm_l11;
                                                if ((uintptr_t)t230 >= (uintptr_t)(t229)) gm_trap_index((uintptr_t)t230, t229, gm_srco9vbah234t6e, 116, 41);
                                                uint64_t t231 = gm_l9;
                                                gm_tf5srh4mp4b3i t232;
                                                GM_ST(uint8_t, (uint8_t *)&t232 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t232 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t232 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t232), t231);
                                                ((uint8_t *)&t232)[8] = 1;
                                                GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t228) + (uintptr_t)t230 * 16), t232);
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
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 113, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t233 = gm_l8;
                uint64_t t234 = (uint64_t)((uint64_t)t233 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t234;
            }
        }
        goto gm_ls235;
gm_ll211:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb6; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls235:;
gm_lb6:;
    }
    {
        gm_l13 = ((uint64_t)0ULL);
        void * t236 = gm_l2;
        uint64_t t237 = GM_LD(uint64_t, ((((uint8_t *)t236) + 480) + 8));
        gm_l12 = t237;
        {
            for (;;) {
                uint64_t t239 = gm_l13;
                uint64_t t240 = gm_l12;
                uint8_t t241 = (t239 < t240);
                if (!t241) {
                    goto gm_lb18;
                }
                {
                    {
                        {
                            uint64_t t242 = gm_l13;
                            gm_l14 = t242;
                            uint64_t t243 = gm_l14;
                            if (!((uint64_t)(t243) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 122, 14);
                            uint32_t t244 = (uint32_t)t243;
                            gm_l15 = t244;
                            void * t245 = gm_l2;
                            void * t246 = GM_LD(void *, (((uint8_t *)t245) + 440));
                            uint64_t t247 = GM_LD(uint64_t, ((((uint8_t *)t245) + 440) + 8));
                            uint64_t t248 = gm_l14;
                            if ((uintptr_t)t248 >= (uintptr_t)(t247)) gm_trap_index((uintptr_t)t248, t247, gm_srco9vbah234t6e, 123, 12);
                            {
                                {
                                    uint8_t t249 = (uint8_t)((((((uint8_t *)t246) + (uintptr_t)t248 * 200) + 96))[24] != 0);
                                    if (t249) {
                                        goto gm_lb24;
                                    }
                                    gm_l120 = ((uint8_t)0);
                                    goto gm_lb23;
                                }
gm_lb24:;
                                {
                                    gm_l120 = ((uint8_t)1);
                                    goto gm_lb23;
                                }
gm_lb25:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 123, 12);
                            }
gm_lb23:;
                            uint8_t t250 = gm_l120;
                            if (t250) {
                                goto gm_lb20;
                            }
                            void * t251 = gm_l2;
                            void * t252 = GM_LD(void *, (((uint8_t *)t251) + 480));
                            uint64_t t253 = GM_LD(uint64_t, ((((uint8_t *)t251) + 480) + 8));
                            uint64_t t254 = gm_l14;
                            if ((uintptr_t)t254 >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)t254, t253, gm_srco9vbah234t6e, 124, 17);
                            uint8_t t255 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t252) + (uintptr_t)t254 * 64) + 40)) != 0);
                            if (t255) {
                                void * t256 = GM_LD(void *, ((((uint8_t *)t252) + (uintptr_t)t254 * 64) + 40));
                                gm_l16 = t256;
                            } else {
                                goto gm_lb20;
                            }
                            gm_trqfvmjtt4sij t257;
                            gm_f_list_go2qg0b((void *)&t257, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll238;
                            }
                            F.l17 = t257;
                            void * t258 = gm_l0;
                            uint32_t t259 = gm_l15;
                            void * t260 = gm_l16;
                            void * t261 = (void *)((uint8_t *)&F.l17);
                            gm_b0_1 t262 = gm_f_visit_unu9ms6((void *)NULL, cx, NULL, t258, t259, t260, t261);
                            if (gm_unw.kind) {
                                goto gm_ll238;
                            }
                            void * t263 = gm_l2;
                            void * t264 = (void *)(((uint8_t *)t263) + 3440);
                            uint32_t t265 = gm_l15;
                            gm_t9805qtonbsag t266 = gm_f_get_q3uemcr(t264, t265);
                            gm_l121 = t266;
                            uint8_t t267 = (uint8_t)((((uint8_t *)&gm_l121))[4] != 0);
                            if (t267) {
                                uint32_t t268 = GM_LD(uint32_t, ((uint8_t *)&gm_l121));
                                gm_l18 = t268;
                            } else {
                                uint32_t t269 = gm_l15;
                                gm_l18 = t269;
                            }
                            void * t270 = GM_LD(void *, ((uint8_t *)&F.l4));
                            uint64_t t271 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                            uint32_t t272 = gm_l18;
                            if ((uintptr_t)t272 >= (uintptr_t)(t271)) gm_trap_index((uintptr_t)t272, t271, gm_srco9vbah234t6e, 128, 15);
                            gm_tf5srh4mp4b3i t273 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)t270) + (uintptr_t)t272 * 16));
                            gm_l19 = t273;
                            gm_b16_8 t274 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                            gm_l20 = t274;
                            gm_l21 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t276 = gm_l21;
                                    uint64_t t277 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                    uint8_t t278 = (t276 < t277);
                                    if (!t278) {
                                        goto gm_lb26;
                                    }
                                    {
                                        void * t279 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                        uint64_t t280 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                        uint64_t t281 = gm_l21;
                                        {
                                            {
                                                uint32_t t282 = GM_LD(uint32_t, (((uint8_t *)t279) + (uintptr_t)t281 * 4));
                                                gm_l22 = t282;
                                                void * t283 = gm_l2;
                                                uint32_t t284 = gm_l22;
                                                uint32_t t285 = gm_f_generic_of_1861hm9(t283, t284);
                                                gm_l23 = t285;
                                                {
                                                    {
                                                        void * t286 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                        uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                        uint32_t t288 = gm_l23;
                                                        if ((uintptr_t)t288 >= (uintptr_t)(t287)) gm_trap_index((uintptr_t)t288, t287, gm_srco9vbah234t6e, 131, 21);
                                                        uint8_t t289 = (uint8_t)(((((uint8_t *)t286) + (uintptr_t)t288 * 16))[8] != 0);
                                                        if (!t289) {
                                                            goto gm_lb32;
                                                        }
                                                        uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)t286) + (uintptr_t)t288 * 16));
                                                        gm_l24 = t290;
                                                        gm_tf5srh4mp4b3i t291 = gm_l19;
                                                        uint64_t t292 = gm_l24;
                                                        gm_tf5srh4mp4b3i t293;
                                                        GM_ST(uint8_t, (uint8_t *)&t293 + 9, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t293 + 10, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t293 + 12, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&t293), t292);
                                                        ((uint8_t *)&t293)[8] = 1;
                                                        uint8_t t294 = (!gm_eq7mri15hk78(((uint8_t *)&t291), ((uint8_t *)&t293)));
                                                        if (t294) {
                                                            void * t295 = gm_l0;
                                                            void * t296 = GM_LD(void *, (((uint8_t *)t295) + 72));
                                                            uint64_t t297 = GM_LD(uint64_t, ((((uint8_t *)t295) + 72) + 8));
                                                            uint64_t t298 = gm_l24;
                                                            if ((uintptr_t)t298 >= (uintptr_t)(t297)) gm_trap_index((uintptr_t)t298, t297, gm_srco9vbah234t6e, 132, 34);
                                                            GM_ST(uint8_t, (((uint8_t *)t296) + (uintptr_t)t298 * 1), ((uint8_t)1));
                                                        }
                                                        goto gm_lb31;
                                                    }
gm_lb32:;
                                                }
gm_lb31:;
                                                goto gm_lb29;
                                            }
gm_lb30:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 129, 9);
                                        }
gm_lb29:;
                                    }
gm_lb28:;
                                    uint64_t t299 = gm_l21;
                                    uint64_t t300 = (uint64_t)((uint64_t)t299 + (uint64_t)((uint64_t)1ULL));
                                    gm_l21 = t300;
                                }
                            }
gm_lb26:;
                            goto gm_lb21;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 121, 5);
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t301 = gm_l13;
                uint64_t t302 = (uint64_t)((uint64_t)t301 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t302;
            }
        }
        goto gm_ls303;
gm_ll238:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb18; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb20; }
        }
        goto gm_lad;
gm_ls303:;
gm_lb18:;
    }
    {
        gm_l26 = ((uint64_t)0ULL);
        void * t304 = gm_l2;
        uint64_t t305 = GM_LD(uint64_t, ((((uint8_t *)t304) + 2232) + 8));
        gm_l25 = t305;
        {
            for (;;) {
                uint64_t t307 = gm_l26;
                uint64_t t308 = gm_l25;
                uint8_t t309 = (t307 < t308);
                if (!t309) {
                    goto gm_lb33;
                }
                {
                    {
                        {
                            uint64_t t310 = gm_l26;
                            gm_l27 = t310;
                            void * t311 = gm_l2;
                            void * t312 = GM_LD(void *, (((uint8_t *)t311) + 2232));
                            uint64_t t313 = GM_LD(uint64_t, ((((uint8_t *)t311) + 2232) + 8));
                            uint64_t t314 = gm_l27;
                            if ((uintptr_t)t314 >= (uintptr_t)(t313)) gm_trap_index((uintptr_t)t314, t313, gm_srco9vbah234t6e, 137, 17);
                            uint8_t t315 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t312) + (uintptr_t)t314 * 88) + 64)) != 0);
                            if (t315) {
                                void * t316 = GM_LD(void *, ((((uint8_t *)t312) + (uintptr_t)t314 * 88) + 64));
                                gm_l28 = t316;
                            } else {
                                goto gm_lb35;
                            }
                            gm_trqfvmjtt4sij t317;
                            gm_f_list_go2qg0b((void *)&t317, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll306;
                            }
                            F.l29 = t317;
                            void * t318 = gm_l0;
                            void * t319 = gm_l28;
                            void * t320 = (void *)((uint8_t *)&F.l29);
                            gm_b0_1 t321 = gm_f_visit_unu9ms6((void *)NULL, cx, NULL, t318, ((uint32_t)4294967295ULL), t319, t320);
                            if (gm_unw.kind) {
                                goto gm_ll306;
                            }
                            gm_b16_8 t322 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                            gm_l30 = t322;
                            gm_l31 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t324 = gm_l31;
                                    uint64_t t325 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                    uint8_t t326 = (t324 < t325);
                                    if (!t326) {
                                        goto gm_lb38;
                                    }
                                    {
                                        void * t327 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                        uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                        uint64_t t329 = gm_l31;
                                        {
                                            {
                                                uint32_t t330 = GM_LD(uint32_t, (((uint8_t *)t327) + (uintptr_t)t329 * 4));
                                                gm_l32 = t330;
                                                {
                                                    {
                                                        void * t331 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                        uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                        void * t333 = gm_l2;
                                                        uint32_t t334 = gm_l32;
                                                        uint32_t t335 = gm_f_generic_of_1861hm9(t333, t334);
                                                        if ((uintptr_t)t335 >= (uintptr_t)(t332)) gm_trap_index((uintptr_t)t335, t332, gm_srco9vbah234t6e, 141, 21);
                                                        uint8_t t336 = (uint8_t)(((((uint8_t *)t331) + (uintptr_t)t335 * 16))[8] != 0);
                                                        if (!t336) {
                                                            goto gm_lb44;
                                                        }
                                                        uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)t331) + (uintptr_t)t335 * 16));
                                                        gm_l33 = t337;
                                                        void * t338 = gm_l0;
                                                        void * t339 = GM_LD(void *, (((uint8_t *)t338) + 72));
                                                        uint64_t t340 = GM_LD(uint64_t, ((((uint8_t *)t338) + 72) + 8));
                                                        uint64_t t341 = gm_l33;
                                                        if ((uintptr_t)t341 >= (uintptr_t)(t340)) gm_trap_index((uintptr_t)t341, t340, gm_srco9vbah234t6e, 141, 59);
                                                        GM_ST(uint8_t, (((uint8_t *)t339) + (uintptr_t)t341 * 1), ((uint8_t)1));
                                                        goto gm_lb43;
                                                    }
gm_lb44:;
                                                }
gm_lb43:;
                                                goto gm_lb41;
                                            }
gm_lb42:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 140, 9);
                                        }
gm_lb41:;
                                    }
gm_lb40:;
                                    uint64_t t342 = gm_l31;
                                    uint64_t t343 = (uint64_t)((uint64_t)t342 + (uint64_t)((uint64_t)1ULL));
                                    gm_l31 = t343;
                                }
                            }
gm_lb38:;
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 136, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t344 = gm_l26;
                uint64_t t345 = (uint64_t)((uint64_t)t344 + (uint64_t)((uint64_t)1ULL));
                gm_l26 = t345;
            }
        }
        goto gm_ls346;
gm_ll306:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb33; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb35; }
        }
        goto gm_lad;
gm_ls346:;
gm_lb33:;
    }
    {
        void * t347 = gm_l2;
        gm_b16_8 t348 = GM_LD(gm_b16_8, (((uint8_t *)t347) + 1016));
        gm_l34 = t348;
        gm_l35 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t350 = gm_l35;
                uint64_t t351 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                uint8_t t352 = (t350 < t351);
                if (!t352) {
                    goto gm_lb45;
                }
                {
                    void * t353 = GM_LD(void *, ((uint8_t *)&gm_l34));
                    uint64_t t354 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                    uint64_t t355 = gm_l35;
                    {
                        {
                            uint32_t t356 = GM_LD(uint32_t, (((uint8_t *)t353) + (uintptr_t)t355 * 4));
                            gm_l36 = t356;
                            void * t357 = gm_l0;
                            void * t358 = GM_LD(void *, (((uint8_t *)t357) + 112));
                            uint64_t t359 = GM_LD(uint64_t, ((((uint8_t *)t357) + 112) + 8));
                            uint32_t t360 = gm_l36;
                            if ((uintptr_t)t360 >= (uintptr_t)(t359)) gm_trap_index((uintptr_t)t360, t359, gm_srco9vbah234t6e, 144, 29);
                            GM_ST(uint8_t, (((uint8_t *)t358) + (uintptr_t)t360 * 1), ((uint8_t)1));
                            goto gm_lb48;
                        }
gm_lb49:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 144, 5);
                    }
gm_lb48:;
                }
gm_lb47:;
                uint64_t t361 = gm_l35;
                uint64_t t362 = (uint64_t)((uint64_t)t361 + (uint64_t)((uint64_t)1ULL));
                gm_l35 = t362;
            }
        }
gm_lb45:;
        void * t363 = gm_l2;
        gm_f_possible_dead_values_u67hk8d((void *)&gm_l37, (void *)NULL, cx, NULL, t363);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t364 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l37));
        gm_l38 = t364;
        gm_l39 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t366 = gm_l39;
                uint64_t t367 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                uint8_t t368 = (t366 < t367);
                if (!t368) {
                    goto gm_lb50;
                }
                {
                    void * t369 = GM_LD(void *, ((uint8_t *)&gm_l38));
                    uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                    uint64_t t371 = gm_l39;
                    {
                        {
                            memmove(((uint8_t *)&F.l40), (((uint8_t *)t369) + (uintptr_t)t371 * 80), 80);
                            gm_closure t372 = gm_l3;
                            gm_tl874t2atnlh3 t373 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l40));
                            gm_closure t374 = t372;
                            gm_node *ccx375 = t374.cx;
                            void * t376 = t374.code;
                            uint8_t t377;
                            if (GM_PTR_TAGGED(t376)) {
                                t377 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t376))(GM_CONV(gm_cseahvg8v7p0vs, t373));
                            } else {
                                t377 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t376)(t374.env, ccx375, NULL, t373);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll365;
                            }
                            if (t377) {
                                void * t378 = gm_l0;
                                void * t379 = (void *)(((uint8_t *)t378) + 208);
                                gm_tl874t2atnlh3 t380 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l40));
                                gm_b16_8 t381 = GM_LD(gm_b16_8, (((uint8_t *)&F.l40) + 16));
                                gm_b16_8 t382 = GM_LD(gm_b16_8, (((uint8_t *)&F.l40) + 32));
                                gm_b16_8 t383 = GM_LD(gm_b16_8, (((uint8_t *)&F.l40) + 48));
                                gm_tl874t2atnlh3 t384 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l40) + 64));
                                uint8_t t385 = GM_LD(uint8_t, (((uint8_t *)&F.l40) + 76));
                                gm_ttdo9s41hoeoa t386;
                                GM_ST(uint32_t, (uint8_t *)&t386 + 12, 0);
                                GM_ST(uint8_t, (uint8_t *)&t386 + 77, 0);
                                GM_ST(uint16_t, (uint8_t *)&t386 + 78, 0);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t386 + 0), t380);
                                GM_ST(gm_b16_8, ((uint8_t *)&t386 + 16), t381);
                                GM_ST(gm_b16_8, ((uint8_t *)&t386 + 32), t382);
                                GM_ST(gm_b16_8, ((uint8_t *)&t386 + 48), t383);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t386 + 64), t384);
                                GM_ST(uint8_t, ((uint8_t *)&t386 + 76), t385);
                                gm_tkl42p4l412kq t387;
                                GM_ST(uint8_t, (uint8_t *)&t387 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t387 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t387 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t387 + 0), ((uint8_t)9ULL));
                                GM_ST(gm_ttdo9s41hoeoa, ((uint8_t *)&t387 + 8), t386);
                                gm_b0_1 t388 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t379, &t387);
                                if (gm_unw.kind) {
                                    goto gm_ll365;
                                }
                            }
                            goto gm_lb53;
                        }
gm_lb54:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 147, 5);
                    }
gm_lb53:;
                }
gm_lb52:;
                uint64_t t389 = gm_l39;
                uint64_t t390 = (uint64_t)((uint64_t)t389 + (uint64_t)((uint64_t)1ULL));
                gm_l39 = t390;
            }
        }
        goto gm_ls391;
gm_ll365:;
        if (gm_unw.frame == &F.h && gm_unw.label == 7) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb50; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb52; }
        }
        goto gm_lad;
gm_ls391:;
gm_lb50:;
    }
    {
        gm_l42 = ((uint64_t)0ULL);
        void * t392 = gm_l2;
        void * t393 = GM_LD(void *, ((uint8_t *)t392));
        uint64_t t394 = GM_LD(uint64_t, ((((uint8_t *)t393) + 240) + 8));
        gm_l41 = t394;
        {
            for (;;) {
                uint64_t t396 = gm_l42;
                uint64_t t397 = gm_l41;
                uint8_t t398 = (t396 < t397);
                if (!t398) {
                    goto gm_lb55;
                }
                {
                    {
                        {
                            uint64_t t399 = gm_l42;
                            gm_l43 = t399;
                            void * t400 = gm_l2;
                            void * t401 = GM_LD(void *, ((uint8_t *)t400));
                            void * t402 = GM_LD(void *, (((uint8_t *)t401) + 240));
                            uint64_t t403 = GM_LD(uint64_t, ((((uint8_t *)t401) + 240) + 8));
                            uint64_t t404 = gm_l43;
                            if ((uintptr_t)t404 >= (uintptr_t)(t403)) gm_trap_index((uintptr_t)t404, t403, gm_srco9vbah234t6e, 151, 15);
                            void * t405 = (void *)(((uint8_t *)t402) + (uintptr_t)t404 * 216);
                            gm_l44 = t405;
                            void * t406 = gm_l44;
                            gm_t9qkh0rsooc8d t407 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t406) + 40) + 56));
                            uint8_t t408 = GM_LD(uint8_t, (((uint8_t *)&t407) + 0));
                            uint8_t t409 = (uint8_t)(!(t408 == ((uint8_t)2ULL)));
                            gm_t9qkh0rsooc8d t410;
                            GM_ST(uint8_t, ((uint8_t *)&t410 + 0), ((uint8_t)2ULL));
                            if (t409) {
                                gm_l122 = ((uint8_t)1);
                            } else {
                                gm_closure t411 = gm_l3;
                                void * t412 = gm_l44;
                                gm_tl874t2atnlh3 t413 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t412) + 16));
                                gm_closure t414 = t411;
                                gm_node *ccx415 = t414.cx;
                                void * t416 = t414.code;
                                uint8_t t417;
                                if (GM_PTR_TAGGED(t416)) {
                                    t417 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t416))(GM_CONV(gm_cseahvg8v7p0vs, t413));
                                } else {
                                    t417 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t416)(t414.env, ccx415, NULL, t413);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll395;
                                }
                                uint8_t t418 = (uint8_t)!t417;
                                gm_l122 = t418;
                            }
                            uint8_t t419 = gm_l122;
                            if (t419) {
                                goto gm_lb57;
                            }
                            {
                                {
                                    {
                                        void * t420 = gm_l2;
                                        uint64_t t421 = gm_l43;
                                        gm_f_state_a5bnsjb((void *)&gm_l123, (void *)NULL, cx, NULL, t420, t421);
                                        if (gm_unw.kind) {
                                            goto gm_ll395;
                                        }
                                    }
                                    uint8_t t422 = GM_LD(uint8_t, (((uint8_t *)&gm_l123) + 0));
                                    uint8_t t423 = (uint8_t)(t422 == ((uint8_t)2ULL));
                                    if (!t423) {
                                        goto gm_lb61;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l45), (((uint8_t *)&gm_l123) + 8), 112);
                                    }
                                    {
                                        {
                                            uint8_t t424 = GM_LD(uint8_t, (((uint8_t *)&F.l45) + 0));
                                            uint8_t t425 = (uint8_t)(t424 == ((uint8_t)6ULL));
                                            if (!t425) {
                                                goto gm_lb63;
                                            }
                                            uint32_t t426 = GM_LD(uint32_t, (((uint8_t *)&F.l45) + 8));
                                            gm_l46 = t426;
                                            uint32_t t427 = gm_l46;
                                            uint64_t t428 = (uint64_t)t427;
                                            uint64_t t429 = GM_LD(uint64_t, ((((uint8_t *)&gm_l37) + 16) + 8));
                                            uint8_t t430 = (t428 >= t429);
                                            if (t430) {
                                                gm_l124 = ((uint8_t)1);
                                            } else {
                                                void * t431 = gm_l2;
                                                void * t432 = GM_LD(void *, (((uint8_t *)t431) + 440));
                                                uint64_t t433 = GM_LD(uint64_t, ((((uint8_t *)t431) + 440) + 8));
                                                uint32_t t434 = gm_l46;
                                                if ((uintptr_t)t434 >= (uintptr_t)(t433)) gm_trap_index((uintptr_t)t434, t433, gm_srco9vbah234t6e, 155, 40);
                                                {
                                                    {
                                                        uint8_t t435 = (uint8_t)((((((uint8_t *)t432) + (uintptr_t)t434 * 200) + 96))[24] != 0);
                                                        if (t435) {
                                                            goto gm_lb65;
                                                        }
                                                        gm_l125 = ((uint8_t)0);
                                                        goto gm_lb64;
                                                    }
gm_lb65:;
                                                    {
                                                        gm_l125 = ((uint8_t)1);
                                                        goto gm_lb64;
                                                    }
gm_lb66:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 155, 40);
                                                }
gm_lb64:;
                                                uint8_t t436 = gm_l125;
                                                gm_l124 = t436;
                                            }
                                            uint8_t t437 = gm_l124;
                                            if (t437) {
                                                goto gm_lb57;
                                            }
                                            void * t438 = GM_LD(void *, (((uint8_t *)&gm_l37) + 16));
                                            uint64_t t439 = GM_LD(uint64_t, ((((uint8_t *)&gm_l37) + 16) + 8));
                                            uint32_t t440 = gm_l46;
                                            if ((uintptr_t)t440 >= (uintptr_t)(t439)) gm_trap_index((uintptr_t)t440, t439, gm_srco9vbah234t6e, 156, 17);
                                            void * t441 = (void *)(((uint8_t *)t438) + (uintptr_t)t440 * 40);
                                            gm_l47 = t441;
                                            void * t442 = gm_l2;
                                            void * t443 = GM_LD(void *, (((uint8_t *)t442) + 440));
                                            uint64_t t444 = GM_LD(uint64_t, ((((uint8_t *)t442) + 440) + 8));
                                            uint32_t t445 = gm_l46;
                                            if ((uintptr_t)t445 >= (uintptr_t)(t444)) gm_trap_index((uintptr_t)t445, t444, gm_srco9vbah234t6e, 157, 17);
                                            void * t446 = (void *)(((uint8_t *)t443) + (uintptr_t)t445 * 200);
                                            gm_l48 = t446;
                                            gm_trqfvmjtt4sij t447;
                                            gm_f_list_epvducg((void *)&t447, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll395;
                                            }
                                            F.l49 = t447;
                                            void * t448 = gm_l47;
                                            gm_b16_8 t449 = GM_LD(gm_b16_8, ((uint8_t *)t448));
                                            gm_l50 = t449;
                                            gm_l51 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t451 = gm_l51;
                                                    uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                    uint8_t t453 = (t451 < t452);
                                                    if (!t453) {
                                                        goto gm_lb67;
                                                    }
                                                    {
                                                        void * t454 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                                        uint64_t t455 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                        uint64_t t456 = gm_l51;
                                                        {
                                                            {
                                                                memmove(((uint8_t *)&gm_l52), (((uint8_t *)t454) + (uintptr_t)t456 * 24), 24);
                                                                void * t457 = gm_l48;
                                                                uint64_t t458 = GM_LD(uint64_t, ((uint8_t *)&gm_l52));
                                                                gm_b16_8 t459 = gm_f_dv_param_name_71qd3qp(t457, t458);
                                                                gm_l53 = t459;
                                                                gm_b16_8 t460 = gm_l53;
                                                                gm_b16_8 t461 = GM_LD(gm_b16_8, ((uint8_t *)&F.l49));
                                                                uint8_t t462 = 0;
                                                                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t461) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t461))) + i * 16, ((uint8_t *)&t460))) { t462 = 1; break; }
                                                                uint8_t t463 = (uint8_t)(t462);
                                                                if (t463) {
                                                                    goto gm_lb69;
                                                                }
                                                                gm_l54 = ((uint8_t)0);
                                                                void * t464 = gm_l48;
                                                                gm_b16_8 t465 = GM_LD(gm_b16_8, (((uint8_t *)t464) + 40));
                                                                gm_b16_8 t466 = GM_LD(gm_b16_8, ((uint8_t *)&t465));
                                                                gm_l55 = t466;
                                                                gm_l56 = ((uint64_t)0ULL);
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t468 = gm_l56;
                                                                        uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                        uint8_t t470 = (t468 < t469);
                                                                        if (!t470) {
                                                                            goto gm_lb72;
                                                                        }
                                                                        {
                                                                            {
                                                                                uint64_t t471 = gm_l56;
                                                                                void * t472 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                                                                uint64_t t473 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                                uint64_t t474 = gm_l56;
                                                                                gm_t5v0c8ia6a5mo t475 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t472) + (uintptr_t)t474 * 56));
                                                                                GM_ST(uint64_t, ((uint8_t *)&gm_l126 + 0), t471);
                                                                                GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l126 + 8), t475);
                                                                            }
                                                                            {
                                                                                {
                                                                                    uint64_t t476 = GM_LD(uint64_t, ((uint8_t *)&gm_l126));
                                                                                    gm_l57 = t476;
                                                                                    memmove(((uint8_t *)&F.l58), (((uint8_t *)&gm_l126) + 8), 56);
                                                                                    {
                                                                                        {
                                                                                            gm_b16_8 t477 = GM_LD(gm_b16_8, ((uint8_t *)&F.l58));
                                                                                            gm_b16_8 t478 = gm_l53;
                                                                                            uint8_t t479 = (gm_eq0iqiubfm7e(((uint8_t *)&t477), ((uint8_t *)&t478)));
                                                                                            if (!t479) {
                                                                                                goto gm_lb78;
                                                                                            }
                                                                                            uint64_t t480 = gm_l57;
                                                                                            uint8_t t481 = (t480 < ((uint64_t)64ULL));
                                                                                            if (!t481) {
                                                                                                goto gm_lb78;
                                                                                            }
                                                                                            void * t482 = gm_l48;
                                                                                            uint64_t t483 = GM_LD(uint64_t, (((uint8_t *)t482) + 144));
                                                                                            uint64_t t484 = gm_l57;
                                                                                            uint32_t t485 = (uint32_t)t484;
                                                                                            unsigned __int128 n486 = (unsigned __int128)t485;
                                                                                            if (n486 >= 64) gm_trap_shift((uint64_t)n486, "u64", gm_srco9vbah234t6e, 164, 69);
                                                                                            uint64_t r487 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n486);
                                                                                            bool o488 = (uint64_t)(r487 >> (int)n486) != ((uint64_t)1ULL);
                                                                                            if (o488) gm_trap("integer overflow in `<<`", gm_srco9vbah234t6e, 164, 69);
                                                                                            uint64_t t489 = r487;
                                                                                            uint64_t t490 = (uint64_t)(t483 & t489);
                                                                                            uint8_t t491 = (!(t490 == ((uint64_t)0ULL)));
                                                                                            if (!t491) {
                                                                                                goto gm_lb78;
                                                                                            }
                                                                                            gm_l54 = ((uint8_t)1);
                                                                                            goto gm_lb77;
                                                                                        }
gm_lb78:;
                                                                                    }
gm_lb77:;
                                                                                    goto gm_lb75;
                                                                                }
gm_lb76:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 163, 13);
                                                                            }
gm_lb75:;
                                                                        }
gm_lb74:;
                                                                        uint64_t t492 = gm_l56;
                                                                        uint64_t t493 = (uint64_t)((uint64_t)t492 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l56 = t493;
                                                                    }
                                                                }
gm_lb72:;
                                                                uint8_t t494 = gm_l54;
                                                                uint8_t t495 = (uint8_t)!t494;
                                                                if (t495) {
                                                                    void * t496 = (void *)((uint8_t *)&F.l49);
                                                                    gm_b16_8 t497 = gm_l53;
                                                                    gm_b0_1 t498 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t496, t497);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll450;
                                                                    }
                                                                }
                                                                goto gm_lb70;
                                                            }
gm_lb71:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 159, 9);
                                                        }
gm_lb70:;
                                                    }
gm_lb69:;
                                                    uint64_t t499 = gm_l51;
                                                    uint64_t t500 = (uint64_t)((uint64_t)t499 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l51 = t500;
                                                }
                                            }
                                            goto gm_ls501;
gm_ll450:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                                                if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb67; }
                                                if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb69; }
                                            }
                                            goto gm_ll395;
gm_ls501:;
gm_lb67:;
                                            uint64_t t502 = GM_LD(uint64_t, (((uint8_t *)&F.l49) + 8));
                                            uint8_t t503 = (t502 > ((uint64_t)0ULL));
                                            if (t503) {
                                                void * t504 = gm_l0;
                                                void * t505 = (void *)(((uint8_t *)t504) + 208);
                                                void * t506 = gm_l44;
                                                gm_b16_8 t507 = GM_LD(gm_b16_8, ((uint8_t *)t506));
                                                void * t508 = gm_l44;
                                                gm_tl874t2atnlh3 t509 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t508) + 16));
                                                void * t510 = gm_l44;
                                                gm_tl874t2atnlh3 t511 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t510) + 40) + 4));
                                                gm_b16_8 t512 = GM_LD(gm_b16_8, ((uint8_t *)&F.l49));
                                                gm_b16_8 t513 = GM_LD(gm_b16_8, ((uint8_t *)&t512));
                                                gm_b16_8 t514;
                                                GM_ST(void *, (uint8_t *)&t514, (void *)(gm_sg5gdnrith2i6));
                                                GM_ST(uintptr_t, (uint8_t *)&t514 + 8, (uintptr_t)(2));
                                                gm_b16_8 t515 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t513, t514);
                                                if (gm_unw.kind) {
                                                    goto gm_ll395;
                                                }
                                                gm_b16_8 t516 = GM_LD(gm_b16_8, ((uint8_t *)&t515));
                                                gm_tt384v6n8ojib t517;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t517 + 0), t507);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t517 + 16), t509);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t517 + 28), t511);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t517 + 40), t516);
                                                gm_tkl42p4l412kq t518;
                                                GM_ST(uint8_t, (uint8_t *)&t518 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t518 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t518 + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t518 + 64, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t518 + 72, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t518 + 80, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t518 + 0), ((uint8_t)10ULL));
                                                GM_ST(gm_tt384v6n8ojib, ((uint8_t *)&t518 + 8), t517);
                                                gm_b0_1 t519 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t505, &t518);
                                                if (gm_unw.kind) {
                                                    goto gm_ll395;
                                                }
                                            }
                                            {
                                                {
                                                    void * t520 = gm_l47;
                                                    uint8_t t521 = (uint8_t)(((((uint8_t *)t520) + 16))[8] != 0);
                                                    if (!t521) {
                                                        goto gm_lb80;
                                                    }
                                                    uint64_t t522 = GM_LD(uint64_t, (((uint8_t *)t520) + 16));
                                                    gm_l59 = t522;
                                                    void * t523 = gm_l47;
                                                    uint8_t t524 = GM_LD(uint8_t, (((uint8_t *)t523) + 32));
                                                    uint8_t t525 = (uint8_t)!t524;
                                                    if (!t525) {
                                                        goto gm_lb80;
                                                    }
                                                    void * t526 = gm_l48;
                                                    {
                                                        {
                                                            uint8_t t527 = (uint8_t)(((((uint8_t *)t526) + 132))[4] != 0);
                                                            if (t527) {
                                                                goto gm_lb82;
                                                            }
                                                            gm_l127 = ((uint8_t)1);
                                                            goto gm_lb81;
                                                        }
gm_lb82:;
                                                        {
                                                            gm_l127 = ((uint8_t)0);
                                                            goto gm_lb81;
                                                        }
gm_lb83:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 169, 52);
                                                    }
gm_lb81:;
                                                    uint8_t t528 = gm_l127;
                                                    if (!t528) {
                                                        goto gm_lb80;
                                                    }
                                                    {
                                                        void * t529 = gm_l0;
                                                        void * t530 = (void *)(((uint8_t *)t529) + 208);
                                                        void * t531 = gm_l44;
                                                        gm_b16_8 t532 = GM_LD(gm_b16_8, ((uint8_t *)t531));
                                                        void * t533 = gm_l44;
                                                        gm_tl874t2atnlh3 t534 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t533) + 16));
                                                        void * t535 = gm_l44;
                                                        gm_tl874t2atnlh3 t536 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t535) + 40) + 4));
                                                        void * t537 = gm_l48;
                                                        uint64_t t538 = gm_l59;
                                                        gm_b16_8 t539 = gm_f_dv_param_name_71qd3qp(t537, t538);
                                                        gm_tt384v6n8ojib t540;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t540 + 0), t532);
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t540 + 16), t534);
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t540 + 28), t536);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t540 + 40), t539);
                                                        gm_tkl42p4l412kq t541;
                                                        GM_ST(uint8_t, (uint8_t *)&t541 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t541 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t541 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t541 + 64, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t541 + 72, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t541 + 80, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t541 + 0), ((uint8_t)11ULL));
                                                        GM_ST(gm_tt384v6n8ojib, ((uint8_t *)&t541 + 8), t540);
                                                        gm_b0_1 t542 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t530, &t541);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll395;
                                                        }
                                                    }
                                                    goto gm_lb79;
                                                }
gm_lb80:;
                                            }
gm_lb79:;
                                            goto gm_lb62;
                                        }
gm_lb63:;
                                        goto gm_lb57;
                                    }
gm_lb62:;
                                    goto gm_lb60;
                                }
gm_lb61:;
                                goto gm_lb57;
                            }
gm_lb60:;
                            goto gm_lb58;
                        }
gm_lb59:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 150, 5);
                    }
gm_lb58:;
                }
gm_lb57:;
                uint64_t t543 = gm_l42;
                uint64_t t544 = (uint64_t)((uint64_t)t543 + (uint64_t)((uint64_t)1ULL));
                gm_l42 = t544;
            }
        }
        goto gm_ls545;
gm_ll395:;
        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb55; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb57; }
        }
        goto gm_lad;
gm_ls545:;
gm_lb55:;
    }
    {
        gm_l61 = ((uint64_t)0ULL);
        void * t546 = gm_l2;
        uint64_t t547 = GM_LD(uint64_t, ((((uint8_t *)t546) + 480) + 8));
        gm_l60 = t547;
        {
            for (;;) {
                {
                    uint64_t t549 = gm_l61;
                    uint64_t t550 = gm_l60;
                    uint8_t t551 = (t549 < t550);
                    if (!t551) {
                        goto gm_lb84;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t552 = gm_l61;
                                        gm_l62 = t552;
                                        uint64_t t553 = gm_l62;
                                        if (!((uint64_t)(t553) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 175, 14);
                                        uint32_t t554 = (uint32_t)t553;
                                        gm_l63 = t554;
                                        void * t555 = gm_l2;
                                        void * t556 = GM_LD(void *, (((uint8_t *)t555) + 440));
                                        uint64_t t557 = GM_LD(uint64_t, ((((uint8_t *)t555) + 440) + 8));
                                        uint64_t t558 = gm_l62;
                                        if ((uintptr_t)t558 >= (uintptr_t)(t557)) gm_trap_index((uintptr_t)t558, t557, gm_srco9vbah234t6e, 176, 12);
                                        {
                                            {
                                                uint8_t t559 = (uint8_t)((((((uint8_t *)t556) + (uintptr_t)t558 * 200) + 96))[24] != 0);
                                                if (t559) {
                                                    goto gm_lb90;
                                                }
                                                gm_l130 = ((uint8_t)0);
                                                goto gm_lb89;
                                            }
gm_lb90:;
                                            {
                                                gm_l130 = ((uint8_t)1);
                                                goto gm_lb89;
                                            }
gm_lb91:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 176, 12);
                                        }
gm_lb89:;
                                        uint8_t t560 = gm_l130;
                                        if (t560) {
                                            gm_l129 = ((uint8_t)1);
                                        } else {
                                            void * t561 = gm_l2;
                                            void * t562 = GM_LD(void *, (((uint8_t *)t561) + 480));
                                            uint64_t t563 = GM_LD(uint64_t, ((((uint8_t *)t561) + 480) + 8));
                                            uint64_t t564 = gm_l62;
                                            if ((uintptr_t)t564 >= (uintptr_t)(t563)) gm_trap_index((uintptr_t)t564, t563, gm_srco9vbah234t6e, 176, 45);
                                            {
                                                {
                                                    uint8_t t565 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t562) + (uintptr_t)t564 * 64) + 40)) != 0);
                                                    if (t565) {
                                                        goto gm_lb93;
                                                    }
                                                    gm_l131 = ((uint8_t)1);
                                                    goto gm_lb92;
                                                }
gm_lb93:;
                                                {
                                                    gm_l131 = ((uint8_t)0);
                                                    goto gm_lb92;
                                                }
gm_lb94:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 176, 45);
                                            }
gm_lb92:;
                                            uint8_t t566 = gm_l131;
                                            gm_l129 = t566;
                                        }
                                        uint8_t t567 = gm_l129;
                                        if (t567) {
                                            gm_l128 = ((uint8_t)1);
                                        } else {
                                            gm_closure t568 = gm_l3;
                                            void * t569 = gm_l2;
                                            void * t570 = GM_LD(void *, (((uint8_t *)t569) + 440));
                                            uint64_t t571 = GM_LD(uint64_t, ((((uint8_t *)t569) + 440) + 8));
                                            uint64_t t572 = gm_l62;
                                            if ((uintptr_t)t572 >= (uintptr_t)(t571)) gm_trap_index((uintptr_t)t572, t571, gm_srco9vbah234t6e, 176, 83);
                                            gm_tl874t2atnlh3 t573 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t570) + (uintptr_t)t572 * 200) + 16));
                                            gm_closure t574 = t568;
                                            gm_node *ccx575 = t574.cx;
                                            void * t576 = t574.code;
                                            uint8_t t577;
                                            if (GM_PTR_TAGGED(t576)) {
                                                t577 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t576))(GM_CONV(gm_cseahvg8v7p0vs, t573));
                                            } else {
                                                t577 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t576)(t574.env, ccx575, NULL, t573);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll548;
                                            }
                                            uint8_t t578 = (uint8_t)!t577;
                                            gm_l128 = t578;
                                        }
                                        uint8_t t579 = gm_l128;
                                        if (t579) {
                                            goto gm_lb86;
                                        }
                                        void * t580 = gm_l2;
                                        uint64_t t581 = gm_l62;
                                        gm_f_possible_dangling_addres_d403vr0((void *)&F.l64, (void *)NULL, cx, NULL, t580, t581);
                                        if (gm_unw.kind) {
                                            goto gm_ll548;
                                        }
                                        gm_b16_8 t582 = GM_LD(gm_b16_8, ((uint8_t *)&F.l64));
                                        gm_l65 = t582;
                                        gm_l66 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t584 = gm_l66;
                                                uint64_t t585 = GM_LD(uint64_t, (((uint8_t *)&gm_l65) + 8));
                                                uint8_t t586 = (t584 < t585);
                                                if (!t586) {
                                                    goto gm_lb95;
                                                }
                                                {
                                                    void * t587 = GM_LD(void *, ((uint8_t *)&gm_l65));
                                                    uint64_t t588 = GM_LD(uint64_t, (((uint8_t *)&gm_l65) + 8));
                                                    uint64_t t589 = gm_l66;
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&F.l67), (((uint8_t *)t587) + (uintptr_t)t589 * 72), 72);
                                                            uint8_t t590 = GM_LD(uint8_t, (((uint8_t *)&F.l67) + 64));
                                                            uint8_t t591 = (uint8_t)!t590;
                                                            if (t591) {
                                                                void * t592 = gm_l0;
                                                                void * t593 = (void *)(((uint8_t *)t592) + 208);
                                                                gm_tl874t2atnlh3 t594 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l67));
                                                                gm_b16_8 t595 = GM_LD(gm_b16_8, (((uint8_t *)&F.l67) + 16));
                                                                gm_tl874t2atnlh3 t596 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l67) + 32));
                                                                gm_b16_8 t597 = GM_LD(gm_b16_8, (((uint8_t *)&F.l67) + 48));
                                                                gm_tllos8achgacq t598;
                                                                GM_ST(uint32_t, (uint8_t *)&t598 + 12, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t598 + 44, 0);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t598 + 0), t594);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t598 + 16), t595);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t598 + 32), t596);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t598 + 48), t597);
                                                                gm_tkl42p4l412kq t599;
                                                                GM_ST(uint8_t, (uint8_t *)&t599 + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t599 + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t599 + 4, 0);
                                                                GM_ST(uint64_t, (uint8_t *)&t599 + 72, 0);
                                                                GM_ST(uint64_t, (uint8_t *)&t599 + 80, 0);
                                                                GM_ST(uint8_t, ((uint8_t *)&t599 + 0), ((uint8_t)7ULL));
                                                                GM_ST(gm_tllos8achgacq, ((uint8_t *)&t599 + 8), t598);
                                                                gm_b0_1 t600 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t593, &t599);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll583;
                                                                }
                                                            }
                                                            goto gm_lb98;
                                                        }
gm_lb99:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 178, 9);
                                                    }
gm_lb98:;
                                                }
gm_lb97:;
                                                uint64_t t601 = gm_l66;
                                                uint64_t t602 = (uint64_t)((uint64_t)t601 + (uint64_t)((uint64_t)1ULL));
                                                gm_l66 = t602;
                                            }
                                        }
                                        goto gm_ls603;
gm_ll583:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 12) {
                                            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb95; }
                                            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb97; }
                                        }
                                        goto gm_ll548;
gm_ls603:;
gm_lb95:;
                                    }
                                    {
                                        void * t604 = gm_l2;
                                        uint64_t t605 = gm_l62;
                                        void * t606 = gm_l0;
                                        void * t607 = (void *)(((uint8_t *)t606) + 208);
                                        gm_b0_1 t608 = gm_f_mutated_copies_vc6lpss((void *)NULL, cx, NULL, t604, t605, t607);
                                        if (gm_unw.kind) {
                                            goto gm_ll548;
                                        }
                                        void * t609 = gm_l2;
                                        void * t610 = GM_LD(void *, (((uint8_t *)t609) + 480));
                                        uint64_t t611 = GM_LD(uint64_t, ((((uint8_t *)t609) + 480) + 8));
                                        uint64_t t612 = gm_l62;
                                        if ((uintptr_t)t612 >= (uintptr_t)(t611)) gm_trap_index((uintptr_t)t612, t611, gm_srco9vbah234t6e, 182, 17);
                                        void * t613 = (void *)(((uint8_t *)t610) + (uintptr_t)t612 * 64);
                                        gm_l68 = t613;
                                        void * t614 = gm_l68;
                                        gm_t9qkh0rsooc8d t615 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t614));
                                        uint8_t t616 = GM_LD(uint8_t, (((uint8_t *)&t615) + 0));
                                        uint8_t t617 = (uint8_t)((t616 == ((uint8_t)0ULL)));
                                        gm_t9qkh0rsooc8d t618;
                                        GM_ST(uint8_t, ((uint8_t *)&t618 + 0), ((uint8_t)0ULL));
                                        if (t617) {
                                            void * t619 = gm_l0;
                                            void * t620 = GM_LD(void *, (((uint8_t *)t619) + 112));
                                            uint64_t t621 = GM_LD(uint64_t, ((((uint8_t *)t619) + 112) + 8));
                                            uint64_t t622 = gm_l62;
                                            if ((uintptr_t)t622 >= (uintptr_t)(t621)) gm_trap_index((uintptr_t)t622, t621, gm_srco9vbah234t6e, 183, 50);
                                            uint8_t t623 = GM_LD(uint8_t, (((uint8_t *)t620) + (uintptr_t)t622 * 1));
                                            uint8_t t624 = (uint8_t)!t623;
                                            gm_l133 = t624;
                                        } else {
                                            gm_l133 = ((uint8_t)0);
                                        }
                                        uint8_t t625 = gm_l133;
                                        if (t625) {
                                            void * t626 = gm_l2;
                                            void * t627 = GM_LD(void *, (((uint8_t *)t626) + 440));
                                            uint64_t t628 = GM_LD(uint64_t, ((((uint8_t *)t626) + 440) + 8));
                                            uint64_t t629 = gm_l62;
                                            if ((uintptr_t)t629 >= (uintptr_t)(t628)) gm_trap_index((uintptr_t)t629, t628, gm_srco9vbah234t6e, 183, 68);
                                            gm_b16_8 t630 = GM_LD(gm_b16_8, (((uint8_t *)t627) + (uintptr_t)t629 * 200));
                                            gm_b16_8 t631;
                                            GM_ST(void *, (uint8_t *)&t631, (void *)(gm_sog4rksrmsqd2));
                                            GM_ST(uintptr_t, (uint8_t *)&t631 + 8, (uintptr_t)(4));
                                            uint8_t t632 = (!gm_eq0iqiubfm7e(((uint8_t *)&t630), ((uint8_t *)&t631)));
                                            gm_l132 = t632;
                                        } else {
                                            gm_l132 = ((uint8_t)0);
                                        }
                                        uint8_t t633 = gm_l132;
                                        gm_l69 = t633;
                                        void * t634 = gm_l68;
                                        gm_b16_8 t635 = GM_LD(gm_b16_8, (((uint8_t *)t634) + 24));
                                        gm_b16_8 t636 = GM_LD(gm_b16_8, ((uint8_t *)&t635));
                                        gm_l70 = t636;
                                        gm_l71 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t638 = gm_l71;
                                                uint64_t t639 = GM_LD(uint64_t, (((uint8_t *)&gm_l70) + 8));
                                                uint8_t t640 = (t638 < t639);
                                                if (!t640) {
                                                    goto gm_lb100;
                                                }
                                                {
                                                    {
                                                        uint64_t t641 = gm_l71;
                                                        void * t642 = GM_LD(void *, ((uint8_t *)&gm_l70));
                                                        uint64_t t643 = GM_LD(uint64_t, (((uint8_t *)&gm_l70) + 8));
                                                        uint64_t t644 = gm_l71;
                                                        gm_tmb01slovb6mb t645 = GM_LD(gm_tmb01slovb6mb, (((uint8_t *)t642) + (uintptr_t)t644 * 40));
                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l134 + 0), t641);
                                                        GM_ST(gm_tmb01slovb6mb, ((uint8_t *)&gm_l134 + 8), t645);
                                                    }
                                                    {
                                                        {
                                                            uint64_t t646 = GM_LD(uint64_t, ((uint8_t *)&gm_l134));
                                                            gm_l72 = t646;
                                                            memmove(((uint8_t *)&F.l73), (((uint8_t *)&gm_l134) + 8), 40);
                                                            uint64_t t647 = gm_l72;
                                                            if (!((uint64_t)(t647) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 185, 20);
                                                            uint32_t t648 = (uint32_t)t647;
                                                            gm_l74 = t648;
                                                            gm_tl874t2atnlh3 t649 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l73) + 24));
                                                            gm_tl874t2atnlh3 t650 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                                            uint8_t t651 = (gm_eqff85ac10o3(((uint8_t *)&t649), ((uint8_t *)&t650)));
                                                            if (t651) {
                                                                gm_l137 = ((uint8_t)1);
                                                            } else {
                                                                gm_b16_8 t652 = GM_LD(gm_b16_8, ((uint8_t *)&F.l73));
                                                                gm_b16_8 t653;
                                                                GM_ST(void *, (uint8_t *)&t653, (void *)(gm_s1f440st4mnkp));
                                                                GM_ST(uintptr_t, (uint8_t *)&t653 + 8, (uintptr_t)(1));
                                                                uint8_t t654 = gm_f_starts_with_6vvt01e(t652, t653);
                                                                gm_l137 = t654;
                                                            }
                                                            uint8_t t655 = gm_l137;
                                                            if (t655) {
                                                                gm_l136 = ((uint8_t)1);
                                                            } else {
                                                                gm_b16_8 t656 = GM_LD(gm_b16_8, ((uint8_t *)&F.l73));
                                                                gm_b16_8 t657;
                                                                GM_ST(void *, (uint8_t *)&t657, (void *)(gm_sfdbfrv46lihd));
                                                                GM_ST(uintptr_t, (uint8_t *)&t657 + 8, (uintptr_t)(1));
                                                                uint8_t t658 = gm_f_starts_with_6vvt01e(t656, t657);
                                                                gm_l136 = t658;
                                                            }
                                                            uint8_t t659 = gm_l136;
                                                            if (t659) {
                                                                gm_l135 = ((uint8_t)1);
                                                            } else {
                                                                gm_closure t660 = gm_l3;
                                                                gm_tl874t2atnlh3 t661 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l73) + 24));
                                                                gm_closure t662 = t660;
                                                                gm_node *ccx663 = t662.cx;
                                                                void * t664 = t662.code;
                                                                uint8_t t665;
                                                                if (GM_PTR_TAGGED(t664)) {
                                                                    t665 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t664))(GM_CONV(gm_cseahvg8v7p0vs, t661));
                                                                } else {
                                                                    t665 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t664)(t662.env, ccx663, NULL, t661);
                                                                }
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll637;
                                                                }
                                                                uint8_t t666 = (uint8_t)!t665;
                                                                gm_l135 = t666;
                                                            }
                                                            uint8_t t667 = gm_l135;
                                                            if (t667) {
                                                                goto gm_lb102;
                                                            }
                                                            uint32_t t668 = gm_l74;
                                                            void * t669 = gm_l68;
                                                            gm_b16_8 t670 = GM_LD(gm_b16_8, (((uint8_t *)t669) + 8));
                                                            uint8_t t671 = 0;
                                                            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t670) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t670))) + i * 4, ((uint8_t *)&t668))) { t671 = 1; break; }
                                                            uint8_t t672 = (uint8_t)(t671);
                                                            gm_l75 = t672;
                                                            {
                                                                {
                                                                    uint8_t t673 = gm_l75;
                                                                    if (!t673) {
                                                                        goto gm_lb106;
                                                                    }
                                                                    uint8_t t674 = gm_l69;
                                                                    uint8_t t675 = (uint8_t)!t674;
                                                                    if (!t675) {
                                                                        goto gm_lb106;
                                                                    }
                                                                    goto gm_lb102;
                                                                }
gm_lb106:;
                                                            }
gm_lb105:;
                                                            {
                                                                {
                                                                    uint8_t t676 = gm_l75;
                                                                    uint8_t t677 = (uint8_t)!t676;
                                                                    if (!t677) {
                                                                        goto gm_lb108;
                                                                    }
                                                                    void * t678 = gm_l0;
                                                                    void * t679 = (void *)(((uint8_t *)t678) + 152);
                                                                    uint32_t t680 = gm_l63;
                                                                    uint32_t t681 = gm_l74;
                                                                    gm_tcc1rq4n1avb2 t682;
                                                                    GM_ST(uint32_t, ((uint8_t *)&t682 + 0), t680);
                                                                    GM_ST(uint32_t, ((uint8_t *)&t682 + 4), t681);
                                                                    uint8_t t683 = gm_f_contains_14ai471(t679, t682);
                                                                    uint8_t t684 = (uint8_t)!t683;
                                                                    if (!t684) {
                                                                        goto gm_lb108;
                                                                    }
                                                                    goto gm_lb102;
                                                                }
gm_lb108:;
                                                            }
gm_lb107:;
                                                            gm_l76 = ((uint64_t)0ULL);
                                                            gm_l77 = ((uint8_t)0);
                                                            {
                                                                {
                                                                    void * t685 = gm_l0;
                                                                    void * t686 = (void *)(((uint8_t *)t685) + 16);
                                                                    uint32_t t687 = gm_l63;
                                                                    uint32_t t688 = gm_l74;
                                                                    gm_tcc1rq4n1avb2 t689;
                                                                    GM_ST(uint32_t, ((uint8_t *)&t689 + 0), t687);
                                                                    GM_ST(uint32_t, ((uint8_t *)&t689 + 4), t688);
                                                                    void * t690 = gm_f_get_ptr_1a4voen(t686, t689);
                                                                    gm_l138 = t690;
                                                                    uint8_t t691 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l138)) != 0);
                                                                    if (!t691) {
                                                                        goto gm_lb110;
                                                                    }
                                                                    void * t692 = GM_LD(void *, ((uint8_t *)&gm_l138));
                                                                    gm_l78 = t692;
                                                                    void * t693 = gm_l78;
                                                                    uint64_t t694 = GM_LD(uint64_t, (((uint8_t *)t693) + 8));
                                                                    gm_l76 = t694;
                                                                    void * t695 = gm_l78;
                                                                    uint8_t t696 = GM_LD(uint8_t, (((uint8_t *)t695) + 40));
                                                                    gm_l77 = t696;
                                                                    goto gm_lb109;
                                                                }
gm_lb110:;
                                                            }
gm_lb109:;
                                                            gm_l79 = ((uint64_t)0ULL);
                                                            {
                                                                {
                                                                    void * t697 = gm_l2;
                                                                    void * t698 = (void *)(((uint8_t *)t697) + 3384);
                                                                    gm_tl874t2atnlh3 t699 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l73) + 24));
                                                                    gm_t9805qtonbsag t700 = gm_f_get_rlnefnq(t698, GM_CONV(gm_cseahvg8v7p0vs, t699));
                                                                    gm_l139 = t700;
                                                                    uint8_t t701 = (uint8_t)((((uint8_t *)&gm_l139))[4] != 0);
                                                                    if (!t701) {
                                                                        goto gm_lb112;
                                                                    }
                                                                    uint32_t t702 = GM_LD(uint32_t, ((uint8_t *)&gm_l139));
                                                                    gm_l80 = t702;
                                                                    uint32_t t703 = gm_l80;
                                                                    uint64_t t704 = (uint64_t)t703;
                                                                    gm_l79 = t704;
                                                                    goto gm_lb111;
                                                                }
gm_lb112:;
                                                            }
gm_lb111:;
                                                            uint64_t t705 = gm_l79;
                                                            uint64_t t706 = gm_l76;
                                                            uint8_t t707 = ((t705 == t706));
                                                            if (t707) {
                                                                void * t708 = gm_l0;
                                                                void * t709 = (void *)(((uint8_t *)t708) + 208);
                                                                gm_b16_8 t710 = GM_LD(gm_b16_8, ((uint8_t *)&F.l73));
                                                                gm_tl874t2atnlh3 t711 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l73) + 24));
                                                                uint8_t t712 = gm_l75;
                                                                uint64_t t713 = gm_l76;
                                                                uint8_t t714 = (t713 > ((uint64_t)0ULL));
                                                                gm_tppdoi1slt2pr t715;
                                                                GM_ST(uint16_t, (uint8_t *)&t715 + 30, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t715 + 0), t710);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t715 + 16), t711);
                                                                GM_ST(uint8_t, ((uint8_t *)&t715 + 28), t712);
                                                                GM_ST(uint8_t, ((uint8_t *)&t715 + 29), t714);
                                                                gm_tkl42p4l412kq t716;
                                                                memset(&t716, 0, sizeof t716);
                                                                GM_ST(uint8_t, ((uint8_t *)&t716 + 0), ((uint8_t)0ULL));
                                                                GM_ST(gm_tppdoi1slt2pr, ((uint8_t *)&t716 + 8), t715);
                                                                gm_b0_1 t717 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t709, &t716);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll637;
                                                                }
                                                            } else {
                                                                {
                                                                    {
                                                                        uint8_t t718 = GM_LD(uint8_t, (((uint8_t *)&F.l73) + 20));
                                                                        if (!t718) {
                                                                            goto gm_lb114;
                                                                        }
                                                                        uint8_t t719 = gm_l75;
                                                                        uint8_t t720 = (uint8_t)!t719;
                                                                        if (!t720) {
                                                                            goto gm_lb114;
                                                                        }
                                                                        uint8_t t721 = gm_l77;
                                                                        uint8_t t722 = (uint8_t)!t721;
                                                                        if (!t722) {
                                                                            goto gm_lb114;
                                                                        }
                                                                        uint64_t t723 = gm_l76;
                                                                        uint8_t t724 = ((t723 == ((uint64_t)0ULL)));
                                                                        if (!t724) {
                                                                            goto gm_lb114;
                                                                        }
                                                                        {
                                                                            void * t725 = gm_l0;
                                                                            void * t726 = (void *)(((uint8_t *)t725) + 208);
                                                                            gm_b16_8 t727 = GM_LD(gm_b16_8, ((uint8_t *)&F.l73));
                                                                            gm_tl874t2atnlh3 t728 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l73) + 24));
                                                                            gm_t08olq97rscn3 t729;
                                                                            GM_ST(uint32_t, (uint8_t *)&t729 + 28, 0);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t729 + 0), t727);
                                                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t729 + 16), t728);
                                                                            gm_tkl42p4l412kq t730;
                                                                            memset(&t730, 0, sizeof t730);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t730 + 0), ((uint8_t)1ULL));
                                                                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t730 + 8), t729);
                                                                            gm_b0_1 t731 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t726, &t730);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ll637;
                                                                            }
                                                                        }
                                                                        goto gm_lb113;
                                                                    }
gm_lb114:;
                                                                }
gm_lb113:;
                                                            }
                                                            goto gm_lb103;
                                                        }
gm_lb104:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 184, 9);
                                                    }
gm_lb103:;
                                                }
gm_lb102:;
                                                uint64_t t732 = gm_l71;
                                                uint64_t t733 = (uint64_t)((uint64_t)t732 + (uint64_t)((uint64_t)1ULL));
                                                gm_l71 = t733;
                                            }
                                        }
                                        goto gm_ls734;
gm_ll637:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 13) {
                                            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb100; }
                                            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb102; }
                                        }
                                        goto gm_ll548;
gm_ls734:;
gm_lb100:;
                                    }
                                    {
                                        goto gm_lb87;
                                    }
                                }
gm_lb88:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 174, 5);
                            }
                        }
gm_lb87:;
                    }
gm_lb86:;
                }
                {
                    uint64_t t735 = gm_l61;
                    uint64_t t736 = (uint64_t)((uint64_t)t735 + (uint64_t)((uint64_t)1ULL));
                    gm_l61 = t736;
                }
            }
        }
        goto gm_ls737;
gm_ll548:;
        if (gm_unw.frame == &F.h && gm_unw.label == 11) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb84; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb86; }
        }
        goto gm_lad;
gm_ls737:;
gm_lb84:;
    }
    {
        gm_l82 = ((uint64_t)0ULL);
        void * t738 = gm_l2;
        void * t739 = GM_LD(void *, ((uint8_t *)t738));
        uint64_t t740 = GM_LD(uint64_t, ((((uint8_t *)t739) + 240) + 8));
        gm_l81 = t740;
        {
            for (;;) {
                {
                    uint64_t t742 = gm_l82;
                    uint64_t t743 = gm_l81;
                    uint8_t t744 = (t742 < t743);
                    if (!t744) {
                        goto gm_lb115;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t745 = gm_l82;
                                        gm_l83 = t745;
                                        void * t746 = gm_l2;
                                        void * t747 = GM_LD(void *, ((uint8_t *)t746));
                                        void * t748 = GM_LD(void *, (((uint8_t *)t747) + 240));
                                        uint64_t t749 = GM_LD(uint64_t, ((((uint8_t *)t747) + 240) + 8));
                                        uint64_t t750 = gm_l83;
                                        if ((uintptr_t)t750 >= (uintptr_t)(t749)) gm_trap_index((uintptr_t)t750, t749, gm_srco9vbah234t6e, 207, 15);
                                        void * t751 = (void *)(((uint8_t *)t748) + (uintptr_t)t750 * 216);
                                        gm_l84 = t751;
                                        void * t752 = gm_l84;
                                        gm_b16_8 t753 = GM_LD(gm_b16_8, ((uint8_t *)t752));
                                        gm_l85 = t753;
                                        {
                                            {
                                                {
                                                    void * t754 = gm_l0;
                                                    uint64_t t755 = gm_l83;
                                                    gm_b16_8 t756 = F.l1;
                                                    gm_f_needless_pub_jqsnq13((void *)&gm_l140, (void *)NULL, cx, NULL, t754, t755, t756);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll741;
                                                    }
                                                }
                                                uint8_t t757 = (uint8_t)((((uint8_t *)&gm_l140))[16] != 0);
                                                if (!t757) {
                                                    goto gm_lb121;
                                                }
                                                gm_b16_8 t758 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l140));
                                                gm_l86 = t758;
                                                {
                                                    void * t759 = gm_l0;
                                                    void * t760 = (void *)(((uint8_t *)t759) + 208);
                                                    void * t761 = gm_l84;
                                                    gm_b16_8 t762 = GM_LD(gm_b16_8, ((uint8_t *)t761));
                                                    void * t763 = gm_l84;
                                                    gm_tl874t2atnlh3 t764 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t763) + 16));
                                                    void * t765 = gm_l84;
                                                    gm_t9qkh0rsooc8d t766 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t765) + 40) + 56));
                                                    gm_b16_8 t767 = gm_l86;
                                                    gm_t26d2uc07m5o2 t768;
                                                    GM_ST(uint8_t, (uint8_t *)&t768 + 29, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t768 + 30, 0);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t768 + 0), t762);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t768 + 16), t764);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t768 + 28), t766);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t768 + 32), t767);
                                                    gm_tkl42p4l412kq t769;
                                                    memset(&t769, 0, sizeof t769);
                                                    GM_ST(uint8_t, ((uint8_t *)&t769 + 0), ((uint8_t)6ULL));
                                                    GM_ST(gm_t26d2uc07m5o2, ((uint8_t *)&t769 + 8), t768);
                                                    gm_b0_1 t770 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t760, &t769);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll741;
                                                    }
                                                }
                                                goto gm_lb120;
                                            }
gm_lb121:;
                                        }
gm_lb120:;
                                        void * t771 = gm_l84;
                                        gm_t9qkh0rsooc8d t772 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t771) + 40) + 56));
                                        uint8_t t773 = GM_LD(uint8_t, (((uint8_t *)&t772) + 0));
                                        uint8_t t774 = (uint8_t)((t773 == ((uint8_t)2ULL)));
                                        gm_t9qkh0rsooc8d t775;
                                        GM_ST(uint8_t, ((uint8_t *)&t775 + 0), ((uint8_t)2ULL));
                                        if (t774) {
                                            gm_l146 = ((uint8_t)1);
                                        } else {
                                            gm_b16_8 t776 = gm_l85;
                                            gm_b16_8 t777;
                                            GM_ST(void *, (uint8_t *)&t777, (void *)(gm_sog4rksrmsqd2));
                                            GM_ST(uintptr_t, (uint8_t *)&t777 + 8, (uintptr_t)(4));
                                            uint8_t t778 = (gm_eq0iqiubfm7e(((uint8_t *)&t776), ((uint8_t *)&t777)));
                                            gm_l146 = t778;
                                        }
                                        uint8_t t779 = gm_l146;
                                        if (t779) {
                                            gm_l145 = ((uint8_t)1);
                                        } else {
                                            gm_b16_8 t780 = gm_l85;
                                            gm_b16_8 t781;
                                            GM_ST(void *, (uint8_t *)&t781, (void *)(gm_sfdbfrv46lihd));
                                            GM_ST(uintptr_t, (uint8_t *)&t781 + 8, (uintptr_t)(1));
                                            uint8_t t782 = gm_f_starts_with_6vvt01e(t780, t781);
                                            gm_l145 = t782;
                                        }
                                        uint8_t t783 = gm_l145;
                                        if (t783) {
                                            gm_l144 = ((uint8_t)1);
                                        } else {
                                            void * t784 = gm_l2;
                                            void * t785 = GM_LD(void *, ((uint8_t *)t784));
                                            void * t786 = GM_LD(void *, (((uint8_t *)t785) + 200));
                                            uint64_t t787 = GM_LD(uint64_t, ((((uint8_t *)t785) + 200) + 8));
                                            void * t788 = gm_l84;
                                            uint64_t t789 = GM_LD(uint64_t, (((uint8_t *)t788) + 32));
                                            if ((uintptr_t)t789 >= (uintptr_t)(t787)) gm_trap_index((uintptr_t)t789, t787, gm_srco9vbah234t6e, 212, 80);
                                            uint8_t t790 = GM_LD(uint8_t, ((((uint8_t *)t786) + (uintptr_t)t789 * 184) + 112));
                                            gm_l144 = t790;
                                        }
                                    }
                                    {
                                        uint8_t t791 = gm_l144;
                                        if (t791) {
                                            gm_l143 = ((uint8_t)1);
                                        } else {
                                            gm_closure t792 = gm_l3;
                                            void * t793 = gm_l84;
                                            gm_tl874t2atnlh3 t794 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t793) + 16));
                                            gm_closure t795 = t792;
                                            gm_node *ccx796 = t795.cx;
                                            void * t797 = t795.code;
                                            uint8_t t798;
                                            if (GM_PTR_TAGGED(t797)) {
                                                t798 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t797))(GM_CONV(gm_cseahvg8v7p0vs, t794));
                                            } else {
                                                t798 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t797)(t795.env, ccx796, NULL, t794);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll741;
                                            }
                                            uint8_t t799 = (uint8_t)!t798;
                                            gm_l143 = t799;
                                        }
                                        uint8_t t800 = gm_l143;
                                        if (t800) {
                                            gm_l142 = ((uint8_t)1);
                                        } else {
                                            void * t801 = gm_l2;
                                            uint64_t t802 = gm_l83;
                                            uint8_t t803 = gm_f_is_decl_used_oldf2ja(t801, t802);
                                            gm_l142 = t803;
                                        }
                                        uint8_t t804 = gm_l142;
                                        if (t804) {
                                            gm_l141 = ((uint8_t)1);
                                        } else {
                                            void * t805 = gm_l0;
                                            void * t806 = GM_LD(void *, (((uint8_t *)t805) + 72));
                                            uint64_t t807 = GM_LD(uint64_t, ((((uint8_t *)t805) + 72) + 8));
                                            uint64_t t808 = gm_l83;
                                            if ((uintptr_t)t808 >= (uintptr_t)(t807)) gm_trap_index((uintptr_t)t808, t807, gm_srco9vbah234t6e, 212, 165);
                                            uint8_t t809 = GM_LD(uint8_t, (((uint8_t *)t806) + (uintptr_t)t808 * 1));
                                            gm_l141 = t809;
                                        }
                                        uint8_t t810 = gm_l141;
                                        if (t810) {
                                            goto gm_lb117;
                                        }
                                        {
                                            {
                                                {
                                                    void * t811 = gm_l84;
                                                    uint8_t t812 = GM_LD(uint8_t, (((((uint8_t *)t811) + 40) + 64) + 0));
                                                    uint8_t t813 = (uint8_t)(t812 == ((uint8_t)0ULL));
                                                    if (!t813) {
                                                        goto gm_lb123;
                                                    }
                                                    memmove(((uint8_t *)&F.l87), (((((uint8_t *)t811) + 40) + 64) + 8), 64);
                                                }
                                                gm_l88 = ((uint8_t)0);
                                                void * t814 = gm_l84;
                                                gm_b16_8 t815 = GM_LD(gm_b16_8, ((((uint8_t *)t814) + 40) + 40));
                                                gm_l89 = t815;
                                                gm_l90 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t817 = gm_l90;
                                                        uint64_t t818 = GM_LD(uint64_t, (((uint8_t *)&gm_l89) + 8));
                                                        uint8_t t819 = (t817 < t818);
                                                        if (!t819) {
                                                            goto gm_lb124;
                                                        }
                                                        {
                                                            void * t820 = GM_LD(void *, ((uint8_t *)&gm_l89));
                                                            uint64_t t821 = GM_LD(uint64_t, (((uint8_t *)&gm_l89) + 8));
                                                            uint64_t t822 = gm_l90;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&F.l91), (((uint8_t *)t820) + (uintptr_t)t822 * 72), 72);
                                                                    }
                                                                    {
                                                                        gm_b16_8 t823 = GM_LD(gm_b16_8, ((uint8_t *)&F.l91));
                                                                        gm_b16_8 t824;
                                                                        GM_ST(void *, (uint8_t *)&t824, (void *)(gm_spe8t3e79vnal));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t824 + 8, (uintptr_t)(6));
                                                                        gm_b16_8 t825;
                                                                        GM_ST(void *, (uint8_t *)&t825, (void *)(gm_s1ft2nrvnhcbp));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t825 + 8, (uintptr_t)(9));
                                                                        gm_t6j6smj7qoctu t826;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t826 + 0), t824);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t826 + 16), t825);
                                                                        uint8_t t827 = 0;
                                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t826) + 0, ((uint8_t *)&t823))) t827 = 1;
                                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t826) + 16, ((uint8_t *)&t823))) t827 = 1;
                                                                        uint8_t t828 = (uint8_t)(t827);
                                                                        if (t828) {
                                                                            gm_l88 = ((uint8_t)1);
                                                                        }
                                                                    }
                                                                    goto gm_lb127;
                                                                }
gm_lb128:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 215, 9);
                                                            }
gm_lb127:;
                                                        }
gm_lb126:;
                                                        uint64_t t829 = gm_l90;
                                                        uint64_t t830 = (uint64_t)((uint64_t)t829 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l90 = t830;
                                                    }
                                                }
gm_lb124:;
                                                uint8_t t831 = gm_l88;
                                                if (t831) {
                                                    goto gm_lb117;
                                                }
                                                {
                                                    void * t832 = gm_l2;
                                                    uint64_t t833 = gm_l83;
                                                    gm_f_state_a5bnsjb((void *)&F.l92, (void *)NULL, cx, NULL, t832, t833);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll741;
                                                    }
                                                }
                                                {
                                                    {
                                                        uint8_t t834 = GM_LD(uint8_t, (((uint8_t *)&F.l92) + 0));
                                                        uint8_t t835 = (uint8_t)(t834 == ((uint8_t)2ULL));
                                                        if (!t835) {
                                                            goto gm_lb130;
                                                        }
                                                        gm_l147 = ((uint8_t)0);
                                                        goto gm_lb129;
                                                    }
gm_lb130:;
                                                    {
                                                        gm_l147 = ((uint8_t)1);
                                                        goto gm_lb129;
                                                    }
gm_lb131:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 220, 12);
                                                }
gm_lb129:;
                                                uint8_t t836 = gm_l147;
                                                if (t836) {
                                                    goto gm_lb117;
                                                }
                                                gm_b16_8 t837;
                                                GM_ST(void *, (uint8_t *)&t837, (void *)(gm_svklio0qebpog));
                                                GM_ST(uintptr_t, (uint8_t *)&t837 + 8, (uintptr_t)(8));
                                                gm_l93 = t837;
                                                void * t838 = GM_LD(void *, (((uint8_t *)&F.l87) + 40));
                                                {
                                                    {
                                                        uint8_t t839 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                        uint8_t t840 = (uint8_t)(t839 == ((uint8_t)35ULL));
                                                        if (!t840) {
                                                            goto gm_lb133;
                                                        }
                                                        gm_b16_8 t841;
                                                        GM_ST(void *, (uint8_t *)&t841, (void *)(gm_sq0dqiq83b924));
                                                        GM_ST(uintptr_t, (uint8_t *)&t841 + 8, (uintptr_t)(8));
                                                        gm_l93 = t841;
                                                        goto gm_lb132;
                                                    }
gm_lb133:;
                                                    {
                                                        uint8_t t842 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                        uint8_t t843 = (uint8_t)(t842 == ((uint8_t)37ULL));
                                                        if (!t843) {
                                                            goto gm_lb134;
                                                        }
                                                        gm_b16_8 t844;
                                                        GM_ST(void *, (uint8_t *)&t844, (void *)(gm_sg3kpa3h16no3));
                                                        GM_ST(uintptr_t, (uint8_t *)&t844 + 8, (uintptr_t)(6));
                                                        gm_l93 = t844;
                                                        goto gm_lb132;
                                                    }
gm_lb134:;
                                                    {
                                                        uint8_t t845 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                        uint8_t t846 = (uint8_t)(t845 == ((uint8_t)38ULL));
                                                        if (!t846) {
                                                            goto gm_lb135;
                                                        }
                                                        gm_b16_8 t847;
                                                        GM_ST(void *, (uint8_t *)&t847, (void *)(gm_sa0amdcmvej1l));
                                                        GM_ST(uintptr_t, (uint8_t *)&t847 + 8, (uintptr_t)(13));
                                                        gm_l93 = t847;
                                                        goto gm_lb132;
                                                    }
gm_lb135:;
                                                    {
                                                        {
                                                            {
                                                                uint8_t t848 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                                uint8_t t849 = (uint8_t)(t848 == ((uint8_t)31ULL));
                                                                if (!t849) {
                                                                    goto gm_lb138;
                                                                }
                                                                goto gm_lb137;
                                                            }
gm_lb138:;
                                                            {
                                                                uint8_t t850 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                                uint8_t t851 = (uint8_t)(t850 == ((uint8_t)32ULL));
                                                                if (!t851) {
                                                                    goto gm_lb139;
                                                                }
                                                                goto gm_lb137;
                                                            }
gm_lb139:;
                                                            goto gm_lb136;
                                                        }
gm_lb137:;
                                                        gm_b16_8 t852;
                                                        GM_ST(void *, (uint8_t *)&t852, (void *)(gm_s2737i1iq57nf));
                                                        GM_ST(uintptr_t, (uint8_t *)&t852 + 8, (uintptr_t)(4));
                                                        gm_l93 = t852;
                                                        goto gm_lb132;
                                                    }
gm_lb136:;
                                                    {
                                                        uint8_t t853 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                        uint8_t t854 = (uint8_t)(t853 == ((uint8_t)33ULL));
                                                        if (!t854) {
                                                            goto gm_lb140;
                                                        }
                                                        gm_b16_8 t855;
                                                        GM_ST(void *, (uint8_t *)&t855, (void *)(gm_svqdrhms9i231));
                                                        GM_ST(uintptr_t, (uint8_t *)&t855 + 8, (uintptr_t)(6));
                                                        gm_l93 = t855;
                                                        goto gm_lb132;
                                                    }
gm_lb140:;
                                                    {
                                                        uint8_t t856 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                        uint8_t t857 = (uint8_t)(t856 == ((uint8_t)34ULL));
                                                        if (!t857) {
                                                            goto gm_lb141;
                                                        }
                                                        void * t858 = GM_LD(void *, (((((uint8_t *)t838) + 8) + 8) + 16));
                                                        gm_l94 = t858;
                                                        void * t859 = gm_l94;
                                                        {
                                                            {
                                                                uint8_t t860 = GM_LD(uint8_t, ((((uint8_t *)t859) + 8) + 0));
                                                                uint8_t t861 = (uint8_t)(t860 == ((uint8_t)31ULL));
                                                                if (!t861) {
                                                                    goto gm_lb143;
                                                                }
                                                                gm_l149 = ((uint8_t)1);
                                                                goto gm_lb142;
                                                            }
gm_lb143:;
                                                            {
                                                                gm_l149 = ((uint8_t)0);
                                                                goto gm_lb142;
                                                            }
gm_lb144:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 228, 41);
                                                        }
gm_lb142:;
                                                        uint8_t t862 = gm_l149;
                                                        if (t862) {
                                                            gm_l148 = ((uint8_t)1);
                                                        } else {
                                                            void * t863 = gm_l94;
                                                            {
                                                                {
                                                                    uint8_t t864 = GM_LD(uint8_t, ((((uint8_t *)t863) + 8) + 0));
                                                                    uint8_t t865 = (uint8_t)(t864 == ((uint8_t)32ULL));
                                                                    if (!t865) {
                                                                        goto gm_lb146;
                                                                    }
                                                                    gm_l150 = ((uint8_t)1);
                                                                    goto gm_lb145;
                                                                }
gm_lb146:;
                                                                {
                                                                    gm_l150 = ((uint8_t)0);
                                                                    goto gm_lb145;
                                                                }
gm_lb147:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 228, 69);
                                                            }
gm_lb145:;
                                                            uint8_t t866 = gm_l150;
                                                            gm_l148 = t866;
                                                        }
                                                        uint8_t t867 = gm_l148;
                                                        if (!t867) {
                                                            goto gm_lb141;
                                                        }
                                                        gm_b16_8 t868;
                                                        GM_ST(void *, (uint8_t *)&t868, (void *)(gm_s2737i1iq57nf));
                                                        GM_ST(uintptr_t, (uint8_t *)&t868 + 8, (uintptr_t)(4));
                                                        gm_l93 = t868;
                                                        goto gm_lb132;
                                                    }
gm_lb141:;
                                                    {
                                                        {
                                                            {
                                                                uint8_t t869 = GM_LD(uint8_t, (((uint8_t *)&F.l92) + 0));
                                                                uint8_t t870 = (uint8_t)(t869 == ((uint8_t)2ULL));
                                                                if (!t870) {
                                                                    goto gm_lb150;
                                                                }
                                                                memmove(((uint8_t *)&F.l95), (((uint8_t *)&F.l92) + 8), 112);
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint8_t t871 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                                                                                uint8_t t872 = (uint8_t)(t871 == ((uint8_t)0ULL));
                                                                                if (!t872) {
                                                                                    goto gm_lb154;
                                                                                }
                                                                                goto gm_lb153;
                                                                            }
gm_lb154:;
                                                                            {
                                                                                uint8_t t873 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                                                                                uint8_t t874 = (uint8_t)(t873 == ((uint8_t)1ULL));
                                                                                if (!t874) {
                                                                                    goto gm_lb155;
                                                                                }
                                                                                goto gm_lb153;
                                                                            }
gm_lb155:;
                                                                            goto gm_lb152;
                                                                        }
gm_lb153:;
                                                                        gm_b16_8 t875;
                                                                        GM_ST(void *, (uint8_t *)&t875, (void *)(gm_skr6p9lfc5ftp));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t875 + 8, (uintptr_t)(10));
                                                                        gm_l93 = t875;
                                                                        goto gm_lb151;
                                                                    }
gm_lb152:;
                                                                    {
                                                                        {
                                                                            {
                                                                                uint8_t t876 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                                                                                uint8_t t877 = (uint8_t)(t876 == ((uint8_t)5ULL));
                                                                                if (!t877) {
                                                                                    goto gm_lb158;
                                                                                }
                                                                                goto gm_lb157;
                                                                            }
gm_lb158:;
                                                                            {
                                                                                uint8_t t878 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                                                                                uint8_t t879 = (uint8_t)(t878 == ((uint8_t)4ULL));
                                                                                if (!t879) {
                                                                                    goto gm_lb159;
                                                                                }
                                                                                goto gm_lb157;
                                                                            }
gm_lb159:;
                                                                            goto gm_lb156;
                                                                        }
gm_lb157:;
                                                                        gm_b16_8 t880;
                                                                        GM_ST(void *, (uint8_t *)&t880, (void *)(gm_svqdrhms9i231));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t880 + 8, (uintptr_t)(6));
                                                                        gm_l93 = t880;
                                                                        goto gm_lb151;
                                                                    }
gm_lb156:;
                                                                    {
                                                                        uint8_t t881 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                                                                        uint8_t t882 = (uint8_t)(t881 == ((uint8_t)11ULL));
                                                                        if (!t882) {
                                                                            goto gm_lb160;
                                                                        }
                                                                        gm_b16_8 t883;
                                                                        GM_ST(void *, (uint8_t *)&t883, (void *)(gm_sptnm8c6c52dr));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t883 + 8, (uintptr_t)(6));
                                                                        gm_l93 = t883;
                                                                        goto gm_lb151;
                                                                    }
gm_lb160:;
                                                                    {
                                                                        uint8_t t884 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                                                                        uint8_t t885 = (uint8_t)(t884 == ((uint8_t)10ULL));
                                                                        if (!t885) {
                                                                            goto gm_lb161;
                                                                        }
                                                                        gm_b16_8 t886;
                                                                        GM_ST(void *, (uint8_t *)&t886, (void *)(gm_sg3kpa3h16no3));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t886 + 8, (uintptr_t)(6));
                                                                        gm_l93 = t886;
                                                                        goto gm_lb151;
                                                                    }
gm_lb161:;
                                                                    {
                                                                        goto gm_lb151;
                                                                    }
gm_lb162:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 231, 21);
                                                                }
gm_lb151:;
                                                                goto gm_lb149;
                                                            }
gm_lb150:;
                                                        }
gm_lb149:;
                                                        goto gm_lb132;
                                                    }
gm_lb148:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 222, 9);
                                                }
gm_lb132:;
                                                {
                                                    void * t887 = gm_l0;
                                                    void * t888 = (void *)(((uint8_t *)t887) + 208);
                                                    void * t889 = gm_l84;
                                                    gm_b16_8 t890 = GM_LD(gm_b16_8, ((uint8_t *)t889));
                                                    void * t891 = gm_l84;
                                                    gm_tl874t2atnlh3 t892 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t891) + 16));
                                                    void * t893 = gm_l84;
                                                    gm_tl874t2atnlh3 t894 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t893) + 40) + 4));
                                                    gm_b16_8 t895 = gm_l93;
                                                    gm_tt384v6n8ojib t896;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t896 + 0), t890);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t896 + 16), t892);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t896 + 28), t894);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t896 + 40), t895);
                                                    gm_tkl42p4l412kq t897;
                                                    GM_ST(uint8_t, (uint8_t *)&t897 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t897 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t897 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t897 + 64, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t897 + 72, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t897 + 80, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t897 + 0), ((uint8_t)2ULL));
                                                    GM_ST(gm_tt384v6n8ojib, ((uint8_t *)&t897 + 8), t896);
                                                    gm_b0_1 t898 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t888, &t897);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll741;
                                                    }
                                                }
                                                goto gm_lb122;
                                            }
gm_lb123:;
                                            goto gm_lb117;
                                        }
gm_lb122:;
                                    }
                                    {
                                        goto gm_lb118;
                                    }
                                }
gm_lb119:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 206, 5);
                            }
                        }
gm_lb118:;
                    }
gm_lb117:;
                }
                {
                    uint64_t t899 = gm_l82;
                    uint64_t t900 = (uint64_t)((uint64_t)t899 + (uint64_t)((uint64_t)1ULL));
                    gm_l82 = t900;
                }
            }
        }
        goto gm_ls901;
gm_ll741:;
        if (gm_unw.frame == &F.h && gm_unw.label == 14) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb115; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb117; }
        }
        goto gm_lad;
gm_ls901:;
gm_lb115:;
    }
    {
        void * t902 = gm_l2;
        gm_b16_8 t903 = GM_LD(gm_b16_8, (((uint8_t *)t902) + 3120));
        gm_l96 = t903;
        gm_l97 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t905 = gm_l97;
                uint64_t t906 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                uint8_t t907 = (t905 < t906);
                if (!t907) {
                    goto gm_lb163;
                }
                {
                    void * t908 = GM_LD(void *, ((uint8_t *)&gm_l96));
                    uint64_t t909 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                    uint64_t t910 = gm_l97;
                    {
                        {
                            gm_tl874t2atnlh3 t911 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t908) + (uintptr_t)t910 * 12));
                            gm_l98 = t911;
                            void * t912 = gm_l0;
                            void * t913 = (void *)(((uint8_t *)t912) + 208);
                            gm_tl874t2atnlh3 t914 = gm_l98;
                            gm_tkl42p4l412kq t915;
                            memset(&t915, 0, sizeof t915);
                            GM_ST(uint8_t, ((uint8_t *)&t915 + 0), ((uint8_t)12ULL));
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t915 + 8), t914);
                            gm_b0_1 t916 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t913, &t915);
                            if (gm_unw.kind) {
                                goto gm_ll904;
                            }
                            goto gm_lb166;
                        }
gm_lb167:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 243, 5);
                    }
gm_lb166:;
                }
gm_lb165:;
                uint64_t t917 = gm_l97;
                uint64_t t918 = (uint64_t)((uint64_t)t917 + (uint64_t)((uint64_t)1ULL));
                gm_l97 = t918;
            }
        }
        goto gm_ls919;
gm_ll904:;
        if (gm_unw.frame == &F.h && gm_unw.label == 16) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb163; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb165; }
        }
        goto gm_lad;
gm_ls919:;
gm_lb163:;
        void * t920 = gm_l2;
        gm_b16_8 t921 = GM_LD(gm_b16_8, (((uint8_t *)t920) + 3160));
        gm_l99 = t921;
        gm_l100 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t923 = gm_l100;
                uint64_t t924 = GM_LD(uint64_t, (((uint8_t *)&gm_l99) + 8));
                uint8_t t925 = (t923 < t924);
                if (!t925) {
                    goto gm_lb168;
                }
                {
                    void * t926 = GM_LD(void *, ((uint8_t *)&gm_l99));
                    uint64_t t927 = GM_LD(uint64_t, (((uint8_t *)&gm_l99) + 8));
                    uint64_t t928 = gm_l100;
                    {
                        {
                            gm_tl874t2atnlh3 t929 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t926) + (uintptr_t)t928 * 24));
                            gm_l101 = t929;
                            gm_tl874t2atnlh3 t930 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t926) + (uintptr_t)t928 * 24) + 12));
                            gm_l102 = t930;
                            {
                                void * t931 = gm_l0;
                                void * t932 = (void *)(((uint8_t *)t931) + 208);
                                gm_tl874t2atnlh3 t933 = gm_l101;
                                gm_tl874t2atnlh3 t934 = gm_l102;
                                gm_t2p74ki8sl4an t935;
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t935 + 0), t933);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t935 + 12), t934);
                                gm_tkl42p4l412kq t936;
                                memset(&t936, 0, sizeof t936);
                                GM_ST(uint8_t, ((uint8_t *)&t936 + 0), ((uint8_t)13ULL));
                                GM_ST(gm_t2p74ki8sl4an, ((uint8_t *)&t936 + 8), t935);
                                gm_b0_1 t937 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t932, &t936);
                                if (gm_unw.kind) {
                                    goto gm_ll922;
                                }
                            }
                            goto gm_lb171;
                        }
gm_lb172:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 244, 5);
                    }
gm_lb171:;
                }
gm_lb170:;
                uint64_t t938 = gm_l100;
                uint64_t t939 = (uint64_t)((uint64_t)t938 + (uint64_t)((uint64_t)1ULL));
                gm_l100 = t939;
            }
        }
        goto gm_ls940;
gm_ll922:;
        if (gm_unw.frame == &F.h && gm_unw.label == 17) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb168; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb170; }
        }
        goto gm_lad;
gm_ls940:;
gm_lb168:;
        void * t941 = gm_l2;
        gm_b16_8 t942 = GM_LD(gm_b16_8, (((uint8_t *)t941) + 3200));
        gm_l103 = t942;
        gm_l104 = ((uint64_t)0ULL);
    }
    {
        {
            for (;;) {
                uint64_t t944 = gm_l104;
                uint64_t t945 = GM_LD(uint64_t, (((uint8_t *)&gm_l103) + 8));
                uint8_t t946 = (t944 < t945);
                if (!t946) {
                    goto gm_lb173;
                }
                {
                    void * t947 = GM_LD(void *, ((uint8_t *)&gm_l103));
                    uint64_t t948 = GM_LD(uint64_t, (((uint8_t *)&gm_l103) + 8));
                    uint64_t t949 = gm_l104;
                    {
                        {
                            gm_tl874t2atnlh3 t950 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t947) + (uintptr_t)t949 * 24));
                            gm_l105 = t950;
                            gm_tl874t2atnlh3 t951 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t947) + (uintptr_t)t949 * 24) + 12));
                            gm_l106 = t951;
                            {
                                void * t952 = gm_l0;
                                void * t953 = (void *)(((uint8_t *)t952) + 208);
                                gm_tl874t2atnlh3 t954 = gm_l105;
                                gm_tl874t2atnlh3 t955 = gm_l106;
                                gm_t2p74ki8sl4an t956;
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t956 + 0), t954);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t956 + 12), t955);
                                gm_tkl42p4l412kq t957;
                                memset(&t957, 0, sizeof t957);
                                GM_ST(uint8_t, ((uint8_t *)&t957 + 0), ((uint8_t)14ULL));
                                GM_ST(gm_t2p74ki8sl4an, ((uint8_t *)&t957 + 8), t956);
                                gm_b0_1 t958 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t953, &t957);
                                if (gm_unw.kind) {
                                    goto gm_ll943;
                                }
                            }
                            goto gm_lb176;
                        }
gm_lb177:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 245, 5);
                    }
gm_lb176:;
                }
gm_lb175:;
                uint64_t t959 = gm_l104;
                uint64_t t960 = (uint64_t)((uint64_t)t959 + (uint64_t)((uint64_t)1ULL));
                gm_l104 = t960;
            }
        }
        goto gm_ls961;
gm_ll943:;
        if (gm_unw.frame == &F.h && gm_unw.label == 18) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb173; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb175; }
        }
        goto gm_lad;
gm_ls961:;
gm_lb173:;
        gm_trqfvmjtt4sij t962;
        gm_f_list_1aqn740((void *)&t962, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l107 = t962;
        void * t963 = gm_l0;
        gm_b16_8 t964 = GM_LD(gm_b16_8, (((uint8_t *)t963) + 208));
        gm_l108 = t964;
        gm_l109 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t966 = gm_l109;
                uint64_t t967 = GM_LD(uint64_t, (((uint8_t *)&gm_l108) + 8));
                uint8_t t968 = (t966 < t967);
                if (!t968) {
                    goto gm_lb178;
                }
                {
                    void * t969 = GM_LD(void *, ((uint8_t *)&gm_l108));
                    uint64_t t970 = GM_LD(uint64_t, (((uint8_t *)&gm_l108) + 8));
                    uint64_t t971 = gm_l109;
                    {
                        {
                            memmove(((uint8_t *)&F.l110), (((uint8_t *)t969) + (uintptr_t)t971 * 88), 88);
                            {
                                {
                                    uint8_t t972 = GM_LD(uint8_t, (((uint8_t *)&F.l110) + 0));
                                    uint8_t t973 = (uint8_t)(t972 == ((uint8_t)3ULL));
                                    if (!t973) {
                                        goto gm_lb184;
                                    }
                                    gm_tl874t2atnlh3 t974 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l110) + 8));
                                    gm_l111 = t974;
                                    gm_closure t975 = gm_l3;
                                    gm_tl874t2atnlh3 t976 = gm_l111;
                                    gm_closure t977 = t975;
                                    gm_node *ccx978 = t977.cx;
                                    void * t979 = t977.code;
                                    uint8_t t980;
                                    if (GM_PTR_TAGGED(t979)) {
                                        t980 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t979))(GM_CONV(gm_cseahvg8v7p0vs, t976));
                                    } else {
                                        t980 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t979)(t977.env, ccx978, NULL, t976);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll965;
                                    }
                                    gm_l117 = t980;
                                    goto gm_lb183;
                                }
gm_lb184:;
                                {
                                    uint8_t t981 = GM_LD(uint8_t, (((uint8_t *)&F.l110) + 0));
                                    uint8_t t982 = (uint8_t)(t981 == ((uint8_t)4ULL));
                                    if (!t982) {
                                        goto gm_lb185;
                                    }
                                    gm_tl874t2atnlh3 t983 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l110) + 8));
                                    gm_l112 = t983;
                                    gm_closure t984 = gm_l3;
                                    gm_tl874t2atnlh3 t985 = gm_l112;
                                    gm_closure t986 = t984;
                                    gm_node *ccx987 = t986.cx;
                                    void * t988 = t986.code;
                                    uint8_t t989;
                                    if (GM_PTR_TAGGED(t988)) {
                                        t989 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t988))(GM_CONV(gm_cseahvg8v7p0vs, t985));
                                    } else {
                                        t989 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t988)(t986.env, ccx987, NULL, t985);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll965;
                                    }
                                    gm_l117 = t989;
                                    goto gm_lb183;
                                }
gm_lb185:;
                                {
                                    uint8_t t990 = GM_LD(uint8_t, (((uint8_t *)&F.l110) + 0));
                                    uint8_t t991 = (uint8_t)(t990 == ((uint8_t)5ULL));
                                    if (!t991) {
                                        goto gm_lb186;
                                    }
                                    gm_tl874t2atnlh3 t992 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l110) + 8));
                                    gm_l113 = t992;
                                    gm_closure t993 = gm_l3;
                                    gm_tl874t2atnlh3 t994 = gm_l113;
                                    gm_closure t995 = t993;
                                    gm_node *ccx996 = t995.cx;
                                    void * t997 = t995.code;
                                    uint8_t t998;
                                    if (GM_PTR_TAGGED(t997)) {
                                        t998 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t997))(GM_CONV(gm_cseahvg8v7p0vs, t994));
                                    } else {
                                        t998 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t997)(t995.env, ccx996, NULL, t994);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll965;
                                    }
                                    gm_l117 = t998;
                                    goto gm_lb183;
                                }
gm_lb186:;
                                {
                                    uint8_t t999 = GM_LD(uint8_t, (((uint8_t *)&F.l110) + 0));
                                    uint8_t t1000 = (uint8_t)(t999 == ((uint8_t)12ULL));
                                    if (!t1000) {
                                        goto gm_lb187;
                                    }
                                    gm_tl874t2atnlh3 t1001 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l110) + 8));
                                    gm_l114 = t1001;
                                    gm_closure t1002 = gm_l3;
                                    gm_tl874t2atnlh3 t1003 = gm_l114;
                                    gm_closure t1004 = t1002;
                                    gm_node *ccx1005 = t1004.cx;
                                    void * t1006 = t1004.code;
                                    uint8_t t1007;
                                    if (GM_PTR_TAGGED(t1006)) {
                                        t1007 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1006))(GM_CONV(gm_cseahvg8v7p0vs, t1003));
                                    } else {
                                        t1007 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1006)(t1004.env, ccx1005, NULL, t1003);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll965;
                                    }
                                    gm_l117 = t1007;
                                    goto gm_lb183;
                                }
gm_lb187:;
                                {
                                    uint8_t t1008 = GM_LD(uint8_t, (((uint8_t *)&F.l110) + 0));
                                    uint8_t t1009 = (uint8_t)(t1008 == ((uint8_t)13ULL));
                                    if (!t1009) {
                                        goto gm_lb188;
                                    }
                                    gm_tl874t2atnlh3 t1010 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l110) + 8));
                                    gm_l115 = t1010;
                                    gm_closure t1011 = gm_l3;
                                    gm_tl874t2atnlh3 t1012 = gm_l115;
                                    gm_closure t1013 = t1011;
                                    gm_node *ccx1014 = t1013.cx;
                                    void * t1015 = t1013.code;
                                    uint8_t t1016;
                                    if (GM_PTR_TAGGED(t1015)) {
                                        t1016 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1015))(GM_CONV(gm_cseahvg8v7p0vs, t1012));
                                    } else {
                                        t1016 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1015)(t1013.env, ccx1014, NULL, t1012);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll965;
                                    }
                                    gm_l117 = t1016;
                                    goto gm_lb183;
                                }
gm_lb188:;
                                {
                                    uint8_t t1017 = GM_LD(uint8_t, (((uint8_t *)&F.l110) + 0));
                                    uint8_t t1018 = (uint8_t)(t1017 == ((uint8_t)14ULL));
                                    if (!t1018) {
                                        goto gm_lb189;
                                    }
                                    gm_tl874t2atnlh3 t1019 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l110) + 8));
                                    gm_l116 = t1019;
                                    gm_closure t1020 = gm_l3;
                                    gm_tl874t2atnlh3 t1021 = gm_l116;
                                    gm_closure t1022 = t1020;
                                    gm_node *ccx1023 = t1022.cx;
                                    void * t1024 = t1022.code;
                                    uint8_t t1025;
                                    if (GM_PTR_TAGGED(t1024)) {
                                        t1025 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1024))(GM_CONV(gm_cseahvg8v7p0vs, t1021));
                                    } else {
                                        t1025 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1024)(t1022.env, ccx1023, NULL, t1021);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll965;
                                    }
                                    gm_l117 = t1025;
                                    goto gm_lb183;
                                }
gm_lb189:;
                                {
                                    gm_l117 = ((uint8_t)1);
                                    goto gm_lb183;
                                }
gm_lb190:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 248, 17);
                            }
gm_lb183:;
                            uint8_t t1026 = gm_l117;
                            if (t1026) {
                                void * t1027 = (void *)((uint8_t *)&F.l107);
                                gm_b0_1 t1028 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t1027, &(*(gm_tkl42p4l412kq *)((uint8_t *)&F.l110)));
                                if (gm_unw.kind) {
                                    goto gm_ll965;
                                }
                            }
                            goto gm_lb181;
                        }
gm_lb182:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 247, 5);
                    }
gm_lb181:;
                }
gm_lb180:;
                uint64_t t1029 = gm_l109;
                uint64_t t1030 = (uint64_t)((uint64_t)t1029 + (uint64_t)((uint64_t)1ULL));
                gm_l109 = t1030;
            }
        }
        goto gm_ls1031;
gm_ll965:;
        if (gm_unw.frame == &F.h && gm_unw.label == 19) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb178; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb180; }
        }
        goto gm_lad;
gm_ls1031:;
gm_lb178:;
    }
    {
        void * t1032 = gm_l0;
        memmove((((uint8_t *)t1032) + 208), ((uint8_t *)&F.l107), 40);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_run_checks_c17ks6r_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_run_checks_c17ks6r F;
    void * gm_l0; /* c */
    void * gm_l2; /* s */
    gm_closure gm_l3; /* file_ok */
    uint64_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* i */
    uint32_t gm_l11; /* f */
    uint64_t gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    uint64_t gm_l14; /* i */
    uint32_t gm_l15; /* f */
    void * gm_l16; /* body */
    uint32_t gm_l18; /* outer */
    gm_tf5srh4mp4b3i gm_l19; /* me */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint32_t gm_l22; /* callee */
    uint32_t gm_l23; /* g */
    uint64_t gm_l24; /* d */
    uint64_t gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    uint64_t gm_l27; /* k */
    void * gm_l28; /* init */
    gm_b16_8 gm_l30; /* <tmp> */
    uint64_t gm_l31; /* <tmp> */
    uint32_t gm_l32; /* callee */
    uint64_t gm_l33; /* d */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    uint32_t gm_l36; /* f */
    gm_t6j6smj7qoctu gm_l37; /* may */
    gm_b16_8 gm_l38; /* <tmp> */
    uint64_t gm_l39; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    uint64_t gm_l42; /* <tmp> */
    uint64_t gm_l43; /* i */
    void * gm_l44; /* d */
    uint32_t gm_l46; /* f */
    void * gm_l47; /* sum */
    void * gm_l48; /* sig */
    gm_b16_8 gm_l50; /* <tmp> */
    uint64_t gm_l51; /* <tmp> */
    gm_tf1bjg81u0glv gm_l52; /* x */
    gm_b16_8 gm_l53; /* name */
    uint8_t gm_l54; /* declared */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    uint64_t gm_l57; /* j */
    uint64_t gm_l59; /* t */
    uint64_t gm_l60; /* <tmp> */
    uint64_t gm_l61; /* <tmp> */
    uint64_t gm_l62; /* i */
    uint32_t gm_l63; /* f */
    gm_b16_8 gm_l65; /* <tmp> */
    uint64_t gm_l66; /* <tmp> */
    void * gm_l68; /* def */
    uint8_t gm_l69; /* own_params */
    gm_b16_8 gm_l70; /* <tmp> */
    uint64_t gm_l71; /* <tmp> */
    uint64_t gm_l72; /* j */
    uint32_t gm_l74; /* lid */
    uint8_t gm_l75; /* param */
    uint64_t gm_l76; /* writes */
    uint8_t gm_l77; /* mutated */
    void * gm_l78; /* u */
    uint64_t gm_l79; /* uses */
    uint32_t gm_l80; /* n */
    uint64_t gm_l81; /* <tmp> */
    uint64_t gm_l82; /* <tmp> */
    uint64_t gm_l83; /* i */
    void * gm_l84; /* d */
    gm_b16_8 gm_l85; /* name */
    gm_b16_8 gm_l86; /* what */
    uint8_t gm_l88; /* skip */
    gm_b16_8 gm_l89; /* <tmp> */
    uint64_t gm_l90; /* <tmp> */
    gm_b16_8 gm_l93; /* what */
    void * gm_l94; /* inner */
    gm_b16_8 gm_l96; /* <tmp> */
    uint64_t gm_l97; /* <tmp> */
    gm_tl874t2atnlh3 gm_l98; /* span */
    gm_b16_8 gm_l99; /* <tmp> */
    uint64_t gm_l100; /* <tmp> */
    gm_tl874t2atnlh3 gm_l101; /* span */
    gm_tl874t2atnlh3 gm_l102; /* arg */
    gm_b16_8 gm_l103; /* <tmp> */
    uint64_t gm_l104; /* <tmp> */
    gm_tl874t2atnlh3 gm_l105; /* span */
    gm_tl874t2atnlh3 gm_l106; /* qual */
    gm_b16_8 gm_l108; /* <tmp> */
    uint64_t gm_l109; /* <tmp> */
    gm_tl874t2atnlh3 gm_l111; /* span */
    gm_tl874t2atnlh3 gm_l112; /* span */
    gm_tl874t2atnlh3 gm_l113; /* span */
    gm_tl874t2atnlh3 gm_l114; /* span */
    gm_tl874t2atnlh3 gm_l115; /* span */
    gm_tl874t2atnlh3 gm_l116; /* span */
    uint8_t gm_l117; /* keep */
    GM_STACK_CHECK(&F, 8760u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    F.l1 = a1;
    gm_tpvb4j5d0u97f gm_l118;
    uint8_t gm_l119;
    uint8_t gm_l120;
    gm_t9805qtonbsag gm_l121;
    uint8_t gm_l122;
    gm_tpvb4j5d0u97f gm_l123;
    uint8_t gm_l124;
    uint8_t gm_l125;
    gm_tgsvmddj3e85e gm_l126;
    uint8_t gm_l127;
    uint8_t gm_l128;
    uint8_t gm_l129;
    uint8_t gm_l130;
    uint8_t gm_l131;
    uint8_t gm_l132;
    uint8_t gm_l133;
    gm_tv6kfc58ckdtk gm_l134;
    uint8_t gm_l135;
    uint8_t gm_l136;
    uint8_t gm_l137;
    void * gm_l138;
    gm_t9805qtonbsag gm_l139;
    gm_th2lqbo77pvsc gm_l140;
    uint8_t gm_l141;
    uint8_t gm_l142;
    uint8_t gm_l143;
    uint8_t gm_l144;
    uint8_t gm_l145;
    uint8_t gm_l146;
    uint8_t gm_l147;
    uint8_t gm_l148;
    uint8_t gm_l149;
    uint8_t gm_l150;
    {
        void * t192 = gm_l0;
        void * t193 = GM_LD(void *, ((uint8_t *)t192));
        gm_l2 = t193;
        gm_closure t194 = ((gm_closure){(void *)gm_f_file_ok_10cjeqm, (void *)&F.h, cx});
        gm_l3 = t194;
        gm_trqfvmjtt4sij t195;
        gm_f_list_fsi5en1_sso7d0d((void *)&t195, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t195;
        gm_l6 = ((uint64_t)0ULL);
        void * t196 = gm_l2;
        uint64_t t197 = GM_LD(uint64_t, ((((uint8_t *)t196) + 440) + 8));
        gm_l5 = t197;
        {
            for (;;) {
                uint64_t t199 = gm_l6;
                uint64_t t200 = gm_l5;
                uint8_t t201 = (t199 < t200);
                if (!t201) {
                    goto gm_lb1;
                }
                {
                    {
                        {
                            void * t202 = (void *)((uint8_t *)&F.l4);
                            gm_tf5srh4mp4b3i t203;
                            memset(&t203, 0, sizeof t203);
                            gm_b0_1 t204 = gm_f_push_s4q134v_sso7d0d((void *)NULL, cx, NULL, t202, t203);
                            if (gm_unw.kind) {
                                goto gm_ll198;
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 112, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t205 = gm_l6;
                uint64_t t206 = (uint64_t)((uint64_t)t205 + (uint64_t)((uint64_t)1ULL));
                gm_l6 = t206;
            }
        }
        goto gm_ls207;
gm_ll198:;
        if (gm_unw.frame == &F.h && gm_unw.label == 0) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb1; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb3; }
        }
        goto gm_lad;
gm_ls207:;
gm_lb1:;
        gm_l8 = ((uint64_t)0ULL);
        void * t208 = gm_l2;
        void * t209 = GM_LD(void *, ((uint8_t *)t208));
        uint64_t t210 = GM_LD(uint64_t, ((((uint8_t *)t209) + 240) + 8));
        gm_l7 = t210;
        {
            for (;;) {
                uint64_t t212 = gm_l8;
                uint64_t t213 = gm_l7;
                uint8_t t214 = (t212 < t213);
                if (!t214) {
                    goto gm_lb6;
                }
                {
                    {
                        {
                            uint64_t t215 = gm_l8;
                            gm_l9 = t215;
                            {
                                {
                                    {
                                        void * t216 = gm_l2;
                                        uint64_t t217 = gm_l9;
                                        gm_f_state_a5bnsjb_sso7d0d((void *)&gm_l118, (void *)NULL, cx, NULL, t216, t217);
                                        if (gm_unw.kind) {
                                            goto gm_ll211;
                                        }
                                    }
                                    uint8_t t218 = GM_LD(uint8_t, (((uint8_t *)&gm_l118) + 0));
                                    uint8_t t219 = (uint8_t)(t218 == ((uint8_t)2ULL));
                                    if (!t219) {
                                        goto gm_lb12;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l10), (((uint8_t *)&gm_l118) + 8), 112);
                                    }
                                    {
                                        {
                                            uint8_t t220 = GM_LD(uint8_t, (((uint8_t *)&F.l10) + 0));
                                            uint8_t t221 = (uint8_t)(t220 == ((uint8_t)6ULL));
                                            if (!t221) {
                                                goto gm_lb14;
                                            }
                                            uint32_t t222 = GM_LD(uint32_t, (((uint8_t *)&F.l10) + 8));
                                            gm_l11 = t222;
                                            void * t223 = GM_LD(void *, ((uint8_t *)&F.l4));
                                            uint64_t t224 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                            uint32_t t225 = gm_l11;
                                            if ((uintptr_t)t225 >= (uintptr_t)(t224)) gm_trap_index((uintptr_t)t225, t224, gm_srco9vbah234t6e, 116, 20);
                                            {
                                                {
                                                    uint8_t t226 = (uint8_t)(((((uint8_t *)t223) + (uintptr_t)t225 * 16))[8] != 0);
                                                    if (t226) {
                                                        goto gm_lb16;
                                                    }
                                                    gm_l119 = ((uint8_t)1);
                                                    goto gm_lb15;
                                                }
gm_lb16:;
                                                {
                                                    gm_l119 = ((uint8_t)0);
                                                    goto gm_lb15;
                                                }
gm_lb17:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 116, 20);
                                            }
gm_lb15:;
                                            uint8_t t227 = gm_l119;
                                            if (t227) {
                                                void * t228 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                uint32_t t230 = gm_l11;
                                                if ((uintptr_t)t230 >= (uintptr_t)(t229)) gm_trap_index((uintptr_t)t230, t229, gm_srco9vbah234t6e, 116, 41);
                                                uint64_t t231 = gm_l9;
                                                gm_tf5srh4mp4b3i t232;
                                                GM_ST(uint8_t, (uint8_t *)&t232 + 9, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t232 + 10, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t232 + 12, 0);
                                                GM_ST(uint64_t, ((uint8_t *)&t232), t231);
                                                ((uint8_t *)&t232)[8] = 1;
                                                GM_ST(gm_tf5srh4mp4b3i, (((uint8_t *)t228) + (uintptr_t)t230 * 16), t232);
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
                            goto gm_lb9;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 113, 5);
                    }
gm_lb9:;
                }
gm_lb8:;
                uint64_t t233 = gm_l8;
                uint64_t t234 = (uint64_t)((uint64_t)t233 + (uint64_t)((uint64_t)1ULL));
                gm_l8 = t234;
            }
        }
        goto gm_ls235;
gm_ll211:;
        if (gm_unw.frame == &F.h && gm_unw.label == 1) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb6; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb8; }
        }
        goto gm_lad;
gm_ls235:;
gm_lb6:;
    }
    {
        gm_l13 = ((uint64_t)0ULL);
        void * t236 = gm_l2;
        uint64_t t237 = GM_LD(uint64_t, ((((uint8_t *)t236) + 480) + 8));
        gm_l12 = t237;
        {
            for (;;) {
                uint64_t t239 = gm_l13;
                uint64_t t240 = gm_l12;
                uint8_t t241 = (t239 < t240);
                if (!t241) {
                    goto gm_lb18;
                }
                {
                    {
                        {
                            uint64_t t242 = gm_l13;
                            gm_l14 = t242;
                            uint64_t t243 = gm_l14;
                            if (!((uint64_t)(t243) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 122, 14);
                            uint32_t t244 = (uint32_t)t243;
                            gm_l15 = t244;
                            void * t245 = gm_l2;
                            void * t246 = GM_LD(void *, (((uint8_t *)t245) + 440));
                            uint64_t t247 = GM_LD(uint64_t, ((((uint8_t *)t245) + 440) + 8));
                            uint64_t t248 = gm_l14;
                            if ((uintptr_t)t248 >= (uintptr_t)(t247)) gm_trap_index((uintptr_t)t248, t247, gm_srco9vbah234t6e, 123, 12);
                            {
                                {
                                    uint8_t t249 = (uint8_t)((((((uint8_t *)t246) + (uintptr_t)t248 * 200) + 96))[24] != 0);
                                    if (t249) {
                                        goto gm_lb24;
                                    }
                                    gm_l120 = ((uint8_t)0);
                                    goto gm_lb23;
                                }
gm_lb24:;
                                {
                                    gm_l120 = ((uint8_t)1);
                                    goto gm_lb23;
                                }
gm_lb25:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 123, 12);
                            }
gm_lb23:;
                            uint8_t t250 = gm_l120;
                            if (t250) {
                                goto gm_lb20;
                            }
                            void * t251 = gm_l2;
                            void * t252 = GM_LD(void *, (((uint8_t *)t251) + 480));
                            uint64_t t253 = GM_LD(uint64_t, ((((uint8_t *)t251) + 480) + 8));
                            uint64_t t254 = gm_l14;
                            if ((uintptr_t)t254 >= (uintptr_t)(t253)) gm_trap_index((uintptr_t)t254, t253, gm_srco9vbah234t6e, 124, 17);
                            uint8_t t255 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t252) + (uintptr_t)t254 * 64) + 40)) != 0);
                            if (t255) {
                                void * t256 = GM_LD(void *, ((((uint8_t *)t252) + (uintptr_t)t254 * 64) + 40));
                                gm_l16 = t256;
                            } else {
                                goto gm_lb20;
                            }
                            gm_trqfvmjtt4sij t257;
                            gm_f_list_go2qg0b_sso7d0d((void *)&t257, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll238;
                            }
                            F.l17 = t257;
                            void * t258 = gm_l0;
                            uint32_t t259 = gm_l15;
                            void * t260 = gm_l16;
                            void * t261 = (void *)((uint8_t *)&F.l17);
                            gm_b0_1 t262 = gm_f_visit_unu9ms6_sso7d0d((void *)NULL, cx, NULL, t258, t259, t260, t261);
                            if (gm_unw.kind) {
                                goto gm_ll238;
                            }
                            void * t263 = gm_l2;
                            void * t264 = (void *)(((uint8_t *)t263) + 3440);
                            uint32_t t265 = gm_l15;
                            gm_t9805qtonbsag t266 = gm_f_get_q3uemcr(t264, t265);
                            gm_l121 = t266;
                            uint8_t t267 = (uint8_t)((((uint8_t *)&gm_l121))[4] != 0);
                            if (t267) {
                                uint32_t t268 = GM_LD(uint32_t, ((uint8_t *)&gm_l121));
                                gm_l18 = t268;
                            } else {
                                uint32_t t269 = gm_l15;
                                gm_l18 = t269;
                            }
                            void * t270 = GM_LD(void *, ((uint8_t *)&F.l4));
                            uint64_t t271 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                            uint32_t t272 = gm_l18;
                            if ((uintptr_t)t272 >= (uintptr_t)(t271)) gm_trap_index((uintptr_t)t272, t271, gm_srco9vbah234t6e, 128, 15);
                            gm_tf5srh4mp4b3i t273 = GM_LD(gm_tf5srh4mp4b3i, (((uint8_t *)t270) + (uintptr_t)t272 * 16));
                            gm_l19 = t273;
                            gm_b16_8 t274 = GM_LD(gm_b16_8, ((uint8_t *)&F.l17));
                            gm_l20 = t274;
                            gm_l21 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t276 = gm_l21;
                                    uint64_t t277 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                    uint8_t t278 = (t276 < t277);
                                    if (!t278) {
                                        goto gm_lb26;
                                    }
                                    {
                                        void * t279 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                        uint64_t t280 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                        uint64_t t281 = gm_l21;
                                        {
                                            {
                                                uint32_t t282 = GM_LD(uint32_t, (((uint8_t *)t279) + (uintptr_t)t281 * 4));
                                                gm_l22 = t282;
                                                void * t283 = gm_l2;
                                                uint32_t t284 = gm_l22;
                                                uint32_t t285 = gm_f_generic_of_1861hm9(t283, t284);
                                                gm_l23 = t285;
                                                {
                                                    {
                                                        void * t286 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                        uint64_t t287 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                        uint32_t t288 = gm_l23;
                                                        if ((uintptr_t)t288 >= (uintptr_t)(t287)) gm_trap_index((uintptr_t)t288, t287, gm_srco9vbah234t6e, 131, 21);
                                                        uint8_t t289 = (uint8_t)(((((uint8_t *)t286) + (uintptr_t)t288 * 16))[8] != 0);
                                                        if (!t289) {
                                                            goto gm_lb32;
                                                        }
                                                        uint64_t t290 = GM_LD(uint64_t, (((uint8_t *)t286) + (uintptr_t)t288 * 16));
                                                        gm_l24 = t290;
                                                        gm_tf5srh4mp4b3i t291 = gm_l19;
                                                        uint64_t t292 = gm_l24;
                                                        gm_tf5srh4mp4b3i t293;
                                                        GM_ST(uint8_t, (uint8_t *)&t293 + 9, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t293 + 10, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t293 + 12, 0);
                                                        GM_ST(uint64_t, ((uint8_t *)&t293), t292);
                                                        ((uint8_t *)&t293)[8] = 1;
                                                        uint8_t t294 = (!gm_eq7mri15hk78(((uint8_t *)&t291), ((uint8_t *)&t293)));
                                                        if (t294) {
                                                            void * t295 = gm_l0;
                                                            void * t296 = GM_LD(void *, (((uint8_t *)t295) + 72));
                                                            uint64_t t297 = GM_LD(uint64_t, ((((uint8_t *)t295) + 72) + 8));
                                                            uint64_t t298 = gm_l24;
                                                            if ((uintptr_t)t298 >= (uintptr_t)(t297)) gm_trap_index((uintptr_t)t298, t297, gm_srco9vbah234t6e, 132, 34);
                                                            GM_ST(uint8_t, (((uint8_t *)t296) + (uintptr_t)t298 * 1), ((uint8_t)1));
                                                        }
                                                        goto gm_lb31;
                                                    }
gm_lb32:;
                                                }
gm_lb31:;
                                                goto gm_lb29;
                                            }
gm_lb30:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 129, 9);
                                        }
gm_lb29:;
                                    }
gm_lb28:;
                                    uint64_t t299 = gm_l21;
                                    uint64_t t300 = (uint64_t)((uint64_t)t299 + (uint64_t)((uint64_t)1ULL));
                                    gm_l21 = t300;
                                }
                            }
gm_lb26:;
                            goto gm_lb21;
                        }
gm_lb22:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 121, 5);
                    }
gm_lb21:;
                }
gm_lb20:;
                uint64_t t301 = gm_l13;
                uint64_t t302 = (uint64_t)((uint64_t)t301 + (uint64_t)((uint64_t)1ULL));
                gm_l13 = t302;
            }
        }
        goto gm_ls303;
gm_ll238:;
        if (gm_unw.frame == &F.h && gm_unw.label == 2) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb18; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb20; }
        }
        goto gm_lad;
gm_ls303:;
gm_lb18:;
    }
    {
        gm_l26 = ((uint64_t)0ULL);
        void * t304 = gm_l2;
        uint64_t t305 = GM_LD(uint64_t, ((((uint8_t *)t304) + 2232) + 8));
        gm_l25 = t305;
        {
            for (;;) {
                uint64_t t307 = gm_l26;
                uint64_t t308 = gm_l25;
                uint8_t t309 = (t307 < t308);
                if (!t309) {
                    goto gm_lb33;
                }
                {
                    {
                        {
                            uint64_t t310 = gm_l26;
                            gm_l27 = t310;
                            void * t311 = gm_l2;
                            void * t312 = GM_LD(void *, (((uint8_t *)t311) + 2232));
                            uint64_t t313 = GM_LD(uint64_t, ((((uint8_t *)t311) + 2232) + 8));
                            uint64_t t314 = gm_l27;
                            if ((uintptr_t)t314 >= (uintptr_t)(t313)) gm_trap_index((uintptr_t)t314, t313, gm_srco9vbah234t6e, 137, 17);
                            uint8_t t315 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t312) + (uintptr_t)t314 * 88) + 64)) != 0);
                            if (t315) {
                                void * t316 = GM_LD(void *, ((((uint8_t *)t312) + (uintptr_t)t314 * 88) + 64));
                                gm_l28 = t316;
                            } else {
                                goto gm_lb35;
                            }
                            gm_trqfvmjtt4sij t317;
                            gm_f_list_go2qg0b_sso7d0d((void *)&t317, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_ll306;
                            }
                            F.l29 = t317;
                            void * t318 = gm_l0;
                            void * t319 = gm_l28;
                            void * t320 = (void *)((uint8_t *)&F.l29);
                            gm_b0_1 t321 = gm_f_visit_unu9ms6_sso7d0d((void *)NULL, cx, NULL, t318, ((uint32_t)4294967295ULL), t319, t320);
                            if (gm_unw.kind) {
                                goto gm_ll306;
                            }
                            gm_b16_8 t322 = GM_LD(gm_b16_8, ((uint8_t *)&F.l29));
                            gm_l30 = t322;
                            gm_l31 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t324 = gm_l31;
                                    uint64_t t325 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                    uint8_t t326 = (t324 < t325);
                                    if (!t326) {
                                        goto gm_lb38;
                                    }
                                    {
                                        void * t327 = GM_LD(void *, ((uint8_t *)&gm_l30));
                                        uint64_t t328 = GM_LD(uint64_t, (((uint8_t *)&gm_l30) + 8));
                                        uint64_t t329 = gm_l31;
                                        {
                                            {
                                                uint32_t t330 = GM_LD(uint32_t, (((uint8_t *)t327) + (uintptr_t)t329 * 4));
                                                gm_l32 = t330;
                                                {
                                                    {
                                                        void * t331 = GM_LD(void *, ((uint8_t *)&F.l4));
                                                        uint64_t t332 = GM_LD(uint64_t, (((uint8_t *)&F.l4) + 8));
                                                        void * t333 = gm_l2;
                                                        uint32_t t334 = gm_l32;
                                                        uint32_t t335 = gm_f_generic_of_1861hm9(t333, t334);
                                                        if ((uintptr_t)t335 >= (uintptr_t)(t332)) gm_trap_index((uintptr_t)t335, t332, gm_srco9vbah234t6e, 141, 21);
                                                        uint8_t t336 = (uint8_t)(((((uint8_t *)t331) + (uintptr_t)t335 * 16))[8] != 0);
                                                        if (!t336) {
                                                            goto gm_lb44;
                                                        }
                                                        uint64_t t337 = GM_LD(uint64_t, (((uint8_t *)t331) + (uintptr_t)t335 * 16));
                                                        gm_l33 = t337;
                                                        void * t338 = gm_l0;
                                                        void * t339 = GM_LD(void *, (((uint8_t *)t338) + 72));
                                                        uint64_t t340 = GM_LD(uint64_t, ((((uint8_t *)t338) + 72) + 8));
                                                        uint64_t t341 = gm_l33;
                                                        if ((uintptr_t)t341 >= (uintptr_t)(t340)) gm_trap_index((uintptr_t)t341, t340, gm_srco9vbah234t6e, 141, 59);
                                                        GM_ST(uint8_t, (((uint8_t *)t339) + (uintptr_t)t341 * 1), ((uint8_t)1));
                                                        goto gm_lb43;
                                                    }
gm_lb44:;
                                                }
gm_lb43:;
                                                goto gm_lb41;
                                            }
gm_lb42:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 140, 9);
                                        }
gm_lb41:;
                                    }
gm_lb40:;
                                    uint64_t t342 = gm_l31;
                                    uint64_t t343 = (uint64_t)((uint64_t)t342 + (uint64_t)((uint64_t)1ULL));
                                    gm_l31 = t343;
                                }
                            }
gm_lb38:;
                            goto gm_lb36;
                        }
gm_lb37:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 136, 5);
                    }
gm_lb36:;
                }
gm_lb35:;
                uint64_t t344 = gm_l26;
                uint64_t t345 = (uint64_t)((uint64_t)t344 + (uint64_t)((uint64_t)1ULL));
                gm_l26 = t345;
            }
        }
        goto gm_ls346;
gm_ll306:;
        if (gm_unw.frame == &F.h && gm_unw.label == 4) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb33; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb35; }
        }
        goto gm_lad;
gm_ls346:;
gm_lb33:;
    }
    {
        void * t347 = gm_l2;
        gm_b16_8 t348 = GM_LD(gm_b16_8, (((uint8_t *)t347) + 1016));
        gm_l34 = t348;
        gm_l35 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t350 = gm_l35;
                uint64_t t351 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                uint8_t t352 = (t350 < t351);
                if (!t352) {
                    goto gm_lb45;
                }
                {
                    void * t353 = GM_LD(void *, ((uint8_t *)&gm_l34));
                    uint64_t t354 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                    uint64_t t355 = gm_l35;
                    {
                        {
                            uint32_t t356 = GM_LD(uint32_t, (((uint8_t *)t353) + (uintptr_t)t355 * 4));
                            gm_l36 = t356;
                            void * t357 = gm_l0;
                            void * t358 = GM_LD(void *, (((uint8_t *)t357) + 112));
                            uint64_t t359 = GM_LD(uint64_t, ((((uint8_t *)t357) + 112) + 8));
                            uint32_t t360 = gm_l36;
                            if ((uintptr_t)t360 >= (uintptr_t)(t359)) gm_trap_index((uintptr_t)t360, t359, gm_srco9vbah234t6e, 144, 29);
                            GM_ST(uint8_t, (((uint8_t *)t358) + (uintptr_t)t360 * 1), ((uint8_t)1));
                            goto gm_lb48;
                        }
gm_lb49:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 144, 5);
                    }
gm_lb48:;
                }
gm_lb47:;
                uint64_t t361 = gm_l35;
                uint64_t t362 = (uint64_t)((uint64_t)t361 + (uint64_t)((uint64_t)1ULL));
                gm_l35 = t362;
            }
        }
gm_lb45:;
        void * t363 = gm_l2;
        gm_f_possible_dead_values_u67hk8d_sso7d0d((void *)&gm_l37, (void *)NULL, cx, NULL, t363);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t364 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l37));
        gm_l38 = t364;
        gm_l39 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t366 = gm_l39;
                uint64_t t367 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                uint8_t t368 = (t366 < t367);
                if (!t368) {
                    goto gm_lb50;
                }
                {
                    void * t369 = GM_LD(void *, ((uint8_t *)&gm_l38));
                    uint64_t t370 = GM_LD(uint64_t, (((uint8_t *)&gm_l38) + 8));
                    uint64_t t371 = gm_l39;
                    {
                        {
                            memmove(((uint8_t *)&F.l40), (((uint8_t *)t369) + (uintptr_t)t371 * 80), 80);
                            gm_closure t372 = gm_l3;
                            gm_tl874t2atnlh3 t373 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l40));
                            gm_closure t374 = t372;
                            gm_node *ccx375 = t374.cx;
                            void * t376 = t374.code;
                            uint8_t t377;
                            if (GM_PTR_TAGGED(t376)) {
                                t377 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t376))(GM_CONV(gm_cseahvg8v7p0vs, t373));
                            } else {
                                t377 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t376)(t374.env, ccx375, NULL, t373);
                            }
                            if (gm_unw.kind) {
                                goto gm_ll365;
                            }
                            if (t377) {
                                void * t378 = gm_l0;
                                void * t379 = (void *)(((uint8_t *)t378) + 208);
                                gm_tl874t2atnlh3 t380 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l40));
                                gm_b16_8 t381 = GM_LD(gm_b16_8, (((uint8_t *)&F.l40) + 16));
                                gm_b16_8 t382 = GM_LD(gm_b16_8, (((uint8_t *)&F.l40) + 32));
                                gm_b16_8 t383 = GM_LD(gm_b16_8, (((uint8_t *)&F.l40) + 48));
                                gm_tl874t2atnlh3 t384 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l40) + 64));
                                uint8_t t385 = GM_LD(uint8_t, (((uint8_t *)&F.l40) + 76));
                                gm_ttdo9s41hoeoa t386;
                                GM_ST(uint32_t, (uint8_t *)&t386 + 12, 0);
                                GM_ST(uint8_t, (uint8_t *)&t386 + 77, 0);
                                GM_ST(uint16_t, (uint8_t *)&t386 + 78, 0);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t386 + 0), t380);
                                GM_ST(gm_b16_8, ((uint8_t *)&t386 + 16), t381);
                                GM_ST(gm_b16_8, ((uint8_t *)&t386 + 32), t382);
                                GM_ST(gm_b16_8, ((uint8_t *)&t386 + 48), t383);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t386 + 64), t384);
                                GM_ST(uint8_t, ((uint8_t *)&t386 + 76), t385);
                                gm_tkl42p4l412kq t387;
                                GM_ST(uint8_t, (uint8_t *)&t387 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t387 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t387 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t387 + 0), ((uint8_t)9ULL));
                                GM_ST(gm_ttdo9s41hoeoa, ((uint8_t *)&t387 + 8), t386);
                                gm_b0_1 t388 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t379, &t387);
                                if (gm_unw.kind) {
                                    goto gm_ll365;
                                }
                            }
                            goto gm_lb53;
                        }
gm_lb54:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 147, 5);
                    }
gm_lb53:;
                }
gm_lb52:;
                uint64_t t389 = gm_l39;
                uint64_t t390 = (uint64_t)((uint64_t)t389 + (uint64_t)((uint64_t)1ULL));
                gm_l39 = t390;
            }
        }
        goto gm_ls391;
gm_ll365:;
        if (gm_unw.frame == &F.h && gm_unw.label == 7) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb50; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb52; }
        }
        goto gm_lad;
gm_ls391:;
gm_lb50:;
    }
    {
        gm_l42 = ((uint64_t)0ULL);
        void * t392 = gm_l2;
        void * t393 = GM_LD(void *, ((uint8_t *)t392));
        uint64_t t394 = GM_LD(uint64_t, ((((uint8_t *)t393) + 240) + 8));
        gm_l41 = t394;
        {
            for (;;) {
                uint64_t t396 = gm_l42;
                uint64_t t397 = gm_l41;
                uint8_t t398 = (t396 < t397);
                if (!t398) {
                    goto gm_lb55;
                }
                {
                    {
                        {
                            uint64_t t399 = gm_l42;
                            gm_l43 = t399;
                            void * t400 = gm_l2;
                            void * t401 = GM_LD(void *, ((uint8_t *)t400));
                            void * t402 = GM_LD(void *, (((uint8_t *)t401) + 240));
                            uint64_t t403 = GM_LD(uint64_t, ((((uint8_t *)t401) + 240) + 8));
                            uint64_t t404 = gm_l43;
                            if ((uintptr_t)t404 >= (uintptr_t)(t403)) gm_trap_index((uintptr_t)t404, t403, gm_srco9vbah234t6e, 151, 15);
                            void * t405 = (void *)(((uint8_t *)t402) + (uintptr_t)t404 * 216);
                            gm_l44 = t405;
                            void * t406 = gm_l44;
                            gm_t9qkh0rsooc8d t407 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t406) + 40) + 56));
                            uint8_t t408 = GM_LD(uint8_t, (((uint8_t *)&t407) + 0));
                            uint8_t t409 = (uint8_t)(!(t408 == ((uint8_t)2ULL)));
                            gm_t9qkh0rsooc8d t410;
                            GM_ST(uint8_t, ((uint8_t *)&t410 + 0), ((uint8_t)2ULL));
                            if (t409) {
                                gm_l122 = ((uint8_t)1);
                            } else {
                                gm_closure t411 = gm_l3;
                                void * t412 = gm_l44;
                                gm_tl874t2atnlh3 t413 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t412) + 16));
                                gm_closure t414 = t411;
                                gm_node *ccx415 = t414.cx;
                                void * t416 = t414.code;
                                uint8_t t417;
                                if (GM_PTR_TAGGED(t416)) {
                                    t417 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t416))(GM_CONV(gm_cseahvg8v7p0vs, t413));
                                } else {
                                    t417 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t416)(t414.env, ccx415, NULL, t413);
                                }
                                if (gm_unw.kind) {
                                    goto gm_ll395;
                                }
                                uint8_t t418 = (uint8_t)!t417;
                                gm_l122 = t418;
                            }
                            uint8_t t419 = gm_l122;
                            if (t419) {
                                goto gm_lb57;
                            }
                            {
                                {
                                    {
                                        void * t420 = gm_l2;
                                        uint64_t t421 = gm_l43;
                                        gm_f_state_a5bnsjb_sso7d0d((void *)&gm_l123, (void *)NULL, cx, NULL, t420, t421);
                                        if (gm_unw.kind) {
                                            goto gm_ll395;
                                        }
                                    }
                                    uint8_t t422 = GM_LD(uint8_t, (((uint8_t *)&gm_l123) + 0));
                                    uint8_t t423 = (uint8_t)(t422 == ((uint8_t)2ULL));
                                    if (!t423) {
                                        goto gm_lb61;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l45), (((uint8_t *)&gm_l123) + 8), 112);
                                    }
                                    {
                                        {
                                            uint8_t t424 = GM_LD(uint8_t, (((uint8_t *)&F.l45) + 0));
                                            uint8_t t425 = (uint8_t)(t424 == ((uint8_t)6ULL));
                                            if (!t425) {
                                                goto gm_lb63;
                                            }
                                            uint32_t t426 = GM_LD(uint32_t, (((uint8_t *)&F.l45) + 8));
                                            gm_l46 = t426;
                                            uint32_t t427 = gm_l46;
                                            uint64_t t428 = (uint64_t)t427;
                                            uint64_t t429 = GM_LD(uint64_t, ((((uint8_t *)&gm_l37) + 16) + 8));
                                            uint8_t t430 = (t428 >= t429);
                                            if (t430) {
                                                gm_l124 = ((uint8_t)1);
                                            } else {
                                                void * t431 = gm_l2;
                                                void * t432 = GM_LD(void *, (((uint8_t *)t431) + 440));
                                                uint64_t t433 = GM_LD(uint64_t, ((((uint8_t *)t431) + 440) + 8));
                                                uint32_t t434 = gm_l46;
                                                if ((uintptr_t)t434 >= (uintptr_t)(t433)) gm_trap_index((uintptr_t)t434, t433, gm_srco9vbah234t6e, 155, 40);
                                                {
                                                    {
                                                        uint8_t t435 = (uint8_t)((((((uint8_t *)t432) + (uintptr_t)t434 * 200) + 96))[24] != 0);
                                                        if (t435) {
                                                            goto gm_lb65;
                                                        }
                                                        gm_l125 = ((uint8_t)0);
                                                        goto gm_lb64;
                                                    }
gm_lb65:;
                                                    {
                                                        gm_l125 = ((uint8_t)1);
                                                        goto gm_lb64;
                                                    }
gm_lb66:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 155, 40);
                                                }
gm_lb64:;
                                                uint8_t t436 = gm_l125;
                                                gm_l124 = t436;
                                            }
                                            uint8_t t437 = gm_l124;
                                            if (t437) {
                                                goto gm_lb57;
                                            }
                                            void * t438 = GM_LD(void *, (((uint8_t *)&gm_l37) + 16));
                                            uint64_t t439 = GM_LD(uint64_t, ((((uint8_t *)&gm_l37) + 16) + 8));
                                            uint32_t t440 = gm_l46;
                                            if ((uintptr_t)t440 >= (uintptr_t)(t439)) gm_trap_index((uintptr_t)t440, t439, gm_srco9vbah234t6e, 156, 17);
                                            void * t441 = (void *)(((uint8_t *)t438) + (uintptr_t)t440 * 40);
                                            gm_l47 = t441;
                                            void * t442 = gm_l2;
                                            void * t443 = GM_LD(void *, (((uint8_t *)t442) + 440));
                                            uint64_t t444 = GM_LD(uint64_t, ((((uint8_t *)t442) + 440) + 8));
                                            uint32_t t445 = gm_l46;
                                            if ((uintptr_t)t445 >= (uintptr_t)(t444)) gm_trap_index((uintptr_t)t445, t444, gm_srco9vbah234t6e, 157, 17);
                                            void * t446 = (void *)(((uint8_t *)t443) + (uintptr_t)t445 * 200);
                                            gm_l48 = t446;
                                            gm_trqfvmjtt4sij t447;
                                            gm_f_list_epvducg_sso7d0d((void *)&t447, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_ll395;
                                            }
                                            F.l49 = t447;
                                            void * t448 = gm_l47;
                                            gm_b16_8 t449 = GM_LD(gm_b16_8, ((uint8_t *)t448));
                                            gm_l50 = t449;
                                            gm_l51 = ((uint64_t)0ULL);
                                            {
                                                for (;;) {
                                                    uint64_t t451 = gm_l51;
                                                    uint64_t t452 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                    uint8_t t453 = (t451 < t452);
                                                    if (!t453) {
                                                        goto gm_lb67;
                                                    }
                                                    {
                                                        void * t454 = GM_LD(void *, ((uint8_t *)&gm_l50));
                                                        uint64_t t455 = GM_LD(uint64_t, (((uint8_t *)&gm_l50) + 8));
                                                        uint64_t t456 = gm_l51;
                                                        {
                                                            {
                                                                memmove(((uint8_t *)&gm_l52), (((uint8_t *)t454) + (uintptr_t)t456 * 24), 24);
                                                                void * t457 = gm_l48;
                                                                uint64_t t458 = GM_LD(uint64_t, ((uint8_t *)&gm_l52));
                                                                gm_b16_8 t459 = gm_f_dv_param_name_71qd3qp(t457, t458);
                                                                gm_l53 = t459;
                                                                gm_b16_8 t460 = gm_l53;
                                                                gm_b16_8 t461 = GM_LD(gm_b16_8, ((uint8_t *)&F.l49));
                                                                uint8_t t462 = 0;
                                                                for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t461) + 8)); i++) if (gm_eq0iqiubfm7e(((uint8_t *)GM_LD(void *, ((uint8_t *)&t461))) + i * 16, ((uint8_t *)&t460))) { t462 = 1; break; }
                                                                uint8_t t463 = (uint8_t)(t462);
                                                                if (t463) {
                                                                    goto gm_lb69;
                                                                }
                                                                gm_l54 = ((uint8_t)0);
                                                                void * t464 = gm_l48;
                                                                gm_b16_8 t465 = GM_LD(gm_b16_8, (((uint8_t *)t464) + 40));
                                                                gm_b16_8 t466 = GM_LD(gm_b16_8, ((uint8_t *)&t465));
                                                                gm_l55 = t466;
                                                                gm_l56 = ((uint64_t)0ULL);
                                                                {
                                                                    for (;;) {
                                                                        uint64_t t468 = gm_l56;
                                                                        uint64_t t469 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                        uint8_t t470 = (t468 < t469);
                                                                        if (!t470) {
                                                                            goto gm_lb72;
                                                                        }
                                                                        {
                                                                            {
                                                                                uint64_t t471 = gm_l56;
                                                                                void * t472 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                                                                uint64_t t473 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                                                                uint64_t t474 = gm_l56;
                                                                                gm_t5v0c8ia6a5mo t475 = GM_LD(gm_t5v0c8ia6a5mo, (((uint8_t *)t472) + (uintptr_t)t474 * 56));
                                                                                GM_ST(uint64_t, ((uint8_t *)&gm_l126 + 0), t471);
                                                                                GM_ST(gm_t5v0c8ia6a5mo, ((uint8_t *)&gm_l126 + 8), t475);
                                                                            }
                                                                            {
                                                                                {
                                                                                    uint64_t t476 = GM_LD(uint64_t, ((uint8_t *)&gm_l126));
                                                                                    gm_l57 = t476;
                                                                                    memmove(((uint8_t *)&F.l58), (((uint8_t *)&gm_l126) + 8), 56);
                                                                                    {
                                                                                        {
                                                                                            gm_b16_8 t477 = GM_LD(gm_b16_8, ((uint8_t *)&F.l58));
                                                                                            gm_b16_8 t478 = gm_l53;
                                                                                            uint8_t t479 = (gm_eq0iqiubfm7e(((uint8_t *)&t477), ((uint8_t *)&t478)));
                                                                                            if (!t479) {
                                                                                                goto gm_lb78;
                                                                                            }
                                                                                            uint64_t t480 = gm_l57;
                                                                                            uint8_t t481 = (t480 < ((uint64_t)64ULL));
                                                                                            if (!t481) {
                                                                                                goto gm_lb78;
                                                                                            }
                                                                                            void * t482 = gm_l48;
                                                                                            uint64_t t483 = GM_LD(uint64_t, (((uint8_t *)t482) + 144));
                                                                                            uint64_t t484 = gm_l57;
                                                                                            uint32_t t485 = (uint32_t)t484;
                                                                                            unsigned __int128 n486 = (unsigned __int128)t485;
                                                                                            if (n486 >= 64) gm_trap_shift((uint64_t)n486, "u64", gm_srco9vbah234t6e, 164, 69);
                                                                                            uint64_t r487 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n486);
                                                                                            bool o488 = (uint64_t)(r487 >> (int)n486) != ((uint64_t)1ULL);
                                                                                            if (o488) gm_trap("integer overflow in `<<`", gm_srco9vbah234t6e, 164, 69);
                                                                                            uint64_t t489 = r487;
                                                                                            uint64_t t490 = (uint64_t)(t483 & t489);
                                                                                            uint8_t t491 = (!(t490 == ((uint64_t)0ULL)));
                                                                                            if (!t491) {
                                                                                                goto gm_lb78;
                                                                                            }
                                                                                            gm_l54 = ((uint8_t)1);
                                                                                            goto gm_lb77;
                                                                                        }
gm_lb78:;
                                                                                    }
gm_lb77:;
                                                                                    goto gm_lb75;
                                                                                }
gm_lb76:;
                                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 163, 13);
                                                                            }
gm_lb75:;
                                                                        }
gm_lb74:;
                                                                        uint64_t t492 = gm_l56;
                                                                        uint64_t t493 = (uint64_t)((uint64_t)t492 + (uint64_t)((uint64_t)1ULL));
                                                                        gm_l56 = t493;
                                                                    }
                                                                }
gm_lb72:;
                                                                uint8_t t494 = gm_l54;
                                                                uint8_t t495 = (uint8_t)!t494;
                                                                if (t495) {
                                                                    void * t496 = (void *)((uint8_t *)&F.l49);
                                                                    gm_b16_8 t497 = gm_l53;
                                                                    gm_b0_1 t498 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t496, t497);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_ll450;
                                                                    }
                                                                }
                                                                goto gm_lb70;
                                                            }
gm_lb71:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 159, 9);
                                                        }
gm_lb70:;
                                                    }
gm_lb69:;
                                                    uint64_t t499 = gm_l51;
                                                    uint64_t t500 = (uint64_t)((uint64_t)t499 + (uint64_t)((uint64_t)1ULL));
                                                    gm_l51 = t500;
                                                }
                                            }
                                            goto gm_ls501;
gm_ll450:;
                                            if (gm_unw.frame == &F.h && gm_unw.label == 9) {
                                                if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb67; }
                                                if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb69; }
                                            }
                                            goto gm_ll395;
gm_ls501:;
gm_lb67:;
                                            uint64_t t502 = GM_LD(uint64_t, (((uint8_t *)&F.l49) + 8));
                                            uint8_t t503 = (t502 > ((uint64_t)0ULL));
                                            if (t503) {
                                                void * t504 = gm_l0;
                                                void * t505 = (void *)(((uint8_t *)t504) + 208);
                                                void * t506 = gm_l44;
                                                gm_b16_8 t507 = GM_LD(gm_b16_8, ((uint8_t *)t506));
                                                void * t508 = gm_l44;
                                                gm_tl874t2atnlh3 t509 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t508) + 16));
                                                void * t510 = gm_l44;
                                                gm_tl874t2atnlh3 t511 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t510) + 40) + 4));
                                                gm_b16_8 t512 = GM_LD(gm_b16_8, ((uint8_t *)&F.l49));
                                                gm_b16_8 t513 = GM_LD(gm_b16_8, ((uint8_t *)&t512));
                                                gm_b16_8 t514;
                                                GM_ST(void *, (uint8_t *)&t514, (void *)(gm_sg5gdnrith2i6));
                                                GM_ST(uintptr_t, (uint8_t *)&t514 + 8, (uintptr_t)(2));
                                                gm_b16_8 t515 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t513, t514);
                                                if (gm_unw.kind) {
                                                    goto gm_ll395;
                                                }
                                                gm_b16_8 t516 = GM_LD(gm_b16_8, ((uint8_t *)&t515));
                                                gm_tt384v6n8ojib t517;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t517 + 0), t507);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t517 + 16), t509);
                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t517 + 28), t511);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t517 + 40), t516);
                                                gm_tkl42p4l412kq t518;
                                                GM_ST(uint8_t, (uint8_t *)&t518 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t518 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t518 + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t518 + 64, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t518 + 72, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t518 + 80, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t518 + 0), ((uint8_t)10ULL));
                                                GM_ST(gm_tt384v6n8ojib, ((uint8_t *)&t518 + 8), t517);
                                                gm_b0_1 t519 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t505, &t518);
                                                if (gm_unw.kind) {
                                                    goto gm_ll395;
                                                }
                                            }
                                            {
                                                {
                                                    void * t520 = gm_l47;
                                                    uint8_t t521 = (uint8_t)(((((uint8_t *)t520) + 16))[8] != 0);
                                                    if (!t521) {
                                                        goto gm_lb80;
                                                    }
                                                    uint64_t t522 = GM_LD(uint64_t, (((uint8_t *)t520) + 16));
                                                    gm_l59 = t522;
                                                    void * t523 = gm_l47;
                                                    uint8_t t524 = GM_LD(uint8_t, (((uint8_t *)t523) + 32));
                                                    uint8_t t525 = (uint8_t)!t524;
                                                    if (!t525) {
                                                        goto gm_lb80;
                                                    }
                                                    void * t526 = gm_l48;
                                                    {
                                                        {
                                                            uint8_t t527 = (uint8_t)(((((uint8_t *)t526) + 132))[4] != 0);
                                                            if (t527) {
                                                                goto gm_lb82;
                                                            }
                                                            gm_l127 = ((uint8_t)1);
                                                            goto gm_lb81;
                                                        }
gm_lb82:;
                                                        {
                                                            gm_l127 = ((uint8_t)0);
                                                            goto gm_lb81;
                                                        }
gm_lb83:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 169, 52);
                                                    }
gm_lb81:;
                                                    uint8_t t528 = gm_l127;
                                                    if (!t528) {
                                                        goto gm_lb80;
                                                    }
                                                    {
                                                        void * t529 = gm_l0;
                                                        void * t530 = (void *)(((uint8_t *)t529) + 208);
                                                        void * t531 = gm_l44;
                                                        gm_b16_8 t532 = GM_LD(gm_b16_8, ((uint8_t *)t531));
                                                        void * t533 = gm_l44;
                                                        gm_tl874t2atnlh3 t534 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t533) + 16));
                                                        void * t535 = gm_l44;
                                                        gm_tl874t2atnlh3 t536 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t535) + 40) + 4));
                                                        void * t537 = gm_l48;
                                                        uint64_t t538 = gm_l59;
                                                        gm_b16_8 t539 = gm_f_dv_param_name_71qd3qp(t537, t538);
                                                        gm_tt384v6n8ojib t540;
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t540 + 0), t532);
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t540 + 16), t534);
                                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t540 + 28), t536);
                                                        GM_ST(gm_b16_8, ((uint8_t *)&t540 + 40), t539);
                                                        gm_tkl42p4l412kq t541;
                                                        GM_ST(uint8_t, (uint8_t *)&t541 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t541 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t541 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t541 + 64, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t541 + 72, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t541 + 80, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t541 + 0), ((uint8_t)11ULL));
                                                        GM_ST(gm_tt384v6n8ojib, ((uint8_t *)&t541 + 8), t540);
                                                        gm_b0_1 t542 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t530, &t541);
                                                        if (gm_unw.kind) {
                                                            goto gm_ll395;
                                                        }
                                                    }
                                                    goto gm_lb79;
                                                }
gm_lb80:;
                                            }
gm_lb79:;
                                            goto gm_lb62;
                                        }
gm_lb63:;
                                        goto gm_lb57;
                                    }
gm_lb62:;
                                    goto gm_lb60;
                                }
gm_lb61:;
                                goto gm_lb57;
                            }
gm_lb60:;
                            goto gm_lb58;
                        }
gm_lb59:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 150, 5);
                    }
gm_lb58:;
                }
gm_lb57:;
                uint64_t t543 = gm_l42;
                uint64_t t544 = (uint64_t)((uint64_t)t543 + (uint64_t)((uint64_t)1ULL));
                gm_l42 = t544;
            }
        }
        goto gm_ls545;
gm_ll395:;
        if (gm_unw.frame == &F.h && gm_unw.label == 8) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb55; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb57; }
        }
        goto gm_lad;
gm_ls545:;
gm_lb55:;
    }
    {
        gm_l61 = ((uint64_t)0ULL);
        void * t546 = gm_l2;
        uint64_t t547 = GM_LD(uint64_t, ((((uint8_t *)t546) + 480) + 8));
        gm_l60 = t547;
        {
            for (;;) {
                {
                    uint64_t t549 = gm_l61;
                    uint64_t t550 = gm_l60;
                    uint8_t t551 = (t549 < t550);
                    if (!t551) {
                        goto gm_lb84;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t552 = gm_l61;
                                        gm_l62 = t552;
                                        uint64_t t553 = gm_l62;
                                        if (!((uint64_t)(t553) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 175, 14);
                                        uint32_t t554 = (uint32_t)t553;
                                        gm_l63 = t554;
                                        void * t555 = gm_l2;
                                        void * t556 = GM_LD(void *, (((uint8_t *)t555) + 440));
                                        uint64_t t557 = GM_LD(uint64_t, ((((uint8_t *)t555) + 440) + 8));
                                        uint64_t t558 = gm_l62;
                                        if ((uintptr_t)t558 >= (uintptr_t)(t557)) gm_trap_index((uintptr_t)t558, t557, gm_srco9vbah234t6e, 176, 12);
                                        {
                                            {
                                                uint8_t t559 = (uint8_t)((((((uint8_t *)t556) + (uintptr_t)t558 * 200) + 96))[24] != 0);
                                                if (t559) {
                                                    goto gm_lb90;
                                                }
                                                gm_l130 = ((uint8_t)0);
                                                goto gm_lb89;
                                            }
gm_lb90:;
                                            {
                                                gm_l130 = ((uint8_t)1);
                                                goto gm_lb89;
                                            }
gm_lb91:;
                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 176, 12);
                                        }
gm_lb89:;
                                        uint8_t t560 = gm_l130;
                                        if (t560) {
                                            gm_l129 = ((uint8_t)1);
                                        } else {
                                            void * t561 = gm_l2;
                                            void * t562 = GM_LD(void *, (((uint8_t *)t561) + 480));
                                            uint64_t t563 = GM_LD(uint64_t, ((((uint8_t *)t561) + 480) + 8));
                                            uint64_t t564 = gm_l62;
                                            if ((uintptr_t)t564 >= (uintptr_t)(t563)) gm_trap_index((uintptr_t)t564, t563, gm_srco9vbah234t6e, 176, 45);
                                            {
                                                {
                                                    uint8_t t565 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t562) + (uintptr_t)t564 * 64) + 40)) != 0);
                                                    if (t565) {
                                                        goto gm_lb93;
                                                    }
                                                    gm_l131 = ((uint8_t)1);
                                                    goto gm_lb92;
                                                }
gm_lb93:;
                                                {
                                                    gm_l131 = ((uint8_t)0);
                                                    goto gm_lb92;
                                                }
gm_lb94:;
                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 176, 45);
                                            }
gm_lb92:;
                                            uint8_t t566 = gm_l131;
                                            gm_l129 = t566;
                                        }
                                        uint8_t t567 = gm_l129;
                                        if (t567) {
                                            gm_l128 = ((uint8_t)1);
                                        } else {
                                            gm_closure t568 = gm_l3;
                                            void * t569 = gm_l2;
                                            void * t570 = GM_LD(void *, (((uint8_t *)t569) + 440));
                                            uint64_t t571 = GM_LD(uint64_t, ((((uint8_t *)t569) + 440) + 8));
                                            uint64_t t572 = gm_l62;
                                            if ((uintptr_t)t572 >= (uintptr_t)(t571)) gm_trap_index((uintptr_t)t572, t571, gm_srco9vbah234t6e, 176, 83);
                                            gm_tl874t2atnlh3 t573 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t570) + (uintptr_t)t572 * 200) + 16));
                                            gm_closure t574 = t568;
                                            gm_node *ccx575 = t574.cx;
                                            void * t576 = t574.code;
                                            uint8_t t577;
                                            if (GM_PTR_TAGGED(t576)) {
                                                t577 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t576))(GM_CONV(gm_cseahvg8v7p0vs, t573));
                                            } else {
                                                t577 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t576)(t574.env, ccx575, NULL, t573);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll548;
                                            }
                                            uint8_t t578 = (uint8_t)!t577;
                                            gm_l128 = t578;
                                        }
                                        uint8_t t579 = gm_l128;
                                        if (t579) {
                                            goto gm_lb86;
                                        }
                                        void * t580 = gm_l2;
                                        uint64_t t581 = gm_l62;
                                        gm_f_possible_dangling_addres_d403vr0_sso7d0d((void *)&F.l64, (void *)NULL, cx, NULL, t580, t581);
                                        if (gm_unw.kind) {
                                            goto gm_ll548;
                                        }
                                        gm_b16_8 t582 = GM_LD(gm_b16_8, ((uint8_t *)&F.l64));
                                        gm_l65 = t582;
                                        gm_l66 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t584 = gm_l66;
                                                uint64_t t585 = GM_LD(uint64_t, (((uint8_t *)&gm_l65) + 8));
                                                uint8_t t586 = (t584 < t585);
                                                if (!t586) {
                                                    goto gm_lb95;
                                                }
                                                {
                                                    void * t587 = GM_LD(void *, ((uint8_t *)&gm_l65));
                                                    uint64_t t588 = GM_LD(uint64_t, (((uint8_t *)&gm_l65) + 8));
                                                    uint64_t t589 = gm_l66;
                                                    {
                                                        {
                                                            memmove(((uint8_t *)&F.l67), (((uint8_t *)t587) + (uintptr_t)t589 * 72), 72);
                                                            uint8_t t590 = GM_LD(uint8_t, (((uint8_t *)&F.l67) + 64));
                                                            uint8_t t591 = (uint8_t)!t590;
                                                            if (t591) {
                                                                void * t592 = gm_l0;
                                                                void * t593 = (void *)(((uint8_t *)t592) + 208);
                                                                gm_tl874t2atnlh3 t594 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&F.l67));
                                                                gm_b16_8 t595 = GM_LD(gm_b16_8, (((uint8_t *)&F.l67) + 16));
                                                                gm_tl874t2atnlh3 t596 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l67) + 32));
                                                                gm_b16_8 t597 = GM_LD(gm_b16_8, (((uint8_t *)&F.l67) + 48));
                                                                gm_tllos8achgacq t598;
                                                                GM_ST(uint32_t, (uint8_t *)&t598 + 12, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t598 + 44, 0);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t598 + 0), t594);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t598 + 16), t595);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t598 + 32), t596);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t598 + 48), t597);
                                                                gm_tkl42p4l412kq t599;
                                                                GM_ST(uint8_t, (uint8_t *)&t599 + 1, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&t599 + 2, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&t599 + 4, 0);
                                                                GM_ST(uint64_t, (uint8_t *)&t599 + 72, 0);
                                                                GM_ST(uint64_t, (uint8_t *)&t599 + 80, 0);
                                                                GM_ST(uint8_t, ((uint8_t *)&t599 + 0), ((uint8_t)7ULL));
                                                                GM_ST(gm_tllos8achgacq, ((uint8_t *)&t599 + 8), t598);
                                                                gm_b0_1 t600 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t593, &t599);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll583;
                                                                }
                                                            }
                                                            goto gm_lb98;
                                                        }
gm_lb99:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 178, 9);
                                                    }
gm_lb98:;
                                                }
gm_lb97:;
                                                uint64_t t601 = gm_l66;
                                                uint64_t t602 = (uint64_t)((uint64_t)t601 + (uint64_t)((uint64_t)1ULL));
                                                gm_l66 = t602;
                                            }
                                        }
                                        goto gm_ls603;
gm_ll583:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 12) {
                                            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb95; }
                                            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb97; }
                                        }
                                        goto gm_ll548;
gm_ls603:;
gm_lb95:;
                                    }
                                    {
                                        void * t604 = gm_l2;
                                        uint64_t t605 = gm_l62;
                                        void * t606 = gm_l0;
                                        void * t607 = (void *)(((uint8_t *)t606) + 208);
                                        gm_b0_1 t608 = gm_f_mutated_copies_vc6lpss_sso7d0d((void *)NULL, cx, NULL, t604, t605, t607);
                                        if (gm_unw.kind) {
                                            goto gm_ll548;
                                        }
                                        void * t609 = gm_l2;
                                        void * t610 = GM_LD(void *, (((uint8_t *)t609) + 480));
                                        uint64_t t611 = GM_LD(uint64_t, ((((uint8_t *)t609) + 480) + 8));
                                        uint64_t t612 = gm_l62;
                                        if ((uintptr_t)t612 >= (uintptr_t)(t611)) gm_trap_index((uintptr_t)t612, t611, gm_srco9vbah234t6e, 182, 17);
                                        void * t613 = (void *)(((uint8_t *)t610) + (uintptr_t)t612 * 64);
                                        gm_l68 = t613;
                                        void * t614 = gm_l68;
                                        gm_t9qkh0rsooc8d t615 = GM_LD(gm_t9qkh0rsooc8d, ((uint8_t *)t614));
                                        uint8_t t616 = GM_LD(uint8_t, (((uint8_t *)&t615) + 0));
                                        uint8_t t617 = (uint8_t)((t616 == ((uint8_t)0ULL)));
                                        gm_t9qkh0rsooc8d t618;
                                        GM_ST(uint8_t, ((uint8_t *)&t618 + 0), ((uint8_t)0ULL));
                                        if (t617) {
                                            void * t619 = gm_l0;
                                            void * t620 = GM_LD(void *, (((uint8_t *)t619) + 112));
                                            uint64_t t621 = GM_LD(uint64_t, ((((uint8_t *)t619) + 112) + 8));
                                            uint64_t t622 = gm_l62;
                                            if ((uintptr_t)t622 >= (uintptr_t)(t621)) gm_trap_index((uintptr_t)t622, t621, gm_srco9vbah234t6e, 183, 50);
                                            uint8_t t623 = GM_LD(uint8_t, (((uint8_t *)t620) + (uintptr_t)t622 * 1));
                                            uint8_t t624 = (uint8_t)!t623;
                                            gm_l133 = t624;
                                        } else {
                                            gm_l133 = ((uint8_t)0);
                                        }
                                        uint8_t t625 = gm_l133;
                                        if (t625) {
                                            void * t626 = gm_l2;
                                            void * t627 = GM_LD(void *, (((uint8_t *)t626) + 440));
                                            uint64_t t628 = GM_LD(uint64_t, ((((uint8_t *)t626) + 440) + 8));
                                            uint64_t t629 = gm_l62;
                                            if ((uintptr_t)t629 >= (uintptr_t)(t628)) gm_trap_index((uintptr_t)t629, t628, gm_srco9vbah234t6e, 183, 68);
                                            gm_b16_8 t630 = GM_LD(gm_b16_8, (((uint8_t *)t627) + (uintptr_t)t629 * 200));
                                            gm_b16_8 t631;
                                            GM_ST(void *, (uint8_t *)&t631, (void *)(gm_sog4rksrmsqd2));
                                            GM_ST(uintptr_t, (uint8_t *)&t631 + 8, (uintptr_t)(4));
                                            uint8_t t632 = (!gm_eq0iqiubfm7e(((uint8_t *)&t630), ((uint8_t *)&t631)));
                                            gm_l132 = t632;
                                        } else {
                                            gm_l132 = ((uint8_t)0);
                                        }
                                        uint8_t t633 = gm_l132;
                                        gm_l69 = t633;
                                        void * t634 = gm_l68;
                                        gm_b16_8 t635 = GM_LD(gm_b16_8, (((uint8_t *)t634) + 24));
                                        gm_b16_8 t636 = GM_LD(gm_b16_8, ((uint8_t *)&t635));
                                        gm_l70 = t636;
                                        gm_l71 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t638 = gm_l71;
                                                uint64_t t639 = GM_LD(uint64_t, (((uint8_t *)&gm_l70) + 8));
                                                uint8_t t640 = (t638 < t639);
                                                if (!t640) {
                                                    goto gm_lb100;
                                                }
                                                {
                                                    {
                                                        uint64_t t641 = gm_l71;
                                                        void * t642 = GM_LD(void *, ((uint8_t *)&gm_l70));
                                                        uint64_t t643 = GM_LD(uint64_t, (((uint8_t *)&gm_l70) + 8));
                                                        uint64_t t644 = gm_l71;
                                                        gm_tmb01slovb6mb t645 = GM_LD(gm_tmb01slovb6mb, (((uint8_t *)t642) + (uintptr_t)t644 * 40));
                                                        GM_ST(uint64_t, ((uint8_t *)&gm_l134 + 0), t641);
                                                        GM_ST(gm_tmb01slovb6mb, ((uint8_t *)&gm_l134 + 8), t645);
                                                    }
                                                    {
                                                        {
                                                            uint64_t t646 = GM_LD(uint64_t, ((uint8_t *)&gm_l134));
                                                            gm_l72 = t646;
                                                            memmove(((uint8_t *)&F.l73), (((uint8_t *)&gm_l134) + 8), 40);
                                                            uint64_t t647 = gm_l72;
                                                            if (!((uint64_t)(t647) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_srco9vbah234t6e, 185, 20);
                                                            uint32_t t648 = (uint32_t)t647;
                                                            gm_l74 = t648;
                                                            gm_tl874t2atnlh3 t649 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l73) + 24));
                                                            gm_tl874t2atnlh3 t650 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                                            uint8_t t651 = (gm_eqff85ac10o3(((uint8_t *)&t649), ((uint8_t *)&t650)));
                                                            if (t651) {
                                                                gm_l137 = ((uint8_t)1);
                                                            } else {
                                                                gm_b16_8 t652 = GM_LD(gm_b16_8, ((uint8_t *)&F.l73));
                                                                gm_b16_8 t653;
                                                                GM_ST(void *, (uint8_t *)&t653, (void *)(gm_s1f440st4mnkp));
                                                                GM_ST(uintptr_t, (uint8_t *)&t653 + 8, (uintptr_t)(1));
                                                                uint8_t t654 = gm_f_starts_with_6vvt01e(t652, t653);
                                                                gm_l137 = t654;
                                                            }
                                                            uint8_t t655 = gm_l137;
                                                            if (t655) {
                                                                gm_l136 = ((uint8_t)1);
                                                            } else {
                                                                gm_b16_8 t656 = GM_LD(gm_b16_8, ((uint8_t *)&F.l73));
                                                                gm_b16_8 t657;
                                                                GM_ST(void *, (uint8_t *)&t657, (void *)(gm_sfdbfrv46lihd));
                                                                GM_ST(uintptr_t, (uint8_t *)&t657 + 8, (uintptr_t)(1));
                                                                uint8_t t658 = gm_f_starts_with_6vvt01e(t656, t657);
                                                                gm_l136 = t658;
                                                            }
                                                            uint8_t t659 = gm_l136;
                                                            if (t659) {
                                                                gm_l135 = ((uint8_t)1);
                                                            } else {
                                                                gm_closure t660 = gm_l3;
                                                                gm_tl874t2atnlh3 t661 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l73) + 24));
                                                                gm_closure t662 = t660;
                                                                gm_node *ccx663 = t662.cx;
                                                                void * t664 = t662.code;
                                                                uint8_t t665;
                                                                if (GM_PTR_TAGGED(t664)) {
                                                                    t665 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t664))(GM_CONV(gm_cseahvg8v7p0vs, t661));
                                                                } else {
                                                                    t665 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t664)(t662.env, ccx663, NULL, t661);
                                                                }
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll637;
                                                                }
                                                                uint8_t t666 = (uint8_t)!t665;
                                                                gm_l135 = t666;
                                                            }
                                                            uint8_t t667 = gm_l135;
                                                            if (t667) {
                                                                goto gm_lb102;
                                                            }
                                                            uint32_t t668 = gm_l74;
                                                            void * t669 = gm_l68;
                                                            gm_b16_8 t670 = GM_LD(gm_b16_8, (((uint8_t *)t669) + 8));
                                                            uint8_t t671 = 0;
                                                            for (uintptr_t i = 0; i < (uintptr_t)(GM_LD(uintptr_t, ((uint8_t *)&t670) + 8)); i++) if (gm_eq467d5cm1d5(((uint8_t *)GM_LD(void *, ((uint8_t *)&t670))) + i * 4, ((uint8_t *)&t668))) { t671 = 1; break; }
                                                            uint8_t t672 = (uint8_t)(t671);
                                                            gm_l75 = t672;
                                                            {
                                                                {
                                                                    uint8_t t673 = gm_l75;
                                                                    if (!t673) {
                                                                        goto gm_lb106;
                                                                    }
                                                                    uint8_t t674 = gm_l69;
                                                                    uint8_t t675 = (uint8_t)!t674;
                                                                    if (!t675) {
                                                                        goto gm_lb106;
                                                                    }
                                                                    goto gm_lb102;
                                                                }
gm_lb106:;
                                                            }
gm_lb105:;
                                                            {
                                                                {
                                                                    uint8_t t676 = gm_l75;
                                                                    uint8_t t677 = (uint8_t)!t676;
                                                                    if (!t677) {
                                                                        goto gm_lb108;
                                                                    }
                                                                    void * t678 = gm_l0;
                                                                    void * t679 = (void *)(((uint8_t *)t678) + 152);
                                                                    uint32_t t680 = gm_l63;
                                                                    uint32_t t681 = gm_l74;
                                                                    gm_tcc1rq4n1avb2 t682;
                                                                    GM_ST(uint32_t, ((uint8_t *)&t682 + 0), t680);
                                                                    GM_ST(uint32_t, ((uint8_t *)&t682 + 4), t681);
                                                                    uint8_t t683 = gm_f_contains_14ai471(t679, t682);
                                                                    uint8_t t684 = (uint8_t)!t683;
                                                                    if (!t684) {
                                                                        goto gm_lb108;
                                                                    }
                                                                    goto gm_lb102;
                                                                }
gm_lb108:;
                                                            }
gm_lb107:;
                                                            gm_l76 = ((uint64_t)0ULL);
                                                            gm_l77 = ((uint8_t)0);
                                                            {
                                                                {
                                                                    void * t685 = gm_l0;
                                                                    void * t686 = (void *)(((uint8_t *)t685) + 16);
                                                                    uint32_t t687 = gm_l63;
                                                                    uint32_t t688 = gm_l74;
                                                                    gm_tcc1rq4n1avb2 t689;
                                                                    GM_ST(uint32_t, ((uint8_t *)&t689 + 0), t687);
                                                                    GM_ST(uint32_t, ((uint8_t *)&t689 + 4), t688);
                                                                    void * t690 = gm_f_get_ptr_1a4voen(t686, t689);
                                                                    gm_l138 = t690;
                                                                    uint8_t t691 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l138)) != 0);
                                                                    if (!t691) {
                                                                        goto gm_lb110;
                                                                    }
                                                                    void * t692 = GM_LD(void *, ((uint8_t *)&gm_l138));
                                                                    gm_l78 = t692;
                                                                    void * t693 = gm_l78;
                                                                    uint64_t t694 = GM_LD(uint64_t, (((uint8_t *)t693) + 8));
                                                                    gm_l76 = t694;
                                                                    void * t695 = gm_l78;
                                                                    uint8_t t696 = GM_LD(uint8_t, (((uint8_t *)t695) + 40));
                                                                    gm_l77 = t696;
                                                                    goto gm_lb109;
                                                                }
gm_lb110:;
                                                            }
gm_lb109:;
                                                            gm_l79 = ((uint64_t)0ULL);
                                                            {
                                                                {
                                                                    void * t697 = gm_l2;
                                                                    void * t698 = (void *)(((uint8_t *)t697) + 3384);
                                                                    gm_tl874t2atnlh3 t699 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l73) + 24));
                                                                    gm_t9805qtonbsag t700 = gm_f_get_rlnefnq(t698, GM_CONV(gm_cseahvg8v7p0vs, t699));
                                                                    gm_l139 = t700;
                                                                    uint8_t t701 = (uint8_t)((((uint8_t *)&gm_l139))[4] != 0);
                                                                    if (!t701) {
                                                                        goto gm_lb112;
                                                                    }
                                                                    uint32_t t702 = GM_LD(uint32_t, ((uint8_t *)&gm_l139));
                                                                    gm_l80 = t702;
                                                                    uint32_t t703 = gm_l80;
                                                                    uint64_t t704 = (uint64_t)t703;
                                                                    gm_l79 = t704;
                                                                    goto gm_lb111;
                                                                }
gm_lb112:;
                                                            }
gm_lb111:;
                                                            uint64_t t705 = gm_l79;
                                                            uint64_t t706 = gm_l76;
                                                            uint8_t t707 = ((t705 == t706));
                                                            if (t707) {
                                                                void * t708 = gm_l0;
                                                                void * t709 = (void *)(((uint8_t *)t708) + 208);
                                                                gm_b16_8 t710 = GM_LD(gm_b16_8, ((uint8_t *)&F.l73));
                                                                gm_tl874t2atnlh3 t711 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l73) + 24));
                                                                uint8_t t712 = gm_l75;
                                                                uint64_t t713 = gm_l76;
                                                                uint8_t t714 = (t713 > ((uint64_t)0ULL));
                                                                gm_tppdoi1slt2pr t715;
                                                                GM_ST(uint16_t, (uint8_t *)&t715 + 30, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&t715 + 0), t710);
                                                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t715 + 16), t711);
                                                                GM_ST(uint8_t, ((uint8_t *)&t715 + 28), t712);
                                                                GM_ST(uint8_t, ((uint8_t *)&t715 + 29), t714);
                                                                gm_tkl42p4l412kq t716;
                                                                memset(&t716, 0, sizeof t716);
                                                                GM_ST(uint8_t, ((uint8_t *)&t716 + 0), ((uint8_t)0ULL));
                                                                GM_ST(gm_tppdoi1slt2pr, ((uint8_t *)&t716 + 8), t715);
                                                                gm_b0_1 t717 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t709, &t716);
                                                                if (gm_unw.kind) {
                                                                    goto gm_ll637;
                                                                }
                                                            } else {
                                                                {
                                                                    {
                                                                        uint8_t t718 = GM_LD(uint8_t, (((uint8_t *)&F.l73) + 20));
                                                                        if (!t718) {
                                                                            goto gm_lb114;
                                                                        }
                                                                        uint8_t t719 = gm_l75;
                                                                        uint8_t t720 = (uint8_t)!t719;
                                                                        if (!t720) {
                                                                            goto gm_lb114;
                                                                        }
                                                                        uint8_t t721 = gm_l77;
                                                                        uint8_t t722 = (uint8_t)!t721;
                                                                        if (!t722) {
                                                                            goto gm_lb114;
                                                                        }
                                                                        uint64_t t723 = gm_l76;
                                                                        uint8_t t724 = ((t723 == ((uint64_t)0ULL)));
                                                                        if (!t724) {
                                                                            goto gm_lb114;
                                                                        }
                                                                        {
                                                                            void * t725 = gm_l0;
                                                                            void * t726 = (void *)(((uint8_t *)t725) + 208);
                                                                            gm_b16_8 t727 = GM_LD(gm_b16_8, ((uint8_t *)&F.l73));
                                                                            gm_tl874t2atnlh3 t728 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l73) + 24));
                                                                            gm_t08olq97rscn3 t729;
                                                                            GM_ST(uint32_t, (uint8_t *)&t729 + 28, 0);
                                                                            GM_ST(gm_b16_8, ((uint8_t *)&t729 + 0), t727);
                                                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t729 + 16), t728);
                                                                            gm_tkl42p4l412kq t730;
                                                                            memset(&t730, 0, sizeof t730);
                                                                            GM_ST(uint8_t, ((uint8_t *)&t730 + 0), ((uint8_t)1ULL));
                                                                            GM_ST(gm_t08olq97rscn3, ((uint8_t *)&t730 + 8), t729);
                                                                            gm_b0_1 t731 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t726, &t730);
                                                                            if (gm_unw.kind) {
                                                                                goto gm_ll637;
                                                                            }
                                                                        }
                                                                        goto gm_lb113;
                                                                    }
gm_lb114:;
                                                                }
gm_lb113:;
                                                            }
                                                            goto gm_lb103;
                                                        }
gm_lb104:;
                                                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 184, 9);
                                                    }
gm_lb103:;
                                                }
gm_lb102:;
                                                uint64_t t732 = gm_l71;
                                                uint64_t t733 = (uint64_t)((uint64_t)t732 + (uint64_t)((uint64_t)1ULL));
                                                gm_l71 = t733;
                                            }
                                        }
                                        goto gm_ls734;
gm_ll637:;
                                        if (gm_unw.frame == &F.h && gm_unw.label == 13) {
                                            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb100; }
                                            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb102; }
                                        }
                                        goto gm_ll548;
gm_ls734:;
gm_lb100:;
                                    }
                                    {
                                        goto gm_lb87;
                                    }
                                }
gm_lb88:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 174, 5);
                            }
                        }
gm_lb87:;
                    }
gm_lb86:;
                }
                {
                    uint64_t t735 = gm_l61;
                    uint64_t t736 = (uint64_t)((uint64_t)t735 + (uint64_t)((uint64_t)1ULL));
                    gm_l61 = t736;
                }
            }
        }
        goto gm_ls737;
gm_ll548:;
        if (gm_unw.frame == &F.h && gm_unw.label == 11) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb84; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb86; }
        }
        goto gm_lad;
gm_ls737:;
gm_lb84:;
    }
    {
        gm_l82 = ((uint64_t)0ULL);
        void * t738 = gm_l2;
        void * t739 = GM_LD(void *, ((uint8_t *)t738));
        uint64_t t740 = GM_LD(uint64_t, ((((uint8_t *)t739) + 240) + 8));
        gm_l81 = t740;
        {
            for (;;) {
                {
                    uint64_t t742 = gm_l82;
                    uint64_t t743 = gm_l81;
                    uint8_t t744 = (t742 < t743);
                    if (!t744) {
                        goto gm_lb115;
                    }
                    {
                        {
                            {
                                {
                                    {
                                        uint64_t t745 = gm_l82;
                                        gm_l83 = t745;
                                        void * t746 = gm_l2;
                                        void * t747 = GM_LD(void *, ((uint8_t *)t746));
                                        void * t748 = GM_LD(void *, (((uint8_t *)t747) + 240));
                                        uint64_t t749 = GM_LD(uint64_t, ((((uint8_t *)t747) + 240) + 8));
                                        uint64_t t750 = gm_l83;
                                        if ((uintptr_t)t750 >= (uintptr_t)(t749)) gm_trap_index((uintptr_t)t750, t749, gm_srco9vbah234t6e, 207, 15);
                                        void * t751 = (void *)(((uint8_t *)t748) + (uintptr_t)t750 * 216);
                                        gm_l84 = t751;
                                        void * t752 = gm_l84;
                                        gm_b16_8 t753 = GM_LD(gm_b16_8, ((uint8_t *)t752));
                                        gm_l85 = t753;
                                        {
                                            {
                                                {
                                                    void * t754 = gm_l0;
                                                    uint64_t t755 = gm_l83;
                                                    gm_b16_8 t756 = F.l1;
                                                    gm_f_needless_pub_jqsnq13_sso7d0d((void *)&gm_l140, (void *)NULL, cx, NULL, t754, t755, t756);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll741;
                                                    }
                                                }
                                                uint8_t t757 = (uint8_t)((((uint8_t *)&gm_l140))[16] != 0);
                                                if (!t757) {
                                                    goto gm_lb121;
                                                }
                                                gm_b16_8 t758 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l140));
                                                gm_l86 = t758;
                                                {
                                                    void * t759 = gm_l0;
                                                    void * t760 = (void *)(((uint8_t *)t759) + 208);
                                                    void * t761 = gm_l84;
                                                    gm_b16_8 t762 = GM_LD(gm_b16_8, ((uint8_t *)t761));
                                                    void * t763 = gm_l84;
                                                    gm_tl874t2atnlh3 t764 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t763) + 16));
                                                    void * t765 = gm_l84;
                                                    gm_t9qkh0rsooc8d t766 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t765) + 40) + 56));
                                                    gm_b16_8 t767 = gm_l86;
                                                    gm_t26d2uc07m5o2 t768;
                                                    GM_ST(uint8_t, (uint8_t *)&t768 + 29, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t768 + 30, 0);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t768 + 0), t762);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t768 + 16), t764);
                                                    GM_ST(gm_t9qkh0rsooc8d, ((uint8_t *)&t768 + 28), t766);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t768 + 32), t767);
                                                    gm_tkl42p4l412kq t769;
                                                    memset(&t769, 0, sizeof t769);
                                                    GM_ST(uint8_t, ((uint8_t *)&t769 + 0), ((uint8_t)6ULL));
                                                    GM_ST(gm_t26d2uc07m5o2, ((uint8_t *)&t769 + 8), t768);
                                                    gm_b0_1 t770 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t760, &t769);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll741;
                                                    }
                                                }
                                                goto gm_lb120;
                                            }
gm_lb121:;
                                        }
gm_lb120:;
                                        void * t771 = gm_l84;
                                        gm_t9qkh0rsooc8d t772 = GM_LD(gm_t9qkh0rsooc8d, ((((uint8_t *)t771) + 40) + 56));
                                        uint8_t t773 = GM_LD(uint8_t, (((uint8_t *)&t772) + 0));
                                        uint8_t t774 = (uint8_t)((t773 == ((uint8_t)2ULL)));
                                        gm_t9qkh0rsooc8d t775;
                                        GM_ST(uint8_t, ((uint8_t *)&t775 + 0), ((uint8_t)2ULL));
                                        if (t774) {
                                            gm_l146 = ((uint8_t)1);
                                        } else {
                                            gm_b16_8 t776 = gm_l85;
                                            gm_b16_8 t777;
                                            GM_ST(void *, (uint8_t *)&t777, (void *)(gm_sog4rksrmsqd2));
                                            GM_ST(uintptr_t, (uint8_t *)&t777 + 8, (uintptr_t)(4));
                                            uint8_t t778 = (gm_eq0iqiubfm7e(((uint8_t *)&t776), ((uint8_t *)&t777)));
                                            gm_l146 = t778;
                                        }
                                        uint8_t t779 = gm_l146;
                                        if (t779) {
                                            gm_l145 = ((uint8_t)1);
                                        } else {
                                            gm_b16_8 t780 = gm_l85;
                                            gm_b16_8 t781;
                                            GM_ST(void *, (uint8_t *)&t781, (void *)(gm_sfdbfrv46lihd));
                                            GM_ST(uintptr_t, (uint8_t *)&t781 + 8, (uintptr_t)(1));
                                            uint8_t t782 = gm_f_starts_with_6vvt01e(t780, t781);
                                            gm_l145 = t782;
                                        }
                                        uint8_t t783 = gm_l145;
                                        if (t783) {
                                            gm_l144 = ((uint8_t)1);
                                        } else {
                                            void * t784 = gm_l2;
                                            void * t785 = GM_LD(void *, ((uint8_t *)t784));
                                            void * t786 = GM_LD(void *, (((uint8_t *)t785) + 200));
                                            uint64_t t787 = GM_LD(uint64_t, ((((uint8_t *)t785) + 200) + 8));
                                            void * t788 = gm_l84;
                                            uint64_t t789 = GM_LD(uint64_t, (((uint8_t *)t788) + 32));
                                            if ((uintptr_t)t789 >= (uintptr_t)(t787)) gm_trap_index((uintptr_t)t789, t787, gm_srco9vbah234t6e, 212, 80);
                                            uint8_t t790 = GM_LD(uint8_t, ((((uint8_t *)t786) + (uintptr_t)t789 * 184) + 112));
                                            gm_l144 = t790;
                                        }
                                    }
                                    {
                                        uint8_t t791 = gm_l144;
                                        if (t791) {
                                            gm_l143 = ((uint8_t)1);
                                        } else {
                                            gm_closure t792 = gm_l3;
                                            void * t793 = gm_l84;
                                            gm_tl874t2atnlh3 t794 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t793) + 16));
                                            gm_closure t795 = t792;
                                            gm_node *ccx796 = t795.cx;
                                            void * t797 = t795.code;
                                            uint8_t t798;
                                            if (GM_PTR_TAGGED(t797)) {
                                                t798 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t797))(GM_CONV(gm_cseahvg8v7p0vs, t794));
                                            } else {
                                                t798 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t797)(t795.env, ccx796, NULL, t794);
                                            }
                                            if (gm_unw.kind) {
                                                goto gm_ll741;
                                            }
                                            uint8_t t799 = (uint8_t)!t798;
                                            gm_l143 = t799;
                                        }
                                        uint8_t t800 = gm_l143;
                                        if (t800) {
                                            gm_l142 = ((uint8_t)1);
                                        } else {
                                            void * t801 = gm_l2;
                                            uint64_t t802 = gm_l83;
                                            uint8_t t803 = gm_f_is_decl_used_oldf2ja(t801, t802);
                                            gm_l142 = t803;
                                        }
                                        uint8_t t804 = gm_l142;
                                        if (t804) {
                                            gm_l141 = ((uint8_t)1);
                                        } else {
                                            void * t805 = gm_l0;
                                            void * t806 = GM_LD(void *, (((uint8_t *)t805) + 72));
                                            uint64_t t807 = GM_LD(uint64_t, ((((uint8_t *)t805) + 72) + 8));
                                            uint64_t t808 = gm_l83;
                                            if ((uintptr_t)t808 >= (uintptr_t)(t807)) gm_trap_index((uintptr_t)t808, t807, gm_srco9vbah234t6e, 212, 165);
                                            uint8_t t809 = GM_LD(uint8_t, (((uint8_t *)t806) + (uintptr_t)t808 * 1));
                                            gm_l141 = t809;
                                        }
                                        uint8_t t810 = gm_l141;
                                        if (t810) {
                                            goto gm_lb117;
                                        }
                                        {
                                            {
                                                {
                                                    void * t811 = gm_l84;
                                                    uint8_t t812 = GM_LD(uint8_t, (((((uint8_t *)t811) + 40) + 64) + 0));
                                                    uint8_t t813 = (uint8_t)(t812 == ((uint8_t)0ULL));
                                                    if (!t813) {
                                                        goto gm_lb123;
                                                    }
                                                    memmove(((uint8_t *)&F.l87), (((((uint8_t *)t811) + 40) + 64) + 8), 64);
                                                }
                                                gm_l88 = ((uint8_t)0);
                                                void * t814 = gm_l84;
                                                gm_b16_8 t815 = GM_LD(gm_b16_8, ((((uint8_t *)t814) + 40) + 40));
                                                gm_l89 = t815;
                                                gm_l90 = ((uint64_t)0ULL);
                                                {
                                                    for (;;) {
                                                        uint64_t t817 = gm_l90;
                                                        uint64_t t818 = GM_LD(uint64_t, (((uint8_t *)&gm_l89) + 8));
                                                        uint8_t t819 = (t817 < t818);
                                                        if (!t819) {
                                                            goto gm_lb124;
                                                        }
                                                        {
                                                            void * t820 = GM_LD(void *, ((uint8_t *)&gm_l89));
                                                            uint64_t t821 = GM_LD(uint64_t, (((uint8_t *)&gm_l89) + 8));
                                                            uint64_t t822 = gm_l90;
                                                            {
                                                                {
                                                                    {
                                                                        memmove(((uint8_t *)&F.l91), (((uint8_t *)t820) + (uintptr_t)t822 * 72), 72);
                                                                    }
                                                                    {
                                                                        gm_b16_8 t823 = GM_LD(gm_b16_8, ((uint8_t *)&F.l91));
                                                                        gm_b16_8 t824;
                                                                        GM_ST(void *, (uint8_t *)&t824, (void *)(gm_spe8t3e79vnal));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t824 + 8, (uintptr_t)(6));
                                                                        gm_b16_8 t825;
                                                                        GM_ST(void *, (uint8_t *)&t825, (void *)(gm_s1ft2nrvnhcbp));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t825 + 8, (uintptr_t)(9));
                                                                        gm_t6j6smj7qoctu t826;
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t826 + 0), t824);
                                                                        GM_ST(gm_b16_8, ((uint8_t *)&t826 + 16), t825);
                                                                        uint8_t t827 = 0;
                                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t826) + 0, ((uint8_t *)&t823))) t827 = 1;
                                                                        if (gm_eq0iqiubfm7e(((uint8_t *)&t826) + 16, ((uint8_t *)&t823))) t827 = 1;
                                                                        uint8_t t828 = (uint8_t)(t827);
                                                                        if (t828) {
                                                                            gm_l88 = ((uint8_t)1);
                                                                        }
                                                                    }
                                                                    goto gm_lb127;
                                                                }
gm_lb128:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 215, 9);
                                                            }
gm_lb127:;
                                                        }
gm_lb126:;
                                                        uint64_t t829 = gm_l90;
                                                        uint64_t t830 = (uint64_t)((uint64_t)t829 + (uint64_t)((uint64_t)1ULL));
                                                        gm_l90 = t830;
                                                    }
                                                }
gm_lb124:;
                                                uint8_t t831 = gm_l88;
                                                if (t831) {
                                                    goto gm_lb117;
                                                }
                                                {
                                                    void * t832 = gm_l2;
                                                    uint64_t t833 = gm_l83;
                                                    gm_f_state_a5bnsjb_sso7d0d((void *)&F.l92, (void *)NULL, cx, NULL, t832, t833);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll741;
                                                    }
                                                }
                                                {
                                                    {
                                                        uint8_t t834 = GM_LD(uint8_t, (((uint8_t *)&F.l92) + 0));
                                                        uint8_t t835 = (uint8_t)(t834 == ((uint8_t)2ULL));
                                                        if (!t835) {
                                                            goto gm_lb130;
                                                        }
                                                        gm_l147 = ((uint8_t)0);
                                                        goto gm_lb129;
                                                    }
gm_lb130:;
                                                    {
                                                        gm_l147 = ((uint8_t)1);
                                                        goto gm_lb129;
                                                    }
gm_lb131:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 220, 12);
                                                }
gm_lb129:;
                                                uint8_t t836 = gm_l147;
                                                if (t836) {
                                                    goto gm_lb117;
                                                }
                                                gm_b16_8 t837;
                                                GM_ST(void *, (uint8_t *)&t837, (void *)(gm_svklio0qebpog));
                                                GM_ST(uintptr_t, (uint8_t *)&t837 + 8, (uintptr_t)(8));
                                                gm_l93 = t837;
                                                void * t838 = GM_LD(void *, (((uint8_t *)&F.l87) + 40));
                                                {
                                                    {
                                                        uint8_t t839 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                        uint8_t t840 = (uint8_t)(t839 == ((uint8_t)35ULL));
                                                        if (!t840) {
                                                            goto gm_lb133;
                                                        }
                                                        gm_b16_8 t841;
                                                        GM_ST(void *, (uint8_t *)&t841, (void *)(gm_sq0dqiq83b924));
                                                        GM_ST(uintptr_t, (uint8_t *)&t841 + 8, (uintptr_t)(8));
                                                        gm_l93 = t841;
                                                        goto gm_lb132;
                                                    }
gm_lb133:;
                                                    {
                                                        uint8_t t842 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                        uint8_t t843 = (uint8_t)(t842 == ((uint8_t)37ULL));
                                                        if (!t843) {
                                                            goto gm_lb134;
                                                        }
                                                        gm_b16_8 t844;
                                                        GM_ST(void *, (uint8_t *)&t844, (void *)(gm_sg3kpa3h16no3));
                                                        GM_ST(uintptr_t, (uint8_t *)&t844 + 8, (uintptr_t)(6));
                                                        gm_l93 = t844;
                                                        goto gm_lb132;
                                                    }
gm_lb134:;
                                                    {
                                                        uint8_t t845 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                        uint8_t t846 = (uint8_t)(t845 == ((uint8_t)38ULL));
                                                        if (!t846) {
                                                            goto gm_lb135;
                                                        }
                                                        gm_b16_8 t847;
                                                        GM_ST(void *, (uint8_t *)&t847, (void *)(gm_sa0amdcmvej1l));
                                                        GM_ST(uintptr_t, (uint8_t *)&t847 + 8, (uintptr_t)(13));
                                                        gm_l93 = t847;
                                                        goto gm_lb132;
                                                    }
gm_lb135:;
                                                    {
                                                        {
                                                            {
                                                                uint8_t t848 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                                uint8_t t849 = (uint8_t)(t848 == ((uint8_t)31ULL));
                                                                if (!t849) {
                                                                    goto gm_lb138;
                                                                }
                                                                goto gm_lb137;
                                                            }
gm_lb138:;
                                                            {
                                                                uint8_t t850 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                                uint8_t t851 = (uint8_t)(t850 == ((uint8_t)32ULL));
                                                                if (!t851) {
                                                                    goto gm_lb139;
                                                                }
                                                                goto gm_lb137;
                                                            }
gm_lb139:;
                                                            goto gm_lb136;
                                                        }
gm_lb137:;
                                                        gm_b16_8 t852;
                                                        GM_ST(void *, (uint8_t *)&t852, (void *)(gm_s2737i1iq57nf));
                                                        GM_ST(uintptr_t, (uint8_t *)&t852 + 8, (uintptr_t)(4));
                                                        gm_l93 = t852;
                                                        goto gm_lb132;
                                                    }
gm_lb136:;
                                                    {
                                                        uint8_t t853 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                        uint8_t t854 = (uint8_t)(t853 == ((uint8_t)33ULL));
                                                        if (!t854) {
                                                            goto gm_lb140;
                                                        }
                                                        gm_b16_8 t855;
                                                        GM_ST(void *, (uint8_t *)&t855, (void *)(gm_svqdrhms9i231));
                                                        GM_ST(uintptr_t, (uint8_t *)&t855 + 8, (uintptr_t)(6));
                                                        gm_l93 = t855;
                                                        goto gm_lb132;
                                                    }
gm_lb140:;
                                                    {
                                                        uint8_t t856 = GM_LD(uint8_t, ((((uint8_t *)t838) + 8) + 0));
                                                        uint8_t t857 = (uint8_t)(t856 == ((uint8_t)34ULL));
                                                        if (!t857) {
                                                            goto gm_lb141;
                                                        }
                                                        void * t858 = GM_LD(void *, (((((uint8_t *)t838) + 8) + 8) + 16));
                                                        gm_l94 = t858;
                                                        void * t859 = gm_l94;
                                                        {
                                                            {
                                                                uint8_t t860 = GM_LD(uint8_t, ((((uint8_t *)t859) + 8) + 0));
                                                                uint8_t t861 = (uint8_t)(t860 == ((uint8_t)31ULL));
                                                                if (!t861) {
                                                                    goto gm_lb143;
                                                                }
                                                                gm_l149 = ((uint8_t)1);
                                                                goto gm_lb142;
                                                            }
gm_lb143:;
                                                            {
                                                                gm_l149 = ((uint8_t)0);
                                                                goto gm_lb142;
                                                            }
gm_lb144:;
                                                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 228, 41);
                                                        }
gm_lb142:;
                                                        uint8_t t862 = gm_l149;
                                                        if (t862) {
                                                            gm_l148 = ((uint8_t)1);
                                                        } else {
                                                            void * t863 = gm_l94;
                                                            {
                                                                {
                                                                    uint8_t t864 = GM_LD(uint8_t, ((((uint8_t *)t863) + 8) + 0));
                                                                    uint8_t t865 = (uint8_t)(t864 == ((uint8_t)32ULL));
                                                                    if (!t865) {
                                                                        goto gm_lb146;
                                                                    }
                                                                    gm_l150 = ((uint8_t)1);
                                                                    goto gm_lb145;
                                                                }
gm_lb146:;
                                                                {
                                                                    gm_l150 = ((uint8_t)0);
                                                                    goto gm_lb145;
                                                                }
gm_lb147:;
                                                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 228, 69);
                                                            }
gm_lb145:;
                                                            uint8_t t866 = gm_l150;
                                                            gm_l148 = t866;
                                                        }
                                                        uint8_t t867 = gm_l148;
                                                        if (!t867) {
                                                            goto gm_lb141;
                                                        }
                                                        gm_b16_8 t868;
                                                        GM_ST(void *, (uint8_t *)&t868, (void *)(gm_s2737i1iq57nf));
                                                        GM_ST(uintptr_t, (uint8_t *)&t868 + 8, (uintptr_t)(4));
                                                        gm_l93 = t868;
                                                        goto gm_lb132;
                                                    }
gm_lb141:;
                                                    {
                                                        {
                                                            {
                                                                uint8_t t869 = GM_LD(uint8_t, (((uint8_t *)&F.l92) + 0));
                                                                uint8_t t870 = (uint8_t)(t869 == ((uint8_t)2ULL));
                                                                if (!t870) {
                                                                    goto gm_lb150;
                                                                }
                                                                memmove(((uint8_t *)&F.l95), (((uint8_t *)&F.l92) + 8), 112);
                                                                {
                                                                    {
                                                                        {
                                                                            {
                                                                                uint8_t t871 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                                                                                uint8_t t872 = (uint8_t)(t871 == ((uint8_t)0ULL));
                                                                                if (!t872) {
                                                                                    goto gm_lb154;
                                                                                }
                                                                                goto gm_lb153;
                                                                            }
gm_lb154:;
                                                                            {
                                                                                uint8_t t873 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                                                                                uint8_t t874 = (uint8_t)(t873 == ((uint8_t)1ULL));
                                                                                if (!t874) {
                                                                                    goto gm_lb155;
                                                                                }
                                                                                goto gm_lb153;
                                                                            }
gm_lb155:;
                                                                            goto gm_lb152;
                                                                        }
gm_lb153:;
                                                                        gm_b16_8 t875;
                                                                        GM_ST(void *, (uint8_t *)&t875, (void *)(gm_skr6p9lfc5ftp));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t875 + 8, (uintptr_t)(10));
                                                                        gm_l93 = t875;
                                                                        goto gm_lb151;
                                                                    }
gm_lb152:;
                                                                    {
                                                                        {
                                                                            {
                                                                                uint8_t t876 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                                                                                uint8_t t877 = (uint8_t)(t876 == ((uint8_t)5ULL));
                                                                                if (!t877) {
                                                                                    goto gm_lb158;
                                                                                }
                                                                                goto gm_lb157;
                                                                            }
gm_lb158:;
                                                                            {
                                                                                uint8_t t878 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                                                                                uint8_t t879 = (uint8_t)(t878 == ((uint8_t)4ULL));
                                                                                if (!t879) {
                                                                                    goto gm_lb159;
                                                                                }
                                                                                goto gm_lb157;
                                                                            }
gm_lb159:;
                                                                            goto gm_lb156;
                                                                        }
gm_lb157:;
                                                                        gm_b16_8 t880;
                                                                        GM_ST(void *, (uint8_t *)&t880, (void *)(gm_svqdrhms9i231));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t880 + 8, (uintptr_t)(6));
                                                                        gm_l93 = t880;
                                                                        goto gm_lb151;
                                                                    }
gm_lb156:;
                                                                    {
                                                                        uint8_t t881 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                                                                        uint8_t t882 = (uint8_t)(t881 == ((uint8_t)11ULL));
                                                                        if (!t882) {
                                                                            goto gm_lb160;
                                                                        }
                                                                        gm_b16_8 t883;
                                                                        GM_ST(void *, (uint8_t *)&t883, (void *)(gm_sptnm8c6c52dr));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t883 + 8, (uintptr_t)(6));
                                                                        gm_l93 = t883;
                                                                        goto gm_lb151;
                                                                    }
gm_lb160:;
                                                                    {
                                                                        uint8_t t884 = GM_LD(uint8_t, (((uint8_t *)&F.l95) + 0));
                                                                        uint8_t t885 = (uint8_t)(t884 == ((uint8_t)10ULL));
                                                                        if (!t885) {
                                                                            goto gm_lb161;
                                                                        }
                                                                        gm_b16_8 t886;
                                                                        GM_ST(void *, (uint8_t *)&t886, (void *)(gm_sg3kpa3h16no3));
                                                                        GM_ST(uintptr_t, (uint8_t *)&t886 + 8, (uintptr_t)(6));
                                                                        gm_l93 = t886;
                                                                        goto gm_lb151;
                                                                    }
gm_lb161:;
                                                                    {
                                                                        goto gm_lb151;
                                                                    }
gm_lb162:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 231, 21);
                                                                }
gm_lb151:;
                                                                goto gm_lb149;
                                                            }
gm_lb150:;
                                                        }
gm_lb149:;
                                                        goto gm_lb132;
                                                    }
gm_lb148:;
                                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 222, 9);
                                                }
gm_lb132:;
                                                {
                                                    void * t887 = gm_l0;
                                                    void * t888 = (void *)(((uint8_t *)t887) + 208);
                                                    void * t889 = gm_l84;
                                                    gm_b16_8 t890 = GM_LD(gm_b16_8, ((uint8_t *)t889));
                                                    void * t891 = gm_l84;
                                                    gm_tl874t2atnlh3 t892 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t891) + 16));
                                                    void * t893 = gm_l84;
                                                    gm_tl874t2atnlh3 t894 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t893) + 40) + 4));
                                                    gm_b16_8 t895 = gm_l93;
                                                    gm_tt384v6n8ojib t896;
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t896 + 0), t890);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t896 + 16), t892);
                                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t896 + 28), t894);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&t896 + 40), t895);
                                                    gm_tkl42p4l412kq t897;
                                                    GM_ST(uint8_t, (uint8_t *)&t897 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t897 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t897 + 4, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t897 + 64, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t897 + 72, 0);
                                                    GM_ST(uint64_t, (uint8_t *)&t897 + 80, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t897 + 0), ((uint8_t)2ULL));
                                                    GM_ST(gm_tt384v6n8ojib, ((uint8_t *)&t897 + 8), t896);
                                                    gm_b0_1 t898 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t888, &t897);
                                                    if (gm_unw.kind) {
                                                        goto gm_ll741;
                                                    }
                                                }
                                                goto gm_lb122;
                                            }
gm_lb123:;
                                            goto gm_lb117;
                                        }
gm_lb122:;
                                    }
                                    {
                                        goto gm_lb118;
                                    }
                                }
gm_lb119:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 206, 5);
                            }
                        }
gm_lb118:;
                    }
gm_lb117:;
                }
                {
                    uint64_t t899 = gm_l82;
                    uint64_t t900 = (uint64_t)((uint64_t)t899 + (uint64_t)((uint64_t)1ULL));
                    gm_l82 = t900;
                }
            }
        }
        goto gm_ls901;
gm_ll741:;
        if (gm_unw.frame == &F.h && gm_unw.label == 14) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb115; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb117; }
        }
        goto gm_lad;
gm_ls901:;
gm_lb115:;
    }
    {
        void * t902 = gm_l2;
        gm_b16_8 t903 = GM_LD(gm_b16_8, (((uint8_t *)t902) + 3120));
        gm_l96 = t903;
        gm_l97 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t905 = gm_l97;
                uint64_t t906 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                uint8_t t907 = (t905 < t906);
                if (!t907) {
                    goto gm_lb163;
                }
                {
                    void * t908 = GM_LD(void *, ((uint8_t *)&gm_l96));
                    uint64_t t909 = GM_LD(uint64_t, (((uint8_t *)&gm_l96) + 8));
                    uint64_t t910 = gm_l97;
                    {
                        {
                            gm_tl874t2atnlh3 t911 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t908) + (uintptr_t)t910 * 12));
                            gm_l98 = t911;
                            void * t912 = gm_l0;
                            void * t913 = (void *)(((uint8_t *)t912) + 208);
                            gm_tl874t2atnlh3 t914 = gm_l98;
                            gm_tkl42p4l412kq t915;
                            memset(&t915, 0, sizeof t915);
                            GM_ST(uint8_t, ((uint8_t *)&t915 + 0), ((uint8_t)12ULL));
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t915 + 8), t914);
                            gm_b0_1 t916 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t913, &t915);
                            if (gm_unw.kind) {
                                goto gm_ll904;
                            }
                            goto gm_lb166;
                        }
gm_lb167:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 243, 5);
                    }
gm_lb166:;
                }
gm_lb165:;
                uint64_t t917 = gm_l97;
                uint64_t t918 = (uint64_t)((uint64_t)t917 + (uint64_t)((uint64_t)1ULL));
                gm_l97 = t918;
            }
        }
        goto gm_ls919;
gm_ll904:;
        if (gm_unw.frame == &F.h && gm_unw.label == 16) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb163; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb165; }
        }
        goto gm_lad;
gm_ls919:;
gm_lb163:;
        void * t920 = gm_l2;
        gm_b16_8 t921 = GM_LD(gm_b16_8, (((uint8_t *)t920) + 3160));
        gm_l99 = t921;
        gm_l100 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t923 = gm_l100;
                uint64_t t924 = GM_LD(uint64_t, (((uint8_t *)&gm_l99) + 8));
                uint8_t t925 = (t923 < t924);
                if (!t925) {
                    goto gm_lb168;
                }
                {
                    void * t926 = GM_LD(void *, ((uint8_t *)&gm_l99));
                    uint64_t t927 = GM_LD(uint64_t, (((uint8_t *)&gm_l99) + 8));
                    uint64_t t928 = gm_l100;
                    {
                        {
                            gm_tl874t2atnlh3 t929 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t926) + (uintptr_t)t928 * 24));
                            gm_l101 = t929;
                            gm_tl874t2atnlh3 t930 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t926) + (uintptr_t)t928 * 24) + 12));
                            gm_l102 = t930;
                            {
                                void * t931 = gm_l0;
                                void * t932 = (void *)(((uint8_t *)t931) + 208);
                                gm_tl874t2atnlh3 t933 = gm_l101;
                                gm_tl874t2atnlh3 t934 = gm_l102;
                                gm_t2p74ki8sl4an t935;
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t935 + 0), t933);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t935 + 12), t934);
                                gm_tkl42p4l412kq t936;
                                memset(&t936, 0, sizeof t936);
                                GM_ST(uint8_t, ((uint8_t *)&t936 + 0), ((uint8_t)13ULL));
                                GM_ST(gm_t2p74ki8sl4an, ((uint8_t *)&t936 + 8), t935);
                                gm_b0_1 t937 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t932, &t936);
                                if (gm_unw.kind) {
                                    goto gm_ll922;
                                }
                            }
                            goto gm_lb171;
                        }
gm_lb172:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 244, 5);
                    }
gm_lb171:;
                }
gm_lb170:;
                uint64_t t938 = gm_l100;
                uint64_t t939 = (uint64_t)((uint64_t)t938 + (uint64_t)((uint64_t)1ULL));
                gm_l100 = t939;
            }
        }
        goto gm_ls940;
gm_ll922:;
        if (gm_unw.frame == &F.h && gm_unw.label == 17) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb168; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb170; }
        }
        goto gm_lad;
gm_ls940:;
gm_lb168:;
        void * t941 = gm_l2;
        gm_b16_8 t942 = GM_LD(gm_b16_8, (((uint8_t *)t941) + 3200));
        gm_l103 = t942;
        gm_l104 = ((uint64_t)0ULL);
    }
    {
        {
            for (;;) {
                uint64_t t944 = gm_l104;
                uint64_t t945 = GM_LD(uint64_t, (((uint8_t *)&gm_l103) + 8));
                uint8_t t946 = (t944 < t945);
                if (!t946) {
                    goto gm_lb173;
                }
                {
                    void * t947 = GM_LD(void *, ((uint8_t *)&gm_l103));
                    uint64_t t948 = GM_LD(uint64_t, (((uint8_t *)&gm_l103) + 8));
                    uint64_t t949 = gm_l104;
                    {
                        {
                            gm_tl874t2atnlh3 t950 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t947) + (uintptr_t)t949 * 24));
                            gm_l105 = t950;
                            gm_tl874t2atnlh3 t951 = GM_LD(gm_tl874t2atnlh3, ((((uint8_t *)t947) + (uintptr_t)t949 * 24) + 12));
                            gm_l106 = t951;
                            {
                                void * t952 = gm_l0;
                                void * t953 = (void *)(((uint8_t *)t952) + 208);
                                gm_tl874t2atnlh3 t954 = gm_l105;
                                gm_tl874t2atnlh3 t955 = gm_l106;
                                gm_t2p74ki8sl4an t956;
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t956 + 0), t954);
                                GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t956 + 12), t955);
                                gm_tkl42p4l412kq t957;
                                memset(&t957, 0, sizeof t957);
                                GM_ST(uint8_t, ((uint8_t *)&t957 + 0), ((uint8_t)14ULL));
                                GM_ST(gm_t2p74ki8sl4an, ((uint8_t *)&t957 + 8), t956);
                                gm_b0_1 t958 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t953, &t957);
                                if (gm_unw.kind) {
                                    goto gm_ll943;
                                }
                            }
                            goto gm_lb176;
                        }
gm_lb177:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 245, 5);
                    }
gm_lb176:;
                }
gm_lb175:;
                uint64_t t959 = gm_l104;
                uint64_t t960 = (uint64_t)((uint64_t)t959 + (uint64_t)((uint64_t)1ULL));
                gm_l104 = t960;
            }
        }
        goto gm_ls961;
gm_ll943:;
        if (gm_unw.frame == &F.h && gm_unw.label == 18) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb173; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb175; }
        }
        goto gm_lad;
gm_ls961:;
gm_lb173:;
        gm_trqfvmjtt4sij t962;
        gm_f_list_1aqn740_sso7d0d((void *)&t962, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l107 = t962;
        void * t963 = gm_l0;
        gm_b16_8 t964 = GM_LD(gm_b16_8, (((uint8_t *)t963) + 208));
        gm_l108 = t964;
        gm_l109 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t966 = gm_l109;
                uint64_t t967 = GM_LD(uint64_t, (((uint8_t *)&gm_l108) + 8));
                uint8_t t968 = (t966 < t967);
                if (!t968) {
                    goto gm_lb178;
                }
                {
                    void * t969 = GM_LD(void *, ((uint8_t *)&gm_l108));
                    uint64_t t970 = GM_LD(uint64_t, (((uint8_t *)&gm_l108) + 8));
                    uint64_t t971 = gm_l109;
                    {
                        {
                            memmove(((uint8_t *)&F.l110), (((uint8_t *)t969) + (uintptr_t)t971 * 88), 88);
                            {
                                {
                                    uint8_t t972 = GM_LD(uint8_t, (((uint8_t *)&F.l110) + 0));
                                    uint8_t t973 = (uint8_t)(t972 == ((uint8_t)3ULL));
                                    if (!t973) {
                                        goto gm_lb184;
                                    }
                                    gm_tl874t2atnlh3 t974 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l110) + 8));
                                    gm_l111 = t974;
                                    gm_closure t975 = gm_l3;
                                    gm_tl874t2atnlh3 t976 = gm_l111;
                                    gm_closure t977 = t975;
                                    gm_node *ccx978 = t977.cx;
                                    void * t979 = t977.code;
                                    uint8_t t980;
                                    if (GM_PTR_TAGGED(t979)) {
                                        t980 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t979))(GM_CONV(gm_cseahvg8v7p0vs, t976));
                                    } else {
                                        t980 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t979)(t977.env, ccx978, NULL, t976);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll965;
                                    }
                                    gm_l117 = t980;
                                    goto gm_lb183;
                                }
gm_lb184:;
                                {
                                    uint8_t t981 = GM_LD(uint8_t, (((uint8_t *)&F.l110) + 0));
                                    uint8_t t982 = (uint8_t)(t981 == ((uint8_t)4ULL));
                                    if (!t982) {
                                        goto gm_lb185;
                                    }
                                    gm_tl874t2atnlh3 t983 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l110) + 8));
                                    gm_l112 = t983;
                                    gm_closure t984 = gm_l3;
                                    gm_tl874t2atnlh3 t985 = gm_l112;
                                    gm_closure t986 = t984;
                                    gm_node *ccx987 = t986.cx;
                                    void * t988 = t986.code;
                                    uint8_t t989;
                                    if (GM_PTR_TAGGED(t988)) {
                                        t989 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t988))(GM_CONV(gm_cseahvg8v7p0vs, t985));
                                    } else {
                                        t989 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t988)(t986.env, ccx987, NULL, t985);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll965;
                                    }
                                    gm_l117 = t989;
                                    goto gm_lb183;
                                }
gm_lb185:;
                                {
                                    uint8_t t990 = GM_LD(uint8_t, (((uint8_t *)&F.l110) + 0));
                                    uint8_t t991 = (uint8_t)(t990 == ((uint8_t)5ULL));
                                    if (!t991) {
                                        goto gm_lb186;
                                    }
                                    gm_tl874t2atnlh3 t992 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l110) + 8));
                                    gm_l113 = t992;
                                    gm_closure t993 = gm_l3;
                                    gm_tl874t2atnlh3 t994 = gm_l113;
                                    gm_closure t995 = t993;
                                    gm_node *ccx996 = t995.cx;
                                    void * t997 = t995.code;
                                    uint8_t t998;
                                    if (GM_PTR_TAGGED(t997)) {
                                        t998 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t997))(GM_CONV(gm_cseahvg8v7p0vs, t994));
                                    } else {
                                        t998 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t997)(t995.env, ccx996, NULL, t994);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll965;
                                    }
                                    gm_l117 = t998;
                                    goto gm_lb183;
                                }
gm_lb186:;
                                {
                                    uint8_t t999 = GM_LD(uint8_t, (((uint8_t *)&F.l110) + 0));
                                    uint8_t t1000 = (uint8_t)(t999 == ((uint8_t)12ULL));
                                    if (!t1000) {
                                        goto gm_lb187;
                                    }
                                    gm_tl874t2atnlh3 t1001 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l110) + 8));
                                    gm_l114 = t1001;
                                    gm_closure t1002 = gm_l3;
                                    gm_tl874t2atnlh3 t1003 = gm_l114;
                                    gm_closure t1004 = t1002;
                                    gm_node *ccx1005 = t1004.cx;
                                    void * t1006 = t1004.code;
                                    uint8_t t1007;
                                    if (GM_PTR_TAGGED(t1006)) {
                                        t1007 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1006))(GM_CONV(gm_cseahvg8v7p0vs, t1003));
                                    } else {
                                        t1007 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1006)(t1004.env, ccx1005, NULL, t1003);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll965;
                                    }
                                    gm_l117 = t1007;
                                    goto gm_lb183;
                                }
gm_lb187:;
                                {
                                    uint8_t t1008 = GM_LD(uint8_t, (((uint8_t *)&F.l110) + 0));
                                    uint8_t t1009 = (uint8_t)(t1008 == ((uint8_t)13ULL));
                                    if (!t1009) {
                                        goto gm_lb188;
                                    }
                                    gm_tl874t2atnlh3 t1010 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l110) + 8));
                                    gm_l115 = t1010;
                                    gm_closure t1011 = gm_l3;
                                    gm_tl874t2atnlh3 t1012 = gm_l115;
                                    gm_closure t1013 = t1011;
                                    gm_node *ccx1014 = t1013.cx;
                                    void * t1015 = t1013.code;
                                    uint8_t t1016;
                                    if (GM_PTR_TAGGED(t1015)) {
                                        t1016 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1015))(GM_CONV(gm_cseahvg8v7p0vs, t1012));
                                    } else {
                                        t1016 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1015)(t1013.env, ccx1014, NULL, t1012);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll965;
                                    }
                                    gm_l117 = t1016;
                                    goto gm_lb183;
                                }
gm_lb188:;
                                {
                                    uint8_t t1017 = GM_LD(uint8_t, (((uint8_t *)&F.l110) + 0));
                                    uint8_t t1018 = (uint8_t)(t1017 == ((uint8_t)14ULL));
                                    if (!t1018) {
                                        goto gm_lb189;
                                    }
                                    gm_tl874t2atnlh3 t1019 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)&F.l110) + 8));
                                    gm_l116 = t1019;
                                    gm_closure t1020 = gm_l3;
                                    gm_tl874t2atnlh3 t1021 = gm_l116;
                                    gm_closure t1022 = t1020;
                                    gm_node *ccx1023 = t1022.cx;
                                    void * t1024 = t1022.code;
                                    uint8_t t1025;
                                    if (GM_PTR_TAGGED(t1024)) {
                                        t1025 = ((uint8_t (*)(gm_cseahvg8v7p0vs))GM_PTR_UNTAG(t1024))(GM_CONV(gm_cseahvg8v7p0vs, t1021));
                                    } else {
                                        t1025 = ((uint8_t (*)(void *, gm_node *, gm_node *, gm_tl874t2atnlh3))t1024)(t1022.env, ccx1023, NULL, t1021);
                                    }
                                    if (gm_unw.kind) {
                                        goto gm_ll965;
                                    }
                                    gm_l117 = t1025;
                                    goto gm_lb183;
                                }
gm_lb189:;
                                {
                                    gm_l117 = ((uint8_t)1);
                                    goto gm_lb183;
                                }
gm_lb190:;
                                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 248, 17);
                            }
gm_lb183:;
                            uint8_t t1026 = gm_l117;
                            if (t1026) {
                                void * t1027 = (void *)((uint8_t *)&F.l107);
                                gm_b0_1 t1028 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t1027, &(*(gm_tkl42p4l412kq *)((uint8_t *)&F.l110)));
                                if (gm_unw.kind) {
                                    goto gm_ll965;
                                }
                            }
                            goto gm_lb181;
                        }
gm_lb182:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 247, 5);
                    }
gm_lb181:;
                }
gm_lb180:;
                uint64_t t1029 = gm_l109;
                uint64_t t1030 = (uint64_t)((uint64_t)t1029 + (uint64_t)((uint64_t)1ULL));
                gm_l109 = t1030;
            }
        }
        goto gm_ls1031;
gm_ll965:;
        if (gm_unw.frame == &F.h && gm_unw.label == 19) {
            if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb178; }
            if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb180; }
        }
        goto gm_lad;
gm_ls1031:;
gm_lb178:;
    }
    {
        void * t1032 = gm_l0;
        memmove((((uint8_t *)t1032) + 208), ((uint8_t *)&F.l107), 40);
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
inline __attribute__((aligned(4))) uint8_t gm_f_same_value_7pehjnc(void * a0, void * a1, void * a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_same_value_7pehjnc F;
    void * gm_l0; /* c */
    void * gm_l1; /* a */
    void * gm_l2; /* b */
    void * gm_l3; /* tys */
    gm_t88rcucg1b7uk gm_l4; /* t */
    uint8_t gm_l5; /* plain */
    GM_STACK_CHECK(&F, 225u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    void * t9 = gm_l0;
    void * t10 = GM_LD(void *, ((uint8_t *)t9));
    void * t11 = (void *)(((uint8_t *)t10) + 8);
    gm_l3 = t11;
    void * t12 = gm_l1;
    gm_t88rcucg1b7uk t13 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t12));
    gm_l4 = t13;
    void * t14 = gm_l3;
    gm_t88rcucg1b7uk t15 = gm_l4;
    uint8_t t16 = gm_f_is_integer_8d4f9ek(t14, GM_CONV(gm_csguankko4lmhd, t15));
    gm_l5 = t16;
    void * t17 = gm_l3;
    gm_t88rcucg1b7uk t18 = gm_l4;
    gm_f_kind_jcnt4hm((void *)&gm_l6, t17, GM_CONV(gm_csguankko4lmhd, t18));
    {
        {
            {
                {
                    uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t20 = (uint8_t)(t19 == ((uint8_t)4ULL));
                    if (!t20) {
                        goto gm_lb4;
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t22 = (uint8_t)(t21 == ((uint8_t)8ULL));
                    if (!t22) {
                        goto gm_lb5;
                    }
                    goto gm_lb3;
                }
gm_lb5:;
                {
                    uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l6) + 0));
                    uint8_t t24 = (uint8_t)(t23 == ((uint8_t)9ULL));
                    if (!t24) {
                        goto gm_lb6;
                    }
                    goto gm_lb3;
                }
gm_lb6:;
                goto gm_lb2;
            }
gm_lb3:;
            gm_l5 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 438, 5);
    }
gm_lb1:;
    uint8_t t25 = gm_l5;
    if (t25) {
        void * t26 = gm_l1;
        gm_tl874t2atnlh3 t27 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t26) + 72));
        void * t28 = gm_l2;
        gm_tl874t2atnlh3 t29 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t28) + 72));
        uint8_t t30 = (!gm_eqff85ac10o3(((uint8_t *)&t27), ((uint8_t *)&t29)));
        gm_l8 = t30;
    } else {
        gm_l8 = ((uint8_t)0);
    }
    uint8_t t31 = gm_l8;
    if (t31) {
        void * t32 = gm_l1;
        void * t33 = gm_l2;
        uint8_t t34 = gm_f_path_eq_l3qbb7v(t32, t33);
        gm_l7 = t34;
    } else {
        gm_l7 = ((uint8_t)0);
    }
    uint8_t t35 = gm_l7;
    F.ret = t35;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void * gm_f_use_of_q9agaul(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_use_of_q9agaul F;
    void * gm_l0; /* c */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    GM_STACK_CHECK(&F, 236u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    void * gm_l3;
    void * gm_l4;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 16);
    gm_tcc1rq4n1avb2 t7 = gm_l1;
    void * t8 = gm_f_get_ptr_1a4voen(t6, t7);
    gm_l3 = t8;
    {
        {
            uint8_t t9 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
            if (t9) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 319, 8);
    }
gm_lb1:;
    uint8_t t10 = gm_l2;
    if (t10) {
        void * t11 = gm_l0;
        void * t12 = (void *)(((uint8_t *)t11) + 16);
        gm_tcc1rq4n1avb2 t13 = gm_l1;
        gm_trqfvmjtt4sij t14;
        gm_f_list_7s4om10((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tqetrgo0q24b5 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t15 + 0), t14);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 40), ((uint8_t)0));
        gm_b0_1 t16 = gm_f_put_he2q4rq((void *)NULL, cx, NULL, t12, t13, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 16);
    gm_tcc1rq4n1avb2 t19 = gm_l1;
    void * t20 = gm_f_get_ptr_1a4voen(t18, t19);
    gm_l4 = t20;
    uint8_t t21 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (!t21) gm_trap("unwrap of null", gm_srco9vbah234t6e, 320, 5);
    void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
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
inline __attribute__((aligned(4))) void * gm_f_use_of_q9agaul_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_tcc1rq4n1avb2 a1) {
    struct gm_fr_use_of_q9agaul F;
    void * gm_l0; /* c */
    gm_tcc1rq4n1avb2 gm_l1; /* k */
    GM_STACK_CHECK(&F, 236u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l2;
    void * gm_l3;
    void * gm_l4;
    void * t5 = gm_l0;
    void * t6 = (void *)(((uint8_t *)t5) + 16);
    gm_tcc1rq4n1avb2 t7 = gm_l1;
    void * t8 = gm_f_get_ptr_1a4voen(t6, t7);
    gm_l3 = t8;
    {
        {
            uint8_t t9 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l3)) != 0);
            if (t9) {
                goto gm_lb2;
            }
            gm_l2 = ((uint8_t)1);
            goto gm_lb1;
        }
gm_lb2:;
        {
            gm_l2 = ((uint8_t)0);
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 319, 8);
    }
gm_lb1:;
    uint8_t t10 = gm_l2;
    if (t10) {
        void * t11 = gm_l0;
        void * t12 = (void *)(((uint8_t *)t11) + 16);
        gm_tcc1rq4n1avb2 t13 = gm_l1;
        gm_trqfvmjtt4sij t14;
        gm_f_list_7s4om10_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tqetrgo0q24b5 t15;
        GM_ST(uint8_t, (uint8_t *)&t15 + 41, 0);
        GM_ST(uint16_t, (uint8_t *)&t15 + 42, 0);
        GM_ST(uint32_t, (uint8_t *)&t15 + 44, 0);
        GM_ST(gm_trqfvmjtt4sij, ((uint8_t *)&t15 + 0), t14);
        GM_ST(uint8_t, ((uint8_t *)&t15 + 40), ((uint8_t)0));
        gm_b0_1 t16 = gm_f_put_he2q4rq_sso7d0d((void *)NULL, cx, NULL, t12, t13, &t15);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t17 = gm_l0;
    void * t18 = (void *)(((uint8_t *)t17) + 16);
    gm_tcc1rq4n1avb2 t19 = gm_l1;
    void * t20 = gm_f_get_ptr_1a4voen(t18, t19);
    gm_l4 = t20;
    uint8_t t21 = (uint8_t)(GM_LD(void *, ((uint8_t *)&gm_l4)) != 0);
    if (!t21) gm_trap("unwrap of null", gm_srco9vbah234t6e, 320, 5);
    void * t22 = GM_LD(void *, ((uint8_t *)&gm_l4));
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
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_unu9ms6(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3) {
    struct gm_fr_visit_unu9ms6 F;
    void * gm_l2; /* e */
    void * gm_l4; /* tys */
    void * gm_l5; /* p */
    uint8_t gm_l6; /* is_const */
    gm_tao63pk3r18v5 gm_l7; /* sl */
    uint8_t gm_l8; /* is_const */
    uint32_t gm_l10; /* g */
    uint32_t gm_l11; /* g */
    uint32_t gm_l12; /* g */
    void * gm_l13; /* b */
    gm_b16_8 gm_l14; /* arms */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_tbbqefuhv2r8h gm_l17; /* a */
    gm_trl2khmuphncd gm_l18; /* x */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    gm_tlr9dp305htm7 gm_l21; /* cp */
    void * gm_l22; /* pat */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    gm_tlr9dp305htm7 gm_l26; /* cp */
    void * gm_l27; /* pat */
    gm_t3dcoc7077t1q gm_l28; /* x */
    uint32_t gm_l29; /* l */
    void * gm_l30; /* lhs */
    void * gm_l31; /* rhs */
    uint8_t gm_l32; /* negated */
    gm_tqs5p4n2tq19v gm_l33; /* lb */
    gm_tqs5p4n2tq19v gm_l34; /* rb */
    uint8_t gm_l35; /* b */
    void * gm_l36; /* other */
    gm_ts6oqppjh0ba3 gm_l37; /* op */
    void * gm_l38; /* lhs */
    void * gm_l39; /* rhs */
    GM_STACK_CHECK(&F, 1955u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_tlehlk3mrhb8h gm_l41;
    gm_tlehlk3mrhb8h gm_l42;
    uint8_t gm_l43;
    uint8_t gm_l44;
    uint8_t gm_l45;
    {
        void * t60 = F.l0;
        void * t61 = GM_LD(void *, ((uint8_t *)t60));
        void * t62 = (void *)(((uint8_t *)t61) + 8);
        gm_l4 = t62;
        void * t63 = gm_l2;
        {
            {
                {
                    uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)24ULL));
                    if (!t65) {
                        goto gm_lb2;
                    }
                    void * t66 = GM_LD(void *, ((((uint8_t *)t63) + 8) + 8));
                    gm_l5 = t66;
                    {
                        {
                            void * t67 = gm_l4;
                            void * t68 = gm_l2;
                            gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t68));
                            gm_f_kind_jcnt4hm((void *)&gm_l41, t67, GM_CONV(gm_csguankko4lmhd, t69));
                            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)8ULL));
                            if (!t71) {
                                goto gm_lb4;
                            }
                            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 8));
                            gm_l6 = t72;
                            uint8_t t73 = gm_l6;
                            uint8_t t74 = (uint8_t)!t73;
                            if (t74) {
                                void * t75 = F.l0;
                                uint32_t t76 = F.l1;
                                void * t77 = gm_l5;
                                gm_b0_1 t78 = gm_f_mutate_oi1s4vs((void *)NULL, cx, NULL, t75, t76, t77);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)21ULL));
                    if (!t80) {
                        goto gm_lb5;
                    }
                    memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t63) + 8) + 8), 32);
                    {
                        {
                            void * t81 = gm_l4;
                            void * t82 = gm_l2;
                            gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t82));
                            gm_f_kind_jcnt4hm((void *)&gm_l42, t81, GM_CONV(gm_csguankko4lmhd, t83));
                            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                            uint8_t t85 = (uint8_t)(t84 == ((uint8_t)10ULL));
                            if (!t85) {
                                goto gm_lb7;
                            }
                            uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 8));
                            gm_l8 = t86;
                            uint8_t t87 = gm_l8;
                            uint8_t t88 = (uint8_t)!t87;
                            if (t88) {
                                void * t89 = F.l0;
                                uint32_t t90 = F.l1;
                                void * t91 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                gm_b0_1 t92 = gm_f_mutate_oi1s4vs((void *)NULL, cx, NULL, t89, t90, t91);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                    }
gm_lb6:;
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t94 = (uint8_t)(t93 == ((uint8_t)35ULL));
                    if (!t94) {
                        goto gm_lb8;
                    }
                    memmove(((uint8_t *)&F.l9), ((((uint8_t *)t63) + 8) + 8), 40);
                    {
                        {
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 0));
                            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)0ULL));
                            if (!t96) {
                                goto gm_lb10;
                            }
                            uint32_t t97 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 8));
                            gm_l10 = t97;
                            void * t98 = F.l3;
                            uint32_t t99 = gm_l10;
                            gm_b0_1 t100 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t98, t99);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                    }
gm_lb9:;
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    {
                        {
                            uint8_t t101 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)27ULL));
                            if (!t102) {
                                goto gm_lb13;
                            }
                            uint32_t t103 = GM_LD(uint32_t, ((((uint8_t *)t63) + 8) + 8));
                            gm_l11 = t103;
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            uint8_t t104 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                            uint8_t t105 = (uint8_t)(t104 == ((uint8_t)28ULL));
                            if (!t105) {
                                goto gm_lb14;
                            }
                            uint32_t t106 = GM_LD(uint32_t, ((((uint8_t *)t63) + 8) + 8));
                            gm_l11 = t106;
                            goto gm_lb12;
                        }
gm_lb14:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    void * t107 = F.l3;
                    uint32_t t108 = gm_l11;
                    gm_b0_1 t109 = gm_f_push_im9d4ro((void *)NULL, cx, NULL, t107, t108);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t110 = F.l0;
                    void * t111 = GM_LD(void *, (((uint8_t *)t110) + 112));
                    uint64_t t112 = GM_LD(uint64_t, ((((uint8_t *)t110) + 112) + 8));
                    void * t113 = F.l0;
                    void * t114 = GM_LD(void *, ((uint8_t *)t113));
                    uint32_t t115 = gm_l11;
                    uint32_t t116 = gm_f_generic_of_1861hm9(t114, t115);
                    if ((uintptr_t)t116 >= (uintptr_t)(t112)) gm_trap_index((uintptr_t)t116, t112, gm_srco9vbah234t6e, 337, 13);
                    GM_ST(uint8_t, (((uint8_t *)t111) + (uintptr_t)t116 * 1), ((uint8_t)1));
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t117 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t118 = (uint8_t)(t117 == ((uint8_t)47ULL));
                    if (!t118) {
                        goto gm_lb15;
                    }
                    void * t119 = GM_LD(void *, ((((uint8_t *)t63) + 8) + 8));
                    gm_l13 = t119;
                    void * t120 = F.l0;
                    uint32_t t121 = F.l1;
                    void * t122 = gm_l13;
                    gm_b16_8 t123 = GM_LD(gm_b16_8, ((uint8_t *)t122));
                    gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                    gm_b0_1 t125 = gm_f_block_stmts_c2nnk6m((void *)NULL, cx, NULL, t120, t121, t124);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t126 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t127 = (uint8_t)(t126 == ((uint8_t)45ULL));
                    if (!t127) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t128 = GM_LD(gm_b16_8, (((((uint8_t *)t63) + 8) + 8) + 8));
                    gm_l14 = t128;
                    gm_b16_8 t129 = gm_l14;
                    gm_l15 = t129;
                    gm_l16 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t131 = gm_l16;
                            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint8_t t133 = (t131 < t132);
                            if (!t133) {
                                goto gm_lb17;
                            }
                            {
                                void * t134 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t136 = gm_l16;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l17), (((uint8_t *)t134) + (uintptr_t)t136 * 24), 24);
                                        void * t137 = F.l0;
                                        uint32_t t138 = F.l1;
                                        void * t139 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                        gm_b0_1 t140 = gm_f_binds_busqeo0((void *)NULL, cx, NULL, t137, t138, t139);
                                        if (gm_unw.kind) {
                                            goto gm_ll130;
                                        }
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 341, 13);
                                }
gm_lb20:;
                            }
gm_lb19:;
                            uint64_t t141 = gm_l16;
                            uint64_t t142 = (uint64_t)((uint64_t)t141 + (uint64_t)((uint64_t)1ULL));
                            gm_l16 = t142;
                        }
                    }
                    goto gm_ls143;
gm_ll130:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb17; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb19; }
                    }
                    goto gm_lad;
gm_ls143:;
gm_lb17:;
                    goto gm_lb1;
                }
gm_lb16:;
            }
            {
                {
                    uint8_t t144 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t145 = (uint8_t)(t144 == ((uint8_t)48ULL));
                    if (!t145) {
                        goto gm_lb22;
                    }
                    memmove(((uint8_t *)&gm_l18), ((((uint8_t *)t63) + 8) + 8), 32);
                    gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                    gm_l19 = t146;
                    gm_l20 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t148 = gm_l20;
                            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                            uint8_t t150 = (t148 < t149);
                            if (!t150) {
                                goto gm_lb23;
                            }
                            {
                                void * t151 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                uint64_t t153 = gm_l20;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l21), (((uint8_t *)t151) + (uintptr_t)t153 * 24), 24);
                                        {
                                            {
                                                uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                uint8_t t155 = (uint8_t)(t154 == ((uint8_t)1ULL));
                                                if (!t155) {
                                                    goto gm_lb29;
                                                }
                                                void * t156 = GM_LD(void *, (((uint8_t *)&gm_l21) + 8));
                                                gm_l22 = t156;
                                                void * t157 = F.l0;
                                                uint32_t t158 = F.l1;
                                                void * t159 = gm_l22;
                                                gm_b0_1 t160 = gm_f_binds_busqeo0((void *)NULL, cx, NULL, t157, t158, t159);
                                                if (gm_unw.kind) {
                                                    goto gm_ll147;
                                                }
                                                goto gm_lb28;
                                            }
gm_lb29:;
                                        }
gm_lb28:;
                                        goto gm_lb26;
                                    }
gm_lb27:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 344, 13);
                                }
gm_lb26:;
                            }
gm_lb25:;
                            uint64_t t161 = gm_l20;
                            uint64_t t162 = (uint64_t)((uint64_t)t161 + (uint64_t)((uint64_t)1ULL));
                            gm_l20 = t162;
                        }
                    }
                    goto gm_ls163;
gm_ll147:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb23; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb25; }
                    }
                    goto gm_lad;
gm_ls163:;
gm_lb23:;
                    goto gm_lb1;
                }
gm_lb22:;
                {
                    uint8_t t164 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t165 = (uint8_t)(t164 == ((uint8_t)49ULL));
                    if (!t165) {
                        goto gm_lb30;
                    }
                    memmove(((uint8_t *)&F.l23), ((((uint8_t *)t63) + 8) + 8), 40);
                    gm_b16_8 t166 = GM_LD(gm_b16_8, (((uint8_t *)&F.l23) + 8));
                    gm_l24 = t166;
                    gm_l25 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t168 = gm_l25;
                            uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            uint8_t t170 = (t168 < t169);
                            if (!t170) {
                                goto gm_lb31;
                            }
                            {
                                void * t171 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                uint64_t t173 = gm_l25;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l26), (((uint8_t *)t171) + (uintptr_t)t173 * 24), 24);
                                        {
                                            {
                                                uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                uint8_t t175 = (uint8_t)(t174 == ((uint8_t)1ULL));
                                                if (!t175) {
                                                    goto gm_lb37;
                                                }
                                                void * t176 = GM_LD(void *, (((uint8_t *)&gm_l26) + 8));
                                                gm_l27 = t176;
                                                void * t177 = F.l0;
                                                uint32_t t178 = F.l1;
                                                void * t179 = gm_l27;
                                                gm_b0_1 t180 = gm_f_binds_busqeo0((void *)NULL, cx, NULL, t177, t178, t179);
                                                if (gm_unw.kind) {
                                                    goto gm_ll167;
                                                }
                                                goto gm_lb36;
                                            }
gm_lb37:;
                                        }
gm_lb36:;
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 349, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t181 = gm_l25;
                            uint64_t t182 = (uint64_t)((uint64_t)t181 + (uint64_t)((uint64_t)1ULL));
                            gm_l25 = t182;
                        }
                    }
                    goto gm_ls183;
gm_ll167:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb31; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb33; }
                    }
                    goto gm_lad;
gm_ls183:;
gm_lb31:;
                    goto gm_lb1;
                }
gm_lb30:;
            }
            {
                {
                    uint8_t t184 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t185 = (uint8_t)(t184 == ((uint8_t)42ULL));
                    if (!t185) {
                        goto gm_lb38;
                    }
                    memmove(((uint8_t *)&gm_l28), ((((uint8_t *)t63) + 8) + 8), 24);
                    {
                        {
                            uint8_t t186 = (uint8_t)(((((uint8_t *)&gm_l28) + 8))[4] != 0);
                            if (!t186) {
                                goto gm_lb40;
                            }
                            uint32_t t187 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                            gm_l29 = t187;
                            void * t188 = F.l0;
                            void * t189 = (void *)(((uint8_t *)t188) + 152);
                            uint32_t t190 = F.l1;
                            uint32_t t191 = gm_l29;
                            gm_tcc1rq4n1avb2 t192;
                            GM_ST(uint32_t, ((uint8_t *)&t192 + 0), t190);
                            GM_ST(uint32_t, ((uint8_t *)&t192 + 4), t191);
                            gm_b0_1 t193 = gm_f_put_3g1tdpr((void *)NULL, cx, NULL, t189, t192, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb39;
                        }
gm_lb40:;
                    }
gm_lb39:;
                    goto gm_lb1;
                }
gm_lb38:;
                {
                    uint8_t t194 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t195 = (uint8_t)(t194 == ((uint8_t)44ULL));
                    if (!t195) {
                        goto gm_lb41;
                    }
                    void * t196 = GM_LD(void *, ((((uint8_t *)t63) + 8) + 8));
                    gm_l30 = t196;
                    void * t197 = GM_LD(void *, (((((uint8_t *)t63) + 8) + 8) + 8));
                    gm_l31 = t197;
                    uint8_t t198 = GM_LD(uint8_t, (((((uint8_t *)t63) + 8) + 8) + 16));
                    gm_l32 = t198;
                    void * t199 = gm_l30;
                    gm_tqs5p4n2tq19v t200 = gm_f_bool_lit_q44074e(t199);
                    gm_l33 = t200;
                    void * t201 = gm_l31;
                    gm_tqs5p4n2tq19v t202 = gm_f_bool_lit_q44074e(t201);
                    gm_l34 = t202;
                    {
                        {
                            uint8_t t203 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                            if (t203) {
                                goto gm_lb43;
                            }
                            gm_l43 = ((uint8_t)0);
                            goto gm_lb42;
                        }
gm_lb43:;
                        {
                            gm_l43 = ((uint8_t)1);
                            goto gm_lb42;
                        }
gm_lb44:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 357, 17);
                    }
gm_lb42:;
                    uint8_t t204 = gm_l43;
                    {
                        {
                            uint8_t t205 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                            if (t205) {
                                goto gm_lb46;
                            }
                            gm_l44 = ((uint8_t)0);
                            goto gm_lb45;
                        }
gm_lb46:;
                        {
                            gm_l44 = ((uint8_t)1);
                            goto gm_lb45;
                        }
gm_lb47:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 357, 41);
                    }
gm_lb45:;
                    uint8_t t206 = gm_l44;
                    uint8_t t207 = (!(t204 == t206));
                    if (t207) {
                        uint8_t t208 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                        if (t208) {
                            uint8_t t209 = GM_LD(uint8_t, ((uint8_t *)&gm_l33));
                            gm_l35 = t209;
                        } else {
                            uint8_t t210 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                            if (!t210) gm_trap("unwrap of null", gm_srco9vbah234t6e, 358, 28);
                            uint8_t t211 = GM_LD(uint8_t, ((uint8_t *)&gm_l34));
                            gm_l35 = t211;
                        }
                        {
                            {
                                uint8_t t212 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                                if (t212) {
                                    goto gm_lb49;
                                }
                                gm_l45 = ((uint8_t)0);
                                goto gm_lb48;
                            }
gm_lb49:;
                            {
                                gm_l45 = ((uint8_t)1);
                                goto gm_lb48;
                            }
gm_lb50:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 359, 29);
                        }
gm_lb48:;
                        uint8_t t213 = gm_l45;
                        if (t213) {
                            void * t214 = gm_l31;
                            gm_l36 = t214;
                        } else {
                            void * t215 = gm_l30;
                            gm_l36 = t215;
                        }
                        {
                            {
                                {
                                    void * t216 = gm_l4;
                                    void * t217 = gm_l36;
                                    gm_t88rcucg1b7uk t218 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t217));
                                    gm_tlehlk3mrhb8h t219;
                                    gm_f_kind_jcnt4hm((void *)&t219, t216, GM_CONV(gm_csguankko4lmhd, t218));
                                    uint8_t t220 = GM_LD(uint8_t, (((uint8_t *)&t219) + 0));
                                    uint8_t t221 = (uint8_t)((t220 == ((uint8_t)4ULL)));
                                    if (!t221) {
                                        goto gm_lb52;
                                    }
                                }
                                void * t222 = gm_l2;
                                gm_tl874t2atnlh3 t223 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t222) + 72));
                                gm_tl874t2atnlh3 t224 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                uint8_t t225 = (!gm_eqff85ac10o3(((uint8_t *)&t223), ((uint8_t *)&t224)));
                                if (!t225) {
                                    goto gm_lb52;
                                }
                                {
                                    void * t226 = F.l0;
                                    void * t227 = (void *)(((uint8_t *)t226) + 208);
                                    void * t228 = gm_l2;
                                    gm_tl874t2atnlh3 t229 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t228) + 72));
                                    void * t230 = gm_l36;
                                    gm_tl874t2atnlh3 t231 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t230) + 72));
                                    uint8_t t232 = gm_l35;
                                    uint8_t t233 = gm_l32;
                                    uint8_t t234 = (!(t232 == t233));
                                    gm_tt7dbdq4n1egc t235;
                                    GM_ST(uint8_t, (uint8_t *)&t235 + 25, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t235 + 26, 0);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t235 + 0), t229);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t235 + 12), t231);
                                    GM_ST(uint8_t, ((uint8_t *)&t235 + 24), t234);
                                    gm_tkl42p4l412kq t236;
                                    memset(&t236, 0, sizeof t236);
                                    GM_ST(uint8_t, ((uint8_t *)&t236 + 0), ((uint8_t)3ULL));
                                    GM_ST(gm_tt7dbdq4n1egc, ((uint8_t *)&t236 + 8), t235);
                                    gm_b0_1 t237 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t227, &t236);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb51;
                            }
gm_lb52:;
                        }
gm_lb51:;
                    } else {
                        void * t238 = F.l0;
                        void * t239 = gm_l30;
                        void * t240 = gm_l31;
                        uint8_t t241 = gm_f_same_value_7pehjnc(t238, t239, t240);
                        if (t241) {
                            void * t242 = F.l0;
                            void * t243 = (void *)(((uint8_t *)t242) + 208);
                            void * t244 = gm_l2;
                            gm_tl874t2atnlh3 t245 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t244) + 72));
                            uint8_t t246 = gm_l32;
                            uint8_t t247 = (uint8_t)!t246;
                            gm_toceffb697p0u t248;
                            GM_ST(uint8_t, (uint8_t *)&t248 + 13, 0);
                            GM_ST(uint16_t, (uint8_t *)&t248 + 14, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t248 + 0), t245);
                            GM_ST(uint8_t, ((uint8_t *)&t248 + 12), t247);
                            gm_tkl42p4l412kq t249;
                            memset(&t249, 0, sizeof t249);
                            GM_ST(uint8_t, ((uint8_t *)&t249 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_toceffb697p0u, ((uint8_t *)&t249 + 8), t248);
                            gm_b0_1 t250 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t243, &t249);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb1;
                }
gm_lb41:;
            }
            {
                {
                    uint8_t t251 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t252 = (uint8_t)(t251 == ((uint8_t)31ULL));
                    if (!t252) {
                        goto gm_lb53;
                    }
                    gm_ts6oqppjh0ba3 t253 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t63) + 8) + 8));
                    gm_l37 = t253;
                    void * t254 = GM_LD(void *, (((((uint8_t *)t63) + 8) + 8) + 8));
                    gm_l38 = t254;
                    void * t255 = GM_LD(void *, (((((uint8_t *)t63) + 8) + 8) + 16));
                    gm_l39 = t255;
                    {
                        {
                            gm_ts6oqppjh0ba3 t256 = gm_l37;
                            gm_ts6oqppjh0ba3 t257;
                            GM_ST(uint8_t, (uint8_t *)&t257 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t257 + 0), ((uint8_t)10ULL));
                            gm_ts6oqppjh0ba3 t258;
                            GM_ST(uint8_t, (uint8_t *)&t258 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t258 + 0), ((uint8_t)11ULL));
                            gm_ts6oqppjh0ba3 t259;
                            GM_ST(uint8_t, (uint8_t *)&t259 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t259 + 0), ((uint8_t)12ULL));
                            gm_ts6oqppjh0ba3 t260;
                            GM_ST(uint8_t, (uint8_t *)&t260 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t260 + 0), ((uint8_t)13ULL));
                            gm_t6htphat2tk14 t261;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t261 + 0), t257);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t261 + 2), t258);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t261 + 4), t259);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t261 + 6), t260);
                            uint8_t t262 = 0;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t261) + 0, ((uint8_t *)&t256))) t262 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t261) + 2, ((uint8_t *)&t256))) t262 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t261) + 4, ((uint8_t *)&t256))) t262 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t261) + 6, ((uint8_t *)&t256))) t262 = 1;
                            uint8_t t263 = (uint8_t)(t262);
                            if (!t263) {
                                goto gm_lb55;
                            }
                            void * t264 = F.l0;
                            void * t265 = gm_l38;
                            void * t266 = gm_l39;
                            uint8_t t267 = gm_f_same_value_7pehjnc(t264, t265, t266);
                            if (!t267) {
                                goto gm_lb55;
                            }
                            void * t268 = F.l0;
                            void * t269 = (void *)(((uint8_t *)t268) + 208);
                            void * t270 = gm_l2;
                            gm_tl874t2atnlh3 t271 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t270) + 72));
                            gm_ts6oqppjh0ba3 t272 = gm_l37;
                            gm_ts6oqppjh0ba3 t273;
                            GM_ST(uint8_t, (uint8_t *)&t273 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t273 + 0), ((uint8_t)11ULL));
                            gm_ts6oqppjh0ba3 t274;
                            GM_ST(uint8_t, (uint8_t *)&t274 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t274 + 0), ((uint8_t)13ULL));
                            gm_t9ldr1q5hn9fq t275;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t275 + 0), t273);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t275 + 2), t274);
                            uint8_t t276 = 0;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t275) + 0, ((uint8_t *)&t272))) t276 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t275) + 2, ((uint8_t *)&t272))) t276 = 1;
                            uint8_t t277 = (uint8_t)(t276);
                            gm_toceffb697p0u t278;
                            GM_ST(uint8_t, (uint8_t *)&t278 + 13, 0);
                            GM_ST(uint16_t, (uint8_t *)&t278 + 14, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t278 + 0), t271);
                            GM_ST(uint8_t, ((uint8_t *)&t278 + 12), t277);
                            gm_tkl42p4l412kq t279;
                            memset(&t279, 0, sizeof t279);
                            GM_ST(uint8_t, ((uint8_t *)&t279 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_toceffb697p0u, ((uint8_t *)&t279 + 8), t278);
                            gm_b0_1 t280 = gm_f_push_rqlbv1e((void *)NULL, cx, NULL, t269, &t279);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb54;
                        }
gm_lb55:;
                    }
gm_lb54:;
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    goto gm_lb1;
                }
gm_lb56:;
                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 327, 5);
            }
        }
gm_lb1:;
    }
    {
        {
            {
                void * t281 = gm_l2;
                uint8_t t282 = GM_LD(uint8_t, ((((uint8_t *)t281) + 8) + 0));
                uint8_t t283 = (uint8_t)(t282 == ((uint8_t)49ULL));
                if (!t283) {
                    goto gm_lb58;
                }
                memmove(((uint8_t *)&F.l40), ((((uint8_t *)t281) + 8) + 8), 40);
                void * t284 = F.l0;
                uint32_t t285 = F.l1;
                void * t286 = GM_LD(void *, (((uint8_t *)&F.l40) + 24));
                gm_b16_8 t287 = GM_LD(gm_b16_8, ((uint8_t *)t286));
                gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&t287));
                gm_b0_1 t289 = gm_f_block_stmts_c2nnk6m((void *)NULL, cx, NULL, t284, t285, t288);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb57;
            }
gm_lb58:;
        }
gm_lb57:;
        void * t290 = gm_l2;
        gm_closure t291 = ((gm_closure){(void *)gm_f_fn_mr2g07f, (void *)&F.h, cx});
        gm_f_for_each_child_fm49s73(t290, t291);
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
__attribute__((aligned(4))) gm_b0_1 gm_f_visit_unu9ms6_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint32_t a1, void * a2, void * a3) {
    struct gm_fr_visit_unu9ms6 F;
    void * gm_l2; /* e */
    void * gm_l4; /* tys */
    void * gm_l5; /* p */
    uint8_t gm_l6; /* is_const */
    gm_tao63pk3r18v5 gm_l7; /* sl */
    uint8_t gm_l8; /* is_const */
    uint32_t gm_l10; /* g */
    uint32_t gm_l11; /* g */
    uint32_t gm_l12; /* g */
    void * gm_l13; /* b */
    gm_b16_8 gm_l14; /* arms */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_tbbqefuhv2r8h gm_l17; /* a */
    gm_trl2khmuphncd gm_l18; /* x */
    gm_b16_8 gm_l19; /* <tmp> */
    uint64_t gm_l20; /* <tmp> */
    gm_tlr9dp305htm7 gm_l21; /* cp */
    void * gm_l22; /* pat */
    gm_b16_8 gm_l24; /* <tmp> */
    uint64_t gm_l25; /* <tmp> */
    gm_tlr9dp305htm7 gm_l26; /* cp */
    void * gm_l27; /* pat */
    gm_t3dcoc7077t1q gm_l28; /* x */
    uint32_t gm_l29; /* l */
    void * gm_l30; /* lhs */
    void * gm_l31; /* rhs */
    uint8_t gm_l32; /* negated */
    gm_tqs5p4n2tq19v gm_l33; /* lb */
    gm_tqs5p4n2tq19v gm_l34; /* rb */
    uint8_t gm_l35; /* b */
    void * gm_l36; /* other */
    gm_ts6oqppjh0ba3 gm_l37; /* op */
    void * gm_l38; /* lhs */
    void * gm_l39; /* rhs */
    GM_STACK_CHECK(&F, 1955u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    F.l0 = a0;
    F.l1 = a1;
    gm_l2 = a2;
    F.l3 = a3;
    gm_tlehlk3mrhb8h gm_l41;
    gm_tlehlk3mrhb8h gm_l42;
    uint8_t gm_l43;
    uint8_t gm_l44;
    uint8_t gm_l45;
    {
        void * t60 = F.l0;
        void * t61 = GM_LD(void *, ((uint8_t *)t60));
        void * t62 = (void *)(((uint8_t *)t61) + 8);
        gm_l4 = t62;
        void * t63 = gm_l2;
        {
            {
                {
                    uint8_t t64 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t65 = (uint8_t)(t64 == ((uint8_t)24ULL));
                    if (!t65) {
                        goto gm_lb2;
                    }
                    void * t66 = GM_LD(void *, ((((uint8_t *)t63) + 8) + 8));
                    gm_l5 = t66;
                    {
                        {
                            void * t67 = gm_l4;
                            void * t68 = gm_l2;
                            gm_t88rcucg1b7uk t69 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t68));
                            gm_f_kind_jcnt4hm((void *)&gm_l41, t67, GM_CONV(gm_csguankko4lmhd, t69));
                            uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                            uint8_t t71 = (uint8_t)(t70 == ((uint8_t)8ULL));
                            if (!t71) {
                                goto gm_lb4;
                            }
                            uint8_t t72 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 8));
                            gm_l6 = t72;
                            uint8_t t73 = gm_l6;
                            uint8_t t74 = (uint8_t)!t73;
                            if (t74) {
                                void * t75 = F.l0;
                                uint32_t t76 = F.l1;
                                void * t77 = gm_l5;
                                gm_b0_1 t78 = gm_f_mutate_oi1s4vs_sso7d0d((void *)NULL, cx, NULL, t75, t76, t77);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                    }
gm_lb3:;
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t79 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t80 = (uint8_t)(t79 == ((uint8_t)21ULL));
                    if (!t80) {
                        goto gm_lb5;
                    }
                    memmove(((uint8_t *)&gm_l7), ((((uint8_t *)t63) + 8) + 8), 32);
                    {
                        {
                            void * t81 = gm_l4;
                            void * t82 = gm_l2;
                            gm_t88rcucg1b7uk t83 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t82));
                            gm_f_kind_jcnt4hm((void *)&gm_l42, t81, GM_CONV(gm_csguankko4lmhd, t83));
                            uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 0));
                            uint8_t t85 = (uint8_t)(t84 == ((uint8_t)10ULL));
                            if (!t85) {
                                goto gm_lb7;
                            }
                            uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&gm_l42) + 8));
                            gm_l8 = t86;
                            uint8_t t87 = gm_l8;
                            uint8_t t88 = (uint8_t)!t87;
                            if (t88) {
                                void * t89 = F.l0;
                                uint32_t t90 = F.l1;
                                void * t91 = GM_LD(void *, ((uint8_t *)&gm_l7));
                                gm_b0_1 t92 = gm_f_mutate_oi1s4vs_sso7d0d((void *)NULL, cx, NULL, t89, t90, t91);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb6;
                        }
gm_lb7:;
                    }
gm_lb6:;
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t93 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t94 = (uint8_t)(t93 == ((uint8_t)35ULL));
                    if (!t94) {
                        goto gm_lb8;
                    }
                    memmove(((uint8_t *)&F.l9), ((((uint8_t *)t63) + 8) + 8), 40);
                    {
                        {
                            uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 0));
                            uint8_t t96 = (uint8_t)(t95 == ((uint8_t)0ULL));
                            if (!t96) {
                                goto gm_lb10;
                            }
                            uint32_t t97 = GM_LD(uint32_t, (((uint8_t *)&F.l9) + 8));
                            gm_l10 = t97;
                            void * t98 = F.l3;
                            uint32_t t99 = gm_l10;
                            gm_b0_1 t100 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t98, t99);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                    }
gm_lb9:;
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    {
                        {
                            uint8_t t101 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                            uint8_t t102 = (uint8_t)(t101 == ((uint8_t)27ULL));
                            if (!t102) {
                                goto gm_lb13;
                            }
                            uint32_t t103 = GM_LD(uint32_t, ((((uint8_t *)t63) + 8) + 8));
                            gm_l11 = t103;
                            goto gm_lb12;
                        }
gm_lb13:;
                        {
                            uint8_t t104 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                            uint8_t t105 = (uint8_t)(t104 == ((uint8_t)28ULL));
                            if (!t105) {
                                goto gm_lb14;
                            }
                            uint32_t t106 = GM_LD(uint32_t, ((((uint8_t *)t63) + 8) + 8));
                            gm_l11 = t106;
                            goto gm_lb12;
                        }
gm_lb14:;
                        goto gm_lb11;
                    }
gm_lb12:;
                    void * t107 = F.l3;
                    uint32_t t108 = gm_l11;
                    gm_b0_1 t109 = gm_f_push_im9d4ro_sso7d0d((void *)NULL, cx, NULL, t107, t108);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t110 = F.l0;
                    void * t111 = GM_LD(void *, (((uint8_t *)t110) + 112));
                    uint64_t t112 = GM_LD(uint64_t, ((((uint8_t *)t110) + 112) + 8));
                    void * t113 = F.l0;
                    void * t114 = GM_LD(void *, ((uint8_t *)t113));
                    uint32_t t115 = gm_l11;
                    uint32_t t116 = gm_f_generic_of_1861hm9(t114, t115);
                    if ((uintptr_t)t116 >= (uintptr_t)(t112)) gm_trap_index((uintptr_t)t116, t112, gm_srco9vbah234t6e, 337, 13);
                    GM_ST(uint8_t, (((uint8_t *)t111) + (uintptr_t)t116 * 1), ((uint8_t)1));
                    goto gm_lb1;
                }
gm_lb11:;
                {
                    uint8_t t117 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t118 = (uint8_t)(t117 == ((uint8_t)47ULL));
                    if (!t118) {
                        goto gm_lb15;
                    }
                    void * t119 = GM_LD(void *, ((((uint8_t *)t63) + 8) + 8));
                    gm_l13 = t119;
                    void * t120 = F.l0;
                    uint32_t t121 = F.l1;
                    void * t122 = gm_l13;
                    gm_b16_8 t123 = GM_LD(gm_b16_8, ((uint8_t *)t122));
                    gm_b16_8 t124 = GM_LD(gm_b16_8, ((uint8_t *)&t123));
                    gm_b0_1 t125 = gm_f_block_stmts_c2nnk6m_sso7d0d((void *)NULL, cx, NULL, t120, t121, t124);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb15:;
                {
                    uint8_t t126 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t127 = (uint8_t)(t126 == ((uint8_t)45ULL));
                    if (!t127) {
                        goto gm_lb16;
                    }
                    gm_b16_8 t128 = GM_LD(gm_b16_8, (((((uint8_t *)t63) + 8) + 8) + 8));
                    gm_l14 = t128;
                    gm_b16_8 t129 = gm_l14;
                    gm_l15 = t129;
                    gm_l16 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t131 = gm_l16;
                            uint64_t t132 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                            uint8_t t133 = (t131 < t132);
                            if (!t133) {
                                goto gm_lb17;
                            }
                            {
                                void * t134 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                uint64_t t135 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                uint64_t t136 = gm_l16;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l17), (((uint8_t *)t134) + (uintptr_t)t136 * 24), 24);
                                        void * t137 = F.l0;
                                        uint32_t t138 = F.l1;
                                        void * t139 = GM_LD(void *, ((uint8_t *)&gm_l17));
                                        gm_b0_1 t140 = gm_f_binds_busqeo0_sso7d0d((void *)NULL, cx, NULL, t137, t138, t139);
                                        if (gm_unw.kind) {
                                            goto gm_ll130;
                                        }
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 341, 13);
                                }
gm_lb20:;
                            }
gm_lb19:;
                            uint64_t t141 = gm_l16;
                            uint64_t t142 = (uint64_t)((uint64_t)t141 + (uint64_t)((uint64_t)1ULL));
                            gm_l16 = t142;
                        }
                    }
                    goto gm_ls143;
gm_ll130:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 0) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb17; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb19; }
                    }
                    goto gm_lad;
gm_ls143:;
gm_lb17:;
                    goto gm_lb1;
                }
gm_lb16:;
            }
            {
                {
                    uint8_t t144 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t145 = (uint8_t)(t144 == ((uint8_t)48ULL));
                    if (!t145) {
                        goto gm_lb22;
                    }
                    memmove(((uint8_t *)&gm_l18), ((((uint8_t *)t63) + 8) + 8), 32);
                    gm_b16_8 t146 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l18));
                    gm_l19 = t146;
                    gm_l20 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t148 = gm_l20;
                            uint64_t t149 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                            uint8_t t150 = (t148 < t149);
                            if (!t150) {
                                goto gm_lb23;
                            }
                            {
                                void * t151 = GM_LD(void *, ((uint8_t *)&gm_l19));
                                uint64_t t152 = GM_LD(uint64_t, (((uint8_t *)&gm_l19) + 8));
                                uint64_t t153 = gm_l20;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l21), (((uint8_t *)t151) + (uintptr_t)t153 * 24), 24);
                                        {
                                            {
                                                uint8_t t154 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 0));
                                                uint8_t t155 = (uint8_t)(t154 == ((uint8_t)1ULL));
                                                if (!t155) {
                                                    goto gm_lb29;
                                                }
                                                void * t156 = GM_LD(void *, (((uint8_t *)&gm_l21) + 8));
                                                gm_l22 = t156;
                                                void * t157 = F.l0;
                                                uint32_t t158 = F.l1;
                                                void * t159 = gm_l22;
                                                gm_b0_1 t160 = gm_f_binds_busqeo0_sso7d0d((void *)NULL, cx, NULL, t157, t158, t159);
                                                if (gm_unw.kind) {
                                                    goto gm_ll147;
                                                }
                                                goto gm_lb28;
                                            }
gm_lb29:;
                                        }
gm_lb28:;
                                        goto gm_lb26;
                                    }
gm_lb27:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 344, 13);
                                }
gm_lb26:;
                            }
gm_lb25:;
                            uint64_t t161 = gm_l20;
                            uint64_t t162 = (uint64_t)((uint64_t)t161 + (uint64_t)((uint64_t)1ULL));
                            gm_l20 = t162;
                        }
                    }
                    goto gm_ls163;
gm_ll147:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 1) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb23; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb25; }
                    }
                    goto gm_lad;
gm_ls163:;
gm_lb23:;
                    goto gm_lb1;
                }
gm_lb22:;
                {
                    uint8_t t164 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t165 = (uint8_t)(t164 == ((uint8_t)49ULL));
                    if (!t165) {
                        goto gm_lb30;
                    }
                    memmove(((uint8_t *)&F.l23), ((((uint8_t *)t63) + 8) + 8), 40);
                    gm_b16_8 t166 = GM_LD(gm_b16_8, (((uint8_t *)&F.l23) + 8));
                    gm_l24 = t166;
                    gm_l25 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t168 = gm_l25;
                            uint64_t t169 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                            uint8_t t170 = (t168 < t169);
                            if (!t170) {
                                goto gm_lb31;
                            }
                            {
                                void * t171 = GM_LD(void *, ((uint8_t *)&gm_l24));
                                uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&gm_l24) + 8));
                                uint64_t t173 = gm_l25;
                                {
                                    {
                                        memmove(((uint8_t *)&gm_l26), (((uint8_t *)t171) + (uintptr_t)t173 * 24), 24);
                                        {
                                            {
                                                uint8_t t174 = GM_LD(uint8_t, (((uint8_t *)&gm_l26) + 0));
                                                uint8_t t175 = (uint8_t)(t174 == ((uint8_t)1ULL));
                                                if (!t175) {
                                                    goto gm_lb37;
                                                }
                                                void * t176 = GM_LD(void *, (((uint8_t *)&gm_l26) + 8));
                                                gm_l27 = t176;
                                                void * t177 = F.l0;
                                                uint32_t t178 = F.l1;
                                                void * t179 = gm_l27;
                                                gm_b0_1 t180 = gm_f_binds_busqeo0_sso7d0d((void *)NULL, cx, NULL, t177, t178, t179);
                                                if (gm_unw.kind) {
                                                    goto gm_ll167;
                                                }
                                                goto gm_lb36;
                                            }
gm_lb37:;
                                        }
gm_lb36:;
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 349, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t181 = gm_l25;
                            uint64_t t182 = (uint64_t)((uint64_t)t181 + (uint64_t)((uint64_t)1ULL));
                            gm_l25 = t182;
                        }
                    }
                    goto gm_ls183;
gm_ll167:;
                    if (gm_unw.frame == &F.h && gm_unw.label == 2) {
                        if (gm_unw.kind == GM_BREAK) { gm_unw.kind = GM_NONE; goto gm_lb31; }
                        if (gm_unw.kind == GM_CONTINUE) { gm_unw.kind = GM_NONE; goto gm_lb33; }
                    }
                    goto gm_lad;
gm_ls183:;
gm_lb31:;
                    goto gm_lb1;
                }
gm_lb30:;
            }
            {
                {
                    uint8_t t184 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t185 = (uint8_t)(t184 == ((uint8_t)42ULL));
                    if (!t185) {
                        goto gm_lb38;
                    }
                    memmove(((uint8_t *)&gm_l28), ((((uint8_t *)t63) + 8) + 8), 24);
                    {
                        {
                            uint8_t t186 = (uint8_t)(((((uint8_t *)&gm_l28) + 8))[4] != 0);
                            if (!t186) {
                                goto gm_lb40;
                            }
                            uint32_t t187 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                            gm_l29 = t187;
                            void * t188 = F.l0;
                            void * t189 = (void *)(((uint8_t *)t188) + 152);
                            uint32_t t190 = F.l1;
                            uint32_t t191 = gm_l29;
                            gm_tcc1rq4n1avb2 t192;
                            GM_ST(uint32_t, ((uint8_t *)&t192 + 0), t190);
                            GM_ST(uint32_t, ((uint8_t *)&t192 + 4), t191);
                            gm_b0_1 t193 = gm_f_put_3g1tdpr_sso7d0d((void *)NULL, cx, NULL, t189, t192, ((uint8_t)1));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb39;
                        }
gm_lb40:;
                    }
gm_lb39:;
                    goto gm_lb1;
                }
gm_lb38:;
                {
                    uint8_t t194 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t195 = (uint8_t)(t194 == ((uint8_t)44ULL));
                    if (!t195) {
                        goto gm_lb41;
                    }
                    void * t196 = GM_LD(void *, ((((uint8_t *)t63) + 8) + 8));
                    gm_l30 = t196;
                    void * t197 = GM_LD(void *, (((((uint8_t *)t63) + 8) + 8) + 8));
                    gm_l31 = t197;
                    uint8_t t198 = GM_LD(uint8_t, (((((uint8_t *)t63) + 8) + 8) + 16));
                    gm_l32 = t198;
                    void * t199 = gm_l30;
                    gm_tqs5p4n2tq19v t200 = gm_f_bool_lit_q44074e(t199);
                    gm_l33 = t200;
                    void * t201 = gm_l31;
                    gm_tqs5p4n2tq19v t202 = gm_f_bool_lit_q44074e(t201);
                    gm_l34 = t202;
                    {
                        {
                            uint8_t t203 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                            if (t203) {
                                goto gm_lb43;
                            }
                            gm_l43 = ((uint8_t)0);
                            goto gm_lb42;
                        }
gm_lb43:;
                        {
                            gm_l43 = ((uint8_t)1);
                            goto gm_lb42;
                        }
gm_lb44:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 357, 17);
                    }
gm_lb42:;
                    uint8_t t204 = gm_l43;
                    {
                        {
                            uint8_t t205 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                            if (t205) {
                                goto gm_lb46;
                            }
                            gm_l44 = ((uint8_t)0);
                            goto gm_lb45;
                        }
gm_lb46:;
                        {
                            gm_l44 = ((uint8_t)1);
                            goto gm_lb45;
                        }
gm_lb47:;
                        gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 357, 41);
                    }
gm_lb45:;
                    uint8_t t206 = gm_l44;
                    uint8_t t207 = (!(t204 == t206));
                    if (t207) {
                        uint8_t t208 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                        if (t208) {
                            uint8_t t209 = GM_LD(uint8_t, ((uint8_t *)&gm_l33));
                            gm_l35 = t209;
                        } else {
                            uint8_t t210 = (uint8_t)((((uint8_t *)&gm_l34))[1] != 0);
                            if (!t210) gm_trap("unwrap of null", gm_srco9vbah234t6e, 358, 28);
                            uint8_t t211 = GM_LD(uint8_t, ((uint8_t *)&gm_l34));
                            gm_l35 = t211;
                        }
                        {
                            {
                                uint8_t t212 = (uint8_t)((((uint8_t *)&gm_l33))[1] != 0);
                                if (t212) {
                                    goto gm_lb49;
                                }
                                gm_l45 = ((uint8_t)0);
                                goto gm_lb48;
                            }
gm_lb49:;
                            {
                                gm_l45 = ((uint8_t)1);
                                goto gm_lb48;
                            }
gm_lb50:;
                            gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 359, 29);
                        }
gm_lb48:;
                        uint8_t t213 = gm_l45;
                        if (t213) {
                            void * t214 = gm_l31;
                            gm_l36 = t214;
                        } else {
                            void * t215 = gm_l30;
                            gm_l36 = t215;
                        }
                        {
                            {
                                {
                                    void * t216 = gm_l4;
                                    void * t217 = gm_l36;
                                    gm_t88rcucg1b7uk t218 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t217));
                                    gm_tlehlk3mrhb8h t219;
                                    gm_f_kind_jcnt4hm((void *)&t219, t216, GM_CONV(gm_csguankko4lmhd, t218));
                                    uint8_t t220 = GM_LD(uint8_t, (((uint8_t *)&t219) + 0));
                                    uint8_t t221 = (uint8_t)((t220 == ((uint8_t)4ULL)));
                                    if (!t221) {
                                        goto gm_lb52;
                                    }
                                }
                                void * t222 = gm_l2;
                                gm_tl874t2atnlh3 t223 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t222) + 72));
                                gm_tl874t2atnlh3 t224 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)gm_cejn1dj0054));
                                uint8_t t225 = (!gm_eqff85ac10o3(((uint8_t *)&t223), ((uint8_t *)&t224)));
                                if (!t225) {
                                    goto gm_lb52;
                                }
                                {
                                    void * t226 = F.l0;
                                    void * t227 = (void *)(((uint8_t *)t226) + 208);
                                    void * t228 = gm_l2;
                                    gm_tl874t2atnlh3 t229 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t228) + 72));
                                    void * t230 = gm_l36;
                                    gm_tl874t2atnlh3 t231 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t230) + 72));
                                    uint8_t t232 = gm_l35;
                                    uint8_t t233 = gm_l32;
                                    uint8_t t234 = (!(t232 == t233));
                                    gm_tt7dbdq4n1egc t235;
                                    GM_ST(uint8_t, (uint8_t *)&t235 + 25, 0);
                                    GM_ST(uint16_t, (uint8_t *)&t235 + 26, 0);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t235 + 0), t229);
                                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t235 + 12), t231);
                                    GM_ST(uint8_t, ((uint8_t *)&t235 + 24), t234);
                                    gm_tkl42p4l412kq t236;
                                    memset(&t236, 0, sizeof t236);
                                    GM_ST(uint8_t, ((uint8_t *)&t236 + 0), ((uint8_t)3ULL));
                                    GM_ST(gm_tt7dbdq4n1egc, ((uint8_t *)&t236 + 8), t235);
                                    gm_b0_1 t237 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t227, &t236);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb51;
                            }
gm_lb52:;
                        }
gm_lb51:;
                    } else {
                        void * t238 = F.l0;
                        void * t239 = gm_l30;
                        void * t240 = gm_l31;
                        uint8_t t241 = gm_f_same_value_7pehjnc(t238, t239, t240);
                        if (t241) {
                            void * t242 = F.l0;
                            void * t243 = (void *)(((uint8_t *)t242) + 208);
                            void * t244 = gm_l2;
                            gm_tl874t2atnlh3 t245 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t244) + 72));
                            uint8_t t246 = gm_l32;
                            uint8_t t247 = (uint8_t)!t246;
                            gm_toceffb697p0u t248;
                            GM_ST(uint8_t, (uint8_t *)&t248 + 13, 0);
                            GM_ST(uint16_t, (uint8_t *)&t248 + 14, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t248 + 0), t245);
                            GM_ST(uint8_t, ((uint8_t *)&t248 + 12), t247);
                            gm_tkl42p4l412kq t249;
                            memset(&t249, 0, sizeof t249);
                            GM_ST(uint8_t, ((uint8_t *)&t249 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_toceffb697p0u, ((uint8_t *)&t249 + 8), t248);
                            gm_b0_1 t250 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t243, &t249);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                    }
                    goto gm_lb1;
                }
gm_lb41:;
            }
            {
                {
                    uint8_t t251 = GM_LD(uint8_t, ((((uint8_t *)t63) + 8) + 0));
                    uint8_t t252 = (uint8_t)(t251 == ((uint8_t)31ULL));
                    if (!t252) {
                        goto gm_lb53;
                    }
                    gm_ts6oqppjh0ba3 t253 = GM_LD(gm_ts6oqppjh0ba3, ((((uint8_t *)t63) + 8) + 8));
                    gm_l37 = t253;
                    void * t254 = GM_LD(void *, (((((uint8_t *)t63) + 8) + 8) + 8));
                    gm_l38 = t254;
                    void * t255 = GM_LD(void *, (((((uint8_t *)t63) + 8) + 8) + 16));
                    gm_l39 = t255;
                    {
                        {
                            gm_ts6oqppjh0ba3 t256 = gm_l37;
                            gm_ts6oqppjh0ba3 t257;
                            GM_ST(uint8_t, (uint8_t *)&t257 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t257 + 0), ((uint8_t)10ULL));
                            gm_ts6oqppjh0ba3 t258;
                            GM_ST(uint8_t, (uint8_t *)&t258 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t258 + 0), ((uint8_t)11ULL));
                            gm_ts6oqppjh0ba3 t259;
                            GM_ST(uint8_t, (uint8_t *)&t259 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t259 + 0), ((uint8_t)12ULL));
                            gm_ts6oqppjh0ba3 t260;
                            GM_ST(uint8_t, (uint8_t *)&t260 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t260 + 0), ((uint8_t)13ULL));
                            gm_t6htphat2tk14 t261;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t261 + 0), t257);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t261 + 2), t258);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t261 + 4), t259);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t261 + 6), t260);
                            uint8_t t262 = 0;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t261) + 0, ((uint8_t *)&t256))) t262 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t261) + 2, ((uint8_t *)&t256))) t262 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t261) + 4, ((uint8_t *)&t256))) t262 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t261) + 6, ((uint8_t *)&t256))) t262 = 1;
                            uint8_t t263 = (uint8_t)(t262);
                            if (!t263) {
                                goto gm_lb55;
                            }
                            void * t264 = F.l0;
                            void * t265 = gm_l38;
                            void * t266 = gm_l39;
                            uint8_t t267 = gm_f_same_value_7pehjnc(t264, t265, t266);
                            if (!t267) {
                                goto gm_lb55;
                            }
                            void * t268 = F.l0;
                            void * t269 = (void *)(((uint8_t *)t268) + 208);
                            void * t270 = gm_l2;
                            gm_tl874t2atnlh3 t271 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t270) + 72));
                            gm_ts6oqppjh0ba3 t272 = gm_l37;
                            gm_ts6oqppjh0ba3 t273;
                            GM_ST(uint8_t, (uint8_t *)&t273 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t273 + 0), ((uint8_t)11ULL));
                            gm_ts6oqppjh0ba3 t274;
                            GM_ST(uint8_t, (uint8_t *)&t274 + 1, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t274 + 0), ((uint8_t)13ULL));
                            gm_t9ldr1q5hn9fq t275;
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t275 + 0), t273);
                            GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t275 + 2), t274);
                            uint8_t t276 = 0;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t275) + 0, ((uint8_t *)&t272))) t276 = 1;
                            if (gm_eqbqb4gb1d92_2(((uint8_t *)&t275) + 2, ((uint8_t *)&t272))) t276 = 1;
                            uint8_t t277 = (uint8_t)(t276);
                            gm_toceffb697p0u t278;
                            GM_ST(uint8_t, (uint8_t *)&t278 + 13, 0);
                            GM_ST(uint16_t, (uint8_t *)&t278 + 14, 0);
                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t278 + 0), t271);
                            GM_ST(uint8_t, ((uint8_t *)&t278 + 12), t277);
                            gm_tkl42p4l412kq t279;
                            memset(&t279, 0, sizeof t279);
                            GM_ST(uint8_t, ((uint8_t *)&t279 + 0), ((uint8_t)4ULL));
                            GM_ST(gm_toceffb697p0u, ((uint8_t *)&t279 + 8), t278);
                            gm_b0_1 t280 = gm_f_push_rqlbv1e_sso7d0d((void *)NULL, cx, NULL, t269, &t279);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb54;
                        }
gm_lb55:;
                    }
gm_lb54:;
                    goto gm_lb1;
                }
gm_lb53:;
                {
                    goto gm_lb1;
                }
gm_lb56:;
                gm_trap("no match arm matched the scrutinee", gm_srco9vbah234t6e, 327, 5);
            }
        }
gm_lb1:;
    }
    {
        {
            {
                void * t281 = gm_l2;
                uint8_t t282 = GM_LD(uint8_t, ((((uint8_t *)t281) + 8) + 0));
                uint8_t t283 = (uint8_t)(t282 == ((uint8_t)49ULL));
                if (!t283) {
                    goto gm_lb58;
                }
                memmove(((uint8_t *)&F.l40), ((((uint8_t *)t281) + 8) + 8), 40);
                void * t284 = F.l0;
                uint32_t t285 = F.l1;
                void * t286 = GM_LD(void *, (((uint8_t *)&F.l40) + 24));
                gm_b16_8 t287 = GM_LD(gm_b16_8, ((uint8_t *)t286));
                gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&t287));
                gm_b0_1 t289 = gm_f_block_stmts_c2nnk6m_sso7d0d((void *)NULL, cx, NULL, t284, t285, t288);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                goto gm_lb57;
            }
gm_lb58:;
        }
gm_lb57:;
        void * t290 = gm_l2;
        gm_closure t291 = ((gm_closure){(void *)gm_f_fn_mr2g07f, (void *)&F.h, cx});
        gm_f_for_each_child_fm49s73(t290, t291);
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
