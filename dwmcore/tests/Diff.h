#pragma once

// Helpers for the differential tests: a deterministic random source, bitwise comparison, and the original's functions.

#include "Test.h"
#include "OrigDwmcore.h"
#include <string.h>

// Original functions by IDA address (see OrigDwmcore.h). Returns nullptr when the original cannot be mapped.
template <typename TFn>
TFn Orig(ULONGLONG ea)
{
    if (!OrigDwmcore::Load())
        return nullptr;
    return OrigDwmcore::Function<TFn>(ea);
}

// xorshift64: the same sequence on every run.
struct TestRandom
{
    unsigned long long state = 0x9E3779B97F4A7C15ull;

    unsigned long long Next()
    {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return state;
    }

    unsigned int NextUInt(unsigned int limit) { return (unsigned int)(Next() % limit); }

    // Mostly ordinary values, with zeros, integers, halves, huge values, infinities and NaNs mixed in.
    float NextFloat()
    {
        switch (NextUInt(16))
        {
        case 0:
            return 0.0f;
        case 1:
            return (float)((int)NextUInt(2000) - 1000);
        case 2:
            return (float)((int)NextUInt(2000) - 1000) + 0.5f;
        case 3:
        {
            unsigned int bits = (unsigned int)Next();
            float f;
            memcpy(&f, &bits, sizeof(f));
            return f;
        }
        case 4:
            return (NextUInt(2) ? 1.0f : -1.0f) * 1.0e30f * (float)(NextUInt(1000) + 1);
        default:
            return ((float)(Next() & 0xFFFFFF) / 16777216.0f - 0.5f) * (float)(1 << NextUInt(12));
        }
    }

    // Finite values only.
    float NextFiniteFloat()
    {
        for (;;)
        {
            float f = NextFloat();
            if (f == f && f - f == 0.0f)
                return f;
        }
    }
};

inline bool SameBits(const void *a, const void *b, size_t cb)
{
    return memcmp(a, b, cb) == 0;
}

// Prints the differing DWORDs of two objects (for diagnosing a CHECK_SAME failure).
inline void PrintDiff(const void *a, const void *b, size_t cb)
{
    const unsigned int *pa = (const unsigned int *)a, *pb = (const unsigned int *)b;
    for (size_t i = 0; i < cb / 4; ++i)
    {
        if (pa[i] != pb[i])
            printf("    +0x%02zX: 0x%08X vs 0x%08X\n", 4 * i, pa[i], pb[i]);
    }
}

#define CHECK_SAME(a, b)                                                                            \
    do                                                                                              \
    {                                                                                               \
        static_assert(sizeof(a) == sizeof(b), "CHECK_SAME sizes");                                  \
        if (!SameBits(&(a), &(b), sizeof(a)))                                                       \
        {                                                                                           \
            printf("  FAILED %s(%d): %s and %s differ\n", __FILE__, __LINE__, #a, #b);              \
            ++g_cFailures;                                                                          \
        }                                                                                           \
    } while (0)

// Stops a loop after the first few mismatches so a broken function does not flood the output.
#define CHECK_SAME_LIMITED(a, b, cFailuresMax)                                                      \
    do                                                                                              \
    {                                                                                               \
        if (!SameBits(&(a), &(b), sizeof(a)))                                                       \
        {                                                                                           \
            printf("  FAILED %s(%d): %s and %s differ\n", __FILE__, __LINE__, #a, #b);              \
            ++g_cFailures;                                                                          \
            if (--(cFailuresMax) <= 0)                                                              \
                return;                                                                             \
        }                                                                                           \
    } while (0)
