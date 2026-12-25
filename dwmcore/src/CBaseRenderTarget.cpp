// docs/CBaseRenderTarget.md

#include "CBaseRenderTarget.h"
#include "Instrumentation.h"
#include "WPF.h"
#include "MilMath.h"

const IID IID_IRenderTargetInternal = { 0xB73B1159, 0xA295, 0x4C76, { 0xBB, 0x56, 0xC1, 0x8E, 0x28, 0x2A, 0xE0, 0x07 } };
const IID IID_IMILRenderTarget = { 0x4D36818F, 0x9CEA, 0x40F4, { 0x86, 0x36, 0x96, 0xA0, 0x68, 0x56, 0x68, 0x69 } };
const IID IID_IMILRenderTargetHWND = { 0xA375E713, 0x3DBE, 0x4A03, { 0x87, 0x2B, 0x75, 0x50, 0x06, 0x21, 0x45, 0x61 } };
const IID IID_IMILRenderTargetBitmap = { 0xFBDBEF76, 0xE398, 0x45AA, { 0x83, 0x45, 0xB8, 0x1D, 0xBD, 0x7F, 0x3A, 0x74 } };
const IID IID_CMetaBitmapRenderTarget = { 0x0CCD7824, 0xDC16, 0x4D09, { 0xBC, 0xA8, 0x6B, 0x09, 0xC4, 0xEF, 0x55, 0x35 } };

// 0x7FF4E0BCA44 IntersectCAliasedClipWithSurfaceRect
bool IntersectCAliasedClipWithSurfaceRect(const CAliasedClip *pClip, const CMILSurfaceRect &rcSurface,
                                          CMILSurfaceRect *prcResult)
{
    if (!pClip || pClip->m_fUnclipped)
    {
        *prcResult = rcSurface;
        return prcResult->right > prcResult->left && prcResult->bottom > prcResult->top;
    }
    MilRectF rc = pClip->m_rc;
    return IntersectAliasedBoundsRectFWithSurfaceRect(rc, rcSurface, prcResult);
}

// 0x7FF4E0EF7A4 CBaseRenderTarget::CBaseRenderTarget
CBaseRenderTarget::CBaseRenderTarget()
{
    m_uWidth = 0;
    m_uHeight = 0;
    m_deviceTransform.SetToIdentity();
    m_rcSurface.left = 0;
    m_rcSurface.top = 0;
    m_rcSurface.right = 0;
    m_rcSurface.bottom = 0;
    m_pInvalid = nullptr;
    m_cInvalidCapacity = 0;
    m_fInvalidAll = false;
}

// 0x7FF4E0EFAB0 CBaseRenderTarget::~CBaseRenderTarget
CBaseRenderTarget::~CBaseRenderTarget()
{
    WPF::g_pProcessHeap->Free(m_pInvalid);
}

// 0x7FF4E0EF804 CBaseRenderTarget::Init
HRESULT CBaseRenderTarget::Init()
{
    m_rcSurface.left = 0;
    m_rcSurface.top = 0;
    m_rcSurface.right = m_uWidth;
    m_rcSurface.bottom = m_uHeight;

    ColorSpace colorSpace = GetColorSpace();
    if (colorSpace == ColorSpace_sRGB)
        m_rOpacityCutoff = 0.00014907572f;      // 0x391C5136
    else if (colorSpace == ColorSpace_scRGB)
        m_rOpacityCutoff = 1.17549435e-38f;     // 0x00800000

    m_cInvalidCapacity = 8;
    HRESULT hr = WPF::g_pProcessHeap->Realloc(reinterpret_cast<void **>(&m_pInvalid), 160);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 193);
    }
    else
    {
        m_pInvalid->dwSize = 32;
        m_pInvalid->iType = 1;
        m_pInvalid->nCount = 0;
        m_pInvalid->rcBound.left = 0x7FFFFFFF;
        m_pInvalid->rcBound.top = 0x7FFFFFFF;
        m_pInvalid->rcBound.right = 0x80000000;
        m_pInvalid->rcBound.bottom = 0x80000000;
    }
    return hr;
}

// 0x7FF4E0E9820 CBaseRenderTarget::GetBounds
void CBaseRenderTarget::GetBounds(MilRectF *prcBounds)
{
    prcBounds->left = 0;
    prcBounds->top = 0;
    prcBounds->right = static_cast<float>(static_cast<int>(m_uWidth));
    prcBounds->bottom = static_cast<float>(static_cast<int>(m_uHeight));
}

// 0x7FF4E0ED56C CBaseRenderTarget::HrFindInterface
HRESULT CBaseRenderTarget::HrFindInterface(REFIID riid, void **ppv)
{
    if (riid != IID_IRenderTargetInternal && riid != IID_IMILRenderTarget && riid != IID_IDWMPixelFormat)
        return E_NOINTERFACE;
    *ppv = static_cast<IRenderTargetInternal *>(this);
    return S_OK;
}

// 0x7FF4E0BCA2C CBaseRenderTarget::UpdateCurrentClip
bool CBaseRenderTarget::UpdateCurrentClip(const CAliasedClip &clip)
{
    return IntersectCAliasedClipWithSurfaceRect(&clip, m_rcSurface, &m_rcCurrentClip);
}

// 0x7FF4E0C2898 CBaseRenderTarget::ShouldPresent
// The target's rectangle at the offset, cut down to the invalid rectangles' bounds. With no invalid rectangle a present
// is needed unless an empty rectangle marked "nothing to show" (m_fInvalidAll). prcSourceOut moves with the cut.
bool CBaseRenderTarget::ShouldPresent(const POINT *pptOffset, const RECT *prcSource, CMilRectL *prcFiltered, bool fForce,
                                      CMILSurfaceRect *prcDest, CMILSurfaceRect *prcSourceOut)
{
    UNREFERENCED_PARAMETER(prcFiltered);

    prcSourceOut->left = prcSource->left;
    prcSourceOut->right = prcSource->right;
    prcSourceOut->top = prcSource->top;
    prcSourceOut->bottom = prcSource->bottom;

    LONG x = pptOffset->x;
    LONG y = pptOffset->y;
    prcDest->left = x;
    prcDest->top = y;
    prcDest->right = x + prcSource->right - prcSource->left;
    prcDest->bottom = prcSource->bottom + y - prcSource->top;

    bool fPresent;
    if (m_pInvalid->nCount)
    {
        const RECT &rcBound = m_pInvalid->rcBound;
        if (rcBound.left > prcDest->left)
            prcDest->left = rcBound.left;
        if (rcBound.top > prcDest->top)
            prcDest->top = rcBound.top;
        if (rcBound.right < prcDest->right)
            prcDest->right = rcBound.right;
        if (rcBound.bottom < prcDest->bottom)
            prcDest->bottom = rcBound.bottom;
        if (prcDest->right <= prcDest->left || prcDest->bottom <= prcDest->top)
        {
            prcDest->left = 0;
            prcDest->top = 0;
            prcDest->right = 0;
            prcDest->bottom = 0;
        }
        fPresent = prcDest->right > prcDest->left && prcDest->bottom > prcDest->top;
    }
    else
    {
        fPresent = !m_fInvalidAll;
    }

    bool fResult = fForce || fPresent;
    if (fResult)
    {
        prcSourceOut->left += prcDest->left - x;
        prcSourceOut->top += prcDest->top - y;
        prcSourceOut->right = prcSourceOut->left + prcDest->right - prcDest->left;
        prcSourceOut->bottom = prcSourceOut->top + prcDest->bottom - prcDest->top;
    }
    return fResult;
}

// 0x7FF4E0C2F74 CBaseRenderTarget::InvalidateRect
HRESULT CBaseRenderTarget::InvalidateRect(const CMILSurfaceRect *prc)
{
    if (prc->right <= prc->left || prc->bottom <= prc->top)
    {
        m_fInvalidAll = true;
        return S_OK;
    }

    if (m_pInvalid->nCount == m_cInvalidCapacity)
    {
        if (m_cInvalidCapacity >= 64)
        {
            HRESULT hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
            DoStackCapture(hr, 341);
            return hr;
        }
        UINT cNew = 2 * m_cInvalidCapacity;
        if (cNew > 64)
            cNew = 64;
        HRESULT hr = WPF::g_pProcessHeap->Realloc(reinterpret_cast<void **>(&m_pInvalid), 16 * (cNew + 2));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 355);
            return hr;
        }
        m_cInvalidCapacity = cNew;
    }

    // (The binary also compares the rectangle with the ones in the list, without using the result.)
    m_pInvalid->rgRects[m_pInvalid->nCount] = *prc;
    m_pInvalid->nCount++;
    RECT &rcBound = m_pInvalid->rcBound;
    if (rcBound.left > prc->left)
        rcBound.left = prc->left;
    if (rcBound.top > prc->top)
        rcBound.top = prc->top;
    if (rcBound.right < prc->right)
        rcBound.right = prc->right;
    if (rcBound.bottom < prc->bottom)
        rcBound.bottom = prc->bottom;
    return S_OK;
}

// 0x7FF4E0C3430 CBaseRenderTarget::ClearInvalidatedRects
void CBaseRenderTarget::ClearInvalidatedRects()
{
    m_pInvalid->nCount = 0;
    m_pInvalid->rcBound.left = 0x7FFFFFFF;
    m_pInvalid->rcBound.top = 0x7FFFFFFF;
    m_pInvalid->rcBound.right = 0x80000000;
    m_pInvalid->rcBound.bottom = 0x80000000;
    m_fInvalidAll = false;
}
