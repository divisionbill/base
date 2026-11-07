// Compiled, not run (build.sh, with GODOT_CPP): the library inside a
// GDExtension, with a Godot header in between its own. godot-cpp #undefs
// MIN, MAX and CLAMP, so the library's own code must not need them; and
// Godot projects say `using namespace godot;`, so no library name may be one
// of Godot's (godot::Array is why FixedArray is not called Array).

#include "base/core.h"

#include <godot_cpp/variant/vector3.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/templates/vector.hpp>
#include <godot_cpp/templates/list.hpp>
#include <godot_cpp/templates/hash_map.hpp>
#include <godot_cpp/classes/node3d.hpp>

#include "base/arena.h"
#include "base/str.h"
#include "base/args.h"
#include "base/math.h"
#include "base/rng.h"
#include "os/os.h"
#include "godot/convert.h"

#include "os/linux/os.cpp"

using namespace godot;

v3   godot_test_round_trip(v3 v);
void godot_test_names(void);

// Every library type, named plainly with Godot's names in scope.
void godot_test_names(void)
{
    static u8       memory[256];
    Arena           arena = arena_make(memory, sizeof(memory));
    ArenaMark       mark = arena_mark(&arena);
    FixedArray<u32> numbers = array_make<u32>(&arena, 4);
    Str             text = STR("x");
    Rng             rng = rng_make(1);
    v2              a = V2(1, 2);
    v3              b = V3(1, 2, 3);
    v4              c = V4(1, 2, 3, 4);
    Array           godot_array; // still Godot's
    array_push(&numbers, rng_u32(&rng));
    UNUSED(text);
    UNUSED(a);
    UNUSED(b);
    UNUSED(c);
    UNUSED(godot_array);
    arena_restore(mark);
}

v3 godot_test_round_trip(v3 v)
{
    v3 result = to_v3(to_vector3(v));

    return result;
}
