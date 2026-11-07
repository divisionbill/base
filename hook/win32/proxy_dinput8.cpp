// Stands in for dinput8.dll: a DLL for a program that loads dinput8.dll at
// startup (a mod, a tool) is named dinput8.dll and placed next to the
// program's executable, where Windows (and Proton, with no launch option) finds it first. It hands
// DirectInput8Create, the one function programs take from it, on to the real
// one in the system folder.
//
// Compile it into the DLL once, and link with -Wl,--kill-at so the
// export keeps its plain name (no @20).

#include "base/core.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

typedef HRESULT(WINAPI *ProxyDirectInput8Create)(HINSTANCE, DWORD, const void *, void **, void *);

static HMODULE proxy_real_dinput8;

extern "C" __declspec(dllexport) HRESULT WINAPI DirectInput8Create(HINSTANCE instance, DWORD version, const void *riid,
                                                                   void **out, void *outer);

HRESULT WINAPI DirectInput8Create(HINSTANCE instance, DWORD version, const void *riid, void **out, void *outer)
{
    HRESULT result = E_FAIL;
    if (!proxy_real_dinput8)
    {
        char path[MAX_PATH];
        UINT length = GetSystemDirectoryA(path, MAX_PATH);
        if (length > 0 && length < MAX_PATH - 16)
        {
            strcat(path, "\\dinput8.dll");
            proxy_real_dinput8 = LoadLibraryA(path);
        }
    }
    ProxyDirectInput8Create real =
        proxy_real_dinput8 ? (ProxyDirectInput8Create)(void *)GetProcAddress(proxy_real_dinput8, "DirectInput8Create") : 0;
    if (real)
        result = real(instance, version, riid, out, outer);

    return result;
}
