// Tests of os/: the backend of the platform it is built for, against the
// real system. Files go in the folder given as the first argument, which is
// emptied of what the test writes; the user's own folders are not touched
// (the data folder is pointed into the test folder first).

#include "base/core.h"
#include "base/arena.h"
#include "base/str.h"
#include "os/os.h"
#include "tests/test.h"

#ifdef _WIN32
#include "os/win32/os.cpp"
#else
#include "os/linux/os.cpp"
#endif

static void test_time(void)
{
    u64 start = os_now_us();
    os_sleep_us(2000);
    u64 slept = os_now_us() - start;
    CHECK(slept >= 2000);
    CHECK(slept < 500000); // generous: a loaded machine, wine

    u64 until = os_now_us() + 3000;
    os_sleep_until(until);
    CHECK(os_now_us() >= until);

    os_sleep_until(0); // in the past: returns
    os_sleep_us(0);
}

static void test_random(void)
{
    u8 a[64] = {};
    u8 b[64] = {};
    os_random(a, sizeof(a));
    os_random(b, sizeof(b));
    CHECK(memcmp(a, b, sizeof(a)) != 0);

    u32 zeros = 0;
    for (u32 i = 0; i < sizeof(a); ++i)
        zeros += a[i] == 0;
    CHECK(zeros < 16);

    os_random(0, 0);
}

static void test_memory(void)
{
    CHECK(os_alloc(0) == 0);

    usize size = MB(64);
    u8   *memory = (u8 *)os_alloc(size);
    CHECK(memory != 0);
    if (memory)
    {
        CHECK(memory[0] == 0 && memory[size - 1] == 0);
        memory[0] = 1;
        memory[size - 1] = 2;
        CHECK((uptr)memory % 4096 == 0);
        os_free(memory, size);
    }

    Arena arena = os_arena(MB(1));
    CHECK(arena.base != 0 && arena.size == MB(1));
    u64 *number = arena_push<u64>(&arena);
    *number = 42;
    os_free(arena.base, arena.size);
}

static void test_files(Arena *arena, const char *root)
{
    Str folder = str_pushf(arena, "%s/one/two", root);
    CHECK(os_make_folder(folder.data));
    CHECK(os_make_folder(folder.data));  // already there
    CHECK(!os_file_exists(folder.data)); // a folder is not a file

    Str path = str_pushf(arena, "%s/file.txt", folder.data);
    os_delete_file(path.data);
    CHECK(!os_file_exists(path.data));

    Str text = STR("first line\nsecond line\n");
    Str read = {};
    CHECK(!os_read_file(arena, path.data, &read));
    CHECK(os_write_file(path.data, text.data, text.size));
    CHECK(os_file_exists(path.data));
    CHECK(os_read_file(arena, path.data, &read));
    CHECK(read == text && read.data[read.size] == 0);

    // Replaced whole, and no temporary left behind.
    CHECK(os_write_file(path.data, "short", 5));
    CHECK(os_read_file(arena, path.data, &read) && read == STR("short"));
    Str temporary = str_pushf(arena, "%s.tmp", path.data);
    CHECK(!os_file_exists(temporary.data));

    CHECK(os_write_file(path.data, "", 0));
    CHECK(os_read_file(arena, path.data, &read) && read.size == 0 && read.data[0] == 0);

    // Unsynced: the same file, created and replaced whole, no temporary left.
    CHECK(os_write_file_unsynced(path.data, text.data, text.size));
    CHECK(os_read_file(arena, path.data, &read) && read == text);
    CHECK(os_write_file_unsynced(path.data, "short", 5));
    CHECK(os_read_file(arena, path.data, &read) && read == STR("short"));
    CHECK(!os_file_exists(temporary.data));

    // A failed read gives the arena back.
    usize used = arena->used;
    Str   missing = {};
    CHECK(!os_read_file(arena, "no/such/file", &missing));
    CHECK(arena->used == used);

    // Paths are UTF-8: a name with letters outside ASCII.
    Str unicode = str_pushf(arena, "%s/ação.txt", folder.data);
    CHECK(os_write_file(unicode.data, "ok", 2));
    CHECK(os_read_file(arena, unicode.data, &read) && read == STR("ok"));
    CHECK(os_delete_file(unicode.data));

    CHECK(os_delete_file(path.data));
    CHECK(!os_file_exists(path.data));
    CHECK(!os_delete_file(path.data));
    CHECK(!os_make_folder(""));
}

static void test_log(Arena *arena, const char *root)
{
    Str path = str_pushf(arena, "%s/test.log", root);
    os_delete_file(path.data);
    CHECK(!os_log_to_file("no/such/folder/test.log"));
    CHECK(base_assert_log != os_log);

    CHECK(os_log_to_file(path.data));
    CHECK(base_assert_log == os_log);
    os_logf("hello %d", 42);

    Str log = {};
    CHECK(os_read_file(arena, path.data, &log));
    CHECK(str_ends_with(log, STR(" hello 42\n")) || str_ends_with(log, STR(" hello 42\r\n")));
}

static void test_folders(Arena *arena, const char *root)
{
    // Pointed into the test folder: not the user's real one.
#ifdef _WIN32
    WCHAR wide[OS_WIN32_PATH_SIZE];
    os_win32_wide(root, wide, OS_WIN32_PATH_SIZE);
    SetEnvironmentVariableW(L"WINEHOMEDIR", 0);
    SetEnvironmentVariableW(L"APPDATA", wide);
#else
    setenv("XDG_DATA_HOME", root, 1);
#endif
    Str data = os_data_folder(arena, "base_test");
    CHECK(data.size > 0 && str_ends_with(data, STR("base_test")));
    CHECK(data.size && data.data[data.size] == 0);
    Str inside = str_pushf(arena, "%.*s/probe", STR_ARGS(data));
    CHECK(os_write_file(inside.data, "x", 1) && os_delete_file(inside.data));

    // The test program sits in build/.
    Str module = os_module_folder(arena);
    CHECK(module.size > 0 && str_ends_with(module, STR("build")));
}

static void test_libraries(void)
{
#ifdef _WIN32
    const char *name = "kernel32.dll";
    const char *symbol = "GetTickCount";
#else
    const char *name = "libc.so.6";
    const char *symbol = "strlen";
#endif
    void *library = os_library_open(name);
    CHECK(library != 0);
    CHECK(os_library_symbol(library, symbol) != 0);
    CHECK(os_library_symbol(library, "no_such_symbol") == 0);
    os_library_close(library);

    CHECK(os_library_open("no_such_library") == 0);
    CHECK(os_library_symbol(0, symbol) == 0);
}

int main(int argc, char **argv)
{
    const char *root = argc > 1 ? argv[1] : "build/os_test";
    Arena       arena = os_arena(MB(4));

    test_time();
    test_random();
    test_memory();
    test_libraries();
    CHECK(os_make_folder(root));
    test_files(&arena, root);
    test_folders(&arena, root);
    test_log(&arena, root); // last: os_log goes to the file from here on

    // The verdict on stdout, where build.sh reads it.
    base_assert_log = base_assert_log_stderr;
    int result = test_report("os_test");

    return result;
}
