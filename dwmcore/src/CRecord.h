#pragma once

// docs/CRecord.md: a sliding window of samples (a ring buffer) with a running sum. The only instance in the binary is
// CRecord<unsigned int>.

#include "DynArray.h"

template <typename T>
class CRecord
{
public:
    CRecord();
    ~CRecord();

    HRESULT Initialize(UINT cCapacity);
    HRESULT RecordSample(T sample);
    void Reset();

    UINT GetCount() const { return m_cCount; }
    T GetSum() const { return m_sum; }

    UINT m_cCount;              // +0x00 samples in the window
    UINT m_cCapacity;           // +0x04 window size
    UINT m_iNext;               // +0x08 ring position of the next sample
    T m_sum;                    // +0x0C
    DynArray<T, 0> m_samples;   // +0x10 its count is set to the capacity by Initialize
};
static_assert(offsetof(CRecord<UINT>, m_samples) == 0x10, "CRecord layout");
static_assert(sizeof(CRecord<UINT>) == 0x30, "CRecord layout");

// 0x7FF4E101DA4 CRecord<uint>::CRecord<uint>
// m_cCount is not set (the owner zeroes the object or calls Reset before use).
template <typename T>
CRecord<T>::CRecord() : m_samples(nullptr, 0)
{
    m_cCapacity = 0;
    m_iNext = 0;
    m_sum = 0;
}

// 0x7FF4E11A32C CRecord<uint>::~CRecord<uint>
template <typename T>
CRecord<T>::~CRecord()
{
    m_samples.m_cCount = 0;
    m_samples.ShrinkToSize(sizeof(T));
}

// 0x7FF4E0E42A4 CRecord<uint>::Initialize
template <typename T>
HRESULT CRecord<T>::Initialize(UINT cCapacity)
{
    m_cCapacity = cCapacity;
    HRESULT hr = m_samples.Grow(sizeof(T), cCapacity, TRUE);
    if (FAILED(hr))
        DoStackCapture(hr, 126);
    else
        m_samples.m_cCount = m_cCapacity;
    return hr;
}

// 0x7FF4E0D6E90 CRecord<uint>::RecordSample
// E_FAIL before a successful Initialize. A full window drops its oldest sample.
template <typename T>
HRESULT CRecord<T>::RecordSample(T sample)
{
    if (m_samples.m_cCapacity < m_cCapacity)
    {
        DoStackCapture(E_FAIL, 166);
        return E_FAIL;
    }

    T *pSamples = m_samples.GetDataBuffer();
    if (m_cCount == m_cCapacity)
        m_sum -= pSamples[m_iNext];
    pSamples[m_iNext] = sample;
    m_sum += sample;
    m_iNext = (m_iNext + 1) % m_cCapacity;
    if (m_cCount < m_cCapacity)
        m_cCount++;
    return S_OK;
}

// 0x7FF4E1471CC CRecord<uint>::Reset
template <typename T>
void CRecord<T>::Reset()
{
    m_cCount = 0;
    m_iNext = 0;
    m_sum = 0;
}
