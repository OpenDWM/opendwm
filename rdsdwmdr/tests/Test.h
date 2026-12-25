#pragma once

// Minimal test framework (no C++ standard library, matching the rest of the project; copied from ../dwmapi/tests).

#include <stdio.h>

struct TestCase
{
    const char *name;
    void (*pfn)();
    TestCase *pNext;
};

extern TestCase *g_pFirstTest;
extern int g_cFailures;

struct TestRegistrar
{
    TestRegistrar(TestCase *pTest)
    {
        TestCase **pp = &g_pFirstTest;
        while (*pp)
            pp = &(*pp)->pNext;
        *pp = pTest;
    }
};

#define TEST(name)                                                      \
    static void Test_##name();                                          \
    static TestCase s_test_##name = { #name, Test_##name, nullptr };    \
    static TestRegistrar s_registrar_##name(&s_test_##name);            \
    static void Test_##name()

#define CHECK(cond)                                                                 \
    do                                                                              \
    {                                                                               \
        if (!(cond))                                                                \
        {                                                                           \
            printf("  FAILED %s(%d): %s\n", __FILE__, __LINE__, #cond);             \
            ++g_cFailures;                                                          \
        }                                                                           \
    } while (0)

#define CHECK_EQ(a, b)                                                              \
    do                                                                              \
    {                                                                               \
        long long _a = (long long)(a), _b = (long long)(b);                         \
        if (_a != _b)                                                               \
        {                                                                           \
            printf("  FAILED %s(%d): %s == %s (%lld vs %lld, 0x%llX vs 0x%llX)\n",  \
                   __FILE__, __LINE__, #a, #b, _a, _b, _a, _b);                     \
            ++g_cFailures;                                                          \
        }                                                                           \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                       \
    do                                                                              \
    {                                                                               \
        double _a = (double)(a), _b = (double)(b);                                  \
        if (!(_a - _b <= (eps) && _b - _a <= (eps)))                                \
        {                                                                           \
            printf("  FAILED %s(%d): %s ~= %s (%.9g vs %.9g)\n",                    \
                   __FILE__, __LINE__, #a, #b, _a, _b);                             \
            ++g_cFailures;                                                          \
        }                                                                           \
    } while (0)
