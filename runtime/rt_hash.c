/* ---- checksums with the processor's instructions ------------------------------------------
 *
 * gm_crc32_blocks and gm_sha256_blocks do what lib/std/hash does in Gamma, where the processor
 * the program runs on has instructions for it, which a program built for any processor of its
 * architecture finds out as it runs. Where it has none they say so, and the Gamma code does
 * the work; it is also what compile-time evaluation runs. */

#if !defined(GM_FREESTANDING) && defined(__x86_64__) && defined(__GNUC__)
#include <cpuid.h>
#define GM_HASH_X86 1
#elif !defined(GM_FREESTANDING) && defined(__aarch64__) && defined(__GNUC__) && !defined(__AARCH64EB__)
#define GM_HASH_A64 1
#ifdef __linux__
#include <sys/auxv.h>
#endif
#endif

enum { GM_CPU_KNOWN = 1, GM_CPU_CRC = 2, GM_CPU_SHA256 = 4 };

/* What the processor has, asked once (by each thread that comes first: the answer is the same). */
static int gm_cpu_has(int what) {
    static int known;
    int has = __atomic_load_n(&known, __ATOMIC_RELAXED);
    if (has == 0) {
        has = GM_CPU_KNOWN;
#if defined(GM_HASH_X86)
        unsigned a, b, c, d;
        if (__get_cpuid(1, &a, &b, &c, &d)) {
            /* SSSE3 and SSE4.1 for the shuffles around the instructions. */
            bool sse = (c >> 9 & 1) != 0 && (c >> 19 & 1) != 0;
            if (sse && (c >> 1 & 1) != 0) has |= GM_CPU_CRC;    /* PCLMULQDQ */
            if (sse && __get_cpuid_count(7, 0, &a, &b, &c, &d) && (b >> 29 & 1) != 0) has |= GM_CPU_SHA256;
        }
#elif defined(GM_HASH_A64)
#if defined(__linux__)
        unsigned long hw = getauxval(AT_HWCAP);
        if ((hw >> 7 & 1) != 0) has |= GM_CPU_CRC;
        if ((hw >> 6 & 1) != 0) has |= GM_CPU_SHA256;
#elif defined(__APPLE__)
        has |= GM_CPU_CRC | GM_CPU_SHA256;
#elif defined(_WIN32)
        if (IsProcessorFeaturePresent(31)) has |= GM_CPU_CRC;       /* PF_ARM_V8_CRC32_INSTRUCTIONS_AVAILABLE */
        if (IsProcessorFeaturePresent(30)) has |= GM_CPU_SHA256;    /* PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE */
#endif
#endif
        __atomic_store_n(&known, has, __ATOMIC_RELAXED);
    }
    return has & what;
}

#ifdef GM_HASH_X86
typedef long long gm_v2di __attribute__((vector_size(16)));
typedef int gm_v4si __attribute__((vector_size(16)));
typedef unsigned gm_v4su __attribute__((vector_size(16)));
typedef char gm_v16qi __attribute__((vector_size(16)));

#define GM_CRC_FN static __attribute__((target("pclmul,sse4.1")))
#define GM_SHA_FN static __attribute__((target("sha,sse4.1,ssse3")))

/* x times 2^k for the k of the folding constants, plus the next 16 bytes. */
#define GM_CRC_FOLD(x, k, next) \
    ((gm_v2di)__builtin_ia32_pclmulqdq128(x, k, 0x00) ^ (gm_v2di)__builtin_ia32_pclmulqdq128(x, k, 0x11) ^ (next))

/* Folding by carry-less multiplication: Gopal et al., "Fast CRC Computation for Generic
 * Polynomials Using PCLMULQDQ Instruction" (Intel, 2009), with the constants for this
 * polynomial, bits reflected. */
GM_CRC_FN uint32_t gm_crc32_fold(uint32_t crc, const uint8_t *p, size_t n) {
    const gm_v2di k12 = {0x0154442bd4, 0x01c6e41596}, k34 = {0x01751997d0, 0x00ccaa009e};
    const gm_v2di k5 = {0x0163cd6124, 0}, poly = {0x01db710641, 0x01f7011641}, low = {0xffffffff, 0xffffffff};
    gm_v2di x[4], d[4];
    memcpy(x, p, 64);
    x[0] ^= (gm_v2di){(long long)crc, 0};
    for (p += 64, n -= 64; n >= 64; p += 64, n -= 64) {
        memcpy(d, p, 64);
        for (int i = 0; i < 4; i++) x[i] = GM_CRC_FOLD(x[i], k12, d[i]);
    }
    gm_v2di a = GM_CRC_FOLD(x[0], k34, x[1]);
    a = GM_CRC_FOLD(a, k34, x[2]);
    a = GM_CRC_FOLD(a, k34, x[3]);
    for (; n >= 16; p += 16, n -= 16) {
        memcpy(d, p, 16);
        a = GM_CRC_FOLD(a, k34, d[0]);
    }
    /* 128 bits to 64, then Barrett reduction to 32. */
    a = (gm_v2di)__builtin_ia32_pclmulqdq128(a, k34, 0x10) ^ (gm_v2di){a[1], 0};
    gm_v2di hi = {(long long)((uint64_t)a[0] >> 32 | (uint64_t)a[1] << 32), (long long)((uint64_t)a[1] >> 32)};
    a = (gm_v2di)__builtin_ia32_pclmulqdq128(a & low, k5, 0x00) ^ hi;
    gm_v2di t = (gm_v2di)__builtin_ia32_pclmulqdq128(a & low, poly, 0x10);
    a ^= (gm_v2di)__builtin_ia32_pclmulqdq128(t & low, poly, 0x00);
    return (uint32_t)((uint64_t)a[0] >> 32);
}
#endif

#ifdef GM_HASH_A64
static uint32_t gm_crc32_fold(uint32_t crc, const uint8_t *p, size_t n) {
    for (; n >= 8; p += 8, n -= 8) {
        uint64_t w;
        memcpy(&w, p, 8);
        __asm__(".arch_extension crc\n\tcrc32x %w0, %w0, %x1" : "+r"(crc) : "r"(w));
    }
    return crc;
}
#endif

/* The CRC-32 state (std/hash/crc32) after the n bytes at p, a multiple of 16 and at least 64,
 * or -1 if the processor has no instructions for it. */
GM_API int64_t gm_crc32_blocks(uint32_t crc, const uint8_t *p, size_t n) {
#if defined(GM_HASH_X86) || defined(GM_HASH_A64)
    if (n >= 64 && gm_cpu_has(GM_CPU_CRC)) return (int64_t)gm_crc32_fold(crc, p, n);
#endif
    (void)crc; (void)p; (void)n;
    return -1;
}

#if defined(GM_HASH_X86) || defined(GM_HASH_A64)
static const uint32_t gm_sha256_k[64] __attribute__((aligned(16))) = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
#endif

#ifdef GM_HASH_X86
GM_SHA_FN void gm_sha256_rounds(uint32_t *h, const uint8_t *p, size_t n) {
    const gm_v16qi swap = {3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12};
    /* The instructions take the state as (f, e, b, a) and (h, g, d, c), lowest lane first. */
    gm_v4su abef = {h[5], h[4], h[1], h[0]}, cdgh = {h[7], h[6], h[3], h[2]};
    for (; n >= 64; p += 64, n -= 64) {
        gm_v4su abef0 = abef, cdgh0 = cdgh, w[4];
        memcpy(w, p, 64);
        /* Unrolled, `w` stays in registers. */
#pragma GCC unroll 16
        for (int i = 0; i < 16; i++) {
            gm_v4su *x = &w[i & 3];
            if (i < 4) {
                *x = (gm_v4su)__builtin_ia32_pshufb128((gm_v16qi)*x, swap);
            } else {
                gm_v4su y = w[(i + 2) & 3], z = w[(i + 3) & 3];
                gm_v4su m = (gm_v4su)__builtin_ia32_sha256msg1((gm_v4si)*x, (gm_v4si)w[(i + 1) & 3]);
                m += (gm_v4su){y[1], y[2], y[3], z[0]};
                *x = (gm_v4su)__builtin_ia32_sha256msg2((gm_v4si)m, (gm_v4si)z);
            }
            gm_v4su k;
            memcpy(&k, &gm_sha256_k[4 * i], 16);
            k += *x;
            cdgh = (gm_v4su)__builtin_ia32_sha256rnds2((gm_v4si)cdgh, (gm_v4si)abef, (gm_v4si)k);
            k = (gm_v4su){k[2], k[3], k[2], k[3]};
            abef = (gm_v4su)__builtin_ia32_sha256rnds2((gm_v4si)abef, (gm_v4si)cdgh, (gm_v4si)k);
        }
        abef += abef0;
        cdgh += cdgh0;
    }
    h[0] = abef[3]; h[1] = abef[2]; h[4] = abef[1]; h[5] = abef[0];
    h[2] = cdgh[3]; h[3] = cdgh[2]; h[6] = cdgh[1]; h[7] = cdgh[0];
}
#endif

#ifdef GM_HASH_A64
typedef unsigned gm_v4su __attribute__((vector_size(16)));

static void gm_sha256_rounds(uint32_t *h, const uint8_t *p, size_t n) {
    gm_v4su abcd, efgh;
    memcpy(&abcd, h, 16);
    memcpy(&efgh, h + 4, 16);
    for (; n >= 64; p += 64, n -= 64) {
        gm_v4su abcd0 = abcd, efgh0 = efgh, w[4];
        memcpy(w, p, 64);
        /* Unrolled, `w` stays in registers. */
#pragma GCC unroll 16
        for (int i = 0; i < 16; i++) {
            gm_v4su *x = &w[i & 3];
            if (i < 4) {
                __asm__("rev32 %0.16b, %0.16b" : "+w"(*x));
            } else {
                __asm__(".arch_extension sha2\n\tsha256su0 %0.4s, %1.4s\n\tsha256su1 %0.4s, %2.4s, %3.4s"
                        : "+&w"(*x) : "w"(w[(i + 1) & 3]), "w"(w[(i + 2) & 3]), "w"(w[(i + 3) & 3]));
            }
            gm_v4su k, was = abcd;
            memcpy(&k, &gm_sha256_k[4 * i], 16);
            k += *x;
            __asm__(".arch_extension sha2\n\tsha256h %q0, %q1, %2.4s\n\tsha256h2 %q1, %q3, %2.4s"
                    : "+&w"(abcd), "+&w"(efgh) : "w"(k), "w"(was));
        }
        abcd += abcd0;
        efgh += efgh0;
    }
    memcpy(h, &abcd, 16);
    memcpy(h + 4, &efgh, 16);
}
#endif

/* Mixes the n bytes at p, a multiple of 64, into the SHA-256 state (std/hash/sha256) in the 32
 * bytes at `state`, and returns 0; or returns -1 if the processor has no instructions for it. */
GM_API int64_t gm_sha256_blocks(uint8_t *state, size_t len, const uint8_t *p, size_t n) {
#if defined(GM_HASH_X86) || defined(GM_HASH_A64)
    if (len == 32 && gm_cpu_has(GM_CPU_SHA256)) {
        uint32_t h[8];
        memcpy(h, state, 32);
        gm_sha256_rounds(h, p, n);
        memcpy(state, h, 32);
        return 0;
    }
#endif
    (void)state; (void)len; (void)p; (void)n;
    return -1;
}
