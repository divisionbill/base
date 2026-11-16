#ifndef OS_H
#define OS_H

// OS layer: what a program asks of the operating system. One backend per
// platform, os/linux/os.cpp and os/win32/os.cpp; a program compiles exactly
// one of them, once (in its unity build, or as its own file). Nothing here
// keeps state a program has to set up first: every call works from the start.
//
// Paths are UTF-8, with / or \ on Windows.

#include "base/core.h"
#include "base/arena.h"
#include "base/str.h"

#include <stdarg.h>

// ---- time -------------------------------------------------------------------

u64  os_now_us(void); // a monotonic clock, from an unspecified start
void os_sleep_us(u64 duration_us);
void os_sleep_until(u64 time_us); // os_now_us() time

// ---- log --------------------------------------------------------------------

// A line of text, the line end added. stdout until os_log_to_file(); a
// Windows program with no console (a mod DLL, a -mwindows program) logs
// nowhere until then.
void os_log(const char *text);
// From now on the log goes to this file, appended to, and failed ASSERTs
// with it (base_assert_log). False when the file could not be opened; the log
// stays where it was.
b32 os_log_to_file(const char *path);

BASE_FORMAT(1, 2)
inline void os_logf(const char *format, ...)
{
    char    text[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    os_log(text);
}

// ---- randomness -------------------------------------------------------------

// From the OS (getrandom, RtlGenRandom): good enough for keys and seeds. The
// OS having none to give is an assert.
void os_random(void *out, usize size);

// ---- memory -----------------------------------------------------------------

// Pages from the OS, zeroed, readable and writable; 0 when there are none.
// Memory the program never touches costs (almost) nothing, so reserving an
// arena for the worst case is fine. Free with the same size.
void *os_alloc(usize size);
void  os_free(void *memory, usize size);

// An arena over os_alloc() memory; its base is 0 when there was none.
inline Arena os_arena(usize size)
{
    void *memory = os_alloc(size);
    Arena result = arena_make(memory, memory ? size : 0);

    return result;
}

// ---- files ------------------------------------------------------------------

// The whole file into the arena, zero-terminated (the zero is not in the
// size). False when it could not be read; the arena is as it was.
b32 os_read_file(Arena *arena, const char *path, Str *out);
// Creates or replaces the file. Replacing goes through a temporary file next
// to it, so the file is either the old one or the new one, never half of it.
b32 os_write_file(const char *path, const void *data, usize size);
// The same, without waiting for the data to reach the disk: the file is still
// whole or not there, but it survives this program crashing, not the machine
// losing power. For files written often from a loop that must not stall: a
// wait for the disk can take milliseconds, or seconds when it is busy.
b32 os_write_file_unsynced(const char *path, const void *data, usize size);
b32 os_file_exists(const char *path); // a file, not a folder
b32 os_make_folder(const char *path); // and its parents; true when it already was one
b32 os_delete_file(const char *path);

// Where this program keeps its user's files, made if missing:
// $XDG_DATA_HOME/<app> or ~/.local/share/<app> on Linux, %APPDATA%\<app> on
// Windows. Under Wine (Proton) it is the Linux folder, through drive Z:, so a
// mod inside a game and a Linux program share their files. Empty when there
// is no such place.
Str os_data_folder(Arena *arena, const char *app);
// The folder of the module this code is in: the shared library or DLL (a
// mod, a Godot extension) when it is in one, else the executable. A mod finds
// the files it was installed with. No separator at the end, except for a
// root ("/", "C:\"). Empty when unknown.
Str os_module_folder(Arena *arena);

// ---- dynamic libraries ------------------------------------------------------

void *os_library_open(const char *path); // 0 when it could not be loaded
void *os_library_symbol(void *library, const char *name);
void  os_library_close(void *library);

#endif
