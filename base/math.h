#ifndef BASE_MATH_H
#define BASE_MATH_H

// Math: scalar helpers and small vectors (v2, v3, v4) with operators. No
// engine in here: a game's simulation, a mod and a tool share it, and a
// Godot project converts at its edge with godot/convert.h.
//
// Two exceptions to the style, for math only: the vector types are
// lowercase like u32 (v3, not V3 or Vec3), and functions are overloads
// without a prefix (dot, length, lerp), the same name for every vector type.
// Scalar versions end in f (lerpf, clampf), the way <math.h> names its own:
// C++20 already has a global lerp(float, float, float).
//
// Determinism: + - * / and sqrtf give the same bits on every platform the
// library builds for, with the flags in CLAUDE.md: -ffp-contract=off
// everywhere (no fused multiply-adds), -msse2 -mfpmath=sse on 32-bit Windows
// (not the x87 unit), never -ffast-math. tests/base_test.cpp checks it.
// sinf, cosf, expf and the like come from the C library and may differ
// between Linux and Windows in the last bit: keep them out of anything that
// must replay identically across platforms (damp and lerp_angle use them).

#include "base/core.h"

#include <math.h>

#define PI32  3.14159265358979323846f
#define TAU32 6.28318530717958647692f

// ---- scalars ----------------------------------------------------------------

inline f32 lerpf(f32 a, f32 b, f32 t)
{
    f32 result = a + (b - a) * t;

    return result;
}

inline f32 clampf(f32 x, f32 low, f32 high)
{
    f32 result = x < low ? low : (x > high ? high : x);

    return result;
}

inline f32 minf(f32 a, f32 b)
{
    f32 result = a < b ? a : b;

    return result;
}

inline f32 maxf(f32 a, f32 b)
{
    f32 result = a > b ? a : b;

    return result;
}

inline f32 deg_to_rad(f32 degrees)
{
    f32 result = degrees * (PI32 / 180.0f);

    return result;
}

inline f32 rad_to_deg(f32 radians)
{
    f32 result = radians * (180.0f / PI32);

    return result;
}

// How far to move toward a target this frame, so the approach looks the same
// at any frame rate: x = lerpf(x, target, damp(rate, dt)). `rate` is how
// fast (per second): the gap shrinks by e every 1/rate seconds.
inline f32 damp(f32 rate, f32 dt)
{
    f32 result = 1.0f - expf(-rate * dt);

    return result;
}

// From one angle toward another (radians), the short way around.
inline f32 lerp_angle(f32 from, f32 to, f32 t)
{
    f32 difference = fmodf(to - from, TAU32);
    f32 shortest = fmodf(2.0f * difference, TAU32) - difference;
    f32 result = from + shortest * t;

    return result;
}

// ---- vectors ----------------------------------------------------------------

struct v2
{
    f32 x, y;
};

struct v3
{
    f32 x, y, z;
};

struct v4
{
    f32 x, y, z, w;
};

inline v2 V2(f32 x, f32 y)
{
    v2 result = { x, y };

    return result;
}

inline v3 V3(f32 x, f32 y, f32 z)
{
    v3 result = { x, y, z };

    return result;
}

inline v4 V4(f32 x, f32 y, f32 z, f32 w)
{
    v4 result = { x, y, z, w };

    return result;
}

// Operators: + and - between vectors, * and / by a scalar. A vector times a
// vector has more than one meaning (dot, cross, per component), so it is
// always spelled out.

// clang-format off
inline v2 operator+(v2 a, v2 b) { return { a.x + b.x, a.y + b.y }; }
inline v2 operator-(v2 a, v2 b) { return { a.x - b.x, a.y - b.y }; }
inline v2 operator-(v2 a)       { return { -a.x, -a.y }; }
inline v2 operator*(v2 a, f32 s) { return { a.x * s, a.y * s }; }
inline v2 operator*(f32 s, v2 a) { return { a.x * s, a.y * s }; }
inline v2 operator/(v2 a, f32 s) { return { a.x / s, a.y / s }; }

inline v3 operator+(v3 a, v3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline v3 operator-(v3 a, v3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline v3 operator-(v3 a)       { return { -a.x, -a.y, -a.z }; }
inline v3 operator*(v3 a, f32 s) { return { a.x * s, a.y * s, a.z * s }; }
inline v3 operator*(f32 s, v3 a) { return { a.x * s, a.y * s, a.z * s }; }
inline v3 operator/(v3 a, f32 s) { return { a.x / s, a.y / s, a.z / s }; }

inline v4 operator+(v4 a, v4 b) { return { a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w }; }
inline v4 operator-(v4 a, v4 b) { return { a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w }; }
inline v4 operator-(v4 a)       { return { -a.x, -a.y, -a.z, -a.w }; }
inline v4 operator*(v4 a, f32 s) { return { a.x * s, a.y * s, a.z * s, a.w * s }; }
inline v4 operator*(f32 s, v4 a) { return { a.x * s, a.y * s, a.z * s, a.w * s }; }
inline v4 operator/(v4 a, f32 s) { return { a.x / s, a.y / s, a.z / s, a.w / s }; }

inline v2 &operator+=(v2 &a, v2 b)  { a = a + b; return a; }
inline v2 &operator-=(v2 &a, v2 b)  { a = a - b; return a; }
inline v2 &operator*=(v2 &a, f32 s) { a = a * s; return a; }
inline v2 &operator/=(v2 &a, f32 s) { a = a / s; return a; }
inline v3 &operator+=(v3 &a, v3 b)  { a = a + b; return a; }
inline v3 &operator-=(v3 &a, v3 b)  { a = a - b; return a; }
inline v3 &operator*=(v3 &a, f32 s) { a = a * s; return a; }
inline v3 &operator/=(v3 &a, f32 s) { a = a / s; return a; }
inline v4 &operator+=(v4 &a, v4 b)  { a = a + b; return a; }
inline v4 &operator-=(v4 &a, v4 b)  { a = a - b; return a; }
inline v4 &operator*=(v4 &a, f32 s) { a = a * s; return a; }
inline v4 &operator/=(v4 &a, f32 s) { a = a / s; return a; }

inline f32 dot(v2 a, v2 b) { return a.x * b.x + a.y * b.y; }
inline f32 dot(v3 a, v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline f32 dot(v4 a, v4 b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
// clang-format on

inline v3 cross(v3 a, v3 b)
{
    v3 result = { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };

    return result;
}

// Per type: the squared length (no square root, for comparing), the length,
// the distance between two points, and a blend from a to b.

// clang-format off
inline f32 length_squared(v2 a) { return dot(a, a); }
inline f32 length_squared(v3 a) { return dot(a, a); }
inline f32 length_squared(v4 a) { return dot(a, a); }
inline f32 length(v2 a) { return sqrtf(dot(a, a)); }
inline f32 length(v3 a) { return sqrtf(dot(a, a)); }
inline f32 length(v4 a) { return sqrtf(dot(a, a)); }
inline f32 distance(v2 a, v2 b) { return length(b - a); }
inline f32 distance(v3 a, v3 b) { return length(b - a); }
inline f32 distance(v4 a, v4 b) { return length(b - a); }
inline v2 lerp(v2 a, v2 b, f32 t) { return a + (b - a) * t; }
inline v3 lerp(v3 a, v3 b, f32 t) { return a + (b - a) * t; }
inline v4 lerp(v4 a, v4 b, f32 t) { return a + (b - a) * t; }
// clang-format on

// The same direction with length 1, or `fallback` when there is no
// direction to keep: a zero vector has none, and dividing by its length
// would make NaNs.
template <typename T>
inline T math_normalize_or(T a, T fallback)
{
    f32 size = length(a);
    T   result = size > 1e-6f ? a * (1.0f / size) : fallback;

    return result;
}

// The same vector, no longer than `max_length`.
template <typename T>
inline T math_limit_length(T a, f32 max_length)
{
    f32 size = length(a);
    T   result = size > max_length ? a * (max_length / size) : a;

    return result;
}

// clang-format off
inline v2 normalize_or(v2 a, v2 fallback) { return math_normalize_or(a, fallback); }
inline v3 normalize_or(v3 a, v3 fallback) { return math_normalize_or(a, fallback); }
inline v4 normalize_or(v4 a, v4 fallback) { return math_normalize_or(a, fallback); }
inline v2 limit_length(v2 a, f32 max_length) { return math_limit_length(a, max_length); }
inline v3 limit_length(v3 a, f32 max_length) { return math_limit_length(a, max_length); }
inline v4 limit_length(v4 a, f32 max_length) { return math_limit_length(a, max_length); }
// clang-format on

#endif
