#pragma once

#include <cstdio>

extern int g_failedChecks;

#define CHECK(condition)                                                                 \
    do                                                                                   \
    {                                                                                    \
        if(!(condition))                                                                 \
        {                                                                                \
            std::fprintf(stderr, "    %s:%d: %s\n", __FILE__, __LINE__, #condition);     \
            g_failedChecks++;                                                            \
        }                                                                                \
    } while(false)

#define CHECK_EQUAL(value, expected)                                                                      \
    do                                                                                                    \
    {                                                                                                     \
        const long long valueNow = static_cast<long long>(value);                                         \
        const long long valueExpected = static_cast<long long>(expected);                                 \
        if(valueNow != valueExpected)                                                                     \
        {                                                                                                 \
            std::fprintf(stderr, "    %s:%d: %s is %lld and not %lld\n", __FILE__, __LINE__, #value, valueNow, valueExpected); \
            g_failedChecks++;                                                                             \
        }                                                                                                 \
    } while(false)

struct Test
{
    const char* name;
    void (*run)();
    Test* next;

    static Test* first;
    Test(const char* name, void (*run)()) : name(name), run(run), next(first) { first = this; }
};

// Every test runs in a process of its own, a few times with other seeds
#define TEST(name)                          \
    static void name();                     \
    static Test test_##name(#name, name);   \
    static void name()
