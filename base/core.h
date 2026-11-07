#ifndef BASE_CORE_H
#define BASE_CORE_H

// Core: the types, macros and asserts everything else is written with.

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint8_t   u8;
typedef uint16_t  u16;
typedef uint32_t  u32;
typedef uint64_t  u64;
typedef int8_t    s8;
typedef int16_t   s16;
typedef int32_t   s32;
typedef int64_t   s64;
typedef float     f32;
typedef double    f64;
typedef u32       b32;   // a boolean with a known size, for structs that are saved or sent
typedef size_t    usize; // sizes and counts of memory: 32 bits in a 32-bit program
typedef uintptr_t uptr;  // an address as a number

#define KB(n) ((u64)(n) << 10)
#define MB(n) ((u64)(n) << 20)
#define GB(n) ((u64)(n) << 30)

#define ARRAY_COUNT(a) (sizeof(a) / sizeof((a)[0]))

// Spelled exactly as <sys/param.h> spells them, so including it after this
// is not a redefinition. Macros: each argument may be evaluated twice.
//
// For a project's code only: the library itself never uses them. godot-cpp
// #undefs all three and declares its own (templates in namespace godot), so
// in a GDExtension they are Godot's once its headers are in.
// clang-format off
#ifndef MIN
#define MIN(a,b) (((a)<(b))?(a):(b))
#endif
#ifndef MAX
#define MAX(a,b) (((a)>(b))?(a):(b))
#endif
// clang-format on
#define CLAMP(x, low, high) (MIN(MAX((x), (low)), (high)))

#define UNUSED(x) ((void)(x))

#define BASE_FORMAT(format_at, args_at) __attribute__((format(printf, format_at, args_at)))

// Asserts stay in release builds: a program that broke one is not trusted to
// go on, least of all inside someone else's process (a mod), where corrupt
// memory takes the host down later and somewhere else. The failure is
// written with base_assert_log, then the program traps (a debugger stops on
// the line).
//
// base_assert_log is stderr until a program points it elsewhere: os_log_to_file()
// points it at os_log, a Godot shell at Godot's output.
inline void base_assert_log_stderr(const char *text)
{
    fprintf(stderr, "%s\n", text);
    fflush(stderr);
}

inline void (*base_assert_log)(const char *text) = base_assert_log_stderr;

[[noreturn]] inline void base_assert_fail(const char *condition, const char *file, int line)
{
    char text[512];
    snprintf(text, sizeof(text), "%s:%d: assert failed: %s", file, line, condition);
    base_assert_log(text);
    __builtin_trap();
}

#define ASSERT(condition)                                     \
    do                                                        \
    {                                                         \
        if (!(condition))                                     \
            base_assert_fail(#condition, __FILE__, __LINE__); \
    } while (0)

// align must be a power of two.
inline uptr align_up(uptr value, uptr align)
{
    ASSERT(align != 0 && (align & (align - 1)) == 0);
    uptr result = (value + (align - 1)) & ~(align - 1);

    return result;
}

// FNV-1a, 64 bit: quick, good enough for tables and checksums, not for secrets.
inline u64 hash_bytes(const void *data, usize size)
{
    const u8 *at = (const u8 *)data;

    u64 result = 0xcbf29ce484222325ull;
    for (usize i = 0; i < size; ++i)
    {
        result ^= at[i];
        result *= 0x100000001b3ull;
    }

    return result;
}

#endif
