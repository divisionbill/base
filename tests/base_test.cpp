// Tests of base/: a program that returns 0 when every check holds. Built
// with tests/second.cpp, a second translation unit that includes the same
// headers: a library used outside unity builds must link with itself.

#include "base/core.h"
#include "base/arena.h"
#include "base/str.h"
#include "base/args.h"
#include "base/math.h"
#include "base/rng.h"

#include "tests/test.h"

// What test_math's float sequence hashes to, the same on every target.
#define MATH_TEST_BITS 0xb33deeb3e229f3feull

u64 second_unit_hash(void); // tests/second.cpp

static void test_core(void)
{
    CHECK(sizeof(u8) == 1 && sizeof(u16) == 2 && sizeof(u32) == 4 && sizeof(u64) == 8);
    CHECK(sizeof(s8) == 1 && sizeof(s16) == 2 && sizeof(s32) == 4 && sizeof(s64) == 8);
    CHECK(sizeof(f32) == 4 && sizeof(f64) == 8 && sizeof(b32) == 4);
    CHECK(sizeof(usize) == sizeof(void *) && sizeof(uptr) == sizeof(void *));

    CHECK(KB(1) == 1024 && MB(1) == 1024 * 1024 && GB(4) == 4ull * 1024 * 1024 * 1024);

    int numbers[7] = {};
    CHECK(ARRAY_COUNT(numbers) == 7);

    CHECK(MIN(3, 5) == 3 && MAX(3, 5) == 5);
    CHECK(CLAMP(-2, 0, 10) == 0 && CLAMP(4, 0, 10) == 4 && CLAMP(12, 0, 10) == 10);

    CHECK(align_up(0, 8) == 0 && align_up(1, 8) == 8 && align_up(8, 8) == 8 && align_up(9, 16) == 16);

    // FNV-1a's published values.
    CHECK(hash_bytes("", 0) == 0xcbf29ce484222325ull);
    CHECK(hash_bytes("a", 1) == 0xaf63dc4c8601ec8cull);
    CHECK(second_unit_hash() == hash_bytes("a", 1));
}

struct TestPoint
{
    f32 x, y;
};

static void test_arena(void)
{
    alignas(64) static u8 memory[1024];
    Arena                 arena = arena_make(memory, sizeof(memory));

    u8  *bytes = arena_push<u8>(&arena, 3);
    f64 *number = arena_push<f64>(&arena);
    CHECK(bytes == memory);
    CHECK((uptr)number % alignof(f64) == 0 && (u8 *)number == memory + 8);
    CHECK(arena.used == 16);

    void *wide = arena_push_bytes(&arena, 1, 64);
    CHECK((uptr)wide % 64 == 0);

    // Given back and pushed again: zeroed.
    ArenaMark mark = arena_mark(&arena);
    u32      *dirty = arena_push<u32>(&arena, 8);
    for (u32 i = 0; i < 8; ++i)
        dirty[i] = 0xFFFFFFFFu;
    arena_restore(mark);
    CHECK(arena.used == mark.used);
    u32 *clean = arena_push<u32>(&arena, 8);
    CHECK(clean == dirty);
    for (u32 i = 0; i < 8; ++i)
        CHECK(clean[i] == 0);

    Arena sub = arena_sub(&arena, 128);
    CHECK(sub.size == 128 && sub.used == 0 && sub.base >= memory && sub.base + 128 <= memory + sizeof(memory));

    usize peak = arena.peak;
    arena_reset(&arena);
    CHECK(arena.used == 0 && arena.peak == peak && peak > 0);

    TestPoint *point = PUSH_STRUCT(&arena, TestPoint);
    CHECK(point->x == 0 && point->y == 0);
}

static void test_array(void)
{
    static u8 memory[1024];
    Arena     arena = arena_make(memory, sizeof(memory));

    FixedArray<u32> numbers = array_make<u32>(&arena, 8);
    CHECK(numbers.count == 0 && numbers.capacity == 8);
    for (u32 i = 0; i < 8; ++i)
        array_push(&numbers, i * 2);

    u32 sum = 0;
    for (u32 n : numbers)
        sum += n;
    CHECK(sum == 56);
    CHECK(numbers[3] == 6);

    array_remove_swap(&numbers, 1);
    CHECK(numbers.count == 7 && numbers[1] == 14);

    array_clear(&numbers);
    TestPoint            *slot = nullptr;
    FixedArray<TestPoint> points = array_make<TestPoint>(&arena, 2);
    slot = array_push(&points);
    CHECK(slot->x == 0 && points.count == 1);
    const FixedArray<TestPoint> &view = points;
    CHECK(view[0].y == 0);
}

static void test_str(void)
{
    static u8 memory[1024];
    Arena     arena = arena_make(memory, sizeof(memory));

    Str hello = STR("hello world");
    CHECK(hello.size == 11);
    CHECK(str_from_cstr(0).size == 0);
    CHECK(str_equal(str_from_cstr("hello world"), hello));
    CHECK(hello == STR("hello world") && hello != STR("hello"));
    CHECK(str_equal(STR(""), str_make(0, 0)));

    CHECK(str_starts_with(hello, STR("hello")) && !str_starts_with(STR("he"), STR("hello")));
    CHECK(str_ends_with(hello, STR("world")) && !str_ends_with(hello, STR("hello")));

    CHECK(str_take(hello, 5) == STR("hello") && str_take(hello, 99) == hello);
    CHECK(str_skip(hello, 6) == STR("world") && str_skip(hello, 99).size == 0);
    CHECK(str_find(hello, ' ') == 5 && str_find(hello, '!') == hello.size);
    CHECK(str_trim(STR(" \t hi \r\n")) == STR("hi") && str_trim(STR("   ")).size == 0);

    Str rest = STR("a,bb,,c");
    Str items[5];
    u32 count = 0;
    while (rest.size && count < ARRAY_COUNT(items))
        items[count++] = str_cut(&rest, ',');
    CHECK(count == 4 && items[0] == STR("a") && items[1] == STR("bb") && items[2].size == 0 && items[3] == STR("c"));

    CHECK(str_hash(STR("a")) == hash_bytes("a", 1));

    Str copy = str_push_copy(&arena, str_take(hello, 5));
    CHECK(copy == STR("hello") && copy.data != hello.data && copy.data[5] == 0);

    Str formatted = str_pushf(&arena, "%s=%d (%.*s)", "x", 42, STR_ARGS(copy));
    CHECK(formatted == STR("x=42 (hello)") && formatted.data[formatted.size] == 0);
    CHECK(strcmp(formatted.data, "x=42 (hello)") == 0);
}

static void test_args(void)
{
    char  program[] = "program", port[] = "--port", number[] = "8080", verbose[] = "--verbose", again[] = "--port", other[] = "9090";
    char *argv[] = { program, port, number, verbose, again, other };
    int   argc = (int)ARRAY_COUNT(argv);

    CHECK(strcmp(arg_value(argc, argv, "--port", "1"), "9090") == 0);
    CHECK(strcmp(arg_value(argc, argv, "--host", "localhost"), "localhost") == 0);
    CHECK(arg_value(argc, argv, "--other", 0) == 0);
    CHECK(arg_flag(argc, argv, "--verbose") && !arg_flag(argc, argv, "--quiet"));
}

static b32 near(f32 a, f32 b)
{
    b32 result = fabsf(a - b) < 1e-5f;

    return result;
}

static void test_math(void)
{
    CHECK(lerpf(2, 4, 0.25f) == 2.5f);
    CHECK(clampf(-1, 0, 1) == 0 && clampf(0.5f, 0, 1) == 0.5f && clampf(3, 0, 1) == 1);
    CHECK(minf(1, 2) == 1 && maxf(1, 2) == 2);
    CHECK(near(deg_to_rad(180), PI32) && near(rad_to_deg(PI32 / 2), 90));
    CHECK(damp(10, 0) == 0 && near(damp(1, 1), 1 - expf(-1)));
    // Two frames at 30 fps cover what one at 15 fps does.
    f32 half = damp(5, 1.0f / 30);
    CHECK(near(1 - (1 - half) * (1 - half), damp(5, 1.0f / 15)));
    // The short way around: from just below a full turn to just above zero.
    CHECK(near(lerp_angle(TAU32 - 0.1f, 0.1f, 0.5f), TAU32));
    CHECK(near(lerp_angle(0, 1, 0.5f), 0.5f));

    v3 a = V3(1, 2, 3);
    v3 b = { 4, 5, 6 };
    CHECK(near((a + b).x, 5) && near((b - a).z, 3) && near((-a).y, -2));
    CHECK(near((a * 2).z, 6) && near((2 * a).z, 6) && near((b / 2).x, 2));
    v3 c = a;
    c += b;
    c -= a;
    c *= 2;
    c /= 4;
    CHECK(near(c.x, 2) && near(c.y, 2.5f) && near(c.z, 3));

    CHECK(near(dot(a, b), 32) && near(dot(V2(1, 0), V2(0, 1)), 0) && near(dot(V4(1, 1, 1, 1), V4(1, 2, 3, 4)), 10));
    v3 x = cross(V3(1, 0, 0), V3(0, 1, 0));
    CHECK(near(x.x, 0) && near(x.y, 0) && near(x.z, 1));
    CHECK(near(length(V2(3, 4)), 5) && near(length_squared(V2(3, 4)), 25));
    CHECK(near(distance(V3(1, 1, 1), V3(1, 4, 5)), 5));
    CHECK(near(lerp(V2(0, 0), V2(10, 20), 0.5f).y, 10));

    v3 unit = normalize_or(V3(0, 3, 4), V3(0, 0, 1));
    CHECK(near(length(unit), 1) && near(unit.y, 0.6f));
    v3 none = normalize_or(V3(0, 0, 0), V3(0, 0, 1));
    CHECK(none.z == 1);
    CHECK(near(length(limit_length(V3(0, 3, 4), 2)), 2) && near(limit_length(V2(1, 0), 2).x, 1));

    // The same bits on every target: sums, products, quotients and square
    // roots, the operations IEEE rounds exactly. Fails on 32-bit Windows
    // without SSE (x87 keeps extra precision between steps) and wherever
    // multiply-adds get fused (-march=native without -ffp-contract=off).
    v3  p = V3(0.1f, 0.2f, 0.3f);
    v3  q = V3(1.7f, -2.3f, 0.9f);
    u64 bits = 0;
    for (u32 i = 0; i < 1000; ++i)
    {
        p = normalize_or(p + q * 0.37f, q) * 1.0001f + cross(p, q) / 3.0f;
        q = q * 0.999f - p * 0.013f;
        bits = bits * 31 + hash_bytes(&p, sizeof(p));
    }
    CHECK(bits == MATH_TEST_BITS);
}

static void test_rng(void)
{
    // iso's numbers for seed 42, worked out apart from this code.
    Rng rng = rng_make(42);
    CHECK(rng_u32(&rng) == 0x75830bbdu && rng_u32(&rng) == 0x0e6dfdb2u);
    CHECK(rng_u32(&rng) == 0xce19afdfu && rng_u32(&rng) == 0xd8cfe2c3u);

    Rng a = rng_make(7);
    Rng b = rng_make(7);
    b32 same = 1;
    u32 counts[5] = {};
    for (u32 i = 0; i < 5000; ++i)
    {
        f32 f = rng_f32(&a);
        same = same && f == rng_f32(&b);
        CHECK(f >= 0 && f < 1);
        f32 r = rng_range(&a, -2, 3);
        rng_range(&b, -2, 3);
        CHECK(r >= -2 && r < 3);
        u32 below = rng_below(&a, 5);
        rng_below(&b, 5);
        CHECK(below < 5);
        counts[below % 5] += 1;
    }
    CHECK(same);
    for (u32 i = 0; i < 5; ++i)
        CHECK(counts[i] > 800 && counts[i] < 1200);
    CHECK(rng_below(&a, 1) == 0);
}

int main(void)
{
    test_core();
    test_arena();
    test_array();
    test_str();
    test_args();
    test_math();
    test_rng();

    int result = test_report("base_test");

    return result;
}
