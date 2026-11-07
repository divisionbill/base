// Mods, Windows: hooking and patching the program we live in. See
// win32/mod/mod.h.

#include "win32/mod/mod.h"
#include "os/os.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

static void mod_write_jump(u8 *at, const void *to)
{
    at[0] = 0xE9; // jmp rel32, relative to the end of the instruction
    s32 relative = (s32)((uptr)to - ((uptr)at + MOD_JUMP_SIZE));
    memcpy(at + 1, &relative, 4);
}

void *mod_hook(uptr address, const void *to, const u8 *expect, u32 stolen, u32 relative_at)
{
    void *result = 0;
    u8   *target = (u8 *)address;
    b32   relative_ok = relative_at == MOD_HOOK_NO_RELATIVE ||
                        (relative_at + MOD_JUMP_SIZE <= stolen && (expect[relative_at] == 0xE8 || expect[relative_at] == 0xE9));
    if (stolen < MOD_JUMP_SIZE || !relative_ok || memcmp(target, expect, stolen) != 0)
    {
        os_logf("mod: the code at %08X is not what this build has; not hooked", (u32)address);
        return result;
    }

    u8 *trampoline = (u8 *)VirtualAlloc(0, stolen + MOD_JUMP_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!trampoline)
    {
        os_logf("mod: no memory for the trampoline of %08X; not hooked", (u32)address);
        return result;
    }
    memcpy(trampoline, target, stolen);
    if (relative_at != MOD_HOOK_NO_RELATIVE)
    {
        // call/jmp rel32: the same destination, measured from where it now sits.
        s32 relative;
        memcpy(&relative, target + relative_at + 1, 4);
        uptr destination = address + relative_at + MOD_JUMP_SIZE + (uptr)relative;
        relative = (s32)(destination - ((uptr)trampoline + relative_at + MOD_JUMP_SIZE));
        memcpy(trampoline + relative_at + 1, &relative, 4);
    }
    mod_write_jump(trampoline + stolen, target + stolen);

    DWORD protection;
    if (!VirtualProtect(target, stolen, PAGE_EXECUTE_READWRITE, &protection))
    {
        VirtualFree(trampoline, 0, MEM_RELEASE);
        os_logf("mod: the code at %08X cannot be made writable; not hooked", (u32)address);
        return result;
    }
    mod_write_jump(target, to);
    for (u32 i = MOD_JUMP_SIZE; i < stolen; ++i)
        target[i] = 0x90; // nop: never reached, the jump comes first
    VirtualProtect(target, stolen, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), target, stolen);

    result = trampoline;
    os_logf("mod: %08X hooked", (u32)address);

    return result;
}

b32 mod_patch(uptr address, const void *bytes, const u8 *expect, u32 size)
{
    u8 *target = (u8 *)address;
    if (expect && memcmp(target, expect, size) != 0)
    {
        os_logf("mod: the bytes at %08X are not what this build has; not patched", (u32)address);
        return 0;
    }

    DWORD protection;
    if (!VirtualProtect(target, size, PAGE_EXECUTE_READWRITE, &protection))
    {
        os_logf("mod: the bytes at %08X cannot be made writable; not patched", (u32)address);
        return 0;
    }
    memcpy(target, bytes, size);
    VirtualProtect(target, size, protection, &protection);
    FlushInstructionCache(GetCurrentProcess(), target, size);
    os_logf("mod: %08X patched, %u bytes", (u32)address, size);

    return 1;
}
