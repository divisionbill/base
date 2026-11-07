#ifndef BASE_ARENA_H
#define BASE_ARENA_H

// Arenas: memory with one lifetime, handed out in order and given back all at
// once (arena_reset), or back to a mark (arena_restore), never piece by piece.
// The arena does not own its memory: a static array, os_alloc(), a block of
// another arena (arena_sub), whatever the program has.
//
// Running out is a bug, not a condition to handle: it asserts. Size arenas
// for the worst case; `peak` says how close a run came.
//
// Nothing in an arena runs a destructor, so only trivially destructible types
// go in (arena_push checks).

#include "base/core.h"

#include <type_traits>

struct Arena
{
    u8   *base;
    usize size;
    usize used;
    usize peak; // the most `used` ever was
};

inline Arena arena_make(void *memory, usize size)
{
    Arena result = {};
    result.base = (u8 *)memory;
    result.size = size;

    return result;
}

// Bytes aligned to `align` (a power of two), not cleared.
inline void *arena_push_bytes_no_zero(Arena *arena, usize size, usize align)
{
    uptr  base = (uptr)arena->base;
    usize start = (usize)(align_up(base + arena->used, align) - base);
    ASSERT(start <= arena->size && size <= arena->size - start);

    arena->used = start + size;
    if (arena->used > arena->peak)
        arena->peak = arena->used;
    void *result = arena->base + start;

    return result;
}

// Bytes aligned to `align`, zeroed: memory given back to an arena comes out
// of it again holding what was there.
inline void *arena_push_bytes(Arena *arena, usize size, usize align)
{
    void *result = arena_push_bytes_no_zero(arena, size, align);
    memset(result, 0, size);

    return result;
}

// `count` T, zeroed.
template <typename T>
inline T *arena_push(Arena *arena, usize count = 1)
{
    static_assert(std::is_trivially_destructible<T>::value, "an arena never runs destructors");
    ASSERT(count <= (usize)-1 / sizeof(T));
    T *result = (T *)arena_push_bytes(arena, sizeof(T) * count, alignof(T));

    return result;
}

template <typename T>
inline T *arena_push_no_zero(Arena *arena, usize count = 1)
{
    static_assert(std::is_trivially_destructible<T>::value, "an arena never runs destructors");
    ASSERT(count <= (usize)-1 / sizeof(T));
    T *result = (T *)arena_push_bytes_no_zero(arena, sizeof(T) * count, alignof(T));

    return result;
}

// A block of `parent` as an arena of its own: its lifetime ends with the
// parent's.
inline Arena arena_sub(Arena *parent, usize size)
{
    Arena result = arena_make(arena_push_bytes(parent, size, 16), size);

    return result;
}

inline void arena_reset(Arena *arena)
{
    arena->used = 0;
}

// A place to come back to: scratch work pushes after the mark, restoring
// gives it all back and leaves what came before alone.
struct ArenaMark
{
    Arena *arena;
    usize  used;
};

inline ArenaMark arena_mark(Arena *arena)
{
    ArenaMark result = { arena, arena->used };

    return result;
}

inline void arena_restore(ArenaMark mark)
{
    ASSERT(mark.used <= mark.arena->used);
    mark.arena->used = mark.used;
}

// FixedArray<T>: a fixed capacity, its storage from an arena. It never grows:
// pushing past `capacity` asserts. Walk it with `for (T &x : array)` or
// `array[i]` (checked).
template <typename T>
struct FixedArray
{
    T  *data;
    u32 count;
    u32 capacity;

    T &operator[](u32 index)
    {
        ASSERT(index < count);
        return data[index];
    }

    const T &operator[](u32 index) const
    {
        ASSERT(index < count);
        return data[index];
    }
};

template <typename T>
inline FixedArray<T> array_make(Arena *arena, u32 capacity)
{
    FixedArray<T> result = {};
    result.data = arena_push<T>(arena, capacity);
    result.capacity = capacity;

    return result;
}

// A zeroed slot at the end.
template <typename T>
inline T *array_push(FixedArray<T> *array)
{
    ASSERT(array->count < array->capacity);
    T *result = &array->data[array->count++];
    memset((void *)result, 0, sizeof(T));

    return result;
}

template <typename T>
inline T *array_push(FixedArray<T> *array, const T &value)
{
    ASSERT(array->count < array->capacity);
    T *result = &array->data[array->count++];
    *result = value;

    return result;
}

// The last element moves into the hole: order is not kept.
template <typename T>
inline void array_remove_swap(FixedArray<T> *array, u32 index)
{
    ASSERT(index < array->count);
    array->data[index] = array->data[--array->count];
}

template <typename T>
inline void array_clear(FixedArray<T> *array)
{
    array->count = 0;
}

template <typename T>
inline T *begin(FixedArray<T> &array)
{
    return array.data;
}

template <typename T>
inline T *end(FixedArray<T> &array)
{
    return array.data + array.count;
}

template <typename T>
inline const T *begin(const FixedArray<T> &array)
{
    return array.data;
}

template <typename T>
inline const T *end(const FixedArray<T> &array)
{
    return array.data + array.count;
}

#define PUSH_STRUCT(arena, T)       (arena_push<T>((arena)))
#define PUSH_ARRAY(arena, T, count) (arena_push<T>((arena), (count)))

#endif
