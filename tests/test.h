#ifndef TESTS_TEST_H
#define TESTS_TEST_H

// What the test programs share: CHECK counts a failure and goes on, so one
// run shows every broken check, unlike ASSERT.

#include "base/core.h"

inline u32 test_failures;

#define CHECK(condition)                                                         \
    do                                                                           \
    {                                                                            \
        if (!(condition))                                                        \
        {                                                                        \
            printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            test_failures += 1;                                                  \
        }                                                                        \
    } while (0)

// The program's exit code: 0 when every check held.
inline int test_report(const char *program)
{
    if (test_failures)
        printf("%s: %u checks failed\n", program, test_failures);
    else
        printf("%s: ok\n", program);
    int result = test_failures ? 1 : 0;

    return result;
}

#endif
