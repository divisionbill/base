#ifndef BASE_RNG_H
#define BASE_RNG_H

// Rng: a deterministic random number generator (PCG32). The same seed gives
// the same numbers on every platform and every run: procedural content,
// replays and simulations that must play out the same. Not for keys or
// anything secret: that is os_random().
//
// The seeding is iso's, kept as it was so content generated from a seed
// before the library came out the same after.

#include "base/core.h"

struct Rng
{
    u64 state;
};

inline Rng rng_make(u64 seed)
{
    Rng result = { seed * 6364136223846793005ull + 1442695040888963407ull };

    return result;
}

inline u32 rng_u32(Rng *rng)
{
    u64 old = rng->state;
    rng->state = old * 6364136223846793005ull + 1442695040888963407ull;
    u32 xorshifted = (u32)(((old >> 18u) ^ old) >> 27u);
    u32 rotation = (u32)(old >> 59u);
    u32 result = (xorshifted >> rotation) | (xorshifted << ((0u - rotation) & 31u));

    return result;
}

// [0, 1), in steps of 2^-24: every value a float holds exactly.
inline f32 rng_f32(Rng *rng)
{
    f32 result = (f32)(rng_u32(rng) >> 8) * (1.0f / 16777216.0f);

    return result;
}

// [low, high).
inline f32 rng_range(Rng *rng, f32 low, f32 high)
{
    f32 result = low + (high - low) * rng_f32(rng);

    return result;
}

// [0, count), every value equally likely (a plain % favors the low ones).
// count must not be 0.
inline u32 rng_below(Rng *rng, u32 count)
{
    ASSERT(count > 0);
    u32 threshold = (0u - count) % count; // 2^32 % count: the uneven tail to skip
    u32 value = rng_u32(rng);
    while (value < threshold)
        value = rng_u32(rng);
    u32 result = value % count;

    return result;
}

#endif
