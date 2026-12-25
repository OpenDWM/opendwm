// docs/CBitRecord.md

#include "CBitRecord.h"
#include "WPF.h"
#include "Instrumentation.h"

// 0x7FF4E101CA0 CBitRecord::CBitRecord
CBitRecord::CBitRecord()
{
    m_iWord = 0;
    m_mask = 0;
    m_cSet = 0;
    m_cBits = 0;
    m_cWords = 0;
    m_cSamples = 0;
    m_pBits = nullptr;
}

// 0x7FF4E11A444 CBitRecord::~CBitRecord
CBitRecord::~CBitRecord()
{
    GpFree(m_pBits);
}

// 0x7FF4E0E3A58 CBitRecord::Initialize
// The second argument is not used by the binary.
HRESULT CBitRecord::Initialize(UINT *pcBits, int reserved)
{
    HRESULT hr;
    const HRESULT hrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);

    UINT cBits = *pcBits;
    if (!cBits || cBits > 0x800)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 69);
        return hr;
    }

    if (cBits != m_cBits)
    {
        if (m_pBits)
        {
            GpFree(m_pBits);
            m_pBits = nullptr;
        }

        m_cBits = *pcBits;
        UINT cRounded = *pcBits + 31;
        if (cRounded < *pcBits)
        {
            m_cWords = 0xFFFFFFFF;
            hr = hrOverflow;
            DoStackCapture(hr, 85);
            return hr;
        }
        m_cWords = cRounded >> 5;

        UINT64 cBitsUsed = 32ull * m_cWords;
        if (cBitsUsed > 0xFFFFFFFF)
        {
            m_cBits = 0xFFFFFFFF;
            hr = hrOverflow;
            DoStackCapture(hr, 89);
            return hr;
        }
        m_cBits = (UINT)cBitsUsed;

        hr = WPF::HrMalloc(0, sizeof(UINT), m_cWords, &m_pBits);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 96);
            return hr;
        }
        *pcBits = m_cBits;
    }

    hr = Reset(reserved);
    if (FAILED(hr))
        DoStackCapture(hr, 101);
    return hr;
}

// 0x7FF4E0E37E0 CBitRecord::Reset
// The argument is not used by the binary.
HRESULT CBitRecord::Reset(int reserved)
{
    UNREFERENCED_PARAMETER(reserved);

    m_cSamples = 0;
    if (!m_pBits)
    {
        DoStackCapture(E_FAIL, 123);
        return E_FAIL;
    }

    m_cSet = 0;
    memset(m_pBits, 0, sizeof(UINT) * m_cWords);
    m_iWord = 0;
    m_mask = 1;
    return S_OK;
}

// 0x7FF4E0B46A4 CBitRecord::RecordSample
HRESULT CBitRecord::RecordSample(int fSample)
{
    if (!m_pBits)
    {
        DoStackCapture(E_FAIL, 168);
        return E_FAIL;
    }

    BOOL fSet = fSample != 0;
    UINT word = m_pBits[m_iWord];
    if (fSet != ((word & m_mask) != 0))
    {
        if (fSet)
        {
            m_pBits[m_iWord] = m_mask | word;
            ++m_cSet;
        }
        else
        {
            m_pBits[m_iWord] = word & ~m_mask;
            --m_cSet;
        }
    }

    m_mask *= 2;
    if (!m_mask)
    {
        m_mask = 1;
        m_iWord = (m_iWord + 1) % m_cWords;
    }

    UINT cSamples = m_cSamples + 1 < m_cBits ? m_cSamples + 1 : m_cBits;
    m_cSamples = cSamples;
    return S_OK;
}
