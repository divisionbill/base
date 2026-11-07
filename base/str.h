#ifndef BASE_STR_H
#define BASE_STR_H

// Str: a piece of text, a pointer and a size. It does not own its bytes and
// is not zero-terminated, so slicing costs nothing: str_skip, str_take and
// str_trim only move the ends. Text that has to outlive its source, or meet
// a C API, is copied into an arena (str_push_copy, str_pushf), which does
// zero-terminate it.
//
// printf a Str with "%.*s" and STR_ARGS(s).

#include "base/core.h"
#include "base/arena.h"

#include <stdarg.h>

struct Str
{
    const char *data;
    usize       size;
};

#define STR(literal)  (str_make((literal), sizeof(literal) - 1))
#define STR_ARGS(str) (int)(str).size, (str).data

inline Str str_make(const char *data, usize size)
{
    Str result = { data, size };

    return result;
}

inline Str str_from_cstr(const char *cstr)
{
    Str result = str_make(cstr, cstr ? strlen(cstr) : 0);

    return result;
}

inline b32 str_equal(Str a, Str b)
{
    b32 result = a.size == b.size && (a.size == 0 || memcmp(a.data, b.data, a.size) == 0);

    return result;
}

inline bool operator==(Str a, Str b)
{
    return str_equal(a, b);
}

inline bool operator!=(Str a, Str b)
{
    return !str_equal(a, b);
}

inline b32 str_starts_with(Str str, Str prefix)
{
    b32 result = str.size >= prefix.size && str_equal(str_make(str.data, prefix.size), prefix);

    return result;
}

inline b32 str_ends_with(Str str, Str suffix)
{
    b32 result = str.size >= suffix.size && str_equal(str_make(str.data + str.size - suffix.size, suffix.size), suffix);

    return result;
}

// The first `count` bytes, or all of it.
inline Str str_take(Str str, usize count)
{
    Str result = str_make(str.data, count < str.size ? count : str.size);

    return result;
}

// Without the first `count` bytes, or empty.
inline Str str_skip(Str str, usize count)
{
    usize skip = count < str.size ? count : str.size;
    Str   result = str_make(str.data + skip, str.size - skip);

    return result;
}

// Where `c` first is, or str.size when it is not there.
inline usize str_find(Str str, char c)
{
    usize result = str.size;
    for (usize i = 0; i < str.size; ++i)
    {
        if (str.data[i] == c)
        {
            result = i;
            break;
        }
    }

    return result;
}

inline b32 str_is_space(char c)
{
    b32 result = c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';

    return result;
}

// Without spaces, tabs and line ends at either end.
inline Str str_trim(Str str)
{
    Str result = str;
    while (result.size > 0 && str_is_space(result.data[0]))
        result = str_skip(result, 1);
    while (result.size > 0 && str_is_space(result.data[result.size - 1]))
        result.size -= 1;

    return result;
}

// Splits at the first `separator`: returns what comes before it, and leaves
// what comes after in *rest (empty when there was no separator). Walking a
// list: while (rest.size) { Str item = str_cut(&rest, ','); ... }
inline Str str_cut(Str *rest, char separator)
{
    usize at = str_find(*rest, separator);
    Str   result = str_take(*rest, at);
    *rest = str_skip(*rest, at + 1);

    return result;
}

inline u64 str_hash(Str str)
{
    u64 result = hash_bytes(str.data, str.size);

    return result;
}

// A copy in the arena, zero-terminated (the zero is not in the size).
inline Str str_push_copy(Arena *arena, Str str)
{
    char *data = arena_push_no_zero<char>(arena, str.size + 1);
    if (str.size)
        memcpy(data, str.data, str.size);
    data[str.size] = 0;
    Str result = str_make(data, str.size);

    return result;
}

inline Str str_pushfv(Arena *arena, const char *format, va_list args)
{
    va_list measure;
    va_copy(measure, args);
    int size = vsnprintf(0, 0, format, measure);
    va_end(measure);
    ASSERT(size >= 0);

    char *data = arena_push_no_zero<char>(arena, (usize)size + 1);
    vsnprintf(data, (usize)size + 1, format, args);
    Str result = str_make(data, (usize)size);

    return result;
}

// printf into the arena, zero-terminated.
BASE_FORMAT(2, 3)
inline Str str_pushf(Arena *arena, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    Str result = str_pushfv(arena, format, args);
    va_end(args);

    return result;
}

#endif
