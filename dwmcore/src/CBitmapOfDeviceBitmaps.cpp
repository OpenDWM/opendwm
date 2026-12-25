// docs/CBitmapOfDeviceBitmaps.md

#include "CBitmapOfDeviceBitmaps.h"

#include <math.h>

#include "CD3DVidMemOnlyTexture.h"
#include "CHwDeviceBitmapColorSource.h"
#include "Instrumentation.h"
#include "MilImaging.h"
#include "MilMath.h"
#include "WPF.h"

typedef TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> CMilRectU;
typedef TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> CMilRectF;

// Debug aid: reads a shared surface's texture whenever it is updated.
int g_LockAndReadSharedSurfaceTexture;      // 0x7FF4E18CF00

// {F8C1CD14-AF88-4198-AFF4-DA7283C1337D}, which the D3D10 texture answers: an internal DXGI interface. Only slot 8 is
// used. (guess: its method's meaning, from the caller's name)
struct __declspec(uuid("f8c1cd14-af88-4198-aff4-da7283c1337d")) IDXGISharedResourceAccess : public IUnknown
{
    virtual void STDMETHODCALLTYPE Slot3() = 0;
    virtual void STDMETHODCALLTYPE Slot4() = 0;
    virtual void STDMETHODCALLTYPE Slot5() = 0;
    virtual void STDMETHODCALLTYPE Slot6() = 0;
    virtual void STDMETHODCALLTYPE Slot7() = 0;
    virtual HRESULT STDMETHODCALLTYPE CheckAccess(UINT uAccess) = 0;
};

// 0x7FF4E0B4D54 HrgnToRgnData
HRESULT HrgnToRgnData(HRGN hrgn, RGNDATA **ppRgnData)
{
    HRESULT hr = S_OK;
    SetLastError(0);
    DWORD cb = GetRegionData(hrgn, 0, nullptr);
    if (!cb)
    {
        hr = HrFromLastError();
        DoStackCapture(hr, 43);
        return hr;
    }

    RGNDATA *pData = static_cast<RGNDATA *>(WPF::g_pProcessHeap->Alloc(cb));
    if (!pData)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 51);
    }
    else
    {
        SetLastError(0);
        if (GetRegionData(hrgn, cb, pData))
        {
            *ppRgnData = pData;
            pData = nullptr;
        }
        else
        {
            hr = HrFromLastError();
            DoStackCapture(hr, 54);
        }
    }
    if (pData)
        WPF::g_pProcessHeap->Free(pData);
    return hr;
}

// 0x7FF4E0F5648 CBitmapOfDeviceBitmaps::Create
HRESULT CBitmapOfDeviceBitmaps::Create(UINT uWidth, UINT uHeight, DXGI_FORMAT format, bool fPremultiplied,
                                       ColorSpace colorSpace, CBitmapOfDeviceBitmaps **ppBitmap)
{
    HRESULT hr = S_OK;
    CBitmapOfDeviceBitmaps *pBitmap = nullptr;
    if (uWidth > 0x1000000 || uHeight > 0x1000000)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 61);
    }
    else
    {
        pBitmap = HeapNew<CBitmapOfDeviceBitmaps>(uWidth, uHeight, format, fPremultiplied, colorSpace);
        if (!pBitmap)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 69);
        }
        else
        {
            pBitmap->AddRef();
        }
    }
    *ppBitmap = pBitmap;
    return hr;
}

// 0x7FF4E0F5700 CBitmapOfDeviceBitmaps::CBitmapOfDeviceBitmaps
CBitmapOfDeviceBitmaps::CBitmapOfDeviceBitmaps(UINT uWidth, UINT uHeight, DXGI_FORMAT format, bool fPremultiplied,
                                               ColorSpace colorSpace)
    : m_pbSysMem(nullptr), m_cbStride(0), m_cbSysMem(0), m_cbPixel(0), m_rgInfos(m_rgInlineInfos, 2)
{
    m_width = uWidth;
    m_height = uHeight;
    m_format = format;
    m_fPremultiplied = fPremultiplied;
    m_colorSpace = colorSpace;
}

// 0x7FF4E0F5400 CBitmapOfDeviceBitmaps::~CBitmapOfDeviceBitmaps
CBitmapOfDeviceBitmaps::~CBitmapOfDeviceBitmaps()
{
    for (UINT i = m_rgInfos.GetCount(); i != 0; i--)
        m_rgInfos[i - 1].Destruct();
    WPF::g_pProcessHeap->Free(m_pbSysMem);
}

// 0x7FF4E0C7690 CBitmapOfDeviceBitmaps::SourceState
CBitmap::SourceStateEnum CBitmapOfDeviceBitmaps::SourceState() const
{
    return SourceState_DeviceBitmaps;
}

// 0x7FF4E0F5570 CBitmapOfDeviceBitmaps::LookupSurfInfoById
CBitmapOfDeviceBitmaps::DeviceBitmapInfo *CBitmapOfDeviceBitmaps::LookupSurfInfoById(UINT uId) const
{
    for (UINT i = m_rgInfos.GetCount(); i != 0; i--)
    {
        if (m_rgInfos[i - 1].m_uId == uId)
            return &m_rgInfos[i - 1];
    }
    return nullptr;
}

// 0x7FF4E156000 CBitmapOfDeviceBitmaps::LookupSurfInfoByHANDLE
CBitmapOfDeviceBitmaps::DeviceBitmapInfo *CBitmapOfDeviceBitmaps::LookupSurfInfoByHANDLE(void *hSurface) const
{
    for (UINT i = m_rgInfos.GetCount(); i != 0; i--)
    {
        if (m_rgInfos[i - 1].m_hSurface == hSurface)
            return &m_rgInfos[i - 1];
    }
    return nullptr;
}

// 0x7FF4E0F558C CBitmapOfDeviceBitmaps::CleanupInvalidSources
// Drops the entries whose colour source was lost; the last entry fills each hole.
void CBitmapOfDeviceBitmaps::CleanupInvalidSources()
{
    UINT cCount = m_rgInfos.GetCount();
    for (UINT i = cCount; i != 0; i--)
    {
        DeviceBitmapInfo &info = m_rgInfos[i - 1];
        if (!info.m_pSource->IsValid())
        {
            info.Destruct();
            cCount--;
            if (i - 1 != cCount)
                memcpy(&info, &m_rgInfos[cCount], sizeof(DeviceBitmapInfo));
        }
    }
    m_rgInfos.SetCount(cCount);
}

// 0x7FF4E0F57F0 CBitmapOfDeviceBitmaps::SetDeviceBitmapColorSource
HRESULT CBitmapOfDeviceBitmaps::SetDeviceBitmapColorSource(UINT uId, DisplayId id, void *hSurface,
                                                           CHwDeviceBitmapColorSource *pSource)
{
    CleanupInvalidSources();
    DeviceBitmapInfo *pInfo = LookupSurfInfoById(uId);
    if (pInfo)
    {
        pInfo->Destruct();
    }
    else
    {
        HRESULT hr = m_rgInfos.AddMultiple(1, &pInfo);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 241);
            return hr;
        }
    }
    pInfo->Construct(uId, id, hSurface, pSource);
    return S_OK;
}

// 0x7FF4E0F5018 CBitmapOfDeviceBitmaps::AddUpdateRect
// hSurface's texture was written: it gains the rectangle, the other textures lose it.
void CBitmapOfDeviceBitmaps::AddUpdateRect(void *hSurface, const CMilRectU &rc)
{
    HRGN hrgnUpdate = nullptr;
    bool fCovered = false;

    for (UINT i = m_rgInfos.GetCount(); i != 0; i--)
    {
        DeviceBitmapInfo &info = m_rgInfos[i - 1];
        if (info.m_hSurface == hSurface)
        {
            if (g_LockAndReadSharedSurfaceTexture)
                info.m_pSource->ReadTexture();
            AddDirtyRect(reinterpret_cast<const RECT *>(&rc));
            HRESULT hr = info.AddValidRect(rc, hrgnUpdate, fCovered);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 348);
                break;
            }
            if (fCovered)
                break;
        }
        else
        {
            HRESULT hr = info.SubtractValidRect(rc, hrgnUpdate);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 357);
                break;
            }
        }
    }
    if (hrgnUpdate)
        DeleteObject(hrgnUpdate);
}

// 0x7FF4E10EE7C CBitmapOfDeviceBitmaps::AddUpdateRect (float rectangle)
void CBitmapOfDeviceBitmaps::AddUpdateRect(void *hSurface, const CMilRectF &rc)
{
    CMILSurfaceRect rcSurface;
    rcSurface.left = 0;
    rcSurface.top = 0;
    rcSurface.right = static_cast<LONG>(m_width);
    rcSurface.bottom = static_cast<LONG>(m_height);
    if (IntersectAliasedBoundsRectFWithSurfaceRect(rc, rcSurface, &rcSurface))
        AddUpdateRect(hSurface, reinterpret_cast<const CMilRectU &>(rcSurface));
}

// 0x7FF4E155B0C CBitmapOfDeviceBitmaps::SetDisplayRestriction
void CBitmapOfDeviceBitmaps::SetDisplayRestriction(void *hSurface, DisplayId idDisplay)
{
    DeviceBitmapInfo *pInfo = LookupSurfInfoByHANDLE(hSurface);
    pInfo->m_idDisplay = idDisplay;
    pInfo->m_pSource->m_idAssociatedDisplay = idDisplay;
}

// 0x7FF4E111EA0 CBitmapOfDeviceBitmaps::CheckSharedResourceAccess
HRESULT CBitmapOfDeviceBitmaps::CheckSharedResourceAccess(UINT uAccess)
{
    HRESULT hr = S_OK;
    IDXGISharedResourceAccess *pAccess = nullptr;
    for (UINT i = 0; i < m_rgInfos.GetCount(); i++)
    {
        hr = m_rgInfos[i].m_pSource->m_pVidMemOnlyTexture->m_pTexture->QueryInterface(
            __uuidof(IDXGISharedResourceAccess), reinterpret_cast<void **>(&pAccess));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 781);
            break;
        }
        hr = pAccess->CheckAccess(uAccess);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 783);
            break;
        }
        pAccess->Release();
        pAccess = nullptr;
    }
    if (pAccess)
        pAccess->Release();
    return hr;
}

// 0x7FF4E155648 CBitmapOfDeviceBitmaps::Lock
HRESULT CBitmapOfDeviceBitmaps::Lock(const WICRect *prcLock, DWORD flags, IMILBitmapLock **ppLock)
{
    HRESULT hr;
    if (flags != 1)
    {
        hr = WINCODEC_ERR_UNSUPPORTEDOPERATION;
        DoStackCapture(hr, 163);
        return hr;
    }

    RECT rc;
    hr = HrCheckPixelRect(prcLock, &rc);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 166);
        return hr;
    }
    if (!m_pbSysMem)
    {
        hr = PrepareSysMemBufferAsSourcePixels();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 172);
            return hr;
        }
    }
    hr = EnsureUpdatedSysMemBuffer(reinterpret_cast<const CMilRectU &>(rc));
    if (FAILED(hr))
    {
        DoStackCapture(hr, 183);
        return hr;
    }

    UINT uOffset = static_cast<UINT>(rc.top) * m_cbStride + static_cast<UINT>(rc.left) * m_cbPixel;
    hr = HrLock(rc.right - rc.left, rc.bottom - rc.top, m_format, m_fPremultiplied, m_colorSpace, m_cbStride,
                m_cbSysMem - uOffset, m_pbSysMem + uOffset, 1, ppLock, FALSE);
    if (FAILED(hr))
        DoStackCapture(hr, 200);
    return hr;
}

// 0x7FF4E0F4F10 CBitmapOfDeviceBitmaps::GetSingleContributorToRealizationAreaNoRef
// True when exactly one texture has valid pixels in the rectangle.
bool CBitmapOfDeviceBitmaps::GetSingleContributorToRealizationAreaNoRef(const CMilRectU &rc,
                                                                        CHwDeviceBitmapColorSource *&pSource)
{
    bool fFound = false;
    for (UINT i = 0; i < m_rgInfos.GetCount(); i++)
    {
        DeviceBitmapInfo &info = m_rgInfos[i];
        if (info.DoesIntersectValid(rc))
        {
            if (fFound)
            {
                pSource = nullptr;
                return false;
            }
            fFound = true;
            pSource = info.m_pSource;
        }
    }
    if (!fFound)
        pSource = nullptr;
    return fFound;
}

// How far a coordinate is from the nearest integer; NaN and huge values do not move.
static float SnapDistance(float f)
{
    float fDelta = 0.0f;
    if (8388608.0f > fabsf(f))
    {
        fDelta = floorf(f + g_fTranslucent_Draw_Scale) - f;
        if (-0.5f >= fDelta)
            fDelta += 1.0f;
    }
    return fDelta;
}

// 0x7FF4E155790 CBitmapOfDeviceBitmaps::GetSingleContributorToRealizationAreaNoRef (float rectangle)
// Moves the rectangle so that its top left is on a pixel, and answers as the UINT overload.
bool CBitmapOfDeviceBitmaps::GetSingleContributorToRealizationAreaNoRef(CMilRectF &rc,
                                                                        CHwDeviceBitmapColorSource *&pSource)
{
    float dx = SnapDistance(rc.left);
    float dy = SnapDistance(rc.top);
    rc.left += dx;
    rc.right += dx;
    rc.top += dy;
    rc.bottom += dy;

    bool fFound = false;
    for (UINT i = 0; i < m_rgInfos.GetCount(); i++)
    {
        DeviceBitmapInfo &info = m_rgInfos[i];
        if (info.DoesIntersectValid(rc))
        {
            if (fFound)
            {
                pSource = nullptr;
                return false;
            }
            fFound = true;
            pSource = info.m_pSource;
        }
    }
    if (!fFound)
        pSource = nullptr;
    return fFound;
}

// 0x7FF4E155944 CBitmapOfDeviceBitmaps::HasContributorFromDifferentAdapter
bool CBitmapOfDeviceBitmaps::HasContributorFromDifferentAdapter(LUID luidAdapter)
{
    CleanupInvalidSources();
    for (UINT i = 0; i < m_rgInfos.GetCount(); i++)
    {
        DeviceBitmapInfo &info = m_rgInfos[i];
        if (!info.m_rcValid.IsEmpty() && !info.m_pSource->IsAdapter(luidAdapter))
            return true;
    }
    return false;
}

// 0x7FF4E1559C0 CBitmapOfDeviceBitmaps::HasValidUnrestrictedDeviceBitmaps
// True when there are valid textures and none of them is restricted to a display.
bool CBitmapOfDeviceBitmaps::HasValidUnrestrictedDeviceBitmaps()
{
    CleanupInvalidSources();
    bool fRestricted = false;
    bool fUnrestricted = false;
    for (UINT i = 0; i < m_rgInfos.GetCount(); i++)
    {
        DeviceBitmapInfo &info = m_rgInfos[i];
        if (!info.m_rcValid.IsEmpty())
        {
            if (info.m_idDisplay == DisplayId::None)
                fUnrestricted = true;
            else
                fRestricted = true;
        }
    }
    return fUnrestricted && !fRestricted;
}

// 0x7FF4E155A3C CBitmapOfDeviceBitmaps::GetValidContentStateForTargetedDisplay
// 0: nothing valid for the display; 1: valid and nothing restricted; 2: valid, with a restricted texture seen on the way.
CBitmapOfDeviceBitmaps::ValidContentState CBitmapOfDeviceBitmaps::GetValidContentStateForTargetedDisplay(
    DisplayId idDisplay)
{
    CleanupInvalidSources();
    bool fRestricted = false;
    bool fValid = false;
    for (UINT i = 0; i < m_rgInfos.GetCount(); i++)
    {
        DeviceBitmapInfo &info = m_rgInfos[i];
        if (info.m_rcValid.IsEmpty())
            continue;
        if (info.m_idDisplay == DisplayId::None)
        {
            fValid = true;
            continue;
        }
        fRestricted = true;
        if (info.m_idDisplay == idDisplay)
        {
            fValid = true;
            break;
        }
    }
    if (!fValid)
        return NoValidContent;
    return fRestricted ? ValidContentForDisplay : ValidContentElsewhere;
}

// 0x7FF4E155AC8 CBitmapOfDeviceBitmaps::GetPointerToValidRectsForSurface
HRESULT CBitmapOfDeviceBitmaps::GetPointerToValidRectsForSurface(void *hSurface, DisplayId idDisplay, UINT &cRects,
                                                                 const CMilRectU *&rgRects)
{
    HRESULT hr = LookupSurfInfoByHANDLE(hSurface)->GetPointerToValidRects(idDisplay, cRects, rgRects);
    if (FAILED(hr))
        DoStackCapture(hr, 714);
    return hr;
}

// 0x7FF4E155B3C CBitmapOfDeviceBitmaps::PrepareSysMemBufferAsSourcePixels
// Allocates the system-memory copy, zeroed, and marks every texture as still to be read.
HRESULT CBitmapOfDeviceBitmaps::PrepareSysMemBufferAsSourcePixels()
{
    UINT cBits;
    switch (m_format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
        cBits = 128;
        break;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_UNORM:
        cBits = 64;
        break;
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        cBits = 32;
        break;
    case DXGI_FORMAT_R8_UNORM:
    case DXGI_FORMAT_A8_UNORM:     // PORT10: XAML's masks
        cBits = 8;
        break;
    default:
        cBits = 0;
        break;
    }
    m_cbPixel = cBits >> 3;

    UINT64 cbStride = static_cast<UINT64>(m_cbPixel) * m_width;
    if (cbStride > 0xFFFFFFFF)
    {
        DoStackCapture(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 831);
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }
    m_cbStride = static_cast<UINT>(cbStride);

    UINT64 cbSysMem = cbStride * m_height;
    if (cbSysMem > 0xFFFFFFFF)
    {
        DoStackCapture(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 833);
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }
    m_cbSysMem = static_cast<UINT>(cbSysMem);

    HRESULT hr = WPF::HrAlloc(0, m_cbSysMem, &m_pbSysMem);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 837);
        return hr;
    }
    memset(m_pbSysMem, 0, m_cbSysMem);

    for (UINT i = m_rgInfos.GetCount(); i != 0; i--)
    {
        DeviceBitmapInfo &info = m_rgInfos[i - 1];
        info.m_rcSysMemCopied.SetEmpty();
        info.m_rcSysMemStale.SetEmpty();
        info.m_fSysMemStale = !info.m_rcValid.IsEmpty();
    }
    return hr;
}

// 0x7FF4E155CD4 CBitmapOfDeviceBitmaps::EnsureUpdatedSysMemBuffer
// Reads into the system-memory copy what the rectangle needs from each texture.
HRESULT CBitmapOfDeviceBitmaps::EnsureUpdatedSysMemBuffer(const CMilRectU &rcNeeded)
{
    HRESULT hr = S_OK;
    IMILBitmap *pBitmap = nullptr;

    CleanupInvalidSources();
    for (UINT i = 0; i < m_rgInfos.GetCount(); i++)
    {
        DeviceBitmapInfo &info = m_rgInfos[i];
        if (!info.m_fSysMemStale)
            continue;

        CMilRectU rc = rcNeeded;
        rc.Intersect(info.m_rcValid);
        if (rc.IsEmpty())
            continue;

        bool fOutsideCopy = !(rc.left >= info.m_rcSysMemCopied.left && rc.top >= info.m_rcSysMemCopied.top
                              && rc.right <= info.m_rcSysMemCopied.right && rc.bottom <= info.m_rcSysMemCopied.bottom);
        if (!fOutsideCopy)
        {
            // Inside the area read before: only the part that changed since.
            rc.Intersect(info.m_rcSysMemStale);
            if (rc.IsEmpty())
                continue;
        }

        UINT uOffset = rc.top * m_cbStride + rc.left * m_cbPixel;
        if (pBitmap)
        {
            pBitmap->Release();
            pBitmap = nullptr;
        }
        hr = MILHrCreateBitmapFromMemory(rc.right - rc.left, rc.bottom - rc.top, m_format, m_fPremultiplied, m_colorSpace,
                                         m_cbStride, m_cbSysMem - uOffset, m_pbSysMem + uOffset, &pBitmap);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 938);
            break;
        }

        UINT cClipRects = 0;
        const CMilRectU *rgClipRects = nullptr;
        if (info.m_hrgnValid)
        {
            hr = info.EnsureRgnData();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 950);
                break;
            }
            cClipRects = info.m_pRgnData->rdh.nCount;
            rgClipRects = reinterpret_cast<const CMilRectU *>(info.m_pRgnData->Buffer);
        }

        hr = info.m_pSource->CopyPixelsToBitmap(rc, cClipRects, rgClipRects, pBitmap);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 963);
            break;
        }

        UINT cRemaining = 1;
        if (!fOutsideCopy)
        {
            CMilRectU rcRemaining;
            cRemaining = info.m_rcSysMemStale.CalculateSubtractionRectangles(rc, &rcRemaining, 1);
            if (cRemaining == 1)
            {
                info.m_rcSysMemStale = rcRemaining;
                continue;
            }
        }
        if (cRemaining != 0)
            info.m_rcSysMemCopied = rc;
        info.m_rcSysMemStale.SetEmpty();
        if (info.m_rcValid.IsEmpty()
            || (info.m_rcValid.left >= rc.left && info.m_rcValid.top >= rc.top && info.m_rcValid.right <= rc.right
                && info.m_rcValid.bottom <= rc.bottom))
        {
            info.m_fSysMemStale = false;
        }
    }

    if (pBitmap)
        pBitmap->Release();
    return hr;
}

// 0x7FF4E156038 CBitmapOfDeviceBitmaps::GetValidCount
UINT CBitmapOfDeviceBitmaps::GetValidCount()
{
    CleanupInvalidSources();
    return m_rgInfos.GetCount();
}

// 0x7FF4E0F5894 CBitmapOfDeviceBitmaps::DeviceBitmapInfo::Construct
void CBitmapOfDeviceBitmaps::DeviceBitmapInfo::Construct(UINT uId, DisplayId idDisplay, void *hSurface,
                                                         CHwDeviceBitmapColorSource *pSource)
{
    m_uId = uId;
    m_idDisplay = idDisplay;
    m_hSurface = hSurface;
    m_pSource = pSource;
    m_rcValid.SetEmpty();
    m_hrgnValid = nullptr;
    m_pRgnData = nullptr;
    m_rcSysMemCopied.SetEmpty();
    m_rcSysMemStale.SetEmpty();
    m_fSysMemStale = false;
    pSource->AddRef();
}

// 0x7FF4E0F54C8 CBitmapOfDeviceBitmaps::DeviceBitmapInfo::Destruct
void CBitmapOfDeviceBitmaps::DeviceBitmapInfo::Destruct()
{
    if (m_pSource)
        m_pSource->Release();
    if (m_hrgnValid)
        DeleteObject(m_hrgnValid);
    WPF::g_pProcessHeap->Free(m_pRgnData);
}

// 0x7FF4E0F4FB4 CBitmapOfDeviceBitmaps::DeviceBitmapInfo::DoesIntersectValid
bool CBitmapOfDeviceBitmaps::DeviceBitmapInfo::DoesIntersectValid(const CMilRectU &rc) const
{
    if (m_rcValid.IsEmpty() || rc.IsEmpty() || m_rcValid.right <= rc.left || rc.right <= m_rcValid.left
        || m_rcValid.bottom <= rc.top || rc.bottom <= m_rcValid.top)
    {
        return false;
    }
    return !m_hrgnValid || RectInRegion(m_hrgnValid, reinterpret_cast<const RECT *>(&rc));
}

// 0x7FF4E1562FC CBitmapOfDeviceBitmaps::DeviceBitmapInfo::DoesIntersectValid (float rectangle)
bool CBitmapOfDeviceBitmaps::DeviceBitmapInfo::DoesIntersectValid(const CMilRectF &rc) const
{
    float left = static_cast<float>(static_cast<INT64>(m_rcValid.left));
    float top = static_cast<float>(static_cast<INT64>(m_rcValid.top));
    float right = static_cast<float>(static_cast<INT64>(m_rcValid.right));
    float bottom = static_cast<float>(static_cast<INT64>(m_rcValid.bottom));

    if (left >= right || top >= bottom || rc.left >= rc.right || rc.top >= rc.bottom)
        return false;
    if (!(right > rc.left) || !(rc.right > left) || !(bottom > rc.top) || !(rc.bottom > top))
        return false;
    if (!m_hrgnValid)
        return true;

    RECT rect;
    rect.left = static_cast<LONG>(rc.left);
    rect.top = static_cast<LONG>(rc.top);
    rect.right = static_cast<LONG>(rc.right);
    rect.bottom = static_cast<LONG>(rc.bottom);
    return !!RectInRegion(m_hrgnValid, &rect);
}

// 0x7FF4E0F50D4 CBitmapOfDeviceBitmaps::DeviceBitmapInfo::AddValidRect
// fCovered: the texture already had the rectangle, so that the other textures cannot have it.
HRESULT CBitmapOfDeviceBitmaps::DeviceBitmapInfo::AddValidRect(const CMilRectU &rc, HRGN &hrgnUpdate, bool &fCovered)
{
    HRESULT hr = S_OK;

    if (m_idDisplay == DisplayId::None)
    {
        CMilRectU rcStale = rc;
        rcStale.Intersect(m_rcSysMemCopied);
        if (!rcStale.IsEmpty())
            m_rcSysMemStale.Union(rcStale);
        m_fSysMemStale = true;
    }

    if (!m_hrgnValid)
    {
        if (!rc.IsEmpty()
            && (rc.left < m_rcValid.left || rc.top < m_rcValid.top || rc.right > m_rcValid.right
                || rc.bottom > m_rcValid.bottom))
        {
            if (m_rcValid.IsEmpty()
                || (m_rcValid.left >= rc.left && m_rcValid.top >= rc.top && m_rcValid.right <= rc.right
                    && m_rcValid.bottom <= rc.bottom))
            {
                m_rcValid = rc;
            }
            else
            {
                SetLastError(0);
                m_hrgnValid = CreateRectRgnIndirect(reinterpret_cast<const RECT *>(&m_rcValid));
                if (!m_hrgnValid)
                {
                    hr = HrFromLastError();
                    DoStackCapture(hr, 1305);
                    return hr;
                }
            }
        }
        else
        {
            fCovered = true;
        }
    }

    if (m_hrgnValid)
    {
        WPF::g_pProcessHeap->Free(m_pRgnData);
        m_pRgnData = nullptr;

        if (!hrgnUpdate)
        {
            SetLastError(0);
            hrgnUpdate = CreateRectRgnIndirect(reinterpret_cast<const RECT *>(&rc));
            if (!hrgnUpdate)
            {
                hr = HrFromLastError();
                DoStackCapture(hr, 1327);
                return hr;
            }
        }

        SetLastError(0);
        int iRegion = CombineRgn(m_hrgnValid, m_hrgnValid, hrgnUpdate, RGN_OR);
        if (!iRegion)
        {
            hr = HrFromLastError();
            DoStackCapture(hr, 1333);
            return hr;
        }
        m_rcValid.Union(rc);
        if (iRegion == SIMPLEREGION)
        {
            DeleteObject(m_hrgnValid);
            m_hrgnValid = nullptr;
        }
    }

    if (!fCovered)
    {
        m_fSysMemStale = true;
        m_pSource->UpdateValidBounds(m_rcValid);
    }
    return hr;
}

// 0x7FF4E156060 CBitmapOfDeviceBitmaps::DeviceBitmapInfo::SubtractValidRect
HRESULT CBitmapOfDeviceBitmaps::DeviceBitmapInfo::SubtractValidRect(const CMilRectU &rc, HRGN &hrgnUpdate)
{
    HRESULT hr = S_OK;
    if (m_rcValid.IsEmpty() || rc.IsEmpty() || m_rcValid.right <= rc.left || rc.right <= m_rcValid.left
        || m_rcValid.bottom <= rc.top || rc.bottom <= m_rcValid.top)
    {
        return hr;
    }

    if (!hrgnUpdate)
    {
        SetLastError(0);
        hrgnUpdate = CreateRectRgnIndirect(reinterpret_cast<const RECT *>(&rc));
        if (!hrgnUpdate)
        {
            hr = HrFromLastError();
            DoStackCapture(hr, 1426);
            return hr;
        }
    }

    HRGN hrgn = m_hrgnValid;
    if (!hrgn)
    {
        SetLastError(0);
        hrgn = CreateRectRgnIndirect(reinterpret_cast<const RECT *>(&m_rcValid));
    }
    if (!hrgn)
    {
        hr = HrFromLastError();
        DoStackCapture(hr, 1435);
        return hr;
    }

    WPF::g_pProcessHeap->Free(m_pRgnData);
    m_pRgnData = nullptr;

    SetLastError(0);
    int iRegion = CombineRgn(hrgn, hrgn, hrgnUpdate, RGN_DIFF);
    if (!iRegion)
    {
        hr = HrFromLastError();
        DoStackCapture(hr, 1445);
    }
    else
    {
        if (iRegion == NULLREGION)
        {
            m_rcValid.SetEmpty();
            m_hrgnValid = nullptr;
        }
        else
        {
            SetLastError(0);
            if (!GetRgnBox(hrgn, reinterpret_cast<RECT *>(&m_rcValid)))
            {
                hr = HrFromLastError();
                DoStackCapture(hr, 1470);
                DeleteObject(hrgn);
                return hr;
            }
            if (iRegion == SIMPLEREGION)
            {
                m_hrgnValid = nullptr;
            }
            else
            {
                m_hrgnValid = hrgn;
                hrgn = nullptr;
            }
        }

        m_pSource->UpdateValidBounds(m_rcValid);
        m_rcSysMemCopied.Intersect(m_rcValid);
        m_rcSysMemStale.Intersect(m_rcValid);
    }

    if (hrgn)
        DeleteObject(hrgn);
    return hr;
}

// 0x7FF4E1563CC CBitmapOfDeviceBitmaps::DeviceBitmapInfo::EnsureRgnData
HRESULT CBitmapOfDeviceBitmaps::DeviceBitmapInfo::EnsureRgnData()
{
    HRESULT hr = S_OK;
    if (!m_pRgnData)
    {
        hr = HrgnToRgnData(m_hrgnValid, &m_pRgnData);
        if (FAILED(hr))
            DoStackCapture(hr, 1619);
    }
    return hr;
}

// 0x7FF4E156410 CBitmapOfDeviceBitmaps::DeviceBitmapInfo::GetPointerToValidRects
HRESULT CBitmapOfDeviceBitmaps::DeviceBitmapInfo::GetPointerToValidRects(DisplayId idDisplay, UINT &cRects,
                                                                         const CMilRectU *&rgRects)
{
    HRESULT hr = S_OK;
    if (m_idDisplay == DisplayId::None || m_idDisplay == idDisplay)
    {
        if (m_hrgnValid)
        {
            hr = EnsureRgnData();
            if (SUCCEEDED(hr))
            {
                rgRects = reinterpret_cast<const CMilRectU *>(m_pRgnData->Buffer);
                cRects = m_pRgnData->rdh.nCount;
            }
            else
            {
                DoStackCapture(hr, 1656);
            }
        }
        else
        {
            rgRects = &m_rcValid;
            cRects = 1;
        }
    }
    else
    {
        cRects = 0;
        rgRects = nullptr;
    }
    return hr;
}
