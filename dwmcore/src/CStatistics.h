#pragma once

// Statistics of a stream of samples: count, sum, mean, mean square, variance, minimum and maximum over every sample
// recorded, and the same (without min/max) over a sliding window. The only instance in the binary is
// CStatistics<unsigned __int64> (Globals.md section 9; owners in layer 6). All arithmetic is in double.

#include "WPF.h"
#include "Instrumentation.h"
#include <emmintrin.h>

// The original's unsigned 64-bit to double conversion (the VS2008 sequence): a signed conversion, then 2^64 added for
// values with the top bit set. It rounds twice, so it can differ from the correctly rounded (double)v of newer compilers.
inline double UInt64ToDoubleLegacy(unsigned __int64 v)
{
    double d = (double)(__int64)v;
    if ((__int64)v < 0)
        d = d + 18446744073709551616.0;
    return d;
}

// The same for float (cvtsi2ss, then 2^64 added).
inline float UInt64ToFloatLegacy(unsigned __int64 v)
{
    float f = (float)(__int64)v;
    if ((__int64)v < 0)
        f = f + 18446744073709551616.0f;
    return f;
}

// The original's float to unsigned 64-bit conversion: values above 2^63 are reduced by 2^63 and get the top bit back,
// unless they are still out of range (cvttss2si then gives 0x8000000000000000). NaN and negative values go through
// cvttss2si as they are.
inline unsigned __int64 FloatToUInt64Legacy(float f)
{
    const float two63 = 9223372036854775808.0f;
    unsigned __int64 adjust = 0;
    if (f > two63)
    {
        f = f - two63;
        if (!(f >= two63))
            adjust = 0x8000000000000000ull;
    }
    return (unsigned __int64)_mm_cvttss_si64(_mm_set_ss(f)) + adjust;
}

inline double ToDoubleLegacy(unsigned __int64 v) { return UInt64ToDoubleLegacy(v); }
inline double ToDoubleLegacy(UINT v) { return (double)v; }

template <typename T>
class CStatistics
{
public:
    CStatistics();
    ~CStatistics();

    HRESULT Initialize(UINT cWindow);
    HRESULT RecordSample(T sample);
    void Reset();

    UINT m_cTotal;              // +0x00 every sample recorded
    double m_sumTotal;          // +0x08
    double m_sumSquaresTotal;   // +0x10
    double m_meanTotal;         // +0x18
    double m_meanSquareTotal;   // +0x20
    double m_varianceTotal;     // +0x28 sample variance, from the second sample
    T m_min;                    // +0x30
    T m_max;                    // +0x38
    UINT m_cWindow;             // +0x40 samples in the window
    double m_meanWindow;        // +0x48
    double m_sumWindow;         // +0x50
    double m_sumSquaresWindow;  // +0x58
    double m_varianceWindow;    // +0x60
    double m_meanSquareWindow;  // +0x68
    UINT m_cCapacity;           // +0x70 window size
    UINT m_iNext;               // +0x74 ring position of the next sample
    T *m_pSamples;              // +0x78 the window (process heap)
};
static_assert(offsetof(CStatistics<unsigned __int64>, m_cWindow) == 0x40, "CStatistics layout");
static_assert(offsetof(CStatistics<unsigned __int64>, m_cCapacity) == 0x70, "CStatistics layout");
static_assert(sizeof(CStatistics<unsigned __int64>) == 0x80, "CStatistics layout");

// 0x7FF4E101A40 CStatistics<unsigned __int64>::CStatistics<unsigned __int64>
template <typename T>
CStatistics<T>::CStatistics()
{
    m_cCapacity = 0;
    m_iNext = 0;
    m_pSamples = nullptr;
    Reset();
}

// 0x7FF4E11A31C CStatistics<unsigned __int64>::~CStatistics<unsigned __int64>
template <typename T>
CStatistics<T>::~CStatistics()
{
    GpFree(m_pSamples);
}

// 0x7FF4E0E3D00 CStatistics<unsigned __int64>::Initialize
template <typename T>
HRESULT CStatistics<T>::Initialize(UINT cWindow)
{
    if (m_pSamples)
    {
        GpFree(m_pSamples);
        m_pSamples = nullptr;
    }

    UINT64 cb = (UINT64)sizeof(T) * cWindow;
    if (cb > 0xFFFFFFFF)
    {
        HRESULT hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        DoStackCapture(hr, 165);
        return hr;
    }

    m_pSamples = (T *)GpMalloc(0, (UINT)cb);
    if (!m_pSamples)
    {
        DoStackCapture(E_OUTOFMEMORY, 169);
        return E_OUTOFMEMORY;
    }

    m_cCapacity = cWindow;
    Reset();
    return S_OK;
}

// 0x7FF4E0C6CE0 CStatistics<unsigned __int64>::RecordSample
template <typename T>
HRESULT CStatistics<T>::RecordSample(T sample)
{
    if (!m_pSamples)
    {
        DoStackCapture(E_FAIL, 226);
        return E_FAIL;
    }

    if (m_cWindow == m_cCapacity)
    {
        m_sumWindow = m_sumWindow - ToDoubleLegacy(m_pSamples[m_iNext]);
        double oldest = ToDoubleLegacy(m_pSamples[m_iNext]);
        m_sumSquaresWindow = m_sumSquaresWindow - oldest * oldest;
    }
    m_pSamples[m_iNext] = sample;
    m_iNext = (m_iNext + 1) % m_cCapacity;
    if (m_cWindow < m_cCapacity)
        m_cWindow++;

    double value = ToDoubleLegacy(sample);
    double square = value * value;

    UINT c = m_cWindow;
    double sum = value + m_sumWindow;
    double sumSquares = square + m_sumSquaresWindow;
    m_sumWindow = sum;
    m_sumSquaresWindow = sumSquares;
    m_meanWindow = sum / (double)c;
    m_meanSquareWindow = sumSquares / (double)c;
    if (c > 1)
        m_varianceWindow = ((double)c * sumSquares - sum * sum) / (double)(c * (c - 1));

    c = ++m_cTotal;
    sum = value + m_sumTotal;
    sumSquares = square + m_sumSquaresTotal;
    m_sumTotal = sum;
    m_sumSquaresTotal = sumSquares;
    m_meanTotal = sum / (double)c;
    m_meanSquareTotal = sumSquares / (double)c;
    if (c > 1)
        m_varianceTotal = ((double)c * sumSquares - sum * sum) / (double)(c * (c - 1));

    if (c == 1)
    {
        m_min = sample;
        m_max = sample;
    }
    else
    {
        if (sample < m_min)
            m_min = sample;
        if (sample > m_max)
            m_max = sample;
    }
    return S_OK;
}

// 0x7FF4E0E3D78 CStatistics<unsigned __int64>::Reset
// The window position is restarted; the samples stay allocated.
template <typename T>
void CStatistics<T>::Reset()
{
    m_cWindow = 0;
    m_cTotal = 0;
    m_iNext = 0;
    m_meanWindow = 0;
    m_meanSquareWindow = 0;
    m_varianceWindow = 0;
    m_sumWindow = 0;
    m_sumSquaresWindow = 0;
    m_meanTotal = 0;
    m_meanSquareTotal = 0;
    m_varianceTotal = 0;
    m_sumTotal = 0;
    m_sumSquaresTotal = 0;
    m_min = 0;
    m_max = 0;
}
