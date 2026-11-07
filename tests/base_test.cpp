// Tests of base/: a program that returns 0 when every check holds. Built
// with tests/second.cpp, a second translation unit that includes the same
// headers: a library used outside unity builds must link with itself.

#include "base/core.h"
#include "base/arena.h"
#include "base/str.h"
#include "base/args.h"

#include "tests/test.h"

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

    Array<u32> numbers = array_make<u32>(&arena, 8);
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
    TestPoint       *slot = nullptr;
    Array<TestPoint> points = array_make<TestPoint>(&arena, 2);
    slot = array_push(&points);
    CHECK(slot->x == 0 && points.count == 1);
    const Array<TestPoint> &view = points;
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

int main(void)
{
    test_core();
    test_arena();
    test_array();
    test_str();
    test_args();

    int result = test_report("base_test");

    return result;
}
