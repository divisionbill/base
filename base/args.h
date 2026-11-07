#ifndef BASE_ARGS_H
#define BASE_ARGS_H

// Command lines of the form "--name value" and "--flag". A name given twice:
// the last one counts.

#include "base/core.h"

// The value after `name`, or `fallback`.
inline const char *arg_value(int argc, char **argv, const char *name, const char *fallback)
{
    const char *result = fallback;
    for (int i = 1; i + 1 < argc; ++i)
        if (strcmp(argv[i], name) == 0)
            result = argv[i + 1];

    return result;
}

inline b32 arg_flag(int argc, char **argv, const char *name)
{
    b32 result = 0;
    for (int i = 1; i < argc; ++i)
        if (strcmp(argv[i], name) == 0)
            result = 1;

    return result;
}

#endif
