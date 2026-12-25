// docs/CD3DGlyphBank.md

#include "CD3DGlyphBank.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DGlyphTank.h"
#include "CD3DResourceManager.h"
#include "CD3DSurface.h"
#include "CGlyphRunStorage.h"
#include "Instrumentation.h"
#include "MilMath.h"

static const UINT c_cMaxTanks = 10;

// (inlined in CD3DDeviceLevel1::CD3DDeviceLevel1)
CD3DGlyphBank::CD3DGlyphBank()
    : m_pDevice(nullptr), m_pManager(nullptr), m_pTanks(nullptr), m_pOneOffTank(nullptr), m_uTankWidth(0),
      m_uMaxTankHeight(0), m_uSubGlyphWidthLimit(0), m_cbUploadBuffer(0), m_pUploadBuffer(nullptr)
{
}

// 0x7FF4E1177EC CD3DGlyphBank::~CD3DGlyphBank
CD3DGlyphBank::~CD3DGlyphBank()
{
    while (m_pTanks)
    {
        CD3DGlyphTank *pTank = m_pTanks;
        m_pTanks = pTank->m_pNext;
        pTank->Release();
    }
    if (m_pOneOffTank)
        m_pOneOffTank->Release();
    GpFree(m_pUploadBuffer);
}

// 0x7FF4E103B9C CD3DGlyphBank::Init
// The tanks are as wide as the device allows (at most 2048) and at most 256 rows; E_FAIL below 256 x 64.
HRESULT CD3DGlyphBank::Init(CD3DDeviceLevel1 *pDevice, CD3DResourceManager *pManager)
{
    m_pDevice = pDevice;
    m_pManager = pManager;
    m_uTankWidth = pDevice->GetCaps().m_uMaxTextureWidth;
    if (m_uTankWidth > 2048)
        m_uTankWidth = 2048;
    m_uMaxTankHeight = pDevice->GetCaps().m_uMaxTextureHeight;
    if (m_uMaxTankHeight > 256)
        m_uMaxTankHeight = 256;
    m_uSubGlyphWidthLimit = 3 * (m_uTankWidth / 3);
    if (m_uTankWidth < 256 || m_uMaxTankHeight < 64)
        return E_FAIL;
    return S_OK;
}

// 0x7FF4E0C29C8 CD3DGlyphBank::ReleaseStubs
// Drops the tanks whose texture was destroyed (lost device, eviction).
void CD3DGlyphBank::ReleaseStubs()
{
    CD3DGlyphTank **ppTank = &m_pTanks;
    while (*ppTank)
    {
        CD3DGlyphTank *pTank = *ppTank;
        if (pTank->IsValid())
        {
            ppTank = &pTank->m_pNext;
        }
        else
        {
            *ppTank = pTank->m_pNext;
            pTank->Release();
        }
    }
}

// 0x7FF4E0C25A4 CD3DGlyphBank::ReleaseLazyTanks
// Destroys the tanks (but the newest) at least half of whose allocations were freed.
void CD3DGlyphBank::ReleaseLazyTanks()
{
    if (!m_pTanks)
        return;
    CD3DGlyphTank **ppTank = &m_pTanks->m_pNext;
    while (*ppTank)
    {
        CD3DGlyphTank *pTank = *ppTank;
        if ((UINT)(2 * pTank->m_uFreedArea) < pTank->m_uAllocatedArea)
        {
            ppTank = &pTank->m_pNext;
        }
        else
        {
            *ppTank = pTank->m_pNext;
            pTank->DestroyAndRelease();
        }
    }
}

// 0x7FF4E0C2A0C CD3DGlyphBank::CollectGarbage
// Once per frame: drops dead and mostly freed tanks, ages the usage counters and frees the painters' huge blocks.
void CD3DGlyphBank::CollectGarbage()
{
    ReleaseStubs();
    ReleaseLazyTanks();
    for (CD3DGlyphTank *pTank = m_pTanks; pTank; pTank = pTank->m_pNext)
    {
        UINT uUsed = pTank->m_uUsedThisPeriod;
        pTank->m_uUsedThisPeriod = 0;
        pTank->m_uUsedLastPeriod = uUsed;
    }
    m_painterMemory.CleanHuge();
}

// 0x7FF4E0FA210 CD3DGlyphBank::CreateTank
HRESULT CD3DGlyphBank::CreateTank(UINT uHeight, BOOL fPersistent)
{
    CD3DSurface *pSurface = nullptr;
    D3D10_TEXTURE2D_DESC desc = {};
    desc.Width = m_uTankWidth;
    desc.Height = uHeight;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;
    desc.Usage = D3D10_USAGE_DEFAULT;
    desc.BindFlags = D3D10_BIND_SHADER_RESOURCE;

    HRESULT hr = CD3DSurface::Create(m_pDevice->GetResourceManager(), desc, nullptr, &pSurface);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 463);
    }
    else
    {
        CD3DGlyphTank *pTank = HeapNewClear<CD3DGlyphTank>(pSurface, m_uTankWidth, uHeight,
                                                           static_cast<IMILPoolManager *>(m_pManager));
        if (!pTank)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 471);
        }
        else
        {
            pTank->AddRef();
            if (fPersistent)
            {
                pTank->m_pNext = m_pTanks;
                m_pTanks = pTank;
            }
            else
            {
                if (m_pOneOffTank)
                    m_pOneOffTank->DestroyAndRelease();
                m_pOneOffTank = pTank;
            }
        }
    }
    if (pSurface)
        pSurface->Release();
    return hr;
}

// 0x7FF4E0F28C8 CD3DGlyphBank::AllocRect
// A persistent rectangle goes into the newest tank; when it is full the tank is replaced by one twice as tall (until
// the maximum height), then a new tank is added, and at 10 tanks the least used one is reset for reuse. Before the
// first tank (or with many runs alive) tanks get the full height. A one-off rectangle goes into the one-off tank.
HRESULT CD3DGlyphBank::AllocRect(UINT uWidth, UINT uHeight, BOOL fPersistent, CD3DGlyphTank **ppTank,
                                 POINT *pptLocation)
{
    HRESULT hr = S_OK;
    if (!fPersistent)
    {
        if (!m_pOneOffTank || m_pOneOffTank->m_uHeight < uHeight)
        {
            hr = CreateTank(RoundToPow2(uHeight), FALSE);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 170);
                return hr;
            }
        }
        hr = m_pOneOffTank->AllocRect(uWidth, uHeight, pptLocation);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 173);
            return hr;
        }
        *ppTank = m_pOneOffTank;
        return hr;
    }

    while (m_pTanks && !m_pTanks->IsValid())
    {
        CD3DGlyphTank *pTank = m_pTanks;
        m_pTanks = pTank->m_pNext;
        pTank->Release();
    }

    bool fNewTank = true;
    if (m_pTanks)
    {
        for (;;)
        {
            hr = m_pTanks->AllocRect(uWidth, uHeight, pptLocation);
            if (SUCCEEDED(hr))
            {
                fNewTank = false;
                break;
            }
            CD3DGlyphTank *pTank = m_pTanks;
            UINT uTankHeight = pTank->m_uHeight;
            if (uTankHeight == m_uMaxTankHeight)
                break;
            m_pTanks = pTank->m_pNext;
            pTank->DestroyAndRelease();
            UINT uNewHeight = 2 * uTankHeight;
            if (uNewHeight < uHeight)
                uNewHeight = RoundToPow2(uHeight);
            hr = CreateTank(uNewHeight, TRUE);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 212);
                return hr;
            }
        }
    }

    if (fNewTank)
    {
        ReleaseStubs();

        UINT cTanks = 0;
        for (CD3DGlyphTank *pTank = m_pTanks; pTank; pTank = pTank->m_pNext)
            cTanks++;

        CD3DGlyphTank *pReused = nullptr;
        if (cTanks == c_cMaxTanks)
        {
            // The tank least used over the last two periods.
            CD3DGlyphTank **ppLeast = &m_pTanks;
            UINT uLeast = m_pTanks->m_uUsedLastPeriod;
            if ((int)m_pTanks->m_uUsedThisPeriod > (int)uLeast)
                uLeast = m_pTanks->m_uUsedThisPeriod;
            for (CD3DGlyphTank **ppCandidate = &m_pTanks->m_pNext; *ppCandidate; ppCandidate = &(*ppCandidate)->m_pNext)
            {
                UINT uUsed = (*ppCandidate)->m_uUsedLastPeriod;
                if ((int)(*ppCandidate)->m_uUsedThisPeriod > (int)uUsed)
                    uUsed = (*ppCandidate)->m_uUsedThisPeriod;
                if (uUsed < uLeast)
                {
                    uLeast = uUsed;
                    ppLeast = ppCandidate;
                }
            }
            CD3DGlyphTank *pLeast = *ppLeast;
            *ppLeast = pLeast->m_pNext;
            pReused = pLeast->StubifyForReuseAndRelease();
            if (pReused)
            {
                pReused->AddRef();
                if (pReused->m_uHeight < uHeight)
                {
                    pReused->DestroyAndRelease();
                    pReused = nullptr;
                }
            }
        }

        if (pReused)
        {
            pReused->m_pNext = m_pTanks;
            m_pTanks = pReused;
        }
        else
        {
            UINT uNewHeight = (m_pTanks || g_uiCMILGlyphRunCount > 20) ? m_uMaxTankHeight : RoundToPow2(uHeight);
            hr = CreateTank(uNewHeight, TRUE);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 280);
                return hr;
            }
        }

        hr = m_pTanks->AllocRect(uWidth, uHeight, pptLocation);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 285);
            return hr;
        }
    }

    *ppTank = m_pTanks;
    return hr;
}

// 0x7FF4E0F2640 CD3DGlyphBank::RectFillAlpha
// Uploads the part rcSubGlyph of the alpha map (whose box is rcAlpha) to the tank at ptLocation, with zeros where
// the sub-glyph's rectangle (it is padded) lies outside the alpha map.
HRESULT CD3DGlyphBank::RectFillAlpha(CD3DGlyphTank *pTank, const POINT &ptLocation, const BYTE *pAlpha,
                                     const RECT &rcAlpha, const RECT &rcSubGlyph)
{
    size_t cbRow = (size_t)(rcSubGlyph.right - rcSubGlyph.left);
    __int64 cRows = rcSubGlyph.bottom - rcSubGlyph.top;
    __int64 alphaStride = rcAlpha.right - rcAlpha.left;
    CD3DSurface *pSurface = pTank->m_pSurface;

    HRESULT hr = EnsureBufferSize(0, (UINT)((int)cbRow * (int)cRows), &m_cbUploadBuffer,
                                  reinterpret_cast<void **>(&m_pUploadBuffer));
    if (FAILED(hr))
    {
        DoStackCapture(hr, 344);
        return hr;
    }

    // Row y, column x of the sub-glyph is at pBase + cbRow * y + x.
    BYTE *pBase = m_pUploadBuffer - cbRow * rcSubGlyph.top - rcSubGlyph.left;
    const BYTE *pSource = pAlpha - alphaStride * rcAlpha.top - rcAlpha.left;

    LONG y = rcSubGlyph.top;
    while (y < rcAlpha.top)
        memset(pBase + cbRow * y++ + rcSubGlyph.left, 0, cbRow);

    LONG bottom = rcAlpha.bottom < rcSubGlyph.bottom ? rcAlpha.bottom : rcSubGlyph.bottom;
    LONG left = rcAlpha.left > rcSubGlyph.left ? rcAlpha.left : rcSubGlyph.left;
    LONG right = rcAlpha.right < rcSubGlyph.right ? rcAlpha.right : rcSubGlyph.right;
    if (right <= left)
    {
        while (y < bottom)
            memset(pBase + cbRow * y++ + rcSubGlyph.left, 0, cbRow);
    }
    else
    {
        for (; y < bottom; y++)
        {
            BYTE *pRow = pBase + cbRow * y;
            memset(pRow + rcSubGlyph.left, 0, left - rcSubGlyph.left);
            memcpy(pRow + left, pSource + alphaStride * y + left, right - left);
            memset(pRow + right, 0, rcSubGlyph.right - right);
        }
    }

    while (y < rcSubGlyph.bottom)
        memset(pBase + cbRow * y++ + rcSubGlyph.left, 0, cbRow);

    RECT rcDest = { ptLocation.x, ptLocation.y, ptLocation.x + (LONG)cbRow, ptLocation.y + (LONG)cRows };
    m_pDevice->UpdateSubresource(pSurface->m_pTexture, &rcDest, m_pUploadBuffer, (UINT)cbRow, 1);
    return hr;
}
