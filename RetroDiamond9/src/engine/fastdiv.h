// RETRO DIAMOND 9 - fastdiv.h
// Exact 64-bit division for the renderer's hot paths.
//
// The ARM926EJ-S has no divide instruction. GCC turns every int64_t division
// into a call to libgcc's generic __aeabi_ldivmod/__udivmoddi4, which costs
// several hundred instructions. The renderer divides a 64-bit numerator by a
// divisor that fits in 31 bits, and the quotient usually fits in 31 bits too
// (edge slopes, plane gradients, clip parameters, shadow spans). rd9_div64()
// handles that case with a CLZ-normalized shift-subtract loop over the
// significant quotient bits only, and falls back to the C division for
// everything else.
//
// The result is IDENTICAL to num / den for every input (truncation toward zero,
// same sign rules), so switching to it changes no pixel; tests/renderer_tests.cpp
// checks this against the C operator. Like num / den, den must not be 0.
#ifndef RD9_FASTDIV_H
#define RD9_FASTDIV_H

#include <stdint.h>

static inline int64_t rd9_div64(int64_t num, int64_t den) {
    bool neg = false;
    uint64_t d64, n;
    if (den < 0) {
        d64 = 0 - (uint64_t)den;
        neg = true;
    } else {
        d64 = (uint64_t)den;
    }
    if (d64 == 0 || d64 > 0x7FFFFFFFu) return num / den;
    if (num < 0) {
        n = 0 - (uint64_t)num;
        neg = !neg;
    } else {
        n = (uint64_t)num;
    }
    const uint32_t d = (uint32_t)d64;
    const uint32_t nh = (uint32_t)(n >> 32);
    uint32_t q;
    if (nh == 0) {
        q = (uint32_t)n / d;   // 32-bit division (libgcc's fast ARM routine)
    } else {
        const int nb = 64 - __builtin_clz(nh);   // significant bits of n (33..64)
        const int db = 32 - __builtin_clz(d);    // significant bits of d (1..31)
        const int k = nb - db + 1;               // the quotient is below 2^k
        if (k > 31) return num / den;            // quotient may not fit: general path
        // k >= 3 here. rem starts with the top db-1 bits of n (always < d); the
        // other k bits are fed in MSB first, producing one quotient bit each.
        uint32_t rem = (uint32_t)(n >> k);
        uint64_t t = n << (64 - k);
        q = 0;
#if defined(__arm__) && !defined(__thumb__)
        // ARM: 8 instructions per quotient bit. The carry flag moves the top bit
        // of t into rem, then the compare's result into q.
        uint32_t tl = (uint32_t)t, th = (uint32_t)(t >> 32);
        int cnt = k;
        __asm__("1:\n\t"
                "adds  %[tl], %[tl], %[tl]\n\t"
                "adcs  %[th], %[th], %[th]\n\t"
                "adc   %[rem], %[rem], %[rem]\n\t"
                "cmp   %[rem], %[d]\n\t"
                "subcs %[rem], %[rem], %[d]\n\t"
                "adc   %[q], %[q], %[q]\n\t"
                "subs  %[cnt], %[cnt], #1\n\t"
                "bne   1b"
                : [rem] "+r"(rem), [tl] "+r"(tl), [th] "+r"(th), [q] "+r"(q), [cnt] "+r"(cnt)
                : [d] "r"(d)
                : "cc");
#else
        for (int i = 0; i < k; i++) {
            rem = (rem << 1) | (uint32_t)(t >> 63);   // < 2d <= 2^32 - 2: no overflow
            t <<= 1;
            q <<= 1;
            if (rem >= d) {
                rem -= d;
                q |= 1;
            }
        }
#endif
    }
    return neg ? -(int64_t)q : (int64_t)q;
}

// ---- floor(2^46 / z) for the perspective projection ----------------------------
// Called for every projected vertex. A 256-entry reciprocal table (built at
// compile time) and two Newton steps give 1/z to about 30 bits; a final
// multiply-and-compare correction makes the result exact, so this returns exactly
// (1LL << 46) / z. Requires 2^16 <= z < 2^31 (z >= 1 ft, the near plane).
struct Rd9RecipTable {
    uint32_t t[256];
};
constexpr Rd9RecipTable rd9_make_recip_table() {
    Rd9RecipTable r{};
    // entry i: 1/d in Q30 for the middle of d = [0.5 + i/512, 0.5 + (i+1)/512)
    for (int i = 0; i < 256; i++) r.t[i] = (uint32_t)((1ULL << 40) / (uint64_t)(513 + 2 * i));
    return r;
}
inline constexpr Rd9RecipTable kRd9RecipTable = rd9_make_recip_table();

static inline int64_t rd9_recip46(int32_t z) {
    const uint32_t uz = (uint32_t)z;
    const int s = __builtin_clz(uz);   // 1..15 for the allowed range
    const uint32_t zn = uz << s;       // d = zn / 2^32 in [0.5, 1)
    uint32_t x = kRd9RecipTable.t[(zn >> 23) & 255];
    for (int i = 0; i < 2; i++) {      // x' = x (2 - d x), Q30
        const uint32_t dx = (uint32_t)(((uint64_t)zn * x) >> 32);
        x = (uint32_t)(((uint64_t)x * ((1u << 31) - dx)) >> 30);
    }
    // 2^46 / z = 2^(14 + s) / d = x * 2^(s - 16)
    int64_t r = (int64_t)(x >> (16 - s));
    int64_t rem = (1LL << 46) - r * (int64_t)uz;
    while (rem < 0) { r--; rem += uz; }
    while (rem >= (int64_t)uz) { r++; rem -= uz; }
    return r;
}

#endif
