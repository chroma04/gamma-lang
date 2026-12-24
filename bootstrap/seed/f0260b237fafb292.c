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
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_k45m1fj9528_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kentopp0l8q_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kjte1ilffc5_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klgvvagp4ub_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_klr3j69lj9a_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kmfdnu2ouj4_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_ktbnd3fuoao_t;
typedef struct { const void *f0; uint8_t f1[16]; const void *f2; uint8_t f3[8]; } gm_kvi5lob0ltm_t;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { __int128 f0; uint8_t f1; uint8_t pe[15]; } gm_ta24rd13gupia;
typedef struct { void * f0; uint32_t f1; uint8_t pe[4]; } gm_tbl8il92l97ut;
typedef struct { uint32_t f0; uint32_t f1; } gm_tcc1rq4n1avb2;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { void * f0; void * f1; uint32_t f2; uint32_t f3; } gm_tmm67r2c94d5j;
typedef struct { uint8_t f0; uint8_t p1[3]; union { uint32_t v0; } f1; } gm_tmn7n0n9raou5;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
typedef struct { uint8_t f0; uint8_t p1[3]; uint32_t f1; } gm_ttovhfee8mf28;
_Static_assert(sizeof(gm_cseahvg8v7p0vs) == 12 && _Alignof(gm_cseahvg8v7p0vs) == 4 && offsetof(gm_cseahvg8v7p0vs, f0) == 0 && offsetof(gm_cseahvg8v7p0vs, f1) == 4 && offsetof(gm_cseahvg8v7p0vs, f2) == 8, "layout of `Span`");
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; uint8_t v2; gm_t9qkh0rsooc8d v3; gm_t9qkh0rsooc8d v4; gm_tcc1rq4n1avb2 v5; uint32_t v6; uint32_t v7; uint32_t v8; } f1; } gm_t15hmfia7l7vj;
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
typedef struct { __int128 f0; gm_b16_8 f1; } gm_t7a4aqr549lb5;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
_Static_assert(sizeof(gm_ta24rd13gupia) == 32 && _Alignof(gm_ta24rd13gupia) == 16 && offsetof(gm_ta24rd13gupia, f0) == 0 && offsetof(gm_ta24rd13gupia, f1) == 16, "layout of `?i128`");
typedef struct { gm_b16_8 f0; uint32_t f1; uint32_t f2; gm_b16_8 f3; } gm_tb40qn7hk0tl9;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tbgd14esf0jvi;
_Static_assert(sizeof(gm_tbl8il92l97ut) == 16 && _Alignof(gm_tbl8il92l97ut) == 8 && offsetof(gm_tbl8il92l97ut, f0) == 0 && offsetof(gm_tbl8il92l97ut, f1) == 8, "layout of `(e: ^const Expr, l: u32)`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
_Static_assert(sizeof(gm_tcc1rq4n1avb2) == 8 && _Alignof(gm_tcc1rq4n1avb2) == 4 && offsetof(gm_tcc1rq4n1avb2, f0) == 0 && offsetof(gm_tcc1rq4n1avb2, f1) == 4, "layout of `TermSize`");
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
typedef struct { void * f0; gm_b16_8 f1; } gm_tkaapcii86udk;
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tlcm4lvu3g1a8;
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
_Static_assert(sizeof(gm_tmm67r2c94d5j) == 24 && _Alignof(gm_tmm67r2c94d5j) == 8 && offsetof(gm_tmm67r2c94d5j, f0) == 0 && offsetof(gm_tmm67r2c94d5j, f1) == 8 && offsetof(gm_tmm67r2c94d5j, f2) == 16 && offsetof(gm_tmm67r2c94d5j, f3) == 20, "layout of `Printer`");
_Static_assert(sizeof(gm_tmn7n0n9raou5) == 8 && _Alignof(gm_tmn7n0n9raou5) == 4 && offsetof(gm_tmn7n0n9raou5, f0) == 0 && offsetof(gm_tmn7n0n9raou5, f1) == 4, "layout of `Coercion`");
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
typedef struct { uint8_t f0; union { gm_t9qkh0rsooc8d v0; gm_t9qkh0rsooc8d v1; gm_t9qkh0rsooc8d v2; gm_t9qkh0rsooc8d v3; } f1; } gm_ts6oqppjh0ba3;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_ttovhfee8mf28) == 8 && _Alignof(gm_ttovhfee8mf28) == 4 && offsetof(gm_ttovhfee8mf28, f0) == 0 && offsetof(gm_ttovhfee8mf28, f1) == 4, "layout of `(signed: bool, bits: u32)`");
_Static_assert(sizeof(gm_t15hmfia7l7vj) == 12 && _Alignof(gm_t15hmfia7l7vj) == 4 && offsetof(gm_t15hmfia7l7vj, f0) == 0 && offsetof(gm_t15hmfia7l7vj, f1) == 4, "layout of `Builtin`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
typedef struct { gm_ts6oqppjh0ba3 f0; gm_ts6oqppjh0ba3 f1; gm_ts6oqppjh0ba3 f2; gm_ts6oqppjh0ba3 f3; } gm_t6htphat2tk14;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
_Static_assert(sizeof(gm_t7a4aqr549lb5) == 32 && _Alignof(gm_t7a4aqr549lb5) == 16 && offsetof(gm_t7a4aqr549lb5, f0) == 0 && offsetof(gm_t7a4aqr549lb5, f1) == 16, "layout of `(i128, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
_Static_assert(sizeof(gm_tb40qn7hk0tl9) == 40 && _Alignof(gm_tb40qn7hk0tl9) == 8 && offsetof(gm_tb40qn7hk0tl9, f0) == 0 && offsetof(gm_tb40qn7hk0tl9, f1) == 16 && offsetof(gm_tb40qn7hk0tl9, f2) == 20 && offsetof(gm_tb40qn7hk0tl9, f3) == 24, "layout of `SourceLocation`");
typedef struct { gm_tlcm4lvu3g1a8 f0; uint8_t f1; uint8_t pe[7]; } gm_tb7u19loo3j87;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbgd14esf0jvi) == 32 && _Alignof(gm_tbgd14esf0jvi) == 8 && offsetof(gm_tbgd14esf0jvi, f0) == 0 && offsetof(gm_tbgd14esf0jvi, f1) == 16, "layout of `Edit`");
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tkaapcii86udk) == 24 && _Alignof(gm_tkaapcii86udk) == 8 && offsetof(gm_tkaapcii86udk, f0) == 0 && offsetof(gm_tkaapcii86udk, f1) == 8, "layout of `Place`");
_Static_assert(sizeof(gm_tlcm4lvu3g1a8) == 16 && _Alignof(gm_tlcm4lvu3g1a8) == 8 && offsetof(gm_tlcm4lvu3g1a8, f0) == 0 && offsetof(gm_tlcm4lvu3g1a8, f1) == 8, "layout of `(usize, Ty)`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
typedef struct { gm_tkaapcii86udk f0; uint64_t f1; } gm_to6glrduves6o;
typedef struct { gm_b16_8 f0; gm_tl874t2atnlh3 f1; uint8_t p2[4]; gm_trqfvmjtt4sij f2; } gm_tolm6p7jp1hb3;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_ts6oqppjh0ba3) == 2 && _Alignof(gm_ts6oqppjh0ba3) == 1 && offsetof(gm_ts6oqppjh0ba3, f0) == 0 && offsetof(gm_ts6oqppjh0ba3, f1) == 1, "layout of `BinOp`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
typedef struct { uint8_t f0; uint8_t p1[15]; union { unsigned __int128 v0; double v1; uint8_t v2; void * v3; gm_tkaapcii86udk v4; gm_to6glrduves6o v5; void * v6; void * v7; void * v8; gm_ttggq7ng4kp3p v9; uint32_t v10; gm_ttggq7ng4kp3p v11; gm_ttggq7ng4kp3p v12; } f1; } gm_t6evimt84lndq;
_Static_assert(sizeof(gm_t6htphat2tk14) == 8 && _Alignof(gm_t6htphat2tk14) == 1 && offsetof(gm_t6htphat2tk14, f0) == 0 && offsetof(gm_t6htphat2tk14, f1) == 2 && offsetof(gm_t6htphat2tk14, f2) == 4 && offsetof(gm_t6htphat2tk14, f3) == 6, "layout of `(BinOp, BinOp, BinOp, BinOp)`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_tb7u19loo3j87) == 24 && _Alignof(gm_tb7u19loo3j87) == 8 && offsetof(gm_tb7u19loo3j87, f0) == 0 && offsetof(gm_tb7u19loo3j87, f1) == 16, "layout of `?(len: u64, elem: Ty)`");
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
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; unsigned __int128 v1; } f1; } gm_t8carr7mku484;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; uint8_t v1; } f1; } gm_tsg40glpvq01o;
typedef struct { uint8_t f0; uint8_t p1[15]; union { gm_t39uai1ajk3qv v0; gm_t6evimt84lndq v1; } f1; } gm_ttk92ufj2f6eh;
_Static_assert(sizeof(gm_t26jhpkpc0sda) == 112 && _Alignof(gm_t26jhpkpc0sda) == 16 && offsetof(gm_t26jhpkpc0sda, f0) == 0 && offsetof(gm_t26jhpkpc0sda, f1) == 16, "layout of `Flow!f64`");
_Static_assert(sizeof(gm_t8carr7mku484) == 112 && _Alignof(gm_t8carr7mku484) == 16 && offsetof(gm_t8carr7mku484, f0) == 0 && offsetof(gm_t8carr7mku484, f1) == 16, "layout of `Flow!u128`");
_Static_assert(sizeof(gm_tsg40glpvq01o) == 112 && _Alignof(gm_tsg40glpvq01o) == 16 && offsetof(gm_tsg40glpvq01o, f0) == 0 && offsetof(gm_tsg40glpvq01o, f1) == 16, "layout of `Flow!bool`");
_Static_assert(sizeof(gm_ttk92ufj2f6eh) == 112 && _Alignof(gm_ttk92ufj2f6eh) == 16 && offsetof(gm_ttk92ufj2f6eh, f0) == 0 && offsetof(gm_ttk92ufj2f6eh, f1) == 16, "layout of `Flow!Value`");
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
struct gm_fr_big_of_1cq0qao {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_bigint_i128_p6m54kv {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* i */
    gm_ta24rd13gupia ret;
};
struct gm_fr_binary_fmoblrg {
    gm_frame h;
    gm_t6evimt84lndq l2; /* a */
    gm_t6evimt84lndq l3; /* b */
    gm_trqfvmjtt4sij l9; /* out */
    gm_t6evimt84lndq l13; /* x */
    gm_t6evimt84lndq l14; /* y */
    gm_ttk92ufj2f6eh ret;
};
struct gm_fr_bits128_jigkui4 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    unsigned __int128 ret;
};
struct gm_fr_cmp_9aseneh {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* a */
    gm_t5sshbe29di0m l1; /* b */
    int32_t ret;
};
struct gm_fr_cmp_i1knrgu {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    int32_t ret;
};
struct gm_fr_coerce_fesnqv4 {
    gm_frame h;
    gm_t6evimt84lndq l4; /* v */
    gm_ttk92ufj2f6eh ret;
};
struct gm_fr_compare_uncu8t8 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    gm_tbci5ospk5nnn l1; /* b */
    int32_t ret;
};
struct gm_fr_convert_value_v1i8v3i {
    gm_frame h;
    gm_t6evimt84lndq l1; /* v */
    gm_ttk92ufj2f6eh ret;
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
struct gm_fr_div_f0qrfbr {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* q */
    gm_tbil905j7kv47 ret;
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
struct gm_fr_extend_ll5819n {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_fit_8hvi4bv {
    gm_frame h;
    gm_tbil905j7kv47 l1; /* exact */
    gm_t5sshbe29di0m l6; /* r */
    gm_t8carr7mku484 ret;
};
struct gm_fr_fit_small_7o94i8v {
    gm_frame h;
    gm_t8carr7mku484 ret;
};
struct gm_fr_float_exact_1g17c6c {
    gm_frame h;
    gm_tbil905j7kv47 l6; /* num */
    gm_t4i3pu9sf6271 ret;
};
struct gm_fr_float_rem_24loign {
    gm_frame h;
    gm_t5sshbe29di0m l2; /* a */
    gm_t5sshbe29di0m l3; /* b */
    gm_t5sshbe29di0m l4; /* q */
    gm_tbil905j7kv47 l5; /* t */
    gm_t5sshbe29di0m l6; /* r */
    double ret;
};
struct gm_fr_float_to_int_sf4dap7 {
    gm_frame h;
    gm_t5sshbe29di0m l4; /* q */
    gm_tbil905j7kv47 l5; /* fl */
    gm_t5sshbe29di0m l6; /* frac */
    gm_tbil905j7kv47 l7; /* i */
    gm_t5sshbe29di0m l9; /* half */
    gm_t5sshbe29di0m l11; /* r */
    gm_tttf9il9dihkp ret;
};
struct gm_fr_format_0fuesvo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_eruojoe {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_from_i128_1n0s49q {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_from_i128_h0hht4t {
    gm_frame h;
    gm_tbci5ospk5nnn l1; /* z */
    gm_tbci5ospk5nnn ret;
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
struct gm_fr_int_info_2r9qb5n {
    gm_frame h;
    gm_ttovhfee8mf28 ret;
};
struct gm_fr_int_op_jnafd2a {
    gm_frame h;
    gm_tbil905j7kv47 l16; /* a */
    gm_tbil905j7kv47 l17; /* c */
    gm_tbil905j7kv47 l18; /* exact */
    gm_tbil905j7kv47 l25; /* a */
    gm_tbil905j7kv47 l26; /* c */
    gm_tbil905j7kv47 l27; /* exact */
    gm_t8carr7mku484 ret;
};
struct gm_fr_int_range_hue3vms {
    gm_frame h;
    gm_tbil905j7kv47 l3; /* half */
    gm_t5sshbe29di0m ret;
};
struct gm_fr_int_value_6hmh8tj {
    gm_frame h;
    __int128 ret;
};
struct gm_fr_is_even_3kgcpjs {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint8_t ret;
};
struct gm_fr_is_even_4v1r7i5 {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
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
struct gm_fr_mask_gbhl4hp {
    gm_frame h;
    unsigned __int128 ret;
};
struct gm_fr_mul_nfj5rjv {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_mul_od1e7nd {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* a */
    gm_t5sshbe29di0m l1; /* b */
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
struct gm_fr_printer_h7jigd7 {
    gm_frame h;
    gm_tmm67r2c94d5j ret;
};
struct gm_fr_ptr_bits_glps5i7 {
    gm_frame h;
    uint32_t ret;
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
struct gm_fr_round_float_saju9fu {
    gm_frame h;
    gm_t26jhpkpc0sda ret;
};
struct gm_fr_scalar_binary_bvc65kt {
    gm_frame h;
    gm_t6evimt84lndq l2; /* a */
    gm_t6evimt84lndq l3; /* b */
    gm_ttk92ufj2f6eh ret;
};
struct gm_fr_shl_qqecl81 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_show_8uijkbs {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_show_kmjeh8s {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* out */
    gm_b16_8 ret;
};
struct gm_fr_sign_ifheigi {
    gm_frame h;
    gm_tbci5ospk5nnn l0; /* a */
    int32_t ret;
};
struct gm_fr_sub_mler6q8 {
    gm_frame h;
    gm_t5sshbe29di0m l0; /* a */
    gm_t5sshbe29di0m l1; /* b */
    gm_t5sshbe29di0m ret;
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
struct gm_fr_to_i128_o7ud1ue {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_ta24rd13gupia ret;
};
struct gm_fr_trap_jftbss6 {
    gm_frame h;
    gm_t39uai1ajk3qv ret;
};
struct gm_fr_unary_19d8qg7 {
    gm_frame h;
    gm_t6evimt84lndq l4; /* v */
    gm_trqfvmjtt4sij l7; /* out */
    gm_t6evimt84lndq l10; /* el */
    gm_ttk92ufj2f6eh ret;
};
struct gm_fr_unary_value_vi7cs6u {
    gm_frame h;
    gm_t6evimt84lndq l2; /* v */
    gm_ttk92ufj2f6eh ret;
};
struct gm_fr_unsupported_2seq49l {
    gm_frame h;
    gm_t39uai1ajk3qv ret;
};
struct gm_fr_wrap_bt8r149 {
    gm_frame h;
    unsigned __int128 ret;
};
struct gm_fr_zero_s25l990 {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b);
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b);
inline bool gm_eqbqb4gb1d92_2(const uint8_t *a, const uint8_t *b);
inline bool gm_eqehhdtpeti1(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) void gm_f_add_420lj6o(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_add_420lj6o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_append_sajo2rq_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_big_of_1cq0qao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
inline __attribute__((aligned(4))) void gm_f_bigint_i128_p6m54kv(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_ta24rd13gupia gm_f_bigint_i128_p6m54kv_c(gm_tbil905j7kv47 a0);
__attribute__((aligned(4))) void gm_f_binary_fmoblrg(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) void gm_f_binary_fmoblrg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) gm_b16_8 gm_f_binop_symbol_9ijp0eo(gm_ts6oqppjh0ba3 a0);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_bits128_jigkui4(const void * a0);
inline __attribute__((aligned(4))) int32_t gm_f_cmp_9aseneh(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) int32_t gm_f_cmp_9aseneh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_coerce_fesnqv4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tmn7n0n9raou5 a1, void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_coerce_fesnqv4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tmn7n0n9raou5 a1, void * a2, void * a3);
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_convert_value_v1i8v3i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
__attribute__((aligned(4))) void gm_f_convert_value_v1i8v3i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
__attribute__((aligned(4))) void gm_f_div_d8sd4qc(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_div_d8sd4qc_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_div_f0qrfbr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_div_f0qrfbr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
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
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_equal_78mfdqc(const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_equal_hinsj77(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_equal_hinsj77_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_eval_2vbtp1v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) void gm_f_eval_2vbtp1v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_ll5819n_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) uint16_t gm_f_f16_bits_2us9irg(double a0);
__attribute__((aligned(4))) double gm_f_f16_value_42vkfhl(uint16_t a0);
__attribute__((aligned(4))) void gm_f_fit_8hvi4bv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_fit_8hvi4bv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_fit_small_7o94i8v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, __int128 a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_fit_small_7o94i8v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, __int128 a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5);
__attribute__((aligned(4))) void gm_f_float_exact_1g17c6c(void *gm_out, void *env, gm_node *cx, gm_node *inst, double a0);
__attribute__((aligned(4))) void gm_f_float_exact_1g17c6c_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, double a0);
__attribute__((aligned(4))) double gm_f_float_rem_24loign(void *env, gm_node *cx, gm_node *inst, double a0, double a1);
__attribute__((aligned(4))) double gm_f_float_rem_24loign_sso7d0d(void *env, gm_node *cx, gm_node *inst, double a0, double a1);
__attribute__((aligned(4))) void gm_f_float_to_int_sf4dap7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, double a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3);
__attribute__((aligned(4))) void gm_f_float_to_int_sf4dap7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, double a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0fuesvo(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0fuesvo_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eruojoe(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eruojoe_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_nb73kt4(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_nb73kt4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_i128_1n0s49q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_i128_h0hht4t(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_i128_h0hht4t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0);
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
__attribute__((aligned(4))) gm_ttovhfee8mf28 gm_f_int_info_2r9qb5n(void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_int_op_jnafd2a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, unsigned __int128 a2, unsigned __int128 a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) void gm_f_int_op_jnafd2a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, unsigned __int128 a2, unsigned __int128 a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) void gm_f_int_range_hue3vms(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_int_range_hue3vms_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __int128 gm_f_int_value_6hmh8tj(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2);
inline __attribute__((aligned(4))) uint8_t gm_f_is_even_3kgcpjs(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_even_4v1r7i5(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_k87pp3n(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_negative_rb46l9j(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_5aept6u(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_8tcct9o(const void * a0);
inline __attribute__((aligned(4))) uint8_t gm_f_is_zero_clc4rna(const void * a0);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_less_d82rkss(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_less_d82rkss_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_0202sdh_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_j8jr9cr(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_j8jr9cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_4n5ua3o(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) unsigned __int128 gm_f_mask_gbhl4hp(uint32_t a0);
inline __attribute__((aligned(4))) void gm_f_mul_nfj5rjv(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_mul_nfj5rjv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mul_nvid5c7(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_mul_nvid5c7_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_mul_od1e7nd(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_mul_od1e7nd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_qphmfdv(void * a0);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_new_2jv6hag(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_new_2jv6hag_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_68mi004(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_68mi004_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_70le0lp(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_70le0lp_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lcff781(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, const void * a1);
__attribute__((aligned(4))) void * gm_f_new_lcff781_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, const void * a1);
__attribute__((aligned(4))) void gm_f_norm_2c73j8u(void * a0);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_printer_h7jigd7(void *gm_out, void * a0, void * a1);
inline __attribute__((aligned(4))) uint32_t gm_f_ptr_bits_glps5i7(void * a0);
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
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_rem_ib4l1vl_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) void gm_f_round_float_saju9fu(void *gm_out, void * a0, double a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) gm_t26jhpkpc0sda gm_f_round_float_saju9fu_c(void * a0, double a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) void gm_f_scalar_binary_bvc65kt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) void gm_f_scalar_binary_bvc65kt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_8uijkbs_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_kmjeh8s_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
inline __attribute__((aligned(4))) int32_t gm_f_sign_ifheigi(const void * a0);
__attribute__((aligned(4))) uint32_t gm_f_spread_variant_mrep8bh(void * a0, gm_csguankko4lmhd a1, gm_csguankko4lmhd a2, uint64_t a3);
inline __attribute__((aligned(4))) void gm_f_sub_mler6q8(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_mler6q8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) double gm_f_to_f64_4avhrht(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) double gm_f_to_f64_4avhrht_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_to_i128_4k46qfq(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) void gm_f_to_i128_o7ud1ue(void *gm_out, const void * a0);
inline __attribute__((aligned(4))) void gm_f_trap_jftbss6(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_trap_jftbss6_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tl874t2atnlh3 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_ty_vka2r8h_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) void gm_f_unary_19d8qg7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_unary_19d8qg7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, void * a3);
__attribute__((aligned(4))) void gm_f_unary_value_vi7cs6u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
__attribute__((aligned(4))) void gm_f_unary_value_vi7cs6u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4);
inline __attribute__((aligned(4))) void gm_f_unsupported_2seq49l(void *gm_out, void * a0, gm_cseahvg8v7p0vs a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_vector_parts_crrfopm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) unsigned __int128 gm_f_wrap_bt8r149(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2);
__attribute__((aligned(4))) unsigned __int128 gm_f_wrap_u128_tai5qlf(const void * a0);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern const gm_k45m1fj9528_t gm_k45m1fj9528[1] __attribute__((aligned(8)));
extern const gm_kentopp0l8q_t gm_kentopp0l8q[1] __attribute__((aligned(8)));
extern const gm_kjte1ilffc5_t gm_kjte1ilffc5[1] __attribute__((aligned(8)));
extern const gm_klgvvagp4ub_t gm_klgvvagp4ub[1] __attribute__((aligned(8)));
extern const gm_klr3j69lj9a_t gm_klr3j69lj9a[1] __attribute__((aligned(8)));
extern const gm_kmfdnu2ouj4_t gm_kmfdnu2ouj4[1] __attribute__((aligned(8)));
extern const gm_ktbnd3fuoao_t gm_ktbnd3fuoao[1] __attribute__((aligned(8)));
extern const gm_kvi5lob0ltm_t gm_kvi5lob0ltm[1] __attribute__((aligned(8)));
extern const uint8_t gm_s0dggtblbl7jq[30];
extern const uint8_t gm_s0q6kpmhsprri[33];
extern const uint8_t gm_s3385032lmmqq[24];
extern const uint8_t gm_s5k1c58je5d4s[25];
extern const uint8_t gm_sbsu8rcurukea[25];
extern const uint8_t gm_skolmnfc0ccbd[2];
extern const uint8_t gm_slf2kl43ogurh[17];
extern const uint8_t gm_sllgvbfukep8p[24];
extern const uint8_t gm_sqe4aodms9tfs[14];
extern const uint8_t gm_sqh0568fl8oao[14];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src4o48ksu43djd[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcoov8ipalkii5[];
extern const char gm_srcrgc9bkquf6nr[];
extern const char gm_srcue4ionbe9lgh[];
extern const gm_tmpl gm_tplgqr018o660ue;
extern const gm_tmpl gm_tplrpvalpqjvipe;
inline bool gm_eq467d5cm1d5(const uint8_t *a, const uint8_t *b) {
    return GM_LD(uint32_t, a) == GM_LD(uint32_t, b);
}
inline bool gm_eq9m6mvtmgde(const uint8_t *a, const uint8_t *b) {
    if (!gm_eq467d5cm1d5(a + 0, b + 0)) return false;
    return true;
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
inline __attribute__((aligned(4))) void gm_f_bigint_i128_p6m54kv(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_bigint_i128_p6m54kv F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a0));
    gm_f_to_i128_o7ud1ue((void *)&(*(gm_ta24rd13gupia *)gm_out), &t2);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
inline __attribute__((aligned(4))) int32_t gm_f_cmp_9aseneh(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_cmp_9aseneh F;
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbil905j7kv47 t2;
    gm_f_mul_nfj5rjv((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)a1) + 48)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t3;
    gm_f_mul_nfj5rjv((void *)&t3, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)a0) + 48)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    int32_t t4 = gm_f_cmp_i1knrgu(&t2, &t3);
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
inline __attribute__((aligned(4))) int32_t gm_f_cmp_9aseneh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_cmp_9aseneh F;
    GM_STACK_CHECK(&F, 108u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbil905j7kv47 t2;
    gm_f_mul_nfj5rjv_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)a1) + 48)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t3;
    gm_f_mul_nfj5rjv_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)a0) + 48)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    int32_t t4 = gm_f_cmp_i1knrgu(&t2, &t3);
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
inline __attribute__((aligned(4))) void gm_f_div_f0qrfbr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_f0qrfbr F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_t5sshbe29di0m gm_l3;
    {
        gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
        gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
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
inline __attribute__((aligned(4))) void gm_f_div_f0qrfbr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_div_f0qrfbr F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_t5sshbe29di0m gm_l3;
    {
        gm_tbil905j7kv47 t2 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l0));
        gm_tbil905j7kv47 t3 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)a1));
        gm_f_div_rem_sc09dcc_sso7d0d((void *)&gm_l3, (void *)NULL, cx, NULL, &t2, &t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0fuesvo(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0fuesvo F;
    gm_t7a4aqr549lb5 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0q6kpmhsprri));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_nb73kt4((void *)NULL, cx, NULL, &(*(gm_t7a4aqr549lb5 *)((uint8_t *)a0)), ((void *)&gm_tplrpvalpqjvipe), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0fuesvo_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_0fuesvo F;
    gm_t7a4aqr549lb5 gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s0q6kpmhsprri));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(32));
    gm_b16_8 t3 = gm_f_format_nb73kt4_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t7a4aqr549lb5 *)((uint8_t *)a0)), ((void *)&gm_tplrpvalpqjvipe), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eruojoe(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_eruojoe F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5k1c58je5d4s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgqr018o660ue), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_eruojoe_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_eruojoe F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s5k1c58je5d4s));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(24));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplgqr018o660ue), t3);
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
inline __attribute__((aligned(4))) void gm_f_from_i128_h0hht4t(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_h0hht4t F;
    __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 121u);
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
    __int128 t4 = gm_l0;
    unsigned __int128 t5 = (t4 > ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) ? (unsigned __int128)t4 - (unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) : (unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t4);
    gm_b0_1 t6 = gm_f_set_magnitude_5v6iov4((void *)NULL, cx, NULL, t3, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    __int128 t7 = gm_l0;
    uint8_t t8 = (t7 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
    GM_ST(uint8_t, ((uint8_t *)&F.l1), t8);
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
inline __attribute__((aligned(4))) void gm_f_from_i128_h0hht4t_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, __int128 a0) {
    struct gm_fr_from_i128_h0hht4t F;
    __int128 gm_l0; /* x */
    GM_STACK_CHECK(&F, 121u);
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
    __int128 t4 = gm_l0;
    unsigned __int128 t5 = (t4 > ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) ? (unsigned __int128)t4 - (unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) : (unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)) - (unsigned __int128)t4);
    gm_b0_1 t6 = gm_f_set_magnitude_5v6iov4_sso7d0d((void *)NULL, cx, NULL, t3, t5);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    __int128 t7 = gm_l0;
    uint8_t t8 = (t7 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
    GM_ST(uint8_t, ((uint8_t *)&F.l1), t8);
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
inline __attribute__((aligned(4))) uint8_t gm_f_is_even_3kgcpjs(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_even_3kgcpjs F;
    GM_STACK_CHECK_SHALLOW(&F, 3u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t t2 = gm_f_is_even_4v1r7i5(&(*(gm_tbci5ospk5nnn *)((uint8_t *)a0)));
    F.ret = t2;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_even_4v1r7i5(const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_even_4v1r7i5 F;
    GM_STACK_CHECK_SHALLOW(&F, 46u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    uint8_t gm_l1;
    uint64_t t2 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
    uint8_t t3 = ((t2 == ((uint64_t)0ULL)));
    if (t3) {
        gm_l1 = ((uint8_t)1);
    } else {
        void * t4 = GM_LD(void *, (((uint8_t *)a0) + 8));
        uint64_t t5 = GM_LD(uint64_t, ((((uint8_t *)a0) + 8) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t5)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t5, gm_srcoov8ipalkii5, 155, 58);
        uint64_t t6 = GM_LD(uint64_t, (((uint8_t *)t4) + (uintptr_t)((uint64_t)0ULL) * 8));
        uint64_t t7 = (uint64_t)(t6 & ((uint64_t)1ULL));
        uint8_t t8 = ((t7 == ((uint64_t)0ULL)));
        gm_l1 = t8;
    }
    uint8_t t9 = gm_l1;
    F.ret = t9;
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
inline __attribute__((aligned(4))) void gm_f_mul_nfj5rjv(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_mul_nfj5rjv F;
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
        gm_b0_1 t4 = gm_f_mul_nvid5c7((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) void gm_f_mul_nfj5rjv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_mul_nfj5rjv F;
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
        gm_b0_1 t4 = gm_f_mul_nvid5c7_sso7d0d((void *)NULL, cx, NULL, t3, &(*(gm_tbci5ospk5nnn *)((uint8_t *)a1)));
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
inline __attribute__((aligned(4))) void gm_f_mul_od1e7nd(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_mul_od1e7nd F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbil905j7kv47 t2;
    gm_f_mul_nfj5rjv((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)), &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t3;
    gm_f_mul_nfj5rjv((void *)&t3, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)(((uint8_t *)a0) + 48)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)a1) + 48)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_new_2jv6hag((void *)&(*(gm_t5sshbe29di0m *)gm_out), (void *)NULL, cx, NULL, &t2, &t3);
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
inline __attribute__((aligned(4))) void gm_f_mul_od1e7nd_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_mul_od1e7nd F;
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbil905j7kv47 t2;
    gm_f_mul_nfj5rjv_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)), &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t3;
    gm_f_mul_nfj5rjv_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)(((uint8_t *)a0) + 48)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)a1) + 48)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_new_2jv6hag_sso7d0d((void *)&(*(gm_t5sshbe29di0m *)gm_out), (void *)NULL, cx, NULL, &t2, &t3);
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
inline __attribute__((aligned(4))) uint32_t gm_f_ptr_bits_glps5i7(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ptr_bits_glps5i7 F;
    void * gm_l0; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 44u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    void * t2 = gm_l0;
    uint64_t t3 = GM_LD(uint64_t, ((uint8_t *)t2));
    uint64_t r4; bool o5 = __builtin_mul_overflow(t3, ((uint64_t)8ULL), &r4);
    if (o5) gm_trap("integer overflow in `*`", gm_src4o48ksu43djd, 86, 49);
    uint64_t t6 = r4;
    if (!((uint64_t)(t6) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src4o48ksu43djd, 86, 48);
    uint32_t t7 = (uint32_t)t6;
    F.ret = t7;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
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
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shl_qqecl81 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    uint64_t t4 = gm_l1;
    uint64_t t5 = (uint64_t)t4;
    gm_b0_1 t6 = gm_f_shl_c49pt9m((void *)NULL, cx, NULL, t3, t5);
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
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1) {
    struct gm_fr_shl_qqecl81 F;
    uint64_t gm_l1; /* n */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    gm_l1 = a1;
    {
        gm_tbil905j7kv47 t2;
        gm_f_copy_pmkg67r_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t2;
    }
    void * t3 = (void *)((uint8_t *)&F.l2);
    uint64_t t4 = gm_l1;
    uint64_t t5 = (uint64_t)t4;
    gm_b0_1 t6 = gm_f_shl_c49pt9m_sso7d0d((void *)NULL, cx, NULL, t3, t5);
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
inline __attribute__((aligned(4))) void gm_f_sub_mler6q8(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_sub_mler6q8 F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbil905j7kv47 t2;
    gm_f_mul_nfj5rjv((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)a1) + 48)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t3;
    gm_f_mul_nfj5rjv((void *)&t3, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)a0) + 48)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t4;
    gm_f_sub_pktm5cr((void *)&t4, (void *)NULL, cx, NULL, &t2, &t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t5;
    gm_f_mul_nfj5rjv((void *)&t5, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)(((uint8_t *)a0) + 48)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)a1) + 48)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_new_2jv6hag((void *)&(*(gm_t5sshbe29di0m *)gm_out), (void *)NULL, cx, NULL, &t4, &t5);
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
inline __attribute__((aligned(4))) void gm_f_sub_mler6q8_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1) {
    struct gm_fr_sub_mler6q8 F;
    GM_STACK_CHECK(&F, 192u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbil905j7kv47 t2;
    gm_f_mul_nfj5rjv_sso7d0d((void *)&t2, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a0)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)a1) + 48)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t3;
    gm_f_mul_nfj5rjv_sso7d0d((void *)&t3, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)a1)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)a0) + 48)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t4;
    gm_f_sub_pktm5cr_sso7d0d((void *)&t4, (void *)NULL, cx, NULL, &t2, &t3);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_tbil905j7kv47 t5;
    gm_f_mul_nfj5rjv_sso7d0d((void *)&t5, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)(((uint8_t *)a0) + 48)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)a1) + 48)));
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_f_new_2jv6hag_sso7d0d((void *)&(*(gm_t5sshbe29di0m *)gm_out), (void *)NULL, cx, NULL, &t4, &t5);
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
inline __attribute__((aligned(4))) void gm_f_to_i128_o7ud1ue(void *gm_out, const void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_to_i128_o7ud1ue F;
    GM_STACK_CHECK_SHALLOW(&F, 48u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_tbci5ospk5nnn t2 = GM_LD(gm_tbci5ospk5nnn, ((uint8_t *)a0));
    gm_f_to_i128_4k46qfq((void *)&(*(gm_ta24rd13gupia *)gm_out), &t2);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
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
extern __attribute__((aligned(4))) void gm_f_big_of_1cq0qao(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
extern __attribute__((aligned(4))) void gm_f_big_of_1cq0qao_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1, gm_t88rcucg1b7uk a2);
extern __attribute__((aligned(4))) void gm_f_bigint_i128_p6m54kv(void *gm_out, const void * a0);
__attribute__((aligned(4))) gm_ta24rd13gupia gm_f_bigint_i128_p6m54kv_c(gm_tbil905j7kv47 a0) { gm_ta24rd13gupia gm_r; gm_f_bigint_i128_p6m54kv(&gm_r, &a0); return gm_r; }
__attribute__((aligned(4))) void gm_f_binary_fmoblrg(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_binary_fmoblrg F;
    void * gm_l0; /* m */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    gm_t88rcucg1b7uk gm_l4; /* lt */
    gm_t88rcucg1b7uk gm_l5; /* rt */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_tlcm4lvu3g1a8 gm_l7; /* lp */
    void * gm_l8; /* xa */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    void * gm_l15; /* ya */
    gm_t88rcucg1b7uk gm_l16; /* rlane */
    GM_STACK_CHECK(&F, 1236u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_tb7u19loo3j87 gm_l17;
    gm_thf8as07kj3uj gm_l18;
    uint8_t gm_l19;
    gm_tb7u19loo3j87 gm_l20;
    gm_ttk92ufj2f6eh gm_l21;
    {
        {
            void * t16 = gm_l0;
            void * t17 = GM_LD(void *, ((uint8_t *)t16));
            void * t18 = (void *)(((uint8_t *)t17) + 8);
            gm_t88rcucg1b7uk t19 = gm_l4;
            gm_f_vector_parts_crrfopm((void *)&gm_l17, t18, GM_CONV(gm_csguankko4lmhd, t19));
            uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
            if (!t20) {
                goto gm_lb2;
            }
            gm_tlcm4lvu3g1a8 t21 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l17));
            gm_l7 = t21;
            {
                {
                    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)3ULL));
                    if (!t23) {
                        goto gm_lb4;
                    }
                    void * t24 = GM_LD(void *, (((uint8_t *)a2) + 16));
                    gm_l8 = t24;
                    {
                        gm_trqfvmjtt4sij t25;
                        gm_f_list_0202sdh_2((void *)&t25, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l9 = t25;
                    }
                    void * t26 = gm_l8;
                    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)t26));
                    gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
                    gm_l10 = t28;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t29 = gm_l11;
                            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t31 = (t29 < t30);
                            if (!t31) {
                                goto gm_lb5;
                            }
                            {
                                {
                                    uint64_t t32 = gm_l11;
                                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                    uint64_t t35 = gm_l11;
                                    gm_t6evimt84lndq t36 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t33) + (uintptr_t)t35 * 48));
                                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 8, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l18 + 0), t32);
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l18 + 16), t36);
                                }
                                {
                                    {
                                        uint64_t t37 = GM_LD(uint64_t, ((uint8_t *)&gm_l18));
                                        gm_l12 = t37;
                                        {
                                            memmove(((uint8_t *)&F.l13), (((uint8_t *)&gm_l18) + 16), 48);
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l14), ((uint8_t *)a3), 48);
                                        }
                                        {
                                            {
                                                uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)a3) + 0));
                                                uint8_t t39 = (uint8_t)(t38 == ((uint8_t)3ULL));
                                                if (!t39) {
                                                    goto gm_lb11;
                                                }
                                                void * t40 = GM_LD(void *, (((uint8_t *)a3) + 16));
                                                gm_l15 = t40;
                                                void * t41 = gm_l15;
                                                void * t42 = GM_LD(void *, ((uint8_t *)t41));
                                                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)t41) + 8));
                                                uint64_t t44 = gm_l12;
                                                if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_srcue4ionbe9lgh, 109, 35);
                                                memmove(((uint8_t *)&F.l14), (((uint8_t *)t42) + (uintptr_t)t44 * 48), 48);
                                                goto gm_lb10;
                                            }
gm_lb11:;
                                        }
gm_lb10:;
                                        {
                                            void * t45 = gm_l0;
                                            void * t46 = GM_LD(void *, ((uint8_t *)t45));
                                            void * t47 = (void *)(((uint8_t *)t46) + 8);
                                            gm_t88rcucg1b7uk t48 = gm_l5;
                                            gm_f_vector_parts_crrfopm((void *)&gm_l20, t47, GM_CONV(gm_csguankko4lmhd, t48));
                                        }
                                        {
                                            {
                                                uint8_t t49 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                                                if (t49) {
                                                    goto gm_lb13;
                                                }
                                                gm_l19 = ((uint8_t)0);
                                                goto gm_lb12;
                                            }
gm_lb13:;
                                            {
                                                gm_l19 = ((uint8_t)1);
                                                goto gm_lb12;
                                            }
gm_lb14:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 110, 25);
                                        }
gm_lb12:;
                                        uint8_t t50 = gm_l19;
                                        if (t50) {
                                            gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
                                            gm_l16 = t51;
                                        } else {
                                            gm_t88rcucg1b7uk t52 = gm_l5;
                                            gm_l16 = t52;
                                        }
                                        {
                                            void * t53 = (void *)((uint8_t *)&F.l9);
                                            void * t54 = gm_l0;
                                            gm_ts6oqppjh0ba3 t55 = gm_l1;
                                            gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
                                            gm_t88rcucg1b7uk t57 = gm_l16;
                                            gm_tl874t2atnlh3 t58 = gm_l6;
                                            gm_t6evimt84lndq t59 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l13));
                                            gm_t6evimt84lndq t60 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l14));
                                            gm_f_scalar_binary_bvc65kt((void *)&gm_l21, (void *)NULL, cx, NULL, t54, t55, &t59, &t60, t56, t57, t58);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t61 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                                            if (t61) {
                                            } else {
                                                gm_t39uai1ajk3qv t62 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l21) + 16));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t62);
                                                goto gm_fdone;
                                            }
                                            gm_b0_1 t63 = gm_f_push_0pgacsj_2((void *)NULL, cx, NULL, t53, &(*(gm_t6evimt84lndq *)(((uint8_t *)&gm_l21) + 16)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 107, 9);
                                }
gm_lb8:;
                            }
gm_lb7:;
                            uint64_t t64 = gm_l11;
                            uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                            gm_l11 = t65;
                        }
                    }
gm_lb5:;
                    {
                        gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                        gm_tnpifv20irnph t67;
                        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t66);
                        void * t68 = gm_f_new_lcff781((void *)NULL, cx, NULL, t67, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kvi5lob0ltm)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6evimt84lndq t69;
                        memset(&t69, 0, sizeof t69);
                        GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)3ULL));
                        GM_ST(void *, ((uint8_t *)&t69 + 16), t68);
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t69);
                        goto gm_fdone;
                    }
                }
gm_lb4:;
                {
                    void * t70 = gm_l0;
                    gm_tl874t2atnlh3 t71 = gm_l6;
                    gm_b16_8 t72;
                    GM_ST(void *, (uint8_t *)&t72, (void *)(gm_s0dggtblbl7jq));
                    GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(29));
                    gm_t39uai1ajk3qv t73;
                    gm_f_unsupported_2seq49l((void *)&t73, t70, GM_CONV(gm_cseahvg8v7p0vs, t71), t72);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t73);
                    goto gm_fdone;
                }
            }
gm_lb3:;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t74 = gm_l0;
        gm_ts6oqppjh0ba3 t75 = gm_l1;
        gm_t88rcucg1b7uk t76 = gm_l4;
        gm_t88rcucg1b7uk t77 = gm_l5;
        gm_tl874t2atnlh3 t78 = gm_l6;
        gm_t6evimt84lndq t79 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
        gm_t6evimt84lndq t80 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a3));
        gm_f_scalar_binary_bvc65kt((void *)&(*(gm_ttk92ufj2f6eh *)gm_out), (void *)NULL, cx, NULL, t74, t75, &t79, &t80, t76, t77, t78);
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
__attribute__((aligned(4))) void gm_f_binary_fmoblrg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_binary_fmoblrg F;
    void * gm_l0; /* m */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    gm_t88rcucg1b7uk gm_l4; /* lt */
    gm_t88rcucg1b7uk gm_l5; /* rt */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_tlcm4lvu3g1a8 gm_l7; /* lp */
    void * gm_l8; /* xa */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint64_t gm_l12; /* i */
    void * gm_l15; /* ya */
    gm_t88rcucg1b7uk gm_l16; /* rlane */
    GM_STACK_CHECK(&F, 1236u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    gm_tb7u19loo3j87 gm_l17;
    gm_thf8as07kj3uj gm_l18;
    uint8_t gm_l19;
    gm_tb7u19loo3j87 gm_l20;
    gm_ttk92ufj2f6eh gm_l21;
    {
        {
            void * t16 = gm_l0;
            void * t17 = GM_LD(void *, ((uint8_t *)t16));
            void * t18 = (void *)(((uint8_t *)t17) + 8);
            gm_t88rcucg1b7uk t19 = gm_l4;
            gm_f_vector_parts_crrfopm((void *)&gm_l17, t18, GM_CONV(gm_csguankko4lmhd, t19));
            uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l17))[16] != 0);
            if (!t20) {
                goto gm_lb2;
            }
            gm_tlcm4lvu3g1a8 t21 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l17));
            gm_l7 = t21;
            {
                {
                    uint8_t t22 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t23 = (uint8_t)(t22 == ((uint8_t)3ULL));
                    if (!t23) {
                        goto gm_lb4;
                    }
                    void * t24 = GM_LD(void *, (((uint8_t *)a2) + 16));
                    gm_l8 = t24;
                    {
                        gm_trqfvmjtt4sij t25;
                        gm_f_list_0202sdh_2_sso7d0d((void *)&t25, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l9 = t25;
                    }
                    void * t26 = gm_l8;
                    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)t26));
                    gm_b16_8 t28 = GM_LD(gm_b16_8, ((uint8_t *)&t27));
                    gm_l10 = t28;
                    gm_l11 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t29 = gm_l11;
                            uint64_t t30 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                            uint8_t t31 = (t29 < t30);
                            if (!t31) {
                                goto gm_lb5;
                            }
                            {
                                {
                                    uint64_t t32 = gm_l11;
                                    void * t33 = GM_LD(void *, ((uint8_t *)&gm_l10));
                                    uint64_t t34 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                                    uint64_t t35 = gm_l11;
                                    gm_t6evimt84lndq t36 = GM_LD(gm_t6evimt84lndq, (((uint8_t *)t33) + (uintptr_t)t35 * 48));
                                    GM_ST(uint64_t, (uint8_t *)&gm_l18 + 8, 0);
                                    GM_ST(uint64_t, ((uint8_t *)&gm_l18 + 0), t32);
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l18 + 16), t36);
                                }
                                {
                                    {
                                        uint64_t t37 = GM_LD(uint64_t, ((uint8_t *)&gm_l18));
                                        gm_l12 = t37;
                                        {
                                            memmove(((uint8_t *)&F.l13), (((uint8_t *)&gm_l18) + 16), 48);
                                        }
                                        {
                                            memmove(((uint8_t *)&F.l14), ((uint8_t *)a3), 48);
                                        }
                                        {
                                            {
                                                uint8_t t38 = GM_LD(uint8_t, (((uint8_t *)a3) + 0));
                                                uint8_t t39 = (uint8_t)(t38 == ((uint8_t)3ULL));
                                                if (!t39) {
                                                    goto gm_lb11;
                                                }
                                                void * t40 = GM_LD(void *, (((uint8_t *)a3) + 16));
                                                gm_l15 = t40;
                                                void * t41 = gm_l15;
                                                void * t42 = GM_LD(void *, ((uint8_t *)t41));
                                                uint64_t t43 = GM_LD(uint64_t, (((uint8_t *)t41) + 8));
                                                uint64_t t44 = gm_l12;
                                                if ((uintptr_t)t44 >= (uintptr_t)(t43)) gm_trap_index((uintptr_t)t44, t43, gm_srcue4ionbe9lgh, 109, 35);
                                                memmove(((uint8_t *)&F.l14), (((uint8_t *)t42) + (uintptr_t)t44 * 48), 48);
                                                goto gm_lb10;
                                            }
gm_lb11:;
                                        }
gm_lb10:;
                                        {
                                            void * t45 = gm_l0;
                                            void * t46 = GM_LD(void *, ((uint8_t *)t45));
                                            void * t47 = (void *)(((uint8_t *)t46) + 8);
                                            gm_t88rcucg1b7uk t48 = gm_l5;
                                            gm_f_vector_parts_crrfopm((void *)&gm_l20, t47, GM_CONV(gm_csguankko4lmhd, t48));
                                        }
                                        {
                                            {
                                                uint8_t t49 = (uint8_t)((((uint8_t *)&gm_l20))[16] != 0);
                                                if (t49) {
                                                    goto gm_lb13;
                                                }
                                                gm_l19 = ((uint8_t)0);
                                                goto gm_lb12;
                                            }
gm_lb13:;
                                            {
                                                gm_l19 = ((uint8_t)1);
                                                goto gm_lb12;
                                            }
gm_lb14:;
                                            gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 110, 25);
                                        }
gm_lb12:;
                                        uint8_t t50 = gm_l19;
                                        if (t50) {
                                            gm_t88rcucg1b7uk t51 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
                                            gm_l16 = t51;
                                        } else {
                                            gm_t88rcucg1b7uk t52 = gm_l5;
                                            gm_l16 = t52;
                                        }
                                        {
                                            void * t53 = (void *)((uint8_t *)&F.l9);
                                            void * t54 = gm_l0;
                                            gm_ts6oqppjh0ba3 t55 = gm_l1;
                                            gm_t88rcucg1b7uk t56 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l7) + 8));
                                            gm_t88rcucg1b7uk t57 = gm_l16;
                                            gm_tl874t2atnlh3 t58 = gm_l6;
                                            gm_t6evimt84lndq t59 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l13));
                                            gm_t6evimt84lndq t60 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l14));
                                            gm_f_scalar_binary_bvc65kt_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t54, t55, &t59, &t60, t56, t57, t58);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            uint8_t t61 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                                            if (t61) {
                                            } else {
                                                gm_t39uai1ajk3qv t62 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l21) + 16));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t62);
                                                goto gm_fdone;
                                            }
                                            gm_b0_1 t63 = gm_f_push_0pgacsj_2_sso7d0d((void *)NULL, cx, NULL, t53, &(*(gm_t6evimt84lndq *)(((uint8_t *)&gm_l21) + 16)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb8;
                                    }
gm_lb9:;
                                    gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 107, 9);
                                }
gm_lb8:;
                            }
gm_lb7:;
                            uint64_t t64 = gm_l11;
                            uint64_t t65 = (uint64_t)((uint64_t)t64 + (uint64_t)((uint64_t)1ULL));
                            gm_l11 = t65;
                        }
                    }
gm_lb5:;
                    {
                        gm_b16_8 t66 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                        gm_tnpifv20irnph t67;
                        GM_ST(gm_b16_8, ((uint8_t *)&t67 + 0), t66);
                        void * t68 = gm_f_new_lcff781_sso7d0d((void *)NULL, cx, NULL, t67, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kvi5lob0ltm)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6evimt84lndq t69;
                        memset(&t69, 0, sizeof t69);
                        GM_ST(uint8_t, ((uint8_t *)&t69 + 0), ((uint8_t)3ULL));
                        GM_ST(void *, ((uint8_t *)&t69 + 16), t68);
                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t69);
                        goto gm_fdone;
                    }
                }
gm_lb4:;
                {
                    void * t70 = gm_l0;
                    gm_tl874t2atnlh3 t71 = gm_l6;
                    gm_b16_8 t72;
                    GM_ST(void *, (uint8_t *)&t72, (void *)(gm_s0dggtblbl7jq));
                    GM_ST(uintptr_t, (uint8_t *)&t72 + 8, (uintptr_t)(29));
                    gm_t39uai1ajk3qv t73;
                    gm_f_unsupported_2seq49l((void *)&t73, t70, GM_CONV(gm_cseahvg8v7p0vs, t71), t72);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t73);
                    goto gm_fdone;
                }
            }
gm_lb3:;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t74 = gm_l0;
        gm_ts6oqppjh0ba3 t75 = gm_l1;
        gm_t88rcucg1b7uk t76 = gm_l4;
        gm_t88rcucg1b7uk t77 = gm_l5;
        gm_tl874t2atnlh3 t78 = gm_l6;
        gm_t6evimt84lndq t79 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
        gm_t6evimt84lndq t80 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a3));
        gm_f_scalar_binary_bvc65kt_sso7d0d((void *)&(*(gm_ttk92ufj2f6eh *)gm_out), (void *)NULL, cx, NULL, t74, t75, &t79, &t80, t76, t77, t78);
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
__attribute__((aligned(4))) void gm_f_coerce_fesnqv4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tmn7n0n9raou5 a1, void * a2, void * a3) {
    struct gm_fr_coerce_fesnqv4 F;
    void * gm_l0; /* m */
    gm_tmn7n0n9raou5 gm_l1; /* kind */
    void * gm_l2; /* x */
    void * gm_l3; /* e */
    unsigned __int128 gm_l5; /* bits */
    uint32_t gm_l6; /* i */
    void * gm_l7; /* p */
    uint32_t gm_l8; /* i */
    void * gm_l9; /* p */
    void * gm_l10; /* p */
    uint32_t gm_l11; /* i */
    void * gm_l12; /* q */
    gm_t88rcucg1b7uk gm_l13; /* ef */
    gm_t88rcucg1b7uk gm_l14; /* et */
    gm_tkaapcii86udk gm_l15; /* pl */
    gm_t88rcucg1b7uk gm_l16; /* pointee */
    uint64_t gm_l17; /* n */
    void * gm_l18; /* p */
    gm_t88rcucg1b7uk gm_l19; /* inner */
    gm_t88rcucg1b7uk gm_l20; /* from */
    GM_STACK_CHECK(&F, 4960u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_ttk92ufj2f6eh gm_l21;
    gm_ttk92ufj2f6eh gm_l22;
    gm_ttk92ufj2f6eh gm_l23;
    gm_ttk92ufj2f6eh gm_l24;
    gm_ttk92ufj2f6eh gm_l25;
    gm_ttk92ufj2f6eh gm_l26;
    gm_ttk92ufj2f6eh gm_l27;
    gm_ttk92ufj2f6eh gm_l28;
    gm_tlehlk3mrhb8h gm_l29;
    gm_ttk92ufj2f6eh gm_l30;
    gm_tlehlk3mrhb8h gm_l31;
    gm_ttk92ufj2f6eh gm_l32;
    gm_ttk92ufj2f6eh gm_l33;
    gm_tlehlk3mrhb8h gm_l34;
    gm_ttk92ufj2f6eh gm_l35;
    gm_tlehlk3mrhb8h gm_l36;
    gm_ttk92ufj2f6eh gm_l37;
    gm_ttk92ufj2f6eh gm_l38;
    gm_tlehlk3mrhb8h gm_l39;
    gm_ttk92ufj2f6eh gm_l40;
    gm_tlehlk3mrhb8h gm_l41;
    gm_ttk92ufj2f6eh gm_l42;
    {
        void * t45 = gm_l0;
        void * t46 = gm_l2;
        gm_f_eval_2vbtp1v((void *)&gm_l21, (void *)NULL, cx, NULL, t45, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t47 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
        if (t47) {
        } else {
            gm_t39uai1ajk3qv t48 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l21) + 16));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t48);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l21) + 16), 48);
        {
            {
                {
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)0ULL));
                    if (!t50) {
                        goto gm_lb2;
                    }
                    {
                        {
                            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)0ULL));
                            if (!t52) {
                                goto gm_lb4;
                            }
                            unsigned __int128 t53 = GM_LD(unsigned __int128, (((uint8_t *)&F.l4) + 16));
                            gm_l5 = t53;
                            {
                                void * t54 = gm_l0;
                                void * t55 = gm_l0;
                                unsigned __int128 t56 = gm_l5;
                                void * t57 = gm_l2;
                                gm_t88rcucg1b7uk t58 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t57));
                                __int128 t59 = gm_f_int_value_6hmh8tj(t55, t56, GM_CONV(gm_csguankko4lmhd, t58));
                                unsigned __int128 t60;
                                memset(&t60, 0, sizeof t60); memcpy(&t60, ((uint8_t *)&t59), sizeof t60 < 16 ? sizeof t60 : 16);
                                void * t61 = gm_l3;
                                gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t61));
                                unsigned __int128 t63 = gm_f_wrap_bt8r149(t54, t60, GM_CONV(gm_csguankko4lmhd, t62));
                                gm_t6evimt84lndq t64;
                                GM_ST(uint8_t, (uint8_t *)&t64 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t64 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t64 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t64 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t64 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t64 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t64 + 16), t63);
                                memset(&gm_l23, 0, sizeof gm_l23);
                                ((uint8_t *)&gm_l23)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l23 + 16), t64);
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            gm_t6evimt84lndq t65 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t65);
                            goto gm_fdone;
                        }
                        gm_l23 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb3:;
                    memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l23), 112);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t67 = (uint8_t)(t66 == ((uint8_t)1ULL));
                    if (!t67) {
                        goto gm_lb5;
                    }
                    {
                        gm_t6evimt84lndq t68 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                        memset(&gm_l22, 0, sizeof gm_l22);
                        ((uint8_t *)&gm_l22)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l22 + 16), t68);
                    }
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t70 = (uint8_t)(t69 == ((uint8_t)2ULL));
                    if (!t70) {
                        goto gm_lb6;
                    }
                    {
                        void * t71 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)&F.l4)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klr3j69lj9a)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6evimt84lndq t72;
                        memset(&t72, 0, sizeof t72);
                        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)7ULL));
                        GM_ST(void *, ((uint8_t *)&t72 + 16), t71);
                        memset(&gm_l22, 0, sizeof gm_l22);
                        ((uint8_t *)&gm_l22)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l22 + 16), t72);
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)3ULL));
                    if (!t74) {
                        goto gm_lb7;
                    }
                    {
                        void * t75 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)&F.l4)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klgvvagp4ub)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6evimt84lndq t76;
                        memset(&t76, 0, sizeof t76);
                        GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)8ULL));
                        GM_ST(void *, ((uint8_t *)&t76 + 16), t75);
                        memset(&gm_l22, 0, sizeof gm_l22);
                        ((uint8_t *)&gm_l22)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l22 + 16), t76);
                    }
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t78 = (uint8_t)(t77 == ((uint8_t)4ULL));
                    if (!t78) {
                        goto gm_lb8;
                    }
                    uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
                    gm_l6 = t79;
                    {
                        {
                            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)9ULL));
                            if (!t81) {
                                goto gm_lb10;
                            }
                            void * t82 = GM_LD(void *, (((uint8_t *)&F.l4) + 16));
                            gm_l7 = t82;
                            {
                                uint32_t t83 = gm_l6;
                                void * t84 = gm_l7;
                                gm_ttggq7ng4kp3p t85;
                                GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t85 + 0), t83);
                                GM_ST(void *, ((uint8_t *)&t85 + 8), t84);
                                gm_t6evimt84lndq t86;
                                GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t86 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t86 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t86 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)10ULL));
                                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t86 + 16), t85);
                                void * t87 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t86, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kjte1ilffc5)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6evimt84lndq t88;
                                memset(&t88, 0, sizeof t88);
                                GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)9ULL));
                                GM_ST(void *, ((uint8_t *)&t88 + 16), t87);
                                memset(&gm_l24, 0, sizeof gm_l24);
                                ((uint8_t *)&gm_l24)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l24 + 16), t88);
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        {
                            {
                                gm_t6evimt84lndq t89 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                memset(&gm_l24, 0, sizeof gm_l24);
                                ((uint8_t *)&gm_l24)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l24 + 16), t89);
                            }
                            goto gm_lb9;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 267, 24);
                    }
gm_lb9:;
                    memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l24), 112);
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t91 = (uint8_t)(t90 == ((uint8_t)5ULL));
                    if (!t91) {
                        goto gm_lb12;
                    }
                    {
                        {
                            uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t93 = (uint8_t)(t92 == ((uint8_t)10ULL));
                            if (!t93) {
                                goto gm_lb14;
                            }
                            uint32_t t94 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 16));
                            gm_l8 = t94;
                            uint8_t t95 = (uint8_t)(GM_LD(void *, ((((uint8_t *)&F.l4) + 16) + 8)) != 0);
                            if (!t95) {
                                goto gm_lb14;
                            }
                            void * t96 = GM_LD(void *, ((((uint8_t *)&F.l4) + 16) + 8));
                            gm_l9 = t96;
                            {
                                void * t97 = gm_l0;
                                void * t98 = GM_LD(void *, ((uint8_t *)t97));
                                void * t99 = gm_l2;
                                gm_t88rcucg1b7uk t100 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t99));
                                void * t101 = gm_l3;
                                gm_t88rcucg1b7uk t102 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t101));
                                uint32_t t103 = gm_l8;
                                uint64_t t104 = (uint64_t)t103;
                                uint32_t t105 = gm_f_spread_variant_mrep8bh(t98, GM_CONV(gm_csguankko4lmhd, t100), GM_CONV(gm_csguankko4lmhd, t102), t104);
                                void * t106 = gm_l9;
                                gm_ttggq7ng4kp3p t107;
                                GM_ST(uint32_t, (uint8_t *)&t107 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t107 + 0), t105);
                                GM_ST(void *, ((uint8_t *)&t107 + 8), t106);
                                gm_t6evimt84lndq t108;
                                GM_ST(uint8_t, (uint8_t *)&t108 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t108 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t108 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t108 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t108 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t108 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)10ULL));
                                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t108 + 16), t107);
                                memset(&gm_l25, 0, sizeof gm_l25);
                                ((uint8_t *)&gm_l25)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l25 + 16), t108);
                            }
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            gm_t6evimt84lndq t109 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t109);
                            goto gm_fdone;
                        }
                        gm_l25 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb13:;
                    memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l25), 112);
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)6ULL));
                    if (!t111) {
                        goto gm_lb15;
                    }
                    {
                        {
                            uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)9ULL));
                            if (!t113) {
                                goto gm_lb17;
                            }
                            void * t114 = GM_LD(void *, (((uint8_t *)&F.l4) + 16));
                            gm_l10 = t114;
                            {
                                {
                                    void * t115 = gm_l10;
                                    uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t115) + 0));
                                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)10ULL));
                                    if (!t117) {
                                        goto gm_lb19;
                                    }
                                    uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)t115) + 16));
                                    gm_l11 = t118;
                                    uint8_t t119 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t115) + 16) + 8)) != 0);
                                    if (!t119) {
                                        goto gm_lb19;
                                    }
                                    void * t120 = GM_LD(void *, ((((uint8_t *)t115) + 16) + 8));
                                    gm_l12 = t120;
                                    {
                                        {
                                            {
                                                void * t121 = gm_l0;
                                                void * t122 = GM_LD(void *, ((uint8_t *)t121));
                                                void * t123 = (void *)(((uint8_t *)t122) + 8);
                                                void * t124 = gm_l2;
                                                gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t124));
                                                gm_f_kind_jcnt4hm((void *)&gm_l29, t123, GM_CONV(gm_csguankko4lmhd, t125));
                                            }
                                            uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                            uint8_t t127 = (uint8_t)(t126 == ((uint8_t)14ULL));
                                            if (!t127) {
                                                goto gm_lb21;
                                            }
                                            gm_t88rcucg1b7uk t128 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l29) + 8));
                                            gm_l13 = t128;
                                            {
                                                {
                                                    {
                                                        void * t129 = gm_l0;
                                                        void * t130 = GM_LD(void *, ((uint8_t *)t129));
                                                        void * t131 = (void *)(((uint8_t *)t130) + 8);
                                                        void * t132 = gm_l3;
                                                        gm_t88rcucg1b7uk t133 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t132));
                                                        gm_f_kind_jcnt4hm((void *)&gm_l31, t131, GM_CONV(gm_csguankko4lmhd, t133));
                                                    }
                                                    uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&gm_l31) + 0));
                                                    uint8_t t135 = (uint8_t)(t134 == ((uint8_t)14ULL));
                                                    if (!t135) {
                                                        goto gm_lb23;
                                                    }
                                                    gm_t88rcucg1b7uk t136 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l31) + 8));
                                                    gm_l14 = t136;
                                                    {
                                                        void * t137 = gm_l0;
                                                        void * t138 = GM_LD(void *, ((uint8_t *)t137));
                                                        gm_t88rcucg1b7uk t139 = gm_l13;
                                                        gm_t88rcucg1b7uk t140 = gm_l14;
                                                        uint32_t t141 = gm_l11;
                                                        uint64_t t142 = (uint64_t)t141;
                                                        uint32_t t143 = gm_f_spread_variant_mrep8bh(t138, GM_CONV(gm_csguankko4lmhd, t139), GM_CONV(gm_csguankko4lmhd, t140), t142);
                                                        void * t144 = gm_l12;
                                                        gm_ttggq7ng4kp3p t145;
                                                        GM_ST(uint32_t, (uint8_t *)&t145 + 4, 0);
                                                        GM_ST(uint32_t, ((uint8_t *)&t145 + 0), t143);
                                                        GM_ST(void *, ((uint8_t *)&t145 + 8), t144);
                                                        gm_t6evimt84lndq t146;
                                                        GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t146 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t146 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t146 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t146 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t146 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)10ULL));
                                                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t146 + 16), t145);
                                                        void * t147 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &t146, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kmfdnu2ouj4)));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_t6evimt84lndq t148;
                                                        memset(&t148, 0, sizeof t148);
                                                        GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)9ULL));
                                                        GM_ST(void *, ((uint8_t *)&t148 + 16), t147);
                                                        memset(&gm_l30, 0, sizeof gm_l30);
                                                        ((uint8_t *)&gm_l30)[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l30 + 16), t148);
                                                    }
                                                    goto gm_lb22;
                                                }
gm_lb23:;
                                                {
                                                    gm_t6evimt84lndq t149 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t149);
                                                    goto gm_fdone;
                                                }
                                                gm_l30 = GM_ZERO(gm_ttk92ufj2f6eh);
                                            }
gm_lb22:;
                                            {
                                                memmove(((uint8_t *)&gm_l28), ((uint8_t *)&gm_l30), 112);
                                            }
                                            goto gm_lb20;
                                        }
gm_lb21:;
                                        {
                                            gm_t6evimt84lndq t150 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t150);
                                            goto gm_fdone;
                                        }
                                        gm_l28 = GM_ZERO(gm_ttk92ufj2f6eh);
                                    }
gm_lb20:;
                                    memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l28), 112);
                                    goto gm_lb18;
                                }
gm_lb19:;
                                {
                                    gm_t6evimt84lndq t151 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t151);
                                    goto gm_fdone;
                                }
                                gm_l27 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
gm_lb18:;
                            memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l27), 112);
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            gm_t6evimt84lndq t152 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t152);
                            goto gm_fdone;
                        }
                        gm_l26 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb16:;
                    memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l26), 112);
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t154 = (uint8_t)(t153 == ((uint8_t)9ULL));
                    if (!t154) {
                        goto gm_lb24;
                    }
                    {
                        {
                            uint8_t t155 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t156 = (uint8_t)(t155 == ((uint8_t)4ULL));
                            if (!t156) {
                                goto gm_lb26;
                            }
                            {
                                memmove(((uint8_t *)&gm_l15), (((uint8_t *)&F.l4) + 16), 24);
                            }
                            {
                                {
                                    {
                                        void * t157 = gm_l0;
                                        void * t158 = GM_LD(void *, ((uint8_t *)t157));
                                        void * t159 = (void *)(((uint8_t *)t158) + 8);
                                        void * t160 = gm_l2;
                                        gm_t88rcucg1b7uk t161 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t160));
                                        gm_f_kind_jcnt4hm((void *)&gm_l34, t159, GM_CONV(gm_csguankko4lmhd, t161));
                                    }
                                    uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)&gm_l34) + 0));
                                    uint8_t t163 = (uint8_t)(t162 == ((uint8_t)8ULL));
                                    if (!t163) {
                                        goto gm_lb28;
                                    }
                                    gm_t88rcucg1b7uk t164 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l34) + 8) + 4));
                                    gm_l16 = t164;
                                    {
                                        {
                                            {
                                                void * t165 = gm_l0;
                                                void * t166 = GM_LD(void *, ((uint8_t *)t165));
                                                void * t167 = (void *)(((uint8_t *)t166) + 8);
                                                gm_t88rcucg1b7uk t168 = gm_l16;
                                                gm_f_kind_jcnt4hm((void *)&gm_l36, t167, GM_CONV(gm_csguankko4lmhd, t168));
                                            }
                                            uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                                            uint8_t t170 = (uint8_t)(t169 == ((uint8_t)11ULL));
                                            if (!t170) {
                                                goto gm_lb30;
                                            }
                                            uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                            gm_l17 = t171;
                                            {
                                                void * t172 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                gm_b16_8 t173 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                                                gm_b16_8 t174 = gm_f_append_sajo2rq((void *)NULL, cx, NULL, t173, ((uint64_t)0ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tkaapcii86udk t175;
                                                GM_ST(void *, ((uint8_t *)&t175 + 0), t172);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t175 + 8), t174);
                                                uint64_t t176 = gm_l17;
                                                gm_to6glrduves6o t177;
                                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t177 + 0), t175);
                                                GM_ST(uint64_t, ((uint8_t *)&t177 + 24), t176);
                                                gm_t6evimt84lndq t178;
                                                GM_ST(uint8_t, (uint8_t *)&t178 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t178 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t178 + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t178 + 8, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t178 + 0), ((uint8_t)5ULL));
                                                GM_ST(gm_to6glrduves6o, ((uint8_t *)&t178 + 16), t177);
                                                memset(&gm_l35, 0, sizeof gm_l35);
                                                ((uint8_t *)&gm_l35)[0] = 0;
                                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l35 + 16), t178);
                                            }
                                            goto gm_lb29;
                                        }
gm_lb30:;
                                        {
                                            void * t179 = gm_l0;
                                            void * t180 = gm_l3;
                                            gm_tl874t2atnlh3 t181 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t180) + 72));
                                            gm_b16_8 t182;
                                            GM_ST(void *, (uint8_t *)&t182, (void *)(gm_sqh0568fl8oao));
                                            GM_ST(uintptr_t, (uint8_t *)&t182 + 8, (uintptr_t)(13));
                                            gm_t39uai1ajk3qv t183;
                                            gm_f_unsupported_2seq49l((void *)&t183, t179, GM_CONV(gm_cseahvg8v7p0vs, t181), t182);
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t183);
                                            goto gm_fdone;
                                        }
                                        gm_l35 = GM_ZERO(gm_ttk92ufj2f6eh);
                                    }
gm_lb29:;
                                    {
                                        memmove(((uint8_t *)&gm_l33), ((uint8_t *)&gm_l35), 112);
                                    }
                                    goto gm_lb27;
                                }
gm_lb28:;
                                {
                                    void * t184 = gm_l0;
                                    void * t185 = gm_l3;
                                    gm_tl874t2atnlh3 t186 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t185) + 72));
                                    gm_b16_8 t187;
                                    GM_ST(void *, (uint8_t *)&t187, (void *)(gm_sqh0568fl8oao));
                                    GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(13));
                                    gm_t39uai1ajk3qv t188;
                                    gm_f_unsupported_2seq49l((void *)&t188, t184, GM_CONV(gm_cseahvg8v7p0vs, t186), t187);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t188);
                                    goto gm_fdone;
                                }
                                gm_l33 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
gm_lb27:;
                            {
                                memmove(((uint8_t *)&gm_l32), ((uint8_t *)&gm_l33), 112);
                            }
                            goto gm_lb25;
                        }
gm_lb26:;
                        {
                            void * t189 = gm_l0;
                            void * t190 = gm_l3;
                            gm_tl874t2atnlh3 t191 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t190) + 72));
                            gm_b16_8 t192;
                            GM_ST(void *, (uint8_t *)&t192, (void *)(gm_sqh0568fl8oao));
                            GM_ST(uintptr_t, (uint8_t *)&t192 + 8, (uintptr_t)(13));
                            gm_t39uai1ajk3qv t193;
                            gm_f_unsupported_2seq49l((void *)&t193, t189, GM_CONV(gm_cseahvg8v7p0vs, t191), t192);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t193);
                            goto gm_fdone;
                        }
                        gm_l32 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb25:;
                    memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l32), 112);
                    goto gm_lb1;
                }
gm_lb24:;
            }
            {
                {
                    uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t195 = (uint8_t)(t194 == ((uint8_t)13ULL));
                    if (!t195) {
                        goto gm_lb31;
                    }
                    {
                        {
                            uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t197 = (uint8_t)(t196 == ((uint8_t)7ULL));
                            if (!t197) {
                                goto gm_lb33;
                            }
                            void * t198 = GM_LD(void *, (((uint8_t *)&F.l4) + 16));
                            gm_l18 = t198;
                            {
                                {
                                    {
                                        void * t199 = gm_l0;
                                        void * t200 = GM_LD(void *, ((uint8_t *)t199));
                                        void * t201 = (void *)(((uint8_t *)t200) + 8);
                                        void * t202 = gm_l3;
                                        gm_t88rcucg1b7uk t203 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t202));
                                        gm_f_kind_jcnt4hm((void *)&gm_l39, t201, GM_CONV(gm_csguankko4lmhd, t203));
                                    }
                                    uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&gm_l39) + 0));
                                    uint8_t t205 = (uint8_t)(t204 == ((uint8_t)13ULL));
                                    if (!t205) {
                                        goto gm_lb35;
                                    }
                                    gm_t88rcucg1b7uk t206 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l39) + 8));
                                    gm_l19 = t206;
                                    {
                                        {
                                            {
                                                void * t207 = gm_l0;
                                                void * t208 = GM_LD(void *, ((uint8_t *)t207));
                                                void * t209 = (void *)(((uint8_t *)t208) + 8);
                                                void * t210 = gm_l2;
                                                gm_t88rcucg1b7uk t211 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t210));
                                                gm_f_kind_jcnt4hm((void *)&gm_l41, t209, GM_CONV(gm_csguankko4lmhd, t211));
                                            }
                                            uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                                            uint8_t t213 = (uint8_t)(t212 == ((uint8_t)13ULL));
                                            if (!t213) {
                                                goto gm_lb37;
                                            }
                                            gm_t88rcucg1b7uk t214 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l41) + 8));
                                            gm_l20 = t214;
                                            {
                                                void * t215 = gm_l0;
                                                void * t216 = gm_l18;
                                                gm_t88rcucg1b7uk t217 = gm_l20;
                                                gm_t88rcucg1b7uk t218 = gm_l19;
                                                gm_t6evimt84lndq t219 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t216));
                                                gm_f_convert_value_v1i8v3i((void *)&gm_l42, (void *)NULL, cx, NULL, t215, &t219, t217, t218);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint8_t t220 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
                                            if (t220) {
                                            } else {
                                                gm_t39uai1ajk3qv t221 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l42) + 16));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t221);
                                                goto gm_fdone;
                                            }
                                            {
                                                void * t222 = gm_f_new_70le0lp((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)(((uint8_t *)&gm_l42) + 16)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k45m1fj9528)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6evimt84lndq t223;
                                                memset(&t223, 0, sizeof t223);
                                                GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)7ULL));
                                                GM_ST(void *, ((uint8_t *)&t223 + 16), t222);
                                                memset(&gm_l40, 0, sizeof gm_l40);
                                                ((uint8_t *)&gm_l40)[0] = 0;
                                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l40 + 16), t223);
                                            }
                                            goto gm_lb36;
                                        }
gm_lb37:;
                                        {
                                            gm_t6evimt84lndq t224 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t224);
                                            goto gm_fdone;
                                        }
                                        gm_l40 = GM_ZERO(gm_ttk92ufj2f6eh);
                                    }
gm_lb36:;
                                    {
                                        memmove(((uint8_t *)&gm_l38), ((uint8_t *)&gm_l40), 112);
                                    }
                                    goto gm_lb34;
                                }
gm_lb35:;
                                {
                                    gm_t6evimt84lndq t225 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t225);
                                    goto gm_fdone;
                                }
                                gm_l38 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
gm_lb34:;
                            memmove(((uint8_t *)&gm_l37), ((uint8_t *)&gm_l38), 112);
                            goto gm_lb32;
                        }
gm_lb33:;
                        {
                            {
                                gm_t6evimt84lndq t226 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                memset(&gm_l37, 0, sizeof gm_l37);
                                ((uint8_t *)&gm_l37)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l37 + 16), t226);
                            }
                            goto gm_lb32;
                        }
gm_lb38:;
                        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 288, 24);
                    }
gm_lb32:;
                    memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l37), 112);
                    goto gm_lb1;
                }
gm_lb31:;
            }
            {
                {
                    {
                        {
                            uint8_t t227 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t228 = (uint8_t)(t227 == ((uint8_t)14ULL));
                            if (!t228) {
                                goto gm_lb41;
                            }
                            goto gm_lb40;
                        }
gm_lb41:;
                        {
                            uint8_t t229 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t230 = (uint8_t)(t229 == ((uint8_t)7ULL));
                            if (!t230) {
                                goto gm_lb42;
                            }
                            goto gm_lb40;
                        }
gm_lb42:;
                        goto gm_lb39;
                    }
gm_lb40:;
                    {
                        void * t231 = gm_l0;
                        void * t232 = gm_l3;
                        gm_tl874t2atnlh3 t233 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t232) + 72));
                        gm_b16_8 t234;
                        GM_ST(void *, (uint8_t *)&t234, (void *)(gm_sqh0568fl8oao));
                        GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(13));
                        gm_t39uai1ajk3qv t235;
                        gm_f_unsupported_2seq49l((void *)&t235, t231, GM_CONV(gm_cseahvg8v7p0vs, t233), t234);
                        GM_ST(uint8_t, (uint8_t *)&gm_l22 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l22 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l22 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l22 + 8, 0);
                        ((uint8_t *)&gm_l22)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l22 + 16), t235);
                    }
                    goto gm_lb1;
                }
gm_lb39:;
                {
                    {
                        gm_t6evimt84lndq t236 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                        memset(&gm_l22, 0, sizeof gm_l22);
                        ((uint8_t *)&gm_l22)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l22 + 16), t236);
                    }
                    goto gm_lb1;
                }
gm_lb43:;
                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 259, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l22), 112);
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
__attribute__((aligned(4))) void gm_f_coerce_fesnqv4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_tmn7n0n9raou5 a1, void * a2, void * a3) {
    struct gm_fr_coerce_fesnqv4 F;
    void * gm_l0; /* m */
    gm_tmn7n0n9raou5 gm_l1; /* kind */
    void * gm_l2; /* x */
    void * gm_l3; /* e */
    unsigned __int128 gm_l5; /* bits */
    uint32_t gm_l6; /* i */
    void * gm_l7; /* p */
    uint32_t gm_l8; /* i */
    void * gm_l9; /* p */
    void * gm_l10; /* p */
    uint32_t gm_l11; /* i */
    void * gm_l12; /* q */
    gm_t88rcucg1b7uk gm_l13; /* ef */
    gm_t88rcucg1b7uk gm_l14; /* et */
    gm_tkaapcii86udk gm_l15; /* pl */
    gm_t88rcucg1b7uk gm_l16; /* pointee */
    uint64_t gm_l17; /* n */
    void * gm_l18; /* p */
    gm_t88rcucg1b7uk gm_l19; /* inner */
    gm_t88rcucg1b7uk gm_l20; /* from */
    GM_STACK_CHECK(&F, 4960u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_ttk92ufj2f6eh gm_l21;
    gm_ttk92ufj2f6eh gm_l22;
    gm_ttk92ufj2f6eh gm_l23;
    gm_ttk92ufj2f6eh gm_l24;
    gm_ttk92ufj2f6eh gm_l25;
    gm_ttk92ufj2f6eh gm_l26;
    gm_ttk92ufj2f6eh gm_l27;
    gm_ttk92ufj2f6eh gm_l28;
    gm_tlehlk3mrhb8h gm_l29;
    gm_ttk92ufj2f6eh gm_l30;
    gm_tlehlk3mrhb8h gm_l31;
    gm_ttk92ufj2f6eh gm_l32;
    gm_ttk92ufj2f6eh gm_l33;
    gm_tlehlk3mrhb8h gm_l34;
    gm_ttk92ufj2f6eh gm_l35;
    gm_tlehlk3mrhb8h gm_l36;
    gm_ttk92ufj2f6eh gm_l37;
    gm_ttk92ufj2f6eh gm_l38;
    gm_tlehlk3mrhb8h gm_l39;
    gm_ttk92ufj2f6eh gm_l40;
    gm_tlehlk3mrhb8h gm_l41;
    gm_ttk92ufj2f6eh gm_l42;
    {
        void * t45 = gm_l0;
        void * t46 = gm_l2;
        gm_f_eval_2vbtp1v_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t45, t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint8_t t47 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
        if (t47) {
        } else {
            gm_t39uai1ajk3qv t48 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l21) + 16));
            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t48);
            goto gm_fdone;
        }
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l21) + 16), 48);
        {
            {
                {
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)0ULL));
                    if (!t50) {
                        goto gm_lb2;
                    }
                    {
                        {
                            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)0ULL));
                            if (!t52) {
                                goto gm_lb4;
                            }
                            unsigned __int128 t53 = GM_LD(unsigned __int128, (((uint8_t *)&F.l4) + 16));
                            gm_l5 = t53;
                            {
                                void * t54 = gm_l0;
                                void * t55 = gm_l0;
                                unsigned __int128 t56 = gm_l5;
                                void * t57 = gm_l2;
                                gm_t88rcucg1b7uk t58 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t57));
                                __int128 t59 = gm_f_int_value_6hmh8tj(t55, t56, GM_CONV(gm_csguankko4lmhd, t58));
                                unsigned __int128 t60;
                                memset(&t60, 0, sizeof t60); memcpy(&t60, ((uint8_t *)&t59), sizeof t60 < 16 ? sizeof t60 : 16);
                                void * t61 = gm_l3;
                                gm_t88rcucg1b7uk t62 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t61));
                                unsigned __int128 t63 = gm_f_wrap_bt8r149(t54, t60, GM_CONV(gm_csguankko4lmhd, t62));
                                gm_t6evimt84lndq t64;
                                GM_ST(uint8_t, (uint8_t *)&t64 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t64 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t64 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t64 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t64 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t64 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t64 + 0), ((uint8_t)0ULL));
                                GM_ST(unsigned __int128, ((uint8_t *)&t64 + 16), t63);
                                memset(&gm_l23, 0, sizeof gm_l23);
                                ((uint8_t *)&gm_l23)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l23 + 16), t64);
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            gm_t6evimt84lndq t65 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t65);
                            goto gm_fdone;
                        }
                        gm_l23 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb3:;
                    memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l23), 112);
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t67 = (uint8_t)(t66 == ((uint8_t)1ULL));
                    if (!t67) {
                        goto gm_lb5;
                    }
                    {
                        gm_t6evimt84lndq t68 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                        memset(&gm_l22, 0, sizeof gm_l22);
                        ((uint8_t *)&gm_l22)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l22 + 16), t68);
                    }
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t69 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t70 = (uint8_t)(t69 == ((uint8_t)2ULL));
                    if (!t70) {
                        goto gm_lb6;
                    }
                    {
                        void * t71 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)&F.l4)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klr3j69lj9a)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6evimt84lndq t72;
                        memset(&t72, 0, sizeof t72);
                        GM_ST(uint8_t, ((uint8_t *)&t72 + 0), ((uint8_t)7ULL));
                        GM_ST(void *, ((uint8_t *)&t72 + 16), t71);
                        memset(&gm_l22, 0, sizeof gm_l22);
                        ((uint8_t *)&gm_l22)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l22 + 16), t72);
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)3ULL));
                    if (!t74) {
                        goto gm_lb7;
                    }
                    {
                        void * t75 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)((uint8_t *)&F.l4)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_klgvvagp4ub)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t6evimt84lndq t76;
                        memset(&t76, 0, sizeof t76);
                        GM_ST(uint8_t, ((uint8_t *)&t76 + 0), ((uint8_t)8ULL));
                        GM_ST(void *, ((uint8_t *)&t76 + 16), t75);
                        memset(&gm_l22, 0, sizeof gm_l22);
                        ((uint8_t *)&gm_l22)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l22 + 16), t76);
                    }
                    goto gm_lb1;
                }
gm_lb7:;
                {
                    uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t78 = (uint8_t)(t77 == ((uint8_t)4ULL));
                    if (!t78) {
                        goto gm_lb8;
                    }
                    uint32_t t79 = GM_LD(uint32_t, (((uint8_t *)&gm_l1) + 4));
                    gm_l6 = t79;
                    {
                        {
                            uint8_t t80 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)9ULL));
                            if (!t81) {
                                goto gm_lb10;
                            }
                            void * t82 = GM_LD(void *, (((uint8_t *)&F.l4) + 16));
                            gm_l7 = t82;
                            {
                                uint32_t t83 = gm_l6;
                                void * t84 = gm_l7;
                                gm_ttggq7ng4kp3p t85;
                                GM_ST(uint32_t, (uint8_t *)&t85 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t85 + 0), t83);
                                GM_ST(void *, ((uint8_t *)&t85 + 8), t84);
                                gm_t6evimt84lndq t86;
                                GM_ST(uint8_t, (uint8_t *)&t86 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t86 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t86 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t86 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t86 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t86 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t86 + 0), ((uint8_t)10ULL));
                                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t86 + 16), t85);
                                void * t87 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t86, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kjte1ilffc5)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t6evimt84lndq t88;
                                memset(&t88, 0, sizeof t88);
                                GM_ST(uint8_t, ((uint8_t *)&t88 + 0), ((uint8_t)9ULL));
                                GM_ST(void *, ((uint8_t *)&t88 + 16), t87);
                                memset(&gm_l24, 0, sizeof gm_l24);
                                ((uint8_t *)&gm_l24)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l24 + 16), t88);
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        {
                            {
                                gm_t6evimt84lndq t89 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                memset(&gm_l24, 0, sizeof gm_l24);
                                ((uint8_t *)&gm_l24)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l24 + 16), t89);
                            }
                            goto gm_lb9;
                        }
gm_lb11:;
                        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 267, 24);
                    }
gm_lb9:;
                    memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l24), 112);
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    uint8_t t90 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t91 = (uint8_t)(t90 == ((uint8_t)5ULL));
                    if (!t91) {
                        goto gm_lb12;
                    }
                    {
                        {
                            uint8_t t92 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t93 = (uint8_t)(t92 == ((uint8_t)10ULL));
                            if (!t93) {
                                goto gm_lb14;
                            }
                            uint32_t t94 = GM_LD(uint32_t, (((uint8_t *)&F.l4) + 16));
                            gm_l8 = t94;
                            uint8_t t95 = (uint8_t)(GM_LD(void *, ((((uint8_t *)&F.l4) + 16) + 8)) != 0);
                            if (!t95) {
                                goto gm_lb14;
                            }
                            void * t96 = GM_LD(void *, ((((uint8_t *)&F.l4) + 16) + 8));
                            gm_l9 = t96;
                            {
                                void * t97 = gm_l0;
                                void * t98 = GM_LD(void *, ((uint8_t *)t97));
                                void * t99 = gm_l2;
                                gm_t88rcucg1b7uk t100 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t99));
                                void * t101 = gm_l3;
                                gm_t88rcucg1b7uk t102 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t101));
                                uint32_t t103 = gm_l8;
                                uint64_t t104 = (uint64_t)t103;
                                uint32_t t105 = gm_f_spread_variant_mrep8bh(t98, GM_CONV(gm_csguankko4lmhd, t100), GM_CONV(gm_csguankko4lmhd, t102), t104);
                                void * t106 = gm_l9;
                                gm_ttggq7ng4kp3p t107;
                                GM_ST(uint32_t, (uint8_t *)&t107 + 4, 0);
                                GM_ST(uint32_t, ((uint8_t *)&t107 + 0), t105);
                                GM_ST(void *, ((uint8_t *)&t107 + 8), t106);
                                gm_t6evimt84lndq t108;
                                GM_ST(uint8_t, (uint8_t *)&t108 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t108 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t108 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t108 + 8, 0);
                                GM_ST(uint64_t, (uint8_t *)&t108 + 32, 0);
                                GM_ST(uint64_t, (uint8_t *)&t108 + 40, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t108 + 0), ((uint8_t)10ULL));
                                GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t108 + 16), t107);
                                memset(&gm_l25, 0, sizeof gm_l25);
                                ((uint8_t *)&gm_l25)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l25 + 16), t108);
                            }
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            gm_t6evimt84lndq t109 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t109);
                            goto gm_fdone;
                        }
                        gm_l25 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb13:;
                    memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l25), 112);
                    goto gm_lb1;
                }
gm_lb12:;
                {
                    uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t111 = (uint8_t)(t110 == ((uint8_t)6ULL));
                    if (!t111) {
                        goto gm_lb15;
                    }
                    {
                        {
                            uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)9ULL));
                            if (!t113) {
                                goto gm_lb17;
                            }
                            void * t114 = GM_LD(void *, (((uint8_t *)&F.l4) + 16));
                            gm_l10 = t114;
                            {
                                {
                                    void * t115 = gm_l10;
                                    uint8_t t116 = GM_LD(uint8_t, (((uint8_t *)t115) + 0));
                                    uint8_t t117 = (uint8_t)(t116 == ((uint8_t)10ULL));
                                    if (!t117) {
                                        goto gm_lb19;
                                    }
                                    uint32_t t118 = GM_LD(uint32_t, (((uint8_t *)t115) + 16));
                                    gm_l11 = t118;
                                    uint8_t t119 = (uint8_t)(GM_LD(void *, ((((uint8_t *)t115) + 16) + 8)) != 0);
                                    if (!t119) {
                                        goto gm_lb19;
                                    }
                                    void * t120 = GM_LD(void *, ((((uint8_t *)t115) + 16) + 8));
                                    gm_l12 = t120;
                                    {
                                        {
                                            {
                                                void * t121 = gm_l0;
                                                void * t122 = GM_LD(void *, ((uint8_t *)t121));
                                                void * t123 = (void *)(((uint8_t *)t122) + 8);
                                                void * t124 = gm_l2;
                                                gm_t88rcucg1b7uk t125 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t124));
                                                gm_f_kind_jcnt4hm((void *)&gm_l29, t123, GM_CONV(gm_csguankko4lmhd, t125));
                                            }
                                            uint8_t t126 = GM_LD(uint8_t, (((uint8_t *)&gm_l29) + 0));
                                            uint8_t t127 = (uint8_t)(t126 == ((uint8_t)14ULL));
                                            if (!t127) {
                                                goto gm_lb21;
                                            }
                                            gm_t88rcucg1b7uk t128 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l29) + 8));
                                            gm_l13 = t128;
                                            {
                                                {
                                                    {
                                                        void * t129 = gm_l0;
                                                        void * t130 = GM_LD(void *, ((uint8_t *)t129));
                                                        void * t131 = (void *)(((uint8_t *)t130) + 8);
                                                        void * t132 = gm_l3;
                                                        gm_t88rcucg1b7uk t133 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t132));
                                                        gm_f_kind_jcnt4hm((void *)&gm_l31, t131, GM_CONV(gm_csguankko4lmhd, t133));
                                                    }
                                                    uint8_t t134 = GM_LD(uint8_t, (((uint8_t *)&gm_l31) + 0));
                                                    uint8_t t135 = (uint8_t)(t134 == ((uint8_t)14ULL));
                                                    if (!t135) {
                                                        goto gm_lb23;
                                                    }
                                                    gm_t88rcucg1b7uk t136 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l31) + 8));
                                                    gm_l14 = t136;
                                                    {
                                                        void * t137 = gm_l0;
                                                        void * t138 = GM_LD(void *, ((uint8_t *)t137));
                                                        gm_t88rcucg1b7uk t139 = gm_l13;
                                                        gm_t88rcucg1b7uk t140 = gm_l14;
                                                        uint32_t t141 = gm_l11;
                                                        uint64_t t142 = (uint64_t)t141;
                                                        uint32_t t143 = gm_f_spread_variant_mrep8bh(t138, GM_CONV(gm_csguankko4lmhd, t139), GM_CONV(gm_csguankko4lmhd, t140), t142);
                                                        void * t144 = gm_l12;
                                                        gm_ttggq7ng4kp3p t145;
                                                        GM_ST(uint32_t, (uint8_t *)&t145 + 4, 0);
                                                        GM_ST(uint32_t, ((uint8_t *)&t145 + 0), t143);
                                                        GM_ST(void *, ((uint8_t *)&t145 + 8), t144);
                                                        gm_t6evimt84lndq t146;
                                                        GM_ST(uint8_t, (uint8_t *)&t146 + 1, 0);
                                                        GM_ST(uint16_t, (uint8_t *)&t146 + 2, 0);
                                                        GM_ST(uint32_t, (uint8_t *)&t146 + 4, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t146 + 8, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t146 + 32, 0);
                                                        GM_ST(uint64_t, (uint8_t *)&t146 + 40, 0);
                                                        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)10ULL));
                                                        GM_ST(gm_ttggq7ng4kp3p, ((uint8_t *)&t146 + 16), t145);
                                                        void * t147 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &t146, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_kmfdnu2ouj4)));
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_t6evimt84lndq t148;
                                                        memset(&t148, 0, sizeof t148);
                                                        GM_ST(uint8_t, ((uint8_t *)&t148 + 0), ((uint8_t)9ULL));
                                                        GM_ST(void *, ((uint8_t *)&t148 + 16), t147);
                                                        memset(&gm_l30, 0, sizeof gm_l30);
                                                        ((uint8_t *)&gm_l30)[0] = 0;
                                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l30 + 16), t148);
                                                    }
                                                    goto gm_lb22;
                                                }
gm_lb23:;
                                                {
                                                    gm_t6evimt84lndq t149 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t149);
                                                    goto gm_fdone;
                                                }
                                                gm_l30 = GM_ZERO(gm_ttk92ufj2f6eh);
                                            }
gm_lb22:;
                                            {
                                                memmove(((uint8_t *)&gm_l28), ((uint8_t *)&gm_l30), 112);
                                            }
                                            goto gm_lb20;
                                        }
gm_lb21:;
                                        {
                                            gm_t6evimt84lndq t150 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t150);
                                            goto gm_fdone;
                                        }
                                        gm_l28 = GM_ZERO(gm_ttk92ufj2f6eh);
                                    }
gm_lb20:;
                                    memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l28), 112);
                                    goto gm_lb18;
                                }
gm_lb19:;
                                {
                                    gm_t6evimt84lndq t151 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t151);
                                    goto gm_fdone;
                                }
                                gm_l27 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
gm_lb18:;
                            memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l27), 112);
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            gm_t6evimt84lndq t152 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t152);
                            goto gm_fdone;
                        }
                        gm_l26 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb16:;
                    memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l26), 112);
                    goto gm_lb1;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t153 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t154 = (uint8_t)(t153 == ((uint8_t)9ULL));
                    if (!t154) {
                        goto gm_lb24;
                    }
                    {
                        {
                            uint8_t t155 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t156 = (uint8_t)(t155 == ((uint8_t)4ULL));
                            if (!t156) {
                                goto gm_lb26;
                            }
                            {
                                memmove(((uint8_t *)&gm_l15), (((uint8_t *)&F.l4) + 16), 24);
                            }
                            {
                                {
                                    {
                                        void * t157 = gm_l0;
                                        void * t158 = GM_LD(void *, ((uint8_t *)t157));
                                        void * t159 = (void *)(((uint8_t *)t158) + 8);
                                        void * t160 = gm_l2;
                                        gm_t88rcucg1b7uk t161 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t160));
                                        gm_f_kind_jcnt4hm((void *)&gm_l34, t159, GM_CONV(gm_csguankko4lmhd, t161));
                                    }
                                    uint8_t t162 = GM_LD(uint8_t, (((uint8_t *)&gm_l34) + 0));
                                    uint8_t t163 = (uint8_t)(t162 == ((uint8_t)8ULL));
                                    if (!t163) {
                                        goto gm_lb28;
                                    }
                                    gm_t88rcucg1b7uk t164 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l34) + 8) + 4));
                                    gm_l16 = t164;
                                    {
                                        {
                                            {
                                                void * t165 = gm_l0;
                                                void * t166 = GM_LD(void *, ((uint8_t *)t165));
                                                void * t167 = (void *)(((uint8_t *)t166) + 8);
                                                gm_t88rcucg1b7uk t168 = gm_l16;
                                                gm_f_kind_jcnt4hm((void *)&gm_l36, t167, GM_CONV(gm_csguankko4lmhd, t168));
                                            }
                                            uint8_t t169 = GM_LD(uint8_t, (((uint8_t *)&gm_l36) + 0));
                                            uint8_t t170 = (uint8_t)(t169 == ((uint8_t)11ULL));
                                            if (!t170) {
                                                goto gm_lb30;
                                            }
                                            uint64_t t171 = GM_LD(uint64_t, (((uint8_t *)&gm_l36) + 8));
                                            gm_l17 = t171;
                                            {
                                                void * t172 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                                gm_b16_8 t173 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
                                                gm_b16_8 t174 = gm_f_append_sajo2rq_sso7d0d((void *)NULL, cx, NULL, t173, ((uint64_t)0ULL));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_tkaapcii86udk t175;
                                                GM_ST(void *, ((uint8_t *)&t175 + 0), t172);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t175 + 8), t174);
                                                uint64_t t176 = gm_l17;
                                                gm_to6glrduves6o t177;
                                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t177 + 0), t175);
                                                GM_ST(uint64_t, ((uint8_t *)&t177 + 24), t176);
                                                gm_t6evimt84lndq t178;
                                                GM_ST(uint8_t, (uint8_t *)&t178 + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&t178 + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&t178 + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&t178 + 8, 0);
                                                GM_ST(uint8_t, ((uint8_t *)&t178 + 0), ((uint8_t)5ULL));
                                                GM_ST(gm_to6glrduves6o, ((uint8_t *)&t178 + 16), t177);
                                                memset(&gm_l35, 0, sizeof gm_l35);
                                                ((uint8_t *)&gm_l35)[0] = 0;
                                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l35 + 16), t178);
                                            }
                                            goto gm_lb29;
                                        }
gm_lb30:;
                                        {
                                            void * t179 = gm_l0;
                                            void * t180 = gm_l3;
                                            gm_tl874t2atnlh3 t181 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t180) + 72));
                                            gm_b16_8 t182;
                                            GM_ST(void *, (uint8_t *)&t182, (void *)(gm_sqh0568fl8oao));
                                            GM_ST(uintptr_t, (uint8_t *)&t182 + 8, (uintptr_t)(13));
                                            gm_t39uai1ajk3qv t183;
                                            gm_f_unsupported_2seq49l((void *)&t183, t179, GM_CONV(gm_cseahvg8v7p0vs, t181), t182);
                                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t183);
                                            goto gm_fdone;
                                        }
                                        gm_l35 = GM_ZERO(gm_ttk92ufj2f6eh);
                                    }
gm_lb29:;
                                    {
                                        memmove(((uint8_t *)&gm_l33), ((uint8_t *)&gm_l35), 112);
                                    }
                                    goto gm_lb27;
                                }
gm_lb28:;
                                {
                                    void * t184 = gm_l0;
                                    void * t185 = gm_l3;
                                    gm_tl874t2atnlh3 t186 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t185) + 72));
                                    gm_b16_8 t187;
                                    GM_ST(void *, (uint8_t *)&t187, (void *)(gm_sqh0568fl8oao));
                                    GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(13));
                                    gm_t39uai1ajk3qv t188;
                                    gm_f_unsupported_2seq49l((void *)&t188, t184, GM_CONV(gm_cseahvg8v7p0vs, t186), t187);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t188);
                                    goto gm_fdone;
                                }
                                gm_l33 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
gm_lb27:;
                            {
                                memmove(((uint8_t *)&gm_l32), ((uint8_t *)&gm_l33), 112);
                            }
                            goto gm_lb25;
                        }
gm_lb26:;
                        {
                            void * t189 = gm_l0;
                            void * t190 = gm_l3;
                            gm_tl874t2atnlh3 t191 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t190) + 72));
                            gm_b16_8 t192;
                            GM_ST(void *, (uint8_t *)&t192, (void *)(gm_sqh0568fl8oao));
                            GM_ST(uintptr_t, (uint8_t *)&t192 + 8, (uintptr_t)(13));
                            gm_t39uai1ajk3qv t193;
                            gm_f_unsupported_2seq49l((void *)&t193, t189, GM_CONV(gm_cseahvg8v7p0vs, t191), t192);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t193);
                            goto gm_fdone;
                        }
                        gm_l32 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb25:;
                    memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l32), 112);
                    goto gm_lb1;
                }
gm_lb24:;
            }
            {
                {
                    uint8_t t194 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                    uint8_t t195 = (uint8_t)(t194 == ((uint8_t)13ULL));
                    if (!t195) {
                        goto gm_lb31;
                    }
                    {
                        {
                            uint8_t t196 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                            uint8_t t197 = (uint8_t)(t196 == ((uint8_t)7ULL));
                            if (!t197) {
                                goto gm_lb33;
                            }
                            void * t198 = GM_LD(void *, (((uint8_t *)&F.l4) + 16));
                            gm_l18 = t198;
                            {
                                {
                                    {
                                        void * t199 = gm_l0;
                                        void * t200 = GM_LD(void *, ((uint8_t *)t199));
                                        void * t201 = (void *)(((uint8_t *)t200) + 8);
                                        void * t202 = gm_l3;
                                        gm_t88rcucg1b7uk t203 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t202));
                                        gm_f_kind_jcnt4hm((void *)&gm_l39, t201, GM_CONV(gm_csguankko4lmhd, t203));
                                    }
                                    uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)&gm_l39) + 0));
                                    uint8_t t205 = (uint8_t)(t204 == ((uint8_t)13ULL));
                                    if (!t205) {
                                        goto gm_lb35;
                                    }
                                    gm_t88rcucg1b7uk t206 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l39) + 8));
                                    gm_l19 = t206;
                                    {
                                        {
                                            {
                                                void * t207 = gm_l0;
                                                void * t208 = GM_LD(void *, ((uint8_t *)t207));
                                                void * t209 = (void *)(((uint8_t *)t208) + 8);
                                                void * t210 = gm_l2;
                                                gm_t88rcucg1b7uk t211 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t210));
                                                gm_f_kind_jcnt4hm((void *)&gm_l41, t209, GM_CONV(gm_csguankko4lmhd, t211));
                                            }
                                            uint8_t t212 = GM_LD(uint8_t, (((uint8_t *)&gm_l41) + 0));
                                            uint8_t t213 = (uint8_t)(t212 == ((uint8_t)13ULL));
                                            if (!t213) {
                                                goto gm_lb37;
                                            }
                                            gm_t88rcucg1b7uk t214 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l41) + 8));
                                            gm_l20 = t214;
                                            {
                                                void * t215 = gm_l0;
                                                void * t216 = gm_l18;
                                                gm_t88rcucg1b7uk t217 = gm_l20;
                                                gm_t88rcucg1b7uk t218 = gm_l19;
                                                gm_t6evimt84lndq t219 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)t216));
                                                gm_f_convert_value_v1i8v3i_sso7d0d((void *)&gm_l42, (void *)NULL, cx, NULL, t215, &t219, t217, t218);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            uint8_t t220 = (uint8_t)!((((uint8_t *)&gm_l42))[0] != 0);
                                            if (t220) {
                                            } else {
                                                gm_t39uai1ajk3qv t221 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l42) + 16));
                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t221);
                                                goto gm_fdone;
                                            }
                                            {
                                                void * t222 = gm_f_new_70le0lp_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6evimt84lndq *)(((uint8_t *)&gm_l42) + 16)), &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_k45m1fj9528)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6evimt84lndq t223;
                                                memset(&t223, 0, sizeof t223);
                                                GM_ST(uint8_t, ((uint8_t *)&t223 + 0), ((uint8_t)7ULL));
                                                GM_ST(void *, ((uint8_t *)&t223 + 16), t222);
                                                memset(&gm_l40, 0, sizeof gm_l40);
                                                ((uint8_t *)&gm_l40)[0] = 0;
                                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l40 + 16), t223);
                                            }
                                            goto gm_lb36;
                                        }
gm_lb37:;
                                        {
                                            gm_t6evimt84lndq t224 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t224);
                                            goto gm_fdone;
                                        }
                                        gm_l40 = GM_ZERO(gm_ttk92ufj2f6eh);
                                    }
gm_lb36:;
                                    {
                                        memmove(((uint8_t *)&gm_l38), ((uint8_t *)&gm_l40), 112);
                                    }
                                    goto gm_lb34;
                                }
gm_lb35:;
                                {
                                    gm_t6evimt84lndq t225 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t225);
                                    goto gm_fdone;
                                }
                                gm_l38 = GM_ZERO(gm_ttk92ufj2f6eh);
                            }
gm_lb34:;
                            memmove(((uint8_t *)&gm_l37), ((uint8_t *)&gm_l38), 112);
                            goto gm_lb32;
                        }
gm_lb33:;
                        {
                            {
                                gm_t6evimt84lndq t226 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                                memset(&gm_l37, 0, sizeof gm_l37);
                                ((uint8_t *)&gm_l37)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l37 + 16), t226);
                            }
                            goto gm_lb32;
                        }
gm_lb38:;
                        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 288, 24);
                    }
gm_lb32:;
                    memmove(((uint8_t *)&gm_l22), ((uint8_t *)&gm_l37), 112);
                    goto gm_lb1;
                }
gm_lb31:;
            }
            {
                {
                    {
                        {
                            uint8_t t227 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t228 = (uint8_t)(t227 == ((uint8_t)14ULL));
                            if (!t228) {
                                goto gm_lb41;
                            }
                            goto gm_lb40;
                        }
gm_lb41:;
                        {
                            uint8_t t229 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t230 = (uint8_t)(t229 == ((uint8_t)7ULL));
                            if (!t230) {
                                goto gm_lb42;
                            }
                            goto gm_lb40;
                        }
gm_lb42:;
                        goto gm_lb39;
                    }
gm_lb40:;
                    {
                        void * t231 = gm_l0;
                        void * t232 = gm_l3;
                        gm_tl874t2atnlh3 t233 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t232) + 72));
                        gm_b16_8 t234;
                        GM_ST(void *, (uint8_t *)&t234, (void *)(gm_sqh0568fl8oao));
                        GM_ST(uintptr_t, (uint8_t *)&t234 + 8, (uintptr_t)(13));
                        gm_t39uai1ajk3qv t235;
                        gm_f_unsupported_2seq49l((void *)&t235, t231, GM_CONV(gm_cseahvg8v7p0vs, t233), t234);
                        GM_ST(uint8_t, (uint8_t *)&gm_l22 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l22 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l22 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l22 + 8, 0);
                        ((uint8_t *)&gm_l22)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l22 + 16), t235);
                    }
                    goto gm_lb1;
                }
gm_lb39:;
                {
                    {
                        gm_t6evimt84lndq t236 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
                        memset(&gm_l22, 0, sizeof gm_l22);
                        ((uint8_t *)&gm_l22)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l22 + 16), t236);
                    }
                    goto gm_lb1;
                }
gm_lb43:;
                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 259, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l22), 112);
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
inline __attribute__((aligned(4))) void gm_f_convert_value_v1i8v3i(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_convert_value_v1i8v3i F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l2; /* from */
    gm_t88rcucg1b7uk gm_l3; /* to */
    unsigned __int128 gm_l4; /* bits */
    gm_tkaapcii86udk gm_l5; /* pl */
    gm_t88rcucg1b7uk gm_l6; /* pointee */
    uint64_t gm_l7; /* n */
    GM_STACK_CHECK(&F, 1071u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_ttk92ufj2f6eh gm_l8;
    gm_ttk92ufj2f6eh gm_l9;
    gm_tlehlk3mrhb8h gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    gm_tlehlk3mrhb8h gm_l12;
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_t88rcucg1b7uk t11 = gm_l3;
    uint8_t t12 = (gm_eq9m6mvtmgde(((uint8_t *)&t10), ((uint8_t *)&t11)));
    if (t12) {
        gm_t6evimt84lndq t13 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t13);
        goto gm_fdone;
    }
    {
        {
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)0ULL));
            if (!t15) {
                goto gm_lb2;
            }
            unsigned __int128 t16 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
            gm_l4 = t16;
            {
                void * t17 = gm_l0;
                void * t18 = gm_l0;
                unsigned __int128 t19 = gm_l4;
                gm_t88rcucg1b7uk t20 = gm_l2;
                __int128 t21 = gm_f_int_value_6hmh8tj(t18, t19, GM_CONV(gm_csguankko4lmhd, t20));
                unsigned __int128 t22;
                memset(&t22, 0, sizeof t22); memcpy(&t22, ((uint8_t *)&t21), sizeof t22 < 16 ? sizeof t22 : 16);
                gm_t88rcucg1b7uk t23 = gm_l3;
                unsigned __int128 t24 = gm_f_wrap_bt8r149(t17, t22, GM_CONV(gm_csguankko4lmhd, t23));
                gm_t6evimt84lndq t25;
                GM_ST(uint8_t, (uint8_t *)&t25 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t25 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t25 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t25 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t25 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t25 + 40, 0);
                GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)0ULL));
                GM_ST(unsigned __int128, ((uint8_t *)&t25 + 16), t24);
                memset(&gm_l8, 0, sizeof gm_l8);
                ((uint8_t *)&gm_l8)[0] = 0;
                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l8 + 16), t25);
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)4ULL));
            if (!t27) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l5), (((uint8_t *)&F.l1) + 16), 24);
            }
            {
                {
                    {
                        void * t28 = gm_l0;
                        void * t29 = GM_LD(void *, ((uint8_t *)t28));
                        void * t30 = (void *)(((uint8_t *)t29) + 8);
                        gm_t88rcucg1b7uk t31 = gm_l2;
                        gm_f_kind_jcnt4hm((void *)&gm_l10, t30, GM_CONV(gm_csguankko4lmhd, t31));
                    }
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)8ULL));
                    if (!t33) {
                        goto gm_lb5;
                    }
                    gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l10) + 8) + 4));
                    gm_l6 = t34;
                    {
                        {
                            {
                                void * t35 = gm_l0;
                                void * t36 = GM_LD(void *, ((uint8_t *)t35));
                                void * t37 = (void *)(((uint8_t *)t36) + 8);
                                gm_t88rcucg1b7uk t38 = gm_l3;
                                gm_f_kind_jcnt4hm((void *)&gm_l11, t37, GM_CONV(gm_csguankko4lmhd, t38));
                            }
                            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)10ULL));
                            if (!t40) {
                                goto gm_lb7;
                            }
                            {
                                void * t41 = gm_l0;
                                void * t42 = GM_LD(void *, ((uint8_t *)t41));
                                void * t43 = (void *)(((uint8_t *)t42) + 8);
                                gm_t88rcucg1b7uk t44 = gm_l6;
                                gm_f_kind_jcnt4hm((void *)&gm_l12, t43, GM_CONV(gm_csguankko4lmhd, t44));
                            }
                            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)11ULL));
                            if (!t46) {
                                goto gm_lb7;
                            }
                            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            gm_l7 = t47;
                            {
                                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                                gm_b16_8 t50 = gm_f_append_sajo2rq((void *)NULL, cx, NULL, t49, ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tkaapcii86udk t51;
                                GM_ST(void *, ((uint8_t *)&t51 + 0), t48);
                                GM_ST(gm_b16_8, ((uint8_t *)&t51 + 8), t50);
                                uint64_t t52 = gm_l7;
                                gm_to6glrduves6o t53;
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t53 + 0), t51);
                                GM_ST(uint64_t, ((uint8_t *)&t53 + 24), t52);
                                gm_t6evimt84lndq t54;
                                GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t54 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t54 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)5ULL));
                                GM_ST(gm_to6glrduves6o, ((uint8_t *)&t54 + 16), t53);
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t54);
                                goto gm_fdone;
                            }
                        }
gm_lb7:;
                    }
gm_lb6:;
                    {
                        gm_t6evimt84lndq t55 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                        memset(&gm_l9, 0, sizeof gm_l9);
                        ((uint8_t *)&gm_l9)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l9 + 16), t55);
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_t6evimt84lndq t56 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t56);
                    goto gm_fdone;
                }
                gm_l9 = GM_ZERO(gm_ttk92ufj2f6eh);
            }
gm_lb4:;
            {
                memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l9), 112);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            {
                gm_t6evimt84lndq t57 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                memset(&gm_l8, 0, sizeof gm_l8);
                ((uint8_t *)&gm_l8)[0] = 0;
                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l8 + 16), t57);
            }
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 304, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l8), 112);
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
inline __attribute__((aligned(4))) void gm_f_convert_value_v1i8v3i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t88rcucg1b7uk a2, gm_t88rcucg1b7uk a3) {
    struct gm_fr_convert_value_v1i8v3i F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l2; /* from */
    gm_t88rcucg1b7uk gm_l3; /* to */
    unsigned __int128 gm_l4; /* bits */
    gm_tkaapcii86udk gm_l5; /* pl */
    gm_t88rcucg1b7uk gm_l6; /* pointee */
    uint64_t gm_l7; /* n */
    GM_STACK_CHECK(&F, 1071u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_ttk92ufj2f6eh gm_l8;
    gm_ttk92ufj2f6eh gm_l9;
    gm_tlehlk3mrhb8h gm_l10;
    gm_tlehlk3mrhb8h gm_l11;
    gm_tlehlk3mrhb8h gm_l12;
    gm_t88rcucg1b7uk t10 = gm_l2;
    gm_t88rcucg1b7uk t11 = gm_l3;
    uint8_t t12 = (gm_eq9m6mvtmgde(((uint8_t *)&t10), ((uint8_t *)&t11)));
    if (t12) {
        gm_t6evimt84lndq t13 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t13);
        goto gm_fdone;
    }
    {
        {
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)0ULL));
            if (!t15) {
                goto gm_lb2;
            }
            unsigned __int128 t16 = GM_LD(unsigned __int128, (((uint8_t *)&F.l1) + 16));
            gm_l4 = t16;
            {
                void * t17 = gm_l0;
                void * t18 = gm_l0;
                unsigned __int128 t19 = gm_l4;
                gm_t88rcucg1b7uk t20 = gm_l2;
                __int128 t21 = gm_f_int_value_6hmh8tj(t18, t19, GM_CONV(gm_csguankko4lmhd, t20));
                unsigned __int128 t22;
                memset(&t22, 0, sizeof t22); memcpy(&t22, ((uint8_t *)&t21), sizeof t22 < 16 ? sizeof t22 : 16);
                gm_t88rcucg1b7uk t23 = gm_l3;
                unsigned __int128 t24 = gm_f_wrap_bt8r149(t17, t22, GM_CONV(gm_csguankko4lmhd, t23));
                gm_t6evimt84lndq t25;
                GM_ST(uint8_t, (uint8_t *)&t25 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&t25 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&t25 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&t25 + 8, 0);
                GM_ST(uint64_t, (uint8_t *)&t25 + 32, 0);
                GM_ST(uint64_t, (uint8_t *)&t25 + 40, 0);
                GM_ST(uint8_t, ((uint8_t *)&t25 + 0), ((uint8_t)0ULL));
                GM_ST(unsigned __int128, ((uint8_t *)&t25 + 16), t24);
                memset(&gm_l8, 0, sizeof gm_l8);
                ((uint8_t *)&gm_l8)[0] = 0;
                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l8 + 16), t25);
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&F.l1) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)4ULL));
            if (!t27) {
                goto gm_lb3;
            }
            {
                memmove(((uint8_t *)&gm_l5), (((uint8_t *)&F.l1) + 16), 24);
            }
            {
                {
                    {
                        void * t28 = gm_l0;
                        void * t29 = GM_LD(void *, ((uint8_t *)t28));
                        void * t30 = (void *)(((uint8_t *)t29) + 8);
                        gm_t88rcucg1b7uk t31 = gm_l2;
                        gm_f_kind_jcnt4hm((void *)&gm_l10, t30, GM_CONV(gm_csguankko4lmhd, t31));
                    }
                    uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&gm_l10) + 0));
                    uint8_t t33 = (uint8_t)(t32 == ((uint8_t)8ULL));
                    if (!t33) {
                        goto gm_lb5;
                    }
                    gm_t88rcucg1b7uk t34 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l10) + 8) + 4));
                    gm_l6 = t34;
                    {
                        {
                            {
                                void * t35 = gm_l0;
                                void * t36 = GM_LD(void *, ((uint8_t *)t35));
                                void * t37 = (void *)(((uint8_t *)t36) + 8);
                                gm_t88rcucg1b7uk t38 = gm_l3;
                                gm_f_kind_jcnt4hm((void *)&gm_l11, t37, GM_CONV(gm_csguankko4lmhd, t38));
                            }
                            uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&gm_l11) + 0));
                            uint8_t t40 = (uint8_t)(t39 == ((uint8_t)10ULL));
                            if (!t40) {
                                goto gm_lb7;
                            }
                            {
                                void * t41 = gm_l0;
                                void * t42 = GM_LD(void *, ((uint8_t *)t41));
                                void * t43 = (void *)(((uint8_t *)t42) + 8);
                                gm_t88rcucg1b7uk t44 = gm_l6;
                                gm_f_kind_jcnt4hm((void *)&gm_l12, t43, GM_CONV(gm_csguankko4lmhd, t44));
                            }
                            uint8_t t45 = GM_LD(uint8_t, (((uint8_t *)&gm_l12) + 0));
                            uint8_t t46 = (uint8_t)(t45 == ((uint8_t)11ULL));
                            if (!t46) {
                                goto gm_lb7;
                            }
                            uint64_t t47 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                            gm_l7 = t47;
                            {
                                void * t48 = GM_LD(void *, ((uint8_t *)&gm_l5));
                                gm_b16_8 t49 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l5) + 8));
                                gm_b16_8 t50 = gm_f_append_sajo2rq_sso7d0d((void *)NULL, cx, NULL, t49, ((uint64_t)0ULL));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tkaapcii86udk t51;
                                GM_ST(void *, ((uint8_t *)&t51 + 0), t48);
                                GM_ST(gm_b16_8, ((uint8_t *)&t51 + 8), t50);
                                uint64_t t52 = gm_l7;
                                gm_to6glrduves6o t53;
                                GM_ST(gm_tkaapcii86udk, ((uint8_t *)&t53 + 0), t51);
                                GM_ST(uint64_t, ((uint8_t *)&t53 + 24), t52);
                                gm_t6evimt84lndq t54;
                                GM_ST(uint8_t, (uint8_t *)&t54 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t54 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t54 + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&t54 + 8, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t54 + 0), ((uint8_t)5ULL));
                                GM_ST(gm_to6glrduves6o, ((uint8_t *)&t54 + 16), t53);
                                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t54);
                                goto gm_fdone;
                            }
                        }
gm_lb7:;
                    }
gm_lb6:;
                    {
                        gm_t6evimt84lndq t55 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                        memset(&gm_l9, 0, sizeof gm_l9);
                        ((uint8_t *)&gm_l9)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l9 + 16), t55);
                    }
                    goto gm_lb4;
                }
gm_lb5:;
                {
                    gm_t6evimt84lndq t56 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t56);
                    goto gm_fdone;
                }
                gm_l9 = GM_ZERO(gm_ttk92ufj2f6eh);
            }
gm_lb4:;
            {
                memmove(((uint8_t *)&gm_l8), ((uint8_t *)&gm_l9), 112);
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            {
                gm_t6evimt84lndq t57 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l1));
                memset(&gm_l8, 0, sizeof gm_l8);
                ((uint8_t *)&gm_l8)[0] = 0;
                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l8 + 16), t57);
            }
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 304, 5);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l8), 112);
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
inline __attribute__((aligned(4))) void gm_f_fit_8hvi4bv(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_fit_8hvi4bv F;
    void * gm_l0; /* m */
    gm_t9qkh0rsooc8d gm_l2; /* flavor */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_b16_8 gm_l4; /* sym */
    gm_tl874t2atnlh3 gm_l5; /* span */
    GM_STACK_CHECK(&F, 540u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t8carr7mku484 gm_l7;
    gm_tbil905j7kv47 gm_l8;
    {
        void * t8 = gm_l0;
        gm_t88rcucg1b7uk t9 = gm_l3;
        gm_f_int_range_hue3vms((void *)&F.l6, (void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            {
                int32_t t10 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)a1)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l6)));
                uint8_t t11 = (t10 >= ((int32_t)0LL));
                if (!t11) {
                    goto gm_lb2;
                }
            }
            {
                int32_t t12 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)a1)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l6) + 48)));
                uint8_t t13 = (t12 <= ((int32_t)0LL));
                if (!t13) {
                    goto gm_lb2;
                }
            }
            {
                void * t14 = gm_l0;
                unsigned __int128 t15 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
                gm_t88rcucg1b7uk t16 = gm_l3;
                unsigned __int128 t17 = gm_f_wrap_bt8r149(t14, t15, GM_CONV(gm_csguankko4lmhd, t16));
                memset(&(*(gm_t8carr7mku484 *)gm_out), 0, sizeof (*(gm_t8carr7mku484 *)gm_out));
                ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out))[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 16), t17);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
            if (!t19) {
                goto gm_lb4;
            }
            {
                void * t20 = gm_l0;
                unsigned __int128 t21 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
                gm_t88rcucg1b7uk t22 = gm_l3;
                unsigned __int128 t23 = gm_f_wrap_bt8r149(t20, t21, GM_CONV(gm_csguankko4lmhd, t22));
                memset(&gm_l7, 0, sizeof gm_l7);
                ((uint8_t *)&gm_l7)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l7 + 16), t23);
            }
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)2ULL));
            if (!t25) {
                goto gm_lb5;
            }
            {
                void * t26 = gm_l0;
                uint8_t t27 = gm_f_is_negative_k87pp3n(&(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
                if (t27) {
                    memmove(((uint8_t *)&gm_l8), ((uint8_t *)&F.l6), 48);
                } else {
                    memmove(((uint8_t *)&gm_l8), (((uint8_t *)&F.l6) + 48), 48);
                }
                unsigned __int128 t28 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&gm_l8)));
                gm_t88rcucg1b7uk t29 = gm_l3;
                unsigned __int128 t30 = gm_f_wrap_bt8r149(t26, t28, GM_CONV(gm_csguankko4lmhd, t29));
                memset(&gm_l7, 0, sizeof gm_l7);
                ((uint8_t *)&gm_l7)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l7 + 16), t30);
            }
            goto gm_lb3;
        }
gm_lb5:;
        {
            {
                void * t31 = gm_l0;
                gm_tl874t2atnlh3 t32 = gm_l5;
                gm_b16_8 t33 = gm_l4;
                gm_tnpifv20irnph t34;
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t33);
                gm_b16_8 t35 = gm_f_format_eruojoe((void *)NULL, cx, NULL, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
                gm_t39uai1ajk3qv t37;
                gm_f_trap_jftbss6((void *)&t37, (void *)NULL, cx, NULL, t31, t32, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l7 + 8, 0);
                ((uint8_t *)&gm_l7)[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l7 + 16), t37);
            }
            goto gm_lb3;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 50, 5);
    }
gm_lb3:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l7), 112);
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
inline __attribute__((aligned(4))) void gm_f_fit_8hvi4bv_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_fit_8hvi4bv F;
    void * gm_l0; /* m */
    gm_t9qkh0rsooc8d gm_l2; /* flavor */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_b16_8 gm_l4; /* sym */
    gm_tl874t2atnlh3 gm_l5; /* span */
    GM_STACK_CHECK(&F, 540u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t8carr7mku484 gm_l7;
    gm_tbil905j7kv47 gm_l8;
    {
        void * t8 = gm_l0;
        gm_t88rcucg1b7uk t9 = gm_l3;
        gm_f_int_range_hue3vms_sso7d0d((void *)&F.l6, (void *)NULL, cx, NULL, t8, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            {
                int32_t t10 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)a1)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l6)));
                uint8_t t11 = (t10 >= ((int32_t)0LL));
                if (!t11) {
                    goto gm_lb2;
                }
            }
            {
                int32_t t12 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)a1)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l6) + 48)));
                uint8_t t13 = (t12 <= ((int32_t)0LL));
                if (!t13) {
                    goto gm_lb2;
                }
            }
            {
                void * t14 = gm_l0;
                unsigned __int128 t15 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
                gm_t88rcucg1b7uk t16 = gm_l3;
                unsigned __int128 t17 = gm_f_wrap_bt8r149(t14, t15, GM_CONV(gm_csguankko4lmhd, t16));
                memset(&(*(gm_t8carr7mku484 *)gm_out), 0, sizeof (*(gm_t8carr7mku484 *)gm_out));
                ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out))[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 16), t17);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t19 = (uint8_t)(t18 == ((uint8_t)1ULL));
            if (!t19) {
                goto gm_lb4;
            }
            {
                void * t20 = gm_l0;
                unsigned __int128 t21 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
                gm_t88rcucg1b7uk t22 = gm_l3;
                unsigned __int128 t23 = gm_f_wrap_bt8r149(t20, t21, GM_CONV(gm_csguankko4lmhd, t22));
                memset(&gm_l7, 0, sizeof gm_l7);
                ((uint8_t *)&gm_l7)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l7 + 16), t23);
            }
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t24 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t25 = (uint8_t)(t24 == ((uint8_t)2ULL));
            if (!t25) {
                goto gm_lb5;
            }
            {
                void * t26 = gm_l0;
                uint8_t t27 = gm_f_is_negative_k87pp3n(&(*(gm_tbil905j7kv47 *)((uint8_t *)a1)));
                if (t27) {
                    memmove(((uint8_t *)&gm_l8), ((uint8_t *)&F.l6), 48);
                } else {
                    memmove(((uint8_t *)&gm_l8), (((uint8_t *)&F.l6) + 48), 48);
                }
                unsigned __int128 t28 = gm_f_bits128_jigkui4(&(*(gm_tbil905j7kv47 *)((uint8_t *)&gm_l8)));
                gm_t88rcucg1b7uk t29 = gm_l3;
                unsigned __int128 t30 = gm_f_wrap_bt8r149(t26, t28, GM_CONV(gm_csguankko4lmhd, t29));
                memset(&gm_l7, 0, sizeof gm_l7);
                ((uint8_t *)&gm_l7)[0] = 0;
                GM_ST(unsigned __int128, ((uint8_t *)&gm_l7 + 16), t30);
            }
            goto gm_lb3;
        }
gm_lb5:;
        {
            {
                void * t31 = gm_l0;
                gm_tl874t2atnlh3 t32 = gm_l5;
                gm_b16_8 t33 = gm_l4;
                gm_tnpifv20irnph t34;
                GM_ST(gm_b16_8, ((uint8_t *)&t34 + 0), t33);
                gm_b16_8 t35 = gm_f_format_eruojoe_sso7d0d((void *)NULL, cx, NULL, t34);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
                gm_t39uai1ajk3qv t37;
                gm_f_trap_jftbss6_sso7d0d((void *)&t37, (void *)NULL, cx, NULL, t31, t32, t36);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l7 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l7 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l7 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l7 + 8, 0);
                ((uint8_t *)&gm_l7)[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l7 + 16), t37);
            }
            goto gm_lb3;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 50, 5);
    }
gm_lb3:;
    {
        memmove(gm_out, ((uint8_t *)&gm_l7), 112);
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
__attribute__((aligned(4))) void gm_f_fit_small_7o94i8v(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, __int128 a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_fit_small_7o94i8v F;
    void * gm_l0; /* m */
    __int128 gm_l1; /* exact */
    gm_t9qkh0rsooc8d gm_l2; /* flavor */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_b16_8 gm_l4; /* sym */
    gm_tl874t2atnlh3 gm_l5; /* span */
    gm_ttovhfee8mf28 gm_l6; /* info */
    __int128 gm_l7; /* lo */
    __int128 gm_l8; /* hi */
    GM_STACK_CHECK(&F, 842u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t8carr7mku484 gm_l9;
    __int128 gm_l10;
    void * t8 = gm_l0;
    gm_t88rcucg1b7uk t9 = gm_l3;
    gm_ttovhfee8mf28 t10 = gm_f_int_info_2r9qb5n(t8, GM_CONV(gm_csguankko4lmhd, t9));
    gm_l6 = t10;
    uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
    if (t11) {
        uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 4));
        uint32_t x15 = t12;
        uint32_t r13 = (uint32_t)(x15 - ((uint32_t)1ULL)); bool o14 = r13 > x15;
        if (o14) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 60, 48);
        uint32_t t16 = r13;
        unsigned __int128 n17 = (unsigned __int128)t16;
        if (n17 >= 128) gm_trap_shift((uint64_t)n17, "i128", gm_srcue4ionbe9lgh, 60, 36);
        __int128 r18 = (__int128)((unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n17);
        bool o19 = (__int128)(r18 >> (int)n17) != ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o19) gm_trap("integer overflow in `<<`", gm_srcue4ionbe9lgh, 60, 36);
        __int128 t20 = r18;
        if (t20 == ((__int128)(((unsigned __int128)9223372036854775808u << 64) | 0u))) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 60, 34);
        __int128 t21 = (__int128)((unsigned __int128)0 - (unsigned __int128)t20);
        gm_l7 = t21;
    } else {
        gm_l7 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    }
    uint8_t t22 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
    if (t22) {
        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 4));
        uint32_t x26 = t23;
        uint32_t r24 = (uint32_t)(x26 - ((uint32_t)1ULL)); bool o25 = r24 > x26;
        if (o25) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 61, 47);
        uint32_t t27 = r24;
        unsigned __int128 n28 = (unsigned __int128)t27;
        if (n28 >= 128) gm_trap_shift((uint64_t)n28, "i128", gm_srcue4ionbe9lgh, 61, 35);
        __int128 r29 = (__int128)((unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n28);
        bool o30 = (__int128)(r29 >> (int)n28) != ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o30) gm_trap("integer overflow in `<<`", gm_srcue4ionbe9lgh, 61, 35);
        __int128 t31 = r29;
        __int128 r32; bool o33 = __builtin_sub_overflow(t31, ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)), &r32);
        if (o33) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 61, 34);
        __int128 t34 = r32;
        gm_l8 = t34;
    } else {
        uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 4));
        unsigned __int128 n36 = (unsigned __int128)t35;
        if (n36 >= 128) gm_trap_shift((uint64_t)n36, "i128", gm_srcue4ionbe9lgh, 61, 73);
        __int128 r37 = (__int128)((unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n36);
        bool o38 = (__int128)(r37 >> (int)n36) != ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o38) gm_trap("integer overflow in `<<`", gm_srcue4ionbe9lgh, 61, 73);
        __int128 t39 = r37;
        __int128 r40; bool o41 = __builtin_sub_overflow(t39, ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)), &r40);
        if (o41) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 61, 72);
        __int128 t42 = r40;
        gm_l8 = t42;
    }
    {
        {
            __int128 t43 = gm_l1;
            __int128 t44 = gm_l7;
            uint8_t t45 = (t43 >= t44);
            if (!t45) {
                goto gm_lb2;
            }
            __int128 t46 = gm_l1;
            __int128 t47 = gm_l8;
            uint8_t t48 = (t46 <= t47);
            if (!t48) {
                goto gm_lb2;
            }
            void * t49 = gm_l0;
            __int128 t50 = gm_l1;
            unsigned __int128 t51;
            memset(&t51, 0, sizeof t51); memcpy(&t51, ((uint8_t *)&t50), sizeof t51 < 16 ? sizeof t51 : 16);
            gm_t88rcucg1b7uk t52 = gm_l3;
            unsigned __int128 t53 = gm_f_wrap_bt8r149(t49, t51, GM_CONV(gm_csguankko4lmhd, t52));
            memset(&(*(gm_t8carr7mku484 *)gm_out), 0, sizeof (*(gm_t8carr7mku484 *)gm_out));
            ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out))[0] = 0;
            GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 16), t53);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)1ULL));
            if (!t55) {
                goto gm_lb4;
            }
            void * t56 = gm_l0;
            __int128 t57 = gm_l1;
            unsigned __int128 t58;
            memset(&t58, 0, sizeof t58); memcpy(&t58, ((uint8_t *)&t57), sizeof t58 < 16 ? sizeof t58 : 16);
            gm_t88rcucg1b7uk t59 = gm_l3;
            unsigned __int128 t60 = gm_f_wrap_bt8r149(t56, t58, GM_CONV(gm_csguankko4lmhd, t59));
            memset(&gm_l9, 0, sizeof gm_l9);
            ((uint8_t *)&gm_l9)[0] = 0;
            GM_ST(unsigned __int128, ((uint8_t *)&gm_l9 + 16), t60);
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t62 = (uint8_t)(t61 == ((uint8_t)2ULL));
            if (!t62) {
                goto gm_lb5;
            }
            void * t63 = gm_l0;
            __int128 t64 = gm_l1;
            uint8_t t65 = (t64 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (t65) {
                __int128 t66 = gm_l7;
                gm_l10 = t66;
            } else {
                __int128 t67 = gm_l8;
                gm_l10 = t67;
            }
            __int128 t68 = gm_l10;
            unsigned __int128 t69;
            memset(&t69, 0, sizeof t69); memcpy(&t69, ((uint8_t *)&t68), sizeof t69 < 16 ? sizeof t69 : 16);
            gm_t88rcucg1b7uk t70 = gm_l3;
            unsigned __int128 t71 = gm_f_wrap_bt8r149(t63, t69, GM_CONV(gm_csguankko4lmhd, t70));
            memset(&gm_l9, 0, sizeof gm_l9);
            ((uint8_t *)&gm_l9)[0] = 0;
            GM_ST(unsigned __int128, ((uint8_t *)&gm_l9 + 16), t71);
            goto gm_lb3;
        }
gm_lb5:;
        {
            {
                void * t72 = gm_l0;
                gm_tl874t2atnlh3 t73 = gm_l5;
                gm_b16_8 t74 = gm_l4;
                gm_tnpifv20irnph t75;
                GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t74);
                gm_b16_8 t76 = gm_f_format_eruojoe((void *)NULL, cx, NULL, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
                gm_t39uai1ajk3qv t78;
                gm_f_trap_jftbss6((void *)&t78, (void *)NULL, cx, NULL, t72, t73, t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l9 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l9 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l9 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l9 + 8, 0);
                ((uint8_t *)&gm_l9)[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l9 + 16), t78);
            }
            goto gm_lb3;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 63, 5);
    }
gm_lb3:;
    memmove(gm_out, ((uint8_t *)&gm_l9), 112);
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
__attribute__((aligned(4))) void gm_f_fit_small_7o94i8v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, __int128 a1, gm_t9qkh0rsooc8d a2, gm_t88rcucg1b7uk a3, gm_b16_8 a4, gm_tl874t2atnlh3 a5) {
    struct gm_fr_fit_small_7o94i8v F;
    void * gm_l0; /* m */
    __int128 gm_l1; /* exact */
    gm_t9qkh0rsooc8d gm_l2; /* flavor */
    gm_t88rcucg1b7uk gm_l3; /* t */
    gm_b16_8 gm_l4; /* sym */
    gm_tl874t2atnlh3 gm_l5; /* span */
    gm_ttovhfee8mf28 gm_l6; /* info */
    __int128 gm_l7; /* lo */
    __int128 gm_l8; /* hi */
    GM_STACK_CHECK(&F, 842u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_l5 = a5;
    gm_t8carr7mku484 gm_l9;
    __int128 gm_l10;
    void * t8 = gm_l0;
    gm_t88rcucg1b7uk t9 = gm_l3;
    gm_ttovhfee8mf28 t10 = gm_f_int_info_2r9qb5n(t8, GM_CONV(gm_csguankko4lmhd, t9));
    gm_l6 = t10;
    uint8_t t11 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
    if (t11) {
        uint32_t t12 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 4));
        uint32_t x15 = t12;
        uint32_t r13 = (uint32_t)(x15 - ((uint32_t)1ULL)); bool o14 = r13 > x15;
        if (o14) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 60, 48);
        uint32_t t16 = r13;
        unsigned __int128 n17 = (unsigned __int128)t16;
        if (n17 >= 128) gm_trap_shift((uint64_t)n17, "i128", gm_srcue4ionbe9lgh, 60, 36);
        __int128 r18 = (__int128)((unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n17);
        bool o19 = (__int128)(r18 >> (int)n17) != ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o19) gm_trap("integer overflow in `<<`", gm_srcue4ionbe9lgh, 60, 36);
        __int128 t20 = r18;
        if (t20 == ((__int128)(((unsigned __int128)9223372036854775808u << 64) | 0u))) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 60, 34);
        __int128 t21 = (__int128)((unsigned __int128)0 - (unsigned __int128)t20);
        gm_l7 = t21;
    } else {
        gm_l7 = ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL));
    }
    uint8_t t22 = GM_LD(uint8_t, ((uint8_t *)&gm_l6));
    if (t22) {
        uint32_t t23 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 4));
        uint32_t x26 = t23;
        uint32_t r24 = (uint32_t)(x26 - ((uint32_t)1ULL)); bool o25 = r24 > x26;
        if (o25) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 61, 47);
        uint32_t t27 = r24;
        unsigned __int128 n28 = (unsigned __int128)t27;
        if (n28 >= 128) gm_trap_shift((uint64_t)n28, "i128", gm_srcue4ionbe9lgh, 61, 35);
        __int128 r29 = (__int128)((unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n28);
        bool o30 = (__int128)(r29 >> (int)n28) != ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o30) gm_trap("integer overflow in `<<`", gm_srcue4ionbe9lgh, 61, 35);
        __int128 t31 = r29;
        __int128 r32; bool o33 = __builtin_sub_overflow(t31, ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)), &r32);
        if (o33) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 61, 34);
        __int128 t34 = r32;
        gm_l8 = t34;
    } else {
        uint32_t t35 = GM_LD(uint32_t, (((uint8_t *)&gm_l6) + 4));
        unsigned __int128 n36 = (unsigned __int128)t35;
        if (n36 >= 128) gm_trap_shift((uint64_t)n36, "i128", gm_srcue4ionbe9lgh, 61, 73);
        __int128 r37 = (__int128)((unsigned __int128)((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n36);
        bool o38 = (__int128)(r37 >> (int)n36) != ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o38) gm_trap("integer overflow in `<<`", gm_srcue4ionbe9lgh, 61, 73);
        __int128 t39 = r37;
        __int128 r40; bool o41 = __builtin_sub_overflow(t39, ((__int128)(((unsigned __int128)0ULL << 64) | 1ULL)), &r40);
        if (o41) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 61, 72);
        __int128 t42 = r40;
        gm_l8 = t42;
    }
    {
        {
            __int128 t43 = gm_l1;
            __int128 t44 = gm_l7;
            uint8_t t45 = (t43 >= t44);
            if (!t45) {
                goto gm_lb2;
            }
            __int128 t46 = gm_l1;
            __int128 t47 = gm_l8;
            uint8_t t48 = (t46 <= t47);
            if (!t48) {
                goto gm_lb2;
            }
            void * t49 = gm_l0;
            __int128 t50 = gm_l1;
            unsigned __int128 t51;
            memset(&t51, 0, sizeof t51); memcpy(&t51, ((uint8_t *)&t50), sizeof t51 < 16 ? sizeof t51 : 16);
            gm_t88rcucg1b7uk t52 = gm_l3;
            unsigned __int128 t53 = gm_f_wrap_bt8r149(t49, t51, GM_CONV(gm_csguankko4lmhd, t52));
            memset(&(*(gm_t8carr7mku484 *)gm_out), 0, sizeof (*(gm_t8carr7mku484 *)gm_out));
            ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out))[0] = 0;
            GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 16), t53);
            goto gm_fdone;
        }
gm_lb2:;
    }
gm_lb1:;
    {
        {
            uint8_t t54 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t55 = (uint8_t)(t54 == ((uint8_t)1ULL));
            if (!t55) {
                goto gm_lb4;
            }
            void * t56 = gm_l0;
            __int128 t57 = gm_l1;
            unsigned __int128 t58;
            memset(&t58, 0, sizeof t58); memcpy(&t58, ((uint8_t *)&t57), sizeof t58 < 16 ? sizeof t58 : 16);
            gm_t88rcucg1b7uk t59 = gm_l3;
            unsigned __int128 t60 = gm_f_wrap_bt8r149(t56, t58, GM_CONV(gm_csguankko4lmhd, t59));
            memset(&gm_l9, 0, sizeof gm_l9);
            ((uint8_t *)&gm_l9)[0] = 0;
            GM_ST(unsigned __int128, ((uint8_t *)&gm_l9 + 16), t60);
            goto gm_lb3;
        }
gm_lb4:;
        {
            uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&gm_l2) + 0));
            uint8_t t62 = (uint8_t)(t61 == ((uint8_t)2ULL));
            if (!t62) {
                goto gm_lb5;
            }
            void * t63 = gm_l0;
            __int128 t64 = gm_l1;
            uint8_t t65 = (t64 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
            if (t65) {
                __int128 t66 = gm_l7;
                gm_l10 = t66;
            } else {
                __int128 t67 = gm_l8;
                gm_l10 = t67;
            }
            __int128 t68 = gm_l10;
            unsigned __int128 t69;
            memset(&t69, 0, sizeof t69); memcpy(&t69, ((uint8_t *)&t68), sizeof t69 < 16 ? sizeof t69 : 16);
            gm_t88rcucg1b7uk t70 = gm_l3;
            unsigned __int128 t71 = gm_f_wrap_bt8r149(t63, t69, GM_CONV(gm_csguankko4lmhd, t70));
            memset(&gm_l9, 0, sizeof gm_l9);
            ((uint8_t *)&gm_l9)[0] = 0;
            GM_ST(unsigned __int128, ((uint8_t *)&gm_l9 + 16), t71);
            goto gm_lb3;
        }
gm_lb5:;
        {
            {
                void * t72 = gm_l0;
                gm_tl874t2atnlh3 t73 = gm_l5;
                gm_b16_8 t74 = gm_l4;
                gm_tnpifv20irnph t75;
                GM_ST(gm_b16_8, ((uint8_t *)&t75 + 0), t74);
                gm_b16_8 t76 = gm_f_format_eruojoe_sso7d0d((void *)NULL, cx, NULL, t75);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&t76));
                gm_t39uai1ajk3qv t78;
                gm_f_trap_jftbss6_sso7d0d((void *)&t78, (void *)NULL, cx, NULL, t72, t73, t77);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                GM_ST(uint8_t, (uint8_t *)&gm_l9 + 1, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l9 + 2, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l9 + 4, 0);
                GM_ST(uint64_t, (uint8_t *)&gm_l9 + 8, 0);
                ((uint8_t *)&gm_l9)[0] = 1;
                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l9 + 16), t78);
            }
            goto gm_lb3;
        }
gm_lb6:;
        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 63, 5);
    }
gm_lb3:;
    memmove(gm_out, ((uint8_t *)&gm_l9), 112);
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
inline __attribute__((aligned(4))) void gm_f_float_exact_1g17c6c(void *gm_out, void *env, gm_node *cx, gm_node *inst, double a0) {
    struct gm_fr_float_exact_1g17c6c F;
    double gm_l0; /* x */
    uint64_t gm_l1; /* raw */
    uint8_t gm_l2; /* negative */
    int64_t gm_l3; /* exp */
    uint64_t gm_l4; /* mant */
    int64_t gm_l5; /* e */
    GM_STACK_CHECK(&F, 734u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    double t2 = gm_l0;
    double t3 = gm_l0;
    double t4 = (t2 - t3);
    uint8_t t5 = (!(t4 == ((double)0e0)));
    if (t5) {
        memset(&(*(gm_t4i3pu9sf6271 *)gm_out), 0, sizeof (*(gm_t4i3pu9sf6271 *)gm_out));
        goto gm_fdone;
    }
    double t6 = gm_l0;
    uint64_t t7;
    memset(&t7, 0, sizeof t7); memcpy(&t7, ((uint8_t *)&t6), sizeof t7 < 8 ? sizeof t7 : 8);
    gm_l1 = t7;
    uint64_t t8 = gm_l1;
    unsigned __int128 n9 = (unsigned __int128)((uint64_t)63ULL);
    if (n9 >= 64) gm_trap_shift((uint64_t)n9, "u64", gm_srcue4ionbe9lgh, 319, 17);
    uint64_t t10 = (uint64_t)(t8 >> (int)n9);
    uint8_t t11 = ((t10 == ((uint64_t)1ULL)));
    gm_l2 = t11;
    uint64_t t12 = gm_l1;
    unsigned __int128 n13 = (unsigned __int128)((uint64_t)52ULL);
    if (n13 >= 64) gm_trap_shift((uint64_t)n13, "u64", gm_srcue4ionbe9lgh, 320, 14);
    uint64_t t14 = (uint64_t)(t12 >> (int)n13);
    uint64_t t15 = (uint64_t)(t14 & ((uint64_t)2047ULL));
    int64_t t16;
    memset(&t16, 0, sizeof t16); memcpy(&t16, ((uint8_t *)&t15), sizeof t16 < 8 ? sizeof t16 : 8);
    gm_l3 = t16;
    uint64_t t17 = gm_l1;
    uint64_t t18 = (uint64_t)(t17 & ((uint64_t)4503599627370495ULL));
    gm_l4 = t18;
    int64_t t19 = gm_l3;
    uint8_t t20 = ((t19 == ((int64_t)0LL)));
    if (t20) {
        gm_l3 = ((int64_t)1LL);
    } else {
        uint64_t t21 = gm_l4;
        unsigned __int128 n22 = (unsigned __int128)((uint64_t)52ULL);
        if (n22 >= 64) gm_trap_shift((uint64_t)n22, "u64", gm_srcue4ionbe9lgh, 325, 17);
        uint64_t r23 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n22);
        bool o24 = (uint64_t)(r23 >> (int)n22) != ((uint64_t)1ULL);
        if (o24) gm_trap("integer overflow in `<<`", gm_srcue4ionbe9lgh, 325, 17);
        uint64_t t25 = r23;
        uint64_t t26 = (uint64_t)(t21 | t25);
        gm_l4 = t26;
    }
    int64_t t27 = gm_l3;
    int64_t r28; bool o29 = __builtin_sub_overflow(t27, ((int64_t)1075LL), &r28);
    if (o29) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 327, 10);
    int64_t t30 = r28;
    gm_l5 = t30;
    {
        uint64_t t31 = gm_l4;
        gm_f_from_u64_ud13q5v((void *)&F.l6, (void *)NULL, cx, NULL, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t32 = gm_l2;
    if (t32) {
        gm_tbil905j7kv47 t33 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l6));
        gm_f_neg_agd5c5k((void *)&F.l6, (void *)NULL, cx, NULL, &t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    int64_t t34 = gm_l5;
    uint8_t t35 = (t34 >= ((int64_t)0LL));
    if (t35) {
        int64_t t36 = gm_l5;
        gm_tbil905j7kv47 t37 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l6));
        uint64_t t38;
        memset(&t38, 0, sizeof t38); memcpy(&t38, ((uint8_t *)&t36), sizeof t38 < 8 ? sizeof t38 : 8);
        gm_tbil905j7kv47 t39;
        gm_f_shl_qqecl81((void *)&t39, (void *)NULL, cx, NULL, &t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5sshbe29di0m t40;
        gm_f_from_int_ofjuoqh((void *)&t40, (void *)NULL, cx, NULL, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 97, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 98, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 100, 0);
        GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out)), t40);
        ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out))[96] = 1;
        goto gm_fdone;
    }
    {
        gm_tbil905j7kv47 t41 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l6));
        gm_tbil905j7kv47 t42;
        gm_f_one_08qg1op((void *)&t42, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        int64_t t43 = gm_l5;
        if (t43 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 331, 38);
        int64_t t44 = (int64_t)((uint64_t)0 - (uint64_t)t43);
        uint64_t t45;
        memset(&t45, 0, sizeof t45); memcpy(&t45, ((uint8_t *)&t44), sizeof t45 < 8 ? sizeof t45 : 8);
        gm_tbil905j7kv47 t46;
        gm_f_shl_qqecl81((void *)&t46, (void *)NULL, cx, NULL, &t42, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5sshbe29di0m t47;
        gm_f_new_2jv6hag((void *)&t47, (void *)NULL, cx, NULL, &t41, &t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 97, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 98, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 100, 0);
        GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out)), t47);
        ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out))[96] = 1;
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
inline __attribute__((aligned(4))) void gm_f_float_exact_1g17c6c_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, double a0) {
    struct gm_fr_float_exact_1g17c6c F;
    double gm_l0; /* x */
    uint64_t gm_l1; /* raw */
    uint8_t gm_l2; /* negative */
    int64_t gm_l3; /* exp */
    uint64_t gm_l4; /* mant */
    int64_t gm_l5; /* e */
    GM_STACK_CHECK(&F, 734u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    double t2 = gm_l0;
    double t3 = gm_l0;
    double t4 = (t2 - t3);
    uint8_t t5 = (!(t4 == ((double)0e0)));
    if (t5) {
        memset(&(*(gm_t4i3pu9sf6271 *)gm_out), 0, sizeof (*(gm_t4i3pu9sf6271 *)gm_out));
        goto gm_fdone;
    }
    double t6 = gm_l0;
    uint64_t t7;
    memset(&t7, 0, sizeof t7); memcpy(&t7, ((uint8_t *)&t6), sizeof t7 < 8 ? sizeof t7 : 8);
    gm_l1 = t7;
    uint64_t t8 = gm_l1;
    unsigned __int128 n9 = (unsigned __int128)((uint64_t)63ULL);
    if (n9 >= 64) gm_trap_shift((uint64_t)n9, "u64", gm_srcue4ionbe9lgh, 319, 17);
    uint64_t t10 = (uint64_t)(t8 >> (int)n9);
    uint8_t t11 = ((t10 == ((uint64_t)1ULL)));
    gm_l2 = t11;
    uint64_t t12 = gm_l1;
    unsigned __int128 n13 = (unsigned __int128)((uint64_t)52ULL);
    if (n13 >= 64) gm_trap_shift((uint64_t)n13, "u64", gm_srcue4ionbe9lgh, 320, 14);
    uint64_t t14 = (uint64_t)(t12 >> (int)n13);
    uint64_t t15 = (uint64_t)(t14 & ((uint64_t)2047ULL));
    int64_t t16;
    memset(&t16, 0, sizeof t16); memcpy(&t16, ((uint8_t *)&t15), sizeof t16 < 8 ? sizeof t16 : 8);
    gm_l3 = t16;
    uint64_t t17 = gm_l1;
    uint64_t t18 = (uint64_t)(t17 & ((uint64_t)4503599627370495ULL));
    gm_l4 = t18;
    int64_t t19 = gm_l3;
    uint8_t t20 = ((t19 == ((int64_t)0LL)));
    if (t20) {
        gm_l3 = ((int64_t)1LL);
    } else {
        uint64_t t21 = gm_l4;
        unsigned __int128 n22 = (unsigned __int128)((uint64_t)52ULL);
        if (n22 >= 64) gm_trap_shift((uint64_t)n22, "u64", gm_srcue4ionbe9lgh, 325, 17);
        uint64_t r23 = (uint64_t)((uint64_t)((uint64_t)1ULL) << (int)n22);
        bool o24 = (uint64_t)(r23 >> (int)n22) != ((uint64_t)1ULL);
        if (o24) gm_trap("integer overflow in `<<`", gm_srcue4ionbe9lgh, 325, 17);
        uint64_t t25 = r23;
        uint64_t t26 = (uint64_t)(t21 | t25);
        gm_l4 = t26;
    }
    int64_t t27 = gm_l3;
    int64_t r28; bool o29 = __builtin_sub_overflow(t27, ((int64_t)1075LL), &r28);
    if (o29) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 327, 10);
    int64_t t30 = r28;
    gm_l5 = t30;
    {
        uint64_t t31 = gm_l4;
        gm_f_from_u64_ud13q5v_sso7d0d((void *)&F.l6, (void *)NULL, cx, NULL, t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t32 = gm_l2;
    if (t32) {
        gm_tbil905j7kv47 t33 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l6));
        gm_f_neg_agd5c5k_sso7d0d((void *)&F.l6, (void *)NULL, cx, NULL, &t33);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    int64_t t34 = gm_l5;
    uint8_t t35 = (t34 >= ((int64_t)0LL));
    if (t35) {
        int64_t t36 = gm_l5;
        gm_tbil905j7kv47 t37 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l6));
        uint64_t t38;
        memset(&t38, 0, sizeof t38); memcpy(&t38, ((uint8_t *)&t36), sizeof t38 < 8 ? sizeof t38 : 8);
        gm_tbil905j7kv47 t39;
        gm_f_shl_qqecl81_sso7d0d((void *)&t39, (void *)NULL, cx, NULL, &t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5sshbe29di0m t40;
        gm_f_from_int_ofjuoqh_sso7d0d((void *)&t40, (void *)NULL, cx, NULL, &t39);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 97, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 98, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 100, 0);
        GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out)), t40);
        ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out))[96] = 1;
        goto gm_fdone;
    }
    {
        gm_tbil905j7kv47 t41 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l6));
        gm_tbil905j7kv47 t42;
        gm_f_one_08qg1op_sso7d0d((void *)&t42, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        int64_t t43 = gm_l5;
        if (t43 == ((int64_t)(-9223372036854775807LL - 1))) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 331, 38);
        int64_t t44 = (int64_t)((uint64_t)0 - (uint64_t)t43);
        uint64_t t45;
        memset(&t45, 0, sizeof t45); memcpy(&t45, ((uint8_t *)&t44), sizeof t45 < 8 ? sizeof t45 : 8);
        gm_tbil905j7kv47 t46;
        gm_f_shl_qqecl81_sso7d0d((void *)&t46, (void *)NULL, cx, NULL, &t42, t45);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5sshbe29di0m t47;
        gm_f_new_2jv6hag_sso7d0d((void *)&t47, (void *)NULL, cx, NULL, &t41, &t46);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 97, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 98, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 100, 0);
        GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out)), t47);
        ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out))[96] = 1;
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
inline __attribute__((aligned(4))) double gm_f_float_rem_24loign(void *env, gm_node *cx, gm_node *inst, double a0, double a1) {
    struct gm_fr_float_rem_24loign F;
    double gm_l0; /* x */
    double gm_l1; /* y */
    GM_STACK_CHECK(&F, 1084u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l7;
    uint8_t gm_l8;
    gm_t4i3pu9sf6271 gm_l9;
    gm_t4i3pu9sf6271 gm_l10;
    double gm_l11;
    double t2 = gm_l0;
    double t3 = gm_l0;
    double t4 = (t2 - t3);
    uint8_t t5 = (!(t4 == ((double)0e0)));
    if (t5) {
        gm_l8 = ((uint8_t)1);
    } else {
        double t6 = gm_l1;
        uint8_t t7 = ((t6 == ((double)0e0)));
        gm_l8 = t7;
    }
    uint8_t t8 = gm_l8;
    if (t8) {
        gm_l7 = ((uint8_t)1);
    } else {
        double t9 = gm_l1;
        double t10 = gm_l1;
        uint8_t t11 = (!(t9 == t10));
        gm_l7 = t11;
    }
    uint8_t t12 = gm_l7;
    if (t12) {
        double t13 = (((double)0e0) / ((double)0e0));
        F.ret = t13;
        goto gm_fret;
    }
    double t14 = gm_l1;
    double t15 = gm_l1;
    double t16 = (t14 - t15);
    uint8_t t17 = (!(t16 == ((double)0e0)));
    if (t17) {
        double t18 = gm_l0;
        F.ret = t18;
        goto gm_fret;
    }
    {
        double t19 = gm_l0;
        gm_f_float_exact_1g17c6c((void *)&gm_l9, (void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l9))[96] != 0);
    if (t20) {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l9), 96);
    } else {
        double t21 = (((double)0e0) / ((double)0e0));
        F.ret = t21;
        goto gm_fret;
    }
    {
        double t22 = gm_l1;
        gm_f_float_exact_1g17c6c((void *)&gm_l10, (void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l10))[96] != 0);
    if (t23) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l10), 96);
    } else {
        double t24 = (((double)0e0) / ((double)0e0));
        F.ret = t24;
        goto gm_fret;
    }
    {
        gm_t5sshbe29di0m t25 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l2));
        gm_t5sshbe29di0m t26 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l3));
        gm_f_div_d8sd4qc((void *)&F.l4, (void *)NULL, cx, NULL, &t25, &t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_tbil905j7kv47 t27 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l4));
        gm_tbil905j7kv47 t28 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l4) + 48));
        gm_f_div_f0qrfbr((void *)&F.l5, (void *)NULL, cx, NULL, &t27, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t5sshbe29di0m t29 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l2));
        gm_t5sshbe29di0m t30 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l3));
        gm_t5sshbe29di0m t31;
        gm_f_from_int_ofjuoqh((void *)&t31, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5sshbe29di0m t32;
        gm_f_mul_od1e7nd((void *)&t32, (void *)NULL, cx, NULL, &t30, &t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_sub_mler6q8((void *)&F.l6, (void *)NULL, cx, NULL, &t29, &t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint8_t t33 = gm_f_is_zero_5aept6u(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l6)));
        if (t33) {
            double t34 = gm_l0;
            uint8_t t35 = (t34 < ((double)0e0));
            if (t35) {
                double t36 = -((double)0e0);
                gm_l11 = t36;
            } else {
                gm_l11 = ((double)0e0);
            }
            double t37 = gm_l11;
            F.ret = t37;
            goto gm_fret;
        }
    }
    {
        double t38 = gm_f_to_f64_4avhrht((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t38;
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
inline __attribute__((aligned(4))) double gm_f_float_rem_24loign_sso7d0d(void *env, gm_node *cx, gm_node *inst, double a0, double a1) {
    struct gm_fr_float_rem_24loign F;
    double gm_l0; /* x */
    double gm_l1; /* y */
    GM_STACK_CHECK(&F, 1084u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l7;
    uint8_t gm_l8;
    gm_t4i3pu9sf6271 gm_l9;
    gm_t4i3pu9sf6271 gm_l10;
    double gm_l11;
    double t2 = gm_l0;
    double t3 = gm_l0;
    double t4 = (t2 - t3);
    uint8_t t5 = (!(t4 == ((double)0e0)));
    if (t5) {
        gm_l8 = ((uint8_t)1);
    } else {
        double t6 = gm_l1;
        uint8_t t7 = ((t6 == ((double)0e0)));
        gm_l8 = t7;
    }
    uint8_t t8 = gm_l8;
    if (t8) {
        gm_l7 = ((uint8_t)1);
    } else {
        double t9 = gm_l1;
        double t10 = gm_l1;
        uint8_t t11 = (!(t9 == t10));
        gm_l7 = t11;
    }
    uint8_t t12 = gm_l7;
    if (t12) {
        double t13 = (((double)0e0) / ((double)0e0));
        F.ret = t13;
        goto gm_fret;
    }
    double t14 = gm_l1;
    double t15 = gm_l1;
    double t16 = (t14 - t15);
    uint8_t t17 = (!(t16 == ((double)0e0)));
    if (t17) {
        double t18 = gm_l0;
        F.ret = t18;
        goto gm_fret;
    }
    {
        double t19 = gm_l0;
        gm_f_float_exact_1g17c6c_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t19);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t20 = (uint8_t)((((uint8_t *)&gm_l9))[96] != 0);
    if (t20) {
        memmove(((uint8_t *)&F.l2), ((uint8_t *)&gm_l9), 96);
    } else {
        double t21 = (((double)0e0) / ((double)0e0));
        F.ret = t21;
        goto gm_fret;
    }
    {
        double t22 = gm_l1;
        gm_f_float_exact_1g17c6c_sso7d0d((void *)&gm_l10, (void *)NULL, cx, NULL, t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t23 = (uint8_t)((((uint8_t *)&gm_l10))[96] != 0);
    if (t23) {
        memmove(((uint8_t *)&F.l3), ((uint8_t *)&gm_l10), 96);
    } else {
        double t24 = (((double)0e0) / ((double)0e0));
        F.ret = t24;
        goto gm_fret;
    }
    {
        gm_t5sshbe29di0m t25 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l2));
        gm_t5sshbe29di0m t26 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l3));
        gm_f_div_d8sd4qc_sso7d0d((void *)&F.l4, (void *)NULL, cx, NULL, &t25, &t26);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_tbil905j7kv47 t27 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l4));
        gm_tbil905j7kv47 t28 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l4) + 48));
        gm_f_div_f0qrfbr_sso7d0d((void *)&F.l5, (void *)NULL, cx, NULL, &t27, &t28);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t5sshbe29di0m t29 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l2));
        gm_t5sshbe29di0m t30 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l3));
        gm_t5sshbe29di0m t31;
        gm_f_from_int_ofjuoqh_sso7d0d((void *)&t31, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5sshbe29di0m t32;
        gm_f_mul_od1e7nd_sso7d0d((void *)&t32, (void *)NULL, cx, NULL, &t30, &t31);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_sub_mler6q8_sso7d0d((void *)&F.l6, (void *)NULL, cx, NULL, &t29, &t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        uint8_t t33 = gm_f_is_zero_5aept6u(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l6)));
        if (t33) {
            double t34 = gm_l0;
            uint8_t t35 = (t34 < ((double)0e0));
            if (t35) {
                double t36 = -((double)0e0);
                gm_l11 = t36;
            } else {
                gm_l11 = ((double)0e0);
            }
            double t37 = gm_l11;
            F.ret = t37;
            goto gm_fret;
        }
    }
    {
        double t38 = gm_f_to_f64_4avhrht_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l6)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.ret = t38;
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
inline __attribute__((aligned(4))) void gm_f_float_to_int_sf4dap7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, double a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3) {
    struct gm_fr_float_to_int_sf4dap7 F;
    void * gm_l0; /* m */
    double gm_l1; /* x */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t15hmfia7l7vj gm_l3; /* mode */
    uint8_t gm_l8; /* exact */
    int32_t gm_l10; /* c */
    GM_STACK_CHECK(&F, 928u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t4i3pu9sf6271 gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    {
        double t9 = gm_l1;
        gm_f_float_exact_1g17c6c((void *)&gm_l12, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l12))[96] != 0);
    if (t10) {
        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l12), 96);
    } else {
        memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
        goto gm_fdone;
    }
    {
        gm_tbil905j7kv47 t11 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l4));
        gm_tbil905j7kv47 t12 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l4) + 48));
        gm_f_div_floor_u3mfihk((void *)&F.l5, (void *)NULL, cx, NULL, &t11, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t5sshbe29di0m t13 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l4));
        gm_t5sshbe29di0m t14;
        gm_f_from_int_ofjuoqh((void *)&t14, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_sub_mler6q8((void *)&F.l6, (void *)NULL, cx, NULL, &t13, &t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l7), ((uint8_t *)&F.l5), 48);
    }
    {
        uint8_t t15 = gm_f_is_zero_5aept6u(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l6)));
        gm_l8 = t15;
    }
    {
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
            if (!t17) {
                goto gm_lb2;
            }
            {
                {
                    uint8_t t18 = gm_l8;
                    uint8_t t19 = (uint8_t)!t18;
                    if (!t19) {
                        goto gm_lb4;
                    }
                    {
                        uint8_t t20 = gm_f_is_negative_rb46l9j(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l4)));
                        if (!t20) {
                            goto gm_lb4;
                        }
                    }
                    {
                        gm_tbil905j7kv47 t21 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l5));
                        gm_tbil905j7kv47 t22;
                        gm_f_one_08qg1op((void *)&t22, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_add_420lj6o((void *)&F.l7, (void *)NULL, cx, NULL, &t21, &t22);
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
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)5ULL));
            if (!t24) {
                goto gm_lb5;
            }
            uint8_t t25 = gm_l8;
            uint8_t t26 = (uint8_t)!t25;
            if (t26) {
                gm_tbil905j7kv47 t27 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l5));
                gm_tbil905j7kv47 t28;
                gm_f_one_08qg1op((void *)&t28, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_add_420lj6o((void *)&F.l7, (void *)NULL, cx, NULL, &t27, &t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)3ULL));
            if (!t30) {
                goto gm_lb6;
            }
            uint8_t t31 = gm_l8;
            uint8_t t32 = (uint8_t)!t31;
            if (t32) {
                {
                    gm_tbil905j7kv47 t33;
                    gm_f_one_08qg1op((void *)&t33, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tbil905j7kv47 t34;
                    gm_f_from_u64_ud13q5v((void *)&t34, (void *)NULL, cx, NULL, ((uint64_t)2ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_new_2jv6hag((void *)&F.l9, (void *)NULL, cx, NULL, &t33, &t34);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    int32_t t35 = gm_f_cmp_9aseneh((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l6)), &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l9)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t35;
                }
                int32_t t36 = gm_l10;
                uint8_t t37 = (t36 > ((int32_t)0LL));
                if (t37) {
                    gm_l13 = ((uint8_t)1);
                } else {
                    int32_t t38 = gm_l10;
                    uint8_t t39 = ((t38 == ((int32_t)0LL)));
                    if (t39) {
                        uint8_t t40 = gm_f_is_even_3kgcpjs(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l5)));
                        uint8_t t41 = (uint8_t)!t40;
                        gm_l14 = t41;
                    } else {
                        gm_l14 = ((uint8_t)0);
                    }
                    uint8_t t42 = gm_l14;
                    gm_l13 = t42;
                }
                uint8_t t43 = gm_l13;
                if (t43) {
                    gm_tbil905j7kv47 t44 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l5));
                    gm_tbil905j7kv47 t45;
                    gm_f_one_08qg1op((void *)&t45, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_add_420lj6o((void *)&F.l7, (void *)NULL, cx, NULL, &t44, &t45);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 343, 5);
    }
gm_lb1:;
    {
        void * t46 = gm_l0;
        gm_t88rcucg1b7uk t47 = gm_l2;
        gm_f_int_range_hue3vms((void *)&F.l11, (void *)NULL, cx, NULL, t46, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        int32_t t48 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l11)));
        uint8_t t49 = (t48 < ((int32_t)0LL));
        if (t49) {
            gm_l15 = ((uint8_t)1);
        } else {
            int32_t t50 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l11) + 48)));
            uint8_t t51 = (t50 > ((int32_t)0LL));
            gm_l15 = t51;
        }
    }
    uint8_t t52 = gm_l15;
    if (t52) {
        memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
        goto gm_fdone;
    }
    {
        gm_tbil905j7kv47 t53 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l7));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out) + 52, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out)), t53);
        ((uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out))[48] = 1;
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
inline __attribute__((aligned(4))) void gm_f_float_to_int_sf4dap7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, double a1, gm_t88rcucg1b7uk a2, gm_t15hmfia7l7vj a3) {
    struct gm_fr_float_to_int_sf4dap7 F;
    void * gm_l0; /* m */
    double gm_l1; /* x */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_t15hmfia7l7vj gm_l3; /* mode */
    uint8_t gm_l8; /* exact */
    int32_t gm_l10; /* c */
    GM_STACK_CHECK(&F, 928u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t4i3pu9sf6271 gm_l12;
    uint8_t gm_l13;
    uint8_t gm_l14;
    uint8_t gm_l15;
    {
        double t9 = gm_l1;
        gm_f_float_exact_1g17c6c_sso7d0d((void *)&gm_l12, (void *)NULL, cx, NULL, t9);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t10 = (uint8_t)((((uint8_t *)&gm_l12))[96] != 0);
    if (t10) {
        memmove(((uint8_t *)&F.l4), ((uint8_t *)&gm_l12), 96);
    } else {
        memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
        goto gm_fdone;
    }
    {
        gm_tbil905j7kv47 t11 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l4));
        gm_tbil905j7kv47 t12 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l4) + 48));
        gm_f_div_floor_u3mfihk_sso7d0d((void *)&F.l5, (void *)NULL, cx, NULL, &t11, &t12);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        gm_t5sshbe29di0m t13 = GM_LD(gm_t5sshbe29di0m, ((uint8_t *)&F.l4));
        gm_t5sshbe29di0m t14;
        gm_f_from_int_ofjuoqh_sso7d0d((void *)&t14, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l5)));
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_f_sub_mler6q8_sso7d0d((void *)&F.l6, (void *)NULL, cx, NULL, &t13, &t14);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memmove(((uint8_t *)&F.l7), ((uint8_t *)&F.l5), 48);
    }
    {
        uint8_t t15 = gm_f_is_zero_5aept6u(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l6)));
        gm_l8 = t15;
    }
    {
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
            if (!t17) {
                goto gm_lb2;
            }
            {
                {
                    uint8_t t18 = gm_l8;
                    uint8_t t19 = (uint8_t)!t18;
                    if (!t19) {
                        goto gm_lb4;
                    }
                    {
                        uint8_t t20 = gm_f_is_negative_rb46l9j(&(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l4)));
                        if (!t20) {
                            goto gm_lb4;
                        }
                    }
                    {
                        gm_tbil905j7kv47 t21 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l5));
                        gm_tbil905j7kv47 t22;
                        gm_f_one_08qg1op_sso7d0d((void *)&t22, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_add_420lj6o_sso7d0d((void *)&F.l7, (void *)NULL, cx, NULL, &t21, &t22);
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
            uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t24 = (uint8_t)(t23 == ((uint8_t)5ULL));
            if (!t24) {
                goto gm_lb5;
            }
            uint8_t t25 = gm_l8;
            uint8_t t26 = (uint8_t)!t25;
            if (t26) {
                gm_tbil905j7kv47 t27 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l5));
                gm_tbil905j7kv47 t28;
                gm_f_one_08qg1op_sso7d0d((void *)&t28, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_f_add_420lj6o_sso7d0d((void *)&F.l7, (void *)NULL, cx, NULL, &t27, &t28);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t29 = GM_LD(uint8_t, (((uint8_t *)&gm_l3) + 0));
            uint8_t t30 = (uint8_t)(t29 == ((uint8_t)3ULL));
            if (!t30) {
                goto gm_lb6;
            }
            uint8_t t31 = gm_l8;
            uint8_t t32 = (uint8_t)!t31;
            if (t32) {
                {
                    gm_tbil905j7kv47 t33;
                    gm_f_one_08qg1op_sso7d0d((void *)&t33, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_tbil905j7kv47 t34;
                    gm_f_from_u64_ud13q5v_sso7d0d((void *)&t34, (void *)NULL, cx, NULL, ((uint64_t)2ULL));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_new_2jv6hag_sso7d0d((void *)&F.l9, (void *)NULL, cx, NULL, &t33, &t34);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
                {
                    int32_t t35 = gm_f_cmp_9aseneh_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l6)), &(*(gm_t5sshbe29di0m *)((uint8_t *)&F.l9)));
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_l10 = t35;
                }
                int32_t t36 = gm_l10;
                uint8_t t37 = (t36 > ((int32_t)0LL));
                if (t37) {
                    gm_l13 = ((uint8_t)1);
                } else {
                    int32_t t38 = gm_l10;
                    uint8_t t39 = ((t38 == ((int32_t)0LL)));
                    if (t39) {
                        uint8_t t40 = gm_f_is_even_3kgcpjs(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l5)));
                        uint8_t t41 = (uint8_t)!t40;
                        gm_l14 = t41;
                    } else {
                        gm_l14 = ((uint8_t)0);
                    }
                    uint8_t t42 = gm_l14;
                    gm_l13 = t42;
                }
                uint8_t t43 = gm_l13;
                if (t43) {
                    gm_tbil905j7kv47 t44 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l5));
                    gm_tbil905j7kv47 t45;
                    gm_f_one_08qg1op_sso7d0d((void *)&t45, (void *)NULL, cx, NULL);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_f_add_420lj6o_sso7d0d((void *)&F.l7, (void *)NULL, cx, NULL, &t44, &t45);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            goto gm_lb1;
        }
gm_lb7:;
        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 343, 5);
    }
gm_lb1:;
    {
        void * t46 = gm_l0;
        gm_t88rcucg1b7uk t47 = gm_l2;
        gm_f_int_range_hue3vms_sso7d0d((void *)&F.l11, (void *)NULL, cx, NULL, t46, t47);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        int32_t t48 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l11)));
        uint8_t t49 = (t48 < ((int32_t)0LL));
        if (t49) {
            gm_l15 = ((uint8_t)1);
        } else {
            int32_t t50 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)), &(*(gm_tbil905j7kv47 *)(((uint8_t *)&F.l11) + 48)));
            uint8_t t51 = (t50 > ((int32_t)0LL));
            gm_l15 = t51;
        }
    }
    uint8_t t52 = gm_l15;
    if (t52) {
        memset(&(*(gm_tttf9il9dihkp *)gm_out), 0, sizeof (*(gm_tttf9il9dihkp *)gm_out));
        goto gm_fdone;
    }
    {
        gm_tbil905j7kv47 t53 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l7));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out) + 49, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out) + 50, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out) + 52, 0);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out)), t53);
        ((uint8_t *)&(*(gm_tttf9il9dihkp *)gm_out))[48] = 1;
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
inline __attribute__((aligned(4))) gm_ttovhfee8mf28 gm_f_int_info_2r9qb5n(void * a0, gm_csguankko4lmhd a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_int_info_2r9qb5n F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    uint8_t gm_l2; /* signed */
    uint16_t gm_l3; /* bits */
    GM_STACK_CHECK_SHALLOW(&F, 251u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = GM_CONV(gm_t88rcucg1b7uk, a1);
    gm_ttovhfee8mf28 gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    void * t7 = gm_l0;
    void * t8 = GM_LD(void *, ((uint8_t *)t7));
    void * t9 = (void *)(((uint8_t *)t8) + 8);
    gm_t88rcucg1b7uk t10 = gm_l1;
    gm_f_kind_jcnt4hm((void *)&gm_l5, t9, GM_CONV(gm_csguankko4lmhd, t10));
    {
        {
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t12 = (uint8_t)(t11 == ((uint8_t)0ULL));
            if (!t12) {
                goto gm_lb2;
            }
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 8));
            gm_l2 = t13;
            uint16_t t14 = GM_LD(uint16_t, ((((uint8_t *)&gm_l5) + 8) + 2));
            gm_l3 = t14;
            uint8_t t15 = gm_l2;
            uint16_t t16 = gm_l3;
            uint32_t t17 = (uint32_t)t16;
            gm_ttovhfee8mf28 t18;
            GM_ST(uint8_t, (uint8_t *)&t18 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t18 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t18 + 0), t15);
            GM_ST(uint32_t, ((uint8_t *)&t18 + 4), t17);
            gm_l4 = t18;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t20 = (uint8_t)(t19 == ((uint8_t)1ULL));
            if (!t20) {
                goto gm_lb3;
            }
            void * t21 = gm_l0;
            void * t22 = GM_LD(void *, ((uint8_t *)t21));
            void * t23 = GM_LD(void *, ((uint8_t *)t22));
            void * t24 = (void *)(((uint8_t *)t23) + 88);
            uint32_t t25 = gm_f_ptr_bits_glps5i7(t24);
            gm_ttovhfee8mf28 t26;
            GM_ST(uint8_t, (uint8_t *)&t26 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t26 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t26 + 0), ((uint8_t)0));
            GM_ST(uint32_t, ((uint8_t *)&t26 + 4), t25);
            gm_l4 = t26;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t27 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t28 = (uint8_t)(t27 == ((uint8_t)2ULL));
            if (!t28) {
                goto gm_lb4;
            }
            void * t29 = gm_l0;
            void * t30 = GM_LD(void *, ((uint8_t *)t29));
            void * t31 = GM_LD(void *, ((uint8_t *)t30));
            void * t32 = (void *)(((uint8_t *)t31) + 88);
            uint32_t t33 = gm_f_ptr_bits_glps5i7(t32);
            gm_ttovhfee8mf28 t34;
            GM_ST(uint8_t, (uint8_t *)&t34 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t34 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)1));
            GM_ST(uint32_t, ((uint8_t *)&t34 + 4), t33);
            gm_l4 = t34;
            goto gm_lb1;
        }
gm_lb4:;
        {
            gm_ttovhfee8mf28 t35;
            GM_ST(uint8_t, (uint8_t *)&t35 + 1, 0);
            GM_ST(uint16_t, (uint8_t *)&t35 + 2, 0);
            GM_ST(uint8_t, ((uint8_t *)&t35 + 0), ((uint8_t)0));
            GM_ST(uint32_t, ((uint8_t *)&t35 + 4), ((uint32_t)128ULL));
            gm_l4 = t35;
            goto gm_lb1;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 6, 83);
    }
gm_lb1:;
    gm_ttovhfee8mf28 t36 = gm_l4;
    F.ret = t36;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_int_op_jnafd2a(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, unsigned __int128 a2, unsigned __int128 a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_int_op_jnafd2a F;
    void * gm_l0; /* m */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    unsigned __int128 gm_l2; /* x */
    unsigned __int128 gm_l3; /* y */
    gm_t88rcucg1b7uk gm_l4; /* lt */
    gm_t88rcucg1b7uk gm_l5; /* rt */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_ttovhfee8mf28 gm_l7; /* info */
    gm_b16_8 gm_l8; /* sym */
    __int128 gm_l9; /* amount */
    uint32_t gm_l10; /* n */
    gm_t9qkh0rsooc8d gm_l11; /* flavor */
    uint8_t gm_l12; /* is_div */
    __int128 gm_l13; /* a */
    __int128 gm_l14; /* c */
    __int128 gm_l15; /* exact */
    gm_t9qkh0rsooc8d gm_l19; /* flavor */
    gm_t9qkh0rsooc8d gm_l20; /* flavor */
    gm_t9qkh0rsooc8d gm_l21; /* flavor */
    __int128 gm_l22; /* a */
    __int128 gm_l23; /* c */
    __int128 gm_l24; /* exact */
    GM_STACK_CHECK(&F, 3221u);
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
    gm_t8carr7mku484 gm_l28;
    uint8_t gm_l29;
    gm_t5sshbe29di0m gm_l30;
    {
        void * t29 = gm_l0;
        gm_t88rcucg1b7uk t30 = gm_l4;
        gm_ttovhfee8mf28 t31 = gm_f_int_info_2r9qb5n(t29, GM_CONV(gm_csguankko4lmhd, t30));
        gm_l7 = t31;
        gm_ts6oqppjh0ba3 t32 = gm_l1;
        gm_b16_8 t33 = gm_f_binop_symbol_9ijp0eo(t32);
        gm_l8 = t33;
        {
            {
                {
                    {
                        {
                            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)3ULL));
                            if (!t35) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)6ULL));
                            if (!t37) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t38 = gm_l0;
                    unsigned __int128 t39 = gm_l3;
                    gm_t88rcucg1b7uk t40 = gm_l5;
                    __int128 t41 = gm_f_int_value_6hmh8tj(t38, t39, GM_CONV(gm_csguankko4lmhd, t40));
                    gm_l9 = t41;
                    __int128 t42 = gm_l9;
                    uint8_t t43 = (t42 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    if (t43) {
                        gm_l29 = ((uint8_t)1);
                    } else {
                        __int128 t44 = gm_l9;
                        uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                        __int128 t46 = (__int128)t45;
                        uint8_t t47 = (t44 >= t46);
                        gm_l29 = t47;
                    }
                    uint8_t t48 = gm_l29;
                    if (t48) {
                        void * t49 = gm_l0;
                        gm_tl874t2atnlh3 t50 = gm_l6;
                        __int128 t51 = gm_l9;
                        void * t52 = gm_l0;
                        void * t53 = GM_LD(void *, ((uint8_t *)t52));
                        gm_t88rcucg1b7uk t54 = gm_l4;
                        gm_b16_8 t55 = gm_f_show_8uijkbs((void *)NULL, cx, NULL, t53, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t7a4aqr549lb5 t56;
                        GM_ST(__int128, ((uint8_t *)&t56 + 0), t51);
                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t55);
                        gm_b16_8 t57 = gm_f_format_0fuesvo((void *)NULL, cx, NULL, &t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                        gm_t39uai1ajk3qv t59;
                        gm_f_trap_jftbss6((void *)&t59, (void *)NULL, cx, NULL, t49, t50, t58);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 16), t59);
                        goto gm_fdone;
                    }
                    __int128 t60 = gm_l9;
                    uint32_t t61 = (uint32_t)t60;
                    gm_l10 = t61;
                    {
                        {
                            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)3ULL));
                            if (!t63) {
                                goto gm_lb7;
                            }
                            gm_t9qkh0rsooc8d t64 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                            gm_l11 = t64;
                            uint32_t t65 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            uint8_t t66 = (t65 <= ((uint32_t)63ULL));
                            if (t66) {
                                void * t67 = gm_l0;
                                void * t68 = gm_l0;
                                unsigned __int128 t69 = gm_l2;
                                gm_t88rcucg1b7uk t70 = gm_l4;
                                __int128 t71 = gm_f_int_value_6hmh8tj(t68, t69, GM_CONV(gm_csguankko4lmhd, t70));
                                uint32_t t72 = gm_l10;
                                unsigned __int128 n73 = (unsigned __int128)t72;
                                if (n73 >= 128) gm_trap_shift((uint64_t)n73, "i128", gm_srcue4ionbe9lgh, 208, 57);
                                __int128 r74 = (__int128)((unsigned __int128)t71 << (int)n73);
                                bool o75 = (__int128)(r74 >> (int)n73) != t71;
                                if (o75) gm_trap("integer overflow in `<<`", gm_srcue4ionbe9lgh, 208, 57);
                                __int128 t76 = r74;
                                gm_t9qkh0rsooc8d t77 = gm_l11;
                                gm_t88rcucg1b7uk t78 = gm_l4;
                                gm_b16_8 t79 = gm_l8;
                                gm_tl874t2atnlh3 t80 = gm_l6;
                                gm_f_fit_small_7o94i8v((void *)&(*(gm_t8carr7mku484 *)gm_out), (void *)NULL, cx, NULL, t67, t76, t77, t78, t79, t80);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                            {
                                void * t81 = gm_l0;
                                void * t82 = gm_l0;
                                unsigned __int128 t83 = gm_l2;
                                gm_t88rcucg1b7uk t84 = gm_l4;
                                gm_tbil905j7kv47 t85;
                                gm_f_big_of_1cq0qao((void *)&t85, (void *)NULL, cx, NULL, t82, t83, t84);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint32_t t86 = gm_l10;
                                uint64_t t87 = (uint64_t)t86;
                                gm_tbil905j7kv47 t88;
                                gm_f_shl_qqecl81((void *)&t88, (void *)NULL, cx, NULL, &t85, t87);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t9qkh0rsooc8d t89 = gm_l11;
                                gm_t88rcucg1b7uk t90 = gm_l4;
                                gm_b16_8 t91 = gm_l8;
                                gm_tl874t2atnlh3 t92 = gm_l6;
                                gm_f_fit_8hvi4bv((void *)&(*(gm_t8carr7mku484 *)gm_out), (void *)NULL, cx, NULL, t81, &t88, t89, t90, t91, t92);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint8_t t93 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                    if (t93) {
                        void * t94 = gm_l0;
                        void * t95 = gm_l0;
                        unsigned __int128 t96 = gm_l2;
                        gm_t88rcucg1b7uk t97 = gm_l4;
                        __int128 t98 = gm_f_int_value_6hmh8tj(t95, t96, GM_CONV(gm_csguankko4lmhd, t97));
                        uint32_t t99 = gm_l10;
                        unsigned __int128 n100 = (unsigned __int128)t99;
                        if (n100 >= 128) gm_trap_shift((uint64_t)n100, "i128", gm_srcue4ionbe9lgh, 211, 45);
                        __int128 t101 = (__int128)(t98 >> (int)n100);
                        unsigned __int128 t102;
                        memset(&t102, 0, sizeof t102); memcpy(&t102, ((uint8_t *)&t101), sizeof t102 < 16 ? sizeof t102 : 16);
                        gm_t88rcucg1b7uk t103 = gm_l4;
                        unsigned __int128 t104 = gm_f_wrap_bt8r149(t94, t102, GM_CONV(gm_csguankko4lmhd, t103));
                        memset(&(*(gm_t8carr7mku484 *)gm_out), 0, sizeof (*(gm_t8carr7mku484 *)gm_out));
                        ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out))[0] = 0;
                        GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 16), t104);
                        goto gm_fdone;
                    }
                    unsigned __int128 t105 = gm_l2;
                    uint32_t t106 = gm_l10;
                    unsigned __int128 t107 = (unsigned __int128)t106;
                    unsigned __int128 n108 = (unsigned __int128)t107;
                    if (n108 >= 128) gm_trap_shift((uint64_t)n108, "u128", gm_srcue4ionbe9lgh, 212, 13);
                    unsigned __int128 t109 = (unsigned __int128)(t105 >> (int)n108);
                    memset(&gm_l28, 0, sizeof gm_l28);
                    ((uint8_t *)&gm_l28)[0] = 0;
                    GM_ST(unsigned __int128, ((uint8_t *)&gm_l28 + 16), t109);
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    {
                        {
                            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t111 = (uint8_t)(t110 == ((uint8_t)4ULL));
                            if (!t111) {
                                goto gm_lb10;
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        {
                            uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)5ULL));
                            if (!t113) {
                                goto gm_lb11;
                            }
                            goto gm_lb9;
                        }
gm_lb11:;
                        goto gm_lb8;
                    }
gm_lb9:;
                    unsigned __int128 t114 = gm_l3;
                    uint8_t t115 = ((t114 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                    if (t115) {
                        void * t116 = gm_l0;
                        gm_tl874t2atnlh3 t117 = gm_l6;
                        gm_b16_8 t118;
                        GM_ST(void *, (uint8_t *)&t118, (void *)(gm_slf2kl43ogurh));
                        GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(16));
                        gm_t39uai1ajk3qv t119;
                        gm_f_trap_jftbss6((void *)&t119, (void *)NULL, cx, NULL, t116, t117, t118);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 16), t119);
                        goto gm_fdone;
                    }
                    gm_ts6oqppjh0ba3 t120 = gm_l1;
                    uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&t120) + 0));
                    uint8_t t122 = (uint8_t)((t121 == ((uint8_t)4ULL)));
                    gm_ts6oqppjh0ba3 t123;
                    GM_ST(uint8_t, (uint8_t *)&t123 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)4ULL));
                    gm_l12 = t122;
                    uint32_t t124 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                    uint8_t t125 = (t124 <= ((uint32_t)63ULL));
                    if (t125) {
                        void * t126 = gm_l0;
                        unsigned __int128 t127 = gm_l2;
                        gm_t88rcucg1b7uk t128 = gm_l4;
                        __int128 t129 = gm_f_int_value_6hmh8tj(t126, t127, GM_CONV(gm_csguankko4lmhd, t128));
                        gm_l13 = t129;
                        void * t130 = gm_l0;
                        unsigned __int128 t131 = gm_l3;
                        gm_t88rcucg1b7uk t132 = gm_l5;
                        __int128 t133 = gm_f_int_value_6hmh8tj(t130, t131, GM_CONV(gm_csguankko4lmhd, t132));
                        gm_l14 = t133;
                        uint8_t t134 = gm_l12;
                        if (t134) {
                            __int128 t135 = gm_l13;
                            __int128 t136 = gm_l14;
                            if (t136 == 0) gm_trap("division by zero", gm_srcue4ionbe9lgh, 220, 39);
                            if (t135 == ((__int128)(((unsigned __int128)9223372036854775808u << 64) | 0u)) && t136 == (__int128)-1) gm_trap("integer overflow in `/`", gm_srcue4ionbe9lgh, 220, 39);
                            __int128 t137 = (__int128)(t135 / t136);
                            gm_l15 = t137;
                        } else {
                            __int128 t138 = gm_l13;
                            __int128 t139 = gm_l14;
                            if (t139 == 0) gm_trap("division by zero", gm_srcue4ionbe9lgh, 220, 50);
                            if (t138 == ((__int128)(((unsigned __int128)9223372036854775808u << 64) | 0u)) && t139 == (__int128)-1) gm_trap("integer overflow in `%`", gm_srcue4ionbe9lgh, 220, 50);
                            __int128 t140 = (__int128)(t138 % t139);
                            gm_l15 = t140;
                        }
                        void * t141 = gm_l0;
                        __int128 t142 = gm_l15;
                        gm_t88rcucg1b7uk t143 = gm_l4;
                        gm_b16_8 t144 = gm_l8;
                        gm_tl874t2atnlh3 t145 = gm_l6;
                        gm_t9qkh0rsooc8d t146;
                        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)0ULL));
                        gm_f_fit_small_7o94i8v((void *)&(*(gm_t8carr7mku484 *)gm_out), (void *)NULL, cx, NULL, t141, t142, t146, t143, t144, t145);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t147 = gm_l0;
                        unsigned __int128 t148 = gm_l2;
                        gm_t88rcucg1b7uk t149 = gm_l4;
                        gm_f_big_of_1cq0qao((void *)&F.l16, (void *)NULL, cx, NULL, t147, t148, t149);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t150 = gm_l0;
                        unsigned __int128 t151 = gm_l3;
                        gm_t88rcucg1b7uk t152 = gm_l5;
                        gm_f_big_of_1cq0qao((void *)&F.l17, (void *)NULL, cx, NULL, t150, t151, t152);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t153 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                            if (!t153) {
                                goto gm_lb13;
                            }
                            uint8_t t154 = gm_l12;
                            uint8_t t155 = (uint8_t)!t154;
                            if (!t155) {
                                goto gm_lb13;
                            }
                            {
                                gm_tbil905j7kv47 t156 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l17));
                                gm_tbil905j7kv47 t157;
                                gm_f_one_08qg1op((void *)&t157, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tbil905j7kv47 t158;
                                gm_f_neg_agd5c5k((void *)&t158, (void *)NULL, cx, NULL, &t157);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t159 = gm_f_eq_60fjn21(&t156, &t158);
                                if (!t159) {
                                    goto gm_lb13;
                                }
                            }
                            {
                                void * t160 = gm_l0;
                                gm_t88rcucg1b7uk t161 = gm_l4;
                                gm_tbil905j7kv47 t162 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l16));
                                gm_f_int_range_hue3vms((void *)&gm_l30, (void *)NULL, cx, NULL, t160, t161);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t163 = gm_f_eq_60fjn21(&t162, &(*(gm_tbil905j7kv47 *)((uint8_t *)&gm_l30)));
                                if (!t163) {
                                    goto gm_lb13;
                                }
                            }
                            {
                                void * t164 = gm_l0;
                                gm_tl874t2atnlh3 t165 = gm_l6;
                                gm_b16_8 t166;
                                GM_ST(void *, (uint8_t *)&t166, (void *)(gm_s3385032lmmqq));
                                GM_ST(uintptr_t, (uint8_t *)&t166 + 8, (uintptr_t)(23));
                                gm_t39uai1ajk3qv t167;
                                gm_f_trap_jftbss6((void *)&t167, (void *)NULL, cx, NULL, t164, t165, t166);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 16), t167);
                                goto gm_fdone;
                            }
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint8_t t168 = gm_l12;
                    if (t168) {
                        gm_tbil905j7kv47 t169 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l16));
                        gm_tbil905j7kv47 t170 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l17));
                        gm_f_div_f0qrfbr((void *)&F.l18, (void *)NULL, cx, NULL, &t169, &t170);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        gm_tbil905j7kv47 t171 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l16));
                        gm_tbil905j7kv47 t172 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l17));
                        gm_f_rem_ib4l1vl((void *)&F.l18, (void *)NULL, cx, NULL, &t171, &t172);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t173 = gm_l0;
                        gm_t88rcucg1b7uk t174 = gm_l4;
                        gm_b16_8 t175 = gm_l8;
                        gm_tl874t2atnlh3 t176 = gm_l6;
                        gm_tbil905j7kv47 t177 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l18));
                        gm_t9qkh0rsooc8d t178;
                        GM_ST(uint8_t, ((uint8_t *)&t178 + 0), ((uint8_t)0ULL));
                        gm_f_fit_8hvi4bv((void *)&gm_l28, (void *)NULL, cx, NULL, t173, &t177, t178, t174, t175, t176);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    {
                        {
                            uint8_t t179 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t180 = (uint8_t)(t179 == ((uint8_t)0ULL));
                            if (!t180) {
                                goto gm_lb16;
                            }
                            gm_t9qkh0rsooc8d t181 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                            gm_l19 = t181;
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            uint8_t t182 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t183 = (uint8_t)(t182 == ((uint8_t)1ULL));
                            if (!t183) {
                                goto gm_lb17;
                            }
                            gm_t9qkh0rsooc8d t184 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                            gm_l19 = t184;
                            goto gm_lb15;
                        }
gm_lb17:;
                        {
                            uint8_t t185 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t186 = (uint8_t)(t185 == ((uint8_t)2ULL));
                            if (!t186) {
                                goto gm_lb18;
                            }
                            gm_t9qkh0rsooc8d t187 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                            gm_l19 = t187;
                            goto gm_lb15;
                        }
gm_lb18:;
                        goto gm_lb14;
                    }
gm_lb15:;
                    uint32_t t188 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                    uint8_t t189 = (t188 <= ((uint32_t)63ULL));
                    if (t189) {
                        void * t190 = gm_l0;
                        unsigned __int128 t191 = gm_l2;
                        gm_t88rcucg1b7uk t192 = gm_l4;
                        __int128 t193 = gm_f_int_value_6hmh8tj(t190, t191, GM_CONV(gm_csguankko4lmhd, t192));
                        gm_l22 = t193;
                        void * t194 = gm_l0;
                        unsigned __int128 t195 = gm_l3;
                        gm_t88rcucg1b7uk t196 = gm_l5;
                        __int128 t197 = gm_f_int_value_6hmh8tj(t194, t195, GM_CONV(gm_csguankko4lmhd, t196));
                        gm_l23 = t197;
                        {
                            {
                                uint8_t t198 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                uint8_t t199 = (uint8_t)(t198 == ((uint8_t)0ULL));
                                if (!t199) {
                                    goto gm_lb20;
                                }
                                __int128 t200 = gm_l22;
                                __int128 t201 = gm_l23;
                                __int128 r202; bool o203 = __builtin_add_overflow(t200, t201, &r202);
                                if (o203) gm_trap("integer overflow in `+`", gm_srcue4ionbe9lgh, 234, 32);
                                __int128 t204 = r202;
                                gm_l24 = t204;
                                goto gm_lb19;
                            }
gm_lb20:;
                            {
                                uint8_t t205 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                uint8_t t206 = (uint8_t)(t205 == ((uint8_t)1ULL));
                                if (!t206) {
                                    goto gm_lb21;
                                }
                                __int128 t207 = gm_l22;
                                __int128 t208 = gm_l23;
                                __int128 r209; bool o210 = __builtin_sub_overflow(t207, t208, &r209);
                                if (o210) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 235, 32);
                                __int128 t211 = r209;
                                gm_l24 = t211;
                                goto gm_lb19;
                            }
gm_lb21:;
                            {
                                __int128 t212 = gm_l22;
                                __int128 t213 = gm_l23;
                                __int128 r214; bool o215 = gm_mul_ovf_i128(t212, t213, &r214);
                                if (o215) gm_trap("integer overflow in `*`", gm_srcue4ionbe9lgh, 236, 26);
                                __int128 t216 = r214;
                                gm_l24 = t216;
                                goto gm_lb19;
                            }
gm_lb22:;
                            gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 233, 26);
                        }
gm_lb19:;
                        void * t217 = gm_l0;
                        __int128 t218 = gm_l24;
                        gm_t9qkh0rsooc8d t219 = gm_l19;
                        gm_t88rcucg1b7uk t220 = gm_l4;
                        gm_b16_8 t221 = gm_l8;
                        gm_tl874t2atnlh3 t222 = gm_l6;
                        gm_f_fit_small_7o94i8v((void *)&(*(gm_t8carr7mku484 *)gm_out), (void *)NULL, cx, NULL, t217, t218, t219, t220, t221, t222);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t223 = gm_l0;
                        unsigned __int128 t224 = gm_l2;
                        gm_t88rcucg1b7uk t225 = gm_l4;
                        gm_f_big_of_1cq0qao((void *)&F.l25, (void *)NULL, cx, NULL, t223, t224, t225);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t226 = gm_l0;
                        unsigned __int128 t227 = gm_l3;
                        gm_t88rcucg1b7uk t228 = gm_l5;
                        gm_f_big_of_1cq0qao((void *)&F.l26, (void *)NULL, cx, NULL, t226, t227, t228);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t229 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t230 = (uint8_t)(t229 == ((uint8_t)0ULL));
                            if (!t230) {
                                goto gm_lb24;
                            }
                            {
                                gm_tbil905j7kv47 t231 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l25));
                                gm_tbil905j7kv47 t232 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l26));
                                gm_f_add_420lj6o((void *)&F.l27, (void *)NULL, cx, NULL, &t231, &t232);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t234 = (uint8_t)(t233 == ((uint8_t)1ULL));
                            if (!t234) {
                                goto gm_lb25;
                            }
                            {
                                gm_tbil905j7kv47 t235 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l25));
                                gm_tbil905j7kv47 t236 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l26));
                                gm_f_sub_pktm5cr((void *)&F.l27, (void *)NULL, cx, NULL, &t235, &t236);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb23;
                        }
gm_lb25:;
                        {
                            {
                                gm_tbil905j7kv47 t237 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l25));
                                gm_tbil905j7kv47 t238 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l26));
                                gm_f_mul_nfj5rjv((void *)&F.l27, (void *)NULL, cx, NULL, &t237, &t238);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb23;
                        }
gm_lb26:;
                        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 242, 22);
                    }
gm_lb23:;
                    {
                        void * t239 = gm_l0;
                        gm_t9qkh0rsooc8d t240 = gm_l19;
                        gm_t88rcucg1b7uk t241 = gm_l4;
                        gm_b16_8 t242 = gm_l8;
                        gm_tl874t2atnlh3 t243 = gm_l6;
                        gm_tbil905j7kv47 t244 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l27));
                        gm_f_fit_8hvi4bv((void *)&gm_l28, (void *)NULL, cx, NULL, t239, &t244, t240, t241, t242, t243);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    {
                        void * t245 = gm_l0;
                        gm_tl874t2atnlh3 t246 = gm_l6;
                        gm_b16_8 t247;
                        GM_ST(void *, (uint8_t *)&t247, (void *)(gm_sqe4aodms9tfs));
                        GM_ST(uintptr_t, (uint8_t *)&t247 + 8, (uintptr_t)(13));
                        gm_t39uai1ajk3qv t248;
                        gm_f_unsupported_2seq49l((void *)&t248, t245, GM_CONV(gm_cseahvg8v7p0vs, t246), t247);
                        GM_ST(uint8_t, (uint8_t *)&gm_l28 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l28 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l28 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l28 + 8, 0);
                        ((uint8_t *)&gm_l28)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l28 + 16), t248);
                    }
                    goto gm_lb1;
                }
gm_lb27:;
                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 202, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l28), 112);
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
__attribute__((aligned(4))) void gm_f_int_op_jnafd2a_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, unsigned __int128 a2, unsigned __int128 a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_int_op_jnafd2a F;
    void * gm_l0; /* m */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    unsigned __int128 gm_l2; /* x */
    unsigned __int128 gm_l3; /* y */
    gm_t88rcucg1b7uk gm_l4; /* lt */
    gm_t88rcucg1b7uk gm_l5; /* rt */
    gm_tl874t2atnlh3 gm_l6; /* span */
    gm_ttovhfee8mf28 gm_l7; /* info */
    gm_b16_8 gm_l8; /* sym */
    __int128 gm_l9; /* amount */
    uint32_t gm_l10; /* n */
    gm_t9qkh0rsooc8d gm_l11; /* flavor */
    uint8_t gm_l12; /* is_div */
    __int128 gm_l13; /* a */
    __int128 gm_l14; /* c */
    __int128 gm_l15; /* exact */
    gm_t9qkh0rsooc8d gm_l19; /* flavor */
    gm_t9qkh0rsooc8d gm_l20; /* flavor */
    gm_t9qkh0rsooc8d gm_l21; /* flavor */
    __int128 gm_l22; /* a */
    __int128 gm_l23; /* c */
    __int128 gm_l24; /* exact */
    GM_STACK_CHECK(&F, 3221u);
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
    gm_t8carr7mku484 gm_l28;
    uint8_t gm_l29;
    gm_t5sshbe29di0m gm_l30;
    {
        void * t29 = gm_l0;
        gm_t88rcucg1b7uk t30 = gm_l4;
        gm_ttovhfee8mf28 t31 = gm_f_int_info_2r9qb5n(t29, GM_CONV(gm_csguankko4lmhd, t30));
        gm_l7 = t31;
        gm_ts6oqppjh0ba3 t32 = gm_l1;
        gm_b16_8 t33 = gm_f_binop_symbol_9ijp0eo(t32);
        gm_l8 = t33;
        {
            {
                {
                    {
                        {
                            uint8_t t34 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t35 = (uint8_t)(t34 == ((uint8_t)3ULL));
                            if (!t35) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)6ULL));
                            if (!t37) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t38 = gm_l0;
                    unsigned __int128 t39 = gm_l3;
                    gm_t88rcucg1b7uk t40 = gm_l5;
                    __int128 t41 = gm_f_int_value_6hmh8tj(t38, t39, GM_CONV(gm_csguankko4lmhd, t40));
                    gm_l9 = t41;
                    __int128 t42 = gm_l9;
                    uint8_t t43 = (t42 < ((__int128)(((unsigned __int128)0ULL << 64) | 0ULL)));
                    if (t43) {
                        gm_l29 = ((uint8_t)1);
                    } else {
                        __int128 t44 = gm_l9;
                        uint32_t t45 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                        __int128 t46 = (__int128)t45;
                        uint8_t t47 = (t44 >= t46);
                        gm_l29 = t47;
                    }
                    uint8_t t48 = gm_l29;
                    if (t48) {
                        void * t49 = gm_l0;
                        gm_tl874t2atnlh3 t50 = gm_l6;
                        __int128 t51 = gm_l9;
                        void * t52 = gm_l0;
                        void * t53 = GM_LD(void *, ((uint8_t *)t52));
                        gm_t88rcucg1b7uk t54 = gm_l4;
                        gm_b16_8 t55 = gm_f_show_8uijkbs_sso7d0d((void *)NULL, cx, NULL, t53, t54);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t7a4aqr549lb5 t56;
                        GM_ST(__int128, ((uint8_t *)&t56 + 0), t51);
                        GM_ST(gm_b16_8, ((uint8_t *)&t56 + 16), t55);
                        gm_b16_8 t57 = gm_f_format_0fuesvo_sso7d0d((void *)NULL, cx, NULL, &t56);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                        gm_t39uai1ajk3qv t59;
                        gm_f_trap_jftbss6_sso7d0d((void *)&t59, (void *)NULL, cx, NULL, t49, t50, t58);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 16), t59);
                        goto gm_fdone;
                    }
                    __int128 t60 = gm_l9;
                    uint32_t t61 = (uint32_t)t60;
                    gm_l10 = t61;
                    {
                        {
                            uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t63 = (uint8_t)(t62 == ((uint8_t)3ULL));
                            if (!t63) {
                                goto gm_lb7;
                            }
                            gm_t9qkh0rsooc8d t64 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                            gm_l11 = t64;
                            uint32_t t65 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                            uint8_t t66 = (t65 <= ((uint32_t)63ULL));
                            if (t66) {
                                void * t67 = gm_l0;
                                void * t68 = gm_l0;
                                unsigned __int128 t69 = gm_l2;
                                gm_t88rcucg1b7uk t70 = gm_l4;
                                __int128 t71 = gm_f_int_value_6hmh8tj(t68, t69, GM_CONV(gm_csguankko4lmhd, t70));
                                uint32_t t72 = gm_l10;
                                unsigned __int128 n73 = (unsigned __int128)t72;
                                if (n73 >= 128) gm_trap_shift((uint64_t)n73, "i128", gm_srcue4ionbe9lgh, 208, 57);
                                __int128 r74 = (__int128)((unsigned __int128)t71 << (int)n73);
                                bool o75 = (__int128)(r74 >> (int)n73) != t71;
                                if (o75) gm_trap("integer overflow in `<<`", gm_srcue4ionbe9lgh, 208, 57);
                                __int128 t76 = r74;
                                gm_t9qkh0rsooc8d t77 = gm_l11;
                                gm_t88rcucg1b7uk t78 = gm_l4;
                                gm_b16_8 t79 = gm_l8;
                                gm_tl874t2atnlh3 t80 = gm_l6;
                                gm_f_fit_small_7o94i8v_sso7d0d((void *)&(*(gm_t8carr7mku484 *)gm_out), (void *)NULL, cx, NULL, t67, t76, t77, t78, t79, t80);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                            {
                                void * t81 = gm_l0;
                                void * t82 = gm_l0;
                                unsigned __int128 t83 = gm_l2;
                                gm_t88rcucg1b7uk t84 = gm_l4;
                                gm_tbil905j7kv47 t85;
                                gm_f_big_of_1cq0qao_sso7d0d((void *)&t85, (void *)NULL, cx, NULL, t82, t83, t84);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint32_t t86 = gm_l10;
                                uint64_t t87 = (uint64_t)t86;
                                gm_tbil905j7kv47 t88;
                                gm_f_shl_qqecl81_sso7d0d((void *)&t88, (void *)NULL, cx, NULL, &t85, t87);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_t9qkh0rsooc8d t89 = gm_l11;
                                gm_t88rcucg1b7uk t90 = gm_l4;
                                gm_b16_8 t91 = gm_l8;
                                gm_tl874t2atnlh3 t92 = gm_l6;
                                gm_f_fit_8hvi4bv_sso7d0d((void *)&(*(gm_t8carr7mku484 *)gm_out), (void *)NULL, cx, NULL, t81, &t88, t89, t90, t91, t92);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_fdone;
                            }
                        }
gm_lb7:;
                    }
gm_lb6:;
                    uint8_t t93 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                    if (t93) {
                        void * t94 = gm_l0;
                        void * t95 = gm_l0;
                        unsigned __int128 t96 = gm_l2;
                        gm_t88rcucg1b7uk t97 = gm_l4;
                        __int128 t98 = gm_f_int_value_6hmh8tj(t95, t96, GM_CONV(gm_csguankko4lmhd, t97));
                        uint32_t t99 = gm_l10;
                        unsigned __int128 n100 = (unsigned __int128)t99;
                        if (n100 >= 128) gm_trap_shift((uint64_t)n100, "i128", gm_srcue4ionbe9lgh, 211, 45);
                        __int128 t101 = (__int128)(t98 >> (int)n100);
                        unsigned __int128 t102;
                        memset(&t102, 0, sizeof t102); memcpy(&t102, ((uint8_t *)&t101), sizeof t102 < 16 ? sizeof t102 : 16);
                        gm_t88rcucg1b7uk t103 = gm_l4;
                        unsigned __int128 t104 = gm_f_wrap_bt8r149(t94, t102, GM_CONV(gm_csguankko4lmhd, t103));
                        memset(&(*(gm_t8carr7mku484 *)gm_out), 0, sizeof (*(gm_t8carr7mku484 *)gm_out));
                        ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out))[0] = 0;
                        GM_ST(unsigned __int128, ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 16), t104);
                        goto gm_fdone;
                    }
                    unsigned __int128 t105 = gm_l2;
                    uint32_t t106 = gm_l10;
                    unsigned __int128 t107 = (unsigned __int128)t106;
                    unsigned __int128 n108 = (unsigned __int128)t107;
                    if (n108 >= 128) gm_trap_shift((uint64_t)n108, "u128", gm_srcue4ionbe9lgh, 212, 13);
                    unsigned __int128 t109 = (unsigned __int128)(t105 >> (int)n108);
                    memset(&gm_l28, 0, sizeof gm_l28);
                    ((uint8_t *)&gm_l28)[0] = 0;
                    GM_ST(unsigned __int128, ((uint8_t *)&gm_l28 + 16), t109);
                    goto gm_lb1;
                }
gm_lb2:;
            }
            {
                {
                    {
                        {
                            uint8_t t110 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t111 = (uint8_t)(t110 == ((uint8_t)4ULL));
                            if (!t111) {
                                goto gm_lb10;
                            }
                            goto gm_lb9;
                        }
gm_lb10:;
                        {
                            uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t113 = (uint8_t)(t112 == ((uint8_t)5ULL));
                            if (!t113) {
                                goto gm_lb11;
                            }
                            goto gm_lb9;
                        }
gm_lb11:;
                        goto gm_lb8;
                    }
gm_lb9:;
                    unsigned __int128 t114 = gm_l3;
                    uint8_t t115 = ((t114 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL))));
                    if (t115) {
                        void * t116 = gm_l0;
                        gm_tl874t2atnlh3 t117 = gm_l6;
                        gm_b16_8 t118;
                        GM_ST(void *, (uint8_t *)&t118, (void *)(gm_slf2kl43ogurh));
                        GM_ST(uintptr_t, (uint8_t *)&t118 + 8, (uintptr_t)(16));
                        gm_t39uai1ajk3qv t119;
                        gm_f_trap_jftbss6_sso7d0d((void *)&t119, (void *)NULL, cx, NULL, t116, t117, t118);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 16), t119);
                        goto gm_fdone;
                    }
                    gm_ts6oqppjh0ba3 t120 = gm_l1;
                    uint8_t t121 = GM_LD(uint8_t, (((uint8_t *)&t120) + 0));
                    uint8_t t122 = (uint8_t)((t121 == ((uint8_t)4ULL)));
                    gm_ts6oqppjh0ba3 t123;
                    GM_ST(uint8_t, (uint8_t *)&t123 + 1, 0);
                    GM_ST(uint8_t, ((uint8_t *)&t123 + 0), ((uint8_t)4ULL));
                    gm_l12 = t122;
                    uint32_t t124 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                    uint8_t t125 = (t124 <= ((uint32_t)63ULL));
                    if (t125) {
                        void * t126 = gm_l0;
                        unsigned __int128 t127 = gm_l2;
                        gm_t88rcucg1b7uk t128 = gm_l4;
                        __int128 t129 = gm_f_int_value_6hmh8tj(t126, t127, GM_CONV(gm_csguankko4lmhd, t128));
                        gm_l13 = t129;
                        void * t130 = gm_l0;
                        unsigned __int128 t131 = gm_l3;
                        gm_t88rcucg1b7uk t132 = gm_l5;
                        __int128 t133 = gm_f_int_value_6hmh8tj(t130, t131, GM_CONV(gm_csguankko4lmhd, t132));
                        gm_l14 = t133;
                        uint8_t t134 = gm_l12;
                        if (t134) {
                            __int128 t135 = gm_l13;
                            __int128 t136 = gm_l14;
                            if (t136 == 0) gm_trap("division by zero", gm_srcue4ionbe9lgh, 220, 39);
                            if (t135 == ((__int128)(((unsigned __int128)9223372036854775808u << 64) | 0u)) && t136 == (__int128)-1) gm_trap("integer overflow in `/`", gm_srcue4ionbe9lgh, 220, 39);
                            __int128 t137 = (__int128)(t135 / t136);
                            gm_l15 = t137;
                        } else {
                            __int128 t138 = gm_l13;
                            __int128 t139 = gm_l14;
                            if (t139 == 0) gm_trap("division by zero", gm_srcue4ionbe9lgh, 220, 50);
                            if (t138 == ((__int128)(((unsigned __int128)9223372036854775808u << 64) | 0u)) && t139 == (__int128)-1) gm_trap("integer overflow in `%`", gm_srcue4ionbe9lgh, 220, 50);
                            __int128 t140 = (__int128)(t138 % t139);
                            gm_l15 = t140;
                        }
                        void * t141 = gm_l0;
                        __int128 t142 = gm_l15;
                        gm_t88rcucg1b7uk t143 = gm_l4;
                        gm_b16_8 t144 = gm_l8;
                        gm_tl874t2atnlh3 t145 = gm_l6;
                        gm_t9qkh0rsooc8d t146;
                        GM_ST(uint8_t, ((uint8_t *)&t146 + 0), ((uint8_t)0ULL));
                        gm_f_fit_small_7o94i8v_sso7d0d((void *)&(*(gm_t8carr7mku484 *)gm_out), (void *)NULL, cx, NULL, t141, t142, t146, t143, t144, t145);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t147 = gm_l0;
                        unsigned __int128 t148 = gm_l2;
                        gm_t88rcucg1b7uk t149 = gm_l4;
                        gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l16, (void *)NULL, cx, NULL, t147, t148, t149);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t150 = gm_l0;
                        unsigned __int128 t151 = gm_l3;
                        gm_t88rcucg1b7uk t152 = gm_l5;
                        gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l17, (void *)NULL, cx, NULL, t150, t151, t152);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t153 = GM_LD(uint8_t, ((uint8_t *)&gm_l7));
                            if (!t153) {
                                goto gm_lb13;
                            }
                            uint8_t t154 = gm_l12;
                            uint8_t t155 = (uint8_t)!t154;
                            if (!t155) {
                                goto gm_lb13;
                            }
                            {
                                gm_tbil905j7kv47 t156 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l17));
                                gm_tbil905j7kv47 t157;
                                gm_f_one_08qg1op_sso7d0d((void *)&t157, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_tbil905j7kv47 t158;
                                gm_f_neg_agd5c5k_sso7d0d((void *)&t158, (void *)NULL, cx, NULL, &t157);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t159 = gm_f_eq_60fjn21(&t156, &t158);
                                if (!t159) {
                                    goto gm_lb13;
                                }
                            }
                            {
                                void * t160 = gm_l0;
                                gm_t88rcucg1b7uk t161 = gm_l4;
                                gm_tbil905j7kv47 t162 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l16));
                                gm_f_int_range_hue3vms_sso7d0d((void *)&gm_l30, (void *)NULL, cx, NULL, t160, t161);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                uint8_t t163 = gm_f_eq_60fjn21(&t162, &(*(gm_tbil905j7kv47 *)((uint8_t *)&gm_l30)));
                                if (!t163) {
                                    goto gm_lb13;
                                }
                            }
                            {
                                void * t164 = gm_l0;
                                gm_tl874t2atnlh3 t165 = gm_l6;
                                gm_b16_8 t166;
                                GM_ST(void *, (uint8_t *)&t166, (void *)(gm_s3385032lmmqq));
                                GM_ST(uintptr_t, (uint8_t *)&t166 + 8, (uintptr_t)(23));
                                gm_t39uai1ajk3qv t167;
                                gm_f_trap_jftbss6_sso7d0d((void *)&t167, (void *)NULL, cx, NULL, t164, t165, t166);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_t8carr7mku484 *)gm_out) + 16), t167);
                                goto gm_fdone;
                            }
                        }
gm_lb13:;
                    }
gm_lb12:;
                    uint8_t t168 = gm_l12;
                    if (t168) {
                        gm_tbil905j7kv47 t169 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l16));
                        gm_tbil905j7kv47 t170 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l17));
                        gm_f_div_f0qrfbr_sso7d0d((void *)&F.l18, (void *)NULL, cx, NULL, &t169, &t170);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        gm_tbil905j7kv47 t171 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l16));
                        gm_tbil905j7kv47 t172 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l17));
                        gm_f_rem_ib4l1vl_sso7d0d((void *)&F.l18, (void *)NULL, cx, NULL, &t171, &t172);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t173 = gm_l0;
                        gm_t88rcucg1b7uk t174 = gm_l4;
                        gm_b16_8 t175 = gm_l8;
                        gm_tl874t2atnlh3 t176 = gm_l6;
                        gm_tbil905j7kv47 t177 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l18));
                        gm_t9qkh0rsooc8d t178;
                        GM_ST(uint8_t, ((uint8_t *)&t178 + 0), ((uint8_t)0ULL));
                        gm_f_fit_8hvi4bv_sso7d0d((void *)&gm_l28, (void *)NULL, cx, NULL, t173, &t177, t178, t174, t175, t176);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb8:;
            }
            {
                {
                    {
                        {
                            uint8_t t179 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t180 = (uint8_t)(t179 == ((uint8_t)0ULL));
                            if (!t180) {
                                goto gm_lb16;
                            }
                            gm_t9qkh0rsooc8d t181 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                            gm_l19 = t181;
                            goto gm_lb15;
                        }
gm_lb16:;
                        {
                            uint8_t t182 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t183 = (uint8_t)(t182 == ((uint8_t)1ULL));
                            if (!t183) {
                                goto gm_lb17;
                            }
                            gm_t9qkh0rsooc8d t184 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                            gm_l19 = t184;
                            goto gm_lb15;
                        }
gm_lb17:;
                        {
                            uint8_t t185 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t186 = (uint8_t)(t185 == ((uint8_t)2ULL));
                            if (!t186) {
                                goto gm_lb18;
                            }
                            gm_t9qkh0rsooc8d t187 = GM_LD(gm_t9qkh0rsooc8d, (((uint8_t *)&gm_l1) + 1));
                            gm_l19 = t187;
                            goto gm_lb15;
                        }
gm_lb18:;
                        goto gm_lb14;
                    }
gm_lb15:;
                    uint32_t t188 = GM_LD(uint32_t, (((uint8_t *)&gm_l7) + 4));
                    uint8_t t189 = (t188 <= ((uint32_t)63ULL));
                    if (t189) {
                        void * t190 = gm_l0;
                        unsigned __int128 t191 = gm_l2;
                        gm_t88rcucg1b7uk t192 = gm_l4;
                        __int128 t193 = gm_f_int_value_6hmh8tj(t190, t191, GM_CONV(gm_csguankko4lmhd, t192));
                        gm_l22 = t193;
                        void * t194 = gm_l0;
                        unsigned __int128 t195 = gm_l3;
                        gm_t88rcucg1b7uk t196 = gm_l5;
                        __int128 t197 = gm_f_int_value_6hmh8tj(t194, t195, GM_CONV(gm_csguankko4lmhd, t196));
                        gm_l23 = t197;
                        {
                            {
                                uint8_t t198 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                uint8_t t199 = (uint8_t)(t198 == ((uint8_t)0ULL));
                                if (!t199) {
                                    goto gm_lb20;
                                }
                                __int128 t200 = gm_l22;
                                __int128 t201 = gm_l23;
                                __int128 r202; bool o203 = __builtin_add_overflow(t200, t201, &r202);
                                if (o203) gm_trap("integer overflow in `+`", gm_srcue4ionbe9lgh, 234, 32);
                                __int128 t204 = r202;
                                gm_l24 = t204;
                                goto gm_lb19;
                            }
gm_lb20:;
                            {
                                uint8_t t205 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                uint8_t t206 = (uint8_t)(t205 == ((uint8_t)1ULL));
                                if (!t206) {
                                    goto gm_lb21;
                                }
                                __int128 t207 = gm_l22;
                                __int128 t208 = gm_l23;
                                __int128 r209; bool o210 = __builtin_sub_overflow(t207, t208, &r209);
                                if (o210) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 235, 32);
                                __int128 t211 = r209;
                                gm_l24 = t211;
                                goto gm_lb19;
                            }
gm_lb21:;
                            {
                                __int128 t212 = gm_l22;
                                __int128 t213 = gm_l23;
                                __int128 r214; bool o215 = gm_mul_ovf_i128(t212, t213, &r214);
                                if (o215) gm_trap("integer overflow in `*`", gm_srcue4ionbe9lgh, 236, 26);
                                __int128 t216 = r214;
                                gm_l24 = t216;
                                goto gm_lb19;
                            }
gm_lb22:;
                            gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 233, 26);
                        }
gm_lb19:;
                        void * t217 = gm_l0;
                        __int128 t218 = gm_l24;
                        gm_t9qkh0rsooc8d t219 = gm_l19;
                        gm_t88rcucg1b7uk t220 = gm_l4;
                        gm_b16_8 t221 = gm_l8;
                        gm_tl874t2atnlh3 t222 = gm_l6;
                        gm_f_fit_small_7o94i8v_sso7d0d((void *)&(*(gm_t8carr7mku484 *)gm_out), (void *)NULL, cx, NULL, t217, t218, t219, t220, t221, t222);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_fdone;
                    }
                    {
                        void * t223 = gm_l0;
                        unsigned __int128 t224 = gm_l2;
                        gm_t88rcucg1b7uk t225 = gm_l4;
                        gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l25, (void *)NULL, cx, NULL, t223, t224, t225);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t226 = gm_l0;
                        unsigned __int128 t227 = gm_l3;
                        gm_t88rcucg1b7uk t228 = gm_l5;
                        gm_f_big_of_1cq0qao_sso7d0d((void *)&F.l26, (void *)NULL, cx, NULL, t226, t227, t228);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        {
                            uint8_t t229 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t230 = (uint8_t)(t229 == ((uint8_t)0ULL));
                            if (!t230) {
                                goto gm_lb24;
                            }
                            {
                                gm_tbil905j7kv47 t231 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l25));
                                gm_tbil905j7kv47 t232 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l26));
                                gm_f_add_420lj6o_sso7d0d((void *)&F.l27, (void *)NULL, cx, NULL, &t231, &t232);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb23;
                        }
gm_lb24:;
                        {
                            uint8_t t233 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                            uint8_t t234 = (uint8_t)(t233 == ((uint8_t)1ULL));
                            if (!t234) {
                                goto gm_lb25;
                            }
                            {
                                gm_tbil905j7kv47 t235 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l25));
                                gm_tbil905j7kv47 t236 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l26));
                                gm_f_sub_pktm5cr_sso7d0d((void *)&F.l27, (void *)NULL, cx, NULL, &t235, &t236);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb23;
                        }
gm_lb25:;
                        {
                            {
                                gm_tbil905j7kv47 t237 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l25));
                                gm_tbil905j7kv47 t238 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l26));
                                gm_f_mul_nfj5rjv_sso7d0d((void *)&F.l27, (void *)NULL, cx, NULL, &t237, &t238);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb23;
                        }
gm_lb26:;
                        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 242, 22);
                    }
gm_lb23:;
                    {
                        void * t239 = gm_l0;
                        gm_t9qkh0rsooc8d t240 = gm_l19;
                        gm_t88rcucg1b7uk t241 = gm_l4;
                        gm_b16_8 t242 = gm_l8;
                        gm_tl874t2atnlh3 t243 = gm_l6;
                        gm_tbil905j7kv47 t244 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l27));
                        gm_f_fit_8hvi4bv_sso7d0d((void *)&gm_l28, (void *)NULL, cx, NULL, t239, &t244, t240, t241, t242, t243);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb14:;
            }
            {
                {
                    {
                        void * t245 = gm_l0;
                        gm_tl874t2atnlh3 t246 = gm_l6;
                        gm_b16_8 t247;
                        GM_ST(void *, (uint8_t *)&t247, (void *)(gm_sqe4aodms9tfs));
                        GM_ST(uintptr_t, (uint8_t *)&t247 + 8, (uintptr_t)(13));
                        gm_t39uai1ajk3qv t248;
                        gm_f_unsupported_2seq49l((void *)&t248, t245, GM_CONV(gm_cseahvg8v7p0vs, t246), t247);
                        GM_ST(uint8_t, (uint8_t *)&gm_l28 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l28 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l28 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l28 + 8, 0);
                        ((uint8_t *)&gm_l28)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l28 + 16), t248);
                    }
                    goto gm_lb1;
                }
gm_lb27:;
                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 202, 5);
            }
        }
gm_lb1:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l28), 112);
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
inline __attribute__((aligned(4))) void gm_f_int_range_hue3vms(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_int_range_hue3vms F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_ttovhfee8mf28 gm_l2; /* info */
    GM_STACK_CHECK(&F, 549u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_ttovhfee8mf28 t4 = gm_f_int_info_2r9qb5n(t2, GM_CONV(gm_csguankko4lmhd, t3));
    gm_l2 = t4;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&gm_l2));
    if (t5) {
        {
            gm_tbil905j7kv47 t6;
            gm_f_one_08qg1op((void *)&t6, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
            uint32_t x10 = t7;
            uint32_t r8 = (uint32_t)(x10 - ((uint32_t)1ULL)); bool o9 = r8 > x10;
            if (o9) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 39, 38);
            uint32_t t11 = r8;
            uint64_t t12 = (uint64_t)t11;
            gm_f_shl_qqecl81((void *)&F.l3, (void *)NULL, cx, NULL, &t6, t12);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            gm_tbil905j7kv47 t13;
            gm_f_neg_agd5c5k((void *)&t13, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tbil905j7kv47 t14 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l3));
            gm_tbil905j7kv47 t15;
            gm_f_one_08qg1op((void *)&t15, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tbil905j7kv47 t16;
            gm_f_sub_pktm5cr((void *)&t16, (void *)NULL, cx, NULL, &t14, &t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t13);
            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t16);
            goto gm_fdone;
        }
    }
    {
        gm_tbil905j7kv47 t17;
        gm_f_zero_s25l990((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t18;
        gm_f_one_08qg1op((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
        uint64_t t20 = (uint64_t)t19;
        gm_tbil905j7kv47 t21;
        gm_f_shl_qqecl81((void *)&t21, (void *)NULL, cx, NULL, &t18, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t22;
        gm_f_one_08qg1op((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t23;
        gm_f_sub_pktm5cr((void *)&t23, (void *)NULL, cx, NULL, &t21, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t17);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t23);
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
inline __attribute__((aligned(4))) void gm_f_int_range_hue3vms_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
    struct gm_fr_int_range_hue3vms F;
    void * gm_l0; /* m */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_ttovhfee8mf28 gm_l2; /* info */
    GM_STACK_CHECK(&F, 549u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    gm_t88rcucg1b7uk t3 = gm_l1;
    gm_ttovhfee8mf28 t4 = gm_f_int_info_2r9qb5n(t2, GM_CONV(gm_csguankko4lmhd, t3));
    gm_l2 = t4;
    uint8_t t5 = GM_LD(uint8_t, ((uint8_t *)&gm_l2));
    if (t5) {
        {
            gm_tbil905j7kv47 t6;
            gm_f_one_08qg1op_sso7d0d((void *)&t6, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint32_t t7 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
            uint32_t x10 = t7;
            uint32_t r8 = (uint32_t)(x10 - ((uint32_t)1ULL)); bool o9 = r8 > x10;
            if (o9) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 39, 38);
            uint32_t t11 = r8;
            uint64_t t12 = (uint64_t)t11;
            gm_f_shl_qqecl81_sso7d0d((void *)&F.l3, (void *)NULL, cx, NULL, &t6, t12);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            gm_tbil905j7kv47 t13;
            gm_f_neg_agd5c5k_sso7d0d((void *)&t13, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tbil905j7kv47 t14 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l3));
            gm_tbil905j7kv47 t15;
            gm_f_one_08qg1op_sso7d0d((void *)&t15, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tbil905j7kv47 t16;
            gm_f_sub_pktm5cr_sso7d0d((void *)&t16, (void *)NULL, cx, NULL, &t14, &t15);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t13);
            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t16);
            goto gm_fdone;
        }
    }
    {
        gm_tbil905j7kv47 t17;
        gm_f_zero_s25l990_sso7d0d((void *)&t17, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t18;
        gm_f_one_08qg1op_sso7d0d((void *)&t18, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint32_t t19 = GM_LD(uint32_t, (((uint8_t *)&gm_l2) + 4));
        uint64_t t20 = (uint64_t)t19;
        gm_tbil905j7kv47 t21;
        gm_f_shl_qqecl81_sso7d0d((void *)&t21, (void *)NULL, cx, NULL, &t18, t20);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t22;
        gm_f_one_08qg1op_sso7d0d((void *)&t22, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t23;
        gm_f_sub_pktm5cr_sso7d0d((void *)&t23, (void *)NULL, cx, NULL, &t21, &t22);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 0), t17);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&(*(gm_t5sshbe29di0m *)gm_out) + 48), t23);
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
inline __attribute__((aligned(4))) __int128 gm_f_int_value_6hmh8tj(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_int_value_6hmh8tj F;
    void * gm_l0; /* m */
    unsigned __int128 gm_l1; /* bits */
    gm_t88rcucg1b7uk gm_l2; /* t */
    gm_ttovhfee8mf28 gm_l3; /* info */
    GM_STACK_CHECK_SHALLOW(&F, 283u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    void * t4 = gm_l0;
    gm_t88rcucg1b7uk t5 = gm_l2;
    gm_ttovhfee8mf28 t6 = gm_f_int_info_2r9qb5n(t4, GM_CONV(gm_csguankko4lmhd, t5));
    gm_l3 = t6;
    {
        {
            uint8_t t7 = GM_LD(uint8_t, ((uint8_t *)&gm_l3));
            if (!t7) {
                goto gm_lb2;
            }
            uint32_t t8 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
            uint8_t t9 = (t8 < ((uint32_t)128ULL));
            if (!t9) {
                goto gm_lb2;
            }
            unsigned __int128 t10 = gm_l1;
            uint32_t t11 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
            uint32_t x14 = t11;
            uint32_t r12 = (uint32_t)(x14 - ((uint32_t)1ULL)); bool o13 = r12 > x14;
            if (o13) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 23, 58);
            uint32_t t15 = r12;
            unsigned __int128 t16 = (unsigned __int128)t15;
            unsigned __int128 n17 = (unsigned __int128)t16;
            if (n17 >= 128) gm_trap_shift((uint64_t)n17, "u128", gm_srcue4ionbe9lgh, 23, 45);
            unsigned __int128 t18 = (unsigned __int128)(t10 >> (int)n17);
            unsigned __int128 t19 = (unsigned __int128)(t18 & ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)));
            uint8_t t20 = ((t19 == ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))));
            if (!t20) {
                goto gm_lb2;
            }
            unsigned __int128 t21 = gm_l1;
            uint32_t t22 = GM_LD(uint32_t, (((uint8_t *)&gm_l3) + 4));
            unsigned __int128 t23 = gm_f_mask_gbhl4hp(t22);
            unsigned __int128 t24 = (unsigned __int128)~t23;
            unsigned __int128 t25 = (unsigned __int128)(t21 | t24);
            __int128 t26;
            memset(&t26, 0, sizeof t26); memcpy(&t26, ((uint8_t *)&t25), sizeof t26 < 16 ? sizeof t26 : 16);
            F.ret = t26;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    unsigned __int128 t27 = gm_l1;
    __int128 t28;
    memset(&t28, 0, sizeof t28); memcpy(&t28, ((uint8_t *)&t27), sizeof t28 < 16 ? sizeof t28 : 16);
    F.ret = t28;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) unsigned __int128 gm_f_mask_gbhl4hp(uint32_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_mask_gbhl4hp F;
    uint32_t gm_l0; /* bits */
    GM_STACK_CHECK_SHALLOW(&F, 141u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    unsigned __int128 gm_l1;
    uint32_t t2 = gm_l0;
    uint8_t t3 = (t2 >= ((uint32_t)128ULL));
    if (t3) {
        unsigned __int128 t4 = (unsigned __int128)~((unsigned __int128)(((unsigned __int128)0ULL << 64) | 0ULL));
        gm_l1 = t4;
    } else {
        uint32_t t5 = gm_l0;
        unsigned __int128 t6 = (unsigned __int128)t5;
        unsigned __int128 n7 = (unsigned __int128)t6;
        if (n7 >= 128) gm_trap_shift((uint64_t)n7, "u128", gm_srcue4ionbe9lgh, 14, 67);
        unsigned __int128 r8 = (unsigned __int128)((unsigned __int128)((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL)) << (int)n7);
        bool o9 = (unsigned __int128)(r8 >> (int)n7) != ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL));
        if (o9) gm_trap("integer overflow in `<<`", gm_srcue4ionbe9lgh, 14, 67);
        unsigned __int128 t10 = r8;
        unsigned __int128 x13 = t10;
        unsigned __int128 r11 = (unsigned __int128)(x13 - ((unsigned __int128)(((unsigned __int128)0ULL << 64) | 1ULL))); bool o12 = r11 > x13;
        if (o12) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 14, 66);
        unsigned __int128 t14 = r11;
        gm_l1 = t14;
    }
    unsigned __int128 t15 = gm_l1;
    F.ret = t15;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) void gm_f_round_float_saju9fu(void *gm_out, void * a0, double a1, gm_csguankko4lmhd a2) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_round_float_saju9fu F;
    void * gm_l0; /* m */
    double gm_l1; /* x */
    gm_t88rcucg1b7uk gm_l2; /* t */
    uint16_t gm_l3; /* bits */
    GM_STACK_CHECK_SHALLOW(&F, 282u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = GM_CONV(gm_t88rcucg1b7uk, a2);
    gm_t26jhpkpc0sda gm_l4;
    gm_tlehlk3mrhb8h gm_l5;
    {
        {
            {
                void * t4 = gm_l0;
                void * t5 = GM_LD(void *, ((uint8_t *)t4));
                void * t6 = (void *)(((uint8_t *)t5) + 8);
                gm_t88rcucg1b7uk t7 = gm_l2;
                gm_f_kind_jcnt4hm((void *)&gm_l5, t6, GM_CONV(gm_csguankko4lmhd, t7));
            }
            uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)&gm_l5) + 0));
            uint8_t t9 = (uint8_t)(t8 == ((uint8_t)3ULL));
            if (!t9) {
                goto gm_lb2;
            }
            uint16_t t10 = GM_LD(uint16_t, (((uint8_t *)&gm_l5) + 8));
            gm_l3 = t10;
            uint16_t t11 = gm_l3;
            uint8_t t12 = ((t11 == ((uint16_t)32ULL)));
            if (t12) {
                double t13 = gm_l1;
                float t14 = (float)((double)t13);
                double t15 = (double)t14;
                memset(&(*(gm_t26jhpkpc0sda *)gm_out), 0, sizeof (*(gm_t26jhpkpc0sda *)gm_out));
                ((uint8_t *)&(*(gm_t26jhpkpc0sda *)gm_out))[0] = 0;
                GM_ST(double, ((uint8_t *)&(*(gm_t26jhpkpc0sda *)gm_out) + 16), t15);
                goto gm_fdone;
            }
            uint16_t t16 = gm_l3;
            uint8_t t17 = ((t16 == ((uint16_t)16ULL)));
            if (t17) {
                double t18 = gm_l1;
                uint16_t t19 = gm_f_f16_bits_2us9irg(t18);
                double t20 = gm_f_f16_value_42vkfhl(t19);
                memset(&(*(gm_t26jhpkpc0sda *)gm_out), 0, sizeof (*(gm_t26jhpkpc0sda *)gm_out));
                ((uint8_t *)&(*(gm_t26jhpkpc0sda *)gm_out))[0] = 0;
                GM_ST(double, ((uint8_t *)&(*(gm_t26jhpkpc0sda *)gm_out) + 16), t20);
                goto gm_fdone;
            }
            {
                double t21 = gm_l1;
                memset(&gm_l4, 0, sizeof gm_l4);
                ((uint8_t *)&gm_l4)[0] = 0;
                GM_ST(double, ((uint8_t *)&gm_l4 + 16), t21);
            }
            goto gm_lb1;
        }
gm_lb2:;
        double t22 = gm_l1;
        memset(&(*(gm_t26jhpkpc0sda *)gm_out), 0, sizeof (*(gm_t26jhpkpc0sda *)gm_out));
        ((uint8_t *)&(*(gm_t26jhpkpc0sda *)gm_out))[0] = 0;
        GM_ST(double, ((uint8_t *)&(*(gm_t26jhpkpc0sda *)gm_out) + 16), t22);
        goto gm_fdone;
        gm_l4 = GM_ZERO(gm_t26jhpkpc0sda);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l4), 112);
    goto gm_fdone;
gm_fret:
    memcpy(gm_out, &F.ret, sizeof F.ret);
gm_fdone:
    return;
gm_fprop:
    return;
}
__attribute__((aligned(4))) gm_t26jhpkpc0sda gm_f_round_float_saju9fu_c(void * a0, double a1, gm_csguankko4lmhd a2) { gm_t26jhpkpc0sda gm_r; gm_f_round_float_saju9fu(&gm_r, a0, a1, a2); return gm_r; }
__attribute__((aligned(4))) void gm_f_scalar_binary_bvc65kt(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_scalar_binary_bvc65kt F;
    void * gm_l0; /* m */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    gm_t88rcucg1b7uk gm_l4; /* lt */
    gm_t88rcucg1b7uk gm_l5; /* rt */
    gm_tl874t2atnlh3 gm_l6; /* span */
    unsigned __int128 gm_l7; /* x */
    unsigned __int128 gm_l8; /* y */
    int32_t gm_l9; /* c */
    double gm_l10; /* x */
    double gm_l11; /* y */
    double gm_l12; /* r */
    uint8_t gm_l13; /* x */
    uint8_t gm_l14; /* y */
    GM_STACK_CHECK(&F, 5401u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l3, a3, sizeof F.l3);
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_tsg40glpvq01o gm_l18;
    uint8_t gm_l19;
    gm_tsg40glpvq01o gm_l20;
    gm_tsg40glpvq01o gm_l21;
    gm_tsg40glpvq01o gm_l22;
    uint8_t gm_l23;
    gm_tsg40glpvq01o gm_l24;
    gm_tsg40glpvq01o gm_l25;
    gm_ttk92ufj2f6eh gm_l26;
    gm_ttk92ufj2f6eh gm_l27;
    gm_ttk92ufj2f6eh gm_l28;
    uint8_t gm_l29;
    gm_t8carr7mku484 gm_l30;
    gm_ttk92ufj2f6eh gm_l31;
    gm_t26jhpkpc0sda gm_l32;
    gm_ttk92ufj2f6eh gm_l33;
    gm_ttk92ufj2f6eh gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    {
        {
            {
                gm_ts6oqppjh0ba3 t58 = gm_l1;
                gm_ts6oqppjh0ba3 t59;
                GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)10ULL));
                gm_ts6oqppjh0ba3 t60;
                GM_ST(uint8_t, (uint8_t *)&t60 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)11ULL));
                gm_ts6oqppjh0ba3 t61;
                GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)12ULL));
                gm_ts6oqppjh0ba3 t62;
                GM_ST(uint8_t, (uint8_t *)&t62 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)13ULL));
                gm_t6htphat2tk14 t63;
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t63 + 0), t59);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t63 + 2), t60);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t63 + 4), t61);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t63 + 6), t62);
                uint8_t t64 = 0;
                if (gm_eqbqb4gb1d92_2(((uint8_t *)&t63) + 0, ((uint8_t *)&t58))) t64 = 1;
                if (gm_eqbqb4gb1d92_2(((uint8_t *)&t63) + 2, ((uint8_t *)&t58))) t64 = 1;
                if (gm_eqbqb4gb1d92_2(((uint8_t *)&t63) + 4, ((uint8_t *)&t58))) t64 = 1;
                if (gm_eqbqb4gb1d92_2(((uint8_t *)&t63) + 6, ((uint8_t *)&t58))) t64 = 1;
                uint8_t t65 = (uint8_t)(t64);
                if (!t65) {
                    goto gm_lb2;
                }
                {
                    {
                        uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                        uint8_t t67 = (uint8_t)(t66 == ((uint8_t)0ULL));
                        if (!t67) {
                            goto gm_lb4;
                        }
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l15 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 120, 44);
                }
gm_lb3:;
                uint8_t t68 = gm_l15;
                uint8_t t69 = (uint8_t)!t68;
                if (!t69) {
                    goto gm_lb2;
                }
                {
                    {
                        uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                        uint8_t t71 = (uint8_t)(t70 == ((uint8_t)1ULL));
                        if (!t71) {
                            goto gm_lb7;
                        }
                        gm_l16 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        gm_l16 = ((uint8_t)0);
                        goto gm_lb6;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 120, 67);
                }
gm_lb6:;
                uint8_t t72 = gm_l16;
                uint8_t t73 = (uint8_t)!t72;
                if (!t73) {
                    goto gm_lb2;
                }
                {
                    {
                        uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t75 = (uint8_t)(t74 == ((uint8_t)10ULL));
                        if (!t75) {
                            goto gm_lb10;
                        }
                        {
                            void * t76 = gm_l0;
                            gm_t88rcucg1b7uk t77 = gm_l4;
                            gm_tl874t2atnlh3 t78 = gm_l6;
                            gm_t6evimt84lndq t79 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
                            gm_t6evimt84lndq t80 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                            gm_f_less_d82rkss((void *)&gm_l18, (void *)NULL, cx, NULL, t76, &t79, &t80, t77, t78);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t81 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                        if (t81) {
                        } else {
                            gm_t39uai1ajk3qv t82 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l18) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t82);
                            goto gm_fdone;
                        }
                        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 16));
                        gm_l17 = t83;
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t85 = (uint8_t)(t84 == ((uint8_t)11ULL));
                        if (!t85) {
                            goto gm_lb11;
                        }
                        {
                            void * t86 = gm_l0;
                            gm_t88rcucg1b7uk t87 = gm_l4;
                            gm_tl874t2atnlh3 t88 = gm_l6;
                            gm_t6evimt84lndq t89 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
                            gm_t6evimt84lndq t90 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                            gm_f_less_d82rkss((void *)&gm_l20, (void *)NULL, cx, NULL, t86, &t89, &t90, t87, t88);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t91 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                        if (t91) {
                        } else {
                            gm_t39uai1ajk3qv t92 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l20) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t92);
                            goto gm_fdone;
                        }
                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 16));
                        if (t93) {
                            gm_l19 = ((uint8_t)1);
                        } else {
                            {
                                void * t94 = gm_l0;
                                gm_t88rcucg1b7uk t95 = gm_l4;
                                gm_tl874t2atnlh3 t96 = gm_l6;
                                gm_t6evimt84lndq t97 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
                                gm_t6evimt84lndq t98 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                                gm_f_equal_hinsj77((void *)&gm_l21, (void *)NULL, cx, NULL, t94, &t97, &t98, t95, t96);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t99 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                            if (t99) {
                            } else {
                                gm_t39uai1ajk3qv t100 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l21) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t100);
                                goto gm_fdone;
                            }
                            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 16));
                            gm_l19 = t101;
                        }
                        uint8_t t102 = gm_l19;
                        gm_l17 = t102;
                        goto gm_lb9;
                    }
gm_lb11:;
                    {
                        uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t104 = (uint8_t)(t103 == ((uint8_t)12ULL));
                        if (!t104) {
                            goto gm_lb12;
                        }
                        {
                            void * t105 = gm_l0;
                            gm_t88rcucg1b7uk t106 = gm_l4;
                            gm_tl874t2atnlh3 t107 = gm_l6;
                            gm_t6evimt84lndq t108 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                            gm_t6evimt84lndq t109 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
                            gm_f_less_d82rkss((void *)&gm_l22, (void *)NULL, cx, NULL, t105, &t108, &t109, t106, t107);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t110 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                        if (t110) {
                        } else {
                            gm_t39uai1ajk3qv t111 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l22) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t111);
                            goto gm_fdone;
                        }
                        uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 16));
                        gm_l17 = t112;
                        goto gm_lb9;
                    }
gm_lb12:;
                    {
                        {
                            void * t113 = gm_l0;
                            gm_t88rcucg1b7uk t114 = gm_l4;
                            gm_tl874t2atnlh3 t115 = gm_l6;
                            gm_t6evimt84lndq t116 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                            gm_t6evimt84lndq t117 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
                            gm_f_less_d82rkss((void *)&gm_l24, (void *)NULL, cx, NULL, t113, &t116, &t117, t114, t115);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t118 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
                        if (t118) {
                        } else {
                            gm_t39uai1ajk3qv t119 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l24) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t119);
                            goto gm_fdone;
                        }
                        uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 16));
                        if (t120) {
                            gm_l23 = ((uint8_t)1);
                        } else {
                            {
                                void * t121 = gm_l0;
                                gm_t88rcucg1b7uk t122 = gm_l4;
                                gm_tl874t2atnlh3 t123 = gm_l6;
                                gm_t6evimt84lndq t124 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
                                gm_t6evimt84lndq t125 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                                gm_f_equal_hinsj77((void *)&gm_l25, (void *)NULL, cx, NULL, t121, &t124, &t125, t122, t123);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t126 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
                            if (t126) {
                            } else {
                                gm_t39uai1ajk3qv t127 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l25) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t127);
                                goto gm_fdone;
                            }
                            uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 16));
                            gm_l23 = t128;
                        }
                        uint8_t t129 = gm_l23;
                        gm_l17 = t129;
                        goto gm_lb9;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 121, 22);
                }
gm_lb9:;
                {
                    uint8_t t130 = gm_l17;
                    gm_t6evimt84lndq t131;
                    memset(&t131, 0, sizeof t131);
                    GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t131 + 16), t130);
                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t131);
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                {
                    uint8_t t132 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t133 = (uint8_t)(t132 == ((uint8_t)0ULL));
                    if (!t133) {
                        goto gm_lb15;
                    }
                    unsigned __int128 t134 = GM_LD(unsigned __int128, (((uint8_t *)a2) + 16));
                    gm_l7 = t134;
                    {
                        {
                            uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t136 = (uint8_t)(t135 == ((uint8_t)0ULL));
                            if (!t136) {
                                goto gm_lb17;
                            }
                            unsigned __int128 t137 = GM_LD(unsigned __int128, (((uint8_t *)&F.l3) + 16));
                            gm_l8 = t137;
                            {
                                {
                                    {
                                        {
                                            uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t139 = (uint8_t)(t138 == ((uint8_t)10ULL));
                                            if (!t139) {
                                                goto gm_lb21;
                                            }
                                            goto gm_lb20;
                                        }
gm_lb21:;
                                        {
                                            uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t141 = (uint8_t)(t140 == ((uint8_t)11ULL));
                                            if (!t141) {
                                                goto gm_lb22;
                                            }
                                            goto gm_lb20;
                                        }
gm_lb22:;
                                        {
                                            uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t143 = (uint8_t)(t142 == ((uint8_t)12ULL));
                                            if (!t143) {
                                                goto gm_lb23;
                                            }
                                            goto gm_lb20;
                                        }
gm_lb23:;
                                        {
                                            uint8_t t144 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t145 = (uint8_t)(t144 == ((uint8_t)13ULL));
                                            if (!t145) {
                                                goto gm_lb24;
                                            }
                                            goto gm_lb20;
                                        }
gm_lb24:;
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                    {
                                        void * t146 = gm_l0;
                                        unsigned __int128 t147 = gm_l7;
                                        gm_t88rcucg1b7uk t148 = gm_l4;
                                        gm_tbil905j7kv47 t149;
                                        gm_f_big_of_1cq0qao((void *)&t149, (void *)NULL, cx, NULL, t146, t147, t148);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t150 = gm_l0;
                                        unsigned __int128 t151 = gm_l8;
                                        gm_t88rcucg1b7uk t152 = gm_l5;
                                        gm_tbil905j7kv47 t153;
                                        gm_f_big_of_1cq0qao((void *)&t153, (void *)NULL, cx, NULL, t150, t151, t152);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        int32_t t154 = gm_f_cmp_i1knrgu(&t149, &t153);
                                        gm_l9 = t154;
                                    }
                                    {
                                        {
                                            uint8_t t155 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t156 = (uint8_t)(t155 == ((uint8_t)10ULL));
                                            if (!t156) {
                                                goto gm_lb26;
                                            }
                                            int32_t t157 = gm_l9;
                                            uint8_t t158 = (t157 < ((int32_t)0LL));
                                            gm_l29 = t158;
                                            goto gm_lb25;
                                        }
gm_lb26:;
                                        {
                                            uint8_t t159 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t160 = (uint8_t)(t159 == ((uint8_t)11ULL));
                                            if (!t160) {
                                                goto gm_lb27;
                                            }
                                            int32_t t161 = gm_l9;
                                            uint8_t t162 = (t161 <= ((int32_t)0LL));
                                            gm_l29 = t162;
                                            goto gm_lb25;
                                        }
gm_lb27:;
                                        {
                                            uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t164 = (uint8_t)(t163 == ((uint8_t)12ULL));
                                            if (!t164) {
                                                goto gm_lb28;
                                            }
                                            int32_t t165 = gm_l9;
                                            uint8_t t166 = (t165 > ((int32_t)0LL));
                                            gm_l29 = t166;
                                            goto gm_lb25;
                                        }
gm_lb28:;
                                        {
                                            int32_t t167 = gm_l9;
                                            uint8_t t168 = (t167 >= ((int32_t)0LL));
                                            gm_l29 = t168;
                                            goto gm_lb25;
                                        }
gm_lb29:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 134, 27);
                                    }
gm_lb25:;
                                    {
                                        uint8_t t169 = gm_l29;
                                        gm_t6evimt84lndq t170;
                                        memset(&t170, 0, sizeof t170);
                                        GM_ST(uint8_t, ((uint8_t *)&t170 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t170 + 16), t169);
                                        memset(&gm_l28, 0, sizeof gm_l28);
                                        ((uint8_t *)&gm_l28)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l28 + 16), t170);
                                    }
                                    goto gm_lb18;
                                }
gm_lb19:;
                                {
                                    uint8_t t171 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t172 = (uint8_t)(t171 == ((uint8_t)7ULL));
                                    if (!t172) {
                                        goto gm_lb30;
                                    }
                                    {
                                        unsigned __int128 t173 = gm_l7;
                                        unsigned __int128 t174 = gm_l8;
                                        unsigned __int128 t175 = (unsigned __int128)(t173 & t174);
                                        gm_t6evimt84lndq t176;
                                        GM_ST(uint8_t, (uint8_t *)&t176 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t176 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t176 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t176 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t176 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t176 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t176 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t176 + 16), t175);
                                        memset(&gm_l28, 0, sizeof gm_l28);
                                        ((uint8_t *)&gm_l28)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l28 + 16), t176);
                                    }
                                    goto gm_lb18;
                                }
gm_lb30:;
                                {
                                    uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)8ULL));
                                    if (!t178) {
                                        goto gm_lb31;
                                    }
                                    {
                                        unsigned __int128 t179 = gm_l7;
                                        unsigned __int128 t180 = gm_l8;
                                        unsigned __int128 t181 = (unsigned __int128)(t179 | t180);
                                        gm_t6evimt84lndq t182;
                                        GM_ST(uint8_t, (uint8_t *)&t182 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t182 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t182 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t182 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t182 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t182 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t182 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t182 + 16), t181);
                                        memset(&gm_l28, 0, sizeof gm_l28);
                                        ((uint8_t *)&gm_l28)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l28 + 16), t182);
                                    }
                                    goto gm_lb18;
                                }
gm_lb31:;
                                {
                                    uint8_t t183 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t184 = (uint8_t)(t183 == ((uint8_t)9ULL));
                                    if (!t184) {
                                        goto gm_lb32;
                                    }
                                    {
                                        unsigned __int128 t185 = gm_l7;
                                        unsigned __int128 t186 = gm_l8;
                                        unsigned __int128 t187 = (unsigned __int128)(t185 ^ t186);
                                        gm_t6evimt84lndq t188;
                                        GM_ST(uint8_t, (uint8_t *)&t188 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t188 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t188 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t188 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t188 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t188 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t188 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t188 + 16), t187);
                                        memset(&gm_l28, 0, sizeof gm_l28);
                                        ((uint8_t *)&gm_l28)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l28 + 16), t188);
                                    }
                                    goto gm_lb18;
                                }
gm_lb32:;
                                {
                                    {
                                        void * t189 = gm_l0;
                                        gm_ts6oqppjh0ba3 t190 = gm_l1;
                                        unsigned __int128 t191 = gm_l7;
                                        unsigned __int128 t192 = gm_l8;
                                        gm_t88rcucg1b7uk t193 = gm_l4;
                                        gm_t88rcucg1b7uk t194 = gm_l5;
                                        gm_tl874t2atnlh3 t195 = gm_l6;
                                        gm_f_int_op_jnafd2a((void *)&gm_l30, (void *)NULL, cx, NULL, t189, t190, t191, t192, t193, t194, t195);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t196 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                                    if (t196) {
                                    } else {
                                        gm_t39uai1ajk3qv t197 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l30) + 16));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t197);
                                        goto gm_fdone;
                                    }
                                    {
                                        unsigned __int128 t198 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l30) + 16));
                                        gm_t6evimt84lndq t199;
                                        GM_ST(uint8_t, (uint8_t *)&t199 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t199 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t199 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t199 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t199 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t199 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t199 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t199 + 16), t198);
                                        memset(&gm_l28, 0, sizeof gm_l28);
                                        ((uint8_t *)&gm_l28)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l28 + 16), t199);
                                    }
                                    goto gm_lb18;
                                }
gm_lb33:;
                                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 131, 13);
                            }
gm_lb18:;
                            memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l28), 112);
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            void * t200 = gm_l0;
                            gm_tl874t2atnlh3 t201 = gm_l6;
                            gm_b16_8 t202;
                            GM_ST(void *, (uint8_t *)&t202, (void *)(gm_sqe4aodms9tfs));
                            GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(13));
                            gm_t39uai1ajk3qv t203;
                            gm_f_unsupported_2seq49l((void *)&t203, t200, GM_CONV(gm_cseahvg8v7p0vs, t201), t202);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t203);
                            goto gm_fdone;
                        }
                        gm_l27 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb16:;
                    memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l27), 112);
                    goto gm_lb14;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t205 = (uint8_t)(t204 == ((uint8_t)1ULL));
                    if (!t205) {
                        goto gm_lb34;
                    }
                    double t206 = GM_LD(double, (((uint8_t *)a2) + 16));
                    gm_l10 = t206;
                    {
                        {
                            uint8_t t207 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t208 = (uint8_t)(t207 == ((uint8_t)1ULL));
                            if (!t208) {
                                goto gm_lb36;
                            }
                            double t209 = GM_LD(double, (((uint8_t *)&F.l3) + 16));
                            gm_l11 = t209;
                            {
                                {
                                    uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t211 = (uint8_t)(t210 == ((uint8_t)0ULL));
                                    if (!t211) {
                                        goto gm_lb38;
                                    }
                                    double t212 = gm_l10;
                                    double t213 = gm_l11;
                                    double t214 = (t212 + t213);
                                    gm_l12 = t214;
                                    goto gm_lb37;
                                }
gm_lb38:;
                                {
                                    uint8_t t215 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t216 = (uint8_t)(t215 == ((uint8_t)1ULL));
                                    if (!t216) {
                                        goto gm_lb39;
                                    }
                                    double t217 = gm_l10;
                                    double t218 = gm_l11;
                                    double t219 = (t217 - t218);
                                    gm_l12 = t219;
                                    goto gm_lb37;
                                }
gm_lb39:;
                                {
                                    uint8_t t220 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t221 = (uint8_t)(t220 == ((uint8_t)2ULL));
                                    if (!t221) {
                                        goto gm_lb40;
                                    }
                                    double t222 = gm_l10;
                                    double t223 = gm_l11;
                                    double t224 = (t222 * t223);
                                    gm_l12 = t224;
                                    goto gm_lb37;
                                }
gm_lb40:;
                                {
                                    uint8_t t225 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t226 = (uint8_t)(t225 == ((uint8_t)4ULL));
                                    if (!t226) {
                                        goto gm_lb41;
                                    }
                                    double t227 = gm_l10;
                                    double t228 = gm_l11;
                                    double t229 = (t227 / t228);
                                    gm_l12 = t229;
                                    goto gm_lb37;
                                }
gm_lb41:;
                                {
                                    uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t231 = (uint8_t)(t230 == ((uint8_t)5ULL));
                                    if (!t231) {
                                        goto gm_lb42;
                                    }
                                    double t232 = gm_l10;
                                    double t233 = gm_l11;
                                    double t234 = gm_f_float_rem_24loign((void *)NULL, cx, NULL, t232, t233);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l12 = t234;
                                    goto gm_lb37;
                                }
gm_lb42:;
                                {
                                    uint8_t t235 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t236 = (uint8_t)(t235 == ((uint8_t)10ULL));
                                    if (!t236) {
                                        goto gm_lb43;
                                    }
                                    {
                                        double t237 = gm_l10;
                                        double t238 = gm_l11;
                                        uint8_t t239 = (t237 < t238);
                                        gm_t6evimt84lndq t240;
                                        memset(&t240, 0, sizeof t240);
                                        GM_ST(uint8_t, ((uint8_t *)&t240 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t240 + 16), t239);
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t240);
                                        goto gm_fdone;
                                    }
                                }
gm_lb43:;
                                {
                                    uint8_t t241 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t242 = (uint8_t)(t241 == ((uint8_t)11ULL));
                                    if (!t242) {
                                        goto gm_lb44;
                                    }
                                    {
                                        double t243 = gm_l10;
                                        double t244 = gm_l11;
                                        uint8_t t245 = (t243 <= t244);
                                        gm_t6evimt84lndq t246;
                                        memset(&t246, 0, sizeof t246);
                                        GM_ST(uint8_t, ((uint8_t *)&t246 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t246 + 16), t245);
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t246);
                                        goto gm_fdone;
                                    }
                                }
gm_lb44:;
                                {
                                    uint8_t t247 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t248 = (uint8_t)(t247 == ((uint8_t)12ULL));
                                    if (!t248) {
                                        goto gm_lb45;
                                    }
                                    {
                                        double t249 = gm_l10;
                                        double t250 = gm_l11;
                                        uint8_t t251 = (t249 > t250);
                                        gm_t6evimt84lndq t252;
                                        memset(&t252, 0, sizeof t252);
                                        GM_ST(uint8_t, ((uint8_t *)&t252 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t252 + 16), t251);
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t252);
                                        goto gm_fdone;
                                    }
                                }
gm_lb45:;
                                {
                                    uint8_t t253 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t254 = (uint8_t)(t253 == ((uint8_t)13ULL));
                                    if (!t254) {
                                        goto gm_lb46;
                                    }
                                    {
                                        double t255 = gm_l10;
                                        double t256 = gm_l11;
                                        uint8_t t257 = (t255 >= t256);
                                        gm_t6evimt84lndq t258;
                                        memset(&t258, 0, sizeof t258);
                                        GM_ST(uint8_t, ((uint8_t *)&t258 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t258 + 16), t257);
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t258);
                                        goto gm_fdone;
                                    }
                                }
gm_lb46:;
                                {
                                    void * t259 = gm_l0;
                                    gm_tl874t2atnlh3 t260 = gm_l6;
                                    gm_b16_8 t261;
                                    GM_ST(void *, (uint8_t *)&t261, (void *)(gm_sllgvbfukep8p));
                                    GM_ST(uintptr_t, (uint8_t *)&t261 + 8, (uintptr_t)(23));
                                    gm_t39uai1ajk3qv t262;
                                    gm_f_unsupported_2seq49l((void *)&t262, t259, GM_CONV(gm_cseahvg8v7p0vs, t260), t261);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t262);
                                    goto gm_fdone;
                                }
gm_lb47:;
                                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 149, 18);
                            }
gm_lb37:;
                            {
                                void * t263 = gm_l0;
                                double t264 = gm_l12;
                                gm_t88rcucg1b7uk t265 = gm_l4;
                                gm_f_round_float_saju9fu((void *)&gm_l32, t263, t264, GM_CONV(gm_csguankko4lmhd, t265));
                            }
                            uint8_t t266 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                            if (t266) {
                            } else {
                                gm_t39uai1ajk3qv t267 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l32) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t267);
                                goto gm_fdone;
                            }
                            {
                                double t268 = GM_LD(double, (((uint8_t *)&gm_l32) + 16));
                                gm_t6evimt84lndq t269;
                                memset(&t269, 0, sizeof t269);
                                GM_ST(uint8_t, ((uint8_t *)&t269 + 0), ((uint8_t)1ULL));
                                GM_ST(double, ((uint8_t *)&t269 + 16), t268);
                                memset(&gm_l31, 0, sizeof gm_l31);
                                ((uint8_t *)&gm_l31)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l31 + 16), t269);
                            }
                            goto gm_lb35;
                        }
gm_lb36:;
                        {
                            void * t270 = gm_l0;
                            gm_tl874t2atnlh3 t271 = gm_l6;
                            gm_b16_8 t272;
                            GM_ST(void *, (uint8_t *)&t272, (void *)(gm_sqe4aodms9tfs));
                            GM_ST(uintptr_t, (uint8_t *)&t272 + 8, (uintptr_t)(13));
                            gm_t39uai1ajk3qv t273;
                            gm_f_unsupported_2seq49l((void *)&t273, t270, GM_CONV(gm_cseahvg8v7p0vs, t271), t272);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t273);
                            goto gm_fdone;
                        }
                        gm_l31 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb35:;
                    memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l31), 112);
                    goto gm_lb14;
                }
gm_lb34:;
            }
            {
                {
                    uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t275 = (uint8_t)(t274 == ((uint8_t)2ULL));
                    if (!t275) {
                        goto gm_lb48;
                    }
                    uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)a2) + 16));
                    gm_l13 = t276;
                    {
                        {
                            uint8_t t277 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t278 = (uint8_t)(t277 == ((uint8_t)2ULL));
                            if (!t278) {
                                goto gm_lb50;
                            }
                            uint8_t t279 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 16));
                            gm_l14 = t279;
                            {
                                {
                                    uint8_t t280 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t281 = (uint8_t)(t280 == ((uint8_t)7ULL));
                                    if (!t281) {
                                        goto gm_lb52;
                                    }
                                    uint8_t t282 = gm_l13;
                                    if (t282) {
                                        uint8_t t283 = gm_l14;
                                        gm_l35 = t283;
                                    } else {
                                        gm_l35 = ((uint8_t)0);
                                    }
                                    {
                                        uint8_t t284 = gm_l35;
                                        gm_t6evimt84lndq t285;
                                        memset(&t285, 0, sizeof t285);
                                        GM_ST(uint8_t, ((uint8_t *)&t285 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t285 + 16), t284);
                                        memset(&gm_l34, 0, sizeof gm_l34);
                                        ((uint8_t *)&gm_l34)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l34 + 16), t285);
                                    }
                                    goto gm_lb51;
                                }
gm_lb52:;
                                {
                                    uint8_t t286 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t287 = (uint8_t)(t286 == ((uint8_t)8ULL));
                                    if (!t287) {
                                        goto gm_lb53;
                                    }
                                    uint8_t t288 = gm_l13;
                                    if (t288) {
                                        gm_l36 = ((uint8_t)1);
                                    } else {
                                        uint8_t t289 = gm_l14;
                                        gm_l36 = t289;
                                    }
                                    {
                                        uint8_t t290 = gm_l36;
                                        gm_t6evimt84lndq t291;
                                        memset(&t291, 0, sizeof t291);
                                        GM_ST(uint8_t, ((uint8_t *)&t291 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t291 + 16), t290);
                                        memset(&gm_l34, 0, sizeof gm_l34);
                                        ((uint8_t *)&gm_l34)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l34 + 16), t291);
                                    }
                                    goto gm_lb51;
                                }
gm_lb53:;
                                {
                                    uint8_t t292 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t293 = (uint8_t)(t292 == ((uint8_t)9ULL));
                                    if (!t293) {
                                        goto gm_lb54;
                                    }
                                    {
                                        uint8_t t294 = gm_l13;
                                        uint8_t t295 = gm_l14;
                                        uint8_t t296 = (!(t294 == t295));
                                        gm_t6evimt84lndq t297;
                                        memset(&t297, 0, sizeof t297);
                                        GM_ST(uint8_t, ((uint8_t *)&t297 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t297 + 16), t296);
                                        memset(&gm_l34, 0, sizeof gm_l34);
                                        ((uint8_t *)&gm_l34)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l34 + 16), t297);
                                    }
                                    goto gm_lb51;
                                }
gm_lb54:;
                                {
                                    {
                                        void * t298 = gm_l0;
                                        gm_tl874t2atnlh3 t299 = gm_l6;
                                        gm_b16_8 t300;
                                        GM_ST(void *, (uint8_t *)&t300, (void *)(gm_sbsu8rcurukea));
                                        GM_ST(uintptr_t, (uint8_t *)&t300 + 8, (uintptr_t)(24));
                                        gm_t39uai1ajk3qv t301;
                                        gm_f_unsupported_2seq49l((void *)&t301, t298, GM_CONV(gm_cseahvg8v7p0vs, t299), t300);
                                        GM_ST(uint8_t, (uint8_t *)&gm_l34 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&gm_l34 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&gm_l34 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&gm_l34 + 8, 0);
                                        ((uint8_t *)&gm_l34)[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l34 + 16), t301);
                                    }
                                    goto gm_lb51;
                                }
gm_lb55:;
                                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 165, 13);
                            }
gm_lb51:;
                            memmove(((uint8_t *)&gm_l33), ((uint8_t *)&gm_l34), 112);
                            goto gm_lb49;
                        }
gm_lb50:;
                        {
                            void * t302 = gm_l0;
                            gm_tl874t2atnlh3 t303 = gm_l6;
                            gm_b16_8 t304;
                            GM_ST(void *, (uint8_t *)&t304, (void *)(gm_sqe4aodms9tfs));
                            GM_ST(uintptr_t, (uint8_t *)&t304 + 8, (uintptr_t)(13));
                            gm_t39uai1ajk3qv t305;
                            gm_f_unsupported_2seq49l((void *)&t305, t302, GM_CONV(gm_cseahvg8v7p0vs, t303), t304);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t305);
                            goto gm_fdone;
                        }
                        gm_l33 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb49:;
                    memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l33), 112);
                    goto gm_lb14;
                }
gm_lb48:;
            }
            {
                {
                    {
                        void * t306 = gm_l0;
                        gm_tl874t2atnlh3 t307 = gm_l6;
                        gm_b16_8 t308;
                        GM_ST(void *, (uint8_t *)&t308, (void *)(gm_s0dggtblbl7jq));
                        GM_ST(uintptr_t, (uint8_t *)&t308 + 8, (uintptr_t)(29));
                        gm_t39uai1ajk3qv t309;
                        gm_f_unsupported_2seq49l((void *)&t309, t306, GM_CONV(gm_cseahvg8v7p0vs, t307), t308);
                        GM_ST(uint8_t, (uint8_t *)&gm_l26 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l26 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l26 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l26 + 8, 0);
                        ((uint8_t *)&gm_l26)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l26 + 16), t309);
                    }
                    goto gm_lb14;
                }
gm_lb56:;
                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 128, 5);
            }
        }
gm_lb14:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l26), 112);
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
__attribute__((aligned(4))) void gm_f_scalar_binary_bvc65kt_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_ts6oqppjh0ba3 a1, const void * a2, const void * a3, gm_t88rcucg1b7uk a4, gm_t88rcucg1b7uk a5, gm_tl874t2atnlh3 a6) {
    struct gm_fr_scalar_binary_bvc65kt F;
    void * gm_l0; /* m */
    gm_ts6oqppjh0ba3 gm_l1; /* op */
    gm_t88rcucg1b7uk gm_l4; /* lt */
    gm_t88rcucg1b7uk gm_l5; /* rt */
    gm_tl874t2atnlh3 gm_l6; /* span */
    unsigned __int128 gm_l7; /* x */
    unsigned __int128 gm_l8; /* y */
    int32_t gm_l9; /* c */
    double gm_l10; /* x */
    double gm_l11; /* y */
    double gm_l12; /* r */
    uint8_t gm_l13; /* x */
    uint8_t gm_l14; /* y */
    GM_STACK_CHECK(&F, 5401u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    memcpy(&F.l3, a3, sizeof F.l3);
    gm_l4 = a4;
    gm_l5 = a5;
    gm_l6 = a6;
    uint8_t gm_l15;
    uint8_t gm_l16;
    uint8_t gm_l17;
    gm_tsg40glpvq01o gm_l18;
    uint8_t gm_l19;
    gm_tsg40glpvq01o gm_l20;
    gm_tsg40glpvq01o gm_l21;
    gm_tsg40glpvq01o gm_l22;
    uint8_t gm_l23;
    gm_tsg40glpvq01o gm_l24;
    gm_tsg40glpvq01o gm_l25;
    gm_ttk92ufj2f6eh gm_l26;
    gm_ttk92ufj2f6eh gm_l27;
    gm_ttk92ufj2f6eh gm_l28;
    uint8_t gm_l29;
    gm_t8carr7mku484 gm_l30;
    gm_ttk92ufj2f6eh gm_l31;
    gm_t26jhpkpc0sda gm_l32;
    gm_ttk92ufj2f6eh gm_l33;
    gm_ttk92ufj2f6eh gm_l34;
    uint8_t gm_l35;
    uint8_t gm_l36;
    {
        {
            {
                gm_ts6oqppjh0ba3 t58 = gm_l1;
                gm_ts6oqppjh0ba3 t59;
                GM_ST(uint8_t, (uint8_t *)&t59 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t59 + 0), ((uint8_t)10ULL));
                gm_ts6oqppjh0ba3 t60;
                GM_ST(uint8_t, (uint8_t *)&t60 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t60 + 0), ((uint8_t)11ULL));
                gm_ts6oqppjh0ba3 t61;
                GM_ST(uint8_t, (uint8_t *)&t61 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t61 + 0), ((uint8_t)12ULL));
                gm_ts6oqppjh0ba3 t62;
                GM_ST(uint8_t, (uint8_t *)&t62 + 1, 0);
                GM_ST(uint8_t, ((uint8_t *)&t62 + 0), ((uint8_t)13ULL));
                gm_t6htphat2tk14 t63;
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t63 + 0), t59);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t63 + 2), t60);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t63 + 4), t61);
                GM_ST(gm_ts6oqppjh0ba3, ((uint8_t *)&t63 + 6), t62);
                uint8_t t64 = 0;
                if (gm_eqbqb4gb1d92_2(((uint8_t *)&t63) + 0, ((uint8_t *)&t58))) t64 = 1;
                if (gm_eqbqb4gb1d92_2(((uint8_t *)&t63) + 2, ((uint8_t *)&t58))) t64 = 1;
                if (gm_eqbqb4gb1d92_2(((uint8_t *)&t63) + 4, ((uint8_t *)&t58))) t64 = 1;
                if (gm_eqbqb4gb1d92_2(((uint8_t *)&t63) + 6, ((uint8_t *)&t58))) t64 = 1;
                uint8_t t65 = (uint8_t)(t64);
                if (!t65) {
                    goto gm_lb2;
                }
                {
                    {
                        uint8_t t66 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                        uint8_t t67 = (uint8_t)(t66 == ((uint8_t)0ULL));
                        if (!t67) {
                            goto gm_lb4;
                        }
                        gm_l15 = ((uint8_t)1);
                        goto gm_lb3;
                    }
gm_lb4:;
                    {
                        gm_l15 = ((uint8_t)0);
                        goto gm_lb3;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 120, 44);
                }
gm_lb3:;
                uint8_t t68 = gm_l15;
                uint8_t t69 = (uint8_t)!t68;
                if (!t69) {
                    goto gm_lb2;
                }
                {
                    {
                        uint8_t t70 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                        uint8_t t71 = (uint8_t)(t70 == ((uint8_t)1ULL));
                        if (!t71) {
                            goto gm_lb7;
                        }
                        gm_l16 = ((uint8_t)1);
                        goto gm_lb6;
                    }
gm_lb7:;
                    {
                        gm_l16 = ((uint8_t)0);
                        goto gm_lb6;
                    }
gm_lb8:;
                    gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 120, 67);
                }
gm_lb6:;
                uint8_t t72 = gm_l16;
                uint8_t t73 = (uint8_t)!t72;
                if (!t73) {
                    goto gm_lb2;
                }
                {
                    {
                        uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t75 = (uint8_t)(t74 == ((uint8_t)10ULL));
                        if (!t75) {
                            goto gm_lb10;
                        }
                        {
                            void * t76 = gm_l0;
                            gm_t88rcucg1b7uk t77 = gm_l4;
                            gm_tl874t2atnlh3 t78 = gm_l6;
                            gm_t6evimt84lndq t79 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
                            gm_t6evimt84lndq t80 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                            gm_f_less_d82rkss_sso7d0d((void *)&gm_l18, (void *)NULL, cx, NULL, t76, &t79, &t80, t77, t78);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t81 = (uint8_t)!((((uint8_t *)&gm_l18))[0] != 0);
                        if (t81) {
                        } else {
                            gm_t39uai1ajk3qv t82 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l18) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t82);
                            goto gm_fdone;
                        }
                        uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)&gm_l18) + 16));
                        gm_l17 = t83;
                        goto gm_lb9;
                    }
gm_lb10:;
                    {
                        uint8_t t84 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t85 = (uint8_t)(t84 == ((uint8_t)11ULL));
                        if (!t85) {
                            goto gm_lb11;
                        }
                        {
                            void * t86 = gm_l0;
                            gm_t88rcucg1b7uk t87 = gm_l4;
                            gm_tl874t2atnlh3 t88 = gm_l6;
                            gm_t6evimt84lndq t89 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
                            gm_t6evimt84lndq t90 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                            gm_f_less_d82rkss_sso7d0d((void *)&gm_l20, (void *)NULL, cx, NULL, t86, &t89, &t90, t87, t88);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t91 = (uint8_t)!((((uint8_t *)&gm_l20))[0] != 0);
                        if (t91) {
                        } else {
                            gm_t39uai1ajk3qv t92 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l20) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t92);
                            goto gm_fdone;
                        }
                        uint8_t t93 = GM_LD(uint8_t, (((uint8_t *)&gm_l20) + 16));
                        if (t93) {
                            gm_l19 = ((uint8_t)1);
                        } else {
                            {
                                void * t94 = gm_l0;
                                gm_t88rcucg1b7uk t95 = gm_l4;
                                gm_tl874t2atnlh3 t96 = gm_l6;
                                gm_t6evimt84lndq t97 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
                                gm_t6evimt84lndq t98 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                                gm_f_equal_hinsj77_sso7d0d((void *)&gm_l21, (void *)NULL, cx, NULL, t94, &t97, &t98, t95, t96);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t99 = (uint8_t)!((((uint8_t *)&gm_l21))[0] != 0);
                            if (t99) {
                            } else {
                                gm_t39uai1ajk3qv t100 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l21) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t100);
                                goto gm_fdone;
                            }
                            uint8_t t101 = GM_LD(uint8_t, (((uint8_t *)&gm_l21) + 16));
                            gm_l19 = t101;
                        }
                        uint8_t t102 = gm_l19;
                        gm_l17 = t102;
                        goto gm_lb9;
                    }
gm_lb11:;
                    {
                        uint8_t t103 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                        uint8_t t104 = (uint8_t)(t103 == ((uint8_t)12ULL));
                        if (!t104) {
                            goto gm_lb12;
                        }
                        {
                            void * t105 = gm_l0;
                            gm_t88rcucg1b7uk t106 = gm_l4;
                            gm_tl874t2atnlh3 t107 = gm_l6;
                            gm_t6evimt84lndq t108 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                            gm_t6evimt84lndq t109 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
                            gm_f_less_d82rkss_sso7d0d((void *)&gm_l22, (void *)NULL, cx, NULL, t105, &t108, &t109, t106, t107);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t110 = (uint8_t)!((((uint8_t *)&gm_l22))[0] != 0);
                        if (t110) {
                        } else {
                            gm_t39uai1ajk3qv t111 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l22) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t111);
                            goto gm_fdone;
                        }
                        uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&gm_l22) + 16));
                        gm_l17 = t112;
                        goto gm_lb9;
                    }
gm_lb12:;
                    {
                        {
                            void * t113 = gm_l0;
                            gm_t88rcucg1b7uk t114 = gm_l4;
                            gm_tl874t2atnlh3 t115 = gm_l6;
                            gm_t6evimt84lndq t116 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                            gm_t6evimt84lndq t117 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
                            gm_f_less_d82rkss_sso7d0d((void *)&gm_l24, (void *)NULL, cx, NULL, t113, &t116, &t117, t114, t115);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t118 = (uint8_t)!((((uint8_t *)&gm_l24))[0] != 0);
                        if (t118) {
                        } else {
                            gm_t39uai1ajk3qv t119 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l24) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t119);
                            goto gm_fdone;
                        }
                        uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&gm_l24) + 16));
                        if (t120) {
                            gm_l23 = ((uint8_t)1);
                        } else {
                            {
                                void * t121 = gm_l0;
                                gm_t88rcucg1b7uk t122 = gm_l4;
                                gm_tl874t2atnlh3 t123 = gm_l6;
                                gm_t6evimt84lndq t124 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)a2));
                                gm_t6evimt84lndq t125 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l3));
                                gm_f_equal_hinsj77_sso7d0d((void *)&gm_l25, (void *)NULL, cx, NULL, t121, &t124, &t125, t122, t123);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t126 = (uint8_t)!((((uint8_t *)&gm_l25))[0] != 0);
                            if (t126) {
                            } else {
                                gm_t39uai1ajk3qv t127 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l25) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t127);
                                goto gm_fdone;
                            }
                            uint8_t t128 = GM_LD(uint8_t, (((uint8_t *)&gm_l25) + 16));
                            gm_l23 = t128;
                        }
                        uint8_t t129 = gm_l23;
                        gm_l17 = t129;
                        goto gm_lb9;
                    }
gm_lb13:;
                    gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 121, 22);
                }
gm_lb9:;
                {
                    uint8_t t130 = gm_l17;
                    gm_t6evimt84lndq t131;
                    memset(&t131, 0, sizeof t131);
                    GM_ST(uint8_t, ((uint8_t *)&t131 + 0), ((uint8_t)2ULL));
                    GM_ST(uint8_t, ((uint8_t *)&t131 + 16), t130);
                    memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                    GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t131);
                    goto gm_fdone;
                }
            }
gm_lb2:;
        }
gm_lb1:;
    }
    {
        {
            {
                {
                    uint8_t t132 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t133 = (uint8_t)(t132 == ((uint8_t)0ULL));
                    if (!t133) {
                        goto gm_lb15;
                    }
                    unsigned __int128 t134 = GM_LD(unsigned __int128, (((uint8_t *)a2) + 16));
                    gm_l7 = t134;
                    {
                        {
                            uint8_t t135 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t136 = (uint8_t)(t135 == ((uint8_t)0ULL));
                            if (!t136) {
                                goto gm_lb17;
                            }
                            unsigned __int128 t137 = GM_LD(unsigned __int128, (((uint8_t *)&F.l3) + 16));
                            gm_l8 = t137;
                            {
                                {
                                    {
                                        {
                                            uint8_t t138 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t139 = (uint8_t)(t138 == ((uint8_t)10ULL));
                                            if (!t139) {
                                                goto gm_lb21;
                                            }
                                            goto gm_lb20;
                                        }
gm_lb21:;
                                        {
                                            uint8_t t140 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t141 = (uint8_t)(t140 == ((uint8_t)11ULL));
                                            if (!t141) {
                                                goto gm_lb22;
                                            }
                                            goto gm_lb20;
                                        }
gm_lb22:;
                                        {
                                            uint8_t t142 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t143 = (uint8_t)(t142 == ((uint8_t)12ULL));
                                            if (!t143) {
                                                goto gm_lb23;
                                            }
                                            goto gm_lb20;
                                        }
gm_lb23:;
                                        {
                                            uint8_t t144 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t145 = (uint8_t)(t144 == ((uint8_t)13ULL));
                                            if (!t145) {
                                                goto gm_lb24;
                                            }
                                            goto gm_lb20;
                                        }
gm_lb24:;
                                        goto gm_lb19;
                                    }
gm_lb20:;
                                    {
                                        void * t146 = gm_l0;
                                        unsigned __int128 t147 = gm_l7;
                                        gm_t88rcucg1b7uk t148 = gm_l4;
                                        gm_tbil905j7kv47 t149;
                                        gm_f_big_of_1cq0qao_sso7d0d((void *)&t149, (void *)NULL, cx, NULL, t146, t147, t148);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        void * t150 = gm_l0;
                                        unsigned __int128 t151 = gm_l8;
                                        gm_t88rcucg1b7uk t152 = gm_l5;
                                        gm_tbil905j7kv47 t153;
                                        gm_f_big_of_1cq0qao_sso7d0d((void *)&t153, (void *)NULL, cx, NULL, t150, t151, t152);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        int32_t t154 = gm_f_cmp_i1knrgu(&t149, &t153);
                                        gm_l9 = t154;
                                    }
                                    {
                                        {
                                            uint8_t t155 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t156 = (uint8_t)(t155 == ((uint8_t)10ULL));
                                            if (!t156) {
                                                goto gm_lb26;
                                            }
                                            int32_t t157 = gm_l9;
                                            uint8_t t158 = (t157 < ((int32_t)0LL));
                                            gm_l29 = t158;
                                            goto gm_lb25;
                                        }
gm_lb26:;
                                        {
                                            uint8_t t159 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t160 = (uint8_t)(t159 == ((uint8_t)11ULL));
                                            if (!t160) {
                                                goto gm_lb27;
                                            }
                                            int32_t t161 = gm_l9;
                                            uint8_t t162 = (t161 <= ((int32_t)0LL));
                                            gm_l29 = t162;
                                            goto gm_lb25;
                                        }
gm_lb27:;
                                        {
                                            uint8_t t163 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                            uint8_t t164 = (uint8_t)(t163 == ((uint8_t)12ULL));
                                            if (!t164) {
                                                goto gm_lb28;
                                            }
                                            int32_t t165 = gm_l9;
                                            uint8_t t166 = (t165 > ((int32_t)0LL));
                                            gm_l29 = t166;
                                            goto gm_lb25;
                                        }
gm_lb28:;
                                        {
                                            int32_t t167 = gm_l9;
                                            uint8_t t168 = (t167 >= ((int32_t)0LL));
                                            gm_l29 = t168;
                                            goto gm_lb25;
                                        }
gm_lb29:;
                                        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 134, 27);
                                    }
gm_lb25:;
                                    {
                                        uint8_t t169 = gm_l29;
                                        gm_t6evimt84lndq t170;
                                        memset(&t170, 0, sizeof t170);
                                        GM_ST(uint8_t, ((uint8_t *)&t170 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t170 + 16), t169);
                                        memset(&gm_l28, 0, sizeof gm_l28);
                                        ((uint8_t *)&gm_l28)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l28 + 16), t170);
                                    }
                                    goto gm_lb18;
                                }
gm_lb19:;
                                {
                                    uint8_t t171 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t172 = (uint8_t)(t171 == ((uint8_t)7ULL));
                                    if (!t172) {
                                        goto gm_lb30;
                                    }
                                    {
                                        unsigned __int128 t173 = gm_l7;
                                        unsigned __int128 t174 = gm_l8;
                                        unsigned __int128 t175 = (unsigned __int128)(t173 & t174);
                                        gm_t6evimt84lndq t176;
                                        GM_ST(uint8_t, (uint8_t *)&t176 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t176 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t176 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t176 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t176 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t176 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t176 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t176 + 16), t175);
                                        memset(&gm_l28, 0, sizeof gm_l28);
                                        ((uint8_t *)&gm_l28)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l28 + 16), t176);
                                    }
                                    goto gm_lb18;
                                }
gm_lb30:;
                                {
                                    uint8_t t177 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t178 = (uint8_t)(t177 == ((uint8_t)8ULL));
                                    if (!t178) {
                                        goto gm_lb31;
                                    }
                                    {
                                        unsigned __int128 t179 = gm_l7;
                                        unsigned __int128 t180 = gm_l8;
                                        unsigned __int128 t181 = (unsigned __int128)(t179 | t180);
                                        gm_t6evimt84lndq t182;
                                        GM_ST(uint8_t, (uint8_t *)&t182 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t182 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t182 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t182 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t182 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t182 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t182 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t182 + 16), t181);
                                        memset(&gm_l28, 0, sizeof gm_l28);
                                        ((uint8_t *)&gm_l28)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l28 + 16), t182);
                                    }
                                    goto gm_lb18;
                                }
gm_lb31:;
                                {
                                    uint8_t t183 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t184 = (uint8_t)(t183 == ((uint8_t)9ULL));
                                    if (!t184) {
                                        goto gm_lb32;
                                    }
                                    {
                                        unsigned __int128 t185 = gm_l7;
                                        unsigned __int128 t186 = gm_l8;
                                        unsigned __int128 t187 = (unsigned __int128)(t185 ^ t186);
                                        gm_t6evimt84lndq t188;
                                        GM_ST(uint8_t, (uint8_t *)&t188 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t188 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t188 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t188 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t188 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t188 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t188 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t188 + 16), t187);
                                        memset(&gm_l28, 0, sizeof gm_l28);
                                        ((uint8_t *)&gm_l28)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l28 + 16), t188);
                                    }
                                    goto gm_lb18;
                                }
gm_lb32:;
                                {
                                    {
                                        void * t189 = gm_l0;
                                        gm_ts6oqppjh0ba3 t190 = gm_l1;
                                        unsigned __int128 t191 = gm_l7;
                                        unsigned __int128 t192 = gm_l8;
                                        gm_t88rcucg1b7uk t193 = gm_l4;
                                        gm_t88rcucg1b7uk t194 = gm_l5;
                                        gm_tl874t2atnlh3 t195 = gm_l6;
                                        gm_f_int_op_jnafd2a_sso7d0d((void *)&gm_l30, (void *)NULL, cx, NULL, t189, t190, t191, t192, t193, t194, t195);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                    }
                                    uint8_t t196 = (uint8_t)!((((uint8_t *)&gm_l30))[0] != 0);
                                    if (t196) {
                                    } else {
                                        gm_t39uai1ajk3qv t197 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l30) + 16));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t197);
                                        goto gm_fdone;
                                    }
                                    {
                                        unsigned __int128 t198 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l30) + 16));
                                        gm_t6evimt84lndq t199;
                                        GM_ST(uint8_t, (uint8_t *)&t199 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t199 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&t199 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t199 + 8, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t199 + 32, 0);
                                        GM_ST(uint64_t, (uint8_t *)&t199 + 40, 0);
                                        GM_ST(uint8_t, ((uint8_t *)&t199 + 0), ((uint8_t)0ULL));
                                        GM_ST(unsigned __int128, ((uint8_t *)&t199 + 16), t198);
                                        memset(&gm_l28, 0, sizeof gm_l28);
                                        ((uint8_t *)&gm_l28)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l28 + 16), t199);
                                    }
                                    goto gm_lb18;
                                }
gm_lb33:;
                                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 131, 13);
                            }
gm_lb18:;
                            memmove(((uint8_t *)&gm_l27), ((uint8_t *)&gm_l28), 112);
                            goto gm_lb16;
                        }
gm_lb17:;
                        {
                            void * t200 = gm_l0;
                            gm_tl874t2atnlh3 t201 = gm_l6;
                            gm_b16_8 t202;
                            GM_ST(void *, (uint8_t *)&t202, (void *)(gm_sqe4aodms9tfs));
                            GM_ST(uintptr_t, (uint8_t *)&t202 + 8, (uintptr_t)(13));
                            gm_t39uai1ajk3qv t203;
                            gm_f_unsupported_2seq49l((void *)&t203, t200, GM_CONV(gm_cseahvg8v7p0vs, t201), t202);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t203);
                            goto gm_fdone;
                        }
                        gm_l27 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb16:;
                    memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l27), 112);
                    goto gm_lb14;
                }
gm_lb15:;
            }
            {
                {
                    uint8_t t204 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t205 = (uint8_t)(t204 == ((uint8_t)1ULL));
                    if (!t205) {
                        goto gm_lb34;
                    }
                    double t206 = GM_LD(double, (((uint8_t *)a2) + 16));
                    gm_l10 = t206;
                    {
                        {
                            uint8_t t207 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t208 = (uint8_t)(t207 == ((uint8_t)1ULL));
                            if (!t208) {
                                goto gm_lb36;
                            }
                            double t209 = GM_LD(double, (((uint8_t *)&F.l3) + 16));
                            gm_l11 = t209;
                            {
                                {
                                    uint8_t t210 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t211 = (uint8_t)(t210 == ((uint8_t)0ULL));
                                    if (!t211) {
                                        goto gm_lb38;
                                    }
                                    double t212 = gm_l10;
                                    double t213 = gm_l11;
                                    double t214 = (t212 + t213);
                                    gm_l12 = t214;
                                    goto gm_lb37;
                                }
gm_lb38:;
                                {
                                    uint8_t t215 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t216 = (uint8_t)(t215 == ((uint8_t)1ULL));
                                    if (!t216) {
                                        goto gm_lb39;
                                    }
                                    double t217 = gm_l10;
                                    double t218 = gm_l11;
                                    double t219 = (t217 - t218);
                                    gm_l12 = t219;
                                    goto gm_lb37;
                                }
gm_lb39:;
                                {
                                    uint8_t t220 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t221 = (uint8_t)(t220 == ((uint8_t)2ULL));
                                    if (!t221) {
                                        goto gm_lb40;
                                    }
                                    double t222 = gm_l10;
                                    double t223 = gm_l11;
                                    double t224 = (t222 * t223);
                                    gm_l12 = t224;
                                    goto gm_lb37;
                                }
gm_lb40:;
                                {
                                    uint8_t t225 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t226 = (uint8_t)(t225 == ((uint8_t)4ULL));
                                    if (!t226) {
                                        goto gm_lb41;
                                    }
                                    double t227 = gm_l10;
                                    double t228 = gm_l11;
                                    double t229 = (t227 / t228);
                                    gm_l12 = t229;
                                    goto gm_lb37;
                                }
gm_lb41:;
                                {
                                    uint8_t t230 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t231 = (uint8_t)(t230 == ((uint8_t)5ULL));
                                    if (!t231) {
                                        goto gm_lb42;
                                    }
                                    double t232 = gm_l10;
                                    double t233 = gm_l11;
                                    double t234 = gm_f_float_rem_24loign_sso7d0d((void *)NULL, cx, NULL, t232, t233);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l12 = t234;
                                    goto gm_lb37;
                                }
gm_lb42:;
                                {
                                    uint8_t t235 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t236 = (uint8_t)(t235 == ((uint8_t)10ULL));
                                    if (!t236) {
                                        goto gm_lb43;
                                    }
                                    {
                                        double t237 = gm_l10;
                                        double t238 = gm_l11;
                                        uint8_t t239 = (t237 < t238);
                                        gm_t6evimt84lndq t240;
                                        memset(&t240, 0, sizeof t240);
                                        GM_ST(uint8_t, ((uint8_t *)&t240 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t240 + 16), t239);
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t240);
                                        goto gm_fdone;
                                    }
                                }
gm_lb43:;
                                {
                                    uint8_t t241 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t242 = (uint8_t)(t241 == ((uint8_t)11ULL));
                                    if (!t242) {
                                        goto gm_lb44;
                                    }
                                    {
                                        double t243 = gm_l10;
                                        double t244 = gm_l11;
                                        uint8_t t245 = (t243 <= t244);
                                        gm_t6evimt84lndq t246;
                                        memset(&t246, 0, sizeof t246);
                                        GM_ST(uint8_t, ((uint8_t *)&t246 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t246 + 16), t245);
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t246);
                                        goto gm_fdone;
                                    }
                                }
gm_lb44:;
                                {
                                    uint8_t t247 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t248 = (uint8_t)(t247 == ((uint8_t)12ULL));
                                    if (!t248) {
                                        goto gm_lb45;
                                    }
                                    {
                                        double t249 = gm_l10;
                                        double t250 = gm_l11;
                                        uint8_t t251 = (t249 > t250);
                                        gm_t6evimt84lndq t252;
                                        memset(&t252, 0, sizeof t252);
                                        GM_ST(uint8_t, ((uint8_t *)&t252 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t252 + 16), t251);
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t252);
                                        goto gm_fdone;
                                    }
                                }
gm_lb45:;
                                {
                                    uint8_t t253 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t254 = (uint8_t)(t253 == ((uint8_t)13ULL));
                                    if (!t254) {
                                        goto gm_lb46;
                                    }
                                    {
                                        double t255 = gm_l10;
                                        double t256 = gm_l11;
                                        uint8_t t257 = (t255 >= t256);
                                        gm_t6evimt84lndq t258;
                                        memset(&t258, 0, sizeof t258);
                                        GM_ST(uint8_t, ((uint8_t *)&t258 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t258 + 16), t257);
                                        memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t258);
                                        goto gm_fdone;
                                    }
                                }
gm_lb46:;
                                {
                                    void * t259 = gm_l0;
                                    gm_tl874t2atnlh3 t260 = gm_l6;
                                    gm_b16_8 t261;
                                    GM_ST(void *, (uint8_t *)&t261, (void *)(gm_sllgvbfukep8p));
                                    GM_ST(uintptr_t, (uint8_t *)&t261 + 8, (uintptr_t)(23));
                                    gm_t39uai1ajk3qv t262;
                                    gm_f_unsupported_2seq49l((void *)&t262, t259, GM_CONV(gm_cseahvg8v7p0vs, t260), t261);
                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t262);
                                    goto gm_fdone;
                                }
gm_lb47:;
                                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 149, 18);
                            }
gm_lb37:;
                            {
                                void * t263 = gm_l0;
                                double t264 = gm_l12;
                                gm_t88rcucg1b7uk t265 = gm_l4;
                                gm_f_round_float_saju9fu((void *)&gm_l32, t263, t264, GM_CONV(gm_csguankko4lmhd, t265));
                            }
                            uint8_t t266 = (uint8_t)!((((uint8_t *)&gm_l32))[0] != 0);
                            if (t266) {
                            } else {
                                gm_t39uai1ajk3qv t267 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l32) + 16));
                                GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t267);
                                goto gm_fdone;
                            }
                            {
                                double t268 = GM_LD(double, (((uint8_t *)&gm_l32) + 16));
                                gm_t6evimt84lndq t269;
                                memset(&t269, 0, sizeof t269);
                                GM_ST(uint8_t, ((uint8_t *)&t269 + 0), ((uint8_t)1ULL));
                                GM_ST(double, ((uint8_t *)&t269 + 16), t268);
                                memset(&gm_l31, 0, sizeof gm_l31);
                                ((uint8_t *)&gm_l31)[0] = 0;
                                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l31 + 16), t269);
                            }
                            goto gm_lb35;
                        }
gm_lb36:;
                        {
                            void * t270 = gm_l0;
                            gm_tl874t2atnlh3 t271 = gm_l6;
                            gm_b16_8 t272;
                            GM_ST(void *, (uint8_t *)&t272, (void *)(gm_sqe4aodms9tfs));
                            GM_ST(uintptr_t, (uint8_t *)&t272 + 8, (uintptr_t)(13));
                            gm_t39uai1ajk3qv t273;
                            gm_f_unsupported_2seq49l((void *)&t273, t270, GM_CONV(gm_cseahvg8v7p0vs, t271), t272);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t273);
                            goto gm_fdone;
                        }
                        gm_l31 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb35:;
                    memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l31), 112);
                    goto gm_lb14;
                }
gm_lb34:;
            }
            {
                {
                    uint8_t t274 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t275 = (uint8_t)(t274 == ((uint8_t)2ULL));
                    if (!t275) {
                        goto gm_lb48;
                    }
                    uint8_t t276 = GM_LD(uint8_t, (((uint8_t *)a2) + 16));
                    gm_l13 = t276;
                    {
                        {
                            uint8_t t277 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                            uint8_t t278 = (uint8_t)(t277 == ((uint8_t)2ULL));
                            if (!t278) {
                                goto gm_lb50;
                            }
                            uint8_t t279 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 16));
                            gm_l14 = t279;
                            {
                                {
                                    uint8_t t280 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t281 = (uint8_t)(t280 == ((uint8_t)7ULL));
                                    if (!t281) {
                                        goto gm_lb52;
                                    }
                                    uint8_t t282 = gm_l13;
                                    if (t282) {
                                        uint8_t t283 = gm_l14;
                                        gm_l35 = t283;
                                    } else {
                                        gm_l35 = ((uint8_t)0);
                                    }
                                    {
                                        uint8_t t284 = gm_l35;
                                        gm_t6evimt84lndq t285;
                                        memset(&t285, 0, sizeof t285);
                                        GM_ST(uint8_t, ((uint8_t *)&t285 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t285 + 16), t284);
                                        memset(&gm_l34, 0, sizeof gm_l34);
                                        ((uint8_t *)&gm_l34)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l34 + 16), t285);
                                    }
                                    goto gm_lb51;
                                }
gm_lb52:;
                                {
                                    uint8_t t286 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t287 = (uint8_t)(t286 == ((uint8_t)8ULL));
                                    if (!t287) {
                                        goto gm_lb53;
                                    }
                                    uint8_t t288 = gm_l13;
                                    if (t288) {
                                        gm_l36 = ((uint8_t)1);
                                    } else {
                                        uint8_t t289 = gm_l14;
                                        gm_l36 = t289;
                                    }
                                    {
                                        uint8_t t290 = gm_l36;
                                        gm_t6evimt84lndq t291;
                                        memset(&t291, 0, sizeof t291);
                                        GM_ST(uint8_t, ((uint8_t *)&t291 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t291 + 16), t290);
                                        memset(&gm_l34, 0, sizeof gm_l34);
                                        ((uint8_t *)&gm_l34)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l34 + 16), t291);
                                    }
                                    goto gm_lb51;
                                }
gm_lb53:;
                                {
                                    uint8_t t292 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
                                    uint8_t t293 = (uint8_t)(t292 == ((uint8_t)9ULL));
                                    if (!t293) {
                                        goto gm_lb54;
                                    }
                                    {
                                        uint8_t t294 = gm_l13;
                                        uint8_t t295 = gm_l14;
                                        uint8_t t296 = (!(t294 == t295));
                                        gm_t6evimt84lndq t297;
                                        memset(&t297, 0, sizeof t297);
                                        GM_ST(uint8_t, ((uint8_t *)&t297 + 0), ((uint8_t)2ULL));
                                        GM_ST(uint8_t, ((uint8_t *)&t297 + 16), t296);
                                        memset(&gm_l34, 0, sizeof gm_l34);
                                        ((uint8_t *)&gm_l34)[0] = 0;
                                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l34 + 16), t297);
                                    }
                                    goto gm_lb51;
                                }
gm_lb54:;
                                {
                                    {
                                        void * t298 = gm_l0;
                                        gm_tl874t2atnlh3 t299 = gm_l6;
                                        gm_b16_8 t300;
                                        GM_ST(void *, (uint8_t *)&t300, (void *)(gm_sbsu8rcurukea));
                                        GM_ST(uintptr_t, (uint8_t *)&t300 + 8, (uintptr_t)(24));
                                        gm_t39uai1ajk3qv t301;
                                        gm_f_unsupported_2seq49l((void *)&t301, t298, GM_CONV(gm_cseahvg8v7p0vs, t299), t300);
                                        GM_ST(uint8_t, (uint8_t *)&gm_l34 + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&gm_l34 + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&gm_l34 + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&gm_l34 + 8, 0);
                                        ((uint8_t *)&gm_l34)[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l34 + 16), t301);
                                    }
                                    goto gm_lb51;
                                }
gm_lb55:;
                                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 165, 13);
                            }
gm_lb51:;
                            memmove(((uint8_t *)&gm_l33), ((uint8_t *)&gm_l34), 112);
                            goto gm_lb49;
                        }
gm_lb50:;
                        {
                            void * t302 = gm_l0;
                            gm_tl874t2atnlh3 t303 = gm_l6;
                            gm_b16_8 t304;
                            GM_ST(void *, (uint8_t *)&t304, (void *)(gm_sqe4aodms9tfs));
                            GM_ST(uintptr_t, (uint8_t *)&t304 + 8, (uintptr_t)(13));
                            gm_t39uai1ajk3qv t305;
                            gm_f_unsupported_2seq49l((void *)&t305, t302, GM_CONV(gm_cseahvg8v7p0vs, t303), t304);
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t305);
                            goto gm_fdone;
                        }
                        gm_l33 = GM_ZERO(gm_ttk92ufj2f6eh);
                    }
gm_lb49:;
                    memmove(((uint8_t *)&gm_l26), ((uint8_t *)&gm_l33), 112);
                    goto gm_lb14;
                }
gm_lb48:;
            }
            {
                {
                    {
                        void * t306 = gm_l0;
                        gm_tl874t2atnlh3 t307 = gm_l6;
                        gm_b16_8 t308;
                        GM_ST(void *, (uint8_t *)&t308, (void *)(gm_s0dggtblbl7jq));
                        GM_ST(uintptr_t, (uint8_t *)&t308 + 8, (uintptr_t)(29));
                        gm_t39uai1ajk3qv t309;
                        gm_f_unsupported_2seq49l((void *)&t309, t306, GM_CONV(gm_cseahvg8v7p0vs, t307), t308);
                        GM_ST(uint8_t, (uint8_t *)&gm_l26 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l26 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l26 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l26 + 8, 0);
                        ((uint8_t *)&gm_l26)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l26 + 16), t309);
                    }
                    goto gm_lb14;
                }
gm_lb56:;
                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 128, 5);
            }
        }
gm_lb14:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l26), 112);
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
inline __attribute__((aligned(4))) void gm_f_unary_19d8qg7(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, void * a3) {
    struct gm_fr_unary_19d8qg7 F;
    void * gm_l0; /* m */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    void * gm_l2; /* x */
    void * gm_l3; /* e */
    void * gm_l5; /* a */
    gm_t88rcucg1b7uk gm_l6; /* lane */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    GM_STACK_CHECK(&F, 989u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_ttk92ufj2f6eh gm_l11;
    gm_tb7u19loo3j87 gm_l12;
    gm_tlcm4lvu3g1a8 gm_l13;
    gm_ttk92ufj2f6eh gm_l14;
    {
        void * t9 = gm_l0;
        void * t10 = gm_l2;
        gm_f_eval_2vbtp1v((void *)&gm_l11, (void *)NULL, cx, NULL, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t11) {
    } else {
        gm_t39uai1ajk3qv t12 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l11) + 16));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t12);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l11) + 16), 48);
    }
    {
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)3ULL));
            if (!t14) {
                goto gm_lb2;
            }
            void * t15 = GM_LD(void *, (((uint8_t *)&F.l4) + 16));
            gm_l5 = t15;
            {
                void * t16 = gm_l0;
                void * t17 = GM_LD(void *, ((uint8_t *)t16));
                void * t18 = (void *)(((uint8_t *)t17) + 8);
                void * t19 = gm_l3;
                gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t19));
                gm_f_vector_parts_crrfopm((void *)&gm_l12, t18, GM_CONV(gm_csguankko4lmhd, t20));
            }
            uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
            if (!t21) gm_trap("unwrap of null", gm_srcue4ionbe9lgh, 74, 17);
            gm_tlcm4lvu3g1a8 t22 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l12));
            gm_l13 = t22;
            gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 8));
            gm_l6 = t23;
            {
                gm_trqfvmjtt4sij t24;
                gm_f_list_0202sdh_2((void *)&t24, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t24;
            }
            void * t25 = gm_l5;
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)t25));
            gm_l8 = t26;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t27 = gm_l9;
                    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t29 = (t27 < t28);
                    if (!t29) {
                        goto gm_lb3;
                    }
                    {
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t32 = gm_l9;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l10), (((uint8_t *)t30) + (uintptr_t)t32 * 48), 48);
                                }
                                {
                                    void * t33 = (void *)((uint8_t *)&F.l7);
                                    void * t34 = gm_l0;
                                    gm_t9qkh0rsooc8d t35 = gm_l1;
                                    gm_t88rcucg1b7uk t36 = gm_l6;
                                    void * t37 = gm_l3;
                                    gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t37) + 72));
                                    gm_t6evimt84lndq t39 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    gm_f_unary_value_vi7cs6u((void *)&gm_l14, (void *)NULL, cx, NULL, t34, t35, &t39, t36, t38);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t40 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                                    if (t40) {
                                    } else {
                                        gm_t39uai1ajk3qv t41 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l14) + 16));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t41);
                                        goto gm_fdone;
                                    }
                                    gm_b0_1 t42 = gm_f_push_0pgacsj_2((void *)NULL, cx, NULL, t33, &(*(gm_t6evimt84lndq *)(((uint8_t *)&gm_l14) + 16)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 76, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t43 = gm_l9;
                    uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t44;
                }
            }
gm_lb3:;
            {
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                gm_tnpifv20irnph t46;
                GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t45);
                void * t47 = gm_f_new_lcff781((void *)NULL, cx, NULL, t46, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ktbnd3fuoao)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6evimt84lndq t48;
                memset(&t48, 0, sizeof t48);
                GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)3ULL));
                GM_ST(void *, ((uint8_t *)&t48 + 16), t47);
                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t48);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t49 = gm_l0;
        gm_t9qkh0rsooc8d t50 = gm_l1;
        void * t51 = gm_l2;
        gm_t88rcucg1b7uk t52 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t51));
        void * t53 = gm_l3;
        gm_tl874t2atnlh3 t54 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t53) + 72));
        gm_t6evimt84lndq t55 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
        gm_f_unary_value_vi7cs6u((void *)&(*(gm_ttk92ufj2f6eh *)gm_out), (void *)NULL, cx, NULL, t49, t50, &t55, t52, t54);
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
inline __attribute__((aligned(4))) void gm_f_unary_19d8qg7_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, void * a2, void * a3) {
    struct gm_fr_unary_19d8qg7 F;
    void * gm_l0; /* m */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    void * gm_l2; /* x */
    void * gm_l3; /* e */
    void * gm_l5; /* a */
    gm_t88rcucg1b7uk gm_l6; /* lane */
    gm_b16_8 gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    GM_STACK_CHECK(&F, 989u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_ttk92ufj2f6eh gm_l11;
    gm_tb7u19loo3j87 gm_l12;
    gm_tlcm4lvu3g1a8 gm_l13;
    gm_ttk92ufj2f6eh gm_l14;
    {
        void * t9 = gm_l0;
        void * t10 = gm_l2;
        gm_f_eval_2vbtp1v_sso7d0d((void *)&gm_l11, (void *)NULL, cx, NULL, t9, t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    uint8_t t11 = (uint8_t)!((((uint8_t *)&gm_l11))[0] != 0);
    if (t11) {
    } else {
        gm_t39uai1ajk3qv t12 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l11) + 16));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t12);
        goto gm_fdone;
    }
    {
        memmove(((uint8_t *)&F.l4), (((uint8_t *)&gm_l11) + 16), 48);
    }
    {
        {
            uint8_t t13 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
            uint8_t t14 = (uint8_t)(t13 == ((uint8_t)3ULL));
            if (!t14) {
                goto gm_lb2;
            }
            void * t15 = GM_LD(void *, (((uint8_t *)&F.l4) + 16));
            gm_l5 = t15;
            {
                void * t16 = gm_l0;
                void * t17 = GM_LD(void *, ((uint8_t *)t16));
                void * t18 = (void *)(((uint8_t *)t17) + 8);
                void * t19 = gm_l3;
                gm_t88rcucg1b7uk t20 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t19));
                gm_f_vector_parts_crrfopm((void *)&gm_l12, t18, GM_CONV(gm_csguankko4lmhd, t20));
            }
            uint8_t t21 = (uint8_t)((((uint8_t *)&gm_l12))[16] != 0);
            if (!t21) gm_trap("unwrap of null", gm_srcue4ionbe9lgh, 74, 17);
            gm_tlcm4lvu3g1a8 t22 = GM_LD(gm_tlcm4lvu3g1a8, ((uint8_t *)&gm_l12));
            gm_l13 = t22;
            gm_t88rcucg1b7uk t23 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l13) + 8));
            gm_l6 = t23;
            {
                gm_trqfvmjtt4sij t24;
                gm_f_list_0202sdh_2_sso7d0d((void *)&t24, (void *)NULL, cx, NULL);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                F.l7 = t24;
            }
            void * t25 = gm_l5;
            gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)t25));
            gm_l8 = t26;
            gm_l9 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t27 = gm_l9;
                    uint64_t t28 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                    uint8_t t29 = (t27 < t28);
                    if (!t29) {
                        goto gm_lb3;
                    }
                    {
                        void * t30 = GM_LD(void *, ((uint8_t *)&gm_l8));
                        uint64_t t31 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                        uint64_t t32 = gm_l9;
                        {
                            {
                                {
                                    memmove(((uint8_t *)&F.l10), (((uint8_t *)t30) + (uintptr_t)t32 * 48), 48);
                                }
                                {
                                    void * t33 = (void *)((uint8_t *)&F.l7);
                                    void * t34 = gm_l0;
                                    gm_t9qkh0rsooc8d t35 = gm_l1;
                                    gm_t88rcucg1b7uk t36 = gm_l6;
                                    void * t37 = gm_l3;
                                    gm_tl874t2atnlh3 t38 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t37) + 72));
                                    gm_t6evimt84lndq t39 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l10));
                                    gm_f_unary_value_vi7cs6u_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t34, t35, &t39, t36, t38);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    uint8_t t40 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                                    if (t40) {
                                    } else {
                                        gm_t39uai1ajk3qv t41 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l14) + 16));
                                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t41);
                                        goto gm_fdone;
                                    }
                                    gm_b0_1 t42 = gm_f_push_0pgacsj_2_sso7d0d((void *)NULL, cx, NULL, t33, &(*(gm_t6evimt84lndq *)(((uint8_t *)&gm_l14) + 16)));
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 76, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t43 = gm_l9;
                    uint64_t t44 = (uint64_t)((uint64_t)t43 + (uint64_t)((uint64_t)1ULL));
                    gm_l9 = t44;
                }
            }
gm_lb3:;
            {
                gm_b16_8 t45 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                gm_tnpifv20irnph t46;
                GM_ST(gm_b16_8, ((uint8_t *)&t46 + 0), t45);
                void * t47 = gm_f_new_lcff781_sso7d0d((void *)NULL, cx, NULL, t46, &(*(gm_tb40qn7hk0tl9 *)((uint8_t *)gm_ktbnd3fuoao)));
                if (gm_unw.kind) {
                    goto gm_lad;
                }
                gm_t6evimt84lndq t48;
                memset(&t48, 0, sizeof t48);
                GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)3ULL));
                GM_ST(void *, ((uint8_t *)&t48 + 16), t47);
                memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t48);
                goto gm_fdone;
            }
        }
gm_lb2:;
    }
gm_lb1:;
    {
        void * t49 = gm_l0;
        gm_t9qkh0rsooc8d t50 = gm_l1;
        void * t51 = gm_l2;
        gm_t88rcucg1b7uk t52 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t51));
        void * t53 = gm_l3;
        gm_tl874t2atnlh3 t54 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t53) + 72));
        gm_t6evimt84lndq t55 = GM_LD(gm_t6evimt84lndq, ((uint8_t *)&F.l4));
        gm_f_unary_value_vi7cs6u_sso7d0d((void *)&(*(gm_ttk92ufj2f6eh *)gm_out), (void *)NULL, cx, NULL, t49, t50, &t55, t52, t54);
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
__attribute__((aligned(4))) void gm_f_unary_value_vi7cs6u(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_unary_value_vi7cs6u F;
    void * gm_l0; /* m */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    gm_t88rcucg1b7uk gm_l3; /* xt */
    gm_tl874t2atnlh3 gm_l4; /* span */
    uint8_t gm_l5; /* b */
    unsigned __int128 gm_l6; /* bits */
    double gm_l7; /* f */
    unsigned __int128 gm_l8; /* bits */
    GM_STACK_CHECK(&F, 2032u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_ttk92ufj2f6eh gm_l9;
    gm_ttk92ufj2f6eh gm_l10;
    gm_ttk92ufj2f6eh gm_l11;
    gm_ttk92ufj2f6eh gm_l12;
    gm_ttovhfee8mf28 gm_l13;
    gm_t8carr7mku484 gm_l14;
    gm_t8carr7mku484 gm_l15;
    {
        {
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)2ULL));
            if (!t15) {
                goto gm_lb2;
            }
            {
                {
                    uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t17 = (uint8_t)(t16 == ((uint8_t)2ULL));
                    if (!t17) {
                        goto gm_lb4;
                    }
                    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a2) + 16));
                    gm_l5 = t18;
                    {
                        uint8_t t19 = gm_l5;
                        uint8_t t20 = (uint8_t)!t19;
                        gm_t6evimt84lndq t21;
                        memset(&t21, 0, sizeof t21);
                        GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)2ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t21 + 16), t20);
                        memset(&gm_l10, 0, sizeof gm_l10);
                        ((uint8_t *)&gm_l10)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l10 + 16), t21);
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    void * t22 = gm_l0;
                    gm_tl874t2atnlh3 t23 = gm_l4;
                    gm_b16_8 t24;
                    GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sqe4aodms9tfs));
                    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(13));
                    gm_t39uai1ajk3qv t25;
                    gm_f_unsupported_2seq49l((void *)&t25, t22, GM_CONV(gm_cseahvg8v7p0vs, t23), t24);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t25);
                    goto gm_fdone;
                }
                gm_l10 = GM_ZERO(gm_ttk92ufj2f6eh);
            }
gm_lb3:;
            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l10), 112);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)1ULL));
            if (!t27) {
                goto gm_lb5;
            }
            {
                {
                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
                    if (!t29) {
                        goto gm_lb7;
                    }
                    unsigned __int128 t30 = GM_LD(unsigned __int128, (((uint8_t *)a2) + 16));
                    gm_l6 = t30;
                    {
                        void * t31 = gm_l0;
                        unsigned __int128 t32 = gm_l6;
                        unsigned __int128 t33 = (unsigned __int128)~t32;
                        gm_t88rcucg1b7uk t34 = gm_l3;
                        unsigned __int128 t35 = gm_f_wrap_bt8r149(t31, t33, GM_CONV(gm_csguankko4lmhd, t34));
                        gm_t6evimt84lndq t36;
                        GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t36 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t36 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t36 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)0ULL));
                        GM_ST(unsigned __int128, ((uint8_t *)&t36 + 16), t35);
                        memset(&gm_l11, 0, sizeof gm_l11);
                        ((uint8_t *)&gm_l11)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l11 + 16), t36);
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    void * t37 = gm_l0;
                    gm_tl874t2atnlh3 t38 = gm_l4;
                    gm_b16_8 t39;
                    GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sqe4aodms9tfs));
                    GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(13));
                    gm_t39uai1ajk3qv t40;
                    gm_f_unsupported_2seq49l((void *)&t40, t37, GM_CONV(gm_cseahvg8v7p0vs, t38), t39);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t40);
                    goto gm_fdone;
                }
                gm_l11 = GM_ZERO(gm_ttk92ufj2f6eh);
            }
gm_lb6:;
            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l11), 112);
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)0ULL));
            if (!t42) {
                goto gm_lb8;
            }
            {
                {
                    uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t44 = (uint8_t)(t43 == ((uint8_t)1ULL));
                    if (!t44) {
                        goto gm_lb10;
                    }
                    double t45 = GM_LD(double, (((uint8_t *)a2) + 16));
                    gm_l7 = t45;
                    {
                        double t46 = gm_l7;
                        double t47 = -t46;
                        gm_t6evimt84lndq t48;
                        memset(&t48, 0, sizeof t48);
                        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)1ULL));
                        GM_ST(double, ((uint8_t *)&t48 + 16), t47);
                        memset(&gm_l12, 0, sizeof gm_l12);
                        ((uint8_t *)&gm_l12)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l12 + 16), t48);
                    }
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)0ULL));
                    if (!t50) {
                        goto gm_lb11;
                    }
                    unsigned __int128 t51 = GM_LD(unsigned __int128, (((uint8_t *)a2) + 16));
                    gm_l8 = t51;
                    void * t52 = gm_l0;
                    gm_t88rcucg1b7uk t53 = gm_l3;
                    gm_ttovhfee8mf28 t54 = gm_f_int_info_2r9qb5n(t52, GM_CONV(gm_csguankko4lmhd, t53));
                    gm_l13 = t54;
                    uint32_t t55 = GM_LD(uint32_t, (((uint8_t *)&gm_l13) + 4));
                    uint8_t t56 = (t55 <= ((uint32_t)63ULL));
                    if (t56) {
                        {
                            void * t57 = gm_l0;
                            void * t58 = gm_l0;
                            unsigned __int128 t59 = gm_l8;
                            gm_t88rcucg1b7uk t60 = gm_l3;
                            __int128 t61 = gm_f_int_value_6hmh8tj(t58, t59, GM_CONV(gm_csguankko4lmhd, t60));
                            if (t61 == ((__int128)(((unsigned __int128)9223372036854775808u << 64) | 0u))) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 95, 72);
                            __int128 t62 = (__int128)((unsigned __int128)0 - (unsigned __int128)t61);
                            gm_t88rcucg1b7uk t63 = gm_l3;
                            gm_b16_8 t64;
                            GM_ST(void *, (uint8_t *)&t64, (void *)(gm_skolmnfc0ccbd));
                            GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(1));
                            gm_tl874t2atnlh3 t65 = gm_l4;
                            gm_t9qkh0rsooc8d t66;
                            GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)0ULL));
                            gm_f_fit_small_7o94i8v((void *)&gm_l14, (void *)NULL, cx, NULL, t57, t62, t66, t63, t64, t65);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t67 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                        if (t67) {
                        } else {
                            gm_t39uai1ajk3qv t68 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l14) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t68);
                            goto gm_fdone;
                        }
                        {
                            unsigned __int128 t69 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l14) + 16));
                            gm_t6evimt84lndq t70;
                            GM_ST(uint8_t, (uint8_t *)&t70 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t70 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t70 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t70 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t70 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t70 + 16), t69);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t70);
                            goto gm_fdone;
                        }
                    }
                    {
                        void * t71 = gm_l0;
                        void * t72 = gm_l0;
                        unsigned __int128 t73 = gm_l8;
                        gm_t88rcucg1b7uk t74 = gm_l3;
                        gm_tbil905j7kv47 t75;
                        gm_f_big_of_1cq0qao((void *)&t75, (void *)NULL, cx, NULL, t72, t73, t74);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tbil905j7kv47 t76;
                        gm_f_neg_agd5c5k((void *)&t76, (void *)NULL, cx, NULL, &t75);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t77 = gm_l3;
                        gm_b16_8 t78;
                        GM_ST(void *, (uint8_t *)&t78, (void *)(gm_skolmnfc0ccbd));
                        GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(1));
                        gm_tl874t2atnlh3 t79 = gm_l4;
                        gm_t9qkh0rsooc8d t80;
                        GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)0ULL));
                        gm_f_fit_8hvi4bv((void *)&gm_l15, (void *)NULL, cx, NULL, t71, &t76, t80, t77, t78, t79);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t81 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                    if (t81) {
                    } else {
                        gm_t39uai1ajk3qv t82 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l15) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t82);
                        goto gm_fdone;
                    }
                    {
                        unsigned __int128 t83 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l15) + 16));
                        gm_t6evimt84lndq t84;
                        GM_ST(uint8_t, (uint8_t *)&t84 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t84 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t84 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t84 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t84 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t84 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)0ULL));
                        GM_ST(unsigned __int128, ((uint8_t *)&t84 + 16), t83);
                        memset(&gm_l12, 0, sizeof gm_l12);
                        ((uint8_t *)&gm_l12)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l12 + 16), t84);
                    }
                    goto gm_lb9;
                }
gm_lb11:;
                {
                    {
                        void * t85 = gm_l0;
                        gm_tl874t2atnlh3 t86 = gm_l4;
                        gm_b16_8 t87;
                        GM_ST(void *, (uint8_t *)&t87, (void *)(gm_sqe4aodms9tfs));
                        GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(13));
                        gm_t39uai1ajk3qv t88;
                        gm_f_unsupported_2seq49l((void *)&t88, t85, GM_CONV(gm_cseahvg8v7p0vs, t86), t87);
                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l12 + 8, 0);
                        ((uint8_t *)&gm_l12)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l12 + 16), t88);
                    }
                    goto gm_lb9;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 92, 13);
            }
gm_lb9:;
            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l12), 112);
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 83, 111);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l9), 112);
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
__attribute__((aligned(4))) void gm_f_unary_value_vi7cs6u_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t9qkh0rsooc8d a1, const void * a2, gm_t88rcucg1b7uk a3, gm_tl874t2atnlh3 a4) {
    struct gm_fr_unary_value_vi7cs6u F;
    void * gm_l0; /* m */
    gm_t9qkh0rsooc8d gm_l1; /* op */
    gm_t88rcucg1b7uk gm_l3; /* xt */
    gm_tl874t2atnlh3 gm_l4; /* span */
    uint8_t gm_l5; /* b */
    unsigned __int128 gm_l6; /* bits */
    double gm_l7; /* f */
    unsigned __int128 gm_l8; /* bits */
    GM_STACK_CHECK(&F, 2032u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l3 = a3;
    gm_l4 = a4;
    gm_ttk92ufj2f6eh gm_l9;
    gm_ttk92ufj2f6eh gm_l10;
    gm_ttk92ufj2f6eh gm_l11;
    gm_ttk92ufj2f6eh gm_l12;
    gm_ttovhfee8mf28 gm_l13;
    gm_t8carr7mku484 gm_l14;
    gm_t8carr7mku484 gm_l15;
    {
        {
            uint8_t t14 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t15 = (uint8_t)(t14 == ((uint8_t)2ULL));
            if (!t15) {
                goto gm_lb2;
            }
            {
                {
                    uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t17 = (uint8_t)(t16 == ((uint8_t)2ULL));
                    if (!t17) {
                        goto gm_lb4;
                    }
                    uint8_t t18 = GM_LD(uint8_t, (((uint8_t *)a2) + 16));
                    gm_l5 = t18;
                    {
                        uint8_t t19 = gm_l5;
                        uint8_t t20 = (uint8_t)!t19;
                        gm_t6evimt84lndq t21;
                        memset(&t21, 0, sizeof t21);
                        GM_ST(uint8_t, ((uint8_t *)&t21 + 0), ((uint8_t)2ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t21 + 16), t20);
                        memset(&gm_l10, 0, sizeof gm_l10);
                        ((uint8_t *)&gm_l10)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l10 + 16), t21);
                    }
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    void * t22 = gm_l0;
                    gm_tl874t2atnlh3 t23 = gm_l4;
                    gm_b16_8 t24;
                    GM_ST(void *, (uint8_t *)&t24, (void *)(gm_sqe4aodms9tfs));
                    GM_ST(uintptr_t, (uint8_t *)&t24 + 8, (uintptr_t)(13));
                    gm_t39uai1ajk3qv t25;
                    gm_f_unsupported_2seq49l((void *)&t25, t22, GM_CONV(gm_cseahvg8v7p0vs, t23), t24);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t25);
                    goto gm_fdone;
                }
                gm_l10 = GM_ZERO(gm_ttk92ufj2f6eh);
            }
gm_lb3:;
            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l10), 112);
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t26 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t27 = (uint8_t)(t26 == ((uint8_t)1ULL));
            if (!t27) {
                goto gm_lb5;
            }
            {
                {
                    uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t29 = (uint8_t)(t28 == ((uint8_t)0ULL));
                    if (!t29) {
                        goto gm_lb7;
                    }
                    unsigned __int128 t30 = GM_LD(unsigned __int128, (((uint8_t *)a2) + 16));
                    gm_l6 = t30;
                    {
                        void * t31 = gm_l0;
                        unsigned __int128 t32 = gm_l6;
                        unsigned __int128 t33 = (unsigned __int128)~t32;
                        gm_t88rcucg1b7uk t34 = gm_l3;
                        unsigned __int128 t35 = gm_f_wrap_bt8r149(t31, t33, GM_CONV(gm_csguankko4lmhd, t34));
                        gm_t6evimt84lndq t36;
                        GM_ST(uint8_t, (uint8_t *)&t36 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t36 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t36 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t36 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t36 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t36 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t36 + 0), ((uint8_t)0ULL));
                        GM_ST(unsigned __int128, ((uint8_t *)&t36 + 16), t35);
                        memset(&gm_l11, 0, sizeof gm_l11);
                        ((uint8_t *)&gm_l11)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l11 + 16), t36);
                    }
                    goto gm_lb6;
                }
gm_lb7:;
                {
                    void * t37 = gm_l0;
                    gm_tl874t2atnlh3 t38 = gm_l4;
                    gm_b16_8 t39;
                    GM_ST(void *, (uint8_t *)&t39, (void *)(gm_sqe4aodms9tfs));
                    GM_ST(uintptr_t, (uint8_t *)&t39 + 8, (uintptr_t)(13));
                    gm_t39uai1ajk3qv t40;
                    gm_f_unsupported_2seq49l((void *)&t40, t37, GM_CONV(gm_cseahvg8v7p0vs, t38), t39);
                    GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                    GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                    GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                    GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                    ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                    GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t40);
                    goto gm_fdone;
                }
                gm_l11 = GM_ZERO(gm_ttk92ufj2f6eh);
            }
gm_lb6:;
            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l11), 112);
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&gm_l1) + 0));
            uint8_t t42 = (uint8_t)(t41 == ((uint8_t)0ULL));
            if (!t42) {
                goto gm_lb8;
            }
            {
                {
                    uint8_t t43 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t44 = (uint8_t)(t43 == ((uint8_t)1ULL));
                    if (!t44) {
                        goto gm_lb10;
                    }
                    double t45 = GM_LD(double, (((uint8_t *)a2) + 16));
                    gm_l7 = t45;
                    {
                        double t46 = gm_l7;
                        double t47 = -t46;
                        gm_t6evimt84lndq t48;
                        memset(&t48, 0, sizeof t48);
                        GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)1ULL));
                        GM_ST(double, ((uint8_t *)&t48 + 16), t47);
                        memset(&gm_l12, 0, sizeof gm_l12);
                        ((uint8_t *)&gm_l12)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l12 + 16), t48);
                    }
                    goto gm_lb9;
                }
gm_lb10:;
                {
                    uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)a2) + 0));
                    uint8_t t50 = (uint8_t)(t49 == ((uint8_t)0ULL));
                    if (!t50) {
                        goto gm_lb11;
                    }
                    unsigned __int128 t51 = GM_LD(unsigned __int128, (((uint8_t *)a2) + 16));
                    gm_l8 = t51;
                    void * t52 = gm_l0;
                    gm_t88rcucg1b7uk t53 = gm_l3;
                    gm_ttovhfee8mf28 t54 = gm_f_int_info_2r9qb5n(t52, GM_CONV(gm_csguankko4lmhd, t53));
                    gm_l13 = t54;
                    uint32_t t55 = GM_LD(uint32_t, (((uint8_t *)&gm_l13) + 4));
                    uint8_t t56 = (t55 <= ((uint32_t)63ULL));
                    if (t56) {
                        {
                            void * t57 = gm_l0;
                            void * t58 = gm_l0;
                            unsigned __int128 t59 = gm_l8;
                            gm_t88rcucg1b7uk t60 = gm_l3;
                            __int128 t61 = gm_f_int_value_6hmh8tj(t58, t59, GM_CONV(gm_csguankko4lmhd, t60));
                            if (t61 == ((__int128)(((unsigned __int128)9223372036854775808u << 64) | 0u))) gm_trap("integer overflow in `-`", gm_srcue4ionbe9lgh, 95, 72);
                            __int128 t62 = (__int128)((unsigned __int128)0 - (unsigned __int128)t61);
                            gm_t88rcucg1b7uk t63 = gm_l3;
                            gm_b16_8 t64;
                            GM_ST(void *, (uint8_t *)&t64, (void *)(gm_skolmnfc0ccbd));
                            GM_ST(uintptr_t, (uint8_t *)&t64 + 8, (uintptr_t)(1));
                            gm_tl874t2atnlh3 t65 = gm_l4;
                            gm_t9qkh0rsooc8d t66;
                            GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)0ULL));
                            gm_f_fit_small_7o94i8v_sso7d0d((void *)&gm_l14, (void *)NULL, cx, NULL, t57, t62, t66, t63, t64, t65);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        uint8_t t67 = (uint8_t)!((((uint8_t *)&gm_l14))[0] != 0);
                        if (t67) {
                        } else {
                            gm_t39uai1ajk3qv t68 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l14) + 16));
                            GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                            GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t68);
                            goto gm_fdone;
                        }
                        {
                            unsigned __int128 t69 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l14) + 16));
                            gm_t6evimt84lndq t70;
                            GM_ST(uint8_t, (uint8_t *)&t70 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t70 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t70 + 4, 0);
                            GM_ST(uint64_t, (uint8_t *)&t70 + 8, 0);
                            GM_ST(uint64_t, (uint8_t *)&t70 + 32, 0);
                            GM_ST(uint64_t, (uint8_t *)&t70 + 40, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t70 + 0), ((uint8_t)0ULL));
                            GM_ST(unsigned __int128, ((uint8_t *)&t70 + 16), t69);
                            memset(&(*(gm_ttk92ufj2f6eh *)gm_out), 0, sizeof (*(gm_ttk92ufj2f6eh *)gm_out));
                            ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 0;
                            GM_ST(gm_t6evimt84lndq, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t70);
                            goto gm_fdone;
                        }
                    }
                    {
                        void * t71 = gm_l0;
                        void * t72 = gm_l0;
                        unsigned __int128 t73 = gm_l8;
                        gm_t88rcucg1b7uk t74 = gm_l3;
                        gm_tbil905j7kv47 t75;
                        gm_f_big_of_1cq0qao_sso7d0d((void *)&t75, (void *)NULL, cx, NULL, t72, t73, t74);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tbil905j7kv47 t76;
                        gm_f_neg_agd5c5k_sso7d0d((void *)&t76, (void *)NULL, cx, NULL, &t75);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_t88rcucg1b7uk t77 = gm_l3;
                        gm_b16_8 t78;
                        GM_ST(void *, (uint8_t *)&t78, (void *)(gm_skolmnfc0ccbd));
                        GM_ST(uintptr_t, (uint8_t *)&t78 + 8, (uintptr_t)(1));
                        gm_tl874t2atnlh3 t79 = gm_l4;
                        gm_t9qkh0rsooc8d t80;
                        GM_ST(uint8_t, ((uint8_t *)&t80 + 0), ((uint8_t)0ULL));
                        gm_f_fit_8hvi4bv_sso7d0d((void *)&gm_l15, (void *)NULL, cx, NULL, t71, &t76, t80, t77, t78, t79);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t81 = (uint8_t)!((((uint8_t *)&gm_l15))[0] != 0);
                    if (t81) {
                    } else {
                        gm_t39uai1ajk3qv t82 = GM_LD(gm_t39uai1ajk3qv, (((uint8_t *)&gm_l15) + 16));
                        GM_ST(uint8_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 8, 0);
                        ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out))[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&(*(gm_ttk92ufj2f6eh *)gm_out) + 16), t82);
                        goto gm_fdone;
                    }
                    {
                        unsigned __int128 t83 = GM_LD(unsigned __int128, (((uint8_t *)&gm_l15) + 16));
                        gm_t6evimt84lndq t84;
                        GM_ST(uint8_t, (uint8_t *)&t84 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t84 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t84 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&t84 + 8, 0);
                        GM_ST(uint64_t, (uint8_t *)&t84 + 32, 0);
                        GM_ST(uint64_t, (uint8_t *)&t84 + 40, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t84 + 0), ((uint8_t)0ULL));
                        GM_ST(unsigned __int128, ((uint8_t *)&t84 + 16), t83);
                        memset(&gm_l12, 0, sizeof gm_l12);
                        ((uint8_t *)&gm_l12)[0] = 0;
                        GM_ST(gm_t6evimt84lndq, ((uint8_t *)&gm_l12 + 16), t84);
                    }
                    goto gm_lb9;
                }
gm_lb11:;
                {
                    {
                        void * t85 = gm_l0;
                        gm_tl874t2atnlh3 t86 = gm_l4;
                        gm_b16_8 t87;
                        GM_ST(void *, (uint8_t *)&t87, (void *)(gm_sqe4aodms9tfs));
                        GM_ST(uintptr_t, (uint8_t *)&t87 + 8, (uintptr_t)(13));
                        gm_t39uai1ajk3qv t88;
                        gm_f_unsupported_2seq49l((void *)&t88, t85, GM_CONV(gm_cseahvg8v7p0vs, t86), t87);
                        GM_ST(uint8_t, (uint8_t *)&gm_l12 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l12 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l12 + 4, 0);
                        GM_ST(uint64_t, (uint8_t *)&gm_l12 + 8, 0);
                        ((uint8_t *)&gm_l12)[0] = 1;
                        GM_ST(gm_t39uai1ajk3qv, ((uint8_t *)&gm_l12 + 16), t88);
                    }
                    goto gm_lb9;
                }
gm_lb12:;
                gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 92, 13);
            }
gm_lb9:;
            memmove(((uint8_t *)&gm_l9), ((uint8_t *)&gm_l12), 112);
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_srcue4ionbe9lgh, 83, 111);
    }
gm_lb1:;
    memmove(gm_out, ((uint8_t *)&gm_l9), 112);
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
extern __attribute__((aligned(4))) unsigned __int128 gm_f_wrap_bt8r149(void * a0, unsigned __int128 a1, gm_csguankko4lmhd a2);
