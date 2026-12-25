// docs/CGlyphRunStorage.md

#include "CGlyphRunStorage.h"
#include "WPF.h"
#include "Instrumentation.h"

volatile LONG g_uiCMILGlyphRunCount = 0;

// 0x7FF4E0F1A44 CGlyphRunStorage::~CGlyphRunStorage
CGlyphRunStorage::~CGlyphRunStorage()
{
    WPF::g_pProcessHeap->Free(m_pGlyphPositions);
    InterlockedDecrement(&g_uiCMILGlyphRunCount);
}

// 0x7FF4E0F33C0 CGlyphRunStorage::InitStorage
// The command: a 12-byte header, the glyph count (+0x0C), the bold strength (+0x10), then the positions and the
// indices. cbCmd covers the header and the data.
HRESULT CGlyphRunStorage::InitStorage(const MILCMD_GLYPHRUN_CREATE *pCmd, UINT cbCmd)
{
    HRESULT hr = UCEERR_MALFORMEDPACKET;
    UINT line;
    const BYTE *pbCmd = reinterpret_cast<const BYTE *>(pCmd);
    UINT cGlyphs;
    if (cbCmd < 0x14 || (cGlyphs = *reinterpret_cast<const UINT *>(pbCmd + 0x0C)) == 0)
    {
        line = 58;
        goto Error;
    }
    if (cGlyphs > 0xFFFF)
    {
        line = 72;
        goto Error;
    }

    {
        m_glyphCount = (WORD)cGlyphs;
        const BYTE *pData = pbCmd + 0x14;
        m_boldStrength = *reinterpret_cast<const int *>(pbCmd + 0x10);
        UINT cbPositions = 4 * (UINT)m_glyphCount - 4;
        UINT cbIndices = 2 * (UINT)m_glyphCount;
        const BYTE *pIndices = pData + cbPositions;
        const BYTE *pEnd = pIndices + cbIndices;
        UINT cbData = cbIndices + cbPositions;
        if (pbCmd >= pData || pData > pIndices || pIndices > pEnd || pEnd > pbCmd + cbCmd)
        {
            line = 99;
            goto Error;
        }

        BYTE *pBlock = (BYTE *)WPF::g_pProcessHeap->Alloc(cbData);
        if (!pBlock)
        {
            hr = E_OUTOFMEMORY;
            line = 107;
            goto Error;
        }
        m_pGlyphPositions = reinterpret_cast<float *>(pBlock);
        m_pGlyphIndices = reinterpret_cast<WORD *>(pBlock + cbPositions);
        memcpy(pBlock, pData, cbData);
        hr = SecurityCheck();
        if (FAILED(hr))
        {
            line = 117;
            goto Error;
        }
        return hr;
    }

Error:
    DoStackCapture(hr, line);
    m_glyphCount = 0;
    return hr;
}

// 0x7FF4E0F34C4 CGlyphRunStorage::SecurityCheck
// Rejects positions beyond +-5368709.11875 (or NaN) and runs whose bounds, with 4 pixels of slack each way, exceed
// 1250 square pixels. The run is one line: its height term is (0 - 0 + 4).
HRESULT CGlyphRunStorage::SecurityCheck()
{
    HRESULT hr = S_OK;
    double minX = 0.0, maxX = 0.0;
    const float *p = m_pGlyphPositions;
    for (UINT i = 1; i < m_glyphCount; i++, p++)
    {
        double x = *p;
        if (!(5368709.11875 >= fabs(x)))
        {
            hr = UCEERR_MALFORMEDPACKET;
            DoStackCapture(hr, 170);
            return hr;
        }
        if (minX > x)
            minX = x;
        else if (x > maxX)
            maxX = x;
    }
    if (!(1250.0 >= (maxX - minX + 4.0) * (0.0 - 0.0 + 4.0)))
    {
        hr = UCEERR_MALFORMEDPACKET;
        DoStackCapture(hr, 201);
    }
    return hr;
}
