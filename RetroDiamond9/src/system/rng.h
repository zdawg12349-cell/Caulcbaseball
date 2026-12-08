// RETRO DIAMOND 9 - rng.h : small deterministic PRNG (xorshift32)
#ifndef RD9_RNG_H
#define RD9_RNG_H

#include <stdint.h>

struct Rng {
    uint32_t s;
};

static inline void rng_seed(Rng *r, uint32_t seed) { r->s = seed ? seed : 0x9E3779B9u; }
static inline uint32_t rng_next(Rng *r) {
    uint32_t x = r->s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    r->s = x;
    return x;
}
static inline uint32_t rng_range(Rng *r, uint32_t n) { return n ? (rng_next(r) >> 8) % n : 0; }
static inline float rng_float(Rng *r) { return (float)(rng_next(r) >> 8) * (1.0f / 16777216.0f); }
static inline float rng_signed(Rng *r) { return rng_float(r) * 2.0f - 1.0f; }
// approx. normal distribution (sum of 4 uniforms), sigma ~ 1
static inline float rng_gauss(Rng *r) {
    float s = rng_float(r) + rng_float(r) + rng_float(r) + rng_float(r);
    return (s - 2.0f) * 1.7320508f;
}

#endif
