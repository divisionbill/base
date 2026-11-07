#ifndef GODOT_CONVERT_H
#define GODOT_CONVERT_H

// Between the library's vectors (base/math.h) and Godot's, for a GDExtension
// whose game code is plain C++: the game keeps v2/v3/v4, and every place it
// talks to Godot converts, explicitly. The conversions mark where game code
// meets Godot; they cost three or four float copies, inlined.
//
// Needs godot-cpp's headers. Godot built with double precision (real_t =
// double) works too: the values are rounded to f32 on the way in.

#include "base/math.h"

#include <godot_cpp/variant/vector2.hpp>
#include <godot_cpp/variant/vector3.hpp>
#include <godot_cpp/variant/vector4.hpp>

inline v2 to_v2(const godot::Vector2 &v)
{
    v2 result = { (f32)v.x, (f32)v.y };

    return result;
}

inline godot::Vector2 to_vector2(v2 v)
{
    godot::Vector2 result((real_t)v.x, (real_t)v.y);

    return result;
}

inline v3 to_v3(const godot::Vector3 &v)
{
    v3 result = { (f32)v.x, (f32)v.y, (f32)v.z };

    return result;
}

inline godot::Vector3 to_vector3(v3 v)
{
    godot::Vector3 result((real_t)v.x, (real_t)v.y, (real_t)v.z);

    return result;
}

inline v4 to_v4(const godot::Vector4 &v)
{
    v4 result = { (f32)v.x, (f32)v.y, (f32)v.z, (f32)v.w };

    return result;
}

inline godot::Vector4 to_vector4(v4 v)
{
    godot::Vector4 result((real_t)v.x, (real_t)v.y, (real_t)v.z, (real_t)v.w);

    return result;
}

#endif
