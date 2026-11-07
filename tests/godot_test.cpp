// Compiled, not run (build.sh, with GODOT_CPP): the library inside a
// GDExtension, with a Godot header in between its own. godot-cpp #undefs
// MIN, MAX and CLAMP, so the library's own code must not need them.

#include "base/core.h"

#include <godot_cpp/variant/vector3.hpp>

#include "base/arena.h"
#include "base/str.h"
#include "base/args.h"
#include "base/math.h"
#include "base/rng.h"
#include "os/os.h"
#include "godot/convert.h"

#include "os/linux/os.cpp"

v3 godot_test_round_trip(v3 v);

v3 godot_test_round_trip(v3 v)
{
    v3 result = to_v3(to_vector3(v));

    return result;
}
