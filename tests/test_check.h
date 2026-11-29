#pragma once

#include <cstdio>

// Mini cadre de test sans dépendance externe
inline int g_testFailures = 0;

#define CHECK(condition)                                                    \
    do {                                                                    \
        if (!(condition)) {                                                 \
            std::fprintf(stderr, "%s:%d: ECHEC : %s\n", __FILE__, __LINE__, \
                         #condition);                                       \
            ++g_testFailures;                                               \
        }                                                                   \
    } while (0)

#define TEST_RESULT() (g_testFailures == 0 ? 0 : 1)
