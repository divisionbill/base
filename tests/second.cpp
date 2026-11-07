// A second translation unit for base_test: the headers included here again
// must not be defined twice when the two link.

#include "base/core.h"
#include "base/arena.h"
#include "base/str.h"
#include "base/args.h"
#include "base/math.h"
#include "base/rng.h"

u64 second_unit_hash(void);

u64 second_unit_hash(void)
{
    u64 result = str_hash(STR("a"));

    return result;
}
