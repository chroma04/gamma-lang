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
/* Leaves the `n` bytes at `p` as they are, but defined to the C compiler, which must take them
 * to have been written: reading memory that was never assigned has no meaning in C. */
#define GM_UNSPECIFIED(p, n) __asm__("" : "=m"(*(uint8_t(*)[n])(p)))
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
typedef struct { uint64_t f0; void * f1; } gm_t22qobfhrnoif;
typedef struct { void * f0; void * f1; } gm_t3mf58gv9kf3n;
typedef struct { uint64_t f0; } gm_t4ce0jd3tdro4;
typedef struct { uint32_t f0; } gm_t88rcucg1b7uk;
typedef struct { uint8_t f0; } gm_t9qkh0rsooc8d;
typedef struct { uint64_t f0; uint8_t f1; uint8_t pe[7]; } gm_tf5srh4mp4b3i;
typedef struct { uint8_t f0; uint8_t p1[1]; uint16_t f1; } gm_tjcj4j2gbh6c8;
typedef struct { uint32_t f0; uint32_t f1; uint32_t f2; } gm_tl874t2atnlh3;
typedef struct { uint32_t f0; uint8_t p1[4]; void * f1; } gm_ttggq7ng4kp3p;
_Static_assert(sizeof(gm_csguankko4lmhd) == 4 && _Alignof(gm_csguankko4lmhd) == 4 && offsetof(gm_csguankko4lmhd, f0) == 0, "layout of `Mutex`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; gm_t9qkh0rsooc8d f2; uint8_t p3[3]; gm_tf5srh4mp4b3i f3; } gm_t0mglksrkfa5e;
_Static_assert(sizeof(gm_t22qobfhrnoif) == 16 && _Alignof(gm_t22qobfhrnoif) == 8 && offsetof(gm_t22qobfhrnoif, f0) == 0 && offsetof(gm_t22qobfhrnoif, f1) == 8, "layout of `(usize, ^Pat)`");
_Static_assert(sizeof(gm_t3mf58gv9kf3n) == 16 && _Alignof(gm_t3mf58gv9kf3n) == 8 && offsetof(gm_t3mf58gv9kf3n, f0) == 0 && offsetof(gm_t3mf58gv9kf3n, f1) == 8, "layout of `Allocator`");
_Static_assert(sizeof(gm_t4ce0jd3tdro4) == 8 && _Alignof(gm_t4ce0jd3tdro4) == 8 && offsetof(gm_t4ce0jd3tdro4, f0) == 0, "layout of `Instant`");
typedef struct { gm_b16_8 f0; gm_b16_8 f1; } gm_t6j6smj7qoctu;
_Static_assert(sizeof(gm_t88rcucg1b7uk) == 4 && _Alignof(gm_t88rcucg1b7uk) == 4 && offsetof(gm_t88rcucg1b7uk, f0) == 0, "layout of `(u32,)`");
_Static_assert(sizeof(gm_t9qkh0rsooc8d) == 1 && _Alignof(gm_t9qkh0rsooc8d) == 1 && offsetof(gm_t9qkh0rsooc8d, f0) == 0, "layout of `SeekFrom`");
typedef struct { uint8_t f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; } gm_tbngattl1fo51;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tcmkompbl09il;
typedef struct { gm_t9qkh0rsooc8d f0; uint8_t p1[3]; gm_t88rcucg1b7uk f1; gm_t88rcucg1b7uk f2; } gm_tcmtrmhj7ak4u;
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t pe[4]; } gm_tep2drsl9408b;
_Static_assert(sizeof(gm_tf5srh4mp4b3i) == 16 && _Alignof(gm_tf5srh4mp4b3i) == 8 && offsetof(gm_tf5srh4mp4b3i, f0) == 0 && offsetof(gm_tf5srh4mp4b3i, f1) == 8, "layout of `?usize`");
typedef struct { gm_t88rcucg1b7uk f0; gm_t88rcucg1b7uk f1; } gm_tgglga8ro3isc;
typedef struct { gm_b16_8 f0; uint8_t f1; uint8_t pe[7]; } gm_th2lqbo77pvsc;
typedef struct { uint32_t f0; uint8_t p1[4]; gm_b16_8 f1; } gm_tiilmfd16v3fc;
_Static_assert(sizeof(gm_tjcj4j2gbh6c8) == 4 && _Alignof(gm_tjcj4j2gbh6c8) == 2 && offsetof(gm_tjcj4j2gbh6c8, f0) == 0 && offsetof(gm_tjcj4j2gbh6c8, f1) == 2, "layout of `(signed: bool, bits: u16)`");
_Static_assert(sizeof(gm_tl874t2atnlh3) == 12 && _Alignof(gm_tl874t2atnlh3) == 4 && offsetof(gm_tl874t2atnlh3, f0) == 0 && offsetof(gm_tl874t2atnlh3, f1) == 4 && offsetof(gm_tl874t2atnlh3, f2) == 8, "layout of `Span`");
typedef struct { uint32_t f0; gm_t88rcucg1b7uk f1; gm_b16_8 f2; } gm_tlv5gb1b0f4cq;
typedef struct { uint8_t f0; uint8_t p1[3]; union { gm_t88rcucg1b7uk v0; } f1; } gm_tnnjeerolos0a;
typedef struct { gm_b16_8 f0; } gm_tnpifv20irnph;
typedef struct { gm_tl874t2atnlh3 f0; uint8_t f1; uint8_t pe[3]; } gm_toceffb697p0u;
typedef struct { gm_b16_8 f0; uint64_t f1; gm_t3mf58gv9kf3n f2; } gm_trqfvmjtt4sij;
_Static_assert(sizeof(gm_ttggq7ng4kp3p) == 16 && _Alignof(gm_ttggq7ng4kp3p) == 8 && offsetof(gm_ttggq7ng4kp3p, f0) == 0 && offsetof(gm_ttggq7ng4kp3p, f1) == 8, "layout of `(index: u32, payload: ?^Value)`");
_Static_assert(sizeof(gm_t0mglksrkfa5e) == 40 && _Alignof(gm_t0mglksrkfa5e) == 8 && offsetof(gm_t0mglksrkfa5e, f0) == 0 && offsetof(gm_t0mglksrkfa5e, f1) == 16 && offsetof(gm_t0mglksrkfa5e, f2) == 20 && offsetof(gm_t0mglksrkfa5e, f3) == 24, "layout of `FieldDef`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tcmkompbl09il v0; gm_tiilmfd16v3fc v1; gm_b16_8 v2; } f1; } gm_t428ue2u3hf5g;
_Static_assert(sizeof(gm_t6j6smj7qoctu) == 32 && _Alignof(gm_t6j6smj7qoctu) == 8 && offsetof(gm_t6j6smj7qoctu, f0) == 0 && offsetof(gm_t6j6smj7qoctu, f1) == 16, "layout of `(string, string)`");
typedef struct { uint64_t f0; gm_t88rcucg1b7uk f1; gm_tnnjeerolos0a f2; uint8_t pe[4]; } gm_t8nckeqfenl8a;
typedef struct { uint64_t f0; gm_t0mglksrkfa5e f1; } gm_t8ta482bl6be0;
typedef struct { uint8_t f0; uint8_t p1[7]; gm_trqfvmjtt4sij f1; } gm_tbci5ospk5nnn;
_Static_assert(sizeof(gm_tbngattl1fo51) == 8 && _Alignof(gm_tbngattl1fo51) == 4 && offsetof(gm_tbngattl1fo51, f0) == 0 && offsetof(gm_tbngattl1fo51, f1) == 4, "layout of `(is_const: bool, pointee: Ty)`");
_Static_assert(sizeof(gm_tcmkompbl09il) == 24 && _Alignof(gm_tcmkompbl09il) == 8 && offsetof(gm_tcmkompbl09il, f0) == 0 && offsetof(gm_tcmkompbl09il, f1) == 8, "layout of `(ty: Ty, bytes: string)`");
_Static_assert(sizeof(gm_tcmtrmhj7ak4u) == 12 && _Alignof(gm_tcmtrmhj7ak4u) == 4 && offsetof(gm_tcmtrmhj7ak4u, f0) == 0 && offsetof(gm_tcmtrmhj7ak4u, f1) == 4 && offsetof(gm_tcmtrmhj7ak4u, f2) == 8, "layout of `(op: LenOp, lhs: Ty, rhs: Ty)`");
typedef struct { gm_b16_8 f0; gm_t88rcucg1b7uk f1; uint8_t p2[4]; gm_tnpifv20irnph f2; uint8_t f3; uint8_t pe[7]; } gm_tddtjfggdat0d;
typedef struct { gm_tep2drsl9408b f0; uint8_t f1; uint8_t pe[7]; } gm_tdlpv0q69lov1;
_Static_assert(sizeof(gm_tep2drsl9408b) == 24 && _Alignof(gm_tep2drsl9408b) == 8 && offsetof(gm_tep2drsl9408b, f0) == 0 && offsetof(gm_tep2drsl9408b, f1) == 16, "layout of `(addr: string, t: Ty)`");
_Static_assert(sizeof(gm_tgglga8ro3isc) == 8 && _Alignof(gm_tgglga8ro3isc) == 4 && offsetof(gm_tgglga8ro3isc, f0) == 0 && offsetof(gm_tgglga8ro3isc, f1) == 4, "layout of `(err: Ty, ok: Ty)`");
_Static_assert(sizeof(gm_th2lqbo77pvsc) == 24 && _Alignof(gm_th2lqbo77pvsc) == 8 && offsetof(gm_th2lqbo77pvsc, f0) == 0 && offsetof(gm_th2lqbo77pvsc, f1) == 16, "layout of `?cont(())`");
_Static_assert(sizeof(gm_tiilmfd16v3fc) == 24 && _Alignof(gm_tiilmfd16v3fc) == 8 && offsetof(gm_tiilmfd16v3fc, f0) == 0 && offsetof(gm_tiilmfd16v3fc, f1) == 8, "layout of `EffectRef`");
_Static_assert(sizeof(gm_tlv5gb1b0f4cq) == 24 && _Alignof(gm_tlv5gb1b0f4cq) == 8 && offsetof(gm_tlv5gb1b0f4cq, f0) == 0 && offsetof(gm_tlv5gb1b0f4cq, f1) == 4 && offsetof(gm_tlv5gb1b0f4cq, f2) == 8, "layout of `(id: u32, ty: Ty, args: []const Ty)`");
_Static_assert(sizeof(gm_tnnjeerolos0a) == 8 && _Alignof(gm_tnnjeerolos0a) == 4 && offsetof(gm_tnnjeerolos0a, f0) == 0 && offsetof(gm_tnnjeerolos0a, f1) == 4, "layout of `ArrayKind`");
_Static_assert(sizeof(gm_tnpifv20irnph) == 16 && _Alignof(gm_tnpifv20irnph) == 8 && offsetof(gm_tnpifv20irnph, f0) == 0, "layout of `(string,)`");
_Static_assert(sizeof(gm_toceffb697p0u) == 16 && _Alignof(gm_toceffb697p0u) == 4 && offsetof(gm_toceffb697p0u, f0) == 0 && offsetof(gm_toceffb697p0u, f1) == 12, "layout of `?Span`");
typedef struct { gm_th2lqbo77pvsc f0; gm_b16_8 f1; gm_toceffb697p0u f2; } gm_tqs4ilbobv1qq;
_Static_assert(sizeof(gm_trqfvmjtt4sij) == 40 && _Alignof(gm_trqfvmjtt4sij) == 8 && offsetof(gm_trqfvmjtt4sij, f0) == 0 && offsetof(gm_trqfvmjtt4sij, f1) == 16 && offsetof(gm_trqfvmjtt4sij, f2) == 24, "layout of `List(Sleeper)`");
_Static_assert(sizeof(gm_t428ue2u3hf5g) == 32 && _Alignof(gm_t428ue2u3hf5g) == 8 && offsetof(gm_t428ue2u3hf5g, f0) == 0 && offsetof(gm_t428ue2u3hf5g, f1) == 8, "layout of `ConstKey`");
_Static_assert(sizeof(gm_t8nckeqfenl8a) == 24 && _Alignof(gm_t8nckeqfenl8a) == 8 && offsetof(gm_t8nckeqfenl8a, f0) == 0 && offsetof(gm_t8nckeqfenl8a, f1) == 8 && offsetof(gm_t8nckeqfenl8a, f2) == 12, "layout of `(len: u64, elem: Ty, kind: ArrayKind)`");
_Static_assert(sizeof(gm_t8ta482bl6be0) == 48 && _Alignof(gm_t8ta482bl6be0) == 8 && offsetof(gm_t8ta482bl6be0, f0) == 0 && offsetof(gm_t8ta482bl6be0, f1) == 8, "layout of `(usize, FieldDef)`");
_Static_assert(sizeof(gm_tbci5ospk5nnn) == 48 && _Alignof(gm_tbci5ospk5nnn) == 8 && offsetof(gm_tbci5ospk5nnn, f0) == 0 && offsetof(gm_tbci5ospk5nnn, f1) == 8, "layout of `Int`");
typedef struct { gm_tbci5ospk5nnn f0; } gm_tbil905j7kv47;
_Static_assert(sizeof(gm_tddtjfggdat0d) == 48 && _Alignof(gm_tddtjfggdat0d) == 8 && offsetof(gm_tddtjfggdat0d, f0) == 0 && offsetof(gm_tddtjfggdat0d, f1) == 16 && offsetof(gm_tddtjfggdat0d, f2) == 24 && offsetof(gm_tddtjfggdat0d, f3) == 40, "layout of `FnTy`");
_Static_assert(sizeof(gm_tdlpv0q69lov1) == 32 && _Alignof(gm_tdlpv0q69lov1) == 8 && offsetof(gm_tdlpv0q69lov1, f0) == 0 && offsetof(gm_tdlpv0q69lov1, f1) == 24, "layout of `?(variants: []VariantDef, tag: Ty)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_tjcj4j2gbh6c8 v0; uint16_t v1; gm_tbngattl1fo51 v2; gm_tbngattl1fo51 v3; gm_tbngattl1fo51 v4; gm_t8nckeqfenl8a v5; gm_t6j6smj7qoctu v6; gm_t88rcucg1b7uk v7; gm_tgglga8ro3isc v8; gm_tddtjfggdat0d v9; gm_tddtjfggdat0d v10; gm_tiilmfd16v3fc v11; gm_t88rcucg1b7uk v12; uint32_t v13; gm_tgglga8ro3isc v14; gm_t428ue2u3hf5g v15; gm_tcmtrmhj7ak4u v16; gm_tlv5gb1b0f4cq v17; uint32_t v18; gm_tnpifv20irnph v19; uint32_t v20; } f1; } gm_tlehlk3mrhb8h;
_Static_assert(sizeof(gm_tqs4ilbobv1qq) == 56 && _Alignof(gm_tqs4ilbobv1qq) == 8 && offsetof(gm_tqs4ilbobv1qq, f0) == 0 && offsetof(gm_tqs4ilbobv1qq, f1) == 24 && offsetof(gm_tqs4ilbobv1qq, f2) == 40, "layout of `MatchReport`");
typedef struct { gm_tbil905j7kv47 f0; gm_tbil905j7kv47 f1; } gm_t5sshbe29di0m;
_Static_assert(sizeof(gm_tbil905j7kv47) == 48 && _Alignof(gm_tbil905j7kv47) == 8 && offsetof(gm_tbil905j7kv47, f0) == 0, "layout of `Int`");
_Static_assert(sizeof(gm_tlehlk3mrhb8h) == 56 && _Alignof(gm_tlehlk3mrhb8h) == 8 && offsetof(gm_tlehlk3mrhb8h, f0) == 0 && offsetof(gm_tlehlk3mrhb8h, f1) == 8, "layout of `TyKind`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { uint8_t v0; uint32_t v1; gm_t5sshbe29di0m v2; gm_b16_8 v3; } f1; } gm_t3p8vkc54eco6;
typedef struct { gm_t5sshbe29di0m f0; uint8_t f1; uint8_t pe[7]; } gm_t4i3pu9sf6271;
_Static_assert(sizeof(gm_t5sshbe29di0m) == 96 && _Alignof(gm_t5sshbe29di0m) == 8 && offsetof(gm_t5sshbe29di0m, f0) == 0 && offsetof(gm_t5sshbe29di0m, f1) == 48, "layout of `Rat`");
_Static_assert(sizeof(gm_t3p8vkc54eco6) == 104 && _Alignof(gm_t3p8vkc54eco6) == 8 && offsetof(gm_t3p8vkc54eco6, f0) == 0 && offsetof(gm_t3p8vkc54eco6, f1) == 8, "layout of `Ctor`");
_Static_assert(sizeof(gm_t4i3pu9sf6271) == 104 && _Alignof(gm_t4i3pu9sf6271) == 8 && offsetof(gm_t4i3pu9sf6271, f0) == 0 && offsetof(gm_t4i3pu9sf6271, f1) == 96, "layout of `?Rat`");
typedef struct { uint64_t f0; gm_t3p8vkc54eco6 f1; } gm_t5v8uje1evv5f;
typedef struct { gm_t88rcucg1b7uk f0; uint8_t p1[4]; gm_t3p8vkc54eco6 f1; gm_b16_8 f2; } gm_tatdvffhigav5;
_Static_assert(sizeof(gm_t5v8uje1evv5f) == 112 && _Alignof(gm_t5v8uje1evv5f) == 8 && offsetof(gm_t5v8uje1evv5f, f0) == 0 && offsetof(gm_t5v8uje1evv5f, f1) == 8, "layout of `(usize, Ctor)`");
typedef struct { uint8_t f0; uint8_t p1[7]; union { gm_t88rcucg1b7uk v0; gm_tatdvffhigav5 v1; } f1; } gm_t6lbkknhq90g4;
_Static_assert(sizeof(gm_tatdvffhigav5) == 128 && _Alignof(gm_tatdvffhigav5) == 8 && offsetof(gm_tatdvffhigav5, f0) == 0 && offsetof(gm_tatdvffhigav5, f1) == 8 && offsetof(gm_tatdvffhigav5, f2) == 112, "layout of `(ty: Ty, ctor: Ctor, subs: []DPat)`");
_Static_assert(sizeof(gm_t6lbkknhq90g4) == 136 && _Alignof(gm_t6lbkknhq90g4) == 8 && offsetof(gm_t6lbkknhq90g4, f0) == 0 && offsetof(gm_t6lbkknhq90g4, f1) == 8, "layout of `DPat`");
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
struct gm_fr_all_ctors_o7aijfe {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_t5sshbe29di0m l9; /* r */
    gm_tbil905j7kv47 l10; /* min */
    gm_tbil905j7kv47 l11; /* end */
    gm_trqfvmjtt4sij l12; /* cuts */
    gm_t6lbkknhq90g4 l15; /* d */
    gm_t3p8vkc54eco6 l16; /* c */
    gm_tbil905j7kv47 l17; /* lo */
    gm_tbil905j7kv47 l18; /* hi */
    gm_trqfvmjtt4sij l19; /* uniq */
    gm_tbil905j7kv47 l22; /* c */
    gm_tbil905j7kv47 l26; /* a */
    gm_tbil905j7kv47 l27; /* b */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_alternatives_r0dto2k {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_b16_8 ret;
};
struct gm_fr_bits_lr3of4i {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    uint64_t ret;
};
struct gm_fr_check_match_mj577a4 {
    gm_frame h;
    gm_trqfvmjtt4sij l4; /* rows */
    gm_trqfvmjtt4sij l5; /* unreachable */
    gm_t6lbkknhq90g4 l14; /* alt */
    gm_trqfvmjtt4sij l15; /* one */
    gm_t6lbkknhq90g4 l18; /* alt */
    gm_trqfvmjtt4sij l19; /* row */
    gm_trqfvmjtt4sij l20; /* q */
    gm_tqs4ilbobv1qq ret;
};
struct gm_fr_cmp_i1knrgu {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l1; /* b */
    int32_t ret;
};
struct gm_fr_column_covers_gn61qhr {
    gm_frame h;
    gm_t6lbkknhq90g4 l4; /* d */
    gm_t3p8vkc54eco6 l5; /* hc */
    uint8_t ret;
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
struct gm_fr_covers_59m49eg {
    gm_frame h;
    gm_tbil905j7kv47 l2; /* a */
    gm_tbil905j7kv47 l3; /* b */
    gm_tbil905j7kv47 l4; /* x */
    gm_tbil905j7kv47 l5; /* y */
    uint8_t ret;
};
struct gm_fr_ctor_eq_fhbfduc {
    gm_frame h;
    gm_tbil905j7kv47 l4; /* lo */
    gm_tbil905j7kv47 l5; /* hi */
    gm_tbil905j7kv47 l6; /* l2 */
    gm_tbil905j7kv47 l7; /* h2 */
    uint8_t ret;
};
struct gm_fr_current_3k4dvai {
    gm_frame h;
    gm_t3mf58gv9kf3n ret;
};
struct gm_fr_deinit_bmj0um5 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_kuh4e9u {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_deinit_v2ik7pl {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_dpat_ty_2ipsk5e {
    gm_frame h;
    gm_t88rcucg1b7uk ret;
};
struct gm_fr_empty_slice_5nn7ph0 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_6rs1n5s {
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
struct gm_fr_empty_slice_c8h0sd2_2 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_ijtp9lo {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_kvdmouk {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_rcd2jln {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_s1lbe5s {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_empty_slice_sv0bumj {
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
struct gm_fr_extend_eht4gub {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_extend_lfqasgq {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_first_uncovered_fefms0c {
    gm_frame h;
    gm_t3p8vkc54eco6 l5; /* c */
    gm_trqfvmjtt4sij l7; /* seen */
    gm_t6lbkknhq90g4 l12; /* d */
    gm_t3p8vkc54eco6 l17; /* c */
    gm_tf5srh4mp4b3i ret;
};
struct gm_fr_fn_m65hk6r {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_format_08505jg {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_0gv6kss {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_5k1v0hr {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_99gc605 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_f6rro2t {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_g0ibdjv {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_hj7ahc4 {
    gm_frame h;
    gm_b16_8 ret;
};
struct gm_fr_format_i83sdhh {
    gm_frame h;
    gm_b16_8 ret;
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
struct gm_fr_has_word_n4uc7oo {
    gm_frame h;
    uint8_t ret;
};
struct gm_fr_int_bounds_7npnb0b {
    gm_frame h;
    gm_tbil905j7kv47 l7; /* half */
    gm_t4i3pu9sf6271 ret;
};
struct gm_fr_irrefutable_lpkmeii {
    gm_frame h;
    gm_trqfvmjtt4sij l2; /* rows */
    gm_t6lbkknhq90g4 l5; /* d */
    gm_trqfvmjtt4sij l6; /* row */
    gm_trqfvmjtt4sij l7; /* q */
    uint8_t ret;
};
struct gm_fr_is_name_char_eanps9t {
    gm_frame h;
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
struct gm_fr_list_99597qp {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ahp090e {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_epvducg {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_furncbs {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_ghuba9i_2 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_kl0t9m0 {
    gm_frame h;
    gm_trqfvmjtt4sij ret;
};
struct gm_fr_list_nof7vfj {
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
struct gm_fr_lower_product_5gakcnb {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_tbil905j7kv47 l11; /* v */
    gm_tbil905j7kv47 l13; /* lo */
    gm_tbil905j7kv47 l14; /* hi */
    gm_tbil905j7kv47 l16; /* h */
    gm_trqfvmjtt4sij l22; /* subs */
    gm_trqfvmjtt4sij l27; /* first */
    gm_trqfvmjtt4sij l31; /* combos */
    gm_trqfvmjtt4sij l36; /* next */
    gm_t6lbkknhq90g4 l42; /* o */
    gm_trqfvmjtt4sij l43; /* c2 */
    gm_b16_8 ret;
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
struct gm_fr_nested_present_binding_r48665i {
    gm_frame h;
    gm_toceffb697p0u ret;
};
struct gm_fr_new_20tfatq {
    gm_frame h;
    gm_tbci5ospk5nnn ret;
};
struct gm_fr_one_08qg1op {
    gm_frame h;
    gm_tbil905j7kv47 ret;
};
struct gm_fr_ptr_bits_glps5i7 {
    gm_frame h;
    uint32_t ret;
};
struct gm_fr_push_33sq608_2 {
    gm_frame h;
    gm_tbil905j7kv47 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_3ef746b {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_95uqvlq {
    gm_frame h;
    gm_t3p8vkc54eco6 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_h9qsb4d {
    gm_frame h;
    gm_t6lbkknhq90g4 l1; /* x */
    gm_b0_1 ret;
};
struct gm_fr_push_k3l9nic {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_push_s94euqb {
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
struct gm_fr_rebuild_90secge {
    gm_frame h;
    gm_t3p8vkc54eco6 l1; /* c */
    gm_trqfvmjtt4sij l5; /* out */
    gm_b16_8 ret;
};
struct gm_fr_regrow_0jmnnpk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_1dn6qmo {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_h5h9b2d {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_hkmvuvc {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_j4iu2lk {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_k4j2gj3 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_trq7lbp_2 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_regrow_vf4k680 {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_shl_qqecl81 {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_tbil905j7kv47 l2; /* r */
    gm_tbil905j7kv47 ret;
};
struct gm_fr_show_int_ub6npub {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* v */
    gm_b16_8 ret;
};
struct gm_fr_show_witness_fmsa425 {
    gm_frame h;
    gm_t3p8vkc54eco6 l3; /* c */
    gm_tbil905j7kv47 l6; /* lo */
    gm_tbil905j7kv47 l7; /* hi */
    gm_trqfvmjtt4sij l9; /* out */
    gm_trqfvmjtt4sij l13; /* inner */
    gm_trqfvmjtt4sij l18; /* parts */
    gm_t0mglksrkfa5e l23; /* f */
    gm_b16_8 ret;
};
struct gm_fr_sort_by_sbaob8l {
    gm_frame h;
    gm_b0_1 ret;
};
struct gm_fr_specialize_si0k4v5 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_t3p8vkc54eco6 l7; /* hc */
    gm_th2lqbo77pvsc ret;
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
struct gm_fr_sub_types_o2rpif3 {
    gm_frame h;
    gm_trqfvmjtt4sij l3; /* out */
    gm_t0mglksrkfa5e l11; /* f */
    gm_b16_8 ret;
};
struct gm_fr_to_decimal_8bshn5b {
    gm_frame h;
    gm_tbil905j7kv47 l0; /* a */
    gm_trqfvmjtt4sij l1; /* out */
    gm_b16_8 ret;
};
struct gm_fr_useful_ge1iad5 {
    gm_frame h;
    gm_trqfvmjtt4sij l5; /* column */
    gm_t3p8vkc54eco6 l9; /* c */
    gm_trqfvmjtt4sij l10; /* pieces */
    gm_tbil905j7kv47 l11; /* lo */
    gm_tbil905j7kv47 l12; /* hi */
    gm_trqfvmjtt4sij l13; /* with_head */
    gm_t3p8vkc54eco6 l17; /* p */
    gm_tbil905j7kv47 l18; /* x */
    gm_tbil905j7kv47 l19; /* y */
    gm_t3p8vkc54eco6 l22; /* piece */
    gm_trqfvmjtt4sij l24; /* spec_rows */
    gm_t3p8vkc54eco6 l36; /* c */
    gm_trqfvmjtt4sij l38; /* spec_rows */
    gm_trqfvmjtt4sij l45; /* default */
    gm_t6lbkknhq90g4 l50; /* first */
    gm_t3p8vkc54eco6 l53; /* c */
    gm_trqfvmjtt4sij l54; /* subs */
    gm_trqfvmjtt4sij l58; /* out */
    gm_th2lqbo77pvsc ret;
};
struct gm_fr_wrap_each_2nbqohg {
    gm_frame h;
    gm_t3p8vkc54eco6 l1; /* c */
    gm_t6lbkknhq90g4 l6; /* d */
    gm_trqfvmjtt4sij l7; /* subs */
    gm_b0_1 ret;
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
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b);
inline __attribute__((aligned(4))) void gm_f_add_420lj6o(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_add_420lj6o_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_add_rukn8ev_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_add_signed_3mg04mr_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_all_ctors_o7aijfe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_all_ctors_o7aijfe_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_alternatives_r0dto2k(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_alternatives_r0dto2k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint64_t gm_f_bit_len_d9k8v6t(const void * a0);
inline __attribute__((aligned(4))) uint64_t gm_f_bits_lr3of4i(const void * a0);
__attribute__((aligned(4))) void gm_f_check_match_mj577a4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
__attribute__((aligned(4))) void gm_f_check_match_mj577a4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) int32_t gm_f_cmp_i1knrgu(const void * a0, const void * a1);
__attribute__((aligned(4))) uint8_t gm_f_column_covers_gn61qhr(gm_b16_8 a0, void * a1);
inline __attribute__((aligned(4))) int32_t gm_f_compare_uncu8t8(const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_copy_pmkg67r_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) uint8_t gm_f_covers_59m49eg(void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_ctor_eq_fhbfduc(void * a0, void * a1);
inline __attribute__((aligned(4))) gm_t3mf58gv9kf3n gm_f_current_3k4dvai(void *env, gm_node *cx, gm_node *inst, gm_t3mf58gv9kf3n a0);
inline __attribute__((aligned(4))) void gm_f_deinit_bmj0um5(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_kuh4e9u(void * a0);
inline __attribute__((aligned(4))) void gm_f_deinit_v2ik7pl(void * a0);
__attribute__((aligned(4))) gm_csguankko4lmhd gm_f_dpat_ty_2ipsk5e(void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_5nn7ph0(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6rs1n5s(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_73v4ttb(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_84b0b46(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c8h0sd2_2(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_ijtp9lo(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kvdmouk(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_rcd2jln(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_s1lbe5s(void);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_sv0bumj(void);
inline __attribute__((aligned(4))) uint8_t gm_f_eq_60fjn21(const void * a0, const void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_equal_78mfdqc(const void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_eht4gub(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_eht4gub_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_lfqasgq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_lfqasgq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_first_uncovered_fefms0c(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_first_uncovered_fefms0c_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) uint8_t gm_f_fn_m65hk6r(void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_01lon97_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08505jg(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08505jg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gv6kss(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gv6kss_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_fdoda7b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g0ibdjv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g0ibdjv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hj7ahc4(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hj7ahc4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i83sdhh(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i83sdhh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_mccr87v_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_n3u30k9_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_format_roumpdn_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0, void * a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u128_pgnduj3_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, unsigned __int128 a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_6b0rbab_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
inline __attribute__((aligned(4))) void gm_f_from_u64_ud13q5v_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, uint64_t a0);
__attribute__((aligned(4))) uint8_t gm_f_has_word_n4uc7oo(gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) void gm_f_int_bounds_7npnb0b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) void gm_f_int_bounds_7npnb0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_into_slice_hq0te56_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0);
__attribute__((aligned(4))) void gm_f_introsort_jhfnj7n(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) uint8_t gm_f_irrefutable_lpkmeii(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_irrefutable_lpkmeii_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) uint8_t gm_f_is_name_char_eanps9t(uint8_t a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_join_sfknljb_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_kind_jcnt4hm(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_5dhgg4i_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_99597qp(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_99597qp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ahp090e(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ahp090e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_epvducg_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_furncbs(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_furncbs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ghuba9i_2(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_ghuba9i_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_kl0t9m0_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_s83jn2q_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_list_uvfu1k1_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) gm_b16_8 gm_f_lower_product_5gakcnb(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_lower_product_5gakcnb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) int32_t gm_f_mag_cmp_4n5ua3o(gm_b16_8 a0, gm_b16_8 a1);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_agd5c5k_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) void gm_f_neg_qphmfdv(void * a0);
__attribute__((aligned(4))) gm_toceffb697p0u gm_f_nested_present_binding_r48665i(void * a0, uint8_t a1);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_new_20tfatq_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
__attribute__((aligned(4))) void gm_f_norm_2c73j8u(void * a0);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_one_08qg1op_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) uint32_t gm_f_ptr_bits_glps5i7(void * a0);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_33sq608_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_33sq608_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_3ef746b_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_95uqvlq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_95uqvlq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h9qsb4d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h9qsb4d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s94euqb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s94euqb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_ucgmlo2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_vd1290p_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint8_t a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_rebuild_90secge(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, uint64_t a2, gm_b16_8 a3);
__attribute__((aligned(4))) gm_b16_8 gm_f_rebuild_90secge_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, uint64_t a2, gm_b16_8 a3);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_0jmnnpk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1dn6qmo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1dn6qmo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h5h9b2d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h5h9b2d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_hkmvuvc_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_k4j2gj3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
__attribute__((aligned(4))) gm_b0_1 gm_f_regrow_raw_4ag1s1i_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, void * a2, uint64_t a3, uint64_t a4, uint64_t a5);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_trq7lbp_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_trq7lbp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vf4k680(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vf4k680_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_ikc6iap_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_set_magnitude_5v6iov4_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, unsigned __int128 a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_shl_c49pt9m_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) void gm_f_shl_qqecl81_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, uint64_t a1);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) gm_b16_8 gm_f_show_witness_fmsa425(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_show_witness_fmsa425_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1);
inline __attribute__((aligned(4))) void gm_f_sort_by_sbaob8l(gm_b16_8 a0, gm_closure a1);
__attribute__((aligned(4))) void gm_f_specialize_si0k4v5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_specialize_si0k4v5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_struct_fields_chqu3it(void *gm_out, void * a0, gm_csguankko4lmhd a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_sub_njblicf_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
inline __attribute__((aligned(4))) void gm_f_sub_pktm5cr_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, const void * a0, const void * a1);
__attribute__((aligned(4))) gm_b16_8 gm_f_sub_types_o2rpif3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2);
__attribute__((aligned(4))) gm_b16_8 gm_f_sub_types_o2rpif3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b(void *env, gm_node *cx, gm_node *inst, const void * a0);
inline __attribute__((aligned(4))) gm_b16_8 gm_f_to_decimal_8bshn5b_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0);
__attribute__((aligned(4))) void gm_f_union_variants_a7khaqp(void *gm_out, void * a0, gm_csguankko4lmhd a1);
__attribute__((aligned(4))) void gm_f_useful_ge1iad5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) void gm_f_useful_ge1iad5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_wrap_each_2nbqohg(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_b16_8 a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_wrap_each_2nbqohg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_b16_8 a2, void * a3);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_debug_string_pns0400(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_debug_string_pns0400_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
inline __attribute__((aligned(4))) gm_b0_1 gm_f_write_decimal_ke367ab_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
__attribute__((aligned(4))) gm_b0_1 gm_f_write_oagjfvs_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0, void * a1, uint32_t a2);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990(void *gm_out, void *env, gm_node *cx, gm_node *inst);
inline __attribute__((aligned(4))) void gm_f_zero_s25l990_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst);
extern const uint8_t gm_s521on3hdq96i[4];
extern const uint8_t gm_s8gf7bnv27fi9[7];
extern const uint8_t gm_savtbnmf9bjnr[17];
extern const uint8_t gm_sehko5bb96s6p[5];
extern const uint8_t gm_sfdbfrv46lihd[2];
extern const uint8_t gm_sfqk3rro4g7t0[2];
extern const uint8_t gm_sg5gdnrith2i6[3];
extern const uint8_t gm_shq9t6lutffbf[4];
extern const uint8_t gm_sjg4ie5b5ufsm[8];
extern const uint8_t gm_smhvmmegaur89[7];
extern const uint8_t gm_sogehh8t1m7tn[6];
extern const uint8_t gm_squedv51820an[5];
extern const char gm_src0ih77f43mhf2[];
extern const char gm_src4o48ksu43djd[];
extern const char gm_src8lmgjh8bsvgp[];
extern const char gm_srcf5u59b6eh8ac[];
extern const char gm_srcoov8ipalkii5[];
extern const char gm_srcrgc9bkquf6nr[];
extern const uint8_t gm_srua7hn34dkbr[8];
extern const uint8_t gm_suftpl3n8736g[5];
extern const gm_tmpl gm_tpl2qrjfa8j0fl5;
extern const gm_tmpl gm_tpl4476c5bksft1;
extern const gm_tmpl gm_tpl4vjhulqo9e1j;
extern const gm_tmpl gm_tpldrlq7uo0cbrm;
extern const gm_tmpl gm_tplehc5f52ftol1;
extern const gm_tmpl gm_tplnv6l3ecgreid;
extern const gm_tmpl gm_tplqfu63ajpo70a;
extern const gm_tmpl gm_tplvle6f1rmlmjh;
inline bool gm_eq0iqiubfm7e(const uint8_t *a, const uint8_t *b) {
    uintptr_t n = GM_LD(uintptr_t, a + 8);
    if (n != GM_LD(uintptr_t, b + 8)) return false;
    const uint8_t *pa = GM_LD(void *, a), *pb = GM_LD(void *, b);
    return n == 0 || memcmp(pa, pb, n * 1) == 0;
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
inline __attribute__((aligned(4))) void gm_f_deinit_kuh4e9u(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_deinit_kuh4e9u F;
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
    gm_b16_8 t21 = gm_f_empty_slice_s1lbe5s();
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_6rs1n5s(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_6rs1n5s F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_c8h0sd2_2(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_c8h0sd2_2 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_kvdmouk(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_kvdmouk F;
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
    GM_ST(void *, (uint8_t *)&t7, (void *)(((uint8_t *)t5 + (uintptr_t)((uint64_t)0ULL) * 104)));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_empty_slice_sv0bumj(void) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_empty_slice_sv0bumj F;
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_eht4gub(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_eht4gub F;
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
        gm_b0_1 t16 = gm_f_regrow_1dn6qmo((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 136)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 136);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 136)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_eht4gub_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_eht4gub F;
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
        gm_b0_1 t16 = gm_f_regrow_1dn6qmo_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 136)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 136);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 136)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_lfqasgq(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_lfqasgq F;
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
        gm_b0_1 t16 = gm_f_regrow_j4iu2lk((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_extend_lfqasgq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_extend_lfqasgq F;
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
        gm_b0_1 t16 = gm_f_regrow_j4iu2lk_sso7d0d((void *)NULL, cx, NULL, t13, t14, t15);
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
        GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t18 + (uintptr_t)t19 * 4)));
        GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
        gm_b16_8 t27 = gm_l1;
        if (GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) != 0) memmove(GM_LD(void *, ((uint8_t *)&t26)), GM_LD(void *, ((uint8_t *)&t27)), GM_LD(uintptr_t, ((uint8_t *)&t26) + 8) * 4);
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
    GM_ST(void *, (uint8_t *)&t37, (void *)(((uint8_t *)t30 + (uintptr_t)((uint64_t)0ULL) * 4)));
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
inline __attribute__((aligned(4))) uint8_t gm_f_fn_m65hk6r(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_fn_m65hk6r F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    GM_STACK_CHECK_SHALLOW(&F, 39u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    void * t2 = gm_l0;
    void * t3 = gm_l1;
    int32_t t4 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)t2)), &(*(gm_tbil905j7kv47 *)((uint8_t *)t3)));
    uint8_t t5 = (t4 < ((int32_t)0LL));
    F.ret = t5;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08505jg(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_08505jg F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s521on3hdq96i));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4vjhulqo9e1j), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_08505jg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_08505jg F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_s521on3hdq96i));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpl4vjhulqo9e1j), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gv6kss(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_0gv6kss F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suftpl3n8736g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_mccr87v((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqfu63ajpo70a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_0gv6kss_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_0gv6kss F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_suftpl3n8736g));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(4));
    gm_b16_8 t4 = gm_f_format_mccr87v_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplqfu63ajpo70a), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_5k1v0hr F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_savtbnmf9bjnr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_n3u30k9((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvle6f1rmlmjh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_5k1v0hr_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t4ce0jd3tdro4 a0) {
    struct gm_fr_format_5k1v0hr F;
    gm_t4ce0jd3tdro4 gm_l0; /* args */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t4ce0jd3tdro4 t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_savtbnmf9bjnr));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(16));
    gm_b16_8 t4 = gm_f_format_n3u30k9_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tplvle6f1rmlmjh), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_99gc605 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smhvmmegaur89));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_01lon97((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnv6l3ecgreid), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_99gc605_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_99gc605 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_smhvmmegaur89));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_01lon97_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplnv6l3ecgreid), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f6rro2t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8gf7bnv27fi9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4476c5bksft1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_f6rro2t_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_f6rro2t F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_s8gf7bnv27fi9));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(6));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl4476c5bksft1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g0ibdjv(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g0ibdjv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shq9t6lutffbf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldrlq7uo0cbrm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_g0ibdjv_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_tnpifv20irnph a0) {
    struct gm_fr_format_g0ibdjv F;
    gm_tnpifv20irnph gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_tnpifv20irnph t2 = gm_l0;
    gm_b16_8 t3;
    GM_ST(void *, (uint8_t *)&t3, (void *)(gm_shq9t6lutffbf));
    GM_ST(uintptr_t, (uint8_t *)&t3 + 8, (uintptr_t)(3));
    gm_b16_8 t4 = gm_f_format_roumpdn_sso7d0d((void *)NULL, cx, NULL, t2, ((void *)&gm_tpldrlq7uo0cbrm), t3);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hj7ahc4(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hj7ahc4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjg4ie5b5ufsm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl2qrjfa8j0fl5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_hj7ahc4_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_hj7ahc4 F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_sjg4ie5b5ufsm));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tpl2qrjfa8j0fl5), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i83sdhh(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_i83sdhh F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_srua7hn34dkbr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_fdoda7b((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplehc5f52ftol1), t2);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_format_i83sdhh_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_format_i83sdhh F;
    gm_t6j6smj7qoctu gm_l0; /* args */
    GM_STACK_CHECK(&F, 96u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2;
    GM_ST(void *, (uint8_t *)&t2, (void *)(gm_srua7hn34dkbr));
    GM_ST(uintptr_t, (uint8_t *)&t2 + 8, (uintptr_t)(7));
    gm_b16_8 t3 = gm_f_format_fdoda7b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_t6j6smj7qoctu *)((uint8_t *)a0)), ((void *)&gm_tplehc5f52ftol1), t2);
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
inline __attribute__((aligned(4))) void gm_f_list_99597qp(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_99597qp F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6rs1n5s();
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
inline __attribute__((aligned(4))) void gm_f_list_99597qp_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_99597qp F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_6rs1n5s();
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
inline __attribute__((aligned(4))) void gm_f_list_ahp090e(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ahp090e F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_kvdmouk();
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
inline __attribute__((aligned(4))) void gm_f_list_ahp090e_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ahp090e F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_kvdmouk();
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
inline __attribute__((aligned(4))) void gm_f_list_furncbs(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_furncbs F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_sv0bumj();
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
inline __attribute__((aligned(4))) void gm_f_list_furncbs_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_furncbs F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_sv0bumj();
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
inline __attribute__((aligned(4))) void gm_f_list_ghuba9i_2(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ghuba9i_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_c8h0sd2_2();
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
inline __attribute__((aligned(4))) void gm_f_list_ghuba9i_2_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_ghuba9i_2 F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_c8h0sd2_2();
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
inline __attribute__((aligned(4))) void gm_f_list_nof7vfj_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst) {
    struct gm_fr_list_nof7vfj F;
    GM_STACK_CHECK(&F, 32u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_b16_8 t2 = gm_f_empty_slice_rcd2jln();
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_33sq608_2(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_33sq608_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_c8h0sd2_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_trq7lbp_2((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_33sq608_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_33sq608_2 F;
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
        gm_b16_8 t9 = gm_f_empty_slice_c8h0sd2_2();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_trq7lbp_2_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_95uqvlq(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_95uqvlq F;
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
        gm_b16_8 t9 = gm_f_empty_slice_kvdmouk();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h5h9b2d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 104), ((uint8_t *)&F.l1), 104);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 104)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_95uqvlq_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_95uqvlq F;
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
        gm_b16_8 t9 = gm_f_empty_slice_kvdmouk();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_h5h9b2d_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 104), ((uint8_t *)&F.l1), 104);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 104)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h9qsb4d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_h9qsb4d F;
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
        gm_b16_8 t9 = gm_f_empty_slice_6rs1n5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1dn6qmo((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 136), ((uint8_t *)&F.l1), 136);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 136)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_h9qsb4d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, const void * a1) {
    struct gm_fr_push_h9qsb4d F;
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
        gm_b16_8 t9 = gm_f_empty_slice_6rs1n5s();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_1dn6qmo_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t12 = gm_l0;
    void * t13 = GM_LD(void *, ((uint8_t *)t12));
    uint64_t t14 = gm_l2;
    memmove((((uint8_t *)t13) + (uintptr_t)t14 * 136), ((uint8_t *)&F.l1), 136);
    void * t15 = gm_l0;
    void * t16 = gm_l0;
    void * t17 = GM_LD(void *, ((uint8_t *)t16));
    uint64_t t18 = gm_l2;
    uint64_t t19 = (uint64_t)((uint64_t)t18 + (uint64_t)((uint64_t)1ULL));
    uint64_t t20 = ((uintptr_t)t19) - (uintptr_t)((uint64_t)0ULL);
    gm_b16_8 t21;
    GM_ST(void *, (uint8_t *)&t21, (void *)(((uint8_t *)t17 + (uintptr_t)((uint64_t)0ULL) * 136)));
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_k3l9nic_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1) {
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
        gm_b0_1 t11 = gm_f_regrow_j4iu2lk_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s94euqb(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_s94euqb F;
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
        gm_b16_8 t9 = gm_f_empty_slice_sv0bumj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vf4k680((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
__attribute__((aligned(4))) __attribute__((always_inline)) inline gm_b0_1 gm_f_push_s94euqb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1) {
    struct gm_fr_push_s94euqb F;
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
        gm_b16_8 t9 = gm_f_empty_slice_sv0bumj();
        gm_b16_8 t10 = GM_LD(gm_b16_8, ((uint8_t *)&t9));
        gm_b0_1 t11 = gm_f_regrow_vf4k680_sso7d0d((void *)NULL, cx, NULL, t8, ((uint64_t)1ULL), t10);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1dn6qmo(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1dn6qmo F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)136ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_1dn6qmo_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_1dn6qmo F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)136ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h5h9b2d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h5h9b2d F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)104ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_h5h9b2d_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_h5h9b2d F;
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
    gm_b0_1 t8 = gm_f_regrow_raw_4ag1s1i_sso7d0d((void *)NULL, cx, NULL, t3, t4, t6, t7, ((uint64_t)104ULL), ((uint64_t)8ULL));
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_j4iu2lk_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_trq7lbp_2(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_trq7lbp_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_trq7lbp_2_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_trq7lbp_2 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vf4k680(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vf4k680 F;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_regrow_vf4k680_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, uint64_t a1, gm_b16_8 a2) {
    struct gm_fr_regrow_vf4k680 F;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_show_int_ub6npub F;
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        uint8_t t3 = (t2 <= ((uint64_t)512ULL));
        if (t3) {
            gm_b16_8 t4 = gm_f_to_decimal_8bshn5b((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
            F.ret = t5;
            goto gm_fret;
        }
    }
    {
        uint64_t t6 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        gm_t4ce0jd3tdro4 t7;
        GM_ST(uint64_t, ((uint8_t *)&t7 + 0), t6);
        gm_b16_8 t8 = gm_f_format_5k1v0hr((void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        F.ret = t9;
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_show_int_ub6npub_sso7d0d(void *env, gm_node *cx, gm_node *inst, const void * a0) {
    struct gm_fr_show_int_ub6npub F;
    GM_STACK_CHECK(&F, 121u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    memcpy(&F.l0, a0, sizeof F.l0);
    {
        uint64_t t2 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        uint8_t t3 = (t2 <= ((uint64_t)512ULL));
        if (t3) {
            gm_b16_8 t4 = gm_f_to_decimal_8bshn5b_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_b16_8 t5 = GM_LD(gm_b16_8, ((uint8_t *)&t4));
            F.ret = t5;
            goto gm_fret;
        }
    }
    {
        uint64_t t6 = gm_f_bits_lr3of4i(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l0)));
        gm_t4ce0jd3tdro4 t7;
        GM_ST(uint64_t, ((uint8_t *)&t7 + 0), t6);
        gm_b16_8 t8 = gm_f_format_5k1v0hr_sso7d0d((void *)NULL, cx, NULL, t7);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_b16_8 t9 = GM_LD(gm_b16_8, ((uint8_t *)&t8));
        F.ret = t9;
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
inline __attribute__((aligned(4))) void gm_f_sort_by_sbaob8l(gm_b16_8 a0, gm_closure a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_sort_by_sbaob8l F;
    gm_b16_8 gm_l0; /* s */
    gm_closure gm_l1; /* less */
    GM_STACK_CHECK(&F, 80u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t2 = gm_l0;
    gm_closure t3 = gm_l1;
    gm_f_introsort_jhfnj7n(t2, t3);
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
__attribute__((aligned(4))) void gm_f_all_ctors_o7aijfe(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_all_ctors_o7aijfe F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* column */
    void * gm_l4; /* tys */
    gm_tep2drsl9408b gm_l5; /* uv */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* k */
    GM_STACK_CHECK(&F, 2724u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l28;
    uint8_t gm_l29;
    gm_th2lqbo77pvsc gm_l30;
    gm_tdlpv0q69lov1 gm_l31;
    gm_t4i3pu9sf6271 gm_l32;
    uint8_t gm_l33;
    {
        gm_trqfvmjtt4sij t39;
        gm_f_list_ahp090e((void *)&t39, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t39;
        void * t40 = gm_l0;
        void * t41 = (void *)(((uint8_t *)t40) + 8);
        gm_l4 = t41;
        void * t42 = gm_l4;
        gm_t88rcucg1b7uk t43 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l28, t42, GM_CONV(gm_csguankko4lmhd, t43));
        {
            {
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)4ULL));
                    if (!t45) {
                        goto gm_lb2;
                    }
                    {
                        void * t46 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t47;
                        memset(&t47, 0, sizeof t47);
                        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)0ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t47 + 8), ((uint8_t)0));
                        gm_b0_1 t48 = gm_f_push_95uqvlq((void *)NULL, cx, NULL, t46, &t47);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t49 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t50;
                        memset(&t50, 0, sizeof t50);
                        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)0ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t50 + 8), ((uint8_t)1));
                        gm_b0_1 t51 = gm_f_push_95uqvlq((void *)NULL, cx, NULL, t49, &t50);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t53 = (uint8_t)(t52 == ((uint8_t)13ULL));
                    if (!t53) {
                        goto gm_lb3;
                    }
                    {
                        void * t54 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t55;
                        memset(&t55, 0, sizeof t55);
                        GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)1ULL));
                        gm_b0_1 t56 = gm_f_push_95uqvlq((void *)NULL, cx, NULL, t54, &t55);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t57 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t58;
                        memset(&t58, 0, sizeof t58);
                        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)2ULL));
                        gm_b0_1 t59 = gm_f_push_95uqvlq((void *)NULL, cx, NULL, t57, &t58);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t61 = (uint8_t)(t60 == ((uint8_t)14ULL));
                    if (!t61) {
                        goto gm_lb4;
                    }
                    {
                        void * t62 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t63;
                        memset(&t63, 0, sizeof t63);
                        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)3ULL));
                        gm_b0_1 t64 = gm_f_push_95uqvlq((void *)NULL, cx, NULL, t62, &t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t65 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t66;
                        memset(&t66, 0, sizeof t66);
                        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)4ULL));
                        gm_b0_1 t67 = gm_f_push_95uqvlq((void *)NULL, cx, NULL, t65, &t66);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb4:;
                {
                    uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)12ULL));
                    if (!t69) {
                        goto gm_lb5;
                    }
                    void * t70 = (void *)((uint8_t *)&F.l3);
                    gm_t3p8vkc54eco6 t71;
                    memset(&t71, 0, sizeof t71);
                    GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)6ULL));
                    gm_b0_1 t72 = gm_f_push_95uqvlq((void *)NULL, cx, NULL, t70, &t71);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)5ULL));
                    if (!t74) {
                        goto gm_lb6;
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t76 = (uint8_t)(t75 == ((uint8_t)17ULL));
                    if (!t76) {
                        goto gm_lb7;
                    }
                    void * t77 = gm_l0;
                    gm_t88rcucg1b7uk t78 = gm_l1;
                    gm_f_struct_fields_chqu3it((void *)&gm_l30, t77, GM_CONV(gm_csguankko4lmhd, t78));
                    {
                        {
                            uint8_t t79 = (uint8_t)((((uint8_t *)&gm_l30))[16] != 0);
                            if (t79) {
                                goto gm_lb9;
                            }
                            gm_l29 = ((uint8_t)0);
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            gm_l29 = ((uint8_t)1);
                            goto gm_lb8;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 258, 16);
                    }
gm_lb8:;
                    uint8_t t80 = gm_l29;
                    if (t80) {
                        void * t81 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t82;
                        memset(&t82, 0, sizeof t82);
                        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)6ULL));
                        gm_b0_1 t83 = gm_f_push_95uqvlq((void *)NULL, cx, NULL, t81, &t82);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        {
                            {
                                {
                                    void * t84 = gm_l0;
                                    gm_t88rcucg1b7uk t85 = gm_l1;
                                    gm_f_union_variants_a7khaqp((void *)&gm_l31, t84, GM_CONV(gm_csguankko4lmhd, t85));
                                }
                                uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l31))[24] != 0);
                                if (!t86) {
                                    goto gm_lb12;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l31), 24);
                                }
                                gm_l7 = ((uint64_t)0ULL);
                                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                gm_l6 = t87;
                                {
                                    for (;;) {
                                        uint64_t t88 = gm_l7;
                                        uint64_t t89 = gm_l6;
                                        uint8_t t90 = (t88 < t89);
                                        if (!t90) {
                                            goto gm_lb13;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t91 = gm_l7;
                                                    gm_l8 = t91;
                                                    void * t92 = (void *)((uint8_t *)&F.l3);
                                                    uint64_t t93 = gm_l8;
                                                    if (!((uint64_t)(t93) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src8lmgjh8bsvgp, 261, 65);
                                                    uint32_t t94 = (uint32_t)t93;
                                                    gm_t3p8vkc54eco6 t95;
                                                    memset(&t95, 0, sizeof t95);
                                                    GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)5ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t95 + 8), t94);
                                                    gm_b0_1 t96 = gm_f_push_95uqvlq((void *)NULL, cx, NULL, t92, &t95);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb16;
                                                }
gm_lb17:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 261, 17);
                                            }
gm_lb16:;
                                        }
gm_lb15:;
                                        uint64_t t97 = gm_l7;
                                        uint64_t t98 = (uint64_t)((uint64_t)t97 + (uint64_t)((uint64_t)1ULL));
                                        gm_l7 = t98;
                                    }
                                }
gm_lb13:;
                                goto gm_lb11;
                            }
gm_lb12:;
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
gm_lb11:;
                    }
                    goto gm_lb1;
                }
gm_lb7:;
            }
            {
                {
                    {
                        void * t99 = gm_l4;
                        gm_t88rcucg1b7uk t100 = gm_l1;
                        void * t101 = gm_l0;
                        void * t102 = GM_LD(void *, ((uint8_t *)t101));
                        void * t103 = (void *)(((uint8_t *)t102) + 88);
                        uint32_t t104 = gm_f_ptr_bits_glps5i7(t103);
                        gm_f_int_bounds_7npnb0b((void *)&gm_l32, (void *)NULL, cx, NULL, t99, t100, t104);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t105 = (uint8_t)((((uint8_t *)&gm_l32))[96] != 0);
                    if (t105) {
                        memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l32), 96);
                    } else {
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&F.l10), ((uint8_t *)&F.l9), 48);
                    }
                    {
                        gm_tbil905j7kv47 t106 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l9) + 48));
                        gm_tbil905j7kv47 t107;
                        gm_f_one_08qg1op((void *)&t107, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_add_420lj6o((void *)&F.l11, (void *)NULL, cx, NULL, &t106, &t107);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_trqfvmjtt4sij t108;
                        gm_f_list_ghuba9i_2((void *)&t108, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l12 = t108;
                    }
                    {
                        void * t109 = (void *)((uint8_t *)&F.l12);
                        gm_b0_1 t110 = gm_f_push_33sq608_2((void *)NULL, cx, NULL, t109, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l10)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t111 = (void *)((uint8_t *)&F.l12);
                        gm_b0_1 t112 = gm_f_push_33sq608_2((void *)NULL, cx, NULL, t111, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l11)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_b16_8 t113 = gm_l2;
                    gm_l13 = t113;
                    gm_l14 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t114 = gm_l14;
                            uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t116 = (t114 < t115);
                            if (!t116) {
                                goto gm_lb19;
                            }
                            {
                                void * t117 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t119 = gm_l14;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l15), (((uint8_t *)t117) + (uintptr_t)t119 * 136), 136);
                                        {
                                            {
                                                uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&F.l15) + 0));
                                                uint8_t t121 = (uint8_t)(t120 == ((uint8_t)1ULL));
                                                if (!t121) {
                                                    goto gm_lb25;
                                                }
                                                {
                                                    memmove(((uint8_t *)&F.l16), ((((uint8_t *)&F.l15) + 8) + 8), 104);
                                                }
                                                uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&F.l16) + 0));
                                                uint8_t t123 = (uint8_t)(t122 == ((uint8_t)7ULL));
                                                if (!t123) {
                                                    goto gm_lb25;
                                                }
                                                {
                                                    memmove(((uint8_t *)&F.l17), (((uint8_t *)&F.l16) + 8), 48);
                                                }
                                                {
                                                    memmove(((uint8_t *)&F.l18), ((((uint8_t *)&F.l16) + 8) + 48), 48);
                                                }
                                                {
                                                    void * t124 = (void *)((uint8_t *)&F.l12);
                                                    gm_b0_1 t125 = gm_f_push_33sq608_2((void *)NULL, cx, NULL, t124, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l17)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                {
                                                    void * t126 = (void *)((uint8_t *)&F.l12);
                                                    gm_tbil905j7kv47 t127 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l18));
                                                    gm_tbil905j7kv47 t128;
                                                    gm_f_one_08qg1op((void *)&t128, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tbil905j7kv47 t129;
                                                    gm_f_add_420lj6o((void *)&t129, (void *)NULL, cx, NULL, &t127, &t128);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t130 = gm_f_push_33sq608_2((void *)NULL, cx, NULL, t126, &t129);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb24;
                                            }
gm_lb25:;
                                        }
gm_lb24:;
                                        goto gm_lb22;
                                    }
gm_lb23:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 273, 13);
                                }
gm_lb22:;
                            }
gm_lb21:;
                            uint64_t t131 = gm_l14;
                            uint64_t t132 = (uint64_t)((uint64_t)t131 + (uint64_t)((uint64_t)1ULL));
                            gm_l14 = t132;
                        }
                    }
gm_lb19:;
                    gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                    gm_closure t134 = ((gm_closure){GM_PTR_TAG(gm_f_fn_m65hk6r), NULL, cx});
                    gm_f_sort_by_sbaob8l(t133, t134);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        gm_trqfvmjtt4sij t135;
                        gm_f_list_ghuba9i_2((void *)&t135, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l19 = t135;
                    }
                    gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                    gm_l20 = t136;
                    gm_l21 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t137 = gm_l21;
                            uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            uint8_t t139 = (t137 < t138);
                            if (!t139) {
                                goto gm_lb26;
                            }
                            {
                                void * t140 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                uint64_t t142 = gm_l21;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l22), (((uint8_t *)t140) + (uintptr_t)t142 * 48), 48);
                                        uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                        uint8_t t144 = ((t143 == ((uint64_t)0ULL)));
                                        if (t144) {
                                            gm_l33 = ((uint8_t)1);
                                        } else {
                                            void * t145 = GM_LD(void *, ((uint8_t *)&F.l19));
                                            uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                            uint64_t x150 = t147;
                                            uint64_t r148 = (uint64_t)(x150 - ((uint64_t)1ULL)); bool o149 = r148 > x150;
                                            if (o149) gm_trap("integer overflow in `-`", gm_src8lmgjh8bsvgp, 282, 42);
                                            uint64_t t151 = r148;
                                            if ((uintptr_t)t151 >= (uintptr_t)(t146)) gm_trap_index((uintptr_t)t151, t146, gm_src8lmgjh8bsvgp, 282, 37);
                                            int32_t t152 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)(((uint8_t *)t145) + (uintptr_t)t151 * 48)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)));
                                            uint8_t t153 = (!(t152 == ((int32_t)0LL)));
                                            gm_l33 = t153;
                                        }
                                        uint8_t t154 = gm_l33;
                                        if (t154) {
                                            void * t155 = (void *)((uint8_t *)&F.l19);
                                            gm_b0_1 t156 = gm_f_push_33sq608_2((void *)NULL, cx, NULL, t155, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb29;
                                    }
gm_lb30:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 281, 13);
                                }
gm_lb29:;
                            }
gm_lb28:;
                            uint64_t t157 = gm_l21;
                            uint64_t t158 = (uint64_t)((uint64_t)t157 + (uint64_t)((uint64_t)1ULL));
                            gm_l21 = t158;
                        }
                    }
gm_lb26:;
                    gm_l24 = ((uint64_t)1ULL);
                    uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                    gm_l23 = t159;
                    {
                        for (;;) {
                            uint64_t t160 = gm_l24;
                            uint64_t t161 = gm_l23;
                            uint8_t t162 = (t160 < t161);
                            if (!t162) {
                                goto gm_lb31;
                            }
                            {
                                {
                                    {
                                        uint64_t t163 = gm_l24;
                                        gm_l25 = t163;
                                        {
                                            void * t164 = GM_LD(void *, ((uint8_t *)&F.l19));
                                            uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                            uint64_t t166 = gm_l25;
                                            uint64_t x169 = t166;
                                            uint64_t r167 = (uint64_t)(x169 - ((uint64_t)1ULL)); bool o168 = r167 > x169;
                                            if (o168) gm_trap("integer overflow in `-`", gm_src8lmgjh8bsvgp, 285, 27);
                                            uint64_t t170 = r167;
                                            if ((uintptr_t)t170 >= (uintptr_t)(t165)) gm_trap_index((uintptr_t)t170, t165, gm_src8lmgjh8bsvgp, 285, 22);
                                            memmove(((uint8_t *)&F.l26), (((uint8_t *)t164) + (uintptr_t)t170 * 48), 48);
                                        }
                                        {
                                            void * t171 = GM_LD(void *, ((uint8_t *)&F.l19));
                                            uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                            uint64_t t173 = gm_l25;
                                            if ((uintptr_t)t173 >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)t173, t172, gm_src8lmgjh8bsvgp, 286, 22);
                                            memmove(((uint8_t *)&F.l27), (((uint8_t *)t171) + (uintptr_t)t173 * 48), 48);
                                        }
                                        {
                                            {
                                                {
                                                    int32_t t174 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l26)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l10)));
                                                    uint8_t t175 = (t174 >= ((int32_t)0LL));
                                                    if (!t175) {
                                                        goto gm_lb37;
                                                    }
                                                }
                                                {
                                                    int32_t t176 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l27)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l11)));
                                                    uint8_t t177 = (t176 <= ((int32_t)0LL));
                                                    if (!t177) {
                                                        goto gm_lb37;
                                                    }
                                                }
                                                {
                                                    int32_t t178 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l26)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l27)));
                                                    uint8_t t179 = (t178 < ((int32_t)0LL));
                                                    if (!t179) {
                                                        goto gm_lb37;
                                                    }
                                                }
                                                {
                                                    void * t180 = (void *)((uint8_t *)&F.l3);
                                                    gm_tbil905j7kv47 t181 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l26));
                                                    gm_tbil905j7kv47 t182 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l27));
                                                    gm_tbil905j7kv47 t183;
                                                    gm_f_one_08qg1op((void *)&t183, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tbil905j7kv47 t184;
                                                    gm_f_sub_pktm5cr((void *)&t184, (void *)NULL, cx, NULL, &t182, &t183);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_t5sshbe29di0m t185;
                                                    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t185 + 0), t181);
                                                    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t185 + 48), t184);
                                                    gm_t3p8vkc54eco6 t186;
                                                    GM_ST(uint8_t, (uint8_t *)&t186 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t186 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t186 + 4, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t186 + 0), ((uint8_t)7ULL));
                                                    GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&t186 + 8), t185);
                                                    gm_b0_1 t187 = gm_f_push_95uqvlq((void *)NULL, cx, NULL, t180, &t186);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb36;
                                            }
gm_lb37:;
                                        }
gm_lb36:;
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 284, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t188 = gm_l24;
                            uint64_t t189 = (uint64_t)((uint64_t)t188 + (uint64_t)((uint64_t)1ULL));
                            gm_l24 = t189;
                        }
                    }
gm_lb31:;
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 242, 5);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t190 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t190);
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
__attribute__((aligned(4))) void gm_f_all_ctors_o7aijfe_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2) {
    struct gm_fr_all_ctors_o7aijfe F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* column */
    void * gm_l4; /* tys */
    gm_tep2drsl9408b gm_l5; /* uv */
    uint64_t gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    gm_b16_8 gm_l13; /* <tmp> */
    uint64_t gm_l14; /* <tmp> */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l23; /* <tmp> */
    uint64_t gm_l24; /* <tmp> */
    uint64_t gm_l25; /* k */
    GM_STACK_CHECK(&F, 2724u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l28;
    uint8_t gm_l29;
    gm_th2lqbo77pvsc gm_l30;
    gm_tdlpv0q69lov1 gm_l31;
    gm_t4i3pu9sf6271 gm_l32;
    uint8_t gm_l33;
    {
        gm_trqfvmjtt4sij t39;
        gm_f_list_ahp090e_sso7d0d((void *)&t39, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t39;
        void * t40 = gm_l0;
        void * t41 = (void *)(((uint8_t *)t40) + 8);
        gm_l4 = t41;
        void * t42 = gm_l4;
        gm_t88rcucg1b7uk t43 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l28, t42, GM_CONV(gm_csguankko4lmhd, t43));
        {
            {
                {
                    uint8_t t44 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t45 = (uint8_t)(t44 == ((uint8_t)4ULL));
                    if (!t45) {
                        goto gm_lb2;
                    }
                    {
                        void * t46 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t47;
                        memset(&t47, 0, sizeof t47);
                        GM_ST(uint8_t, ((uint8_t *)&t47 + 0), ((uint8_t)0ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t47 + 8), ((uint8_t)0));
                        gm_b0_1 t48 = gm_f_push_95uqvlq_sso7d0d((void *)NULL, cx, NULL, t46, &t47);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t49 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t50;
                        memset(&t50, 0, sizeof t50);
                        GM_ST(uint8_t, ((uint8_t *)&t50 + 0), ((uint8_t)0ULL));
                        GM_ST(uint8_t, ((uint8_t *)&t50 + 8), ((uint8_t)1));
                        gm_b0_1 t51 = gm_f_push_95uqvlq_sso7d0d((void *)NULL, cx, NULL, t49, &t50);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t52 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t53 = (uint8_t)(t52 == ((uint8_t)13ULL));
                    if (!t53) {
                        goto gm_lb3;
                    }
                    {
                        void * t54 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t55;
                        memset(&t55, 0, sizeof t55);
                        GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)1ULL));
                        gm_b0_1 t56 = gm_f_push_95uqvlq_sso7d0d((void *)NULL, cx, NULL, t54, &t55);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t57 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t58;
                        memset(&t58, 0, sizeof t58);
                        GM_ST(uint8_t, ((uint8_t *)&t58 + 0), ((uint8_t)2ULL));
                        gm_b0_1 t59 = gm_f_push_95uqvlq_sso7d0d((void *)NULL, cx, NULL, t57, &t58);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb3:;
                {
                    uint8_t t60 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t61 = (uint8_t)(t60 == ((uint8_t)14ULL));
                    if (!t61) {
                        goto gm_lb4;
                    }
                    {
                        void * t62 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t63;
                        memset(&t63, 0, sizeof t63);
                        GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)3ULL));
                        gm_b0_1 t64 = gm_f_push_95uqvlq_sso7d0d((void *)NULL, cx, NULL, t62, &t63);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t65 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t66;
                        memset(&t66, 0, sizeof t66);
                        GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)4ULL));
                        gm_b0_1 t67 = gm_f_push_95uqvlq_sso7d0d((void *)NULL, cx, NULL, t65, &t66);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb4:;
                {
                    uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)12ULL));
                    if (!t69) {
                        goto gm_lb5;
                    }
                    void * t70 = (void *)((uint8_t *)&F.l3);
                    gm_t3p8vkc54eco6 t71;
                    memset(&t71, 0, sizeof t71);
                    GM_ST(uint8_t, ((uint8_t *)&t71 + 0), ((uint8_t)6ULL));
                    gm_b0_1 t72 = gm_f_push_95uqvlq_sso7d0d((void *)NULL, cx, NULL, t70, &t71);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb5:;
                {
                    uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t74 = (uint8_t)(t73 == ((uint8_t)5ULL));
                    if (!t74) {
                        goto gm_lb6;
                    }
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t75 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                    uint8_t t76 = (uint8_t)(t75 == ((uint8_t)17ULL));
                    if (!t76) {
                        goto gm_lb7;
                    }
                    void * t77 = gm_l0;
                    gm_t88rcucg1b7uk t78 = gm_l1;
                    gm_f_struct_fields_chqu3it((void *)&gm_l30, t77, GM_CONV(gm_csguankko4lmhd, t78));
                    {
                        {
                            uint8_t t79 = (uint8_t)((((uint8_t *)&gm_l30))[16] != 0);
                            if (t79) {
                                goto gm_lb9;
                            }
                            gm_l29 = ((uint8_t)0);
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            gm_l29 = ((uint8_t)1);
                            goto gm_lb8;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 258, 16);
                    }
gm_lb8:;
                    uint8_t t80 = gm_l29;
                    if (t80) {
                        void * t81 = (void *)((uint8_t *)&F.l3);
                        gm_t3p8vkc54eco6 t82;
                        memset(&t82, 0, sizeof t82);
                        GM_ST(uint8_t, ((uint8_t *)&t82 + 0), ((uint8_t)6ULL));
                        gm_b0_1 t83 = gm_f_push_95uqvlq_sso7d0d((void *)NULL, cx, NULL, t81, &t82);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    } else {
                        {
                            {
                                {
                                    void * t84 = gm_l0;
                                    gm_t88rcucg1b7uk t85 = gm_l1;
                                    gm_f_union_variants_a7khaqp((void *)&gm_l31, t84, GM_CONV(gm_csguankko4lmhd, t85));
                                }
                                uint8_t t86 = (uint8_t)((((uint8_t *)&gm_l31))[24] != 0);
                                if (!t86) {
                                    goto gm_lb12;
                                }
                                {
                                    memmove(((uint8_t *)&gm_l5), ((uint8_t *)&gm_l31), 24);
                                }
                                gm_l7 = ((uint64_t)0ULL);
                                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l5) + 8));
                                gm_l6 = t87;
                                {
                                    for (;;) {
                                        uint64_t t88 = gm_l7;
                                        uint64_t t89 = gm_l6;
                                        uint8_t t90 = (t88 < t89);
                                        if (!t90) {
                                            goto gm_lb13;
                                        }
                                        {
                                            {
                                                {
                                                    uint64_t t91 = gm_l7;
                                                    gm_l8 = t91;
                                                    void * t92 = (void *)((uint8_t *)&F.l3);
                                                    uint64_t t93 = gm_l8;
                                                    if (!((uint64_t)(t93) <= 4294967295ULL)) gm_trap("integer conversion out of range", gm_src8lmgjh8bsvgp, 261, 65);
                                                    uint32_t t94 = (uint32_t)t93;
                                                    gm_t3p8vkc54eco6 t95;
                                                    memset(&t95, 0, sizeof t95);
                                                    GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)5ULL));
                                                    GM_ST(uint32_t, ((uint8_t *)&t95 + 8), t94);
                                                    gm_b0_1 t96 = gm_f_push_95uqvlq_sso7d0d((void *)NULL, cx, NULL, t92, &t95);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb16;
                                                }
gm_lb17:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 261, 17);
                                            }
gm_lb16:;
                                        }
gm_lb15:;
                                        uint64_t t97 = gm_l7;
                                        uint64_t t98 = (uint64_t)((uint64_t)t97 + (uint64_t)((uint64_t)1ULL));
                                        gm_l7 = t98;
                                    }
                                }
gm_lb13:;
                                goto gm_lb11;
                            }
gm_lb12:;
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
gm_lb11:;
                    }
                    goto gm_lb1;
                }
gm_lb7:;
            }
            {
                {
                    {
                        void * t99 = gm_l4;
                        gm_t88rcucg1b7uk t100 = gm_l1;
                        void * t101 = gm_l0;
                        void * t102 = GM_LD(void *, ((uint8_t *)t101));
                        void * t103 = (void *)(((uint8_t *)t102) + 88);
                        uint32_t t104 = gm_f_ptr_bits_glps5i7(t103);
                        gm_f_int_bounds_7npnb0b_sso7d0d((void *)&gm_l32, (void *)NULL, cx, NULL, t99, t100, t104);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    uint8_t t105 = (uint8_t)((((uint8_t *)&gm_l32))[96] != 0);
                    if (t105) {
                        memmove(((uint8_t *)&F.l9), ((uint8_t *)&gm_l32), 96);
                    } else {
                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                        goto gm_fdone;
                    }
                    {
                        memmove(((uint8_t *)&F.l10), ((uint8_t *)&F.l9), 48);
                    }
                    {
                        gm_tbil905j7kv47 t106 = GM_LD(gm_tbil905j7kv47, (((uint8_t *)&F.l9) + 48));
                        gm_tbil905j7kv47 t107;
                        gm_f_one_08qg1op_sso7d0d((void *)&t107, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_add_420lj6o_sso7d0d((void *)&F.l11, (void *)NULL, cx, NULL, &t106, &t107);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_trqfvmjtt4sij t108;
                        gm_f_list_ghuba9i_2_sso7d0d((void *)&t108, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l12 = t108;
                    }
                    {
                        void * t109 = (void *)((uint8_t *)&F.l12);
                        gm_b0_1 t110 = gm_f_push_33sq608_2_sso7d0d((void *)NULL, cx, NULL, t109, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l10)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t111 = (void *)((uint8_t *)&F.l12);
                        gm_b0_1 t112 = gm_f_push_33sq608_2_sso7d0d((void *)NULL, cx, NULL, t111, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l11)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    gm_b16_8 t113 = gm_l2;
                    gm_l13 = t113;
                    gm_l14 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t114 = gm_l14;
                            uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                            uint8_t t116 = (t114 < t115);
                            if (!t116) {
                                goto gm_lb19;
                            }
                            {
                                void * t117 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                uint64_t t118 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                uint64_t t119 = gm_l14;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l15), (((uint8_t *)t117) + (uintptr_t)t119 * 136), 136);
                                        {
                                            {
                                                uint8_t t120 = GM_LD(uint8_t, (((uint8_t *)&F.l15) + 0));
                                                uint8_t t121 = (uint8_t)(t120 == ((uint8_t)1ULL));
                                                if (!t121) {
                                                    goto gm_lb25;
                                                }
                                                {
                                                    memmove(((uint8_t *)&F.l16), ((((uint8_t *)&F.l15) + 8) + 8), 104);
                                                }
                                                uint8_t t122 = GM_LD(uint8_t, (((uint8_t *)&F.l16) + 0));
                                                uint8_t t123 = (uint8_t)(t122 == ((uint8_t)7ULL));
                                                if (!t123) {
                                                    goto gm_lb25;
                                                }
                                                {
                                                    memmove(((uint8_t *)&F.l17), (((uint8_t *)&F.l16) + 8), 48);
                                                }
                                                {
                                                    memmove(((uint8_t *)&F.l18), ((((uint8_t *)&F.l16) + 8) + 48), 48);
                                                }
                                                {
                                                    void * t124 = (void *)((uint8_t *)&F.l12);
                                                    gm_b0_1 t125 = gm_f_push_33sq608_2_sso7d0d((void *)NULL, cx, NULL, t124, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l17)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                {
                                                    void * t126 = (void *)((uint8_t *)&F.l12);
                                                    gm_tbil905j7kv47 t127 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l18));
                                                    gm_tbil905j7kv47 t128;
                                                    gm_f_one_08qg1op_sso7d0d((void *)&t128, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tbil905j7kv47 t129;
                                                    gm_f_add_420lj6o_sso7d0d((void *)&t129, (void *)NULL, cx, NULL, &t127, &t128);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_b0_1 t130 = gm_f_push_33sq608_2_sso7d0d((void *)NULL, cx, NULL, t126, &t129);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb24;
                                            }
gm_lb25:;
                                        }
gm_lb24:;
                                        goto gm_lb22;
                                    }
gm_lb23:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 273, 13);
                                }
gm_lb22:;
                            }
gm_lb21:;
                            uint64_t t131 = gm_l14;
                            uint64_t t132 = (uint64_t)((uint64_t)t131 + (uint64_t)((uint64_t)1ULL));
                            gm_l14 = t132;
                        }
                    }
gm_lb19:;
                    gm_b16_8 t133 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                    gm_closure t134 = ((gm_closure){GM_PTR_TAG(gm_f_fn_m65hk6r), NULL, cx});
                    gm_f_sort_by_sbaob8l(t133, t134);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    {
                        gm_trqfvmjtt4sij t135;
                        gm_f_list_ghuba9i_2_sso7d0d((void *)&t135, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l19 = t135;
                    }
                    gm_b16_8 t136 = GM_LD(gm_b16_8, ((uint8_t *)&F.l12));
                    gm_l20 = t136;
                    gm_l21 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t137 = gm_l21;
                            uint64_t t138 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            uint8_t t139 = (t137 < t138);
                            if (!t139) {
                                goto gm_lb26;
                            }
                            {
                                void * t140 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                uint64_t t141 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                uint64_t t142 = gm_l21;
                                {
                                    {
                                        memmove(((uint8_t *)&F.l22), (((uint8_t *)t140) + (uintptr_t)t142 * 48), 48);
                                        uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                        uint8_t t144 = ((t143 == ((uint64_t)0ULL)));
                                        if (t144) {
                                            gm_l33 = ((uint8_t)1);
                                        } else {
                                            void * t145 = GM_LD(void *, ((uint8_t *)&F.l19));
                                            uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                            uint64_t t147 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                            uint64_t x150 = t147;
                                            uint64_t r148 = (uint64_t)(x150 - ((uint64_t)1ULL)); bool o149 = r148 > x150;
                                            if (o149) gm_trap("integer overflow in `-`", gm_src8lmgjh8bsvgp, 282, 42);
                                            uint64_t t151 = r148;
                                            if ((uintptr_t)t151 >= (uintptr_t)(t146)) gm_trap_index((uintptr_t)t151, t146, gm_src8lmgjh8bsvgp, 282, 37);
                                            int32_t t152 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)(((uint8_t *)t145) + (uintptr_t)t151 * 48)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)));
                                            uint8_t t153 = (!(t152 == ((int32_t)0LL)));
                                            gm_l33 = t153;
                                        }
                                        uint8_t t154 = gm_l33;
                                        if (t154) {
                                            void * t155 = (void *)((uint8_t *)&F.l19);
                                            gm_b0_1 t156 = gm_f_push_33sq608_2_sso7d0d((void *)NULL, cx, NULL, t155, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l22)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb29;
                                    }
gm_lb30:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 281, 13);
                                }
gm_lb29:;
                            }
gm_lb28:;
                            uint64_t t157 = gm_l21;
                            uint64_t t158 = (uint64_t)((uint64_t)t157 + (uint64_t)((uint64_t)1ULL));
                            gm_l21 = t158;
                        }
                    }
gm_lb26:;
                    gm_l24 = ((uint64_t)1ULL);
                    uint64_t t159 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                    gm_l23 = t159;
                    {
                        for (;;) {
                            uint64_t t160 = gm_l24;
                            uint64_t t161 = gm_l23;
                            uint8_t t162 = (t160 < t161);
                            if (!t162) {
                                goto gm_lb31;
                            }
                            {
                                {
                                    {
                                        uint64_t t163 = gm_l24;
                                        gm_l25 = t163;
                                        {
                                            void * t164 = GM_LD(void *, ((uint8_t *)&F.l19));
                                            uint64_t t165 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                            uint64_t t166 = gm_l25;
                                            uint64_t x169 = t166;
                                            uint64_t r167 = (uint64_t)(x169 - ((uint64_t)1ULL)); bool o168 = r167 > x169;
                                            if (o168) gm_trap("integer overflow in `-`", gm_src8lmgjh8bsvgp, 285, 27);
                                            uint64_t t170 = r167;
                                            if ((uintptr_t)t170 >= (uintptr_t)(t165)) gm_trap_index((uintptr_t)t170, t165, gm_src8lmgjh8bsvgp, 285, 22);
                                            memmove(((uint8_t *)&F.l26), (((uint8_t *)t164) + (uintptr_t)t170 * 48), 48);
                                        }
                                        {
                                            void * t171 = GM_LD(void *, ((uint8_t *)&F.l19));
                                            uint64_t t172 = GM_LD(uint64_t, (((uint8_t *)&F.l19) + 8));
                                            uint64_t t173 = gm_l25;
                                            if ((uintptr_t)t173 >= (uintptr_t)(t172)) gm_trap_index((uintptr_t)t173, t172, gm_src8lmgjh8bsvgp, 286, 22);
                                            memmove(((uint8_t *)&F.l27), (((uint8_t *)t171) + (uintptr_t)t173 * 48), 48);
                                        }
                                        {
                                            {
                                                {
                                                    int32_t t174 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l26)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l10)));
                                                    uint8_t t175 = (t174 >= ((int32_t)0LL));
                                                    if (!t175) {
                                                        goto gm_lb37;
                                                    }
                                                }
                                                {
                                                    int32_t t176 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l27)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l11)));
                                                    uint8_t t177 = (t176 <= ((int32_t)0LL));
                                                    if (!t177) {
                                                        goto gm_lb37;
                                                    }
                                                }
                                                {
                                                    int32_t t178 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l26)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l27)));
                                                    uint8_t t179 = (t178 < ((int32_t)0LL));
                                                    if (!t179) {
                                                        goto gm_lb37;
                                                    }
                                                }
                                                {
                                                    void * t180 = (void *)((uint8_t *)&F.l3);
                                                    gm_tbil905j7kv47 t181 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l26));
                                                    gm_tbil905j7kv47 t182 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l27));
                                                    gm_tbil905j7kv47 t183;
                                                    gm_f_one_08qg1op_sso7d0d((void *)&t183, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_tbil905j7kv47 t184;
                                                    gm_f_sub_pktm5cr_sso7d0d((void *)&t184, (void *)NULL, cx, NULL, &t182, &t183);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_t5sshbe29di0m t185;
                                                    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t185 + 0), t181);
                                                    GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t185 + 48), t184);
                                                    gm_t3p8vkc54eco6 t186;
                                                    GM_ST(uint8_t, (uint8_t *)&t186 + 1, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&t186 + 2, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&t186 + 4, 0);
                                                    GM_ST(uint8_t, ((uint8_t *)&t186 + 0), ((uint8_t)7ULL));
                                                    GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&t186 + 8), t185);
                                                    gm_b0_1 t187 = gm_f_push_95uqvlq_sso7d0d((void *)NULL, cx, NULL, t180, &t186);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                goto gm_lb36;
                                            }
gm_lb37:;
                                        }
gm_lb36:;
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 284, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t188 = gm_l24;
                            uint64_t t189 = (uint64_t)((uint64_t)t188 + (uint64_t)((uint64_t)1ULL));
                            gm_l24 = t189;
                        }
                    }
gm_lb31:;
                    goto gm_lb1;
                }
gm_lb18:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 242, 5);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t190 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t190);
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_alternatives_r0dto2k(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_alternatives_r0dto2k F;
    void * gm_l0; /* s */
    void * gm_l1; /* p */
    gm_b16_8 gm_l2; /* ps */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    void * gm_l6; /* q */
    GM_STACK_CHECK(&F, 347u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t9 = gm_l1;
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)10ULL));
            if (!t11) {
                goto gm_lb2;
            }
            gm_b16_8 t12 = GM_LD(gm_b16_8, ((((uint8_t *)t9) + 8) + 8));
            gm_l2 = t12;
            gm_trqfvmjtt4sij t13;
            gm_f_list_99597qp((void *)&t13, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l3 = t13;
            gm_b16_8 t14 = gm_l2;
            gm_l4 = t14;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t15 = gm_l5;
                    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t17 = (t15 < t16);
                    if (!t17) {
                        goto gm_lb3;
                    }
                    {
                        void * t18 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t20 = gm_l5;
                        {
                            {
                                void * t21 = GM_LD(void *, (((uint8_t *)t18) + (uintptr_t)t20 * 8));
                                gm_l6 = t21;
                                void * t22 = (void *)((uint8_t *)&F.l3);
                                void * t23 = gm_l0;
                                void * t24 = gm_l6;
                                gm_b16_8 t25 = gm_f_alternatives_r0dto2k((void *)NULL, cx, NULL, t23, t24);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
                                gm_b0_1 t27 = gm_f_extend_eht4gub((void *)NULL, cx, NULL, t22, t26);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 143, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t28 = gm_l5;
                    uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t29;
                }
            }
gm_lb3:;
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            F.ret = t30;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t31 = gm_l0;
    void * t32 = gm_l1;
    gm_b16_8 t33 = gm_f_lower_product_5gakcnb((void *)NULL, cx, NULL, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t33;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_alternatives_r0dto2k_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_alternatives_r0dto2k F;
    void * gm_l0; /* s */
    void * gm_l1; /* p */
    gm_b16_8 gm_l2; /* ps */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    void * gm_l6; /* q */
    GM_STACK_CHECK(&F, 347u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    {
        {
            void * t9 = gm_l1;
            uint8_t t10 = GM_LD(uint8_t, ((((uint8_t *)t9) + 8) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)10ULL));
            if (!t11) {
                goto gm_lb2;
            }
            gm_b16_8 t12 = GM_LD(gm_b16_8, ((((uint8_t *)t9) + 8) + 8));
            gm_l2 = t12;
            gm_trqfvmjtt4sij t13;
            gm_f_list_99597qp_sso7d0d((void *)&t13, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            F.l3 = t13;
            gm_b16_8 t14 = gm_l2;
            gm_l4 = t14;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t15 = gm_l5;
                    uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t17 = (t15 < t16);
                    if (!t17) {
                        goto gm_lb3;
                    }
                    {
                        void * t18 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t20 = gm_l5;
                        {
                            {
                                void * t21 = GM_LD(void *, (((uint8_t *)t18) + (uintptr_t)t20 * 8));
                                gm_l6 = t21;
                                void * t22 = (void *)((uint8_t *)&F.l3);
                                void * t23 = gm_l0;
                                void * t24 = gm_l6;
                                gm_b16_8 t25 = gm_f_alternatives_r0dto2k_sso7d0d((void *)NULL, cx, NULL, t23, t24);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_b16_8 t26 = GM_LD(gm_b16_8, ((uint8_t *)&t25));
                                gm_b0_1 t27 = gm_f_extend_eht4gub_sso7d0d((void *)NULL, cx, NULL, t22, t26);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 143, 9);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t28 = gm_l5;
                    uint64_t t29 = (uint64_t)((uint64_t)t28 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t29;
                }
            }
gm_lb3:;
            gm_b16_8 t30 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
            F.ret = t30;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t31 = gm_l0;
    void * t32 = gm_l1;
    gm_b16_8 t33 = gm_f_lower_product_5gakcnb_sso7d0d((void *)NULL, cx, NULL, t31, t32);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    F.ret = t33;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_check_match_mj577a4(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_check_match_mj577a4 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* pats */
    gm_b16_8 gm_l3; /* guarded */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    void * gm_l9; /* p */
    gm_b16_8 gm_l10; /* alts */
    uint8_t gm_l11; /* any_useful */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_th2lqbo77pvsc gm_l21; /* missing */
    gm_toceffb697p0u gm_l22; /* present_only */
    gm_b16_8 gm_l23; /* w */
    gm_b16_8 gm_l24; /* m */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    void * gm_l27; /* p */
    gm_tl874t2atnlh3 gm_l28; /* at */
    GM_STACK_CHECK(&F, 1555u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t22qobfhrnoif gm_l29;
    uint8_t gm_l30;
    gm_th2lqbo77pvsc gm_l31;
    gm_th2lqbo77pvsc gm_l32;
    gm_toceffb697p0u gm_l33;
    {
        gm_trqfvmjtt4sij t29;
        gm_f_list_furncbs((void *)&t29, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t29;
    }
    {
        gm_trqfvmjtt4sij t30;
        gm_f_list_5dhgg4i((void *)&t30, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t30;
    }
    gm_b16_8 t31 = gm_l2;
    gm_l6 = t31;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l7;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb1;
            }
            {
                uint64_t t35 = gm_l7;
                void * t36 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t38 = gm_l7;
                void * t39 = GM_LD(void *, (((uint8_t *)t36) + (uintptr_t)t38 * 8));
                gm_t22qobfhrnoif t40;
                GM_ST(uint64_t, ((uint8_t *)&t40 + 0), t35);
                GM_ST(void *, ((uint8_t *)&t40 + 8), t39);
                gm_l29 = t40;
                {
                    {
                        uint64_t t41 = GM_LD(uint64_t, ((uint8_t *)&gm_l29));
                        gm_l8 = t41;
                        void * t42 = GM_LD(void *, (((uint8_t *)&gm_l29) + 8));
                        gm_l9 = t42;
                        void * t43 = gm_l0;
                        void * t44 = gm_l9;
                        gm_b16_8 t45 = gm_f_alternatives_r0dto2k((void *)NULL, cx, NULL, t43, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l10 = t45;
                        gm_l11 = ((uint8_t)0);
                        gm_b16_8 t46 = gm_l10;
                        gm_l12 = t46;
                        gm_l13 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t47 = gm_l13;
                                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint8_t t49 = (t47 < t48);
                                if (!t49) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t50 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint64_t t52 = gm_l13;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l14), (((uint8_t *)t50) + (uintptr_t)t52 * 136), 136);
                                            }
                                            {
                                                gm_trqfvmjtt4sij t53;
                                                gm_f_list_99597qp((void *)&t53, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                F.l15 = t53;
                                            }
                                            {
                                                void * t54 = (void *)((uint8_t *)&F.l15);
                                                gm_b0_1 t55 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t54, &(*(gm_t6lbkknhq90g4 *)((uint8_t *)&F.l14)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            {
                                                void * t56 = gm_l0;
                                                gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                                                gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                                                gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                                                gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&t59));
                                                gm_f_useful_ge1iad5((void *)&gm_l31, (void *)NULL, cx, NULL, t56, t58, t60);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            {
                                                {
                                                    uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                                    if (t61) {
                                                        goto gm_lb12;
                                                    }
                                                    gm_l30 = ((uint8_t)0);
                                                    goto gm_lb11;
                                                }
gm_lb12:;
                                                {
                                                    gm_l30 = ((uint8_t)1);
                                                    goto gm_lb11;
                                                }
gm_lb13:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 58, 16);
                                            }
gm_lb11:;
                                            uint8_t t62 = gm_l30;
                                            if (t62) {
                                                gm_l11 = ((uint8_t)1);
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 55, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t63 = gm_l13;
                                uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                                gm_l13 = t64;
                            }
                        }
gm_lb6:;
                        uint8_t t65 = gm_l11;
                        uint8_t t66 = (uint8_t)!t65;
                        if (t66) {
                            void * t67 = (void *)((uint8_t *)&F.l5);
                            uint64_t t68 = gm_l8;
                            gm_b0_1 t69 = gm_f_push_ucgmlo2((void *)NULL, cx, NULL, t67, t68);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t70 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t72 = gm_l8;
                        if ((uintptr_t)t72 >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)t72, t71, gm_src8lmgjh8bsvgp, 61, 16);
                        uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)t70) + (uintptr_t)t72 * 1));
                        uint8_t t74 = (uint8_t)!t73;
                        if (t74) {
                            gm_b16_8 t75 = gm_l10;
                            gm_l16 = t75;
                            gm_l17 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t76 = gm_l17;
                                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint8_t t78 = (t76 < t77);
                                    if (!t78) {
                                        goto gm_lb14;
                                    }
                                    {
                                        void * t79 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                        uint64_t t81 = gm_l17;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l18), (((uint8_t *)t79) + (uintptr_t)t81 * 136), 136);
                                                }
                                                {
                                                    gm_trqfvmjtt4sij t82;
                                                    gm_f_list_99597qp((void *)&t82, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l19 = t82;
                                                }
                                                {
                                                    void * t83 = (void *)((uint8_t *)&F.l19);
                                                    gm_b0_1 t84 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t83, &(*(gm_t6lbkknhq90g4 *)((uint8_t *)&F.l18)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                void * t85 = (void *)((uint8_t *)&F.l4);
                                                gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                                                gm_b0_1 t87 = gm_f_push_s94euqb((void *)NULL, cx, NULL, t85, t86);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb17;
                                            }
gm_lb18:;
                                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 62, 13);
                                        }
gm_lb17:;
                                    }
gm_lb16:;
                                    uint64_t t88 = gm_l17;
                                    uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                                    gm_l17 = t89;
                                }
                            }
gm_lb14:;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 52, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t90 = gm_l7;
            uint64_t t91 = (uint64_t)((uint64_t)t90 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t91;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t92;
        gm_f_list_99597qp((void *)&t92, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l20 = t92;
    }
    {
        void * t93 = (void *)((uint8_t *)&F.l20);
        gm_t88rcucg1b7uk t94 = gm_l1;
        gm_t6lbkknhq90g4 t95;
        memset(&t95, 0, sizeof t95);
        GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t95 + 8), t94);
        gm_b0_1 t96 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t93, &t95);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memset(&gm_l21, 0, sizeof gm_l21);
    }
    gm_toceffb697p0u t97;
    memset(&t97, 0, sizeof t97);
    gm_l22 = t97;
    {
        {
            {
                void * t98 = gm_l0;
                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
                gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
                gm_f_useful_ge1iad5((void *)&gm_l32, (void *)NULL, cx, NULL, t98, t100, t102);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t103 = (uint8_t)((((uint8_t *)&gm_l32))[16] != 0);
            if (!t103) {
                goto gm_lb20;
            }
            gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l32));
            gm_l23 = t104;
            void * t105 = gm_l0;
            void * t106 = GM_LD(void *, ((uint8_t *)&gm_l23));
            uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t107)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t107, gm_src8lmgjh8bsvgp, 74, 31);
            void * t108 = (void *)(((uint8_t *)t106) + (uintptr_t)((uint64_t)0ULL) * 136);
            gm_b16_8 t109 = gm_f_show_witness_fmsa425((void *)NULL, cx, NULL, t105, t108);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l24 = t109;
            {
                gm_b16_8 t110 = gm_l24;
                GM_ST(uint8_t, (uint8_t *)&gm_l21 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l21 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l21 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l21), t110);
                ((uint8_t *)&gm_l21)[16] = 1;
            }
            gm_b16_8 t111 = gm_l24;
            gm_b16_8 t112;
            GM_ST(void *, (uint8_t *)&t112, (void *)(gm_squedv51820an));
            GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(4));
            uint8_t t113 = gm_f_has_word_n4uc7oo(t111, t112);
            if (t113) {
                gm_b16_8 t114 = gm_l2;
                gm_l25 = t114;
                gm_l26 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t115 = gm_l26;
                        uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                        uint8_t t117 = (t115 < t116);
                        if (!t117) {
                            goto gm_lb21;
                        }
                        {
                            void * t118 = GM_LD(void *, ((uint8_t *)&gm_l25));
                            uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                            uint64_t t120 = gm_l26;
                            {
                                {
                                    void * t121 = GM_LD(void *, (((uint8_t *)t118) + (uintptr_t)t120 * 8));
                                    gm_l27 = t121;
                                    {
                                        {
                                            void * t122 = gm_l27;
                                            gm_toceffb697p0u t123 = gm_f_nested_present_binding_r48665i(t122, ((uint8_t)1));
                                            gm_l33 = t123;
                                            uint8_t t124 = (uint8_t)((((uint8_t *)&gm_l33))[12] != 0);
                                            if (!t124) {
                                                goto gm_lb27;
                                            }
                                            gm_tl874t2atnlh3 t125 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l33));
                                            gm_l28 = t125;
                                            gm_tl874t2atnlh3 t126 = gm_l28;
                                            gm_toceffb697p0u t127;
                                            GM_ST(uint8_t, (uint8_t *)&t127 + 13, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t127 + 14, 0);
                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t127), t126);
                                            ((uint8_t *)&t127)[12] = 1;
                                            gm_l22 = t127;
                                            goto gm_lb21;
                                        }
gm_lb27:;
                                    }
gm_lb26:;
                                    goto gm_lb24;
                                }
gm_lb25:;
                                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 77, 13);
                            }
gm_lb24:;
                        }
gm_lb23:;
                        uint64_t t128 = gm_l26;
                        uint64_t t129 = (uint64_t)((uint64_t)t128 + (uint64_t)((uint64_t)1ULL));
                        gm_l26 = t129;
                    }
                }
gm_lb21:;
            }
            goto gm_lb19;
        }
gm_lb20:;
    }
gm_lb19:;
    {
        gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_toceffb697p0u t131 = gm_l22;
        gm_th2lqbo77pvsc t132 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l21));
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_tqs4ilbobv1qq *)gm_out) + 0), t132);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tqs4ilbobv1qq *)gm_out) + 24), t130);
        GM_ST(gm_toceffb697p0u, ((uint8_t *)&(*(gm_tqs4ilbobv1qq *)gm_out) + 40), t131);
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
__attribute__((aligned(4))) void gm_f_check_match_mj577a4_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, gm_b16_8 a2, gm_b16_8 a3) {
    struct gm_fr_check_match_mj577a4 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    gm_b16_8 gm_l2; /* pats */
    gm_b16_8 gm_l3; /* guarded */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    uint64_t gm_l8; /* i */
    void * gm_l9; /* p */
    gm_b16_8 gm_l10; /* alts */
    uint8_t gm_l11; /* any_useful */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_b16_8 gm_l16; /* <tmp> */
    uint64_t gm_l17; /* <tmp> */
    gm_th2lqbo77pvsc gm_l21; /* missing */
    gm_toceffb697p0u gm_l22; /* present_only */
    gm_b16_8 gm_l23; /* w */
    gm_b16_8 gm_l24; /* m */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    void * gm_l27; /* p */
    gm_tl874t2atnlh3 gm_l28; /* at */
    GM_STACK_CHECK(&F, 1555u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_l3 = a3;
    gm_t22qobfhrnoif gm_l29;
    uint8_t gm_l30;
    gm_th2lqbo77pvsc gm_l31;
    gm_th2lqbo77pvsc gm_l32;
    gm_toceffb697p0u gm_l33;
    {
        gm_trqfvmjtt4sij t29;
        gm_f_list_furncbs_sso7d0d((void *)&t29, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l4 = t29;
    }
    {
        gm_trqfvmjtt4sij t30;
        gm_f_list_5dhgg4i_sso7d0d((void *)&t30, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t30;
    }
    gm_b16_8 t31 = gm_l2;
    gm_l6 = t31;
    gm_l7 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t32 = gm_l7;
            uint64_t t33 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
            uint8_t t34 = (t32 < t33);
            if (!t34) {
                goto gm_lb1;
            }
            {
                uint64_t t35 = gm_l7;
                void * t36 = GM_LD(void *, ((uint8_t *)&gm_l6));
                uint64_t t37 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint64_t t38 = gm_l7;
                void * t39 = GM_LD(void *, (((uint8_t *)t36) + (uintptr_t)t38 * 8));
                gm_t22qobfhrnoif t40;
                GM_ST(uint64_t, ((uint8_t *)&t40 + 0), t35);
                GM_ST(void *, ((uint8_t *)&t40 + 8), t39);
                gm_l29 = t40;
                {
                    {
                        uint64_t t41 = GM_LD(uint64_t, ((uint8_t *)&gm_l29));
                        gm_l8 = t41;
                        void * t42 = GM_LD(void *, (((uint8_t *)&gm_l29) + 8));
                        gm_l9 = t42;
                        void * t43 = gm_l0;
                        void * t44 = gm_l9;
                        gm_b16_8 t45 = gm_f_alternatives_r0dto2k_sso7d0d((void *)NULL, cx, NULL, t43, t44);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l10 = t45;
                        gm_l11 = ((uint8_t)0);
                        gm_b16_8 t46 = gm_l10;
                        gm_l12 = t46;
                        gm_l13 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t47 = gm_l13;
                                uint64_t t48 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                uint8_t t49 = (t47 < t48);
                                if (!t49) {
                                    goto gm_lb6;
                                }
                                {
                                    void * t50 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                    uint64_t t51 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                    uint64_t t52 = gm_l13;
                                    {
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l14), (((uint8_t *)t50) + (uintptr_t)t52 * 136), 136);
                                            }
                                            {
                                                gm_trqfvmjtt4sij t53;
                                                gm_f_list_99597qp_sso7d0d((void *)&t53, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                F.l15 = t53;
                                            }
                                            {
                                                void * t54 = (void *)((uint8_t *)&F.l15);
                                                gm_b0_1 t55 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t54, &(*(gm_t6lbkknhq90g4 *)((uint8_t *)&F.l14)));
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            {
                                                void * t56 = gm_l0;
                                                gm_b16_8 t57 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                                                gm_b16_8 t58 = GM_LD(gm_b16_8, ((uint8_t *)&t57));
                                                gm_b16_8 t59 = GM_LD(gm_b16_8, ((uint8_t *)&F.l15));
                                                gm_b16_8 t60 = GM_LD(gm_b16_8, ((uint8_t *)&t59));
                                                gm_f_useful_ge1iad5_sso7d0d((void *)&gm_l31, (void *)NULL, cx, NULL, t56, t58, t60);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                            }
                                            {
                                                {
                                                    uint8_t t61 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                                    if (t61) {
                                                        goto gm_lb12;
                                                    }
                                                    gm_l30 = ((uint8_t)0);
                                                    goto gm_lb11;
                                                }
gm_lb12:;
                                                {
                                                    gm_l30 = ((uint8_t)1);
                                                    goto gm_lb11;
                                                }
gm_lb13:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 58, 16);
                                            }
gm_lb11:;
                                            uint8_t t62 = gm_l30;
                                            if (t62) {
                                                gm_l11 = ((uint8_t)1);
                                            }
                                            goto gm_lb9;
                                        }
gm_lb10:;
                                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 55, 9);
                                    }
gm_lb9:;
                                }
gm_lb8:;
                                uint64_t t63 = gm_l13;
                                uint64_t t64 = (uint64_t)((uint64_t)t63 + (uint64_t)((uint64_t)1ULL));
                                gm_l13 = t64;
                            }
                        }
gm_lb6:;
                        uint8_t t65 = gm_l11;
                        uint8_t t66 = (uint8_t)!t65;
                        if (t66) {
                            void * t67 = (void *)((uint8_t *)&F.l5);
                            uint64_t t68 = gm_l8;
                            gm_b0_1 t69 = gm_f_push_ucgmlo2_sso7d0d((void *)NULL, cx, NULL, t67, t68);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t70 = GM_LD(void *, ((uint8_t *)&gm_l3));
                        uint64_t t71 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                        uint64_t t72 = gm_l8;
                        if ((uintptr_t)t72 >= (uintptr_t)(t71)) gm_trap_index((uintptr_t)t72, t71, gm_src8lmgjh8bsvgp, 61, 16);
                        uint8_t t73 = GM_LD(uint8_t, (((uint8_t *)t70) + (uintptr_t)t72 * 1));
                        uint8_t t74 = (uint8_t)!t73;
                        if (t74) {
                            gm_b16_8 t75 = gm_l10;
                            gm_l16 = t75;
                            gm_l17 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t76 = gm_l17;
                                    uint64_t t77 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                    uint8_t t78 = (t76 < t77);
                                    if (!t78) {
                                        goto gm_lb14;
                                    }
                                    {
                                        void * t79 = GM_LD(void *, ((uint8_t *)&gm_l16));
                                        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l16) + 8));
                                        uint64_t t81 = gm_l17;
                                        {
                                            {
                                                {
                                                    memmove(((uint8_t *)&F.l18), (((uint8_t *)t79) + (uintptr_t)t81 * 136), 136);
                                                }
                                                {
                                                    gm_trqfvmjtt4sij t82;
                                                    gm_f_list_99597qp_sso7d0d((void *)&t82, (void *)NULL, cx, NULL);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    F.l19 = t82;
                                                }
                                                {
                                                    void * t83 = (void *)((uint8_t *)&F.l19);
                                                    gm_b0_1 t84 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t83, &(*(gm_t6lbkknhq90g4 *)((uint8_t *)&F.l18)));
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                void * t85 = (void *)((uint8_t *)&F.l4);
                                                gm_b16_8 t86 = GM_LD(gm_b16_8, ((uint8_t *)&F.l19));
                                                gm_b0_1 t87 = gm_f_push_s94euqb_sso7d0d((void *)NULL, cx, NULL, t85, t86);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb17;
                                            }
gm_lb18:;
                                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 62, 13);
                                        }
gm_lb17:;
                                    }
gm_lb16:;
                                    uint64_t t88 = gm_l17;
                                    uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                                    gm_l17 = t89;
                                }
                            }
gm_lb14:;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 52, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t90 = gm_l7;
            uint64_t t91 = (uint64_t)((uint64_t)t90 + (uint64_t)((uint64_t)1ULL));
            gm_l7 = t91;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t92;
        gm_f_list_99597qp_sso7d0d((void *)&t92, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l20 = t92;
    }
    {
        void * t93 = (void *)((uint8_t *)&F.l20);
        gm_t88rcucg1b7uk t94 = gm_l1;
        gm_t6lbkknhq90g4 t95;
        memset(&t95, 0, sizeof t95);
        GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t95 + 8), t94);
        gm_b0_1 t96 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t93, &t95);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        memset(&gm_l21, 0, sizeof gm_l21);
    }
    gm_toceffb697p0u t97;
    memset(&t97, 0, sizeof t97);
    gm_l22 = t97;
    {
        {
            {
                void * t98 = gm_l0;
                gm_b16_8 t99 = GM_LD(gm_b16_8, ((uint8_t *)&F.l4));
                gm_b16_8 t100 = GM_LD(gm_b16_8, ((uint8_t *)&t99));
                gm_b16_8 t101 = GM_LD(gm_b16_8, ((uint8_t *)&F.l20));
                gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
                gm_f_useful_ge1iad5_sso7d0d((void *)&gm_l32, (void *)NULL, cx, NULL, t98, t100, t102);
                if (gm_unw.kind) {
                    goto gm_lad;
                }
            }
            uint8_t t103 = (uint8_t)((((uint8_t *)&gm_l32))[16] != 0);
            if (!t103) {
                goto gm_lb20;
            }
            gm_b16_8 t104 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l32));
            gm_l23 = t104;
            void * t105 = gm_l0;
            void * t106 = GM_LD(void *, ((uint8_t *)&gm_l23));
            uint64_t t107 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
            if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t107)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t107, gm_src8lmgjh8bsvgp, 74, 31);
            void * t108 = (void *)(((uint8_t *)t106) + (uintptr_t)((uint64_t)0ULL) * 136);
            gm_b16_8 t109 = gm_f_show_witness_fmsa425_sso7d0d((void *)NULL, cx, NULL, t105, t108);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_l24 = t109;
            {
                gm_b16_8 t110 = gm_l24;
                GM_ST(uint8_t, (uint8_t *)&gm_l21 + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&gm_l21 + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&gm_l21 + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&gm_l21), t110);
                ((uint8_t *)&gm_l21)[16] = 1;
            }
            gm_b16_8 t111 = gm_l24;
            gm_b16_8 t112;
            GM_ST(void *, (uint8_t *)&t112, (void *)(gm_squedv51820an));
            GM_ST(uintptr_t, (uint8_t *)&t112 + 8, (uintptr_t)(4));
            uint8_t t113 = gm_f_has_word_n4uc7oo(t111, t112);
            if (t113) {
                gm_b16_8 t114 = gm_l2;
                gm_l25 = t114;
                gm_l26 = ((uint64_t)0ULL);
                {
                    for (;;) {
                        uint64_t t115 = gm_l26;
                        uint64_t t116 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                        uint8_t t117 = (t115 < t116);
                        if (!t117) {
                            goto gm_lb21;
                        }
                        {
                            void * t118 = GM_LD(void *, ((uint8_t *)&gm_l25));
                            uint64_t t119 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                            uint64_t t120 = gm_l26;
                            {
                                {
                                    void * t121 = GM_LD(void *, (((uint8_t *)t118) + (uintptr_t)t120 * 8));
                                    gm_l27 = t121;
                                    {
                                        {
                                            void * t122 = gm_l27;
                                            gm_toceffb697p0u t123 = gm_f_nested_present_binding_r48665i(t122, ((uint8_t)1));
                                            gm_l33 = t123;
                                            uint8_t t124 = (uint8_t)((((uint8_t *)&gm_l33))[12] != 0);
                                            if (!t124) {
                                                goto gm_lb27;
                                            }
                                            gm_tl874t2atnlh3 t125 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l33));
                                            gm_l28 = t125;
                                            gm_tl874t2atnlh3 t126 = gm_l28;
                                            gm_toceffb697p0u t127;
                                            GM_ST(uint8_t, (uint8_t *)&t127 + 13, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t127 + 14, 0);
                                            GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t127), t126);
                                            ((uint8_t *)&t127)[12] = 1;
                                            gm_l22 = t127;
                                            goto gm_lb21;
                                        }
gm_lb27:;
                                    }
gm_lb26:;
                                    goto gm_lb24;
                                }
gm_lb25:;
                                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 77, 13);
                            }
gm_lb24:;
                        }
gm_lb23:;
                        uint64_t t128 = gm_l26;
                        uint64_t t129 = (uint64_t)((uint64_t)t128 + (uint64_t)((uint64_t)1ULL));
                        gm_l26 = t129;
                    }
                }
gm_lb21:;
            }
            goto gm_lb19;
        }
gm_lb20:;
    }
gm_lb19:;
    {
        gm_b16_8 t130 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
        gm_toceffb697p0u t131 = gm_l22;
        gm_th2lqbo77pvsc t132 = GM_LD(gm_th2lqbo77pvsc, ((uint8_t *)&gm_l21));
        GM_ST(gm_th2lqbo77pvsc, ((uint8_t *)&(*(gm_tqs4ilbobv1qq *)gm_out) + 0), t132);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_tqs4ilbobv1qq *)gm_out) + 24), t130);
        GM_ST(gm_toceffb697p0u, ((uint8_t *)&(*(gm_tqs4ilbobv1qq *)gm_out) + 40), t131);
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
inline __attribute__((aligned(4))) uint8_t gm_f_column_covers_gn61qhr(gm_b16_8 a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_column_covers_gn61qhr F;
    gm_b16_8 gm_l0; /* column */
    void * gm_l1; /* c */
    gm_b16_8 gm_l2; /* <tmp> */
    uint64_t gm_l3; /* <tmp> */
    GM_STACK_CHECK(&F, 142u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 t9 = gm_l0;
    gm_l2 = t9;
    gm_l3 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t10 = gm_l3;
            uint64_t t11 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
            uint8_t t12 = (t10 < t11);
            if (!t12) {
                goto gm_lb1;
            }
            {
                void * t13 = GM_LD(void *, ((uint8_t *)&gm_l2));
                uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                uint64_t t15 = gm_l3;
                {
                    {
                        memmove(((uint8_t *)&F.l4), (((uint8_t *)t13) + (uintptr_t)t15 * 136), 136);
                        {
                            {
                                uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&F.l4) + 0));
                                uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
                                if (!t17) {
                                    goto gm_lb7;
                                }
                                memmove(((uint8_t *)&F.l5), ((((uint8_t *)&F.l4) + 8) + 8), 104);
                                void * t18 = (void *)((uint8_t *)&F.l5);
                                void * t19 = gm_l1;
                                uint8_t t20 = gm_f_covers_59m49eg(t18, t19);
                                if (!t20) {
                                    goto gm_lb7;
                                }
                                F.ret = ((uint8_t)1);
                                goto gm_fret;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 449, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t21 = gm_l3;
            uint64_t t22 = (uint64_t)((uint64_t)t21 + (uint64_t)((uint64_t)1ULL));
            gm_l3 = t22;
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
inline __attribute__((aligned(4))) uint8_t gm_f_covers_59m49eg(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_covers_59m49eg F;
    void * gm_l0; /* head */
    void * gm_l1; /* c */
    GM_STACK_CHECK(&F, 67u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l6;
    {
        {
            {
                void * t4 = gm_l0;
                uint8_t t5 = GM_LD(uint8_t, (((uint8_t *)t4) + 0));
                uint8_t t6 = (uint8_t)(t5 == ((uint8_t)7ULL));
                if (!t6) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l2), (((uint8_t *)t4) + 8), 48);
                memmove(((uint8_t *)&F.l3), ((((uint8_t *)t4) + 8) + 48), 48);
            }
            {
                void * t7 = gm_l1;
                uint8_t t8 = GM_LD(uint8_t, (((uint8_t *)t7) + 0));
                uint8_t t9 = (uint8_t)(t8 == ((uint8_t)7ULL));
                if (!t9) {
                    goto gm_lb2;
                }
                memmove(((uint8_t *)&F.l4), (((uint8_t *)t7) + 8), 48);
                memmove(((uint8_t *)&F.l5), ((((uint8_t *)t7) + 8) + 48), 48);
            }
            {
                int32_t t10 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l2)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l4)));
                uint8_t t11 = (t10 <= ((int32_t)0LL));
                if (t11) {
                    int32_t t12 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l5)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l3)));
                    uint8_t t13 = (t12 <= ((int32_t)0LL));
                    gm_l6 = t13;
                } else {
                    gm_l6 = ((uint8_t)0);
                }
            }
            uint8_t t14 = gm_l6;
            F.ret = t14;
            goto gm_fret;
        }
gm_lb2:;
    }
gm_lb1:;
    void * t15 = gm_l0;
    void * t16 = gm_l1;
    uint8_t t17 = gm_f_ctor_eq_fhbfduc(t15, t16);
    F.ret = t17;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) uint8_t gm_f_ctor_eq_fhbfduc(void * a0, void * a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_ctor_eq_fhbfduc F;
    void * gm_l0; /* a */
    void * gm_l1; /* b */
    uint8_t gm_l2; /* x */
    uint32_t gm_l3; /* x */
    gm_b16_8 gm_l8; /* x */
    gm_b16_8 gm_l9; /* y */
    GM_STACK_CHECK(&F, 1719u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l10;
    uint8_t gm_l11;
    uint8_t gm_l12;
    uint8_t gm_l13;
    void * t16 = gm_l0;
    {
        {
            uint8_t t17 = GM_LD(uint8_t, (((uint8_t *)t16) + 0));
            uint8_t t18 = (uint8_t)(t17 == ((uint8_t)0ULL));
            if (!t18) {
                goto gm_lb2;
            }
            uint8_t t19 = GM_LD(uint8_t, (((uint8_t *)t16) + 8));
            gm_l2 = t19;
            {
                void * t20 = gm_l1;
                uint8_t t21 = gm_l2;
                gm_t3p8vkc54eco6 t22 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t20));
                uint8_t t23 = GM_LD(uint8_t, (((uint8_t *)&t22) + 0));
                uint8_t t24 = (uint8_t)(t23 == ((uint8_t)0ULL));
                if (t24) {
                    uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&t22) + 8));
                    t24 = (uint8_t)(t25 == t21);
                }
                uint8_t t26 = (uint8_t)(t24);
                gm_t3p8vkc54eco6 t27;
                memset(&t27, 0, sizeof t27);
                GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)0ULL));
                GM_ST(uint8_t, ((uint8_t *)&t27 + 8), t21);
                gm_l10 = t26;
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t28 = GM_LD(uint8_t, (((uint8_t *)t16) + 0));
            uint8_t t29 = (uint8_t)(t28 == ((uint8_t)1ULL));
            if (!t29) {
                goto gm_lb3;
            }
            {
                void * t30 = gm_l1;
                gm_t3p8vkc54eco6 t31 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t30));
                uint8_t t32 = GM_LD(uint8_t, (((uint8_t *)&t31) + 0));
                uint8_t t33 = (uint8_t)((t32 == ((uint8_t)1ULL)));
                gm_t3p8vkc54eco6 t34;
                memset(&t34, 0, sizeof t34);
                GM_ST(uint8_t, ((uint8_t *)&t34 + 0), ((uint8_t)1ULL));
                gm_l10 = t33;
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t16) + 0));
            uint8_t t36 = (uint8_t)(t35 == ((uint8_t)2ULL));
            if (!t36) {
                goto gm_lb4;
            }
            {
                void * t37 = gm_l1;
                gm_t3p8vkc54eco6 t38 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t37));
                uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&t38) + 0));
                uint8_t t40 = (uint8_t)((t39 == ((uint8_t)2ULL)));
                gm_t3p8vkc54eco6 t41;
                memset(&t41, 0, sizeof t41);
                GM_ST(uint8_t, ((uint8_t *)&t41 + 0), ((uint8_t)2ULL));
                gm_l10 = t40;
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)t16) + 0));
            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)3ULL));
            if (!t43) {
                goto gm_lb5;
            }
            {
                void * t44 = gm_l1;
                gm_t3p8vkc54eco6 t45 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t44));
                uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&t45) + 0));
                uint8_t t47 = (uint8_t)((t46 == ((uint8_t)3ULL)));
                gm_t3p8vkc54eco6 t48;
                memset(&t48, 0, sizeof t48);
                GM_ST(uint8_t, ((uint8_t *)&t48 + 0), ((uint8_t)3ULL));
                gm_l10 = t47;
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)t16) + 0));
            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)4ULL));
            if (!t50) {
                goto gm_lb6;
            }
            {
                void * t51 = gm_l1;
                gm_t3p8vkc54eco6 t52 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t51));
                uint8_t t53 = GM_LD(uint8_t, (((uint8_t *)&t52) + 0));
                uint8_t t54 = (uint8_t)((t53 == ((uint8_t)4ULL)));
                gm_t3p8vkc54eco6 t55;
                memset(&t55, 0, sizeof t55);
                GM_ST(uint8_t, ((uint8_t *)&t55 + 0), ((uint8_t)4ULL));
                gm_l10 = t54;
            }
            goto gm_lb1;
        }
gm_lb6:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)t16) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)5ULL));
            if (!t57) {
                goto gm_lb7;
            }
            uint32_t t58 = GM_LD(uint32_t, (((uint8_t *)t16) + 8));
            gm_l3 = t58;
            {
                void * t59 = gm_l1;
                uint32_t t60 = gm_l3;
                gm_t3p8vkc54eco6 t61 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t59));
                uint8_t t62 = GM_LD(uint8_t, (((uint8_t *)&t61) + 0));
                uint8_t t63 = (uint8_t)(t62 == ((uint8_t)5ULL));
                if (t63) {
                    uint32_t t64 = GM_LD(uint32_t, (((uint8_t *)&t61) + 8));
                    t63 = (uint8_t)(t64 == t60);
                }
                uint8_t t65 = (uint8_t)(t63);
                gm_t3p8vkc54eco6 t66;
                memset(&t66, 0, sizeof t66);
                GM_ST(uint8_t, ((uint8_t *)&t66 + 0), ((uint8_t)5ULL));
                GM_ST(uint32_t, ((uint8_t *)&t66 + 8), t60);
                gm_l10 = t65;
            }
            goto gm_lb1;
        }
gm_lb7:;
        {
            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)t16) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)6ULL));
            if (!t68) {
                goto gm_lb8;
            }
            {
                void * t69 = gm_l1;
                gm_t3p8vkc54eco6 t70 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t69));
                uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&t70) + 0));
                uint8_t t72 = (uint8_t)((t71 == ((uint8_t)6ULL)));
                gm_t3p8vkc54eco6 t73;
                memset(&t73, 0, sizeof t73);
                GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)6ULL));
                gm_l10 = t72;
            }
            goto gm_lb1;
        }
gm_lb8:;
        {
            uint8_t t74 = GM_LD(uint8_t, (((uint8_t *)t16) + 0));
            uint8_t t75 = (uint8_t)(t74 == ((uint8_t)7ULL));
            if (!t75) {
                goto gm_lb9;
            }
            {
                memmove(((uint8_t *)&F.l4), (((uint8_t *)t16) + 8), 48);
            }
            {
                memmove(((uint8_t *)&F.l5), ((((uint8_t *)t16) + 8) + 48), 48);
            }
            {
                {
                    {
                        void * t76 = gm_l1;
                        uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)t76) + 0));
                        uint8_t t78 = (uint8_t)(t77 == ((uint8_t)7ULL));
                        if (!t78) {
                            goto gm_lb11;
                        }
                        memmove(((uint8_t *)&F.l6), (((uint8_t *)t76) + 8), 48);
                        memmove(((uint8_t *)&F.l7), ((((uint8_t *)t76) + 8) + 48), 48);
                    }
                    {
                        uint8_t t79 = gm_f_eq_60fjn21(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l4)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l6)));
                        if (t79) {
                            uint8_t t80 = gm_f_eq_60fjn21(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l5)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)));
                            gm_l12 = t80;
                        } else {
                            gm_l12 = ((uint8_t)0);
                        }
                    }
                    uint8_t t81 = gm_l12;
                    gm_l11 = t81;
                    goto gm_lb10;
                }
gm_lb11:;
                gm_l11 = ((uint8_t)0);
            }
gm_lb10:;
            uint8_t t82 = gm_l11;
            gm_l10 = t82;
            goto gm_lb1;
        }
gm_lb9:;
        {
            uint8_t t83 = GM_LD(uint8_t, (((uint8_t *)t16) + 0));
            uint8_t t84 = (uint8_t)(t83 == ((uint8_t)8ULL));
            if (!t84) {
                goto gm_lb12;
            }
            gm_b16_8 t85 = GM_LD(gm_b16_8, (((uint8_t *)t16) + 8));
            gm_l8 = t85;
            {
                {
                    void * t86 = gm_l1;
                    uint8_t t87 = GM_LD(uint8_t, (((uint8_t *)t86) + 0));
                    uint8_t t88 = (uint8_t)(t87 == ((uint8_t)8ULL));
                    if (!t88) {
                        goto gm_lb14;
                    }
                    gm_b16_8 t89 = GM_LD(gm_b16_8, (((uint8_t *)t86) + 8));
                    gm_l9 = t89;
                    gm_b16_8 t90 = gm_l8;
                    gm_b16_8 t91 = gm_l9;
                    uint8_t t92 = (gm_eq0iqiubfm7e(((uint8_t *)&t90), ((uint8_t *)&t91)));
                    gm_l13 = t92;
                    goto gm_lb13;
                }
gm_lb14:;
                gm_l13 = ((uint8_t)0);
            }
gm_lb13:;
            uint8_t t93 = gm_l13;
            gm_l10 = t93;
            goto gm_lb1;
        }
gm_lb12:;
        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 322, 58);
    }
gm_lb1:;
    uint8_t t94 = gm_l10;
    F.ret = t94;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_csguankko4lmhd gm_f_dpat_ty_2ipsk5e(void * a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_dpat_ty_2ipsk5e F;
    void * gm_l0; /* d */
    gm_t88rcucg1b7uk gm_l1; /* t */
    gm_t88rcucg1b7uk gm_l2; /* t */
    GM_STACK_CHECK_SHALLOW(&F, 60u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_t88rcucg1b7uk gm_l3;
    void * t5 = gm_l0;
    {
        {
            uint8_t t6 = GM_LD(uint8_t, (((uint8_t *)t5) + 0));
            uint8_t t7 = (uint8_t)(t6 == ((uint8_t)0ULL));
            if (!t7) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t8 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t5) + 8));
            gm_l1 = t8;
            gm_t88rcucg1b7uk t9 = gm_l1;
            gm_l3 = t9;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t10 = GM_LD(uint8_t, (((uint8_t *)t5) + 0));
            uint8_t t11 = (uint8_t)(t10 == ((uint8_t)1ULL));
            if (!t11) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t12 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t5) + 8));
            gm_l2 = t12;
            gm_t88rcucg1b7uk t13 = gm_l2;
            gm_l3 = t13;
            goto gm_lb1;
        }
gm_lb3:;
        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 27, 40);
    }
gm_lb1:;
    gm_t88rcucg1b7uk t14 = gm_l3;
    F.ret = t14;
    goto gm_fret;
gm_fret:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
gm_fprop:
    return GM_CONV(gm_csguankko4lmhd, F.ret);
}
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_first_uncovered_fefms0c(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_first_uncovered_fefms0c F;
    gm_b16_8 gm_l0; /* column */
    gm_b16_8 gm_l1; /* cs */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l6; /* v */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint32_t gm_l13; /* v */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint32_t gm_l18; /* v */
    uint8_t gm_l19; /* covered */
    GM_STACK_CHECK(&F, 954u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l20;
    gm_t5v8uje1evv5f gm_l21;
    {
        gm_l2 = ((uint64_t)0ULL);
        gm_b16_8 t30 = gm_l1;
        gm_l3 = t30;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t31 = gm_l4;
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t33 = (t31 < t32);
                if (!t33) {
                    goto gm_lb2;
                }
                {
                    void * t34 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t36 = gm_l4;
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t34) + (uintptr_t)t36 * 104), 104);
                            {
                                {
                                    uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                    uint8_t t38 = (uint8_t)(t37 == ((uint8_t)5ULL));
                                    if (!t38) {
                                        goto gm_lb8;
                                    }
                                    uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 8));
                                    gm_l6 = t39;
                                    uint64_t t40 = gm_l2;
                                    uint32_t t41 = gm_l6;
                                    uint64_t t42 = (uint64_t)t41;
                                    uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
                                    if (o44) gm_trap("integer overflow in `+`", gm_src8lmgjh8bsvgp, 433, 40);
                                    uint64_t t45 = r43;
                                    uint64_t t46 = (t40 > t45 ? t40 : t45);
                                    gm_l2 = t46;
                                    goto gm_lb7;
                                }
gm_lb8:;
                            }
gm_lb7:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 432, 5);
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t47 = gm_l4;
                uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t48;
            }
        }
gm_lb2:;
        gm_trqfvmjtt4sij t49;
        gm_f_list_s83jn2q((void *)&t49, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t49;
        gm_l9 = ((uint64_t)0ULL);
        uint64_t t50 = gm_l2;
        gm_l8 = t50;
        {
            for (;;) {
                uint64_t t51 = gm_l9;
                uint64_t t52 = gm_l8;
                uint8_t t53 = (t51 < t52);
                if (!t53) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            void * t54 = (void *)((uint8_t *)&F.l7);
                            gm_b0_1 t55 = gm_f_push_vd1290p((void *)NULL, cx, NULL, t54, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_ld29_1;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 437, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t56 = gm_l9;
                uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
                gm_l9 = t57;
            }
        }
gm_lb9:;
        gm_b16_8 t58 = gm_l0;
        gm_l10 = t58;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t59 = gm_l11;
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t61 = (t59 < t60);
                if (!t61) {
                    goto gm_lb14;
                }
                {
                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t64 = gm_l11;
                    {
                        {
                            memmove(((uint8_t *)&F.l12), (((uint8_t *)t62) + (uintptr_t)t64 * 136), 136);
                            {
                                {
                                    uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                                    uint8_t t66 = (uint8_t)(t65 == ((uint8_t)1ULL));
                                    if (!t66) {
                                        goto gm_lb20;
                                    }
                                    uint8_t t67 = GM_LD(uint8_t, (((((uint8_t *)&F.l12) + 8) + 8) + 0));
                                    uint8_t t68 = (uint8_t)(t67 == ((uint8_t)5ULL));
                                    if (!t68) {
                                        goto gm_lb20;
                                    }
                                    uint32_t t69 = GM_LD(uint32_t, (((((uint8_t *)&F.l12) + 8) + 8) + 8));
                                    gm_l13 = t69;
                                    uint32_t t70 = gm_l13;
                                    uint64_t t71 = (uint64_t)t70;
                                    uint64_t t72 = gm_l2;
                                    uint8_t t73 = (t71 < t72);
                                    if (!t73) {
                                        goto gm_lb20;
                                    }
                                    void * t74 = GM_LD(void *, ((uint8_t *)&F.l7));
                                    uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                                    uint32_t t76 = gm_l13;
                                    if ((uintptr_t)t76 >= (uintptr_t)(t75)) gm_trap_index((uintptr_t)t76, t75, gm_src8lmgjh8bsvgp, 439, 60);
                                    GM_ST(uint8_t, (((uint8_t *)t74) + (uintptr_t)t76 * 1), ((uint8_t)1));
                                    goto gm_lb19;
                                }
gm_lb20:;
                            }
gm_lb19:;
                            goto gm_lb17;
                        }
gm_lb18:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 438, 5);
                    }
gm_lb17:;
                }
gm_lb16:;
                uint64_t t77 = gm_l11;
                uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t78;
            }
        }
gm_lb14:;
        gm_b16_8 t79 = gm_l1;
        gm_l14 = t79;
        gm_l15 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t80 = gm_l15;
                uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint8_t t82 = (t80 < t81);
                if (!t82) {
                    goto gm_lb21;
                }
                {
                    {
                        uint64_t t83 = gm_l15;
                        void * t84 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t86 = gm_l15;
                        gm_t3p8vkc54eco6 t87 = GM_LD(gm_t3p8vkc54eco6, (((uint8_t *)t84) + (uintptr_t)t86 * 104));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l21 + 0), t83);
                        GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&gm_l21 + 8), t87);
                    }
                    {
                        {
                            uint64_t t88 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                            gm_l16 = t88;
                            memmove(((uint8_t *)&F.l17), (((uint8_t *)&gm_l21) + 8), 104);
                            {
                                {
                                    uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&F.l17) + 0));
                                    uint8_t t90 = (uint8_t)(t89 == ((uint8_t)5ULL));
                                    if (!t90) {
                                        goto gm_lb27;
                                    }
                                    uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)&F.l17) + 8));
                                    gm_l18 = t91;
                                    void * t92 = GM_LD(void *, ((uint8_t *)&F.l7));
                                    uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                                    uint32_t t94 = gm_l18;
                                    if ((uintptr_t)t94 >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)t94, t93, gm_src8lmgjh8bsvgp, 442, 42);
                                    uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)t92) + (uintptr_t)t94 * 1));
                                    gm_l19 = t95;
                                    goto gm_lb26;
                                }
gm_lb27:;
                                gm_b16_8 t96 = gm_l0;
                                void * t97 = (void *)((uint8_t *)&F.l17);
                                uint8_t t98 = gm_f_column_covers_gn61qhr(t96, t97);
                                gm_l19 = t98;
                            }
gm_lb26:;
                            uint8_t t99 = gm_l19;
                            uint8_t t100 = (uint8_t)!t99;
                            if (t100) {
                                uint64_t t101 = gm_l16;
                                gm_tf5srh4mp4b3i t102;
                                GM_ST(uint8_t, (uint8_t *)&t102 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t102 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t102 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t102), t101);
                                ((uint8_t *)&t102)[8] = 1;
                                F.ret = t102;
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                goto gm_ld29_1;
                            }
                            goto gm_lb24;
                        }
gm_lb25:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 441, 5);
                    }
gm_lb24:;
                }
gm_lb23:;
                uint64_t t103 = gm_l15;
                uint64_t t104 = (uint64_t)((uint64_t)t103 + (uint64_t)((uint64_t)1ULL));
                gm_l15 = t104;
            }
        }
gm_lb21:;
        gm_tf5srh4mp4b3i t105;
        memset(&t105, 0, sizeof t105);
        gm_l20 = t105;
    }
    {
        void * t107 = (void *)((uint8_t *)&F.l7);
        gm_f_deinit_kuh4e9u(t107);
    }
    goto gm_ls108;
gm_ld29_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t110 = (void *)((uint8_t *)&F.l7);
        gm_f_deinit_kuh4e9u(t110);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls108:;
gm_lb1:;
    gm_tf5srh4mp4b3i t111 = gm_l20;
    F.ret = t111;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_tf5srh4mp4b3i gm_f_first_uncovered_fefms0c_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, gm_b16_8 a1) {
    struct gm_fr_first_uncovered_fefms0c F;
    gm_b16_8 gm_l0; /* column */
    gm_b16_8 gm_l1; /* cs */
    uint64_t gm_l2; /* n */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint32_t gm_l6; /* v */
    uint64_t gm_l8; /* <tmp> */
    uint64_t gm_l9; /* <tmp> */
    gm_b16_8 gm_l10; /* <tmp> */
    uint64_t gm_l11; /* <tmp> */
    uint32_t gm_l13; /* v */
    gm_b16_8 gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint32_t gm_l18; /* v */
    uint8_t gm_l19; /* covered */
    GM_STACK_CHECK(&F, 954u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_tf5srh4mp4b3i gm_l20;
    gm_t5v8uje1evv5f gm_l21;
    {
        gm_l2 = ((uint64_t)0ULL);
        gm_b16_8 t30 = gm_l1;
        gm_l3 = t30;
        gm_l4 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t31 = gm_l4;
                uint64_t t32 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint8_t t33 = (t31 < t32);
                if (!t33) {
                    goto gm_lb2;
                }
                {
                    void * t34 = GM_LD(void *, ((uint8_t *)&gm_l3));
                    uint64_t t35 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                    uint64_t t36 = gm_l4;
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t34) + (uintptr_t)t36 * 104), 104);
                            {
                                {
                                    uint8_t t37 = GM_LD(uint8_t, (((uint8_t *)&F.l5) + 0));
                                    uint8_t t38 = (uint8_t)(t37 == ((uint8_t)5ULL));
                                    if (!t38) {
                                        goto gm_lb8;
                                    }
                                    uint32_t t39 = GM_LD(uint32_t, (((uint8_t *)&F.l5) + 8));
                                    gm_l6 = t39;
                                    uint64_t t40 = gm_l2;
                                    uint32_t t41 = gm_l6;
                                    uint64_t t42 = (uint64_t)t41;
                                    uint64_t r43; bool o44 = __builtin_add_overflow(t42, ((uint64_t)1ULL), &r43);
                                    if (o44) gm_trap("integer overflow in `+`", gm_src8lmgjh8bsvgp, 433, 40);
                                    uint64_t t45 = r43;
                                    uint64_t t46 = (t40 > t45 ? t40 : t45);
                                    gm_l2 = t46;
                                    goto gm_lb7;
                                }
gm_lb8:;
                            }
gm_lb7:;
                            goto gm_lb5;
                        }
gm_lb6:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 432, 5);
                    }
gm_lb5:;
                }
gm_lb4:;
                uint64_t t47 = gm_l4;
                uint64_t t48 = (uint64_t)((uint64_t)t47 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t48;
            }
        }
gm_lb2:;
        gm_trqfvmjtt4sij t49;
        gm_f_list_s83jn2q_sso7d0d((void *)&t49, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t49;
        gm_l9 = ((uint64_t)0ULL);
        uint64_t t50 = gm_l2;
        gm_l8 = t50;
        {
            for (;;) {
                uint64_t t51 = gm_l9;
                uint64_t t52 = gm_l8;
                uint8_t t53 = (t51 < t52);
                if (!t53) {
                    goto gm_lb9;
                }
                {
                    {
                        {
                            void * t54 = (void *)((uint8_t *)&F.l7);
                            gm_b0_1 t55 = gm_f_push_vd1290p_sso7d0d((void *)NULL, cx, NULL, t54, ((uint8_t)0));
                            if (gm_unw.kind) {
                                goto gm_ld29_1;
                            }
                            goto gm_lb12;
                        }
gm_lb13:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 437, 5);
                    }
gm_lb12:;
                }
gm_lb11:;
                uint64_t t56 = gm_l9;
                uint64_t t57 = (uint64_t)((uint64_t)t56 + (uint64_t)((uint64_t)1ULL));
                gm_l9 = t57;
            }
        }
gm_lb9:;
        gm_b16_8 t58 = gm_l0;
        gm_l10 = t58;
        gm_l11 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t59 = gm_l11;
                uint64_t t60 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                uint8_t t61 = (t59 < t60);
                if (!t61) {
                    goto gm_lb14;
                }
                {
                    void * t62 = GM_LD(void *, ((uint8_t *)&gm_l10));
                    uint64_t t63 = GM_LD(uint64_t, (((uint8_t *)&gm_l10) + 8));
                    uint64_t t64 = gm_l11;
                    {
                        {
                            memmove(((uint8_t *)&F.l12), (((uint8_t *)t62) + (uintptr_t)t64 * 136), 136);
                            {
                                {
                                    uint8_t t65 = GM_LD(uint8_t, (((uint8_t *)&F.l12) + 0));
                                    uint8_t t66 = (uint8_t)(t65 == ((uint8_t)1ULL));
                                    if (!t66) {
                                        goto gm_lb20;
                                    }
                                    uint8_t t67 = GM_LD(uint8_t, (((((uint8_t *)&F.l12) + 8) + 8) + 0));
                                    uint8_t t68 = (uint8_t)(t67 == ((uint8_t)5ULL));
                                    if (!t68) {
                                        goto gm_lb20;
                                    }
                                    uint32_t t69 = GM_LD(uint32_t, (((((uint8_t *)&F.l12) + 8) + 8) + 8));
                                    gm_l13 = t69;
                                    uint32_t t70 = gm_l13;
                                    uint64_t t71 = (uint64_t)t70;
                                    uint64_t t72 = gm_l2;
                                    uint8_t t73 = (t71 < t72);
                                    if (!t73) {
                                        goto gm_lb20;
                                    }
                                    void * t74 = GM_LD(void *, ((uint8_t *)&F.l7));
                                    uint64_t t75 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                                    uint32_t t76 = gm_l13;
                                    if ((uintptr_t)t76 >= (uintptr_t)(t75)) gm_trap_index((uintptr_t)t76, t75, gm_src8lmgjh8bsvgp, 439, 60);
                                    GM_ST(uint8_t, (((uint8_t *)t74) + (uintptr_t)t76 * 1), ((uint8_t)1));
                                    goto gm_lb19;
                                }
gm_lb20:;
                            }
gm_lb19:;
                            goto gm_lb17;
                        }
gm_lb18:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 438, 5);
                    }
gm_lb17:;
                }
gm_lb16:;
                uint64_t t77 = gm_l11;
                uint64_t t78 = (uint64_t)((uint64_t)t77 + (uint64_t)((uint64_t)1ULL));
                gm_l11 = t78;
            }
        }
gm_lb14:;
        gm_b16_8 t79 = gm_l1;
        gm_l14 = t79;
        gm_l15 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t80 = gm_l15;
                uint64_t t81 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                uint8_t t82 = (t80 < t81);
                if (!t82) {
                    goto gm_lb21;
                }
                {
                    {
                        uint64_t t83 = gm_l15;
                        void * t84 = GM_LD(void *, ((uint8_t *)&gm_l14));
                        uint64_t t85 = GM_LD(uint64_t, (((uint8_t *)&gm_l14) + 8));
                        uint64_t t86 = gm_l15;
                        gm_t3p8vkc54eco6 t87 = GM_LD(gm_t3p8vkc54eco6, (((uint8_t *)t84) + (uintptr_t)t86 * 104));
                        GM_ST(uint64_t, ((uint8_t *)&gm_l21 + 0), t83);
                        GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&gm_l21 + 8), t87);
                    }
                    {
                        {
                            uint64_t t88 = GM_LD(uint64_t, ((uint8_t *)&gm_l21));
                            gm_l16 = t88;
                            memmove(((uint8_t *)&F.l17), (((uint8_t *)&gm_l21) + 8), 104);
                            {
                                {
                                    uint8_t t89 = GM_LD(uint8_t, (((uint8_t *)&F.l17) + 0));
                                    uint8_t t90 = (uint8_t)(t89 == ((uint8_t)5ULL));
                                    if (!t90) {
                                        goto gm_lb27;
                                    }
                                    uint32_t t91 = GM_LD(uint32_t, (((uint8_t *)&F.l17) + 8));
                                    gm_l18 = t91;
                                    void * t92 = GM_LD(void *, ((uint8_t *)&F.l7));
                                    uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&F.l7) + 8));
                                    uint32_t t94 = gm_l18;
                                    if ((uintptr_t)t94 >= (uintptr_t)(t93)) gm_trap_index((uintptr_t)t94, t93, gm_src8lmgjh8bsvgp, 442, 42);
                                    uint8_t t95 = GM_LD(uint8_t, (((uint8_t *)t92) + (uintptr_t)t94 * 1));
                                    gm_l19 = t95;
                                    goto gm_lb26;
                                }
gm_lb27:;
                                gm_b16_8 t96 = gm_l0;
                                void * t97 = (void *)((uint8_t *)&F.l17);
                                uint8_t t98 = gm_f_column_covers_gn61qhr(t96, t97);
                                gm_l19 = t98;
                            }
gm_lb26:;
                            uint8_t t99 = gm_l19;
                            uint8_t t100 = (uint8_t)!t99;
                            if (t100) {
                                uint64_t t101 = gm_l16;
                                gm_tf5srh4mp4b3i t102;
                                GM_ST(uint8_t, (uint8_t *)&t102 + 9, 0);
                                GM_ST(uint16_t, (uint8_t *)&t102 + 10, 0);
                                GM_ST(uint32_t, (uint8_t *)&t102 + 12, 0);
                                GM_ST(uint64_t, ((uint8_t *)&t102), t101);
                                ((uint8_t *)&t102)[8] = 1;
                                F.ret = t102;
                                gm_unw.kind = GM_RETURN; gm_unw.frame = (&F.h); gm_unw.label = 0; gm_unw.is_err = 0;
                                goto gm_ld29_1;
                            }
                            goto gm_lb24;
                        }
gm_lb25:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 441, 5);
                    }
gm_lb24:;
                }
gm_lb23:;
                uint64_t t103 = gm_l15;
                uint64_t t104 = (uint64_t)((uint64_t)t103 + (uint64_t)((uint64_t)1ULL));
                gm_l15 = t104;
            }
        }
gm_lb21:;
        gm_tf5srh4mp4b3i t105;
        memset(&t105, 0, sizeof t105);
        gm_l20 = t105;
    }
    {
        void * t107 = (void *)((uint8_t *)&F.l7);
        gm_f_deinit_kuh4e9u(t107);
    }
    goto gm_ls108;
gm_ld29_1:;
    {
        gm_unwind gm_saved = gm_unw; gm_unw.kind = GM_NONE;
        void * t110 = (void *)((uint8_t *)&F.l7);
        gm_f_deinit_kuh4e9u(t110);
        gm_unw = gm_saved;
    }
    goto gm_lad;
gm_ls108:;
gm_lb1:;
    gm_tf5srh4mp4b3i t111 = gm_l20;
    F.ret = t111;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
extern __attribute__((aligned(4))) uint8_t gm_f_fn_m65hk6r(void * a0, void * a1);
inline __attribute__((aligned(4))) uint8_t gm_f_has_word_n4uc7oo(gm_b16_8 a0, gm_b16_8 a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_has_word_n4uc7oo F;
    gm_b16_8 gm_l0; /* text */
    gm_b16_8 gm_l1; /* word */
    uint64_t gm_l2; /* start */
    uint64_t gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    uint8_t gm_l5; /* <tmp> */
    uint64_t gm_l6; /* i */
    GM_STACK_CHECK_SHALLOW(&F, 282u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = ((uint64_t)0ULL);
    gm_l4 = ((uint64_t)0ULL);
    uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    gm_l3 = t9;
    uint64_t t10 = gm_l4;
    uint64_t t11 = gm_l3;
    uint8_t t12 = (t10 <= t11);
    gm_l5 = t12;
    {
        for (;;) {
            uint8_t t13 = gm_l5;
            if (!t13) {
                goto gm_lb1;
            }
            {
                {
                    {
                        uint64_t t14 = gm_l4;
                        gm_l6 = t14;
                        {
                            {
                                uint64_t t15 = gm_l6;
                                uint64_t t16 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint8_t t17 = (t15 < t16);
                                if (!t17) {
                                    goto gm_lb7;
                                }
                                void * t18 = GM_LD(void *, ((uint8_t *)&gm_l0));
                                uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                                uint64_t t20 = gm_l6;
                                uint8_t t21 = GM_LD(uint8_t, (((uint8_t *)t18) + (uintptr_t)t20 * 1));
                                uint8_t t22 = gm_f_is_name_char_eanps9t(t21);
                                if (!t22) {
                                    goto gm_lb7;
                                }
                                goto gm_lb3;
                            }
gm_lb7:;
                        }
gm_lb6:;
                        void * t23 = GM_LD(void *, ((uint8_t *)&gm_l0));
                        uint64_t t24 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
                        uint64_t t25 = gm_l2;
                        uint64_t t26 = gm_l6;
                        uint64_t t27 = (uintptr_t)t25;
                        uint64_t t28 = (uintptr_t)t26;
                        if (t27 > t28 || t28 > (uintptr_t)t24) gm_trap_slice(t27, t28, t24, gm_src8lmgjh8bsvgp, 93, 12);
                        uint64_t t29 = ((uintptr_t)t26) - (uintptr_t)t25;
                        gm_b16_8 t30;
                        GM_ST(void *, (uint8_t *)&t30, (void *)(((uint8_t *)t23 + (uintptr_t)t25 * 1)));
                        GM_ST(uintptr_t, (uint8_t *)&t30 + 8, (uintptr_t)(t29));
                        gm_b16_8 t31 = gm_l1;
                        uint8_t t32 = (gm_eq0iqiubfm7e(((uint8_t *)&t30), ((uint8_t *)&t31)));
                        if (t32) {
                            F.ret = ((uint8_t)1);
                            goto gm_fret;
                        }
                        uint64_t t33 = gm_l6;
                        uint64_t r34; bool o35 = __builtin_add_overflow(t33, ((uint64_t)1ULL), &r34);
                        if (o35) gm_trap("integer overflow in `+`", gm_src8lmgjh8bsvgp, 94, 17);
                        uint64_t t36 = r34;
                        gm_l2 = t36;
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 91, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t37 = gm_l4;
            uint64_t t38 = gm_l3;
            uint8_t t39 = ((t37 == t38));
            if (t39) {
                gm_l5 = ((uint8_t)0);
            } else {
                uint64_t t40 = gm_l4;
                uint64_t t41 = (uint64_t)((uint64_t)t40 + (uint64_t)((uint64_t)1ULL));
                gm_l4 = t41;
            }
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
inline __attribute__((aligned(4))) void gm_f_int_bounds_7npnb0b(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2) {
    struct gm_fr_int_bounds_7npnb0b F;
    void * gm_l0; /* tys */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    uint32_t gm_l2; /* ptr_bits */
    uint8_t gm_l3; /* signed */
    uint64_t gm_l4; /* bits */
    uint8_t gm_l5; /* sg */
    uint16_t gm_l6; /* b */
    GM_STACK_CHECK(&F, 837u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l8;
    gm_l3 = ((uint8_t)0);
    gm_l4 = ((uint64_t)0ULL);
    {
        void * t7 = gm_l0;
        gm_t88rcucg1b7uk t8 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l8, t7, GM_CONV(gm_csguankko4lmhd, t8));
    }
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 8));
            gm_l5 = t11;
            uint16_t t12 = GM_LD(uint16_t, ((((uint8_t *)&gm_l8) + 8) + 2));
            gm_l6 = t12;
            uint8_t t13 = gm_l5;
            gm_l3 = t13;
            uint16_t t14 = gm_l6;
            uint64_t t15 = (uint64_t)t14;
            gm_l4 = t15;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
            if (!t17) {
                goto gm_lb3;
            }
            uint32_t t18 = gm_l2;
            uint64_t t19 = (uint64_t)t18;
            gm_l4 = t19;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)2ULL));
            if (!t21) {
                goto gm_lb4;
            }
            gm_l3 = ((uint8_t)1);
            uint32_t t22 = gm_l2;
            uint64_t t23 = (uint64_t)t22;
            gm_l4 = t23;
            goto gm_lb1;
        }
gm_lb4:;
        {
            memset(&(*(gm_t4i3pu9sf6271 *)gm_out), 0, sizeof (*(gm_t4i3pu9sf6271 *)gm_out));
            goto gm_fdone;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 298, 5);
    }
gm_lb1:;
    uint8_t t24 = gm_l3;
    if (t24) {
        {
            gm_tbil905j7kv47 t25;
            gm_f_one_08qg1op((void *)&t25, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t26 = gm_l4;
            uint64_t x29 = t26;
            uint64_t r27 = (uint64_t)(x29 - ((uint64_t)1ULL)); bool o28 = r27 > x29;
            if (o28) gm_trap("integer overflow in `-`", gm_src8lmgjh8bsvgp, 311, 34);
            uint64_t t30 = r27;
            gm_f_shl_qqecl81((void *)&F.l7, (void *)NULL, cx, NULL, &t25, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            gm_tbil905j7kv47 t31;
            gm_f_neg_agd5c5k((void *)&t31, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tbil905j7kv47 t32 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l7));
            gm_tbil905j7kv47 t33;
            gm_f_one_08qg1op((void *)&t33, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tbil905j7kv47 t34;
            gm_f_sub_pktm5cr((void *)&t34, (void *)NULL, cx, NULL, &t32, &t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t5sshbe29di0m t35;
            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t35 + 0), t31);
            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t35 + 48), t34);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 97, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 98, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 100, 0);
            GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out)), t35);
            ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out))[96] = 1;
            goto gm_fdone;
        }
    }
    {
        gm_tbil905j7kv47 t36;
        gm_f_zero_s25l990((void *)&t36, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t37;
        gm_f_one_08qg1op((void *)&t37, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t38 = gm_l4;
        gm_tbil905j7kv47 t39;
        gm_f_shl_qqecl81((void *)&t39, (void *)NULL, cx, NULL, &t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t40;
        gm_f_one_08qg1op((void *)&t40, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t41;
        gm_f_sub_pktm5cr((void *)&t41, (void *)NULL, cx, NULL, &t39, &t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5sshbe29di0m t42;
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t42 + 0), t36);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t42 + 48), t41);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 97, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 98, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 100, 0);
        GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out)), t42);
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
inline __attribute__((aligned(4))) void gm_f_int_bounds_7npnb0b_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, uint32_t a2) {
    struct gm_fr_int_bounds_7npnb0b F;
    void * gm_l0; /* tys */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    uint32_t gm_l2; /* ptr_bits */
    uint8_t gm_l3; /* signed */
    uint64_t gm_l4; /* bits */
    uint8_t gm_l5; /* sg */
    uint16_t gm_l6; /* b */
    GM_STACK_CHECK(&F, 837u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l8;
    gm_l3 = ((uint8_t)0);
    gm_l4 = ((uint64_t)0ULL);
    {
        void * t7 = gm_l0;
        gm_t88rcucg1b7uk t8 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l8, t7, GM_CONV(gm_csguankko4lmhd, t8));
    }
    {
        {
            uint8_t t9 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t10 = (uint8_t)(t9 == ((uint8_t)0ULL));
            if (!t10) {
                goto gm_lb2;
            }
            uint8_t t11 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 8));
            gm_l5 = t11;
            uint16_t t12 = GM_LD(uint16_t, ((((uint8_t *)&gm_l8) + 8) + 2));
            gm_l6 = t12;
            uint8_t t13 = gm_l5;
            gm_l3 = t13;
            uint16_t t14 = gm_l6;
            uint64_t t15 = (uint64_t)t14;
            gm_l4 = t15;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t16 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t17 = (uint8_t)(t16 == ((uint8_t)1ULL));
            if (!t17) {
                goto gm_lb3;
            }
            uint32_t t18 = gm_l2;
            uint64_t t19 = (uint64_t)t18;
            gm_l4 = t19;
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t20 = GM_LD(uint8_t, (((uint8_t *)&gm_l8) + 0));
            uint8_t t21 = (uint8_t)(t20 == ((uint8_t)2ULL));
            if (!t21) {
                goto gm_lb4;
            }
            gm_l3 = ((uint8_t)1);
            uint32_t t22 = gm_l2;
            uint64_t t23 = (uint64_t)t22;
            gm_l4 = t23;
            goto gm_lb1;
        }
gm_lb4:;
        {
            memset(&(*(gm_t4i3pu9sf6271 *)gm_out), 0, sizeof (*(gm_t4i3pu9sf6271 *)gm_out));
            goto gm_fdone;
        }
gm_lb5:;
        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 298, 5);
    }
gm_lb1:;
    uint8_t t24 = gm_l3;
    if (t24) {
        {
            gm_tbil905j7kv47 t25;
            gm_f_one_08qg1op_sso7d0d((void *)&t25, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            uint64_t t26 = gm_l4;
            uint64_t x29 = t26;
            uint64_t r27 = (uint64_t)(x29 - ((uint64_t)1ULL)); bool o28 = r27 > x29;
            if (o28) gm_trap("integer overflow in `-`", gm_src8lmgjh8bsvgp, 311, 34);
            uint64_t t30 = r27;
            gm_f_shl_qqecl81_sso7d0d((void *)&F.l7, (void *)NULL, cx, NULL, &t25, t30);
            if (gm_unw.kind) {
                goto gm_lad;
            }
        }
        {
            gm_tbil905j7kv47 t31;
            gm_f_neg_agd5c5k_sso7d0d((void *)&t31, (void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)));
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tbil905j7kv47 t32 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l7));
            gm_tbil905j7kv47 t33;
            gm_f_one_08qg1op_sso7d0d((void *)&t33, (void *)NULL, cx, NULL);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_tbil905j7kv47 t34;
            gm_f_sub_pktm5cr_sso7d0d((void *)&t34, (void *)NULL, cx, NULL, &t32, &t33);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            gm_t5sshbe29di0m t35;
            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t35 + 0), t31);
            GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t35 + 48), t34);
            GM_ST(uint8_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 97, 0);
            GM_ST(uint16_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 98, 0);
            GM_ST(uint32_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 100, 0);
            GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out)), t35);
            ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out))[96] = 1;
            goto gm_fdone;
        }
    }
    {
        gm_tbil905j7kv47 t36;
        gm_f_zero_s25l990_sso7d0d((void *)&t36, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t37;
        gm_f_one_08qg1op_sso7d0d((void *)&t37, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        uint64_t t38 = gm_l4;
        gm_tbil905j7kv47 t39;
        gm_f_shl_qqecl81_sso7d0d((void *)&t39, (void *)NULL, cx, NULL, &t37, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t40;
        gm_f_one_08qg1op_sso7d0d((void *)&t40, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_tbil905j7kv47 t41;
        gm_f_sub_pktm5cr_sso7d0d((void *)&t41, (void *)NULL, cx, NULL, &t39, &t40);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        gm_t5sshbe29di0m t42;
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t42 + 0), t36);
        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t42 + 48), t41);
        GM_ST(uint8_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 97, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 98, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out) + 100, 0);
        GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&(*(gm_t4i3pu9sf6271 *)gm_out)), t42);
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
inline __attribute__((aligned(4))) uint8_t gm_f_irrefutable_lpkmeii(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_irrefutable_lpkmeii F;
    void * gm_l0; /* s */
    void * gm_l1; /* p */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 538u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    gm_th2lqbo77pvsc gm_l9;
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_furncbs((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t10;
    }
    void * t11 = gm_l0;
    void * t12 = gm_l1;
    gm_b16_8 t13 = gm_f_alternatives_r0dto2k((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t13;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l4;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t19 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t17) + (uintptr_t)t19 * 136), 136);
                        }
                        {
                            gm_trqfvmjtt4sij t20;
                            gm_f_list_99597qp((void *)&t20, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l6 = t20;
                        }
                        {
                            void * t21 = (void *)((uint8_t *)&F.l6);
                            gm_b0_1 t22 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t21, &(*(gm_t6lbkknhq90g4 *)((uint8_t *)&F.l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t23 = (void *)((uint8_t *)&F.l2);
                        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                        gm_b0_1 t25 = gm_f_push_s94euqb((void *)NULL, cx, NULL, t23, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 130, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t26 = gm_l4;
            uint64_t t27 = (uint64_t)((uint64_t)t26 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t27;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t28;
        gm_f_list_99597qp((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t28;
    }
    {
        void * t29 = (void *)((uint8_t *)&F.l7);
        void * t30 = gm_l1;
        gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t30));
        gm_t6lbkknhq90g4 t32;
        memset(&t32, 0, sizeof t32);
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t32 + 8), t31);
        gm_b0_1 t33 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t29, &t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t34 = gm_l0;
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
        gm_f_useful_ge1iad5((void *)&gm_l9, (void *)NULL, cx, NULL, t34, t36, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t39 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
            if (t39) {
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
        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 137, 5);
    }
gm_lb6:;
    uint8_t t40 = gm_l8;
    F.ret = t40;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_irrefutable_lpkmeii_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_irrefutable_lpkmeii F;
    void * gm_l0; /* s */
    void * gm_l1; /* p */
    gm_b16_8 gm_l3; /* <tmp> */
    uint64_t gm_l4; /* <tmp> */
    GM_STACK_CHECK(&F, 538u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l8;
    gm_th2lqbo77pvsc gm_l9;
    {
        gm_trqfvmjtt4sij t10;
        gm_f_list_furncbs_sso7d0d((void *)&t10, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l2 = t10;
    }
    void * t11 = gm_l0;
    void * t12 = gm_l1;
    gm_b16_8 t13 = gm_f_alternatives_r0dto2k_sso7d0d((void *)NULL, cx, NULL, t11, t12);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_l3 = t13;
    gm_l4 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t14 = gm_l4;
            uint64_t t15 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
            uint8_t t16 = (t14 < t15);
            if (!t16) {
                goto gm_lb1;
            }
            {
                void * t17 = GM_LD(void *, ((uint8_t *)&gm_l3));
                uint64_t t18 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
                uint64_t t19 = gm_l4;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l5), (((uint8_t *)t17) + (uintptr_t)t19 * 136), 136);
                        }
                        {
                            gm_trqfvmjtt4sij t20;
                            gm_f_list_99597qp_sso7d0d((void *)&t20, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l6 = t20;
                        }
                        {
                            void * t21 = (void *)((uint8_t *)&F.l6);
                            gm_b0_1 t22 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t21, &(*(gm_t6lbkknhq90g4 *)((uint8_t *)&F.l5)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        void * t23 = (void *)((uint8_t *)&F.l2);
                        gm_b16_8 t24 = GM_LD(gm_b16_8, ((uint8_t *)&F.l6));
                        gm_b0_1 t25 = gm_f_push_s94euqb_sso7d0d((void *)NULL, cx, NULL, t23, t24);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 130, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t26 = gm_l4;
            uint64_t t27 = (uint64_t)((uint64_t)t26 + (uint64_t)((uint64_t)1ULL));
            gm_l4 = t27;
        }
    }
gm_lb1:;
    {
        gm_trqfvmjtt4sij t28;
        gm_f_list_99597qp_sso7d0d((void *)&t28, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l7 = t28;
    }
    {
        void * t29 = (void *)((uint8_t *)&F.l7);
        void * t30 = gm_l1;
        gm_t88rcucg1b7uk t31 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t30));
        gm_t6lbkknhq90g4 t32;
        memset(&t32, 0, sizeof t32);
        GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)0ULL));
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t32 + 8), t31);
        gm_b0_1 t33 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t29, &t32);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        void * t34 = gm_l0;
        gm_b16_8 t35 = GM_LD(gm_b16_8, ((uint8_t *)&F.l2));
        gm_b16_8 t36 = GM_LD(gm_b16_8, ((uint8_t *)&t35));
        gm_b16_8 t37 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
        gm_b16_8 t38 = GM_LD(gm_b16_8, ((uint8_t *)&t37));
        gm_f_useful_ge1iad5_sso7d0d((void *)&gm_l9, (void *)NULL, cx, NULL, t34, t36, t38);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    {
        {
            uint8_t t39 = (uint8_t)((((uint8_t *)&gm_l9))[16] != 0);
            if (t39) {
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
        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 137, 5);
    }
gm_lb6:;
    uint8_t t40 = gm_l8;
    F.ret = t40;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) uint8_t gm_f_is_name_char_eanps9t(uint8_t a0) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_is_name_char_eanps9t F;
    uint8_t gm_l0; /* c */
    uint8_t gm_l1; /* <tmp> */
    uint8_t gm_l2; /* <tmp> */
    uint8_t gm_l3; /* <tmp> */
    GM_STACK_CHECK_SHALLOW(&F, 39u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    uint8_t gm_l4;
    uint8_t gm_l5;
    uint8_t gm_l6;
    uint8_t gm_l7;
    uint8_t gm_l8;
    uint8_t gm_l9;
    uint8_t gm_l10;
    uint8_t t2 = gm_l0;
    gm_l1 = t2;
    uint8_t t3 = gm_l1;
    uint8_t t4 = (((uint8_t)97ULL) <= t3);
    if (t4) {
        uint8_t t5 = gm_l1;
        uint8_t t6 = (t5 <= ((uint8_t)122ULL));
        gm_l8 = t6;
    } else {
        gm_l8 = ((uint8_t)0);
    }
    uint8_t t7 = gm_l8;
    if (t7) {
        gm_l7 = ((uint8_t)1);
    } else {
        uint8_t t8 = gm_l0;
        gm_l2 = t8;
        uint8_t t9 = gm_l2;
        uint8_t t10 = (((uint8_t)65ULL) <= t9);
        if (t10) {
            uint8_t t11 = gm_l2;
            uint8_t t12 = (t11 <= ((uint8_t)90ULL));
            gm_l9 = t12;
        } else {
            gm_l9 = ((uint8_t)0);
        }
        uint8_t t13 = gm_l9;
        gm_l7 = t13;
    }
    uint8_t t14 = gm_l7;
    if (t14) {
        gm_l6 = ((uint8_t)1);
    } else {
        uint8_t t15 = gm_l0;
        gm_l3 = t15;
        uint8_t t16 = gm_l3;
        uint8_t t17 = (((uint8_t)48ULL) <= t16);
        if (t17) {
            uint8_t t18 = gm_l3;
            uint8_t t19 = (t18 <= ((uint8_t)57ULL));
            gm_l10 = t19;
        } else {
            gm_l10 = ((uint8_t)0);
        }
        uint8_t t20 = gm_l10;
        gm_l6 = t20;
    }
    uint8_t t21 = gm_l6;
    if (t21) {
        gm_l5 = ((uint8_t)1);
    } else {
        uint8_t t22 = gm_l0;
        uint8_t t23 = ((t22 == ((uint8_t)95ULL)));
        gm_l5 = t23;
    }
    uint8_t t24 = gm_l5;
    if (t24) {
        gm_l4 = ((uint8_t)1);
    } else {
        uint8_t t25 = gm_l0;
        uint8_t t26 = (t25 >= ((uint8_t)128ULL));
        gm_l4 = t26;
    }
    uint8_t t27 = gm_l4;
    F.ret = t27;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_lower_product_5gakcnb(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_lower_product_5gakcnb F;
    void * gm_l0; /* s */
    void * gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_b16_8 gm_l4; /* no_subs */
    gm_b16_8 gm_l5; /* ps */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    void * gm_l8; /* q */
    void * gm_l9; /* e */
    uint8_t gm_l10; /* b */
    gm_b16_8 gm_l12; /* b */
    uint8_t gm_l15; /* inclusive */
    void * gm_l17; /* q */
    void * gm_l18; /* q */
    void * gm_l19; /* q */
    uint32_t gm_l20; /* v */
    gm_b16_8 gm_l21; /* subs_tys */
    uint32_t gm_l23; /* v */
    void * gm_l24; /* q */
    gm_b16_8 gm_l25; /* fs */
    gm_b16_8 gm_l26; /* tys */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    gm_t88rcucg1b7uk gm_l30; /* t */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    gm_ttggq7ng4kp3p gm_l34; /* f */
    gm_b16_8 gm_l35; /* options */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    gm_b16_8 gm_l39; /* c */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    gm_b16_8 gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    gm_b16_8 gm_l46; /* subs */
    GM_STACK_CHECK(&F, 6542u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t3p8vkc54eco6 gm_l47;
    gm_t3p8vkc54eco6 gm_l48;
    {
        void * t52 = gm_l1;
        gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t52));
        gm_l2 = t53;
        gm_trqfvmjtt4sij t54;
        gm_f_list_99597qp((void *)&t54, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t54;
        gm_b16_8 t55 = gm_f_empty_slice_6rs1n5s();
        gm_l4 = t55;
        void * t56 = gm_l1;
        {
            {
                {
                    {
                        {
                            uint8_t t57 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)0ULL));
                            if (!t58) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t59 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)1ULL));
                            if (!t60) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t61 = (void *)((uint8_t *)&F.l3);
                    gm_t88rcucg1b7uk t62 = gm_l2;
                    gm_t6lbkknhq90g4 t63;
                    memset(&t63, 0, sizeof t63);
                    GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t63 + 8), t62);
                    gm_b0_1 t64 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t61, &t63);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t65 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t66 = (uint8_t)(t65 == ((uint8_t)10ULL));
                    if (!t66) {
                        goto gm_lb6;
                    }
                    gm_b16_8 t67 = GM_LD(gm_b16_8, ((((uint8_t *)t56) + 8) + 8));
                    gm_l5 = t67;
                    gm_b16_8 t68 = gm_l5;
                    gm_l6 = t68;
                    gm_l7 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t69 = gm_l7;
                            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t71 = (t69 < t70);
                            if (!t71) {
                                goto gm_lb7;
                            }
                            {
                                void * t72 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                uint64_t t74 = gm_l7;
                                {
                                    {
                                        void * t75 = GM_LD(void *, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                                        gm_l8 = t75;
                                        void * t76 = (void *)((uint8_t *)&F.l3);
                                        void * t77 = gm_l0;
                                        void * t78 = gm_l8;
                                        gm_b16_8 t79 = gm_f_lower_product_5gakcnb((void *)NULL, cx, NULL, t77, t78);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                                        gm_b0_1 t81 = gm_f_extend_eht4gub((void *)NULL, cx, NULL, t76, t80);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 156, 20);
                                }
gm_lb10:;
                            }
gm_lb9:;
                            uint64_t t82 = gm_l7;
                            uint64_t t83 = (uint64_t)((uint64_t)t82 + (uint64_t)((uint64_t)1ULL));
                            gm_l7 = t83;
                        }
                    }
gm_lb7:;
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)2ULL));
                    if (!t85) {
                        goto gm_lb12;
                    }
                    void * t86 = GM_LD(void *, ((((uint8_t *)t56) + 8) + 8));
                    gm_l9 = t86;
                    void * t87 = gm_l9;
                    {
                        {
                            uint8_t t88 = GM_LD(uint8_t, ((((uint8_t *)t87) + 8) + 0));
                            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)3ULL));
                            if (!t89) {
                                goto gm_lb14;
                            }
                            uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t87) + 8) + 8));
                            gm_l10 = t90;
                            {
                                void * t91 = (void *)((uint8_t *)&F.l3);
                                gm_t88rcucg1b7uk t92 = gm_l2;
                                uint8_t t93 = gm_l10;
                                gm_b16_8 t94 = gm_l4;
                                gm_t3p8vkc54eco6 t95;
                                memset(&t95, 0, sizeof t95);
                                GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)0ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t95 + 8), t93);
                                gm_tatdvffhigav5 t96;
                                GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t96 + 0), t92);
                                GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t96 + 8), t95);
                                GM_ST(gm_b16_8, ((uint8_t *)&t96 + 112), t94);
                                gm_t6lbkknhq90g4 t97;
                                GM_ST(uint8_t, (uint8_t *)&t97 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t97 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t97 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t97 + 8), t96);
                                gm_b0_1 t98 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t91, &t97);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            uint8_t t99 = GM_LD(uint8_t, ((((uint8_t *)t87) + 8) + 0));
                            uint8_t t100 = (uint8_t)(t99 == ((uint8_t)0ULL));
                            if (!t100) {
                                goto gm_lb15;
                            }
                            {
                                memmove(((uint8_t *)&F.l11), ((((uint8_t *)t87) + 8) + 8), 48);
                            }
                            {
                                void * t101 = (void *)((uint8_t *)&F.l3);
                                gm_t88rcucg1b7uk t102 = gm_l2;
                                gm_tbil905j7kv47 t103 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l11));
                                gm_tbil905j7kv47 t104 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l11));
                                gm_t5sshbe29di0m t105;
                                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t105 + 0), t103);
                                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t105 + 48), t104);
                                gm_b16_8 t106 = gm_l4;
                                gm_t3p8vkc54eco6 t107;
                                GM_ST(uint8_t, (uint8_t *)&t107 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t107 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t107 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)7ULL));
                                GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&t107 + 8), t105);
                                gm_tatdvffhigav5 t108;
                                GM_ST(uint32_t, (uint8_t *)&t108 + 4, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t108 + 0), t102);
                                GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t108 + 8), t107);
                                GM_ST(gm_b16_8, ((uint8_t *)&t108 + 112), t106);
                                gm_t6lbkknhq90g4 t109;
                                GM_ST(uint8_t, (uint8_t *)&t109 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t109 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t109 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t109 + 8), t108);
                                gm_b0_1 t110 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t101, &t109);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb13;
                        }
gm_lb15:;
                        {
                            uint8_t t111 = GM_LD(uint8_t, ((((uint8_t *)t87) + 8) + 0));
                            uint8_t t112 = (uint8_t)(t111 == ((uint8_t)4ULL));
                            if (!t112) {
                                goto gm_lb16;
                            }
                            gm_b16_8 t113 = GM_LD(gm_b16_8, ((((uint8_t *)t87) + 8) + 8));
                            gm_l12 = t113;
                            {
                                void * t114 = (void *)((uint8_t *)&F.l3);
                                gm_t88rcucg1b7uk t115 = gm_l2;
                                gm_b16_8 t116 = gm_l12;
                                gm_b16_8 t117 = gm_l4;
                                gm_t3p8vkc54eco6 t118;
                                memset(&t118, 0, sizeof t118);
                                GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)8ULL));
                                GM_ST(gm_b16_8, ((uint8_t *)&t118 + 8), t116);
                                gm_tatdvffhigav5 t119;
                                GM_ST(uint32_t, (uint8_t *)&t119 + 4, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t119 + 0), t115);
                                GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t119 + 8), t118);
                                GM_ST(gm_b16_8, ((uint8_t *)&t119 + 112), t117);
                                gm_t6lbkknhq90g4 t120;
                                GM_ST(uint8_t, (uint8_t *)&t120 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t120 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t120 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t120 + 8), t119);
                                gm_b0_1 t121 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t114, &t120);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb13;
                        }
gm_lb16:;
                        {
                            void * t122 = (void *)((uint8_t *)&F.l3);
                            gm_t88rcucg1b7uk t123 = gm_l2;
                            gm_t6lbkknhq90g4 t124;
                            memset(&t124, 0, sizeof t124);
                            GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t124 + 8), t123);
                            gm_b0_1 t125 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t122, &t124);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb13;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 157, 22);
                    }
gm_lb13:;
                    goto gm_lb1;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t126 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t127 = (uint8_t)(t126 == ((uint8_t)3ULL));
                    if (!t127) {
                        goto gm_lb18;
                    }
                    {
                        memmove(((uint8_t *)&F.l13), ((((uint8_t *)t56) + 8) + 8), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l14), (((((uint8_t *)t56) + 8) + 8) + 48), 48);
                    }
                    uint8_t t128 = GM_LD(uint8_t, (((((uint8_t *)t56) + 8) + 8) + 96));
                    gm_l15 = t128;
                    uint8_t t129 = gm_l15;
                    if (t129) {
                        memmove(((uint8_t *)&F.l16), ((uint8_t *)&F.l14), 48);
                    } else {
                        gm_tbil905j7kv47 t130 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l14));
                        gm_tbil905j7kv47 t131;
                        gm_f_one_08qg1op((void *)&t131, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_sub_pktm5cr((void *)&F.l16, (void *)NULL, cx, NULL, &t130, &t131);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t132 = (void *)((uint8_t *)&F.l3);
                        gm_t88rcucg1b7uk t133 = gm_l2;
                        gm_tbil905j7kv47 t134 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l13));
                        gm_tbil905j7kv47 t135 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l16));
                        gm_t5sshbe29di0m t136;
                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t136 + 0), t134);
                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t136 + 48), t135);
                        gm_b16_8 t137 = gm_l4;
                        gm_t3p8vkc54eco6 t138;
                        GM_ST(uint8_t, (uint8_t *)&t138 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t138 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t138 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)7ULL));
                        GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&t138 + 8), t136);
                        gm_tatdvffhigav5 t139;
                        GM_ST(uint32_t, (uint8_t *)&t139 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t139 + 0), t133);
                        GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t139 + 8), t138);
                        GM_ST(gm_b16_8, ((uint8_t *)&t139 + 112), t137);
                        gm_t6lbkknhq90g4 t140;
                        GM_ST(uint8_t, (uint8_t *)&t140 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t140 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t140 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t140 + 8), t139);
                        gm_b0_1 t141 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t132, &t140);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t142 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t143 = (uint8_t)(t142 == ((uint8_t)4ULL));
                    if (!t143) {
                        goto gm_lb19;
                    }
                    {
                        void * t144 = (void *)((uint8_t *)&F.l3);
                        gm_t88rcucg1b7uk t145 = gm_l2;
                        gm_b16_8 t146 = gm_l4;
                        gm_t3p8vkc54eco6 t147;
                        memset(&t147, 0, sizeof t147);
                        GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)1ULL));
                        gm_tatdvffhigav5 t148;
                        GM_ST(uint32_t, (uint8_t *)&t148 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t148 + 0), t145);
                        GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t148 + 8), t147);
                        GM_ST(gm_b16_8, ((uint8_t *)&t148 + 112), t146);
                        gm_t6lbkknhq90g4 t149;
                        GM_ST(uint8_t, (uint8_t *)&t149 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t149 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t149 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t149 + 8), t148);
                        gm_b0_1 t150 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t144, &t149);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb19:;
                {
                    uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t152 = (uint8_t)(t151 == ((uint8_t)5ULL));
                    if (!t152) {
                        goto gm_lb20;
                    }
                    void * t153 = GM_LD(void *, ((((uint8_t *)t56) + 8) + 8));
                    gm_l17 = t153;
                    gm_t88rcucg1b7uk t154 = gm_l2;
                    void * t155 = gm_l0;
                    void * t156 = gm_l17;
                    gm_t3p8vkc54eco6 t157;
                    memset(&t157, 0, sizeof t157);
                    GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)2ULL));
                    gm_b16_8 t158 = gm_f_lower_product_5gakcnb((void *)NULL, cx, NULL, t155, t156);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t159 = (void *)((uint8_t *)&F.l3);
                    gm_b0_1 t160 = gm_f_wrap_each_2nbqohg((void *)NULL, cx, NULL, t154, &t157, t158, t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    uint8_t t161 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t162 = (uint8_t)(t161 == ((uint8_t)6ULL));
                    if (!t162) {
                        goto gm_lb21;
                    }
                    void * t163 = GM_LD(void *, ((((uint8_t *)t56) + 8) + 8));
                    gm_l18 = t163;
                    gm_t88rcucg1b7uk t164 = gm_l2;
                    void * t165 = gm_l0;
                    void * t166 = gm_l18;
                    gm_t3p8vkc54eco6 t167;
                    memset(&t167, 0, sizeof t167);
                    GM_ST(uint8_t, ((uint8_t *)&t167 + 0), ((uint8_t)3ULL));
                    gm_b16_8 t168 = gm_f_lower_product_5gakcnb((void *)NULL, cx, NULL, t165, t166);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t169 = (void *)((uint8_t *)&F.l3);
                    gm_b0_1 t170 = gm_f_wrap_each_2nbqohg((void *)NULL, cx, NULL, t164, &t167, t168, t169);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t171 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t172 = (uint8_t)(t171 == ((uint8_t)7ULL));
                    if (!t172) {
                        goto gm_lb22;
                    }
                    void * t173 = GM_LD(void *, ((((uint8_t *)t56) + 8) + 8));
                    gm_l19 = t173;
                    gm_t88rcucg1b7uk t174 = gm_l2;
                    void * t175 = gm_l0;
                    void * t176 = gm_l19;
                    gm_t3p8vkc54eco6 t177;
                    memset(&t177, 0, sizeof t177);
                    GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)4ULL));
                    gm_b16_8 t178 = gm_f_lower_product_5gakcnb((void *)NULL, cx, NULL, t175, t176);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t179 = (void *)((uint8_t *)&F.l3);
                    gm_b0_1 t180 = gm_f_wrap_each_2nbqohg((void *)NULL, cx, NULL, t174, &t177, t178, t179);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb22:;
                {
                    uint8_t t181 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t182 = (uint8_t)(t181 == ((uint8_t)8ULL));
                    if (!t182) {
                        goto gm_lb23;
                    }
                    uint32_t t183 = GM_LD(uint32_t, ((((uint8_t *)t56) + 8) + 8));
                    gm_l20 = t183;
                    uint8_t t184 = (uint8_t)(GM_LD(void *, (((((uint8_t *)t56) + 8) + 8) + 8)) != 0);
                    if (t184) {
                        goto gm_lb23;
                    }
                    {
                        void * t185 = gm_l0;
                        gm_t88rcucg1b7uk t186 = gm_l2;
                        uint32_t t187 = gm_l20;
                        gm_t3p8vkc54eco6 t188;
                        memset(&t188, 0, sizeof t188);
                        GM_ST(uint8_t, ((uint8_t *)&t188 + 0), ((uint8_t)5ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t188 + 8), t187);
                        gm_l47 = t188;
                        void * t189 = (void *)((uint8_t *)&gm_l47);
                        gm_b16_8 t190 = gm_f_sub_types_o2rpif3((void *)NULL, cx, NULL, t185, t186, t189);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l21 = t190;
                    }
                    {
                        gm_trqfvmjtt4sij t191;
                        gm_f_list_99597qp((void *)&t191, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l22 = t191;
                    }
                    uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                    uint8_t t193 = (t192 > ((uint64_t)0ULL));
                    if (t193) {
                        void * t194 = (void *)((uint8_t *)&F.l22);
                        void * t195 = GM_LD(void *, ((uint8_t *)&gm_l21));
                        uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                        gm_t88rcucg1b7uk t197 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t195) + (uintptr_t)((uint64_t)0ULL) * 4));
                        gm_t6lbkknhq90g4 t198;
                        memset(&t198, 0, sizeof t198);
                        GM_ST(uint8_t, ((uint8_t *)&t198 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t198 + 8), t197);
                        gm_b0_1 t199 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t194, &t198);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t200 = (void *)((uint8_t *)&F.l3);
                        gm_t88rcucg1b7uk t201 = gm_l2;
                        uint32_t t202 = gm_l20;
                        gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
                        gm_t3p8vkc54eco6 t204;
                        memset(&t204, 0, sizeof t204);
                        GM_ST(uint8_t, ((uint8_t *)&t204 + 0), ((uint8_t)5ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t204 + 8), t202);
                        gm_tatdvffhigav5 t205;
                        GM_ST(uint32_t, (uint8_t *)&t205 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t205 + 0), t201);
                        GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t205 + 8), t204);
                        GM_ST(gm_b16_8, ((uint8_t *)&t205 + 112), t203);
                        gm_t6lbkknhq90g4 t206;
                        GM_ST(uint8_t, (uint8_t *)&t206 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t206 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t206 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t206 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t206 + 8), t205);
                        gm_b0_1 t207 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t200, &t206);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb23:;
                {
                    uint8_t t208 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t209 = (uint8_t)(t208 == ((uint8_t)8ULL));
                    if (!t209) {
                        goto gm_lb24;
                    }
                    uint32_t t210 = GM_LD(uint32_t, ((((uint8_t *)t56) + 8) + 8));
                    gm_l23 = t210;
                    uint8_t t211 = (uint8_t)(GM_LD(void *, (((((uint8_t *)t56) + 8) + 8) + 8)) != 0);
                    if (!t211) {
                        goto gm_lb24;
                    }
                    void * t212 = GM_LD(void *, (((((uint8_t *)t56) + 8) + 8) + 8));
                    gm_l24 = t212;
                    gm_t88rcucg1b7uk t213 = gm_l2;
                    uint32_t t214 = gm_l23;
                    void * t215 = gm_l0;
                    void * t216 = gm_l24;
                    gm_t3p8vkc54eco6 t217;
                    memset(&t217, 0, sizeof t217);
                    GM_ST(uint8_t, ((uint8_t *)&t217 + 0), ((uint8_t)5ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t217 + 8), t214);
                    gm_b16_8 t218 = gm_f_lower_product_5gakcnb((void *)NULL, cx, NULL, t215, t216);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t219 = (void *)((uint8_t *)&F.l3);
                    gm_b0_1 t220 = gm_f_wrap_each_2nbqohg((void *)NULL, cx, NULL, t213, &t217, t218, t219);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb24:;
            }
            {
                {
                    uint8_t t221 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t222 = (uint8_t)(t221 == ((uint8_t)9ULL));
                    if (!t222) {
                        goto gm_lb25;
                    }
                    gm_b16_8 t223 = GM_LD(gm_b16_8, ((((uint8_t *)t56) + 8) + 8));
                    gm_l25 = t223;
                    {
                        void * t224 = gm_l0;
                        gm_t88rcucg1b7uk t225 = gm_l2;
                        gm_t3p8vkc54eco6 t226;
                        memset(&t226, 0, sizeof t226);
                        GM_ST(uint8_t, ((uint8_t *)&t226 + 0), ((uint8_t)6ULL));
                        gm_l48 = t226;
                        void * t227 = (void *)((uint8_t *)&gm_l48);
                        gm_b16_8 t228 = gm_f_sub_types_o2rpif3((void *)NULL, cx, NULL, t224, t225, t227);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l26 = t228;
                    }
                    {
                        gm_trqfvmjtt4sij t229;
                        gm_f_list_99597qp((void *)&t229, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l27 = t229;
                    }
                    gm_b16_8 t230 = gm_l26;
                    gm_l28 = t230;
                    gm_l29 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t231 = gm_l29;
                            uint64_t t232 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                            uint8_t t233 = (t231 < t232);
                            if (!t233) {
                                goto gm_lb26;
                            }
                            {
                                void * t234 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                uint64_t t236 = gm_l29;
                                {
                                    {
                                        gm_t88rcucg1b7uk t237 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t234) + (uintptr_t)t236 * 4));
                                        gm_l30 = t237;
                                        void * t238 = (void *)((uint8_t *)&F.l27);
                                        gm_t88rcucg1b7uk t239 = gm_l30;
                                        gm_t6lbkknhq90g4 t240;
                                        memset(&t240, 0, sizeof t240);
                                        GM_ST(uint8_t, ((uint8_t *)&t240 + 0), ((uint8_t)0ULL));
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t240 + 8), t239);
                                        gm_b0_1 t241 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t238, &t240);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb29;
                                    }
gm_lb30:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 181, 13);
                                }
gm_lb29:;
                            }
gm_lb28:;
                            uint64_t t242 = gm_l29;
                            uint64_t t243 = (uint64_t)((uint64_t)t242 + (uint64_t)((uint64_t)1ULL));
                            gm_l29 = t243;
                        }
                    }
gm_lb26:;
                    {
                        gm_trqfvmjtt4sij t244;
                        gm_f_list_furncbs((void *)&t244, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l31 = t244;
                    }
                    void * t245 = (void *)((uint8_t *)&F.l31);
                    gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
                    gm_b0_1 t247 = gm_f_push_s94euqb((void *)NULL, cx, NULL, t245, t246);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t248 = gm_l25;
                    gm_l32 = t248;
                    gm_l33 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t249 = gm_l33;
                            uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                            uint8_t t251 = (t249 < t250);
                            if (!t251) {
                                goto gm_lb31;
                            }
                            {
                                void * t252 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                uint64_t t254 = gm_l33;
                                {
                                    {
                                        gm_ttggq7ng4kp3p t255 = GM_LD(gm_ttggq7ng4kp3p, (((uint8_t *)t252) + (uintptr_t)t254 * 16));
                                        gm_l34 = t255;
                                        void * t256 = gm_l0;
                                        void * t257 = GM_LD(void *, (((uint8_t *)&gm_l34) + 8));
                                        gm_b16_8 t258 = gm_f_lower_product_5gakcnb((void *)NULL, cx, NULL, t256, t257);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l35 = t258;
                                        {
                                            gm_trqfvmjtt4sij t259;
                                            gm_f_list_furncbs((void *)&t259, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.l36 = t259;
                                        }
                                        gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                                        gm_l37 = t260;
                                        gm_l38 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t261 = gm_l38;
                                                uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                uint8_t t263 = (t261 < t262);
                                                if (!t263) {
                                                    goto gm_lb36;
                                                }
                                                {
                                                    void * t264 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                    uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                    uint64_t t266 = gm_l38;
                                                    {
                                                        {
                                                            gm_b16_8 t267 = GM_LD(gm_b16_8, (((uint8_t *)t264) + (uintptr_t)t266 * 16));
                                                            gm_l39 = t267;
                                                            gm_b16_8 t268 = gm_l35;
                                                            gm_l40 = t268;
                                                            gm_l41 = ((uint64_t)0ULL);
                                                            {
                                                                for (;;) {
                                                                    uint64_t t269 = gm_l41;
                                                                    uint64_t t270 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                                                    uint8_t t271 = (t269 < t270);
                                                                    if (!t271) {
                                                                        goto gm_lb41;
                                                                    }
                                                                    {
                                                                        void * t272 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                                                        uint64_t t273 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                                                        uint64_t t274 = gm_l41;
                                                                        {
                                                                            {
                                                                                {
                                                                                    memmove(((uint8_t *)&F.l42), (((uint8_t *)t272) + (uintptr_t)t274 * 136), 136);
                                                                                }
                                                                                {
                                                                                    gm_trqfvmjtt4sij t275;
                                                                                    gm_f_list_99597qp((void *)&t275, (void *)NULL, cx, NULL);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    F.l43 = t275;
                                                                                }
                                                                                void * t276 = (void *)((uint8_t *)&F.l43);
                                                                                gm_b16_8 t277 = gm_l39;
                                                                                gm_b16_8 t278 = GM_LD(gm_b16_8, ((uint8_t *)&t277));
                                                                                gm_b0_1 t279 = gm_f_extend_eht4gub((void *)NULL, cx, NULL, t276, t278);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                uint32_t t280 = GM_LD(uint32_t, ((uint8_t *)&gm_l34));
                                                                                uint64_t t281 = (uint64_t)t280;
                                                                                uint64_t t282 = GM_LD(uint64_t, (((uint8_t *)&F.l43) + 8));
                                                                                uint8_t t283 = (t281 < t282);
                                                                                if (t283) {
                                                                                    void * t284 = GM_LD(void *, ((uint8_t *)&F.l43));
                                                                                    uint64_t t285 = GM_LD(uint64_t, (((uint8_t *)&F.l43) + 8));
                                                                                    uint32_t t286 = GM_LD(uint32_t, ((uint8_t *)&gm_l34));
                                                                                    if ((uintptr_t)t286 >= (uintptr_t)(t285)) gm_trap_index((uintptr_t)t286, t285, gm_src8lmgjh8bsvgp, 191, 54);
                                                                                    memmove((((uint8_t *)t284) + (uintptr_t)t286 * 136), ((uint8_t *)&F.l42), 136);
                                                                                }
                                                                                void * t287 = (void *)((uint8_t *)&F.l36);
                                                                                gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
                                                                                gm_b0_1 t289 = gm_f_push_s94euqb((void *)NULL, cx, NULL, t287, t288);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                goto gm_lb44;
                                                                            }
gm_lb45:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 188, 21);
                                                                        }
gm_lb44:;
                                                                    }
gm_lb43:;
                                                                    uint64_t t290 = gm_l41;
                                                                    uint64_t t291 = (uint64_t)((uint64_t)t290 + (uint64_t)((uint64_t)1ULL));
                                                                    gm_l41 = t291;
                                                                }
                                                            }
gm_lb41:;
                                                            goto gm_lb39;
                                                        }
gm_lb40:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 187, 17);
                                                    }
gm_lb39:;
                                                }
gm_lb38:;
                                                uint64_t t292 = gm_l38;
                                                uint64_t t293 = (uint64_t)((uint64_t)t292 + (uint64_t)((uint64_t)1ULL));
                                                gm_l38 = t293;
                                            }
                                        }
gm_lb36:;
                                        {
                                            memmove(((uint8_t *)&F.l31), ((uint8_t *)&F.l36), 40);
                                        }
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 184, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t294 = gm_l33;
                            uint64_t t295 = (uint64_t)((uint64_t)t294 + (uint64_t)((uint64_t)1ULL));
                            gm_l33 = t295;
                        }
                    }
gm_lb31:;
                    gm_b16_8 t296 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                    gm_l44 = t296;
                    gm_l45 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t297 = gm_l45;
                            uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                            uint8_t t299 = (t297 < t298);
                            if (!t299) {
                                goto gm_lb46;
                            }
                            {
                                void * t300 = GM_LD(void *, ((uint8_t *)&gm_l44));
                                uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                uint64_t t302 = gm_l45;
                                {
                                    {
                                        gm_b16_8 t303 = GM_LD(gm_b16_8, (((uint8_t *)t300) + (uintptr_t)t302 * 16));
                                        gm_l46 = t303;
                                        {
                                            void * t304 = (void *)((uint8_t *)&F.l3);
                                            gm_t88rcucg1b7uk t305 = gm_l2;
                                            gm_b16_8 t306 = gm_l46;
                                            gm_t3p8vkc54eco6 t307;
                                            memset(&t307, 0, sizeof t307);
                                            GM_ST(uint8_t, ((uint8_t *)&t307 + 0), ((uint8_t)6ULL));
                                            gm_tatdvffhigav5 t308;
                                            GM_ST(uint32_t, (uint8_t *)&t308 + 4, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t308 + 0), t305);
                                            GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t308 + 8), t307);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t308 + 112), t306);
                                            gm_t6lbkknhq90g4 t309;
                                            GM_ST(uint8_t, (uint8_t *)&t309 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t309 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t309 + 4, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t309 + 0), ((uint8_t)1ULL));
                                            GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t309 + 8), t308);
                                            gm_b0_1 t310 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t304, &t309);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb49;
                                    }
gm_lb50:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 197, 13);
                                }
gm_lb49:;
                            }
gm_lb48:;
                            uint64_t t311 = gm_l45;
                            uint64_t t312 = (uint64_t)((uint64_t)t311 + (uint64_t)((uint64_t)1ULL));
                            gm_l45 = t312;
                        }
                    }
gm_lb46:;
                    goto gm_lb1;
                }
gm_lb25:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 154, 5);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        F.ret = t313;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_lower_product_5gakcnb_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_lower_product_5gakcnb F;
    void * gm_l0; /* s */
    void * gm_l1; /* p */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_b16_8 gm_l4; /* no_subs */
    gm_b16_8 gm_l5; /* ps */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    void * gm_l8; /* q */
    void * gm_l9; /* e */
    uint8_t gm_l10; /* b */
    gm_b16_8 gm_l12; /* b */
    uint8_t gm_l15; /* inclusive */
    void * gm_l17; /* q */
    void * gm_l18; /* q */
    void * gm_l19; /* q */
    uint32_t gm_l20; /* v */
    gm_b16_8 gm_l21; /* subs_tys */
    uint32_t gm_l23; /* v */
    void * gm_l24; /* q */
    gm_b16_8 gm_l25; /* fs */
    gm_b16_8 gm_l26; /* tys */
    gm_b16_8 gm_l28; /* <tmp> */
    uint64_t gm_l29; /* <tmp> */
    gm_t88rcucg1b7uk gm_l30; /* t */
    gm_b16_8 gm_l32; /* <tmp> */
    uint64_t gm_l33; /* <tmp> */
    gm_ttggq7ng4kp3p gm_l34; /* f */
    gm_b16_8 gm_l35; /* options */
    gm_b16_8 gm_l37; /* <tmp> */
    uint64_t gm_l38; /* <tmp> */
    gm_b16_8 gm_l39; /* c */
    gm_b16_8 gm_l40; /* <tmp> */
    uint64_t gm_l41; /* <tmp> */
    gm_b16_8 gm_l44; /* <tmp> */
    uint64_t gm_l45; /* <tmp> */
    gm_b16_8 gm_l46; /* subs */
    GM_STACK_CHECK(&F, 6542u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_t3p8vkc54eco6 gm_l47;
    gm_t3p8vkc54eco6 gm_l48;
    {
        void * t52 = gm_l1;
        gm_t88rcucg1b7uk t53 = GM_LD(gm_t88rcucg1b7uk, ((uint8_t *)t52));
        gm_l2 = t53;
        gm_trqfvmjtt4sij t54;
        gm_f_list_99597qp_sso7d0d((void *)&t54, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t54;
        gm_b16_8 t55 = gm_f_empty_slice_6rs1n5s();
        gm_l4 = t55;
        void * t56 = gm_l1;
        {
            {
                {
                    {
                        {
                            uint8_t t57 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)0ULL));
                            if (!t58) {
                                goto gm_lb4;
                            }
                            goto gm_lb3;
                        }
gm_lb4:;
                        {
                            uint8_t t59 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                            uint8_t t60 = (uint8_t)(t59 == ((uint8_t)1ULL));
                            if (!t60) {
                                goto gm_lb5;
                            }
                            goto gm_lb3;
                        }
gm_lb5:;
                        goto gm_lb2;
                    }
gm_lb3:;
                    void * t61 = (void *)((uint8_t *)&F.l3);
                    gm_t88rcucg1b7uk t62 = gm_l2;
                    gm_t6lbkknhq90g4 t63;
                    memset(&t63, 0, sizeof t63);
                    GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)0ULL));
                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t63 + 8), t62);
                    gm_b0_1 t64 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t61, &t63);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb2:;
                {
                    uint8_t t65 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t66 = (uint8_t)(t65 == ((uint8_t)10ULL));
                    if (!t66) {
                        goto gm_lb6;
                    }
                    gm_b16_8 t67 = GM_LD(gm_b16_8, ((((uint8_t *)t56) + 8) + 8));
                    gm_l5 = t67;
                    gm_b16_8 t68 = gm_l5;
                    gm_l6 = t68;
                    gm_l7 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t69 = gm_l7;
                            uint64_t t70 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                            uint8_t t71 = (t69 < t70);
                            if (!t71) {
                                goto gm_lb7;
                            }
                            {
                                void * t72 = GM_LD(void *, ((uint8_t *)&gm_l6));
                                uint64_t t73 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                                uint64_t t74 = gm_l7;
                                {
                                    {
                                        void * t75 = GM_LD(void *, (((uint8_t *)t72) + (uintptr_t)t74 * 8));
                                        gm_l8 = t75;
                                        void * t76 = (void *)((uint8_t *)&F.l3);
                                        void * t77 = gm_l0;
                                        void * t78 = gm_l8;
                                        gm_b16_8 t79 = gm_f_lower_product_5gakcnb_sso7d0d((void *)NULL, cx, NULL, t77, t78);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t80 = GM_LD(gm_b16_8, ((uint8_t *)&t79));
                                        gm_b0_1 t81 = gm_f_extend_eht4gub_sso7d0d((void *)NULL, cx, NULL, t76, t80);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb10;
                                    }
gm_lb11:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 156, 20);
                                }
gm_lb10:;
                            }
gm_lb9:;
                            uint64_t t82 = gm_l7;
                            uint64_t t83 = (uint64_t)((uint64_t)t82 + (uint64_t)((uint64_t)1ULL));
                            gm_l7 = t83;
                        }
                    }
gm_lb7:;
                    goto gm_lb1;
                }
gm_lb6:;
                {
                    uint8_t t84 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t85 = (uint8_t)(t84 == ((uint8_t)2ULL));
                    if (!t85) {
                        goto gm_lb12;
                    }
                    void * t86 = GM_LD(void *, ((((uint8_t *)t56) + 8) + 8));
                    gm_l9 = t86;
                    void * t87 = gm_l9;
                    {
                        {
                            uint8_t t88 = GM_LD(uint8_t, ((((uint8_t *)t87) + 8) + 0));
                            uint8_t t89 = (uint8_t)(t88 == ((uint8_t)3ULL));
                            if (!t89) {
                                goto gm_lb14;
                            }
                            uint8_t t90 = GM_LD(uint8_t, ((((uint8_t *)t87) + 8) + 8));
                            gm_l10 = t90;
                            {
                                void * t91 = (void *)((uint8_t *)&F.l3);
                                gm_t88rcucg1b7uk t92 = gm_l2;
                                uint8_t t93 = gm_l10;
                                gm_b16_8 t94 = gm_l4;
                                gm_t3p8vkc54eco6 t95;
                                memset(&t95, 0, sizeof t95);
                                GM_ST(uint8_t, ((uint8_t *)&t95 + 0), ((uint8_t)0ULL));
                                GM_ST(uint8_t, ((uint8_t *)&t95 + 8), t93);
                                gm_tatdvffhigav5 t96;
                                GM_ST(uint32_t, (uint8_t *)&t96 + 4, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t96 + 0), t92);
                                GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t96 + 8), t95);
                                GM_ST(gm_b16_8, ((uint8_t *)&t96 + 112), t94);
                                gm_t6lbkknhq90g4 t97;
                                GM_ST(uint8_t, (uint8_t *)&t97 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t97 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t97 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t97 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t97 + 8), t96);
                                gm_b0_1 t98 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t91, &t97);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb13;
                        }
gm_lb14:;
                        {
                            uint8_t t99 = GM_LD(uint8_t, ((((uint8_t *)t87) + 8) + 0));
                            uint8_t t100 = (uint8_t)(t99 == ((uint8_t)0ULL));
                            if (!t100) {
                                goto gm_lb15;
                            }
                            {
                                memmove(((uint8_t *)&F.l11), ((((uint8_t *)t87) + 8) + 8), 48);
                            }
                            {
                                void * t101 = (void *)((uint8_t *)&F.l3);
                                gm_t88rcucg1b7uk t102 = gm_l2;
                                gm_tbil905j7kv47 t103 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l11));
                                gm_tbil905j7kv47 t104 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l11));
                                gm_t5sshbe29di0m t105;
                                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t105 + 0), t103);
                                GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t105 + 48), t104);
                                gm_b16_8 t106 = gm_l4;
                                gm_t3p8vkc54eco6 t107;
                                GM_ST(uint8_t, (uint8_t *)&t107 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t107 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t107 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t107 + 0), ((uint8_t)7ULL));
                                GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&t107 + 8), t105);
                                gm_tatdvffhigav5 t108;
                                GM_ST(uint32_t, (uint8_t *)&t108 + 4, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t108 + 0), t102);
                                GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t108 + 8), t107);
                                GM_ST(gm_b16_8, ((uint8_t *)&t108 + 112), t106);
                                gm_t6lbkknhq90g4 t109;
                                GM_ST(uint8_t, (uint8_t *)&t109 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t109 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t109 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t109 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t109 + 8), t108);
                                gm_b0_1 t110 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t101, &t109);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb13;
                        }
gm_lb15:;
                        {
                            uint8_t t111 = GM_LD(uint8_t, ((((uint8_t *)t87) + 8) + 0));
                            uint8_t t112 = (uint8_t)(t111 == ((uint8_t)4ULL));
                            if (!t112) {
                                goto gm_lb16;
                            }
                            gm_b16_8 t113 = GM_LD(gm_b16_8, ((((uint8_t *)t87) + 8) + 8));
                            gm_l12 = t113;
                            {
                                void * t114 = (void *)((uint8_t *)&F.l3);
                                gm_t88rcucg1b7uk t115 = gm_l2;
                                gm_b16_8 t116 = gm_l12;
                                gm_b16_8 t117 = gm_l4;
                                gm_t3p8vkc54eco6 t118;
                                memset(&t118, 0, sizeof t118);
                                GM_ST(uint8_t, ((uint8_t *)&t118 + 0), ((uint8_t)8ULL));
                                GM_ST(gm_b16_8, ((uint8_t *)&t118 + 8), t116);
                                gm_tatdvffhigav5 t119;
                                GM_ST(uint32_t, (uint8_t *)&t119 + 4, 0);
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t119 + 0), t115);
                                GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t119 + 8), t118);
                                GM_ST(gm_b16_8, ((uint8_t *)&t119 + 112), t117);
                                gm_t6lbkknhq90g4 t120;
                                GM_ST(uint8_t, (uint8_t *)&t120 + 1, 0);
                                GM_ST(uint16_t, (uint8_t *)&t120 + 2, 0);
                                GM_ST(uint32_t, (uint8_t *)&t120 + 4, 0);
                                GM_ST(uint8_t, ((uint8_t *)&t120 + 0), ((uint8_t)1ULL));
                                GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t120 + 8), t119);
                                gm_b0_1 t121 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t114, &t120);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb13;
                        }
gm_lb16:;
                        {
                            void * t122 = (void *)((uint8_t *)&F.l3);
                            gm_t88rcucg1b7uk t123 = gm_l2;
                            gm_t6lbkknhq90g4 t124;
                            memset(&t124, 0, sizeof t124);
                            GM_ST(uint8_t, ((uint8_t *)&t124 + 0), ((uint8_t)0ULL));
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t124 + 8), t123);
                            gm_b0_1 t125 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t122, &t124);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            goto gm_lb13;
                        }
gm_lb17:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 157, 22);
                    }
gm_lb13:;
                    goto gm_lb1;
                }
gm_lb12:;
            }
            {
                {
                    uint8_t t126 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t127 = (uint8_t)(t126 == ((uint8_t)3ULL));
                    if (!t127) {
                        goto gm_lb18;
                    }
                    {
                        memmove(((uint8_t *)&F.l13), ((((uint8_t *)t56) + 8) + 8), 48);
                    }
                    {
                        memmove(((uint8_t *)&F.l14), (((((uint8_t *)t56) + 8) + 8) + 48), 48);
                    }
                    uint8_t t128 = GM_LD(uint8_t, (((((uint8_t *)t56) + 8) + 8) + 96));
                    gm_l15 = t128;
                    uint8_t t129 = gm_l15;
                    if (t129) {
                        memmove(((uint8_t *)&F.l16), ((uint8_t *)&F.l14), 48);
                    } else {
                        gm_tbil905j7kv47 t130 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l14));
                        gm_tbil905j7kv47 t131;
                        gm_f_one_08qg1op_sso7d0d((void *)&t131, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_f_sub_pktm5cr_sso7d0d((void *)&F.l16, (void *)NULL, cx, NULL, &t130, &t131);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t132 = (void *)((uint8_t *)&F.l3);
                        gm_t88rcucg1b7uk t133 = gm_l2;
                        gm_tbil905j7kv47 t134 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l13));
                        gm_tbil905j7kv47 t135 = GM_LD(gm_tbil905j7kv47, ((uint8_t *)&F.l16));
                        gm_t5sshbe29di0m t136;
                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t136 + 0), t134);
                        GM_ST(gm_tbil905j7kv47, ((uint8_t *)&t136 + 48), t135);
                        gm_b16_8 t137 = gm_l4;
                        gm_t3p8vkc54eco6 t138;
                        GM_ST(uint8_t, (uint8_t *)&t138 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t138 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t138 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t138 + 0), ((uint8_t)7ULL));
                        GM_ST(gm_t5sshbe29di0m, ((uint8_t *)&t138 + 8), t136);
                        gm_tatdvffhigav5 t139;
                        GM_ST(uint32_t, (uint8_t *)&t139 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t139 + 0), t133);
                        GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t139 + 8), t138);
                        GM_ST(gm_b16_8, ((uint8_t *)&t139 + 112), t137);
                        gm_t6lbkknhq90g4 t140;
                        GM_ST(uint8_t, (uint8_t *)&t140 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t140 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t140 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t140 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t140 + 8), t139);
                        gm_b0_1 t141 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t132, &t140);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb18:;
                {
                    uint8_t t142 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t143 = (uint8_t)(t142 == ((uint8_t)4ULL));
                    if (!t143) {
                        goto gm_lb19;
                    }
                    {
                        void * t144 = (void *)((uint8_t *)&F.l3);
                        gm_t88rcucg1b7uk t145 = gm_l2;
                        gm_b16_8 t146 = gm_l4;
                        gm_t3p8vkc54eco6 t147;
                        memset(&t147, 0, sizeof t147);
                        GM_ST(uint8_t, ((uint8_t *)&t147 + 0), ((uint8_t)1ULL));
                        gm_tatdvffhigav5 t148;
                        GM_ST(uint32_t, (uint8_t *)&t148 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t148 + 0), t145);
                        GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t148 + 8), t147);
                        GM_ST(gm_b16_8, ((uint8_t *)&t148 + 112), t146);
                        gm_t6lbkknhq90g4 t149;
                        GM_ST(uint8_t, (uint8_t *)&t149 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t149 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t149 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t149 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t149 + 8), t148);
                        gm_b0_1 t150 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t144, &t149);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb19:;
                {
                    uint8_t t151 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t152 = (uint8_t)(t151 == ((uint8_t)5ULL));
                    if (!t152) {
                        goto gm_lb20;
                    }
                    void * t153 = GM_LD(void *, ((((uint8_t *)t56) + 8) + 8));
                    gm_l17 = t153;
                    gm_t88rcucg1b7uk t154 = gm_l2;
                    void * t155 = gm_l0;
                    void * t156 = gm_l17;
                    gm_t3p8vkc54eco6 t157;
                    memset(&t157, 0, sizeof t157);
                    GM_ST(uint8_t, ((uint8_t *)&t157 + 0), ((uint8_t)2ULL));
                    gm_b16_8 t158 = gm_f_lower_product_5gakcnb_sso7d0d((void *)NULL, cx, NULL, t155, t156);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t159 = (void *)((uint8_t *)&F.l3);
                    gm_b0_1 t160 = gm_f_wrap_each_2nbqohg_sso7d0d((void *)NULL, cx, NULL, t154, &t157, t158, t159);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb20:;
                {
                    uint8_t t161 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t162 = (uint8_t)(t161 == ((uint8_t)6ULL));
                    if (!t162) {
                        goto gm_lb21;
                    }
                    void * t163 = GM_LD(void *, ((((uint8_t *)t56) + 8) + 8));
                    gm_l18 = t163;
                    gm_t88rcucg1b7uk t164 = gm_l2;
                    void * t165 = gm_l0;
                    void * t166 = gm_l18;
                    gm_t3p8vkc54eco6 t167;
                    memset(&t167, 0, sizeof t167);
                    GM_ST(uint8_t, ((uint8_t *)&t167 + 0), ((uint8_t)3ULL));
                    gm_b16_8 t168 = gm_f_lower_product_5gakcnb_sso7d0d((void *)NULL, cx, NULL, t165, t166);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t169 = (void *)((uint8_t *)&F.l3);
                    gm_b0_1 t170 = gm_f_wrap_each_2nbqohg_sso7d0d((void *)NULL, cx, NULL, t164, &t167, t168, t169);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb21:;
            }
            {
                {
                    uint8_t t171 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t172 = (uint8_t)(t171 == ((uint8_t)7ULL));
                    if (!t172) {
                        goto gm_lb22;
                    }
                    void * t173 = GM_LD(void *, ((((uint8_t *)t56) + 8) + 8));
                    gm_l19 = t173;
                    gm_t88rcucg1b7uk t174 = gm_l2;
                    void * t175 = gm_l0;
                    void * t176 = gm_l19;
                    gm_t3p8vkc54eco6 t177;
                    memset(&t177, 0, sizeof t177);
                    GM_ST(uint8_t, ((uint8_t *)&t177 + 0), ((uint8_t)4ULL));
                    gm_b16_8 t178 = gm_f_lower_product_5gakcnb_sso7d0d((void *)NULL, cx, NULL, t175, t176);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t179 = (void *)((uint8_t *)&F.l3);
                    gm_b0_1 t180 = gm_f_wrap_each_2nbqohg_sso7d0d((void *)NULL, cx, NULL, t174, &t177, t178, t179);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb22:;
                {
                    uint8_t t181 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t182 = (uint8_t)(t181 == ((uint8_t)8ULL));
                    if (!t182) {
                        goto gm_lb23;
                    }
                    uint32_t t183 = GM_LD(uint32_t, ((((uint8_t *)t56) + 8) + 8));
                    gm_l20 = t183;
                    uint8_t t184 = (uint8_t)(GM_LD(void *, (((((uint8_t *)t56) + 8) + 8) + 8)) != 0);
                    if (t184) {
                        goto gm_lb23;
                    }
                    {
                        void * t185 = gm_l0;
                        gm_t88rcucg1b7uk t186 = gm_l2;
                        uint32_t t187 = gm_l20;
                        gm_t3p8vkc54eco6 t188;
                        memset(&t188, 0, sizeof t188);
                        GM_ST(uint8_t, ((uint8_t *)&t188 + 0), ((uint8_t)5ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t188 + 8), t187);
                        gm_l47 = t188;
                        void * t189 = (void *)((uint8_t *)&gm_l47);
                        gm_b16_8 t190 = gm_f_sub_types_o2rpif3_sso7d0d((void *)NULL, cx, NULL, t185, t186, t189);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l21 = t190;
                    }
                    {
                        gm_trqfvmjtt4sij t191;
                        gm_f_list_99597qp_sso7d0d((void *)&t191, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l22 = t191;
                    }
                    uint64_t t192 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                    uint8_t t193 = (t192 > ((uint64_t)0ULL));
                    if (t193) {
                        void * t194 = (void *)((uint8_t *)&F.l22);
                        void * t195 = GM_LD(void *, ((uint8_t *)&gm_l21));
                        uint64_t t196 = GM_LD(uint64_t, (((uint8_t *)&gm_l21) + 8));
                        gm_t88rcucg1b7uk t197 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t195) + (uintptr_t)((uint64_t)0ULL) * 4));
                        gm_t6lbkknhq90g4 t198;
                        memset(&t198, 0, sizeof t198);
                        GM_ST(uint8_t, ((uint8_t *)&t198 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t198 + 8), t197);
                        gm_b0_1 t199 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t194, &t198);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        void * t200 = (void *)((uint8_t *)&F.l3);
                        gm_t88rcucg1b7uk t201 = gm_l2;
                        uint32_t t202 = gm_l20;
                        gm_b16_8 t203 = GM_LD(gm_b16_8, ((uint8_t *)&F.l22));
                        gm_t3p8vkc54eco6 t204;
                        memset(&t204, 0, sizeof t204);
                        GM_ST(uint8_t, ((uint8_t *)&t204 + 0), ((uint8_t)5ULL));
                        GM_ST(uint32_t, ((uint8_t *)&t204 + 8), t202);
                        gm_tatdvffhigav5 t205;
                        GM_ST(uint32_t, (uint8_t *)&t205 + 4, 0);
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t205 + 0), t201);
                        GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t205 + 8), t204);
                        GM_ST(gm_b16_8, ((uint8_t *)&t205 + 112), t203);
                        gm_t6lbkknhq90g4 t206;
                        GM_ST(uint8_t, (uint8_t *)&t206 + 1, 0);
                        GM_ST(uint16_t, (uint8_t *)&t206 + 2, 0);
                        GM_ST(uint32_t, (uint8_t *)&t206 + 4, 0);
                        GM_ST(uint8_t, ((uint8_t *)&t206 + 0), ((uint8_t)1ULL));
                        GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t206 + 8), t205);
                        gm_b0_1 t207 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t200, &t206);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    goto gm_lb1;
                }
gm_lb23:;
                {
                    uint8_t t208 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t209 = (uint8_t)(t208 == ((uint8_t)8ULL));
                    if (!t209) {
                        goto gm_lb24;
                    }
                    uint32_t t210 = GM_LD(uint32_t, ((((uint8_t *)t56) + 8) + 8));
                    gm_l23 = t210;
                    uint8_t t211 = (uint8_t)(GM_LD(void *, (((((uint8_t *)t56) + 8) + 8) + 8)) != 0);
                    if (!t211) {
                        goto gm_lb24;
                    }
                    void * t212 = GM_LD(void *, (((((uint8_t *)t56) + 8) + 8) + 8));
                    gm_l24 = t212;
                    gm_t88rcucg1b7uk t213 = gm_l2;
                    uint32_t t214 = gm_l23;
                    void * t215 = gm_l0;
                    void * t216 = gm_l24;
                    gm_t3p8vkc54eco6 t217;
                    memset(&t217, 0, sizeof t217);
                    GM_ST(uint8_t, ((uint8_t *)&t217 + 0), ((uint8_t)5ULL));
                    GM_ST(uint32_t, ((uint8_t *)&t217 + 8), t214);
                    gm_b16_8 t218 = gm_f_lower_product_5gakcnb_sso7d0d((void *)NULL, cx, NULL, t215, t216);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    void * t219 = (void *)((uint8_t *)&F.l3);
                    gm_b0_1 t220 = gm_f_wrap_each_2nbqohg_sso7d0d((void *)NULL, cx, NULL, t213, &t217, t218, t219);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    goto gm_lb1;
                }
gm_lb24:;
            }
            {
                {
                    uint8_t t221 = GM_LD(uint8_t, ((((uint8_t *)t56) + 8) + 0));
                    uint8_t t222 = (uint8_t)(t221 == ((uint8_t)9ULL));
                    if (!t222) {
                        goto gm_lb25;
                    }
                    gm_b16_8 t223 = GM_LD(gm_b16_8, ((((uint8_t *)t56) + 8) + 8));
                    gm_l25 = t223;
                    {
                        void * t224 = gm_l0;
                        gm_t88rcucg1b7uk t225 = gm_l2;
                        gm_t3p8vkc54eco6 t226;
                        memset(&t226, 0, sizeof t226);
                        GM_ST(uint8_t, ((uint8_t *)&t226 + 0), ((uint8_t)6ULL));
                        gm_l48 = t226;
                        void * t227 = (void *)((uint8_t *)&gm_l48);
                        gm_b16_8 t228 = gm_f_sub_types_o2rpif3_sso7d0d((void *)NULL, cx, NULL, t224, t225, t227);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_l26 = t228;
                    }
                    {
                        gm_trqfvmjtt4sij t229;
                        gm_f_list_99597qp_sso7d0d((void *)&t229, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l27 = t229;
                    }
                    gm_b16_8 t230 = gm_l26;
                    gm_l28 = t230;
                    gm_l29 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t231 = gm_l29;
                            uint64_t t232 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                            uint8_t t233 = (t231 < t232);
                            if (!t233) {
                                goto gm_lb26;
                            }
                            {
                                void * t234 = GM_LD(void *, ((uint8_t *)&gm_l28));
                                uint64_t t235 = GM_LD(uint64_t, (((uint8_t *)&gm_l28) + 8));
                                uint64_t t236 = gm_l29;
                                {
                                    {
                                        gm_t88rcucg1b7uk t237 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t234) + (uintptr_t)t236 * 4));
                                        gm_l30 = t237;
                                        void * t238 = (void *)((uint8_t *)&F.l27);
                                        gm_t88rcucg1b7uk t239 = gm_l30;
                                        gm_t6lbkknhq90g4 t240;
                                        memset(&t240, 0, sizeof t240);
                                        GM_ST(uint8_t, ((uint8_t *)&t240 + 0), ((uint8_t)0ULL));
                                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t240 + 8), t239);
                                        gm_b0_1 t241 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t238, &t240);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        goto gm_lb29;
                                    }
gm_lb30:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 181, 13);
                                }
gm_lb29:;
                            }
gm_lb28:;
                            uint64_t t242 = gm_l29;
                            uint64_t t243 = (uint64_t)((uint64_t)t242 + (uint64_t)((uint64_t)1ULL));
                            gm_l29 = t243;
                        }
                    }
gm_lb26:;
                    {
                        gm_trqfvmjtt4sij t244;
                        gm_f_list_furncbs_sso7d0d((void *)&t244, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l31 = t244;
                    }
                    void * t245 = (void *)((uint8_t *)&F.l31);
                    gm_b16_8 t246 = GM_LD(gm_b16_8, ((uint8_t *)&F.l27));
                    gm_b0_1 t247 = gm_f_push_s94euqb_sso7d0d((void *)NULL, cx, NULL, t245, t246);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                    gm_b16_8 t248 = gm_l25;
                    gm_l32 = t248;
                    gm_l33 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t249 = gm_l33;
                            uint64_t t250 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                            uint8_t t251 = (t249 < t250);
                            if (!t251) {
                                goto gm_lb31;
                            }
                            {
                                void * t252 = GM_LD(void *, ((uint8_t *)&gm_l32));
                                uint64_t t253 = GM_LD(uint64_t, (((uint8_t *)&gm_l32) + 8));
                                uint64_t t254 = gm_l33;
                                {
                                    {
                                        gm_ttggq7ng4kp3p t255 = GM_LD(gm_ttggq7ng4kp3p, (((uint8_t *)t252) + (uintptr_t)t254 * 16));
                                        gm_l34 = t255;
                                        void * t256 = gm_l0;
                                        void * t257 = GM_LD(void *, (((uint8_t *)&gm_l34) + 8));
                                        gm_b16_8 t258 = gm_f_lower_product_5gakcnb_sso7d0d((void *)NULL, cx, NULL, t256, t257);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l35 = t258;
                                        {
                                            gm_trqfvmjtt4sij t259;
                                            gm_f_list_furncbs_sso7d0d((void *)&t259, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.l36 = t259;
                                        }
                                        gm_b16_8 t260 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                                        gm_l37 = t260;
                                        gm_l38 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t261 = gm_l38;
                                                uint64_t t262 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                uint8_t t263 = (t261 < t262);
                                                if (!t263) {
                                                    goto gm_lb36;
                                                }
                                                {
                                                    void * t264 = GM_LD(void *, ((uint8_t *)&gm_l37));
                                                    uint64_t t265 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                    uint64_t t266 = gm_l38;
                                                    {
                                                        {
                                                            gm_b16_8 t267 = GM_LD(gm_b16_8, (((uint8_t *)t264) + (uintptr_t)t266 * 16));
                                                            gm_l39 = t267;
                                                            gm_b16_8 t268 = gm_l35;
                                                            gm_l40 = t268;
                                                            gm_l41 = ((uint64_t)0ULL);
                                                            {
                                                                for (;;) {
                                                                    uint64_t t269 = gm_l41;
                                                                    uint64_t t270 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                                                    uint8_t t271 = (t269 < t270);
                                                                    if (!t271) {
                                                                        goto gm_lb41;
                                                                    }
                                                                    {
                                                                        void * t272 = GM_LD(void *, ((uint8_t *)&gm_l40));
                                                                        uint64_t t273 = GM_LD(uint64_t, (((uint8_t *)&gm_l40) + 8));
                                                                        uint64_t t274 = gm_l41;
                                                                        {
                                                                            {
                                                                                {
                                                                                    memmove(((uint8_t *)&F.l42), (((uint8_t *)t272) + (uintptr_t)t274 * 136), 136);
                                                                                }
                                                                                {
                                                                                    gm_trqfvmjtt4sij t275;
                                                                                    gm_f_list_99597qp_sso7d0d((void *)&t275, (void *)NULL, cx, NULL);
                                                                                    if (gm_unw.kind) {
                                                                                        goto gm_lad;
                                                                                    }
                                                                                    F.l43 = t275;
                                                                                }
                                                                                void * t276 = (void *)((uint8_t *)&F.l43);
                                                                                gm_b16_8 t277 = gm_l39;
                                                                                gm_b16_8 t278 = GM_LD(gm_b16_8, ((uint8_t *)&t277));
                                                                                gm_b0_1 t279 = gm_f_extend_eht4gub_sso7d0d((void *)NULL, cx, NULL, t276, t278);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                uint32_t t280 = GM_LD(uint32_t, ((uint8_t *)&gm_l34));
                                                                                uint64_t t281 = (uint64_t)t280;
                                                                                uint64_t t282 = GM_LD(uint64_t, (((uint8_t *)&F.l43) + 8));
                                                                                uint8_t t283 = (t281 < t282);
                                                                                if (t283) {
                                                                                    void * t284 = GM_LD(void *, ((uint8_t *)&F.l43));
                                                                                    uint64_t t285 = GM_LD(uint64_t, (((uint8_t *)&F.l43) + 8));
                                                                                    uint32_t t286 = GM_LD(uint32_t, ((uint8_t *)&gm_l34));
                                                                                    if ((uintptr_t)t286 >= (uintptr_t)(t285)) gm_trap_index((uintptr_t)t286, t285, gm_src8lmgjh8bsvgp, 191, 54);
                                                                                    memmove((((uint8_t *)t284) + (uintptr_t)t286 * 136), ((uint8_t *)&F.l42), 136);
                                                                                }
                                                                                void * t287 = (void *)((uint8_t *)&F.l36);
                                                                                gm_b16_8 t288 = GM_LD(gm_b16_8, ((uint8_t *)&F.l43));
                                                                                gm_b0_1 t289 = gm_f_push_s94euqb_sso7d0d((void *)NULL, cx, NULL, t287, t288);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                goto gm_lb44;
                                                                            }
gm_lb45:;
                                                                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 188, 21);
                                                                        }
gm_lb44:;
                                                                    }
gm_lb43:;
                                                                    uint64_t t290 = gm_l41;
                                                                    uint64_t t291 = (uint64_t)((uint64_t)t290 + (uint64_t)((uint64_t)1ULL));
                                                                    gm_l41 = t291;
                                                                }
                                                            }
gm_lb41:;
                                                            goto gm_lb39;
                                                        }
gm_lb40:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 187, 17);
                                                    }
gm_lb39:;
                                                }
gm_lb38:;
                                                uint64_t t292 = gm_l38;
                                                uint64_t t293 = (uint64_t)((uint64_t)t292 + (uint64_t)((uint64_t)1ULL));
                                                gm_l38 = t293;
                                            }
                                        }
gm_lb36:;
                                        {
                                            memmove(((uint8_t *)&F.l31), ((uint8_t *)&F.l36), 40);
                                        }
                                        goto gm_lb34;
                                    }
gm_lb35:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 184, 13);
                                }
gm_lb34:;
                            }
gm_lb33:;
                            uint64_t t294 = gm_l33;
                            uint64_t t295 = (uint64_t)((uint64_t)t294 + (uint64_t)((uint64_t)1ULL));
                            gm_l33 = t295;
                        }
                    }
gm_lb31:;
                    gm_b16_8 t296 = GM_LD(gm_b16_8, ((uint8_t *)&F.l31));
                    gm_l44 = t296;
                    gm_l45 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t297 = gm_l45;
                            uint64_t t298 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                            uint8_t t299 = (t297 < t298);
                            if (!t299) {
                                goto gm_lb46;
                            }
                            {
                                void * t300 = GM_LD(void *, ((uint8_t *)&gm_l44));
                                uint64_t t301 = GM_LD(uint64_t, (((uint8_t *)&gm_l44) + 8));
                                uint64_t t302 = gm_l45;
                                {
                                    {
                                        gm_b16_8 t303 = GM_LD(gm_b16_8, (((uint8_t *)t300) + (uintptr_t)t302 * 16));
                                        gm_l46 = t303;
                                        {
                                            void * t304 = (void *)((uint8_t *)&F.l3);
                                            gm_t88rcucg1b7uk t305 = gm_l2;
                                            gm_b16_8 t306 = gm_l46;
                                            gm_t3p8vkc54eco6 t307;
                                            memset(&t307, 0, sizeof t307);
                                            GM_ST(uint8_t, ((uint8_t *)&t307 + 0), ((uint8_t)6ULL));
                                            gm_tatdvffhigav5 t308;
                                            GM_ST(uint32_t, (uint8_t *)&t308 + 4, 0);
                                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t308 + 0), t305);
                                            GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t308 + 8), t307);
                                            GM_ST(gm_b16_8, ((uint8_t *)&t308 + 112), t306);
                                            gm_t6lbkknhq90g4 t309;
                                            GM_ST(uint8_t, (uint8_t *)&t309 + 1, 0);
                                            GM_ST(uint16_t, (uint8_t *)&t309 + 2, 0);
                                            GM_ST(uint32_t, (uint8_t *)&t309 + 4, 0);
                                            GM_ST(uint8_t, ((uint8_t *)&t309 + 0), ((uint8_t)1ULL));
                                            GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t309 + 8), t308);
                                            gm_b0_1 t310 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t304, &t309);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        goto gm_lb49;
                                    }
gm_lb50:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 197, 13);
                                }
gm_lb49:;
                            }
gm_lb48:;
                            uint64_t t311 = gm_l45;
                            uint64_t t312 = (uint64_t)((uint64_t)t311 + (uint64_t)((uint64_t)1ULL));
                            gm_l45 = t312;
                        }
                    }
gm_lb46:;
                    goto gm_lb1;
                }
gm_lb25:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 154, 5);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t313 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        F.ret = t313;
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
__attribute__((aligned(4))) gm_toceffb697p0u gm_f_nested_present_binding_r48665i(void * a0, uint8_t a1) {
    void *env = NULL; gm_node *cx = NULL; gm_node *inst = NULL;
    struct gm_fr_nested_present_binding_r48665i F;
    void * gm_l0; /* p */
    uint8_t gm_l1; /* top */
    void * gm_l2; /* q */
    void * gm_l3; /* q */
    void * gm_l4; /* q */
    gm_b16_8 gm_l5; /* alts */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    void * gm_l8; /* q */
    gm_tl874t2atnlh3 gm_l9; /* at */
    void * gm_l10; /* q */
    gm_b16_8 gm_l11; /* fs */
    gm_b16_8 gm_l12; /* <tmp> */
    uint64_t gm_l13; /* <tmp> */
    gm_ttggq7ng4kp3p gm_l14; /* f */
    gm_tl874t2atnlh3 gm_l15; /* at */
    GM_STACK_CHECK(&F, 762u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    uint8_t gm_l16;
    gm_toceffb697p0u gm_l17;
    gm_toceffb697p0u gm_l18;
    void * t32 = gm_l0;
    {
        {
            {
                {
                    uint8_t t33 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
                    uint8_t t34 = (uint8_t)(t33 == ((uint8_t)5ULL));
                    if (!t34) {
                        goto gm_lb4;
                    }
                    void * t35 = GM_LD(void *, ((((uint8_t *)t32) + 8) + 8));
                    gm_l2 = t35;
                    goto gm_lb3;
                }
gm_lb4:;
                {
                    uint8_t t36 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
                    uint8_t t37 = (uint8_t)(t36 == ((uint8_t)6ULL));
                    if (!t37) {
                        goto gm_lb5;
                    }
                    void * t38 = GM_LD(void *, ((((uint8_t *)t32) + 8) + 8));
                    gm_l2 = t38;
                    goto gm_lb3;
                }
gm_lb5:;
                goto gm_lb2;
            }
gm_lb3:;
            {
                {
                    uint8_t t39 = gm_l1;
                    uint8_t t40 = (uint8_t)!t39;
                    if (!t40) {
                        goto gm_lb7;
                    }
                    void * t41 = gm_l2;
                    {
                        {
                            uint8_t t42 = GM_LD(uint8_t, ((((uint8_t *)t41) + 8) + 0));
                            uint8_t t43 = (uint8_t)(t42 == ((uint8_t)1ULL));
                            if (!t43) {
                                goto gm_lb9;
                            }
                            gm_l16 = ((uint8_t)1);
                            goto gm_lb8;
                        }
gm_lb9:;
                        {
                            gm_l16 = ((uint8_t)0);
                            goto gm_lb8;
                        }
gm_lb10:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 106, 28);
                    }
gm_lb8:;
                    uint8_t t44 = gm_l16;
                    if (!t44) {
                        goto gm_lb7;
                    }
                    void * t45 = gm_l2;
                    gm_tl874t2atnlh3 t46 = GM_LD(gm_tl874t2atnlh3, (((uint8_t *)t45) + 120));
                    gm_toceffb697p0u t47;
                    GM_ST(uint8_t, (uint8_t *)&t47 + 13, 0);
                    GM_ST(uint16_t, (uint8_t *)&t47 + 14, 0);
                    GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t47), t46);
                    ((uint8_t *)&t47)[12] = 1;
                    F.ret = t47;
                    goto gm_fret;
                }
gm_lb7:;
            }
gm_lb6:;
            void * t48 = gm_l2;
            uint8_t t49 = gm_l1;
            gm_toceffb697p0u t50 = gm_f_nested_present_binding_r48665i(t48, t49);
            F.ret = t50;
            goto gm_fret;
        }
gm_lb2:;
        {
            uint8_t t51 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)7ULL));
            if (!t52) {
                goto gm_lb11;
            }
            void * t53 = GM_LD(void *, ((((uint8_t *)t32) + 8) + 8));
            gm_l4 = t53;
            void * t54 = gm_l4;
            uint8_t t55 = gm_l1;
            gm_toceffb697p0u t56 = gm_f_nested_present_binding_r48665i(t54, t55);
            F.ret = t56;
            goto gm_fret;
        }
gm_lb11:;
        {
            uint8_t t57 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
            uint8_t t58 = (uint8_t)(t57 == ((uint8_t)10ULL));
            if (!t58) {
                goto gm_lb12;
            }
            gm_b16_8 t59 = GM_LD(gm_b16_8, ((((uint8_t *)t32) + 8) + 8));
            gm_l5 = t59;
            gm_b16_8 t60 = gm_l5;
            gm_l6 = t60;
            gm_l7 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t61 = gm_l7;
                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint8_t t63 = (t61 < t62);
                    if (!t63) {
                        goto gm_lb13;
                    }
                    {
                        void * t64 = GM_LD(void *, ((uint8_t *)&gm_l6));
                        uint64_t t65 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                        uint64_t t66 = gm_l7;
                        {
                            {
                                void * t67 = GM_LD(void *, (((uint8_t *)t64) + (uintptr_t)t66 * 8));
                                gm_l8 = t67;
                                {
                                    {
                                        void * t68 = gm_l8;
                                        uint8_t t69 = gm_l1;
                                        gm_toceffb697p0u t70 = gm_f_nested_present_binding_r48665i(t68, t69);
                                        gm_l17 = t70;
                                        uint8_t t71 = (uint8_t)((((uint8_t *)&gm_l17))[12] != 0);
                                        if (!t71) {
                                            goto gm_lb19;
                                        }
                                        gm_tl874t2atnlh3 t72 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l17));
                                        gm_l9 = t72;
                                        gm_tl874t2atnlh3 t73 = gm_l9;
                                        gm_toceffb697p0u t74;
                                        GM_ST(uint8_t, (uint8_t *)&t74 + 13, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t74 + 14, 0);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t74), t73);
                                        ((uint8_t *)&t74)[12] = 1;
                                        F.ret = t74;
                                        goto gm_fret;
                                    }
gm_lb19:;
                                }
gm_lb18:;
                                goto gm_lb16;
                            }
gm_lb17:;
                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 111, 13);
                        }
gm_lb16:;
                    }
gm_lb15:;
                    uint64_t t75 = gm_l7;
                    uint64_t t76 = (uint64_t)((uint64_t)t75 + (uint64_t)((uint64_t)1ULL));
                    gm_l7 = t76;
                }
            }
gm_lb13:;
            goto gm_lb1;
        }
gm_lb12:;
        {
            uint8_t t77 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
            uint8_t t78 = (uint8_t)(t77 == ((uint8_t)8ULL));
            if (!t78) {
                goto gm_lb20;
            }
            uint8_t t79 = (uint8_t)(GM_LD(void *, (((((uint8_t *)t32) + 8) + 8) + 8)) != 0);
            if (t79) {
                goto gm_lb20;
            }
            goto gm_lb1;
        }
gm_lb20:;
        {
            uint8_t t80 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
            uint8_t t81 = (uint8_t)(t80 == ((uint8_t)8ULL));
            if (!t81) {
                goto gm_lb21;
            }
            uint8_t t82 = (uint8_t)(GM_LD(void *, (((((uint8_t *)t32) + 8) + 8) + 8)) != 0);
            if (!t82) {
                goto gm_lb21;
            }
            void * t83 = GM_LD(void *, (((((uint8_t *)t32) + 8) + 8) + 8));
            gm_l10 = t83;
            void * t84 = gm_l10;
            gm_toceffb697p0u t85 = gm_f_nested_present_binding_r48665i(t84, ((uint8_t)0));
            F.ret = t85;
            goto gm_fret;
        }
gm_lb21:;
        {
            uint8_t t86 = GM_LD(uint8_t, ((((uint8_t *)t32) + 8) + 0));
            uint8_t t87 = (uint8_t)(t86 == ((uint8_t)9ULL));
            if (!t87) {
                goto gm_lb22;
            }
            gm_b16_8 t88 = GM_LD(gm_b16_8, ((((uint8_t *)t32) + 8) + 8));
            gm_l11 = t88;
            gm_b16_8 t89 = gm_l11;
            gm_l12 = t89;
            gm_l13 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t90 = gm_l13;
                    uint64_t t91 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                    uint8_t t92 = (t90 < t91);
                    if (!t92) {
                        goto gm_lb23;
                    }
                    {
                        void * t93 = GM_LD(void *, ((uint8_t *)&gm_l12));
                        uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                        uint64_t t95 = gm_l13;
                        {
                            {
                                gm_ttggq7ng4kp3p t96 = GM_LD(gm_ttggq7ng4kp3p, (((uint8_t *)t93) + (uintptr_t)t95 * 16));
                                gm_l14 = t96;
                                {
                                    {
                                        void * t97 = GM_LD(void *, (((uint8_t *)&gm_l14) + 8));
                                        gm_toceffb697p0u t98 = gm_f_nested_present_binding_r48665i(t97, ((uint8_t)0));
                                        gm_l18 = t98;
                                        uint8_t t99 = (uint8_t)((((uint8_t *)&gm_l18))[12] != 0);
                                        if (!t99) {
                                            goto gm_lb29;
                                        }
                                        gm_tl874t2atnlh3 t100 = GM_LD(gm_tl874t2atnlh3, ((uint8_t *)&gm_l18));
                                        gm_l15 = t100;
                                        gm_tl874t2atnlh3 t101 = gm_l15;
                                        gm_toceffb697p0u t102;
                                        GM_ST(uint8_t, (uint8_t *)&t102 + 13, 0);
                                        GM_ST(uint16_t, (uint8_t *)&t102 + 14, 0);
                                        GM_ST(gm_tl874t2atnlh3, ((uint8_t *)&t102), t101);
                                        ((uint8_t *)&t102)[12] = 1;
                                        F.ret = t102;
                                        goto gm_fret;
                                    }
gm_lb29:;
                                }
gm_lb28:;
                                goto gm_lb26;
                            }
gm_lb27:;
                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 118, 13);
                        }
gm_lb26:;
                    }
gm_lb25:;
                    uint64_t t103 = gm_l13;
                    uint64_t t104 = (uint64_t)((uint64_t)t103 + (uint64_t)((uint64_t)1ULL));
                    gm_l13 = t104;
                }
            }
gm_lb23:;
            goto gm_lb1;
        }
gm_lb22:;
        {
            goto gm_lb1;
        }
gm_lb30:;
        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 104, 5);
    }
gm_lb1:;
    gm_toceffb697p0u t105;
    memset(&t105, 0, sizeof t105);
    F.ret = t105;
    goto gm_fret;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
inline __attribute__((aligned(4))) gm_b16_8 gm_f_rebuild_90secge(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, uint64_t a2, gm_b16_8 a3) {
    struct gm_fr_rebuild_90secge F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    uint64_t gm_l2; /* arity */
    gm_b16_8 gm_l3; /* w */
    uint64_t gm_l4; /* n */
    GM_STACK_CHECK(&F, 680u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t t2 = gm_l2;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t4 = (t2 < t3 ? t2 : t3);
    gm_l4 = t4;
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_99597qp((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t5;
    }
    {
        void * t6 = (void *)((uint8_t *)&F.l5);
        gm_t88rcucg1b7uk t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t10 = gm_l4;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_src8lmgjh8bsvgp, 459, 27);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 136)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        gm_t3p8vkc54eco6 t15 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)&F.l1));
        gm_tatdvffhigav5 t16;
        GM_ST(uint32_t, (uint8_t *)&t16 + 4, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t16 + 0), t7);
        GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t16 + 8), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 112), t14);
        gm_t6lbkknhq90g4 t17;
        GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t17 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t17 + 8), t16);
        gm_b0_1 t18 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t6, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t19 = (void *)((uint8_t *)&F.l5);
    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t22 = gm_l4;
    uint64_t t23 = (uintptr_t)t22;
    uint64_t t24 = (uintptr_t)t21;
    if (t23 > t24 || t24 > (uintptr_t)t21) gm_trap_slice(t23, t24, t21, gm_src8lmgjh8bsvgp, 460, 16);
    uint64_t t25 = ((uintptr_t)t21) - (uintptr_t)t22;
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)t22 * 136)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
    gm_b0_1 t28 = gm_f_extend_eht4gub((void *)NULL, cx, NULL, t19, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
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
inline __attribute__((aligned(4))) gm_b16_8 gm_f_rebuild_90secge_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, uint64_t a2, gm_b16_8 a3) {
    struct gm_fr_rebuild_90secge F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    uint64_t gm_l2; /* arity */
    gm_b16_8 gm_l3; /* w */
    uint64_t gm_l4; /* n */
    GM_STACK_CHECK(&F, 680u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    uint64_t t2 = gm_l2;
    uint64_t t3 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t4 = (t2 < t3 ? t2 : t3);
    gm_l4 = t4;
    {
        gm_trqfvmjtt4sij t5;
        gm_f_list_99597qp_sso7d0d((void *)&t5, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t5;
    }
    {
        void * t6 = (void *)((uint8_t *)&F.l5);
        gm_t88rcucg1b7uk t7 = gm_l0;
        void * t8 = GM_LD(void *, ((uint8_t *)&gm_l3));
        uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
        uint64_t t10 = gm_l4;
        uint64_t t11 = (uintptr_t)((uint64_t)0ULL);
        uint64_t t12 = (uintptr_t)t10;
        if (t11 > t12 || t12 > (uintptr_t)t9) gm_trap_slice(t11, t12, t9, gm_src8lmgjh8bsvgp, 459, 27);
        uint64_t t13 = ((uintptr_t)t10) - (uintptr_t)((uint64_t)0ULL);
        gm_b16_8 t14;
        GM_ST(void *, (uint8_t *)&t14, (void *)(((uint8_t *)t8 + (uintptr_t)((uint64_t)0ULL) * 136)));
        GM_ST(uintptr_t, (uint8_t *)&t14 + 8, (uintptr_t)(t13));
        gm_t3p8vkc54eco6 t15 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)&F.l1));
        gm_tatdvffhigav5 t16;
        GM_ST(uint32_t, (uint8_t *)&t16 + 4, 0);
        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t16 + 0), t7);
        GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t16 + 8), t15);
        GM_ST(gm_b16_8, ((uint8_t *)&t16 + 112), t14);
        gm_t6lbkknhq90g4 t17;
        GM_ST(uint8_t, (uint8_t *)&t17 + 1, 0);
        GM_ST(uint16_t, (uint8_t *)&t17 + 2, 0);
        GM_ST(uint32_t, (uint8_t *)&t17 + 4, 0);
        GM_ST(uint8_t, ((uint8_t *)&t17 + 0), ((uint8_t)1ULL));
        GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t17 + 8), t16);
        gm_b0_1 t18 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t6, &t17);
        if (gm_unw.kind) {
            goto gm_lad;
        }
    }
    void * t19 = (void *)((uint8_t *)&F.l5);
    void * t20 = GM_LD(void *, ((uint8_t *)&gm_l3));
    uint64_t t21 = GM_LD(uint64_t, (((uint8_t *)&gm_l3) + 8));
    uint64_t t22 = gm_l4;
    uint64_t t23 = (uintptr_t)t22;
    uint64_t t24 = (uintptr_t)t21;
    if (t23 > t24 || t24 > (uintptr_t)t21) gm_trap_slice(t23, t24, t21, gm_src8lmgjh8bsvgp, 460, 16);
    uint64_t t25 = ((uintptr_t)t21) - (uintptr_t)t22;
    gm_b16_8 t26;
    GM_ST(void *, (uint8_t *)&t26, (void *)(((uint8_t *)t20 + (uintptr_t)t22 * 136)));
    GM_ST(uintptr_t, (uint8_t *)&t26 + 8, (uintptr_t)(t25));
    gm_b16_8 t27 = GM_LD(gm_b16_8, ((uint8_t *)&t26));
    gm_b0_1 t28 = gm_f_extend_eht4gub_sso7d0d((void *)NULL, cx, NULL, t19, t27);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    gm_b16_8 t29 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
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
__attribute__((aligned(4))) gm_b16_8 gm_f_show_witness_fmsa425(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_show_witness_fmsa425 F;
    void * gm_l0; /* s */
    void * gm_l1; /* d */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_b16_8 gm_l4; /* subs */
    uint8_t gm_l5; /* b */
    gm_b16_8 gm_l8; /* b */
    uint32_t gm_l10; /* v */
    gm_b16_8 gm_l11; /* name */
    gm_tep2drsl9408b gm_l12; /* uv */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint32_t gm_l17; /* id */
    gm_b16_8 gm_l19; /* fields */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* i */
    GM_STACK_CHECK(&F, 2093u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l24;
    gm_b16_8 gm_l25;
    gm_b16_8 gm_l26;
    gm_tdlpv0q69lov1 gm_l27;
    gm_tlehlk3mrhb8h gm_l28;
    gm_th2lqbo77pvsc gm_l29;
    gm_t8ta482bl6be0 gm_l30;
    {
        {
            {
                {
                    {
                        void * t34 = gm_l1;
                        uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t34) + 0));
                        uint8_t t36 = (uint8_t)(t35 == ((uint8_t)1ULL));
                        if (!t36) {
                            goto gm_lb2;
                        }
                        gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t34) + 8));
                        gm_l2 = t37;
                        memmove(((uint8_t *)&F.l3), ((((uint8_t *)t34) + 8) + 8), 104);
                        gm_b16_8 t38 = GM_LD(gm_b16_8, ((((uint8_t *)t34) + 8) + 112));
                        gm_l4 = t38;
                        {
                            {
                                {
                                    uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t40 = (uint8_t)(t39 == ((uint8_t)0ULL));
                                    if (!t40) {
                                        goto gm_lb4;
                                    }
                                    uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 8));
                                    gm_l5 = t41;
                                    uint8_t t42 = gm_l5;
                                    if (t42) {
                                        gm_b16_8 t43;
                                        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sehko5bb96s6p));
                                        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(4));
                                        gm_l26 = t43;
                                    } else {
                                        gm_b16_8 t44;
                                        GM_ST(void *, (uint8_t *)&t44, (void *)(gm_sogehh8t1m7tn));
                                        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(5));
                                        gm_l26 = t44;
                                    }
                                    gm_b16_8 t45 = gm_l26;
                                    gm_l25 = t45;
                                    goto gm_lb3;
                                }
gm_lb4:;
                                {
                                    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)1ULL));
                                    if (!t47) {
                                        goto gm_lb5;
                                    }
                                    gm_b16_8 t48;
                                    GM_ST(void *, (uint8_t *)&t48, (void *)(gm_squedv51820an));
                                    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(4));
                                    gm_l25 = t48;
                                    goto gm_lb3;
                                }
gm_lb5:;
                                {
                                    {
                                        {
                                            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)2ULL));
                                            if (!t50) {
                                                goto gm_lb8;
                                            }
                                            goto gm_lb7;
                                        }
gm_lb8:;
                                        {
                                            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)3ULL));
                                            if (!t52) {
                                                goto gm_lb9;
                                            }
                                            goto gm_lb7;
                                        }
gm_lb9:;
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    void * t53 = gm_l0;
                                    void * t54 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t55, gm_src8lmgjh8bsvgp, 470, 42);
                                    void * t56 = (void *)(((uint8_t *)t54) + (uintptr_t)((uint64_t)0ULL) * 136);
                                    gm_b16_8 t57 = gm_f_show_witness_fmsa425((void *)NULL, cx, NULL, t53, t56);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l25 = t57;
                                    goto gm_lb3;
                                }
gm_lb6:;
                                {
                                    uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t59 = (uint8_t)(t58 == ((uint8_t)4ULL));
                                    if (!t59) {
                                        goto gm_lb10;
                                    }
                                    void * t60 = gm_l0;
                                    void * t61 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t62, gm_src8lmgjh8bsvgp, 471, 52);
                                    void * t63 = (void *)(((uint8_t *)t61) + (uintptr_t)((uint64_t)0ULL) * 136);
                                    gm_b16_8 t64 = gm_f_show_witness_fmsa425((void *)NULL, cx, NULL, t60, t63);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tnpifv20irnph t65;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t64);
                                    gm_b16_8 t66 = gm_f_format_08505jg((void *)NULL, cx, NULL, t65);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
                                    gm_l25 = t67;
                                    goto gm_lb3;
                                }
gm_lb10:;
                                {
                                    uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)7ULL));
                                    if (!t69) {
                                        goto gm_lb11;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l6), (((uint8_t *)&F.l3) + 8), 48);
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l7), ((((uint8_t *)&F.l3) + 8) + 48), 48);
                                    }
                                    {
                                        uint8_t t70 = gm_f_eq_60fjn21(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l6)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)));
                                        if (t70) {
                                            gm_b16_8 t71 = gm_f_show_int_ub6npub((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l6)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = t71;
                                            goto gm_fret;
                                        }
                                    }
                                    {
                                        gm_b16_8 t72 = gm_f_show_int_ub6npub((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l6)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t73 = gm_f_show_int_ub6npub((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t6j6smj7qoctu t74;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t74 + 0), t72);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t74 + 16), t73);
                                        gm_b16_8 t75 = gm_f_format_hj7ahc4((void *)NULL, cx, NULL, &t74);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                                        gm_l25 = t76;
                                    }
                                    goto gm_lb3;
                                }
gm_lb11:;
                            }
                            {
                                {
                                    uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t78 = (uint8_t)(t77 == ((uint8_t)8ULL));
                                    if (!t78) {
                                        goto gm_lb12;
                                    }
                                    gm_b16_8 t79 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 8));
                                    gm_l8 = t79;
                                    gm_trqfvmjtt4sij t80;
                                    gm_f_list_uvfu1k1((void *)&t80, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l9 = t80;
                                    gm_b16_8 t81 = gm_l8;
                                    void * t82 = (void *)((uint8_t *)&F.l9);
                                    gm_b0_1 t83 = gm_f_write_debug_string_pns0400((void *)NULL, cx, NULL, t81, t82);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                                    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
                                    gm_l25 = t85;
                                    goto gm_lb3;
                                }
gm_lb12:;
                                {
                                    uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t87 = (uint8_t)(t86 == ((uint8_t)5ULL));
                                    if (!t87) {
                                        goto gm_lb13;
                                    }
                                    uint32_t t88 = GM_LD(uint32_t, (((uint8_t *)&F.l3) + 8));
                                    gm_l10 = t88;
                                    gm_b16_8 t89;
                                    GM_ST(void *, (uint8_t *)&t89, (void *)(gm_sfqk3rro4g7t0));
                                    GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(1));
                                    gm_l11 = t89;
                                    {
                                        {
                                            {
                                                void * t90 = gm_l0;
                                                gm_t88rcucg1b7uk t91 = gm_l2;
                                                gm_f_union_variants_a7khaqp((void *)&gm_l27, t90, GM_CONV(gm_csguankko4lmhd, t91));
                                            }
                                            uint8_t t92 = (uint8_t)((((uint8_t *)&gm_l27))[24] != 0);
                                            if (!t92) {
                                                goto gm_lb15;
                                            }
                                            {
                                                memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l27), 24);
                                            }
                                            void * t93 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                            uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                            uint32_t t95 = gm_l10;
                                            if ((uintptr_t)t95 >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)t95, t94, gm_src8lmgjh8bsvgp, 483, 52);
                                            gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)t93) + (uintptr_t)t95 * 72));
                                            gm_l11 = t96;
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                    }
gm_lb14:;
                                    uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint8_t t98 = ((t97 == ((uint64_t)0ULL)));
                                    if (t98) {
                                        gm_b16_8 t99 = gm_l11;
                                        gm_tnpifv20irnph t100;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t99);
                                        gm_b16_8 t101 = gm_f_format_g0ibdjv((void *)NULL, cx, NULL, t100);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
                                        F.ret = t102;
                                        goto gm_fret;
                                    }
                                    gm_b16_8 t103 = gm_l11;
                                    void * t104 = gm_l0;
                                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t106, gm_src8lmgjh8bsvgp, 485, 58);
                                    void * t107 = (void *)(((uint8_t *)t105) + (uintptr_t)((uint64_t)0ULL) * 136);
                                    gm_b16_8 t108 = gm_f_show_witness_fmsa425((void *)NULL, cx, NULL, t104, t107);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6j6smj7qoctu t109;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t109 + 0), t103);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t109 + 16), t108);
                                    gm_b16_8 t110 = gm_f_format_i83sdhh((void *)NULL, cx, NULL, &t109);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
                                    gm_l25 = t111;
                                    goto gm_lb3;
                                }
gm_lb13:;
                                {
                                    uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t113 = (uint8_t)(t112 == ((uint8_t)6ULL));
                                    if (!t113) {
                                        goto gm_lb16;
                                    }
                                    gm_trqfvmjtt4sij t114;
                                    gm_f_list_epvducg((void *)&t114, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l13 = t114;
                                    gm_l15 = ((uint64_t)0ULL);
                                    uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    gm_l14 = t115;
                                    {
                                        for (;;) {
                                            uint64_t t116 = gm_l15;
                                            uint64_t t117 = gm_l14;
                                            uint8_t t118 = (t116 < t117);
                                            if (!t118) {
                                                goto gm_lb17;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t119 = gm_l15;
                                                        gm_l16 = t119;
                                                        void * t120 = (void *)((uint8_t *)&F.l13);
                                                        void * t121 = gm_l0;
                                                        void * t122 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                        uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                        uint64_t t124 = gm_l16;
                                                        void * t125 = (void *)(((uint8_t *)t122) + (uintptr_t)t124 * 136);
                                                        gm_b16_8 t126 = gm_f_show_witness_fmsa425((void *)NULL, cx, NULL, t121, t125);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b0_1 t127 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t120, t126);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb20;
                                                    }
gm_lb21:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 489, 13);
                                                }
gm_lb20:;
                                            }
gm_lb19:;
                                            uint64_t t128 = gm_l15;
                                            uint64_t t129 = (uint64_t)((uint64_t)t128 + (uint64_t)((uint64_t)1ULL));
                                            gm_l15 = t129;
                                        }
                                    }
gm_lb17:;
                                    {
                                        {
                                            {
                                                void * t130 = gm_l0;
                                                void * t131 = (void *)(((uint8_t *)t130) + 8);
                                                gm_t88rcucg1b7uk t132 = gm_l2;
                                                gm_f_kind_jcnt4hm((void *)&gm_l28, t131, GM_CONV(gm_csguankko4lmhd, t132));
                                            }
                                            uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                                            uint8_t t134 = (uint8_t)(t133 == ((uint8_t)17ULL));
                                            if (!t134) {
                                                goto gm_lb23;
                                            }
                                            uint32_t t135 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                            gm_l17 = t135;
                                            {
                                                gm_trqfvmjtt4sij t136;
                                                gm_f_list_epvducg((void *)&t136, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                F.l18 = t136;
                                            }
                                            {
                                                {
                                                    void * t137 = gm_l0;
                                                    gm_t88rcucg1b7uk t138 = gm_l2;
                                                    gm_f_struct_fields_chqu3it((void *)&gm_l29, t137, GM_CONV(gm_csguankko4lmhd, t138));
                                                    uint8_t t139 = (uint8_t)((((uint8_t *)&gm_l29))[16] != 0);
                                                    if (!t139) {
                                                        goto gm_lb25;
                                                    }
                                                    gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l29));
                                                    gm_l19 = t140;
                                                    gm_b16_8 t141 = gm_l19;
                                                    gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&t141));
                                                    gm_l20 = t142;
                                                    gm_l21 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t143 = gm_l21;
                                                            uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                            uint8_t t145 = (t143 < t144);
                                                            if (!t145) {
                                                                goto gm_lb26;
                                                            }
                                                            {
                                                                {
                                                                    uint64_t t146 = gm_l21;
                                                                    void * t147 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                                    uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                    uint64_t t149 = gm_l21;
                                                                    gm_t0mglksrkfa5e t150 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t147) + (uintptr_t)t149 * 40));
                                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l30 + 0), t146);
                                                                    GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l30 + 8), t150);
                                                                }
                                                                {
                                                                    {
                                                                        uint64_t t151 = GM_LD(uint64_t, ((uint8_t *)&gm_l30));
                                                                        gm_l22 = t151;
                                                                        memmove(((uint8_t *)&F.l23), (((uint8_t *)&gm_l30) + 8), 40);
                                                                        {
                                                                            {
                                                                                uint64_t t152 = gm_l22;
                                                                                uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
                                                                                uint8_t t154 = (t152 < t153);
                                                                                if (!t154) {
                                                                                    goto gm_lb32;
                                                                                }
                                                                                void * t155 = GM_LD(void *, ((uint8_t *)&F.l13));
                                                                                uint64_t t156 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
                                                                                uint64_t t157 = gm_l22;
                                                                                if ((uintptr_t)t157 >= (uintptr_t)(t156)) gm_trap_index((uintptr_t)t157, t156, gm_src8lmgjh8bsvgp, 494, 46);
                                                                                gm_b16_8 t158 = GM_LD(gm_b16_8, (((uint8_t *)t155) + (uintptr_t)t157 * 16));
                                                                                gm_b16_8 t159;
                                                                                GM_ST(void *, (uint8_t *)&t159, (void *)(gm_sfdbfrv46lihd));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(1));
                                                                                uint8_t t160 = (!gm_eq0iqiubfm7e(((uint8_t *)&t158), ((uint8_t *)&t159)));
                                                                                if (!t160) {
                                                                                    goto gm_lb32;
                                                                                }
                                                                                void * t161 = (void *)((uint8_t *)&F.l18);
                                                                                gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                                                                                void * t163 = GM_LD(void *, ((uint8_t *)&F.l13));
                                                                                uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
                                                                                uint64_t t165 = gm_l22;
                                                                                if ((uintptr_t)t165 >= (uintptr_t)(t164)) gm_trap_index((uintptr_t)t165, t164, gm_src8lmgjh8bsvgp, 494, 108);
                                                                                gm_b16_8 t166 = GM_LD(gm_b16_8, (((uint8_t *)t163) + (uintptr_t)t165 * 16));
                                                                                gm_t6j6smj7qoctu t167;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 0), t162);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 16), t166);
                                                                                gm_b16_8 t168 = gm_f_format_f6rro2t((void *)NULL, cx, NULL, &t167);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_b16_8 t169 = GM_LD(gm_b16_8, ((uint8_t *)&t168));
                                                                                gm_b0_1 t170 = gm_f_push_3ef746b((void *)NULL, cx, NULL, t161, t169);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                goto gm_lb31;
                                                                            }
gm_lb32:;
                                                                        }
gm_lb31:;
                                                                        goto gm_lb29;
                                                                    }
gm_lb30:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 493, 21);
                                                                }
gm_lb29:;
                                                            }
gm_lb28:;
                                                            uint64_t t171 = gm_l21;
                                                            uint64_t t172 = (uint64_t)((uint64_t)t171 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l21 = t172;
                                                        }
                                                    }
gm_lb26:;
                                                    goto gm_lb24;
                                                }
gm_lb25:;
                                            }
gm_lb24:;
                                            {
                                                void * t173 = gm_l0;
                                                void * t174 = GM_LD(void *, (((uint8_t *)t173) + 1184));
                                                uint64_t t175 = GM_LD(uint64_t, ((((uint8_t *)t173) + 1184) + 8));
                                                uint32_t t176 = gm_l17;
                                                if ((uintptr_t)t176 >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)t176, t175, gm_src8lmgjh8bsvgp, 497, 45);
                                                gm_b16_8 t177 = GM_LD(gm_b16_8, (((uint8_t *)t174) + (uintptr_t)t176 * 208));
                                                gm_b16_8 t178 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                                gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)&t178));
                                                gm_b16_8 t180;
                                                GM_ST(void *, (uint8_t *)&t180, (void *)(gm_sg5gdnrith2i6));
                                                GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(2));
                                                gm_b16_8 t181 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t179, t180);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6j6smj7qoctu t182;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t182 + 0), t177);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t182 + 16), t181);
                                                gm_b16_8 t183 = gm_f_format_99gc605((void *)NULL, cx, NULL, &t182);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t184 = GM_LD(gm_b16_8, ((uint8_t *)&t183));
                                                F.ret = t184;
                                                goto gm_fret;
                                            }
                                        }
gm_lb23:;
                                    }
gm_lb22:;
                                    gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                    gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)&t185));
                                    gm_b16_8 t187;
                                    GM_ST(void *, (uint8_t *)&t187, (void *)(gm_sg5gdnrith2i6));
                                    GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(2));
                                    gm_b16_8 t188 = gm_f_join_sfknljb((void *)NULL, cx, NULL, t186, t187);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tnpifv20irnph t189;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t189 + 0), t188);
                                    gm_b16_8 t190 = gm_f_format_0gv6kss((void *)NULL, cx, NULL, t189);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                                    gm_l25 = t191;
                                    goto gm_lb3;
                                }
gm_lb16:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 467, 5);
                            }
                        }
gm_lb3:;
                    }
                    {
                        gm_b16_8 t192 = gm_l25;
                        gm_l24 = t192;
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                gm_b16_8 t193;
                GM_ST(void *, (uint8_t *)&t193, (void *)(gm_sfdbfrv46lihd));
                GM_ST(uintptr_t, (uint8_t *)&t193 + 8, (uintptr_t)(1));
                F.ret = t193;
                goto gm_fret;
                gm_l24 = GM_ZERO(gm_b16_8);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t194 = gm_l24;
        F.ret = t194;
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
__attribute__((aligned(4))) gm_b16_8 gm_f_show_witness_fmsa425_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, void * a1) {
    struct gm_fr_show_witness_fmsa425 F;
    void * gm_l0; /* s */
    void * gm_l1; /* d */
    gm_t88rcucg1b7uk gm_l2; /* ty */
    gm_b16_8 gm_l4; /* subs */
    uint8_t gm_l5; /* b */
    gm_b16_8 gm_l8; /* b */
    uint32_t gm_l10; /* v */
    gm_b16_8 gm_l11; /* name */
    gm_tep2drsl9408b gm_l12; /* uv */
    uint64_t gm_l14; /* <tmp> */
    uint64_t gm_l15; /* <tmp> */
    uint64_t gm_l16; /* i */
    uint32_t gm_l17; /* id */
    gm_b16_8 gm_l19; /* fields */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    uint64_t gm_l22; /* i */
    GM_STACK_CHECK(&F, 2093u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_b16_8 gm_l24;
    gm_b16_8 gm_l25;
    gm_b16_8 gm_l26;
    gm_tdlpv0q69lov1 gm_l27;
    gm_tlehlk3mrhb8h gm_l28;
    gm_th2lqbo77pvsc gm_l29;
    gm_t8ta482bl6be0 gm_l30;
    {
        {
            {
                {
                    {
                        void * t34 = gm_l1;
                        uint8_t t35 = GM_LD(uint8_t, (((uint8_t *)t34) + 0));
                        uint8_t t36 = (uint8_t)(t35 == ((uint8_t)1ULL));
                        if (!t36) {
                            goto gm_lb2;
                        }
                        gm_t88rcucg1b7uk t37 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t34) + 8));
                        gm_l2 = t37;
                        memmove(((uint8_t *)&F.l3), ((((uint8_t *)t34) + 8) + 8), 104);
                        gm_b16_8 t38 = GM_LD(gm_b16_8, ((((uint8_t *)t34) + 8) + 112));
                        gm_l4 = t38;
                        {
                            {
                                {
                                    uint8_t t39 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t40 = (uint8_t)(t39 == ((uint8_t)0ULL));
                                    if (!t40) {
                                        goto gm_lb4;
                                    }
                                    uint8_t t41 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 8));
                                    gm_l5 = t41;
                                    uint8_t t42 = gm_l5;
                                    if (t42) {
                                        gm_b16_8 t43;
                                        GM_ST(void *, (uint8_t *)&t43, (void *)(gm_sehko5bb96s6p));
                                        GM_ST(uintptr_t, (uint8_t *)&t43 + 8, (uintptr_t)(4));
                                        gm_l26 = t43;
                                    } else {
                                        gm_b16_8 t44;
                                        GM_ST(void *, (uint8_t *)&t44, (void *)(gm_sogehh8t1m7tn));
                                        GM_ST(uintptr_t, (uint8_t *)&t44 + 8, (uintptr_t)(5));
                                        gm_l26 = t44;
                                    }
                                    gm_b16_8 t45 = gm_l26;
                                    gm_l25 = t45;
                                    goto gm_lb3;
                                }
gm_lb4:;
                                {
                                    uint8_t t46 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t47 = (uint8_t)(t46 == ((uint8_t)1ULL));
                                    if (!t47) {
                                        goto gm_lb5;
                                    }
                                    gm_b16_8 t48;
                                    GM_ST(void *, (uint8_t *)&t48, (void *)(gm_squedv51820an));
                                    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(4));
                                    gm_l25 = t48;
                                    goto gm_lb3;
                                }
gm_lb5:;
                                {
                                    {
                                        {
                                            uint8_t t49 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                            uint8_t t50 = (uint8_t)(t49 == ((uint8_t)2ULL));
                                            if (!t50) {
                                                goto gm_lb8;
                                            }
                                            goto gm_lb7;
                                        }
gm_lb8:;
                                        {
                                            uint8_t t51 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                            uint8_t t52 = (uint8_t)(t51 == ((uint8_t)3ULL));
                                            if (!t52) {
                                                goto gm_lb9;
                                            }
                                            goto gm_lb7;
                                        }
gm_lb9:;
                                        goto gm_lb6;
                                    }
gm_lb7:;
                                    void * t53 = gm_l0;
                                    void * t54 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t55 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t55)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t55, gm_src8lmgjh8bsvgp, 470, 42);
                                    void * t56 = (void *)(((uint8_t *)t54) + (uintptr_t)((uint64_t)0ULL) * 136);
                                    gm_b16_8 t57 = gm_f_show_witness_fmsa425_sso7d0d((void *)NULL, cx, NULL, t53, t56);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_l25 = t57;
                                    goto gm_lb3;
                                }
gm_lb6:;
                                {
                                    uint8_t t58 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t59 = (uint8_t)(t58 == ((uint8_t)4ULL));
                                    if (!t59) {
                                        goto gm_lb10;
                                    }
                                    void * t60 = gm_l0;
                                    void * t61 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t62 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t62)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t62, gm_src8lmgjh8bsvgp, 471, 52);
                                    void * t63 = (void *)(((uint8_t *)t61) + (uintptr_t)((uint64_t)0ULL) * 136);
                                    gm_b16_8 t64 = gm_f_show_witness_fmsa425_sso7d0d((void *)NULL, cx, NULL, t60, t63);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tnpifv20irnph t65;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t65 + 0), t64);
                                    gm_b16_8 t66 = gm_f_format_08505jg_sso7d0d((void *)NULL, cx, NULL, t65);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t67 = GM_LD(gm_b16_8, ((uint8_t *)&t66));
                                    gm_l25 = t67;
                                    goto gm_lb3;
                                }
gm_lb10:;
                                {
                                    uint8_t t68 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t69 = (uint8_t)(t68 == ((uint8_t)7ULL));
                                    if (!t69) {
                                        goto gm_lb11;
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l6), (((uint8_t *)&F.l3) + 8), 48);
                                    }
                                    {
                                        memmove(((uint8_t *)&F.l7), ((((uint8_t *)&F.l3) + 8) + 48), 48);
                                    }
                                    {
                                        uint8_t t70 = gm_f_eq_60fjn21(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l6)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)));
                                        if (t70) {
                                            gm_b16_8 t71 = gm_f_show_int_ub6npub_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l6)));
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.ret = t71;
                                            goto gm_fret;
                                        }
                                    }
                                    {
                                        gm_b16_8 t72 = gm_f_show_int_ub6npub_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l6)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t73 = gm_f_show_int_ub6npub_sso7d0d((void *)NULL, cx, NULL, &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l7)));
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_t6j6smj7qoctu t74;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t74 + 0), t72);
                                        GM_ST(gm_b16_8, ((uint8_t *)&t74 + 16), t73);
                                        gm_b16_8 t75 = gm_f_format_hj7ahc4_sso7d0d((void *)NULL, cx, NULL, &t74);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t76 = GM_LD(gm_b16_8, ((uint8_t *)&t75));
                                        gm_l25 = t76;
                                    }
                                    goto gm_lb3;
                                }
gm_lb11:;
                            }
                            {
                                {
                                    uint8_t t77 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t78 = (uint8_t)(t77 == ((uint8_t)8ULL));
                                    if (!t78) {
                                        goto gm_lb12;
                                    }
                                    gm_b16_8 t79 = GM_LD(gm_b16_8, (((uint8_t *)&F.l3) + 8));
                                    gm_l8 = t79;
                                    gm_trqfvmjtt4sij t80;
                                    gm_f_list_uvfu1k1_sso7d0d((void *)&t80, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l9 = t80;
                                    gm_b16_8 t81 = gm_l8;
                                    void * t82 = (void *)((uint8_t *)&F.l9);
                                    gm_b0_1 t83 = gm_f_write_debug_string_pns0400_sso7d0d((void *)NULL, cx, NULL, t81, t82);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t84 = GM_LD(gm_b16_8, ((uint8_t *)&F.l9));
                                    gm_b16_8 t85 = GM_LD(gm_b16_8, ((uint8_t *)&t84));
                                    gm_l25 = t85;
                                    goto gm_lb3;
                                }
gm_lb12:;
                                {
                                    uint8_t t86 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t87 = (uint8_t)(t86 == ((uint8_t)5ULL));
                                    if (!t87) {
                                        goto gm_lb13;
                                    }
                                    uint32_t t88 = GM_LD(uint32_t, (((uint8_t *)&F.l3) + 8));
                                    gm_l10 = t88;
                                    gm_b16_8 t89;
                                    GM_ST(void *, (uint8_t *)&t89, (void *)(gm_sfqk3rro4g7t0));
                                    GM_ST(uintptr_t, (uint8_t *)&t89 + 8, (uintptr_t)(1));
                                    gm_l11 = t89;
                                    {
                                        {
                                            {
                                                void * t90 = gm_l0;
                                                gm_t88rcucg1b7uk t91 = gm_l2;
                                                gm_f_union_variants_a7khaqp((void *)&gm_l27, t90, GM_CONV(gm_csguankko4lmhd, t91));
                                            }
                                            uint8_t t92 = (uint8_t)((((uint8_t *)&gm_l27))[24] != 0);
                                            if (!t92) {
                                                goto gm_lb15;
                                            }
                                            {
                                                memmove(((uint8_t *)&gm_l12), ((uint8_t *)&gm_l27), 24);
                                            }
                                            void * t93 = GM_LD(void *, ((uint8_t *)&gm_l12));
                                            uint64_t t94 = GM_LD(uint64_t, (((uint8_t *)&gm_l12) + 8));
                                            uint32_t t95 = gm_l10;
                                            if ((uintptr_t)t95 >= (uintptr_t)(t94)) gm_trap_index((uintptr_t)t95, t94, gm_src8lmgjh8bsvgp, 483, 52);
                                            gm_b16_8 t96 = GM_LD(gm_b16_8, (((uint8_t *)t93) + (uintptr_t)t95 * 72));
                                            gm_l11 = t96;
                                            goto gm_lb14;
                                        }
gm_lb15:;
                                    }
gm_lb14:;
                                    uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    uint8_t t98 = ((t97 == ((uint64_t)0ULL)));
                                    if (t98) {
                                        gm_b16_8 t99 = gm_l11;
                                        gm_tnpifv20irnph t100;
                                        GM_ST(gm_b16_8, ((uint8_t *)&t100 + 0), t99);
                                        gm_b16_8 t101 = gm_f_format_g0ibdjv_sso7d0d((void *)NULL, cx, NULL, t100);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_b16_8 t102 = GM_LD(gm_b16_8, ((uint8_t *)&t101));
                                        F.ret = t102;
                                        goto gm_fret;
                                    }
                                    gm_b16_8 t103 = gm_l11;
                                    void * t104 = gm_l0;
                                    void * t105 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                    uint64_t t106 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t106)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t106, gm_src8lmgjh8bsvgp, 485, 58);
                                    void * t107 = (void *)(((uint8_t *)t105) + (uintptr_t)((uint64_t)0ULL) * 136);
                                    gm_b16_8 t108 = gm_f_show_witness_fmsa425_sso7d0d((void *)NULL, cx, NULL, t104, t107);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_t6j6smj7qoctu t109;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t109 + 0), t103);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t109 + 16), t108);
                                    gm_b16_8 t110 = gm_f_format_i83sdhh_sso7d0d((void *)NULL, cx, NULL, &t109);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t111 = GM_LD(gm_b16_8, ((uint8_t *)&t110));
                                    gm_l25 = t111;
                                    goto gm_lb3;
                                }
gm_lb13:;
                                {
                                    uint8_t t112 = GM_LD(uint8_t, (((uint8_t *)&F.l3) + 0));
                                    uint8_t t113 = (uint8_t)(t112 == ((uint8_t)6ULL));
                                    if (!t113) {
                                        goto gm_lb16;
                                    }
                                    gm_trqfvmjtt4sij t114;
                                    gm_f_list_epvducg_sso7d0d((void *)&t114, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l13 = t114;
                                    gm_l15 = ((uint64_t)0ULL);
                                    uint64_t t115 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                    gm_l14 = t115;
                                    {
                                        for (;;) {
                                            uint64_t t116 = gm_l15;
                                            uint64_t t117 = gm_l14;
                                            uint8_t t118 = (t116 < t117);
                                            if (!t118) {
                                                goto gm_lb17;
                                            }
                                            {
                                                {
                                                    {
                                                        uint64_t t119 = gm_l15;
                                                        gm_l16 = t119;
                                                        void * t120 = (void *)((uint8_t *)&F.l13);
                                                        void * t121 = gm_l0;
                                                        void * t122 = GM_LD(void *, ((uint8_t *)&gm_l4));
                                                        uint64_t t123 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                                                        uint64_t t124 = gm_l16;
                                                        void * t125 = (void *)(((uint8_t *)t122) + (uintptr_t)t124 * 136);
                                                        gm_b16_8 t126 = gm_f_show_witness_fmsa425_sso7d0d((void *)NULL, cx, NULL, t121, t125);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        gm_b0_1 t127 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t120, t126);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        goto gm_lb20;
                                                    }
gm_lb21:;
                                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 489, 13);
                                                }
gm_lb20:;
                                            }
gm_lb19:;
                                            uint64_t t128 = gm_l15;
                                            uint64_t t129 = (uint64_t)((uint64_t)t128 + (uint64_t)((uint64_t)1ULL));
                                            gm_l15 = t129;
                                        }
                                    }
gm_lb17:;
                                    {
                                        {
                                            {
                                                void * t130 = gm_l0;
                                                void * t131 = (void *)(((uint8_t *)t130) + 8);
                                                gm_t88rcucg1b7uk t132 = gm_l2;
                                                gm_f_kind_jcnt4hm((void *)&gm_l28, t131, GM_CONV(gm_csguankko4lmhd, t132));
                                            }
                                            uint8_t t133 = GM_LD(uint8_t, (((uint8_t *)&gm_l28) + 0));
                                            uint8_t t134 = (uint8_t)(t133 == ((uint8_t)17ULL));
                                            if (!t134) {
                                                goto gm_lb23;
                                            }
                                            uint32_t t135 = GM_LD(uint32_t, (((uint8_t *)&gm_l28) + 8));
                                            gm_l17 = t135;
                                            {
                                                gm_trqfvmjtt4sij t136;
                                                gm_f_list_epvducg_sso7d0d((void *)&t136, (void *)NULL, cx, NULL);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                F.l18 = t136;
                                            }
                                            {
                                                {
                                                    void * t137 = gm_l0;
                                                    gm_t88rcucg1b7uk t138 = gm_l2;
                                                    gm_f_struct_fields_chqu3it((void *)&gm_l29, t137, GM_CONV(gm_csguankko4lmhd, t138));
                                                    uint8_t t139 = (uint8_t)((((uint8_t *)&gm_l29))[16] != 0);
                                                    if (!t139) {
                                                        goto gm_lb25;
                                                    }
                                                    gm_b16_8 t140 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l29));
                                                    gm_l19 = t140;
                                                    gm_b16_8 t141 = gm_l19;
                                                    gm_b16_8 t142 = GM_LD(gm_b16_8, ((uint8_t *)&t141));
                                                    gm_l20 = t142;
                                                    gm_l21 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t143 = gm_l21;
                                                            uint64_t t144 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                            uint8_t t145 = (t143 < t144);
                                                            if (!t145) {
                                                                goto gm_lb26;
                                                            }
                                                            {
                                                                {
                                                                    uint64_t t146 = gm_l21;
                                                                    void * t147 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                                                    uint64_t t148 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                                                    uint64_t t149 = gm_l21;
                                                                    gm_t0mglksrkfa5e t150 = GM_LD(gm_t0mglksrkfa5e, (((uint8_t *)t147) + (uintptr_t)t149 * 40));
                                                                    GM_ST(uint64_t, ((uint8_t *)&gm_l30 + 0), t146);
                                                                    GM_ST(gm_t0mglksrkfa5e, ((uint8_t *)&gm_l30 + 8), t150);
                                                                }
                                                                {
                                                                    {
                                                                        uint64_t t151 = GM_LD(uint64_t, ((uint8_t *)&gm_l30));
                                                                        gm_l22 = t151;
                                                                        memmove(((uint8_t *)&F.l23), (((uint8_t *)&gm_l30) + 8), 40);
                                                                        {
                                                                            {
                                                                                uint64_t t152 = gm_l22;
                                                                                uint64_t t153 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
                                                                                uint8_t t154 = (t152 < t153);
                                                                                if (!t154) {
                                                                                    goto gm_lb32;
                                                                                }
                                                                                void * t155 = GM_LD(void *, ((uint8_t *)&F.l13));
                                                                                uint64_t t156 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
                                                                                uint64_t t157 = gm_l22;
                                                                                if ((uintptr_t)t157 >= (uintptr_t)(t156)) gm_trap_index((uintptr_t)t157, t156, gm_src8lmgjh8bsvgp, 494, 46);
                                                                                gm_b16_8 t158 = GM_LD(gm_b16_8, (((uint8_t *)t155) + (uintptr_t)t157 * 16));
                                                                                gm_b16_8 t159;
                                                                                GM_ST(void *, (uint8_t *)&t159, (void *)(gm_sfdbfrv46lihd));
                                                                                GM_ST(uintptr_t, (uint8_t *)&t159 + 8, (uintptr_t)(1));
                                                                                uint8_t t160 = (!gm_eq0iqiubfm7e(((uint8_t *)&t158), ((uint8_t *)&t159)));
                                                                                if (!t160) {
                                                                                    goto gm_lb32;
                                                                                }
                                                                                void * t161 = (void *)((uint8_t *)&F.l18);
                                                                                gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&F.l23));
                                                                                void * t163 = GM_LD(void *, ((uint8_t *)&F.l13));
                                                                                uint64_t t164 = GM_LD(uint64_t, (((uint8_t *)&F.l13) + 8));
                                                                                uint64_t t165 = gm_l22;
                                                                                if ((uintptr_t)t165 >= (uintptr_t)(t164)) gm_trap_index((uintptr_t)t165, t164, gm_src8lmgjh8bsvgp, 494, 108);
                                                                                gm_b16_8 t166 = GM_LD(gm_b16_8, (((uint8_t *)t163) + (uintptr_t)t165 * 16));
                                                                                gm_t6j6smj7qoctu t167;
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 0), t162);
                                                                                GM_ST(gm_b16_8, ((uint8_t *)&t167 + 16), t166);
                                                                                gm_b16_8 t168 = gm_f_format_f6rro2t_sso7d0d((void *)NULL, cx, NULL, &t167);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                gm_b16_8 t169 = GM_LD(gm_b16_8, ((uint8_t *)&t168));
                                                                                gm_b0_1 t170 = gm_f_push_3ef746b_sso7d0d((void *)NULL, cx, NULL, t161, t169);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                goto gm_lb31;
                                                                            }
gm_lb32:;
                                                                        }
gm_lb31:;
                                                                        goto gm_lb29;
                                                                    }
gm_lb30:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 493, 21);
                                                                }
gm_lb29:;
                                                            }
gm_lb28:;
                                                            uint64_t t171 = gm_l21;
                                                            uint64_t t172 = (uint64_t)((uint64_t)t171 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l21 = t172;
                                                        }
                                                    }
gm_lb26:;
                                                    goto gm_lb24;
                                                }
gm_lb25:;
                                            }
gm_lb24:;
                                            {
                                                void * t173 = gm_l0;
                                                void * t174 = GM_LD(void *, (((uint8_t *)t173) + 1184));
                                                uint64_t t175 = GM_LD(uint64_t, ((((uint8_t *)t173) + 1184) + 8));
                                                uint32_t t176 = gm_l17;
                                                if ((uintptr_t)t176 >= (uintptr_t)(t175)) gm_trap_index((uintptr_t)t176, t175, gm_src8lmgjh8bsvgp, 497, 45);
                                                gm_b16_8 t177 = GM_LD(gm_b16_8, (((uint8_t *)t174) + (uintptr_t)t176 * 208));
                                                gm_b16_8 t178 = GM_LD(gm_b16_8, ((uint8_t *)&F.l18));
                                                gm_b16_8 t179 = GM_LD(gm_b16_8, ((uint8_t *)&t178));
                                                gm_b16_8 t180;
                                                GM_ST(void *, (uint8_t *)&t180, (void *)(gm_sg5gdnrith2i6));
                                                GM_ST(uintptr_t, (uint8_t *)&t180 + 8, (uintptr_t)(2));
                                                gm_b16_8 t181 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t179, t180);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_t6j6smj7qoctu t182;
                                                GM_ST(gm_b16_8, ((uint8_t *)&t182 + 0), t177);
                                                GM_ST(gm_b16_8, ((uint8_t *)&t182 + 16), t181);
                                                gm_b16_8 t183 = gm_f_format_99gc605_sso7d0d((void *)NULL, cx, NULL, &t182);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                gm_b16_8 t184 = GM_LD(gm_b16_8, ((uint8_t *)&t183));
                                                F.ret = t184;
                                                goto gm_fret;
                                            }
                                        }
gm_lb23:;
                                    }
gm_lb22:;
                                    gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                    gm_b16_8 t186 = GM_LD(gm_b16_8, ((uint8_t *)&t185));
                                    gm_b16_8 t187;
                                    GM_ST(void *, (uint8_t *)&t187, (void *)(gm_sg5gdnrith2i6));
                                    GM_ST(uintptr_t, (uint8_t *)&t187 + 8, (uintptr_t)(2));
                                    gm_b16_8 t188 = gm_f_join_sfknljb_sso7d0d((void *)NULL, cx, NULL, t186, t187);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_tnpifv20irnph t189;
                                    GM_ST(gm_b16_8, ((uint8_t *)&t189 + 0), t188);
                                    gm_b16_8 t190 = gm_f_format_0gv6kss_sso7d0d((void *)NULL, cx, NULL, t189);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    gm_b16_8 t191 = GM_LD(gm_b16_8, ((uint8_t *)&t190));
                                    gm_l25 = t191;
                                    goto gm_lb3;
                                }
gm_lb16:;
                            }
                            {
                                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 467, 5);
                            }
                        }
gm_lb3:;
                    }
                    {
                        gm_b16_8 t192 = gm_l25;
                        gm_l24 = t192;
                        goto gm_lb1;
                    }
                }
gm_lb2:;
            }
            {
                gm_b16_8 t193;
                GM_ST(void *, (uint8_t *)&t193, (void *)(gm_sfdbfrv46lihd));
                GM_ST(uintptr_t, (uint8_t *)&t193 + 8, (uintptr_t)(1));
                F.ret = t193;
                goto gm_fret;
                gm_l24 = GM_ZERO(gm_b16_8);
            }
        }
gm_lb1:;
    }
    {
        gm_b16_8 t194 = gm_l24;
        F.ret = t194;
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
inline __attribute__((aligned(4))) void gm_f_specialize_si0k4v5(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_specialize_si0k4v5 F;
    gm_b16_8 gm_l0; /* row */
    void * gm_l1; /* c */
    gm_b16_8 gm_l2; /* arity_tys */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t88rcucg1b7uk gm_l6; /* t */
    gm_b16_8 gm_l8; /* subs */
    GM_STACK_CHECK(&F, 532u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_99597qp((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t12;
    }
    void * t13 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t14, gm_src8lmgjh8bsvgp, 339, 11);
    {
        {
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 136) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
            if (!t16) {
                goto gm_lb2;
            }
            gm_b16_8 t17 = gm_l2;
            gm_l4 = t17;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t18 = gm_l5;
                    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t20 = (t18 < t19);
                    if (!t20) {
                        goto gm_lb3;
                    }
                    {
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t23 = gm_l5;
                        {
                            {
                                gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t21) + (uintptr_t)t23 * 4));
                                gm_l6 = t24;
                                void * t25 = (void *)((uint8_t *)&F.l3);
                                gm_t88rcucg1b7uk t26 = gm_l6;
                                gm_t6lbkknhq90g4 t27;
                                memset(&t27, 0, sizeof t27);
                                GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t27 + 8), t26);
                                gm_b0_1 t28 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t25, &t27);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 340, 21);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t29 = gm_l5;
                    uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t30;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 136) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)1ULL));
            if (!t32) {
                goto gm_lb8;
            }
            memmove(((uint8_t *)&F.l7), (((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 136) + 8) + 8), 104);
            gm_b16_8 t33 = GM_LD(gm_b16_8, (((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 136) + 8) + 112));
            gm_l8 = t33;
            void * t34 = (void *)((uint8_t *)&F.l7);
            void * t35 = gm_l1;
            uint8_t t36 = gm_f_covers_59m49eg(t34, t35);
            uint8_t t37 = (uint8_t)!t36;
            if (t37) {
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
            }
            void * t38 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t39 = gm_l8;
            gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
            gm_b0_1 t41 = gm_f_extend_eht4gub((void *)NULL, cx, NULL, t38, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 339, 5);
    }
gm_lb1:;
    void * t42 = (void *)((uint8_t *)&F.l3);
    void * t43 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t45 = (uintptr_t)((uint64_t)1ULL);
    uint64_t t46 = (uintptr_t)t44;
    if (t45 > t46 || t46 > (uintptr_t)t44) gm_trap_slice(t45, t46, t44, gm_src8lmgjh8bsvgp, 346, 16);
    uint64_t t47 = ((uintptr_t)t44) - (uintptr_t)((uint64_t)1ULL);
    gm_b16_8 t48;
    GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t43 + (uintptr_t)((uint64_t)1ULL) * 136)));
    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
    gm_b0_1 t49 = gm_f_extend_eht4gub((void *)NULL, cx, NULL, t42, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t50);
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
inline __attribute__((aligned(4))) void gm_f_specialize_si0k4v5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, gm_b16_8 a0, void * a1, gm_b16_8 a2) {
    struct gm_fr_specialize_si0k4v5 F;
    gm_b16_8 gm_l0; /* row */
    void * gm_l1; /* c */
    gm_b16_8 gm_l2; /* arity_tys */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    gm_t88rcucg1b7uk gm_l6; /* t */
    gm_b16_8 gm_l8; /* subs */
    GM_STACK_CHECK(&F, 532u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    uint64_t t10 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint8_t t11 = ((t10 == ((uint64_t)0ULL)));
    if (t11) {
        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
        goto gm_fdone;
    }
    {
        gm_trqfvmjtt4sij t12;
        gm_f_list_99597qp_sso7d0d((void *)&t12, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t12;
    }
    void * t13 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t14 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t14)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t14, gm_src8lmgjh8bsvgp, 339, 11);
    {
        {
            uint8_t t15 = GM_LD(uint8_t, ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 136) + 0));
            uint8_t t16 = (uint8_t)(t15 == ((uint8_t)0ULL));
            if (!t16) {
                goto gm_lb2;
            }
            gm_b16_8 t17 = gm_l2;
            gm_l4 = t17;
            gm_l5 = ((uint64_t)0ULL);
            {
                for (;;) {
                    uint64_t t18 = gm_l5;
                    uint64_t t19 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                    uint8_t t20 = (t18 < t19);
                    if (!t20) {
                        goto gm_lb3;
                    }
                    {
                        void * t21 = GM_LD(void *, ((uint8_t *)&gm_l4));
                        uint64_t t22 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                        uint64_t t23 = gm_l5;
                        {
                            {
                                gm_t88rcucg1b7uk t24 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t21) + (uintptr_t)t23 * 4));
                                gm_l6 = t24;
                                void * t25 = (void *)((uint8_t *)&F.l3);
                                gm_t88rcucg1b7uk t26 = gm_l6;
                                gm_t6lbkknhq90g4 t27;
                                memset(&t27, 0, sizeof t27);
                                GM_ST(uint8_t, ((uint8_t *)&t27 + 0), ((uint8_t)0ULL));
                                GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t27 + 8), t26);
                                gm_b0_1 t28 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t25, &t27);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                goto gm_lb6;
                            }
gm_lb7:;
                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 340, 21);
                        }
gm_lb6:;
                    }
gm_lb5:;
                    uint64_t t29 = gm_l5;
                    uint64_t t30 = (uint64_t)((uint64_t)t29 + (uint64_t)((uint64_t)1ULL));
                    gm_l5 = t30;
                }
            }
gm_lb3:;
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t31 = GM_LD(uint8_t, ((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 136) + 0));
            uint8_t t32 = (uint8_t)(t31 == ((uint8_t)1ULL));
            if (!t32) {
                goto gm_lb8;
            }
            memmove(((uint8_t *)&F.l7), (((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 136) + 8) + 8), 104);
            gm_b16_8 t33 = GM_LD(gm_b16_8, (((((uint8_t *)t13) + (uintptr_t)((uint64_t)0ULL) * 136) + 8) + 112));
            gm_l8 = t33;
            void * t34 = (void *)((uint8_t *)&F.l7);
            void * t35 = gm_l1;
            uint8_t t36 = gm_f_covers_59m49eg(t34, t35);
            uint8_t t37 = (uint8_t)!t36;
            if (t37) {
                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                goto gm_fdone;
            }
            void * t38 = (void *)((uint8_t *)&F.l3);
            gm_b16_8 t39 = gm_l8;
            gm_b16_8 t40 = GM_LD(gm_b16_8, ((uint8_t *)&t39));
            gm_b0_1 t41 = gm_f_extend_eht4gub_sso7d0d((void *)NULL, cx, NULL, t38, t40);
            if (gm_unw.kind) {
                goto gm_lad;
            }
            goto gm_lb1;
        }
gm_lb8:;
        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 339, 5);
    }
gm_lb1:;
    void * t42 = (void *)((uint8_t *)&F.l3);
    void * t43 = GM_LD(void *, ((uint8_t *)&gm_l0));
    uint64_t t44 = GM_LD(uint64_t, (((uint8_t *)&gm_l0) + 8));
    uint64_t t45 = (uintptr_t)((uint64_t)1ULL);
    uint64_t t46 = (uintptr_t)t44;
    if (t45 > t46 || t46 > (uintptr_t)t44) gm_trap_slice(t45, t46, t44, gm_src8lmgjh8bsvgp, 346, 16);
    uint64_t t47 = ((uintptr_t)t44) - (uintptr_t)((uint64_t)1ULL);
    gm_b16_8 t48;
    GM_ST(void *, (uint8_t *)&t48, (void *)(((uint8_t *)t43 + (uintptr_t)((uint64_t)1ULL) * 136)));
    GM_ST(uintptr_t, (uint8_t *)&t48 + 8, (uintptr_t)(t47));
    gm_b0_1 t49 = gm_f_extend_eht4gub_sso7d0d((void *)NULL, cx, NULL, t42, t48);
    if (gm_unw.kind) {
        goto gm_lad;
    }
    {
        gm_b16_8 t50 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
        GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
        GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
        GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
        GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t50);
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
__attribute__((aligned(4))) gm_b16_8 gm_f_sub_types_o2rpif3(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2) {
    struct gm_fr_sub_types_o2rpif3 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    void * gm_l2; /* c */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_t88rcucg1b7uk gm_l5; /* err */
    gm_t88rcucg1b7uk gm_l6; /* ok */
    gm_b16_8 gm_l7; /* elems */
    gm_b16_8 gm_l8; /* fields */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint32_t gm_l12; /* v */
    gm_tep2drsl9408b gm_l13; /* uv */
    gm_t88rcucg1b7uk gm_l14; /* p */
    GM_STACK_CHECK(&F, 1704u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l15;
    gm_th2lqbo77pvsc gm_l16;
    gm_tdlpv0q69lov1 gm_l17;
    {
        gm_trqfvmjtt4sij t21;
        gm_f_list_nof7vfj((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t21;
    }
    {
        void * t22 = gm_l0;
        void * t23 = (void *)(((uint8_t *)t22) + 8);
        gm_t88rcucg1b7uk t24 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l15, t23, GM_CONV(gm_csguankko4lmhd, t24));
    }
    {
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)13ULL));
            if (!t26) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l15) + 8));
            gm_l4 = t27;
            {
                void * t28 = gm_l2;
                gm_t3p8vkc54eco6 t29 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t28));
                uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&t29) + 0));
                uint8_t t31 = (uint8_t)((t30 == ((uint8_t)2ULL)));
                gm_t3p8vkc54eco6 t32;
                memset(&t32, 0, sizeof t32);
                GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)2ULL));
                if (t31) {
                    void * t33 = (void *)((uint8_t *)&F.l3);
                    gm_t88rcucg1b7uk t34 = gm_l4;
                    gm_b0_1 t35 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t33, t34);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)14ULL));
            if (!t37) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l15) + 8));
            gm_l5 = t38;
            gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l15) + 8) + 4));
            gm_l6 = t39;
            {
                void * t40 = gm_l2;
                gm_t3p8vkc54eco6 t41 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t40));
                uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&t41) + 0));
                uint8_t t43 = (uint8_t)((t42 == ((uint8_t)3ULL)));
                gm_t3p8vkc54eco6 t44;
                memset(&t44, 0, sizeof t44);
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)3ULL));
                if (t43) {
                    void * t45 = (void *)((uint8_t *)&F.l3);
                    gm_t88rcucg1b7uk t46 = gm_l6;
                    gm_b0_1 t47 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t45, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            {
                void * t48 = gm_l2;
                gm_t3p8vkc54eco6 t49 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t48));
                uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&t49) + 0));
                uint8_t t51 = (uint8_t)((t50 == ((uint8_t)4ULL)));
                gm_t3p8vkc54eco6 t52;
                memset(&t52, 0, sizeof t52);
                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)4ULL));
                if (t51) {
                    void * t53 = (void *)((uint8_t *)&F.l3);
                    gm_t88rcucg1b7uk t54 = gm_l5;
                    gm_b0_1 t55 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t53, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)12ULL));
            if (!t57) {
                goto gm_lb4;
            }
            gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
            gm_l7 = t58;
            {
                void * t59 = gm_l2;
                gm_t3p8vkc54eco6 t60 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t59));
                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
                uint8_t t62 = (uint8_t)((t61 == ((uint8_t)6ULL)));
                gm_t3p8vkc54eco6 t63;
                memset(&t63, 0, sizeof t63);
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)6ULL));
                if (t62) {
                    void * t64 = (void *)((uint8_t *)&F.l3);
                    gm_b16_8 t65 = gm_l7;
                    gm_b0_1 t66 = gm_f_extend_lfqasgq((void *)NULL, cx, NULL, t64, t65);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)17ULL));
            if (!t68) {
                goto gm_lb5;
            }
            {
                void * t69 = gm_l2;
                gm_t3p8vkc54eco6 t70 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t69));
                uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&t70) + 0));
                uint8_t t72 = (uint8_t)((t71 == ((uint8_t)6ULL)));
                gm_t3p8vkc54eco6 t73;
                memset(&t73, 0, sizeof t73);
                GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)6ULL));
                if (t72) {
                    {
                        {
                            void * t74 = gm_l0;
                            gm_t88rcucg1b7uk t75 = gm_l1;
                            gm_f_struct_fields_chqu3it((void *)&gm_l16, t74, GM_CONV(gm_csguankko4lmhd, t75));
                            uint8_t t76 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                            if (!t76) {
                                goto gm_lb7;
                            }
                            gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                            gm_l8 = t77;
                            gm_b16_8 t78 = gm_l8;
                            gm_l9 = t78;
                            gm_l10 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t79 = gm_l10;
                                    uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                    uint8_t t81 = (t79 < t80);
                                    if (!t81) {
                                        goto gm_lb8;
                                    }
                                    {
                                        void * t82 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                        uint64_t t84 = gm_l10;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l11), (((uint8_t *)t82) + (uintptr_t)t84 * 40), 40);
                                                void * t85 = (void *)((uint8_t *)&F.l3);
                                                gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 16));
                                                gm_b0_1 t87 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t85, t86);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb11;
                                            }
gm_lb12:;
                                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 224, 21);
                                        }
gm_lb11:;
                                    }
gm_lb10:;
                                    uint64_t t88 = gm_l10;
                                    uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                                    gm_l10 = t89;
                                }
                            }
gm_lb8:;
                            goto gm_lb6;
                        }
gm_lb7:;
                    }
gm_lb6:;
                } else {
                    {
                        {
                            void * t90 = gm_l2;
                            uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)t90) + 0));
                            uint8_t t92 = (uint8_t)(t91 == ((uint8_t)5ULL));
                            if (!t92) {
                                goto gm_lb14;
                            }
                            uint32_t t93 = GM_LD(uint32_t, (((uint8_t *)t90) + 8));
                            gm_l12 = t93;
                            {
                                {
                                    {
                                        void * t94 = gm_l0;
                                        gm_t88rcucg1b7uk t95 = gm_l1;
                                        gm_f_union_variants_a7khaqp((void *)&gm_l17, t94, GM_CONV(gm_csguankko4lmhd, t95));
                                    }
                                    uint8_t t96 = (uint8_t)((((uint8_t *)&gm_l17))[24] != 0);
                                    if (!t96) {
                                        goto gm_lb16;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l13), ((uint8_t *)&gm_l17), 24);
                                    }
                                    {
                                        {
                                            void * t97 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                            uint32_t t99 = gm_l12;
                                            if ((uintptr_t)t99 >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)t99, t98, gm_src8lmgjh8bsvgp, 228, 29);
                                            uint8_t t100 = (uint8_t)((((((uint8_t *)t97) + (uintptr_t)t99 * 72) + 16))[4] != 0);
                                            if (!t100) {
                                                goto gm_lb18;
                                            }
                                            gm_t88rcucg1b7uk t101 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t97) + (uintptr_t)t99 * 72) + 16));
                                            gm_l14 = t101;
                                            void * t102 = (void *)((uint8_t *)&F.l3);
                                            gm_t88rcucg1b7uk t103 = gm_l14;
                                            gm_b0_1 t104 = gm_f_push_k3l9nic((void *)NULL, cx, NULL, t102, t103);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb17;
                                        }
gm_lb18:;
                                    }
gm_lb17:;
                                    goto gm_lb15;
                                }
gm_lb16:;
                            }
gm_lb15:;
                            goto gm_lb13;
                        }
gm_lb14:;
                    }
gm_lb13:;
                }
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            goto gm_lb1;
        }
gm_lb19:;
        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 214, 5);
    }
gm_lb1:;
    gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    F.ret = t105;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) gm_b16_8 gm_f_sub_types_o2rpif3_sso7d0d(void *env, gm_node *cx, gm_node *inst, void * a0, gm_t88rcucg1b7uk a1, void * a2) {
    struct gm_fr_sub_types_o2rpif3 F;
    void * gm_l0; /* s */
    gm_t88rcucg1b7uk gm_l1; /* ty */
    void * gm_l2; /* c */
    gm_t88rcucg1b7uk gm_l4; /* t */
    gm_t88rcucg1b7uk gm_l5; /* err */
    gm_t88rcucg1b7uk gm_l6; /* ok */
    gm_b16_8 gm_l7; /* elems */
    gm_b16_8 gm_l8; /* fields */
    gm_b16_8 gm_l9; /* <tmp> */
    uint64_t gm_l10; /* <tmp> */
    uint32_t gm_l12; /* v */
    gm_tep2drsl9408b gm_l13; /* uv */
    gm_t88rcucg1b7uk gm_l14; /* p */
    GM_STACK_CHECK(&F, 1704u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_tlehlk3mrhb8h gm_l15;
    gm_th2lqbo77pvsc gm_l16;
    gm_tdlpv0q69lov1 gm_l17;
    {
        gm_trqfvmjtt4sij t21;
        gm_f_list_nof7vfj_sso7d0d((void *)&t21, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l3 = t21;
    }
    {
        void * t22 = gm_l0;
        void * t23 = (void *)(((uint8_t *)t22) + 8);
        gm_t88rcucg1b7uk t24 = gm_l1;
        gm_f_kind_jcnt4hm((void *)&gm_l15, t23, GM_CONV(gm_csguankko4lmhd, t24));
    }
    {
        {
            uint8_t t25 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t26 = (uint8_t)(t25 == ((uint8_t)13ULL));
            if (!t26) {
                goto gm_lb2;
            }
            gm_t88rcucg1b7uk t27 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l15) + 8));
            gm_l4 = t27;
            {
                void * t28 = gm_l2;
                gm_t3p8vkc54eco6 t29 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t28));
                uint8_t t30 = GM_LD(uint8_t, (((uint8_t *)&t29) + 0));
                uint8_t t31 = (uint8_t)((t30 == ((uint8_t)2ULL)));
                gm_t3p8vkc54eco6 t32;
                memset(&t32, 0, sizeof t32);
                GM_ST(uint8_t, ((uint8_t *)&t32 + 0), ((uint8_t)2ULL));
                if (t31) {
                    void * t33 = (void *)((uint8_t *)&F.l3);
                    gm_t88rcucg1b7uk t34 = gm_l4;
                    gm_b0_1 t35 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t33, t34);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            goto gm_lb1;
        }
gm_lb2:;
        {
            uint8_t t36 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t37 = (uint8_t)(t36 == ((uint8_t)14ULL));
            if (!t37) {
                goto gm_lb3;
            }
            gm_t88rcucg1b7uk t38 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&gm_l15) + 8));
            gm_l5 = t38;
            gm_t88rcucg1b7uk t39 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)&gm_l15) + 8) + 4));
            gm_l6 = t39;
            {
                void * t40 = gm_l2;
                gm_t3p8vkc54eco6 t41 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t40));
                uint8_t t42 = GM_LD(uint8_t, (((uint8_t *)&t41) + 0));
                uint8_t t43 = (uint8_t)((t42 == ((uint8_t)3ULL)));
                gm_t3p8vkc54eco6 t44;
                memset(&t44, 0, sizeof t44);
                GM_ST(uint8_t, ((uint8_t *)&t44 + 0), ((uint8_t)3ULL));
                if (t43) {
                    void * t45 = (void *)((uint8_t *)&F.l3);
                    gm_t88rcucg1b7uk t46 = gm_l6;
                    gm_b0_1 t47 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t45, t46);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            {
                void * t48 = gm_l2;
                gm_t3p8vkc54eco6 t49 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t48));
                uint8_t t50 = GM_LD(uint8_t, (((uint8_t *)&t49) + 0));
                uint8_t t51 = (uint8_t)((t50 == ((uint8_t)4ULL)));
                gm_t3p8vkc54eco6 t52;
                memset(&t52, 0, sizeof t52);
                GM_ST(uint8_t, ((uint8_t *)&t52 + 0), ((uint8_t)4ULL));
                if (t51) {
                    void * t53 = (void *)((uint8_t *)&F.l3);
                    gm_t88rcucg1b7uk t54 = gm_l5;
                    gm_b0_1 t55 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t53, t54);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            goto gm_lb1;
        }
gm_lb3:;
        {
            uint8_t t56 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t57 = (uint8_t)(t56 == ((uint8_t)12ULL));
            if (!t57) {
                goto gm_lb4;
            }
            gm_b16_8 t58 = GM_LD(gm_b16_8, (((uint8_t *)&gm_l15) + 8));
            gm_l7 = t58;
            {
                void * t59 = gm_l2;
                gm_t3p8vkc54eco6 t60 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t59));
                uint8_t t61 = GM_LD(uint8_t, (((uint8_t *)&t60) + 0));
                uint8_t t62 = (uint8_t)((t61 == ((uint8_t)6ULL)));
                gm_t3p8vkc54eco6 t63;
                memset(&t63, 0, sizeof t63);
                GM_ST(uint8_t, ((uint8_t *)&t63 + 0), ((uint8_t)6ULL));
                if (t62) {
                    void * t64 = (void *)((uint8_t *)&F.l3);
                    gm_b16_8 t65 = gm_l7;
                    gm_b0_1 t66 = gm_f_extend_lfqasgq_sso7d0d((void *)NULL, cx, NULL, t64, t65);
                    if (gm_unw.kind) {
                        goto gm_lad;
                    }
                }
            }
            goto gm_lb1;
        }
gm_lb4:;
        {
            uint8_t t67 = GM_LD(uint8_t, (((uint8_t *)&gm_l15) + 0));
            uint8_t t68 = (uint8_t)(t67 == ((uint8_t)17ULL));
            if (!t68) {
                goto gm_lb5;
            }
            {
                void * t69 = gm_l2;
                gm_t3p8vkc54eco6 t70 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)t69));
                uint8_t t71 = GM_LD(uint8_t, (((uint8_t *)&t70) + 0));
                uint8_t t72 = (uint8_t)((t71 == ((uint8_t)6ULL)));
                gm_t3p8vkc54eco6 t73;
                memset(&t73, 0, sizeof t73);
                GM_ST(uint8_t, ((uint8_t *)&t73 + 0), ((uint8_t)6ULL));
                if (t72) {
                    {
                        {
                            void * t74 = gm_l0;
                            gm_t88rcucg1b7uk t75 = gm_l1;
                            gm_f_struct_fields_chqu3it((void *)&gm_l16, t74, GM_CONV(gm_csguankko4lmhd, t75));
                            uint8_t t76 = (uint8_t)((((uint8_t *)&gm_l16))[16] != 0);
                            if (!t76) {
                                goto gm_lb7;
                            }
                            gm_b16_8 t77 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l16));
                            gm_l8 = t77;
                            gm_b16_8 t78 = gm_l8;
                            gm_l9 = t78;
                            gm_l10 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t79 = gm_l10;
                                    uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                    uint8_t t81 = (t79 < t80);
                                    if (!t81) {
                                        goto gm_lb8;
                                    }
                                    {
                                        void * t82 = GM_LD(void *, ((uint8_t *)&gm_l9));
                                        uint64_t t83 = GM_LD(uint64_t, (((uint8_t *)&gm_l9) + 8));
                                        uint64_t t84 = gm_l10;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l11), (((uint8_t *)t82) + (uintptr_t)t84 * 40), 40);
                                                void * t85 = (void *)((uint8_t *)&F.l3);
                                                gm_t88rcucg1b7uk t86 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)&F.l11) + 16));
                                                gm_b0_1 t87 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t85, t86);
                                                if (gm_unw.kind) {
                                                    goto gm_lad;
                                                }
                                                goto gm_lb11;
                                            }
gm_lb12:;
                                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 224, 21);
                                        }
gm_lb11:;
                                    }
gm_lb10:;
                                    uint64_t t88 = gm_l10;
                                    uint64_t t89 = (uint64_t)((uint64_t)t88 + (uint64_t)((uint64_t)1ULL));
                                    gm_l10 = t89;
                                }
                            }
gm_lb8:;
                            goto gm_lb6;
                        }
gm_lb7:;
                    }
gm_lb6:;
                } else {
                    {
                        {
                            void * t90 = gm_l2;
                            uint8_t t91 = GM_LD(uint8_t, (((uint8_t *)t90) + 0));
                            uint8_t t92 = (uint8_t)(t91 == ((uint8_t)5ULL));
                            if (!t92) {
                                goto gm_lb14;
                            }
                            uint32_t t93 = GM_LD(uint32_t, (((uint8_t *)t90) + 8));
                            gm_l12 = t93;
                            {
                                {
                                    {
                                        void * t94 = gm_l0;
                                        gm_t88rcucg1b7uk t95 = gm_l1;
                                        gm_f_union_variants_a7khaqp((void *)&gm_l17, t94, GM_CONV(gm_csguankko4lmhd, t95));
                                    }
                                    uint8_t t96 = (uint8_t)((((uint8_t *)&gm_l17))[24] != 0);
                                    if (!t96) {
                                        goto gm_lb16;
                                    }
                                    {
                                        memmove(((uint8_t *)&gm_l13), ((uint8_t *)&gm_l17), 24);
                                    }
                                    {
                                        {
                                            void * t97 = GM_LD(void *, ((uint8_t *)&gm_l13));
                                            uint64_t t98 = GM_LD(uint64_t, (((uint8_t *)&gm_l13) + 8));
                                            uint32_t t99 = gm_l12;
                                            if ((uintptr_t)t99 >= (uintptr_t)(t98)) gm_trap_index((uintptr_t)t99, t98, gm_src8lmgjh8bsvgp, 228, 29);
                                            uint8_t t100 = (uint8_t)((((((uint8_t *)t97) + (uintptr_t)t99 * 72) + 16))[4] != 0);
                                            if (!t100) {
                                                goto gm_lb18;
                                            }
                                            gm_t88rcucg1b7uk t101 = GM_LD(gm_t88rcucg1b7uk, ((((uint8_t *)t97) + (uintptr_t)t99 * 72) + 16));
                                            gm_l14 = t101;
                                            void * t102 = (void *)((uint8_t *)&F.l3);
                                            gm_t88rcucg1b7uk t103 = gm_l14;
                                            gm_b0_1 t104 = gm_f_push_k3l9nic_sso7d0d((void *)NULL, cx, NULL, t102, t103);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            goto gm_lb17;
                                        }
gm_lb18:;
                                    }
gm_lb17:;
                                    goto gm_lb15;
                                }
gm_lb16:;
                            }
gm_lb15:;
                            goto gm_lb13;
                        }
gm_lb14:;
                    }
gm_lb13:;
                }
            }
            goto gm_lb1;
        }
gm_lb5:;
        {
            goto gm_lb1;
        }
gm_lb19:;
        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 214, 5);
    }
gm_lb1:;
    gm_b16_8 t105 = GM_LD(gm_b16_8, ((uint8_t *)&F.l3));
    F.ret = t105;
    goto gm_fret;
    goto gm_fret;
gm_lad:;
    if (gm_unw.kind == GM_RETURN && gm_unw.frame == &F.h) { gm_unw.kind = GM_NONE; goto gm_fret; }
    goto gm_fprop;
gm_fret:
    return F.ret;
gm_fprop:
    return F.ret;
}
__attribute__((aligned(4))) void gm_f_useful_ge1iad5(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_useful_ge1iad5 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* rows */
    gm_b16_8 gm_l2; /* q */
    void * gm_l3; /* head */
    gm_t88rcucg1b7uk gm_l4; /* ty */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l8; /* r */
    gm_b16_8 gm_l14; /* all */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    gm_b16_8 gm_l23; /* tys */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    gm_b16_8 gm_l27; /* r */
    gm_b16_8 gm_l28; /* x */
    gm_b16_8 gm_l29; /* spec_q */
    gm_b16_8 gm_l30; /* w */
    gm_th2lqbo77pvsc gm_l31; /* ctors */
    gm_tf5srh4mp4b3i gm_l32; /* missing */
    gm_b16_8 gm_l33; /* cs */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    gm_b16_8 gm_l37; /* tys */
    gm_b16_8 gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    gm_b16_8 gm_l41; /* r */
    gm_b16_8 gm_l42; /* x */
    gm_b16_8 gm_l43; /* spec_q */
    gm_b16_8 gm_l44; /* w */
    gm_b16_8 gm_l46; /* <tmp> */
    uint64_t gm_l47; /* <tmp> */
    gm_b16_8 gm_l48; /* r */
    gm_b16_8 gm_l49; /* w */
    gm_b16_8 gm_l51; /* cs */
    uint64_t gm_l52; /* i */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    gm_t88rcucg1b7uk gm_l57; /* t */
    GM_STACK_CHECK(&F, 3652u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l59;
    gm_th2lqbo77pvsc gm_l60;
    gm_th2lqbo77pvsc gm_l61;
    gm_th2lqbo77pvsc gm_l62;
    gm_th2lqbo77pvsc gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    gm_th2lqbo77pvsc gm_l66;
    gm_th2lqbo77pvsc gm_l67;
    gm_th2lqbo77pvsc gm_l68;
    uint8_t gm_l69;
    gm_th2lqbo77pvsc gm_l70;
    {
        uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint8_t t75 = ((t74 == ((uint64_t)0ULL)));
        if (t75) {
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t77 = ((t76 == ((uint64_t)0ULL)));
            if (t77) {
                gm_b16_8 t78 = gm_f_empty_slice_6rs1n5s();
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t78);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
        void * t79 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t80, gm_src8lmgjh8bsvgp, 357, 14);
        void * t81 = (void *)(((uint8_t *)t79) + (uintptr_t)((uint64_t)0ULL) * 136);
        gm_l3 = t81;
        void * t82 = gm_l3;
        gm_t88rcucg1b7uk t83 = GM_CONV(gm_t88rcucg1b7uk, gm_f_dpat_ty_2ipsk5e(t82));
        gm_l4 = t83;
        gm_trqfvmjtt4sij t84;
        gm_f_list_99597qp((void *)&t84, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t84;
        gm_b16_8 t85 = gm_l1;
        gm_l6 = t85;
        gm_l7 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t86 = gm_l7;
                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t88 = (t86 < t87);
                if (!t88) {
                    goto gm_lb1;
                }
                {
                    void * t89 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t91 = gm_l7;
                    {
                        {
                            gm_b16_8 t92 = GM_LD(gm_b16_8, (((uint8_t *)t89) + (uintptr_t)t91 * 16));
                            gm_l8 = t92;
                            uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint8_t t94 = (t93 > ((uint64_t)0ULL));
                            if (t94) {
                                void * t95 = (void *)((uint8_t *)&F.l5);
                                void * t96 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                gm_b0_1 t98 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t95, &(*(gm_t6lbkknhq90g4 *)(((uint8_t *)t96) + (uintptr_t)((uint64_t)0ULL) * 136)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 360, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t99 = gm_l7;
                uint64_t t100 = (uint64_t)((uint64_t)t99 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t100;
            }
        }
gm_lb1:;
        void * t101 = gm_l3;
        {
            {
                {
                    uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t103 = (uint8_t)(t102 == ((uint8_t)1ULL));
                    if (!t103) {
                        goto gm_lb7;
                    }
                    {
                        memmove(((uint8_t *)&F.l9), ((((uint8_t *)t101) + 8) + 8), 104);
                    }
                    {
                        gm_trqfvmjtt4sij t104;
                        gm_f_list_ahp090e((void *)&t104, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l10 = t104;
                    }
                    {
                        {
                            uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 0));
                            uint8_t t106 = (uint8_t)(t105 == ((uint8_t)7ULL));
                            if (!t106) {
                                goto gm_lb9;
                            }
                            {
                                memmove(((uint8_t *)&F.l11), (((uint8_t *)&F.l9) + 8), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l12), ((((uint8_t *)&F.l9) + 8) + 48), 48);
                            }
                            {
                                gm_trqfvmjtt4sij t107;
                                gm_f_list_99597qp((void *)&t107, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l13 = t107;
                            }
                            void * t108 = (void *)((uint8_t *)&F.l13);
                            gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                            gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                            gm_b0_1 t111 = gm_f_extend_eht4gub((void *)NULL, cx, NULL, t108, t110);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t112 = (void *)((uint8_t *)&F.l13);
                                void * t113 = gm_l3;
                                gm_b0_1 t114 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t112, &(*(gm_t6lbkknhq90g4 *)((uint8_t *)t113)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t115 = gm_l0;
                                gm_t88rcucg1b7uk t116 = gm_l4;
                                gm_b16_8 t117 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&t117));
                                gm_f_all_ctors_o7aijfe((void *)&gm_l60, (void *)NULL, cx, NULL, t115, t116, t118);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t119 = (uint8_t)((((uint8_t *)&gm_l60))[16] != 0);
                            if (t119) {
                                gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l60));
                                gm_l14 = t120;
                            } else {
                                gm_b16_8 t121 = gm_f_empty_slice_kvdmouk();
                                gm_l14 = t121;
                            }
                            gm_b16_8 t122 = gm_l14;
                            gm_l15 = t122;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t123 = gm_l16;
                                    uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t125 = (t123 < t124);
                                    if (!t125) {
                                        goto gm_lb10;
                                    }
                                    {
                                        void * t126 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                        uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint64_t t128 = gm_l16;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l17), (((uint8_t *)t126) + (uintptr_t)t128 * 104), 104);
                                                {
                                                    {
                                                        uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)&F.l17) + 0));
                                                        uint8_t t130 = (uint8_t)(t129 == ((uint8_t)7ULL));
                                                        if (!t130) {
                                                            goto gm_lb16;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l18), (((uint8_t *)&F.l17) + 8), 48);
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l19), ((((uint8_t *)&F.l17) + 8) + 48), 48);
                                                        }
                                                        {
                                                            int32_t t131 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l18)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l11)));
                                                            uint8_t t132 = (t131 >= ((int32_t)0LL));
                                                            if (!t132) {
                                                                goto gm_lb16;
                                                            }
                                                        }
                                                        {
                                                            int32_t t133 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l19)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l12)));
                                                            uint8_t t134 = (t133 <= ((int32_t)0LL));
                                                            if (!t134) {
                                                                goto gm_lb16;
                                                            }
                                                        }
                                                        {
                                                            void * t135 = (void *)((uint8_t *)&F.l10);
                                                            gm_b0_1 t136 = gm_f_push_95uqvlq((void *)NULL, cx, NULL, t135, &(*(gm_t3p8vkc54eco6 *)((uint8_t *)&F.l17)));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        goto gm_lb15;
                                                    }
gm_lb16:;
                                                }
gm_lb15:;
                                                goto gm_lb13;
                                            }
gm_lb14:;
                                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 372, 17);
                                        }
gm_lb13:;
                                    }
gm_lb12:;
                                    uint64_t t137 = gm_l16;
                                    uint64_t t138 = (uint64_t)((uint64_t)t137 + (uint64_t)((uint64_t)1ULL));
                                    gm_l16 = t138;
                                }
                            }
gm_lb10:;
                            goto gm_lb8;
                        }
gm_lb9:;
                        void * t139 = (void *)((uint8_t *)&F.l10);
                        gm_b0_1 t140 = gm_f_push_95uqvlq((void *)NULL, cx, NULL, t139, &(*(gm_t3p8vkc54eco6 *)((uint8_t *)&F.l9)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb8:;
                    gm_b16_8 t141 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                    gm_l20 = t141;
                    gm_l21 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t142 = gm_l21;
                            uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            uint8_t t144 = (t142 < t143);
                            if (!t144) {
                                goto gm_lb17;
                            }
                            {
                                void * t145 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                uint64_t t147 = gm_l21;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l22), (((uint8_t *)t145) + (uintptr_t)t147 * 104), 104);
                                        }
                                        void * t148 = gm_l0;
                                        gm_t88rcucg1b7uk t149 = gm_l4;
                                        void * t150 = (void *)((uint8_t *)&F.l22);
                                        gm_b16_8 t151 = gm_f_sub_types_o2rpif3((void *)NULL, cx, NULL, t148, t149, t150);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l23 = t151;
                                        {
                                            gm_trqfvmjtt4sij t152;
                                            gm_f_list_furncbs((void *)&t152, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.l24 = t152;
                                        }
                                        gm_b16_8 t153 = gm_l1;
                                        gm_l25 = t153;
                                        gm_l26 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t154 = gm_l26;
                                                uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                uint8_t t156 = (t154 < t155);
                                                if (!t156) {
                                                    goto gm_lb22;
                                                }
                                                {
                                                    void * t157 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                    uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                    uint64_t t159 = gm_l26;
                                                    {
                                                        {
                                                            gm_b16_8 t160 = GM_LD(gm_b16_8, (((uint8_t *)t157) + (uintptr_t)t159 * 16));
                                                            gm_l27 = t160;
                                                            {
                                                                {
                                                                    gm_b16_8 t161 = gm_l27;
                                                                    gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&t161));
                                                                    void * t163 = (void *)((uint8_t *)&F.l22);
                                                                    gm_b16_8 t164 = gm_l23;
                                                                    gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&t164));
                                                                    gm_f_specialize_si0k4v5((void *)&gm_l61, (void *)NULL, cx, NULL, t162, t163, t165);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    uint8_t t166 = (uint8_t)((((uint8_t *)&gm_l61))[16] != 0);
                                                                    if (!t166) {
                                                                        goto gm_lb28;
                                                                    }
                                                                    gm_b16_8 t167 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l61));
                                                                    gm_l28 = t167;
                                                                    void * t168 = (void *)((uint8_t *)&F.l24);
                                                                    gm_b16_8 t169 = gm_l28;
                                                                    gm_b0_1 t170 = gm_f_push_s94euqb((void *)NULL, cx, NULL, t168, t169);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    goto gm_lb27;
                                                                }
gm_lb28:;
                                                            }
gm_lb27:;
                                                            goto gm_lb25;
                                                        }
gm_lb26:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 381, 17);
                                                    }
gm_lb25:;
                                                }
gm_lb24:;
                                                uint64_t t171 = gm_l26;
                                                uint64_t t172 = (uint64_t)((uint64_t)t171 + (uint64_t)((uint64_t)1ULL));
                                                gm_l26 = t172;
                                            }
                                        }
gm_lb22:;
                                        {
                                            gm_b16_8 t173 = gm_l2;
                                            void * t174 = (void *)((uint8_t *)&F.l22);
                                            gm_b16_8 t175 = gm_l23;
                                            gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
                                            gm_f_specialize_si0k4v5((void *)&gm_l62, (void *)NULL, cx, NULL, t173, t174, t176);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint8_t t177 = (uint8_t)((((uint8_t *)&gm_l62))[16] != 0);
                                        if (t177) {
                                            gm_b16_8 t178 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l62));
                                            gm_l29 = t178;
                                        } else {
                                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                            goto gm_fdone;
                                        }
                                        {
                                            {
                                                {
                                                    void * t179 = gm_l0;
                                                    gm_b16_8 t180 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                                    gm_b16_8 t181 = GM_LD(gm_b16_8, ((uint8_t *)&t180));
                                                    gm_b16_8 t182 = gm_l29;
                                                    gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&t182));
                                                    gm_f_useful_ge1iad5((void *)&gm_l63, (void *)NULL, cx, NULL, t179, t181, t183);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                uint8_t t184 = (uint8_t)((((uint8_t *)&gm_l63))[16] != 0);
                                                if (!t184) {
                                                    goto gm_lb30;
                                                }
                                                gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l63));
                                                gm_l30 = t185;
                                                {
                                                    gm_t88rcucg1b7uk t186 = gm_l4;
                                                    uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                    gm_b16_8 t188 = gm_l30;
                                                    gm_b16_8 t189 = gm_f_rebuild_90secge((void *)NULL, cx, NULL, t186, &(*(gm_t3p8vkc54eco6 *)((uint8_t *)&F.l22)), t187, t188);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t189);
                                                    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                                                    goto gm_fdone;
                                                }
                                            }
gm_lb30:;
                                        }
gm_lb29:;
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 378, 13);
                                }
gm_lb20:;
                            }
gm_lb19:;
                            uint64_t t190 = gm_l21;
                            uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                            gm_l21 = t191;
                        }
                    }
gm_lb17:;
                    {
                        memset(&gm_l59, 0, sizeof gm_l59);
                    }
                    goto gm_lb6;
                }
gm_lb7:;
            }
            {
                {
                    {
                        uint8_t t192 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                        uint8_t t193 = (uint8_t)(t192 == ((uint8_t)0ULL));
                        if (!t193) {
                            goto gm_lb31;
                        }
                        void * t194 = gm_l0;
                        gm_t88rcucg1b7uk t195 = gm_l4;
                        gm_b16_8 t196 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                        gm_b16_8 t197 = GM_LD(gm_b16_8, ((uint8_t *)&t196));
                        gm_f_all_ctors_o7aijfe((void *)&gm_l31, (void *)NULL, cx, NULL, t194, t195, t197);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tf5srh4mp4b3i t198;
                        memset(&t198, 0, sizeof t198);
                        gm_l32 = t198;
                        {
                            {
                                uint8_t t199 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                if (!t199) {
                                    goto gm_lb33;
                                }
                                gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                gm_l33 = t200;
                                gm_b16_8 t201 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                                gm_b16_8 t202 = GM_LD(gm_b16_8, ((uint8_t *)&t201));
                                gm_b16_8 t203 = gm_l33;
                                gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&t203));
                                gm_tf5srh4mp4b3i t205 = gm_f_first_uncovered_fefms0c((void *)NULL, cx, NULL, t202, t204);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l32 = t205;
                                goto gm_lb32;
                            }
gm_lb33:;
                        }
gm_lb32:;
                        {
                            {
                                {
                                    {
                                        uint8_t t206 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                        if (t206) {
                                            goto gm_lb37;
                                        }
                                        gm_l64 = ((uint8_t)0);
                                        goto gm_lb36;
                                    }
gm_lb37:;
                                    {
                                        gm_l64 = ((uint8_t)1);
                                        goto gm_lb36;
                                    }
gm_lb38:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 394, 16);
                                }
gm_lb36:;
                                uint8_t t207 = gm_l64;
                                if (!t207) {
                                    goto gm_lb35;
                                }
                                {
                                    {
                                        uint8_t t208 = (uint8_t)((((uint8_t *)&gm_l32))[8] != 0);
                                        if (t208) {
                                            goto gm_lb40;
                                        }
                                        gm_l65 = ((uint8_t)1);
                                        goto gm_lb39;
                                    }
gm_lb40:;
                                    {
                                        gm_l65 = ((uint8_t)0);
                                        goto gm_lb39;
                                    }
gm_lb41:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 394, 38);
                                }
gm_lb39:;
                                uint8_t t209 = gm_l65;
                                if (!t209) {
                                    goto gm_lb35;
                                }
                                uint8_t t210 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                if (t210) {
                                    gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                    gm_l34 = t211;
                                } else {
                                    gm_b16_8 t212 = gm_f_empty_slice_kvdmouk();
                                    gm_l34 = t212;
                                }
                                gm_l35 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t213 = gm_l35;
                                        uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                        uint8_t t215 = (t213 < t214);
                                        if (!t215) {
                                            goto gm_lb42;
                                        }
                                        {
                                            void * t216 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                            uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                            uint64_t t218 = gm_l35;
                                            {
                                                {
                                                    {
                                                        memmove(((uint8_t *)&F.l36), (((uint8_t *)t216) + (uintptr_t)t218 * 104), 104);
                                                    }
                                                    void * t219 = gm_l0;
                                                    gm_t88rcucg1b7uk t220 = gm_l4;
                                                    void * t221 = (void *)((uint8_t *)&F.l36);
                                                    gm_b16_8 t222 = gm_f_sub_types_o2rpif3((void *)NULL, cx, NULL, t219, t220, t221);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l37 = t222;
                                                    {
                                                        gm_trqfvmjtt4sij t223;
                                                        gm_f_list_furncbs((void *)&t223, (void *)NULL, cx, NULL);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        F.l38 = t223;
                                                    }
                                                    gm_b16_8 t224 = gm_l1;
                                                    gm_l39 = t224;
                                                    gm_l40 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t225 = gm_l40;
                                                            uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                                            uint8_t t227 = (t225 < t226);
                                                            if (!t227) {
                                                                goto gm_lb47;
                                                            }
                                                            {
                                                                void * t228 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                                                uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                                                uint64_t t230 = gm_l40;
                                                                {
                                                                    {
                                                                        gm_b16_8 t231 = GM_LD(gm_b16_8, (((uint8_t *)t228) + (uintptr_t)t230 * 16));
                                                                        gm_l41 = t231;
                                                                        {
                                                                            {
                                                                                gm_b16_8 t232 = gm_l41;
                                                                                gm_b16_8 t233 = GM_LD(gm_b16_8, ((uint8_t *)&t232));
                                                                                void * t234 = (void *)((uint8_t *)&F.l36);
                                                                                gm_b16_8 t235 = gm_l37;
                                                                                gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&t235));
                                                                                gm_f_specialize_si0k4v5((void *)&gm_l66, (void *)NULL, cx, NULL, t233, t234, t236);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                uint8_t t237 = (uint8_t)((((uint8_t *)&gm_l66))[16] != 0);
                                                                                if (!t237) {
                                                                                    goto gm_lb53;
                                                                                }
                                                                                gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l66));
                                                                                gm_l42 = t238;
                                                                                void * t239 = (void *)((uint8_t *)&F.l38);
                                                                                gm_b16_8 t240 = gm_l42;
                                                                                gm_b0_1 t241 = gm_f_push_s94euqb((void *)NULL, cx, NULL, t239, t240);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                goto gm_lb52;
                                                                            }
gm_lb53:;
                                                                        }
gm_lb52:;
                                                                        goto gm_lb50;
                                                                    }
gm_lb51:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 398, 21);
                                                                }
gm_lb50:;
                                                            }
gm_lb49:;
                                                            uint64_t t242 = gm_l40;
                                                            uint64_t t243 = (uint64_t)((uint64_t)t242 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l40 = t243;
                                                        }
                                                    }
gm_lb47:;
                                                    {
                                                        gm_b16_8 t244 = gm_l2;
                                                        void * t245 = (void *)((uint8_t *)&F.l36);
                                                        gm_b16_8 t246 = gm_l37;
                                                        gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&t246));
                                                        gm_f_specialize_si0k4v5((void *)&gm_l67, (void *)NULL, cx, NULL, t244, t245, t247);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t248 = (uint8_t)((((uint8_t *)&gm_l67))[16] != 0);
                                                    if (t248) {
                                                        gm_b16_8 t249 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l67));
                                                        gm_l43 = t249;
                                                    } else {
                                                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                                        goto gm_fdone;
                                                    }
                                                    {
                                                        {
                                                            {
                                                                void * t250 = gm_l0;
                                                                gm_b16_8 t251 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
                                                                gm_b16_8 t252 = GM_LD(gm_b16_8, ((uint8_t *)&t251));
                                                                gm_b16_8 t253 = gm_l43;
                                                                gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&t253));
                                                                gm_f_useful_ge1iad5((void *)&gm_l68, (void *)NULL, cx, NULL, t250, t252, t254);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            uint8_t t255 = (uint8_t)((((uint8_t *)&gm_l68))[16] != 0);
                                                            if (!t255) {
                                                                goto gm_lb55;
                                                            }
                                                            gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l68));
                                                            gm_l44 = t256;
                                                            {
                                                                gm_t88rcucg1b7uk t257 = gm_l4;
                                                                uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                                gm_b16_8 t259 = gm_l44;
                                                                gm_b16_8 t260 = gm_f_rebuild_90secge((void *)NULL, cx, NULL, t257, &(*(gm_t3p8vkc54eco6 *)((uint8_t *)&F.l36)), t258, t259);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t260);
                                                                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                                                                goto gm_fdone;
                                                            }
                                                        }
gm_lb55:;
                                                    }
gm_lb54:;
                                                    goto gm_lb45;
                                                }
gm_lb46:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 395, 17);
                                            }
gm_lb45:;
                                        }
gm_lb44:;
                                        uint64_t t261 = gm_l35;
                                        uint64_t t262 = (uint64_t)((uint64_t)t261 + (uint64_t)((uint64_t)1ULL));
                                        gm_l35 = t262;
                                    }
                                }
gm_lb42:;
                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                goto gm_fdone;
                            }
gm_lb35:;
                        }
gm_lb34:;
                    }
                    {
                        gm_trqfvmjtt4sij t263;
                        gm_f_list_furncbs((void *)&t263, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l45 = t263;
                        gm_b16_8 t264 = gm_l1;
                        gm_l46 = t264;
                        gm_l47 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t265 = gm_l47;
                                uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                uint8_t t267 = (t265 < t266);
                                if (!t267) {
                                    goto gm_lb56;
                                }
                                {
                                    void * t268 = GM_LD(void *, ((uint8_t *)&gm_l46));
                                    uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                    uint64_t t270 = gm_l47;
                                    {
                                        {
                                            gm_b16_8 t271 = GM_LD(gm_b16_8, (((uint8_t *)t268) + (uintptr_t)t270 * 16));
                                            gm_l48 = t271;
                                            {
                                                {
                                                    uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                                    uint8_t t273 = (t272 > ((uint64_t)0ULL));
                                                    if (!t273) {
                                                        goto gm_lb62;
                                                    }
                                                    void * t274 = GM_LD(void *, ((uint8_t *)&gm_l48));
                                                    uint64_t t275 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                                    {
                                                        {
                                                            uint8_t t276 = GM_LD(uint8_t, ((((uint8_t *)t274) + (uintptr_t)((uint64_t)0ULL) * 136) + 0));
                                                            uint8_t t277 = (uint8_t)(t276 == ((uint8_t)0ULL));
                                                            if (!t277) {
                                                                goto gm_lb64;
                                                            }
                                                            gm_l69 = ((uint8_t)1);
                                                            goto gm_lb63;
                                                        }
gm_lb64:;
                                                        {
                                                            gm_l69 = ((uint8_t)0);
                                                            goto gm_lb63;
                                                        }
gm_lb65:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 408, 34);
                                                    }
gm_lb63:;
                                                    uint8_t t278 = gm_l69;
                                                    if (!t278) {
                                                        goto gm_lb62;
                                                    }
                                                    void * t279 = (void *)((uint8_t *)&F.l45);
                                                    void * t280 = GM_LD(void *, ((uint8_t *)&gm_l48));
                                                    uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                                    uint64_t t282 = (uintptr_t)((uint64_t)1ULL);
                                                    uint64_t t283 = (uintptr_t)t281;
                                                    if (t282 > t283 || t283 > (uintptr_t)t281) gm_trap_slice(t282, t283, t281, gm_src8lmgjh8bsvgp, 408, 66);
                                                    uint64_t t284 = ((uintptr_t)t281) - (uintptr_t)((uint64_t)1ULL);
                                                    gm_b16_8 t285;
                                                    GM_ST(void *, (uint8_t *)&t285, (void *)(((uint8_t *)t280 + (uintptr_t)((uint64_t)1ULL) * 136)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t285 + 8, (uintptr_t)(t284));
                                                    gm_b0_1 t286 = gm_f_push_s94euqb((void *)NULL, cx, NULL, t279, t285);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb61;
                                                }
gm_lb62:;
                                            }
gm_lb61:;
                                            goto gm_lb59;
                                        }
gm_lb60:;
                                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 407, 13);
                                    }
gm_lb59:;
                                }
gm_lb58:;
                                uint64_t t287 = gm_l47;
                                uint64_t t288 = (uint64_t)((uint64_t)t287 + (uint64_t)((uint64_t)1ULL));
                                gm_l47 = t288;
                            }
                        }
gm_lb56:;
                        void * t289 = gm_l0;
                        gm_b16_8 t290 = GM_LD(gm_b16_8, ((uint8_t *)&F.l45));
                        gm_b16_8 t291 = GM_LD(gm_b16_8, ((uint8_t *)&t290));
                        void * t292 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t294 = (uintptr_t)((uint64_t)1ULL);
                        uint64_t t295 = (uintptr_t)t293;
                        if (t294 > t295 || t295 > (uintptr_t)t293) gm_trap_slice(t294, t295, t293, gm_src8lmgjh8bsvgp, 410, 43);
                        uint64_t t296 = ((uintptr_t)t293) - (uintptr_t)((uint64_t)1ULL);
                        gm_b16_8 t297;
                        GM_ST(void *, (uint8_t *)&t297, (void *)(((uint8_t *)t292 + (uintptr_t)((uint64_t)1ULL) * 136)));
                        GM_ST(uintptr_t, (uint8_t *)&t297 + 8, (uintptr_t)(t296));
                        gm_f_useful_ge1iad5((void *)&gm_l70, (void *)NULL, cx, NULL, t289, t291, t297);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t298 = (uint8_t)((((uint8_t *)&gm_l70))[16] != 0);
                        if (t298) {
                            gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l70));
                            gm_l49 = t299;
                        } else {
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                    }
                    {
                        gm_t88rcucg1b7uk t300 = gm_l4;
                        memset(&F.l50, 0, sizeof F.l50);
                        GM_ST(uint8_t, ((uint8_t *)&F.l50 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l50 + 8), t300);
                        {
                            {
                                uint8_t t301 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                if (!t301) {
                                    goto gm_lb67;
                                }
                                gm_b16_8 t302 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                gm_l51 = t302;
                                uint8_t t303 = (uint8_t)((((uint8_t *)&gm_l32))[8] != 0);
                                if (!t303) {
                                    goto gm_lb67;
                                }
                                uint64_t t304 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                                gm_l52 = t304;
                                {
                                    void * t305 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                    uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                    uint64_t t307 = gm_l52;
                                    if ((uintptr_t)t307 >= (uintptr_t)(t306)) gm_trap_index((uintptr_t)t307, t306, gm_src8lmgjh8bsvgp, 414, 22);
                                    memmove(((uint8_t *)&F.l53), (((uint8_t *)t305) + (uintptr_t)t307 * 104), 104);
                                }
                                {
                                    gm_trqfvmjtt4sij t308;
                                    gm_f_list_99597qp((void *)&t308, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l54 = t308;
                                }
                                void * t309 = gm_l0;
                                gm_t88rcucg1b7uk t310 = gm_l4;
                                void * t311 = (void *)((uint8_t *)&F.l53);
                                gm_b16_8 t312 = gm_f_sub_types_o2rpif3((void *)NULL, cx, NULL, t309, t310, t311);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l55 = t312;
                                gm_l56 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t313 = gm_l56;
                                        uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                        uint8_t t315 = (t313 < t314);
                                        if (!t315) {
                                            goto gm_lb68;
                                        }
                                        {
                                            void * t316 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                            uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                            uint64_t t318 = gm_l56;
                                            {
                                                {
                                                    gm_t88rcucg1b7uk t319 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t316) + (uintptr_t)t318 * 4));
                                                    gm_l57 = t319;
                                                    void * t320 = (void *)((uint8_t *)&F.l54);
                                                    gm_t88rcucg1b7uk t321 = gm_l57;
                                                    gm_t6lbkknhq90g4 t322;
                                                    memset(&t322, 0, sizeof t322);
                                                    GM_ST(uint8_t, ((uint8_t *)&t322 + 0), ((uint8_t)0ULL));
                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t322 + 8), t321);
                                                    gm_b0_1 t323 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t320, &t322);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb71;
                                                }
gm_lb72:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 416, 17);
                                            }
gm_lb71:;
                                        }
gm_lb70:;
                                        uint64_t t324 = gm_l56;
                                        uint64_t t325 = (uint64_t)((uint64_t)t324 + (uint64_t)((uint64_t)1ULL));
                                        gm_l56 = t325;
                                    }
                                }
gm_lb68:;
                                {
                                    gm_t88rcucg1b7uk t326 = gm_l4;
                                    gm_b16_8 t327 = GM_LD(gm_b16_8, ((uint8_t *)&F.l54));
                                    gm_t3p8vkc54eco6 t328 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)&F.l53));
                                    gm_tatdvffhigav5 t329;
                                    GM_ST(uint32_t, (uint8_t *)&t329 + 4, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t329 + 0), t326);
                                    GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t329 + 8), t328);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t329 + 112), t327);
                                    GM_ST(uint8_t, (uint8_t *)&F.l50 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l50 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l50 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&F.l50 + 0), ((uint8_t)1ULL));
                                    GM_ST(gm_tatdvffhigav5, ((uint8_t *)&F.l50 + 8), t329);
                                }
                                goto gm_lb66;
                            }
gm_lb67:;
                        }
gm_lb66:;
                        gm_trqfvmjtt4sij t330;
                        gm_f_list_99597qp((void *)&t330, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l58 = t330;
                        void * t331 = (void *)((uint8_t *)&F.l58);
                        gm_b0_1 t332 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t331, &(*(gm_t6lbkknhq90g4 *)((uint8_t *)&F.l50)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t333 = (void *)((uint8_t *)&F.l58);
                        gm_b16_8 t334 = gm_l49;
                        gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
                        gm_b0_1 t336 = gm_f_extend_eht4gub((void *)NULL, cx, NULL, t333, t335);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t337 = GM_LD(gm_b16_8, ((uint8_t *)&F.l58));
                        GM_ST(uint8_t, (uint8_t *)&gm_l59 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l59 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l59 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l59), t337);
                        ((uint8_t *)&gm_l59)[16] = 1;
                        goto gm_lb6;
                    }
                }
gm_lb31:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 363, 5);
            }
        }
gm_lb6:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l59), 24);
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
__attribute__((aligned(4))) void gm_f_useful_ge1iad5_sso7d0d(void *gm_out, void *env, gm_node *cx, gm_node *inst, void * a0, gm_b16_8 a1, gm_b16_8 a2) {
    struct gm_fr_useful_ge1iad5 F;
    void * gm_l0; /* s */
    gm_b16_8 gm_l1; /* rows */
    gm_b16_8 gm_l2; /* q */
    void * gm_l3; /* head */
    gm_t88rcucg1b7uk gm_l4; /* ty */
    gm_b16_8 gm_l6; /* <tmp> */
    uint64_t gm_l7; /* <tmp> */
    gm_b16_8 gm_l8; /* r */
    gm_b16_8 gm_l14; /* all */
    gm_b16_8 gm_l15; /* <tmp> */
    uint64_t gm_l16; /* <tmp> */
    gm_b16_8 gm_l20; /* <tmp> */
    uint64_t gm_l21; /* <tmp> */
    gm_b16_8 gm_l23; /* tys */
    gm_b16_8 gm_l25; /* <tmp> */
    uint64_t gm_l26; /* <tmp> */
    gm_b16_8 gm_l27; /* r */
    gm_b16_8 gm_l28; /* x */
    gm_b16_8 gm_l29; /* spec_q */
    gm_b16_8 gm_l30; /* w */
    gm_th2lqbo77pvsc gm_l31; /* ctors */
    gm_tf5srh4mp4b3i gm_l32; /* missing */
    gm_b16_8 gm_l33; /* cs */
    gm_b16_8 gm_l34; /* <tmp> */
    uint64_t gm_l35; /* <tmp> */
    gm_b16_8 gm_l37; /* tys */
    gm_b16_8 gm_l39; /* <tmp> */
    uint64_t gm_l40; /* <tmp> */
    gm_b16_8 gm_l41; /* r */
    gm_b16_8 gm_l42; /* x */
    gm_b16_8 gm_l43; /* spec_q */
    gm_b16_8 gm_l44; /* w */
    gm_b16_8 gm_l46; /* <tmp> */
    uint64_t gm_l47; /* <tmp> */
    gm_b16_8 gm_l48; /* r */
    gm_b16_8 gm_l49; /* w */
    gm_b16_8 gm_l51; /* cs */
    uint64_t gm_l52; /* i */
    gm_b16_8 gm_l55; /* <tmp> */
    uint64_t gm_l56; /* <tmp> */
    gm_t88rcucg1b7uk gm_l57; /* t */
    GM_STACK_CHECK(&F, 3652u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    gm_l1 = a1;
    gm_l2 = a2;
    gm_th2lqbo77pvsc gm_l59;
    gm_th2lqbo77pvsc gm_l60;
    gm_th2lqbo77pvsc gm_l61;
    gm_th2lqbo77pvsc gm_l62;
    gm_th2lqbo77pvsc gm_l63;
    uint8_t gm_l64;
    uint8_t gm_l65;
    gm_th2lqbo77pvsc gm_l66;
    gm_th2lqbo77pvsc gm_l67;
    gm_th2lqbo77pvsc gm_l68;
    uint8_t gm_l69;
    gm_th2lqbo77pvsc gm_l70;
    {
        uint64_t t74 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        uint8_t t75 = ((t74 == ((uint64_t)0ULL)));
        if (t75) {
            uint64_t t76 = GM_LD(uint64_t, (((uint8_t *)&gm_l1) + 8));
            uint8_t t77 = ((t76 == ((uint64_t)0ULL)));
            if (t77) {
                gm_b16_8 t78 = gm_f_empty_slice_6rs1n5s();
                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t78);
                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                goto gm_fdone;
            }
            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
            goto gm_fdone;
        }
        void * t79 = GM_LD(void *, ((uint8_t *)&gm_l2));
        uint64_t t80 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
        if ((uintptr_t)((uint64_t)0ULL) >= (uintptr_t)(t80)) gm_trap_index((uintptr_t)((uint64_t)0ULL), t80, gm_src8lmgjh8bsvgp, 357, 14);
        void * t81 = (void *)(((uint8_t *)t79) + (uintptr_t)((uint64_t)0ULL) * 136);
        gm_l3 = t81;
        void * t82 = gm_l3;
        gm_t88rcucg1b7uk t83 = GM_CONV(gm_t88rcucg1b7uk, gm_f_dpat_ty_2ipsk5e(t82));
        gm_l4 = t83;
        gm_trqfvmjtt4sij t84;
        gm_f_list_99597qp_sso7d0d((void *)&t84, (void *)NULL, cx, NULL);
        if (gm_unw.kind) {
            goto gm_lad;
        }
        F.l5 = t84;
        gm_b16_8 t85 = gm_l1;
        gm_l6 = t85;
        gm_l7 = ((uint64_t)0ULL);
        {
            for (;;) {
                uint64_t t86 = gm_l7;
                uint64_t t87 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                uint8_t t88 = (t86 < t87);
                if (!t88) {
                    goto gm_lb1;
                }
                {
                    void * t89 = GM_LD(void *, ((uint8_t *)&gm_l6));
                    uint64_t t90 = GM_LD(uint64_t, (((uint8_t *)&gm_l6) + 8));
                    uint64_t t91 = gm_l7;
                    {
                        {
                            gm_b16_8 t92 = GM_LD(gm_b16_8, (((uint8_t *)t89) + (uintptr_t)t91 * 16));
                            gm_l8 = t92;
                            uint64_t t93 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                            uint8_t t94 = (t93 > ((uint64_t)0ULL));
                            if (t94) {
                                void * t95 = (void *)((uint8_t *)&F.l5);
                                void * t96 = GM_LD(void *, ((uint8_t *)&gm_l8));
                                uint64_t t97 = GM_LD(uint64_t, (((uint8_t *)&gm_l8) + 8));
                                gm_b0_1 t98 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t95, &(*(gm_t6lbkknhq90g4 *)(((uint8_t *)t96) + (uintptr_t)((uint64_t)0ULL) * 136)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            goto gm_lb4;
                        }
gm_lb5:;
                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 360, 5);
                    }
gm_lb4:;
                }
gm_lb3:;
                uint64_t t99 = gm_l7;
                uint64_t t100 = (uint64_t)((uint64_t)t99 + (uint64_t)((uint64_t)1ULL));
                gm_l7 = t100;
            }
        }
gm_lb1:;
        void * t101 = gm_l3;
        {
            {
                {
                    uint8_t t102 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                    uint8_t t103 = (uint8_t)(t102 == ((uint8_t)1ULL));
                    if (!t103) {
                        goto gm_lb7;
                    }
                    {
                        memmove(((uint8_t *)&F.l9), ((((uint8_t *)t101) + 8) + 8), 104);
                    }
                    {
                        gm_trqfvmjtt4sij t104;
                        gm_f_list_ahp090e_sso7d0d((void *)&t104, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l10 = t104;
                    }
                    {
                        {
                            uint8_t t105 = GM_LD(uint8_t, (((uint8_t *)&F.l9) + 0));
                            uint8_t t106 = (uint8_t)(t105 == ((uint8_t)7ULL));
                            if (!t106) {
                                goto gm_lb9;
                            }
                            {
                                memmove(((uint8_t *)&F.l11), (((uint8_t *)&F.l9) + 8), 48);
                            }
                            {
                                memmove(((uint8_t *)&F.l12), ((((uint8_t *)&F.l9) + 8) + 48), 48);
                            }
                            {
                                gm_trqfvmjtt4sij t107;
                                gm_f_list_99597qp_sso7d0d((void *)&t107, (void *)NULL, cx, NULL);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                F.l13 = t107;
                            }
                            void * t108 = (void *)((uint8_t *)&F.l13);
                            gm_b16_8 t109 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                            gm_b16_8 t110 = GM_LD(gm_b16_8, ((uint8_t *)&t109));
                            gm_b0_1 t111 = gm_f_extend_eht4gub_sso7d0d((void *)NULL, cx, NULL, t108, t110);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            {
                                void * t112 = (void *)((uint8_t *)&F.l13);
                                void * t113 = gm_l3;
                                gm_b0_1 t114 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t112, &(*(gm_t6lbkknhq90g4 *)((uint8_t *)t113)));
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            {
                                void * t115 = gm_l0;
                                gm_t88rcucg1b7uk t116 = gm_l4;
                                gm_b16_8 t117 = GM_LD(gm_b16_8, ((uint8_t *)&F.l13));
                                gm_b16_8 t118 = GM_LD(gm_b16_8, ((uint8_t *)&t117));
                                gm_f_all_ctors_o7aijfe_sso7d0d((void *)&gm_l60, (void *)NULL, cx, NULL, t115, t116, t118);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                            }
                            uint8_t t119 = (uint8_t)((((uint8_t *)&gm_l60))[16] != 0);
                            if (t119) {
                                gm_b16_8 t120 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l60));
                                gm_l14 = t120;
                            } else {
                                gm_b16_8 t121 = gm_f_empty_slice_kvdmouk();
                                gm_l14 = t121;
                            }
                            gm_b16_8 t122 = gm_l14;
                            gm_l15 = t122;
                            gm_l16 = ((uint64_t)0ULL);
                            {
                                for (;;) {
                                    uint64_t t123 = gm_l16;
                                    uint64_t t124 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                    uint8_t t125 = (t123 < t124);
                                    if (!t125) {
                                        goto gm_lb10;
                                    }
                                    {
                                        void * t126 = GM_LD(void *, ((uint8_t *)&gm_l15));
                                        uint64_t t127 = GM_LD(uint64_t, (((uint8_t *)&gm_l15) + 8));
                                        uint64_t t128 = gm_l16;
                                        {
                                            {
                                                memmove(((uint8_t *)&F.l17), (((uint8_t *)t126) + (uintptr_t)t128 * 104), 104);
                                                {
                                                    {
                                                        uint8_t t129 = GM_LD(uint8_t, (((uint8_t *)&F.l17) + 0));
                                                        uint8_t t130 = (uint8_t)(t129 == ((uint8_t)7ULL));
                                                        if (!t130) {
                                                            goto gm_lb16;
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l18), (((uint8_t *)&F.l17) + 8), 48);
                                                        }
                                                        {
                                                            memmove(((uint8_t *)&F.l19), ((((uint8_t *)&F.l17) + 8) + 48), 48);
                                                        }
                                                        {
                                                            int32_t t131 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l18)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l11)));
                                                            uint8_t t132 = (t131 >= ((int32_t)0LL));
                                                            if (!t132) {
                                                                goto gm_lb16;
                                                            }
                                                        }
                                                        {
                                                            int32_t t133 = gm_f_cmp_i1knrgu(&(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l19)), &(*(gm_tbil905j7kv47 *)((uint8_t *)&F.l12)));
                                                            uint8_t t134 = (t133 <= ((int32_t)0LL));
                                                            if (!t134) {
                                                                goto gm_lb16;
                                                            }
                                                        }
                                                        {
                                                            void * t135 = (void *)((uint8_t *)&F.l10);
                                                            gm_b0_1 t136 = gm_f_push_95uqvlq_sso7d0d((void *)NULL, cx, NULL, t135, &(*(gm_t3p8vkc54eco6 *)((uint8_t *)&F.l17)));
                                                            if (gm_unw.kind) {
                                                                goto gm_lad;
                                                            }
                                                        }
                                                        goto gm_lb15;
                                                    }
gm_lb16:;
                                                }
gm_lb15:;
                                                goto gm_lb13;
                                            }
gm_lb14:;
                                            gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 372, 17);
                                        }
gm_lb13:;
                                    }
gm_lb12:;
                                    uint64_t t137 = gm_l16;
                                    uint64_t t138 = (uint64_t)((uint64_t)t137 + (uint64_t)((uint64_t)1ULL));
                                    gm_l16 = t138;
                                }
                            }
gm_lb10:;
                            goto gm_lb8;
                        }
gm_lb9:;
                        void * t139 = (void *)((uint8_t *)&F.l10);
                        gm_b0_1 t140 = gm_f_push_95uqvlq_sso7d0d((void *)NULL, cx, NULL, t139, &(*(gm_t3p8vkc54eco6 *)((uint8_t *)&F.l9)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
gm_lb8:;
                    gm_b16_8 t141 = GM_LD(gm_b16_8, ((uint8_t *)&F.l10));
                    gm_l20 = t141;
                    gm_l21 = ((uint64_t)0ULL);
                    {
                        for (;;) {
                            uint64_t t142 = gm_l21;
                            uint64_t t143 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                            uint8_t t144 = (t142 < t143);
                            if (!t144) {
                                goto gm_lb17;
                            }
                            {
                                void * t145 = GM_LD(void *, ((uint8_t *)&gm_l20));
                                uint64_t t146 = GM_LD(uint64_t, (((uint8_t *)&gm_l20) + 8));
                                uint64_t t147 = gm_l21;
                                {
                                    {
                                        {
                                            memmove(((uint8_t *)&F.l22), (((uint8_t *)t145) + (uintptr_t)t147 * 104), 104);
                                        }
                                        void * t148 = gm_l0;
                                        gm_t88rcucg1b7uk t149 = gm_l4;
                                        void * t150 = (void *)((uint8_t *)&F.l22);
                                        gm_b16_8 t151 = gm_f_sub_types_o2rpif3_sso7d0d((void *)NULL, cx, NULL, t148, t149, t150);
                                        if (gm_unw.kind) {
                                            goto gm_lad;
                                        }
                                        gm_l23 = t151;
                                        {
                                            gm_trqfvmjtt4sij t152;
                                            gm_f_list_furncbs_sso7d0d((void *)&t152, (void *)NULL, cx, NULL);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                            F.l24 = t152;
                                        }
                                        gm_b16_8 t153 = gm_l1;
                                        gm_l25 = t153;
                                        gm_l26 = ((uint64_t)0ULL);
                                        {
                                            for (;;) {
                                                uint64_t t154 = gm_l26;
                                                uint64_t t155 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                uint8_t t156 = (t154 < t155);
                                                if (!t156) {
                                                    goto gm_lb22;
                                                }
                                                {
                                                    void * t157 = GM_LD(void *, ((uint8_t *)&gm_l25));
                                                    uint64_t t158 = GM_LD(uint64_t, (((uint8_t *)&gm_l25) + 8));
                                                    uint64_t t159 = gm_l26;
                                                    {
                                                        {
                                                            gm_b16_8 t160 = GM_LD(gm_b16_8, (((uint8_t *)t157) + (uintptr_t)t159 * 16));
                                                            gm_l27 = t160;
                                                            {
                                                                {
                                                                    gm_b16_8 t161 = gm_l27;
                                                                    gm_b16_8 t162 = GM_LD(gm_b16_8, ((uint8_t *)&t161));
                                                                    void * t163 = (void *)((uint8_t *)&F.l22);
                                                                    gm_b16_8 t164 = gm_l23;
                                                                    gm_b16_8 t165 = GM_LD(gm_b16_8, ((uint8_t *)&t164));
                                                                    gm_f_specialize_si0k4v5_sso7d0d((void *)&gm_l61, (void *)NULL, cx, NULL, t162, t163, t165);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    uint8_t t166 = (uint8_t)((((uint8_t *)&gm_l61))[16] != 0);
                                                                    if (!t166) {
                                                                        goto gm_lb28;
                                                                    }
                                                                    gm_b16_8 t167 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l61));
                                                                    gm_l28 = t167;
                                                                    void * t168 = (void *)((uint8_t *)&F.l24);
                                                                    gm_b16_8 t169 = gm_l28;
                                                                    gm_b0_1 t170 = gm_f_push_s94euqb_sso7d0d((void *)NULL, cx, NULL, t168, t169);
                                                                    if (gm_unw.kind) {
                                                                        goto gm_lad;
                                                                    }
                                                                    goto gm_lb27;
                                                                }
gm_lb28:;
                                                            }
gm_lb27:;
                                                            goto gm_lb25;
                                                        }
gm_lb26:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 381, 17);
                                                    }
gm_lb25:;
                                                }
gm_lb24:;
                                                uint64_t t171 = gm_l26;
                                                uint64_t t172 = (uint64_t)((uint64_t)t171 + (uint64_t)((uint64_t)1ULL));
                                                gm_l26 = t172;
                                            }
                                        }
gm_lb22:;
                                        {
                                            gm_b16_8 t173 = gm_l2;
                                            void * t174 = (void *)((uint8_t *)&F.l22);
                                            gm_b16_8 t175 = gm_l23;
                                            gm_b16_8 t176 = GM_LD(gm_b16_8, ((uint8_t *)&t175));
                                            gm_f_specialize_si0k4v5_sso7d0d((void *)&gm_l62, (void *)NULL, cx, NULL, t173, t174, t176);
                                            if (gm_unw.kind) {
                                                goto gm_lad;
                                            }
                                        }
                                        uint8_t t177 = (uint8_t)((((uint8_t *)&gm_l62))[16] != 0);
                                        if (t177) {
                                            gm_b16_8 t178 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l62));
                                            gm_l29 = t178;
                                        } else {
                                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                            goto gm_fdone;
                                        }
                                        {
                                            {
                                                {
                                                    void * t179 = gm_l0;
                                                    gm_b16_8 t180 = GM_LD(gm_b16_8, ((uint8_t *)&F.l24));
                                                    gm_b16_8 t181 = GM_LD(gm_b16_8, ((uint8_t *)&t180));
                                                    gm_b16_8 t182 = gm_l29;
                                                    gm_b16_8 t183 = GM_LD(gm_b16_8, ((uint8_t *)&t182));
                                                    gm_f_useful_ge1iad5_sso7d0d((void *)&gm_l63, (void *)NULL, cx, NULL, t179, t181, t183);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                }
                                                uint8_t t184 = (uint8_t)((((uint8_t *)&gm_l63))[16] != 0);
                                                if (!t184) {
                                                    goto gm_lb30;
                                                }
                                                gm_b16_8 t185 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l63));
                                                gm_l30 = t185;
                                                {
                                                    gm_t88rcucg1b7uk t186 = gm_l4;
                                                    uint64_t t187 = GM_LD(uint64_t, (((uint8_t *)&gm_l23) + 8));
                                                    gm_b16_8 t188 = gm_l30;
                                                    gm_b16_8 t189 = gm_f_rebuild_90secge_sso7d0d((void *)NULL, cx, NULL, t186, &(*(gm_t3p8vkc54eco6 *)((uint8_t *)&F.l22)), t187, t188);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                                                    GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                                                    GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                                                    GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t189);
                                                    ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                                                    goto gm_fdone;
                                                }
                                            }
gm_lb30:;
                                        }
gm_lb29:;
                                        goto gm_lb20;
                                    }
gm_lb21:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 378, 13);
                                }
gm_lb20:;
                            }
gm_lb19:;
                            uint64_t t190 = gm_l21;
                            uint64_t t191 = (uint64_t)((uint64_t)t190 + (uint64_t)((uint64_t)1ULL));
                            gm_l21 = t191;
                        }
                    }
gm_lb17:;
                    {
                        memset(&gm_l59, 0, sizeof gm_l59);
                    }
                    goto gm_lb6;
                }
gm_lb7:;
            }
            {
                {
                    {
                        uint8_t t192 = GM_LD(uint8_t, (((uint8_t *)t101) + 0));
                        uint8_t t193 = (uint8_t)(t192 == ((uint8_t)0ULL));
                        if (!t193) {
                            goto gm_lb31;
                        }
                        void * t194 = gm_l0;
                        gm_t88rcucg1b7uk t195 = gm_l4;
                        gm_b16_8 t196 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                        gm_b16_8 t197 = GM_LD(gm_b16_8, ((uint8_t *)&t196));
                        gm_f_all_ctors_o7aijfe_sso7d0d((void *)&gm_l31, (void *)NULL, cx, NULL, t194, t195, t197);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        gm_tf5srh4mp4b3i t198;
                        memset(&t198, 0, sizeof t198);
                        gm_l32 = t198;
                        {
                            {
                                uint8_t t199 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                if (!t199) {
                                    goto gm_lb33;
                                }
                                gm_b16_8 t200 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                gm_l33 = t200;
                                gm_b16_8 t201 = GM_LD(gm_b16_8, ((uint8_t *)&F.l5));
                                gm_b16_8 t202 = GM_LD(gm_b16_8, ((uint8_t *)&t201));
                                gm_b16_8 t203 = gm_l33;
                                gm_b16_8 t204 = GM_LD(gm_b16_8, ((uint8_t *)&t203));
                                gm_tf5srh4mp4b3i t205 = gm_f_first_uncovered_fefms0c_sso7d0d((void *)NULL, cx, NULL, t202, t204);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l32 = t205;
                                goto gm_lb32;
                            }
gm_lb33:;
                        }
gm_lb32:;
                        {
                            {
                                {
                                    {
                                        uint8_t t206 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                        if (t206) {
                                            goto gm_lb37;
                                        }
                                        gm_l64 = ((uint8_t)0);
                                        goto gm_lb36;
                                    }
gm_lb37:;
                                    {
                                        gm_l64 = ((uint8_t)1);
                                        goto gm_lb36;
                                    }
gm_lb38:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 394, 16);
                                }
gm_lb36:;
                                uint8_t t207 = gm_l64;
                                if (!t207) {
                                    goto gm_lb35;
                                }
                                {
                                    {
                                        uint8_t t208 = (uint8_t)((((uint8_t *)&gm_l32))[8] != 0);
                                        if (t208) {
                                            goto gm_lb40;
                                        }
                                        gm_l65 = ((uint8_t)1);
                                        goto gm_lb39;
                                    }
gm_lb40:;
                                    {
                                        gm_l65 = ((uint8_t)0);
                                        goto gm_lb39;
                                    }
gm_lb41:;
                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 394, 38);
                                }
gm_lb39:;
                                uint8_t t209 = gm_l65;
                                if (!t209) {
                                    goto gm_lb35;
                                }
                                uint8_t t210 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                if (t210) {
                                    gm_b16_8 t211 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                    gm_l34 = t211;
                                } else {
                                    gm_b16_8 t212 = gm_f_empty_slice_kvdmouk();
                                    gm_l34 = t212;
                                }
                                gm_l35 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t213 = gm_l35;
                                        uint64_t t214 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                        uint8_t t215 = (t213 < t214);
                                        if (!t215) {
                                            goto gm_lb42;
                                        }
                                        {
                                            void * t216 = GM_LD(void *, ((uint8_t *)&gm_l34));
                                            uint64_t t217 = GM_LD(uint64_t, (((uint8_t *)&gm_l34) + 8));
                                            uint64_t t218 = gm_l35;
                                            {
                                                {
                                                    {
                                                        memmove(((uint8_t *)&F.l36), (((uint8_t *)t216) + (uintptr_t)t218 * 104), 104);
                                                    }
                                                    void * t219 = gm_l0;
                                                    gm_t88rcucg1b7uk t220 = gm_l4;
                                                    void * t221 = (void *)((uint8_t *)&F.l36);
                                                    gm_b16_8 t222 = gm_f_sub_types_o2rpif3_sso7d0d((void *)NULL, cx, NULL, t219, t220, t221);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    gm_l37 = t222;
                                                    {
                                                        gm_trqfvmjtt4sij t223;
                                                        gm_f_list_furncbs_sso7d0d((void *)&t223, (void *)NULL, cx, NULL);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                        F.l38 = t223;
                                                    }
                                                    gm_b16_8 t224 = gm_l1;
                                                    gm_l39 = t224;
                                                    gm_l40 = ((uint64_t)0ULL);
                                                    {
                                                        for (;;) {
                                                            uint64_t t225 = gm_l40;
                                                            uint64_t t226 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                                            uint8_t t227 = (t225 < t226);
                                                            if (!t227) {
                                                                goto gm_lb47;
                                                            }
                                                            {
                                                                void * t228 = GM_LD(void *, ((uint8_t *)&gm_l39));
                                                                uint64_t t229 = GM_LD(uint64_t, (((uint8_t *)&gm_l39) + 8));
                                                                uint64_t t230 = gm_l40;
                                                                {
                                                                    {
                                                                        gm_b16_8 t231 = GM_LD(gm_b16_8, (((uint8_t *)t228) + (uintptr_t)t230 * 16));
                                                                        gm_l41 = t231;
                                                                        {
                                                                            {
                                                                                gm_b16_8 t232 = gm_l41;
                                                                                gm_b16_8 t233 = GM_LD(gm_b16_8, ((uint8_t *)&t232));
                                                                                void * t234 = (void *)((uint8_t *)&F.l36);
                                                                                gm_b16_8 t235 = gm_l37;
                                                                                gm_b16_8 t236 = GM_LD(gm_b16_8, ((uint8_t *)&t235));
                                                                                gm_f_specialize_si0k4v5_sso7d0d((void *)&gm_l66, (void *)NULL, cx, NULL, t233, t234, t236);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                uint8_t t237 = (uint8_t)((((uint8_t *)&gm_l66))[16] != 0);
                                                                                if (!t237) {
                                                                                    goto gm_lb53;
                                                                                }
                                                                                gm_b16_8 t238 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l66));
                                                                                gm_l42 = t238;
                                                                                void * t239 = (void *)((uint8_t *)&F.l38);
                                                                                gm_b16_8 t240 = gm_l42;
                                                                                gm_b0_1 t241 = gm_f_push_s94euqb_sso7d0d((void *)NULL, cx, NULL, t239, t240);
                                                                                if (gm_unw.kind) {
                                                                                    goto gm_lad;
                                                                                }
                                                                                goto gm_lb52;
                                                                            }
gm_lb53:;
                                                                        }
gm_lb52:;
                                                                        goto gm_lb50;
                                                                    }
gm_lb51:;
                                                                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 398, 21);
                                                                }
gm_lb50:;
                                                            }
gm_lb49:;
                                                            uint64_t t242 = gm_l40;
                                                            uint64_t t243 = (uint64_t)((uint64_t)t242 + (uint64_t)((uint64_t)1ULL));
                                                            gm_l40 = t243;
                                                        }
                                                    }
gm_lb47:;
                                                    {
                                                        gm_b16_8 t244 = gm_l2;
                                                        void * t245 = (void *)((uint8_t *)&F.l36);
                                                        gm_b16_8 t246 = gm_l37;
                                                        gm_b16_8 t247 = GM_LD(gm_b16_8, ((uint8_t *)&t246));
                                                        gm_f_specialize_si0k4v5_sso7d0d((void *)&gm_l67, (void *)NULL, cx, NULL, t244, t245, t247);
                                                        if (gm_unw.kind) {
                                                            goto gm_lad;
                                                        }
                                                    }
                                                    uint8_t t248 = (uint8_t)((((uint8_t *)&gm_l67))[16] != 0);
                                                    if (t248) {
                                                        gm_b16_8 t249 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l67));
                                                        gm_l43 = t249;
                                                    } else {
                                                        memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                                        goto gm_fdone;
                                                    }
                                                    {
                                                        {
                                                            {
                                                                void * t250 = gm_l0;
                                                                gm_b16_8 t251 = GM_LD(gm_b16_8, ((uint8_t *)&F.l38));
                                                                gm_b16_8 t252 = GM_LD(gm_b16_8, ((uint8_t *)&t251));
                                                                gm_b16_8 t253 = gm_l43;
                                                                gm_b16_8 t254 = GM_LD(gm_b16_8, ((uint8_t *)&t253));
                                                                gm_f_useful_ge1iad5_sso7d0d((void *)&gm_l68, (void *)NULL, cx, NULL, t250, t252, t254);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                            }
                                                            uint8_t t255 = (uint8_t)((((uint8_t *)&gm_l68))[16] != 0);
                                                            if (!t255) {
                                                                goto gm_lb55;
                                                            }
                                                            gm_b16_8 t256 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l68));
                                                            gm_l44 = t256;
                                                            {
                                                                gm_t88rcucg1b7uk t257 = gm_l4;
                                                                uint64_t t258 = GM_LD(uint64_t, (((uint8_t *)&gm_l37) + 8));
                                                                gm_b16_8 t259 = gm_l44;
                                                                gm_b16_8 t260 = gm_f_rebuild_90secge_sso7d0d((void *)NULL, cx, NULL, t257, &(*(gm_t3p8vkc54eco6 *)((uint8_t *)&F.l36)), t258, t259);
                                                                if (gm_unw.kind) {
                                                                    goto gm_lad;
                                                                }
                                                                GM_ST(uint8_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 17, 0);
                                                                GM_ST(uint16_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 18, 0);
                                                                GM_ST(uint32_t, (uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out) + 20, 0);
                                                                GM_ST(gm_b16_8, ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out)), t260);
                                                                ((uint8_t *)&(*(gm_th2lqbo77pvsc *)gm_out))[16] = 1;
                                                                goto gm_fdone;
                                                            }
                                                        }
gm_lb55:;
                                                    }
gm_lb54:;
                                                    goto gm_lb45;
                                                }
gm_lb46:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 395, 17);
                                            }
gm_lb45:;
                                        }
gm_lb44:;
                                        uint64_t t261 = gm_l35;
                                        uint64_t t262 = (uint64_t)((uint64_t)t261 + (uint64_t)((uint64_t)1ULL));
                                        gm_l35 = t262;
                                    }
                                }
gm_lb42:;
                                memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                                goto gm_fdone;
                            }
gm_lb35:;
                        }
gm_lb34:;
                    }
                    {
                        gm_trqfvmjtt4sij t263;
                        gm_f_list_furncbs_sso7d0d((void *)&t263, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l45 = t263;
                        gm_b16_8 t264 = gm_l1;
                        gm_l46 = t264;
                        gm_l47 = ((uint64_t)0ULL);
                        {
                            for (;;) {
                                uint64_t t265 = gm_l47;
                                uint64_t t266 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                uint8_t t267 = (t265 < t266);
                                if (!t267) {
                                    goto gm_lb56;
                                }
                                {
                                    void * t268 = GM_LD(void *, ((uint8_t *)&gm_l46));
                                    uint64_t t269 = GM_LD(uint64_t, (((uint8_t *)&gm_l46) + 8));
                                    uint64_t t270 = gm_l47;
                                    {
                                        {
                                            gm_b16_8 t271 = GM_LD(gm_b16_8, (((uint8_t *)t268) + (uintptr_t)t270 * 16));
                                            gm_l48 = t271;
                                            {
                                                {
                                                    uint64_t t272 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                                    uint8_t t273 = (t272 > ((uint64_t)0ULL));
                                                    if (!t273) {
                                                        goto gm_lb62;
                                                    }
                                                    void * t274 = GM_LD(void *, ((uint8_t *)&gm_l48));
                                                    uint64_t t275 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                                    {
                                                        {
                                                            uint8_t t276 = GM_LD(uint8_t, ((((uint8_t *)t274) + (uintptr_t)((uint64_t)0ULL) * 136) + 0));
                                                            uint8_t t277 = (uint8_t)(t276 == ((uint8_t)0ULL));
                                                            if (!t277) {
                                                                goto gm_lb64;
                                                            }
                                                            gm_l69 = ((uint8_t)1);
                                                            goto gm_lb63;
                                                        }
gm_lb64:;
                                                        {
                                                            gm_l69 = ((uint8_t)0);
                                                            goto gm_lb63;
                                                        }
gm_lb65:;
                                                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 408, 34);
                                                    }
gm_lb63:;
                                                    uint8_t t278 = gm_l69;
                                                    if (!t278) {
                                                        goto gm_lb62;
                                                    }
                                                    void * t279 = (void *)((uint8_t *)&F.l45);
                                                    void * t280 = GM_LD(void *, ((uint8_t *)&gm_l48));
                                                    uint64_t t281 = GM_LD(uint64_t, (((uint8_t *)&gm_l48) + 8));
                                                    uint64_t t282 = (uintptr_t)((uint64_t)1ULL);
                                                    uint64_t t283 = (uintptr_t)t281;
                                                    if (t282 > t283 || t283 > (uintptr_t)t281) gm_trap_slice(t282, t283, t281, gm_src8lmgjh8bsvgp, 408, 66);
                                                    uint64_t t284 = ((uintptr_t)t281) - (uintptr_t)((uint64_t)1ULL);
                                                    gm_b16_8 t285;
                                                    GM_ST(void *, (uint8_t *)&t285, (void *)(((uint8_t *)t280 + (uintptr_t)((uint64_t)1ULL) * 136)));
                                                    GM_ST(uintptr_t, (uint8_t *)&t285 + 8, (uintptr_t)(t284));
                                                    gm_b0_1 t286 = gm_f_push_s94euqb_sso7d0d((void *)NULL, cx, NULL, t279, t285);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb61;
                                                }
gm_lb62:;
                                            }
gm_lb61:;
                                            goto gm_lb59;
                                        }
gm_lb60:;
                                        gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 407, 13);
                                    }
gm_lb59:;
                                }
gm_lb58:;
                                uint64_t t287 = gm_l47;
                                uint64_t t288 = (uint64_t)((uint64_t)t287 + (uint64_t)((uint64_t)1ULL));
                                gm_l47 = t288;
                            }
                        }
gm_lb56:;
                        void * t289 = gm_l0;
                        gm_b16_8 t290 = GM_LD(gm_b16_8, ((uint8_t *)&F.l45));
                        gm_b16_8 t291 = GM_LD(gm_b16_8, ((uint8_t *)&t290));
                        void * t292 = GM_LD(void *, ((uint8_t *)&gm_l2));
                        uint64_t t293 = GM_LD(uint64_t, (((uint8_t *)&gm_l2) + 8));
                        uint64_t t294 = (uintptr_t)((uint64_t)1ULL);
                        uint64_t t295 = (uintptr_t)t293;
                        if (t294 > t295 || t295 > (uintptr_t)t293) gm_trap_slice(t294, t295, t293, gm_src8lmgjh8bsvgp, 410, 43);
                        uint64_t t296 = ((uintptr_t)t293) - (uintptr_t)((uint64_t)1ULL);
                        gm_b16_8 t297;
                        GM_ST(void *, (uint8_t *)&t297, (void *)(((uint8_t *)t292 + (uintptr_t)((uint64_t)1ULL) * 136)));
                        GM_ST(uintptr_t, (uint8_t *)&t297 + 8, (uintptr_t)(t296));
                        gm_f_useful_ge1iad5_sso7d0d((void *)&gm_l70, (void *)NULL, cx, NULL, t289, t291, t297);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        uint8_t t298 = (uint8_t)((((uint8_t *)&gm_l70))[16] != 0);
                        if (t298) {
                            gm_b16_8 t299 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l70));
                            gm_l49 = t299;
                        } else {
                            memset(&(*(gm_th2lqbo77pvsc *)gm_out), 0, sizeof (*(gm_th2lqbo77pvsc *)gm_out));
                            goto gm_fdone;
                        }
                    }
                    {
                        gm_t88rcucg1b7uk t300 = gm_l4;
                        memset(&F.l50, 0, sizeof F.l50);
                        GM_ST(uint8_t, ((uint8_t *)&F.l50 + 0), ((uint8_t)0ULL));
                        GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&F.l50 + 8), t300);
                        {
                            {
                                uint8_t t301 = (uint8_t)((((uint8_t *)&gm_l31))[16] != 0);
                                if (!t301) {
                                    goto gm_lb67;
                                }
                                gm_b16_8 t302 = GM_LD(gm_b16_8, ((uint8_t *)&gm_l31));
                                gm_l51 = t302;
                                uint8_t t303 = (uint8_t)((((uint8_t *)&gm_l32))[8] != 0);
                                if (!t303) {
                                    goto gm_lb67;
                                }
                                uint64_t t304 = GM_LD(uint64_t, ((uint8_t *)&gm_l32));
                                gm_l52 = t304;
                                {
                                    void * t305 = GM_LD(void *, ((uint8_t *)&gm_l51));
                                    uint64_t t306 = GM_LD(uint64_t, (((uint8_t *)&gm_l51) + 8));
                                    uint64_t t307 = gm_l52;
                                    if ((uintptr_t)t307 >= (uintptr_t)(t306)) gm_trap_index((uintptr_t)t307, t306, gm_src8lmgjh8bsvgp, 414, 22);
                                    memmove(((uint8_t *)&F.l53), (((uint8_t *)t305) + (uintptr_t)t307 * 104), 104);
                                }
                                {
                                    gm_trqfvmjtt4sij t308;
                                    gm_f_list_99597qp_sso7d0d((void *)&t308, (void *)NULL, cx, NULL);
                                    if (gm_unw.kind) {
                                        goto gm_lad;
                                    }
                                    F.l54 = t308;
                                }
                                void * t309 = gm_l0;
                                gm_t88rcucg1b7uk t310 = gm_l4;
                                void * t311 = (void *)((uint8_t *)&F.l53);
                                gm_b16_8 t312 = gm_f_sub_types_o2rpif3_sso7d0d((void *)NULL, cx, NULL, t309, t310, t311);
                                if (gm_unw.kind) {
                                    goto gm_lad;
                                }
                                gm_l55 = t312;
                                gm_l56 = ((uint64_t)0ULL);
                                {
                                    for (;;) {
                                        uint64_t t313 = gm_l56;
                                        uint64_t t314 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                        uint8_t t315 = (t313 < t314);
                                        if (!t315) {
                                            goto gm_lb68;
                                        }
                                        {
                                            void * t316 = GM_LD(void *, ((uint8_t *)&gm_l55));
                                            uint64_t t317 = GM_LD(uint64_t, (((uint8_t *)&gm_l55) + 8));
                                            uint64_t t318 = gm_l56;
                                            {
                                                {
                                                    gm_t88rcucg1b7uk t319 = GM_LD(gm_t88rcucg1b7uk, (((uint8_t *)t316) + (uintptr_t)t318 * 4));
                                                    gm_l57 = t319;
                                                    void * t320 = (void *)((uint8_t *)&F.l54);
                                                    gm_t88rcucg1b7uk t321 = gm_l57;
                                                    gm_t6lbkknhq90g4 t322;
                                                    memset(&t322, 0, sizeof t322);
                                                    GM_ST(uint8_t, ((uint8_t *)&t322 + 0), ((uint8_t)0ULL));
                                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t322 + 8), t321);
                                                    gm_b0_1 t323 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t320, &t322);
                                                    if (gm_unw.kind) {
                                                        goto gm_lad;
                                                    }
                                                    goto gm_lb71;
                                                }
gm_lb72:;
                                                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 416, 17);
                                            }
gm_lb71:;
                                        }
gm_lb70:;
                                        uint64_t t324 = gm_l56;
                                        uint64_t t325 = (uint64_t)((uint64_t)t324 + (uint64_t)((uint64_t)1ULL));
                                        gm_l56 = t325;
                                    }
                                }
gm_lb68:;
                                {
                                    gm_t88rcucg1b7uk t326 = gm_l4;
                                    gm_b16_8 t327 = GM_LD(gm_b16_8, ((uint8_t *)&F.l54));
                                    gm_t3p8vkc54eco6 t328 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)&F.l53));
                                    gm_tatdvffhigav5 t329;
                                    GM_ST(uint32_t, (uint8_t *)&t329 + 4, 0);
                                    GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t329 + 0), t326);
                                    GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t329 + 8), t328);
                                    GM_ST(gm_b16_8, ((uint8_t *)&t329 + 112), t327);
                                    GM_ST(uint8_t, (uint8_t *)&F.l50 + 1, 0);
                                    GM_ST(uint16_t, (uint8_t *)&F.l50 + 2, 0);
                                    GM_ST(uint32_t, (uint8_t *)&F.l50 + 4, 0);
                                    GM_ST(uint8_t, ((uint8_t *)&F.l50 + 0), ((uint8_t)1ULL));
                                    GM_ST(gm_tatdvffhigav5, ((uint8_t *)&F.l50 + 8), t329);
                                }
                                goto gm_lb66;
                            }
gm_lb67:;
                        }
gm_lb66:;
                        gm_trqfvmjtt4sij t330;
                        gm_f_list_99597qp_sso7d0d((void *)&t330, (void *)NULL, cx, NULL);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        F.l58 = t330;
                        void * t331 = (void *)((uint8_t *)&F.l58);
                        gm_b0_1 t332 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t331, &(*(gm_t6lbkknhq90g4 *)((uint8_t *)&F.l50)));
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                        void * t333 = (void *)((uint8_t *)&F.l58);
                        gm_b16_8 t334 = gm_l49;
                        gm_b16_8 t335 = GM_LD(gm_b16_8, ((uint8_t *)&t334));
                        gm_b0_1 t336 = gm_f_extend_eht4gub_sso7d0d((void *)NULL, cx, NULL, t333, t335);
                        if (gm_unw.kind) {
                            goto gm_lad;
                        }
                    }
                    {
                        gm_b16_8 t337 = GM_LD(gm_b16_8, ((uint8_t *)&F.l58));
                        GM_ST(uint8_t, (uint8_t *)&gm_l59 + 17, 0);
                        GM_ST(uint16_t, (uint8_t *)&gm_l59 + 18, 0);
                        GM_ST(uint32_t, (uint8_t *)&gm_l59 + 20, 0);
                        GM_ST(gm_b16_8, ((uint8_t *)&gm_l59), t337);
                        ((uint8_t *)&gm_l59)[16] = 1;
                        goto gm_lb6;
                    }
                }
gm_lb31:;
            }
            {
                gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 363, 5);
            }
        }
gm_lb6:;
    }
    {
        memmove(gm_out, ((uint8_t *)&gm_l59), 24);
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_wrap_each_2nbqohg(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_b16_8 a2, void * a3) {
    struct gm_fr_wrap_each_2nbqohg F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_b16_8 gm_l2; /* ds */
    void * gm_l3; /* out */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 569u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_b16_8 t7 = gm_l2;
    gm_l4 = t7;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l5;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t13 = gm_l5;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t11) + (uintptr_t)t13 * 136), 136);
                        }
                        {
                            gm_trqfvmjtt4sij t14;
                            gm_f_list_99597qp((void *)&t14, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l7 = t14;
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l7);
                            gm_b0_1 t16 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t15, &(*(gm_t6lbkknhq90g4 *)((uint8_t *)&F.l6)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t17 = gm_l3;
                            gm_t88rcucg1b7uk t18 = gm_l0;
                            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                            gm_t3p8vkc54eco6 t20 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)&F.l1));
                            gm_tatdvffhigav5 t21;
                            GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t21 + 0), t18);
                            GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t21 + 8), t20);
                            GM_ST(gm_b16_8, ((uint8_t *)&t21 + 112), t19);
                            gm_t6lbkknhq90g4 t22;
                            GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t22 + 8), t21);
                            gm_b0_1 t23 = gm_f_push_h9qsb4d((void *)NULL, cx, NULL, t17, &t22);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 204, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l5;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t25;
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
inline __attribute__((aligned(4))) gm_b0_1 gm_f_wrap_each_2nbqohg_sso7d0d(void *env, gm_node *cx, gm_node *inst, gm_t88rcucg1b7uk a0, const void * a1, gm_b16_8 a2, void * a3) {
    struct gm_fr_wrap_each_2nbqohg F;
    gm_t88rcucg1b7uk gm_l0; /* ty */
    gm_b16_8 gm_l2; /* ds */
    void * gm_l3; /* out */
    gm_b16_8 gm_l4; /* <tmp> */
    uint64_t gm_l5; /* <tmp> */
    GM_STACK_CHECK(&F, 569u);
    F.h.up = (gm_frame *)env;
    F.h.clause_lit = 0 && env != NULL;
    (void)inst;
    gm_l0 = a0;
    memcpy(&F.l1, a1, sizeof F.l1);
    gm_l2 = a2;
    gm_l3 = a3;
    gm_b16_8 t7 = gm_l2;
    gm_l4 = t7;
    gm_l5 = ((uint64_t)0ULL);
    {
        for (;;) {
            uint64_t t8 = gm_l5;
            uint64_t t9 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
            uint8_t t10 = (t8 < t9);
            if (!t10) {
                goto gm_lb1;
            }
            {
                void * t11 = GM_LD(void *, ((uint8_t *)&gm_l4));
                uint64_t t12 = GM_LD(uint64_t, (((uint8_t *)&gm_l4) + 8));
                uint64_t t13 = gm_l5;
                {
                    {
                        {
                            memmove(((uint8_t *)&F.l6), (((uint8_t *)t11) + (uintptr_t)t13 * 136), 136);
                        }
                        {
                            gm_trqfvmjtt4sij t14;
                            gm_f_list_99597qp_sso7d0d((void *)&t14, (void *)NULL, cx, NULL);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                            F.l7 = t14;
                        }
                        {
                            void * t15 = (void *)((uint8_t *)&F.l7);
                            gm_b0_1 t16 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t15, &(*(gm_t6lbkknhq90g4 *)((uint8_t *)&F.l6)));
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        {
                            void * t17 = gm_l3;
                            gm_t88rcucg1b7uk t18 = gm_l0;
                            gm_b16_8 t19 = GM_LD(gm_b16_8, ((uint8_t *)&F.l7));
                            gm_t3p8vkc54eco6 t20 = GM_LD(gm_t3p8vkc54eco6, ((uint8_t *)&F.l1));
                            gm_tatdvffhigav5 t21;
                            GM_ST(uint32_t, (uint8_t *)&t21 + 4, 0);
                            GM_ST(gm_t88rcucg1b7uk, ((uint8_t *)&t21 + 0), t18);
                            GM_ST(gm_t3p8vkc54eco6, ((uint8_t *)&t21 + 8), t20);
                            GM_ST(gm_b16_8, ((uint8_t *)&t21 + 112), t19);
                            gm_t6lbkknhq90g4 t22;
                            GM_ST(uint8_t, (uint8_t *)&t22 + 1, 0);
                            GM_ST(uint16_t, (uint8_t *)&t22 + 2, 0);
                            GM_ST(uint32_t, (uint8_t *)&t22 + 4, 0);
                            GM_ST(uint8_t, ((uint8_t *)&t22 + 0), ((uint8_t)1ULL));
                            GM_ST(gm_tatdvffhigav5, ((uint8_t *)&t22 + 8), t21);
                            gm_b0_1 t23 = gm_f_push_h9qsb4d_sso7d0d((void *)NULL, cx, NULL, t17, &t22);
                            if (gm_unw.kind) {
                                goto gm_lad;
                            }
                        }
                        goto gm_lb4;
                    }
gm_lb5:;
                    gm_trap("no match arm matched the scrutinee", gm_src8lmgjh8bsvgp, 204, 5);
                }
gm_lb4:;
            }
gm_lb3:;
            uint64_t t24 = gm_l5;
            uint64_t t25 = (uint64_t)((uint64_t)t24 + (uint64_t)((uint64_t)1ULL));
            gm_l5 = t25;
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
