// OS layer, Windows (and Wine/Proton). See os/os.h. Paths are UTF-8 at the
// API and UTF-16 (the W functions) underneath. Links with the default
// libraries only: what lives elsewhere (RtlGenRandom) is loaded when first
// needed.

#include "os/os.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

#define OS_WIN32_PATH_SIZE 1024 // UTF-16 units; longer paths are refused

typedef BOOLEAN(WINAPI *OsWin32GenRandom)(PVOID buffer, ULONG size);

struct OsWin32
{
    u64              ticks_per_second; // QueryPerformanceFrequency, once
    FILE            *log;              // os_log_to_file, else stdout
    OsWin32GenRandom gen_random;       // advapi32's RtlGenRandom
};

static OsWin32 os_win32;

// UTF-8 in, UTF-16 out, zero-terminated. False when it does not fit or is
// not UTF-8.
static b32 os_win32_wide(const char *text, WCHAR *out, int capacity)
{
    int written = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, out, capacity);
    b32 result = written > 0;

    return result;
}

// UTF-16 in, UTF-8 into the arena, zero-terminated. Empty when it is not
// valid UTF-16.
static Str os_win32_utf8(Arena *arena, const WCHAR *text)
{
    Str result = {};
    int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, 0, 0, 0, 0); // with the zero
    if (size > 1)
    {
        char *data = arena_push_no_zero<char>(arena, (usize)size);
        WideCharToMultiByte(CP_UTF8, 0, text, -1, data, size, 0, 0);
        result = str_make(data, (usize)size - 1);
    }

    return result;
}

// ---- time -------------------------------------------------------------------

u64 os_now_us(void)
{
    if (!os_win32.ticks_per_second)
    {
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        os_win32.ticks_per_second = (u64)frequency.QuadPart;
    }

    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    u64 ticks = (u64)now.QuadPart;
    u64 per_second = os_win32.ticks_per_second;
    // In two parts: ticks * 1000000 would overflow after a few days of uptime.
    u64 result = ticks / per_second * 1000000ull + ticks % per_second * 1000000ull / per_second;

    return result;
}

void os_sleep_us(u64 duration_us)
{
    // Sleep() wakes on the system tick (15.6 ms unless someone raised it); a
    // high-resolution timer (Windows 10 1803 and later, Wine) wakes on time.
    HANDLE timer = CreateWaitableTimerExW(0, 0, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (timer)
    {
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)(duration_us * 10); // relative, in 100 ns
        if (SetWaitableTimer(timer, &due, 0, 0, 0, FALSE))
            WaitForSingleObject(timer, INFINITE);
        CloseHandle(timer);
    }
    else
    {
        u64 ms = (duration_us + 999) / 1000;
        Sleep((DWORD)(ms < 0xFFFFFFFEu ? ms : 0xFFFFFFFEu));
    }
}

void os_sleep_until(u64 time_us)
{
    u64 now = os_now_us();
    if (time_us > now)
        os_sleep_us(time_us - now);
}

// ---- log --------------------------------------------------------------------

void os_log(const char *text)
{
    if (os_win32.log)
    {
        // A file is read later: each line says when.
        SYSTEMTIME t;
        GetLocalTime(&t);
        fprintf(os_win32.log, "%02u:%02u:%02u.%03u %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, text);
        fflush(os_win32.log);
    }
    else
    {
        fprintf(stdout, "%s\n", text);
        fflush(stdout);
    }
}

b32 os_log_to_file(const char *path)
{
    WCHAR wide[OS_WIN32_PATH_SIZE];
    FILE *file = os_win32_wide(path, wide, OS_WIN32_PATH_SIZE) ? _wfopen(wide, L"a") : 0;
    if (!file)
        return 0;

    if (os_win32.log)
        fclose(os_win32.log);
    os_win32.log = file;
    base_assert_log = os_log;

    return 1;
}

// ---- randomness -------------------------------------------------------------

void os_random(void *out, usize size)
{
    // SystemFunction036 is RtlGenRandom, the source of the CRT's rand_s.
    if (!os_win32.gen_random)
    {
        HMODULE advapi = LoadLibraryW(L"advapi32.dll");
        os_win32.gen_random = advapi ? (OsWin32GenRandom)(void *)GetProcAddress(advapi, "SystemFunction036") : 0;
    }
    ASSERT(os_win32.gen_random);

    u8   *at = (u8 *)out;
    usize done = 0;
    while (done < size)
    {
        usize   left = size - done;
        ULONG   chunk = (ULONG)(left < 0x7FFFFFFFu ? left : 0x7FFFFFFFu);
        BOOLEAN filled = os_win32.gen_random(at + done, chunk);
        ASSERT(filled);
        done += chunk;
    }
}

// ---- memory -----------------------------------------------------------------

void *os_alloc(usize size)
{
    // Committed pages only take memory once touched.
    void *result = size ? VirtualAlloc(0, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) : 0;

    return result;
}

void os_free(void *memory, usize size)
{
    UNUSED(size);
    if (memory)
        VirtualFree(memory, 0, MEM_RELEASE);
}

// ---- files ------------------------------------------------------------------

b32 os_read_file(Arena *arena, const char *path, Str *out)
{
    b32   result = 0;
    WCHAR wide[OS_WIN32_PATH_SIZE];
    if (!os_win32_wide(path, wide, OS_WIN32_PATH_SIZE))
        return result;
    HANDLE file = CreateFileW(wide, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (file == INVALID_HANDLE_VALUE)
        return result;

    LARGE_INTEGER file_size;
    if (GetFileSizeEx(file, &file_size) && (u64)file_size.QuadPart < (u64)(usize)-1)
    {
        usize     size = (usize)file_size.QuadPart;
        ArenaMark mark = arena_mark(arena);
        char     *data = arena_push_no_zero<char>(arena, size + 1);
        usize     done = 0;
        while (done < size)
        {
            DWORD got = 0;
            usize left = size - done;
            DWORD chunk = (DWORD)(left < 0x40000000u ? left : 0x40000000u);
            if (!ReadFile(file, data + done, chunk, &got, 0) || got == 0)
                break;
            done += got;
        }

        if (done == size)
        {
            data[size] = 0;
            *out = str_make(data, size);
            result = 1;
        }
        else
        {
            arena_restore(mark);
        }
    }
    CloseHandle(file);

    return result;
}

// sync: on disk before the rename, so a crash of the machine after it
// cannot find the new name pointing at data that never arrived.
static b32 os_win32_write_file(const char *path, const void *data, usize size, b32 sync)
{
    WCHAR wide[OS_WIN32_PATH_SIZE];
    WCHAR temporary[OS_WIN32_PATH_SIZE + 4];
    if (!os_win32_wide(path, wide, OS_WIN32_PATH_SIZE))
        return 0;
    wcscpy(temporary, wide);
    wcscat(temporary, L".tmp");

    HANDLE file = CreateFileW(temporary, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (file == INVALID_HANDLE_VALUE)
        return 0;

    const u8 *at = (const u8 *)data;
    usize     done = 0;
    while (done < size)
    {
        DWORD wrote = 0;
        usize left = size - done;
        DWORD chunk = (DWORD)(left < 0x40000000u ? left : 0x40000000u);
        if (!WriteFile(file, at + done, chunk, &wrote, 0) || wrote == 0)
            break;
        done += wrote;
    }
    b32 written = done == size && (!sync || FlushFileBuffers(file));
    CloseHandle(file);

    DWORD flags = MOVEFILE_REPLACE_EXISTING | (sync ? MOVEFILE_WRITE_THROUGH : 0);
    b32   result = written && MoveFileExW(temporary, wide, flags);
    if (!result)
        DeleteFileW(temporary);

    return result;
}

b32 os_write_file(const char *path, const void *data, usize size)
{
    b32 result = os_win32_write_file(path, data, size, 1);

    return result;
}

b32 os_write_file_unsynced(const char *path, const void *data, usize size)
{
    b32 result = os_win32_write_file(path, data, size, 0);

    return result;
}

b32 os_file_exists(const char *path)
{
    WCHAR wide[OS_WIN32_PATH_SIZE];
    DWORD attributes = os_win32_wide(path, wide, OS_WIN32_PATH_SIZE) ? GetFileAttributesW(wide) : INVALID_FILE_ATTRIBUTES;
    b32   result = attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);

    return result;
}

static b32 os_win32_is_folder(const WCHAR *path)
{
    DWORD attributes = GetFileAttributesW(path);
    b32   result = attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);

    return result;
}

b32 os_make_folder(const char *path)
{
    WCHAR folder[OS_WIN32_PATH_SIZE];
    if (!path[0] || !os_win32_wide(path, folder, OS_WIN32_PATH_SIZE))
        return 0;

    // Each parent, then the folder itself; ones already there are fine, and
    // so are the failures on "C:" and on the parts of a \\server\share.
    usize length = wcslen(folder);
    for (usize i = 1; i <= length; ++i)
    {
        if (folder[i] == L'/' || folder[i] == L'\\' || folder[i] == 0)
        {
            WCHAR end = folder[i];
            folder[i] = 0;
            CreateDirectoryW(folder, 0);
            folder[i] = end;
        }
    }
    b32 result = os_win32_is_folder(folder);

    return result;
}

b32 os_delete_file(const char *path)
{
    WCHAR wide[OS_WIN32_PATH_SIZE];
    b32   result = os_win32_wide(path, wide, OS_WIN32_PATH_SIZE) && DeleteFileW(wide);

    return result;
}

// An environment variable as UTF-8 in the arena; empty when unset.
static Str os_win32_environment(Arena *arena, const WCHAR *name)
{
    Str   result = {};
    WCHAR value[OS_WIN32_PATH_SIZE];
    DWORD length = GetEnvironmentVariableW(name, value, OS_WIN32_PATH_SIZE);
    if (length > 0 && length < OS_WIN32_PATH_SIZE)
        result = os_win32_utf8(arena, value);

    return result;
}

// %APPDATA%\<app>. Under Wine (Proton), the Linux folder instead, seen
// through drive Z:, so a mod inside a game and a Linux program share their
// files: Wine names the Linux home in WINEHOMEDIR ("\??\Z:\home\name"), and
// hands the Linux XDG_* variables over renamed to WINE_HOST_XDG_*.
Str os_data_folder(Arena *arena, const char *app)
{
    Str       result = {};
    ArenaMark mark = arena_mark(arena);
    Str       wine_home = os_win32_environment(arena, L"WINEHOMEDIR");
    Str       xdg = os_win32_environment(arena, L"WINE_HOST_XDG_DATA_HOME");
    Str       appdata = os_win32_environment(arena, L"APPDATA");
    if (str_starts_with(wine_home, STR("\\??\\")))
        wine_home = str_skip(wine_home, 4);

    Str folder = {};
    if (wine_home.size && str_starts_with(xdg, STR("/")))
        folder = str_pushf(arena, "Z:%.*s\\%s", STR_ARGS(xdg), app);
    else if (wine_home.size)
        folder = str_pushf(arena, "%.*s\\.local\\share\\%s", STR_ARGS(wine_home), app);
    else if (appdata.size)
        folder = str_pushf(arena, "%.*s\\%s", STR_ARGS(appdata), app);

    if (folder.size)
    {
        char *at = (char *)folder.data; // ours: it was just pushed
        for (usize i = 0; i < folder.size; ++i)
            if (at[i] == '/')
                at[i] = '\\';
    }

    if (folder.size && os_make_folder(folder.data))
    {
        // Only the folder stays in the arena: it was pushed last, so it moves
        // down over the environment values (overlapping: memmove), its zero
        // with it.
        arena_restore(mark);
        char *data = arena_push_no_zero<char>(arena, folder.size + 1);
        memmove(data, folder.data, folder.size + 1);
        result = str_make(data, folder.size);
    }
    else
    {
        arena_restore(mark);
    }

    return result;
}

Str os_module_folder(Arena *arena)
{
    // The module this code is in: a mod DLL, not the game that loaded it.
    Str     result = {};
    HMODULE module = 0;
    WCHAR   path[OS_WIN32_PATH_SIZE];
    DWORD   flags = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
    if (!GetModuleHandleExW(flags, (LPCWSTR)(void *)&os_module_folder, &module))
        return result;
    DWORD length = GetModuleFileNameW(module, path, OS_WIN32_PATH_SIZE);
    if (length == 0 || length >= OS_WIN32_PATH_SIZE)
        return result;

    // "C:\program.exe" is in "C:\": keep that one backslash.
    DWORD slash = length;
    while (slash > 0 && path[slash - 1] != L'\\' && path[slash - 1] != L'/')
        --slash;
    if (slash == 0)
        return result;
    b32 drive_root = slash == 3 && path[1] == L':';
    path[drive_root ? slash : slash - 1] = 0;
    result = os_win32_utf8(arena, path);

    return result;
}

// ---- dynamic libraries ------------------------------------------------------

void *os_library_open(const char *path)
{
    WCHAR wide[OS_WIN32_PATH_SIZE];
    void *result = os_win32_wide(path, wide, OS_WIN32_PATH_SIZE) ? (void *)LoadLibraryW(wide) : 0;

    return result;
}

void *os_library_symbol(void *library, const char *name)
{
    void *result = library ? (void *)GetProcAddress((HMODULE)library, name) : 0;

    return result;
}

void os_library_close(void *library)
{
    if (library)
        FreeLibrary((HMODULE)library);
}
