// OS layer, Linux. See os/os.h.

#include "os/os.h"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define OS_LINUX_PATH_SIZE 4096

struct OsLinux
{
    FILE *log; // os_log_to_file, else stdout
};

static OsLinux os_linux;

// ---- time -------------------------------------------------------------------

u64 os_now_us(void)
{
    timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    u64 result = (u64)now.tv_sec * 1000000ull + (u64)now.tv_nsec / 1000;

    return result;
}

void os_sleep_us(u64 duration_us)
{
    timespec left;
    left.tv_sec = (time_t)(duration_us / 1000000);
    left.tv_nsec = (long)(duration_us % 1000000 * 1000);
    while (nanosleep(&left, &left) != 0 && errno == EINTR)
    {
    }
}

void os_sleep_until(u64 time_us)
{
    // Until a time on the clock, not for a duration: a sleep cut short by a
    // signal goes back to the same deadline instead of drifting past it.
    timespec until;
    until.tv_sec = (time_t)(time_us / 1000000);
    until.tv_nsec = (long)(time_us % 1000000 * 1000);
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, 0) == EINTR)
    {
    }
}

// ---- log --------------------------------------------------------------------

void os_log(const char *text)
{
    if (os_linux.log)
    {
        // A file is read later: each line says when.
        timespec  now;
        struct tm local;
        clock_gettime(CLOCK_REALTIME, &now);
        localtime_r(&now.tv_sec, &local);
        fprintf(os_linux.log, "%02d:%02d:%02d.%03ld %s\n", local.tm_hour, local.tm_min, local.tm_sec, now.tv_nsec / 1000000, text);
        fflush(os_linux.log);
    }
    else
    {
        fprintf(stdout, "%s\n", text);
        fflush(stdout);
    }
}

b32 os_log_to_file(const char *path)
{
    FILE *file = fopen(path, "a");
    if (!file)
        return 0;

    if (os_linux.log)
        fclose(os_linux.log);
    os_linux.log = file;
    base_assert_log = os_log;

    return 1;
}

// ---- randomness -------------------------------------------------------------

void os_random(void *out, usize size)
{
    u8   *at = (u8 *)out;
    usize done = 0;
    while (done < size)
    {
        ssize_t got = getrandom(at + done, size - done, 0);
        if (got < 0)
        {
            ASSERT(errno == EINTR); // anything else: the kernel has no randomness to give
            continue;
        }
        done += (usize)got;
    }
}

// ---- memory -----------------------------------------------------------------

void *os_alloc(usize size)
{
    void *result = 0;
    if (size)
    {
        void *memory = mmap(0, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (memory != MAP_FAILED)
            result = memory;
    }

    return result;
}

void os_free(void *memory, usize size)
{
    if (memory)
        munmap(memory, size);
}

// ---- files ------------------------------------------------------------------

b32 os_read_file(Arena *arena, const char *path, Str *out)
{
    b32 result = 0;
    int file = open(path, O_RDONLY | O_CLOEXEC);
    if (file < 0)
        return result;

    struct stat info;
    if (fstat(file, &info) == 0 && S_ISREG(info.st_mode) && (u64)info.st_size < (u64)(usize)-1)
    {
        usize     size = (usize)info.st_size;
        ArenaMark mark = arena_mark(arena);
        char     *data = arena_push_no_zero<char>(arena, size + 1);
        usize     done = 0;
        while (done < size)
        {
            ssize_t got = read(file, data + done, size - done);
            if (got < 0 && errno == EINTR)
                continue;
            if (got <= 0)
                break;
            done += (usize)got;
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
    close(file);

    return result;
}

static b32 os_linux_write_all(int file, const void *data, usize size)
{
    const u8 *at = (const u8 *)data;
    usize     done = 0;
    while (done < size)
    {
        ssize_t wrote = write(file, at + done, size - done);
        if (wrote < 0 && errno == EINTR)
            continue;
        if (wrote <= 0)
            break;
        done += (usize)wrote;
    }
    b32 result = done == size;

    return result;
}

// sync: on disk before the rename, so a crash of the machine after it
// cannot find the new name pointing at data that never arrived.
static b32 os_linux_write_file(const char *path, const void *data, usize size, b32 sync)
{
    char temporary[OS_LINUX_PATH_SIZE];
    int  length = snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    if (length < 0 || (usize)length >= sizeof(temporary))
        return 0;

    int file = open(temporary, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (file < 0)
        return 0;
    b32 written = os_linux_write_all(file, data, size) && (!sync || fsync(file) == 0);
    b32 closed = close(file) == 0;

    b32 result = written && closed && rename(temporary, path) == 0;
    if (!result)
        unlink(temporary);

    return result;
}

b32 os_write_file(const char *path, const void *data, usize size)
{
    b32 result = os_linux_write_file(path, data, size, 1);

    return result;
}

b32 os_write_file_unsynced(const char *path, const void *data, usize size)
{
    b32 result = os_linux_write_file(path, data, size, 0);

    return result;
}

b32 os_file_exists(const char *path)
{
    struct stat info;
    b32         result = stat(path, &info) == 0 && S_ISREG(info.st_mode);

    return result;
}

static b32 os_linux_is_folder(const char *path)
{
    struct stat info;
    b32         result = stat(path, &info) == 0 && S_ISDIR(info.st_mode);

    return result;
}

b32 os_make_folder(const char *path)
{
    char  folder[OS_LINUX_PATH_SIZE];
    usize length = strlen(path);
    if (length == 0 || length >= sizeof(folder))
        return 0;
    memcpy(folder, path, length + 1);

    // Each parent, then the folder itself; ones already there are fine.
    for (usize i = 1; i <= length; ++i)
    {
        if (folder[i] == '/' || folder[i] == 0)
        {
            char end = folder[i];
            folder[i] = 0;
            mkdir(folder, 0755);
            folder[i] = end;
        }
    }
    b32 result = os_linux_is_folder(path);

    return result;
}

b32 os_delete_file(const char *path)
{
    b32 result = unlink(path) == 0;

    return result;
}

Str os_data_folder(Arena *arena, const char *app)
{
    Str         result = {};
    const char *xdg = getenv("XDG_DATA_HOME");
    const char *home = getenv("HOME");

    ArenaMark mark = arena_mark(arena);
    Str       folder = {};
    if (xdg && xdg[0] == '/') // the spec: a relative one is to be ignored
        folder = str_pushf(arena, "%s/%s", xdg, app);
    else if (home && home[0])
        folder = str_pushf(arena, "%s/.local/share/%s", home, app);

    if (folder.size && os_make_folder(folder.data))
        result = folder;
    else
        arena_restore(mark);

    return result;
}

Str os_module_folder(Arena *arena)
{
    // The shared library this code is in (a Godot extension, a plugin), or
    // the executable. dladdr names the executable as it was started, maybe
    // relatively; /proc/self/exe has its real path.
    char    path[OS_LINUX_PATH_SIZE] = {};
    Dl_info info = {};
    if (dladdr((void *)&os_module_folder, &info) && info.dli_fname && info.dli_fname[0] == '/')
    {
        snprintf(path, sizeof(path), "%s", info.dli_fname);
    }
    else
    {
        ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
        path[length > 0 ? length : 0] = 0;
    }

    Str   module = str_from_cstr(path);
    usize slash = module.size;
    while (slash > 0 && module.data[slash - 1] != '/')
        --slash;
    // "/program" is in "/": keep that one slash.
    Str folder = str_take(module, slash > 1 ? slash - 1 : slash);
    Str result = folder.size ? str_push_copy(arena, folder) : folder;

    return result;
}

// ---- dynamic libraries ------------------------------------------------------

void *os_library_open(const char *path)
{
    void *result = dlopen(path, RTLD_NOW | RTLD_LOCAL);

    return result;
}

void *os_library_symbol(void *library, const char *name)
{
    void *result = library ? dlsym(library, name) : 0;

    return result;
}

void os_library_close(void *library)
{
    if (library)
        dlclose(library);
}
