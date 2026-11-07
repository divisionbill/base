// Tests of hook/: hooks and patches on functions of this program whose
// bytes are written out below, as a hook knows its target's. Then the
// dinput8 proxy, loaded as a DLL (tests/hook_proxy.cpp) and called through.
// 32-bit Windows only.

#include "base/core.h"
#include "base/arena.h"
#include "base/str.h"
#include "os/os.h"
#include "hook/hook.h"
#include "tests/test.h"

#include "os/win32/os.cpp"
#include "hook/win32/hook.cpp"

// The targets, byte by byte (cdecl, so the names get a leading underscore).
//   add_one(x):  push ebp; mov ebp, esp; mov eax, [ebp+8]; add eax, 1; pop ebp; ret
//   forty_two(): call forty_one; add eax, 1; ret     (a relative call in the first 5 bytes)
//   forty_one(): mov eax, 41; ret
//   seven():     mov eax, 7; ret                     (patched)
__asm__(".text\n"
        ".globl _hook_test_add_one\n"
        "_hook_test_add_one:\n"
        ".byte 0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08, 0x83, 0xC0, 0x01, 0x5D, 0xC3\n"
        ".globl _hook_test_forty_two\n"
        "_hook_test_forty_two:\n"
        "call _hook_test_forty_one\n"
        ".byte 0x83, 0xC0, 0x01, 0xC3\n"
        ".globl _hook_test_forty_one\n"
        "_hook_test_forty_one:\n"
        ".byte 0xB8, 0x29, 0x00, 0x00, 0x00, 0xC3\n"
        ".globl _hook_test_seven\n"
        "_hook_test_seven:\n"
        ".byte 0xB8, 0x07, 0x00, 0x00, 0x00, 0xC3\n");

extern "C" int hook_test_add_one(int x);
extern "C" int hook_test_forty_two(void);
extern "C" int hook_test_forty_one(void);
extern "C" int hook_test_seven(void);

typedef int (*AddOne)(int x);
typedef int (*Constant)(void);

static AddOne   original_add_one;
static Constant original_forty_two;

static int hooked_add_one(int x)
{
    int result = original_add_one(x) + 100;

    return result;
}

static int hooked_forty_two(void)
{
    int result = original_forty_two() + 100;

    return result;
}

static void test_hook(void)
{
    static const u8 add_one_code[] = { 0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08 };
    CHECK(hook_test_add_one(1) == 2);

    // The wrong bytes, or fewer than a jump: nothing changes.
    static const u8 wrong[] = { 0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x0C };
    CHECK(hook_function((uptr)&hook_test_add_one, (void *)&hooked_add_one, wrong, sizeof(wrong), HOOK_NO_RELATIVE) == 0);
    CHECK(hook_function((uptr)&hook_test_add_one, (void *)&hooked_add_one, add_one_code, 4, HOOK_NO_RELATIVE) == 0);
    CHECK(hook_function((uptr)&hook_test_add_one, (void *)&hooked_add_one, add_one_code, sizeof(add_one_code), 2) == 0);
    CHECK(memcmp((void *)&hook_test_add_one, add_one_code, sizeof(add_one_code)) == 0);
    CHECK(hook_test_add_one(1) == 2);

    original_add_one = (AddOne)hook_function((uptr)&hook_test_add_one, (void *)&hooked_add_one, add_one_code, sizeof(add_one_code), HOOK_NO_RELATIVE);
    CHECK(original_add_one != 0);
    if (original_add_one)
    {
        CHECK(hook_test_add_one(1) == 102);
        CHECK(original_add_one(1) == 2);
    }

    // Hooked already: the bytes are a jump now, not what a build has.
    CHECK(hook_function((uptr)&hook_test_add_one, (void *)&hooked_add_one, add_one_code, sizeof(add_one_code), HOOK_NO_RELATIVE) == 0);

    // A relative call among the stolen bytes still reaches forty_one from the
    // trampoline.
    u8 forty_two_code[5];
    memcpy(forty_two_code, (void *)&hook_test_forty_two, sizeof(forty_two_code));
    CHECK(forty_two_code[0] == 0xE8);
    CHECK(hook_test_forty_two() == 42);
    original_forty_two = (Constant)hook_function((uptr)&hook_test_forty_two, (void *)&hooked_forty_two, forty_two_code, sizeof(forty_two_code), 0);
    CHECK(original_forty_two != 0);
    if (original_forty_two)
    {
        CHECK(hook_test_forty_two() == 142);
        CHECK(original_forty_two() == 42);
    }
    CHECK(hook_test_forty_one() == 41);
}

static void test_patch(void)
{
    static const u8 seven_value[] = { 0x07, 0x00, 0x00, 0x00 };
    static const u8 nine_value[] = { 0x09, 0x00, 0x00, 0x00 };
    static const u8 wrong[] = { 0x08, 0x00, 0x00, 0x00 };
    uptr            value_at = (uptr)&hook_test_seven + 1; // mov eax, imm32: the imm32

    CHECK(hook_test_seven() == 7);
    CHECK(!hook_bytes(value_at, nine_value, wrong, sizeof(nine_value)));
    CHECK(hook_test_seven() == 7);
    CHECK(hook_bytes(value_at, nine_value, seven_value, sizeof(nine_value)));
    CHECK(hook_test_seven() == 9);

    u8 eleven = 11;
    CHECK(hook_bytes(value_at, &eleven, 0, 1)); // no check
    CHECK(hook_test_seven() == 11);

    // Read-only data too.
    static const u32 constant = 5;
    u32              six = 6;
    CHECK(hook_bytes((uptr)&constant, &six, 0, sizeof(six)));
    CHECK(*(volatile const u32 *)&constant == 6);
}

typedef HRESULT(WINAPI *DirectInput8CreateFunction)(HINSTANCE, DWORD, const void *, void **, void *);

static void test_proxy(const char *dll)
{
    void *proxy = os_library_open(dll);
    CHECK(proxy != 0);
    // The plain name: linked with --kill-at.
    DirectInput8CreateFunction create = (DirectInput8CreateFunction)os_library_symbol(proxy, "DirectInput8Create");
    CHECK(create != 0);
    if (create)
    {
        // No interface asked for: the real dinput8 refuses the arguments,
        // with its own error, not the proxy's E_FAIL for "no real dinput8".
        HRESULT result = create(GetModuleHandleW(0), 0x0800, 0, 0, 0);
        CHECK(result != E_FAIL && FAILED(result));
    }
    os_library_close(proxy);
}

int main(int argc, char **argv)
{
    // The hooks log: quietly, into the test's folder.
    const char *folder = argc > 1 ? argv[1] : "build";
    os_make_folder(folder);
    char log[512];
    snprintf(log, sizeof(log), "%s/hook_test.log", folder);
    os_log_to_file(log);

    test_hook();
    test_patch();
    test_proxy(argc > 2 ? argv[2] : "build/hook_proxy.dll");

    base_assert_log = base_assert_log_stderr;
    int result = test_report("hook_test");

    return result;
}
