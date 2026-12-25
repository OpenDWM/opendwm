#pragma once

// docs/CBitRecord.md: a sliding window of boolean samples, one bit each, with the count of set bits.

#include "dwmcore.h"

class CBitRecord
{
public:
    CBitRecord();
    ~CBitRecord();

    // *pcBits: the window size requested (1..2048); receives the size used (rounded up to whole DWORDs).
    HRESULT Initialize(UINT *pcBits, int reserved = 0);
    HRESULT Reset(int reserved = 0);
    HRESULT RecordSample(int fSample);

    UINT GetSetCount() const { return m_cSet; }
    UINT GetSampleCount() const { return m_cSamples; }

    UINT m_iWord;           // +0x00 current DWORD of the buffer
    UINT m_mask;            // +0x04 current bit in it
    UINT m_cSet;            // +0x08 set bits in the window
    UINT m_cBits;           // +0x0C window size in bits
    UINT m_cWords;          // +0x10
    UINT m_cSamples;        // +0x14 samples recorded, at most m_cBits
    UINT *m_pBits;          // +0x18
};
static_assert(offsetof(CBitRecord, m_pBits) == 0x18, "CBitRecord layout");
static_assert(sizeof(CBitRecord) == 0x20, "CBitRecord layout");
