// docs/CMetaBitmapRenderTarget.md

#include "CMetaBitmapRenderTarget.h"
#include "CComposition.h"
#include "CDisplaySet.h"
#include "CHwDisplayRenderTarget.h"
#include "CHwTextureRenderTarget.h"
#include "CSlaveHWndRenderTarget.h"
#include "CSystemMemoryBitmap.h"
#include "Instrumentation.h"

// 0x7FF4E0ED4B0 CMetaBitmapRenderTarget::CMetaBitmapRenderTarget
CMetaBitmapRenderTarget::CMetaBitmapRenderTarget(UINT cEntries, const CDisplaySet *pDisplaySet)
    : CMetaRenderTarget(m_rgEntries, cEntries, pDisplaySet), m_pComposition(nullptr)
{
}

// 0x7FF4E0E92E0 CMetaBitmapRenderTarget::~CMetaBitmapRenderTarget
// 0x7FF4E0E92A0 CMetaBitmapRenderTarget::`vector deleting destructor'
CMetaBitmapRenderTarget::~CMetaBitmapRenderTarget()
{
    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (m_pEntries[i].pBitmap)
        {
            m_pEntries[i].pBitmap->Release();
            m_pEntries[i].pBitmap = nullptr;
        }
    }
}

// 0x7FF4E0EDBC4 CMetaBitmapRenderTarget::Create
// A magnifier's target (with textures and a composition) that cannot be made is an empty one, not a failure.
HRESULT CMetaBitmapRenderTarget::Create(UINT uWidth, UINT uHeight, UINT cEntries, const MetaData *pSourceEntries,
                                        const CDisplaySet *pDisplaySet, IntermediateRTUsage usage, DWORD dwFlags,
                                        DXGI_FORMAT format, bool fAlpha, ColorSpace colorSpace,
                                        MAGN_ADAPTERTEXTURES *pTextures, CComposition *pComposition,
                                        CMetaRenderTarget *pMetaTarget, CMetaBitmapRenderTarget **ppTarget)
{
    *ppTarget = nullptr;
    if (cEntries == 1)
        usage.flags |= 4;

    void *pv = nullptr;
    const HRESULT hrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    size_t cbEntries = sizeof(MetaData) * static_cast<size_t>(cEntries);
    if (cbEntries + offsetof(CMetaBitmapRenderTarget, m_rgEntries) < cbEntries)
        DoStackCapture(hrOverflow, 50);
    else
        pv = WPF::g_pProcessHeap->Alloc(cbEntries + offsetof(CMetaBitmapRenderTarget, m_rgEntries));

    HRESULT hr;
    CMetaBitmapRenderTarget *pTarget = pv ? new (pv) CMetaBitmapRenderTarget(cEntries, pDisplaySet) : nullptr;
    *ppTarget = pTarget;
    if (!pTarget)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 105);
    }
    else
    {
        pTarget->AddRef();
        hr = pTarget->Init(uWidth, uHeight, usage, dwFlags, format, fAlpha, colorSpace, cEntries, pSourceEntries, pTextures,
                           pMetaTarget, pComposition);
        if (pTextures && pComposition)
        {
            if (FAILED(hr))
            {
                pTarget->UnInit();
                return S_OK;
            }
            return hr;
        }
        if (SUCCEEDED(hr))
            return hr;
        DoStackCapture(hr, 138);
    }

    if (*ppTarget)
    {
        (*ppTarget)->Release();
        *ppTarget = nullptr;
    }
    return hr;
}

// 0x7FF4E0EDD0C CMetaBitmapRenderTarget::Init
// A sub-target per enabled source, or per adapter (the later sources of an adapter share the first one's target).
HRESULT CMetaBitmapRenderTarget::Init(UINT uWidth, UINT uHeight, IntermediateRTUsage usage, DWORD dwFlags, DXGI_FORMAT format,
                                      bool fAlpha, ColorSpace colorSpace, UINT cEntries, const MetaData *pSourceEntries,
                                      MAGN_ADAPTERTEXTURES *pTextures, CMetaRenderTarget *pMetaTarget,
                                      CComposition *pComposition)
{
    HRESULT hr = S_OK;
    const CDisplaySet *pDisplaySet = nullptr;
    m_pComposition = pComposition;
    m_uWidth = uWidth;
    m_uHeight = uHeight;
    m_fPerDisplay = (usage.flags & 4) != 0;
    m_usage = usage;
    m_dwFlags = dwFlags;
    if (uWidth > 0x1000000 || uHeight > 0x1000000)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 304);
        return hr;
    }

    if (pMetaTarget)
        pDisplaySet = pMetaTarget->m_pDisplaySet;

    for (UINT i = 0; i < cEntries; i++)
    {
        if (FAILED(hr))
            return hr;

        const MetaData &source = pSourceEntries[i];
        MetaData &entry = m_pEntries[i];
        entry.uCacheIndex = 0xFFFFFFFF;
        if (!source.fEnable)
            continue;

        UINT uCacheIndex = source.pInternalRT->GetRealizationCacheIndex();
        entry.uIndexOfRealRT = i;
        if (uCacheIndex == 0xFFFFFFFF)
            uCacheIndex = 0;
        if (!m_fPerDisplay)
        {
            for (UINT j = 0; j < i; j++)
            {
                if (m_pEntries[j].uCacheIndex == uCacheIndex || m_pEntries[j].uCacheIndex == 0)
                {
                    entry.uIndexOfRealRT = j;
                    break;
                }
            }
        }

        if (entry.uIndexOfRealRT != i)
        {
            entry.uCacheIndex = 0xFFFFFFFF;
            continue;
        }

        void *hShared = nullptr;
        DXGI_FORMAT fmtTarget = format;
        if (pTextures && pDisplaySet)
        {
            DisplayId id;
            HRESULT hrDisplay = source.pInternalRT->GetDisplayId(&id);
            UINT uDisplay;
            if (FAILED(hrDisplay))
            {
                DoStackCapture(hrDisplay, 377);
            }
            else if (FAILED(hrDisplay = pDisplaySet->GetDisplayIndexFromDisplayId(id, &uDisplay)))
            {
                DoStackCapture(hrDisplay, 381);
            }
            else
            {
                const CDisplay *pDisplay = pDisplaySet->Display(uDisplay);
                HMONITOR hMonitor = pDisplay->GetMonitor();
                LUID luid = pDisplay->GetLuid();
                for (UINT j = 0; j < pTextures->cTextures; j++)
                {
                    const MAGN_ADAPTERTEXTURE &texture = pTextures->rgTextures[j];
                    if (texture.luidAdapter.LowPart == luid.LowPart && texture.luidAdapter.HighPart == luid.HighPart &&
                        texture.hMonitor == hMonitor)
                    {
                        hShared = texture.hSharedHandle;
                        fmtTarget = pTextures->format;
                        break;
                    }
                }
            }
        }

        IRenderTargetCreator *pCreator =
            reinterpret_cast<IRenderTargetCreator *>(reinterpret_cast<BYTE *>(source.pInternalRT) + sizeof(void *));
        HRESULT hrCreate = pCreator->CreateRenderTargetBitmap(uWidth, uHeight, usage, dwFlags, &fmtTarget, fAlpha, colorSpace,
                                                              hShared ? &hShared : nullptr, &entry.pBitmap);
        if (FAILED(hrCreate))
            DoStackCapture(hrCreate, 414);
        TranslateDXGIorD3DErrorInContext(hrCreate, (DXGIFunctionContext::Enum)10, &hrCreate);
        hr = hrCreate;
        if (SUCCEEDED(hr))
        {
            hr = entry.pBitmap->QueryInterface(IID_IRenderTargetInternal, reinterpret_cast<void **>(&entry.pInternalRT));
            if (SUCCEEDED(hr))
            {
                entry.fEnable = true;
                entry.uCacheIndex = entry.pInternalRT->GetRealizationCacheIndex();
                entry.rcLocalBounds.right = uWidth;
                entry.rcLocalBounds.bottom = uHeight;
                entry.rcVirtualBounds = entry.rcLocalBounds;
            }
        }
    }
    return hr;
}

// 0x7FF4E1600B8 CMetaBitmapRenderTarget::UnInit
HRESULT CMetaBitmapRenderTarget::UnInit()
{
    for (UINT i = 0; i < m_cEntries; i++)
    {
        MetaData &entry = m_pEntries[i];
        if (entry.fEnable)
        {
            if (entry.pInternalRT)
            {
                entry.pInternalRT->Release();
                entry.pInternalRT = nullptr;
            }
            if (entry.pBitmap)
            {
                entry.pBitmap->Release();
                entry.pBitmap = nullptr;
            }
        }
    }
    memset(m_pEntries, 0, sizeof(MetaData) * m_cEntries);
    m_pComposition = nullptr;
    m_uWidth = 0;
    m_uHeight = 0;
    return S_OK;
}

// 0x7FF4E0E9600 CMetaBitmapRenderTarget::HrFindInterface
HRESULT CMetaBitmapRenderTarget::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid == IID_IMILRenderTargetBitmap)
    {
        *ppv = static_cast<IMILRenderTargetBitmap *>(this);
        return S_OK;
    }
    if (riid == IID_IMILBitmapSource)
    {
        *ppv = static_cast<IMILBitmapSource *>(this);
        return S_OK;
    }
    if (riid == IID_CMetaBitmapRenderTarget)
    {
        *ppv = this;
        return S_OK;
    }
    return CMetaRenderTarget::HrFindInterface(riid, ppv);
}

// 0x7FF4E0E9698 CMetaBitmapRenderTarget::GetBitmapSource
HRESULT CMetaBitmapRenderTarget::GetBitmapSource(IMILBitmapSource **ppBitmap)
{
    *ppBitmap = static_cast<IMILBitmapSource *>(this);
    AddRef();
    return S_OK;
}

// 0x7FF4E16016C CMetaBitmapRenderTarget::GetCacheableBitmapSource
HRESULT CMetaBitmapRenderTarget::GetCacheableBitmapSource(IMILBitmapSource **ppBitmap)
{
    *ppBitmap = nullptr;
    return E_NOTIMPL;
}

// 0x7FF4E0E96D0 CMetaBitmapRenderTarget::CanReuseForThisFrame
// Against the same number of sub-targets: an intermediate of a first use must have one for every device the target
// has, and no others; else the enabled flags must match one for one.
bool CMetaBitmapRenderTarget::CanReuseForThisFrame(bool fMatchEnabledTargets, IRenderTargetInternal *pTarget)
{
    CMetaRenderTarget *pMeta = pTarget->GetMetaRenderTarget();
    if (!pMeta || m_cEntries != pMeta->m_cEntries)
        return false;

    if (!m_fPerDisplay && !fMatchEnabledTargets)
    {
        for (UINT i = 0; i < pMeta->m_cEntries; i++)
        {
            const MetaData &other = pMeta->m_pEntries[i];
            if (other.fEnable &&
                !GetCompatibleSubRenderTargetNoRefInternal(other.pInternalRT->GetRealizationCacheIndex(), DisplayId::None, nullptr))
            {
                return false;
            }
        }
        for (UINT i = 0; i < m_cEntries; i++)
        {
            const MetaData &entry = m_pEntries[i];
            if (entry.fEnable && entry.uCacheIndex && !pMeta->HasEnabledDeviceIndex(entry.uCacheIndex))
                return false;
        }
        return true;
    }

    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (pMeta->m_pEntries[i].fEnable != m_pEntries[i].fEnable)
            return false;
    }
    m_fPerDisplay = fMatchEnabledTargets;
    return true;
}

// 0x7FF4E0E985C CMetaBitmapRenderTarget::GetBounds
void CMetaBitmapRenderTarget::GetBounds(MilRectF *prcBounds)
{
    TMilRect<float, MilRectF, RectUniqueness::NotNeeded> rcUnion(0, 0, 0, 0);
    for (UINT i = 0; i < m_cEntries; i++)
    {
        const MetaData &entry = m_pEntries[i];
        if (entry.pInternalRT)
        {
            TMilRect<float, MilRectF, RectUniqueness::NotNeeded> rc;
            entry.pInternalRT->GetBounds(&rc);
            if (m_fTranslate)
            {
                float rDx = static_cast<float>(entry.ptOrigin.x);
                float rDy = static_cast<float>(entry.ptOrigin.y);
                rc.left += rDx;
                rc.top += rDy;
                rc.right += rDx;
                rc.bottom += rDy;
            }
            rcUnion.Union(rc);
        }
    }
    *prcBounds = rcUnion;
}

// 0x7FF4E0E9AA8 CMetaBitmapRenderTarget::GetCompatibleSubRenderTargetNoRefInternal
// By display when one is given. By cache index otherwise: the last match, or adapter 0's target.
IMILRenderTargetBitmap *CMetaBitmapRenderTarget::GetCompatibleSubRenderTargetNoRefInternal(ULONG uCacheIndex, DisplayId id,
                                                                                          CBaseMatrix *pMatrix)
{
    IMILRenderTargetBitmap *pTarget = nullptr;
    if (id == DisplayId::None)
    {
        for (;;)
        {
            for (UINT i = 0; i < m_cEntries; i++)
            {
                const MetaData &entry = m_pEntries[i];
                if (entry.fEnable && entry.pInternalRT->GetRealizationCacheIndex() == uCacheIndex)
                {
                    pTarget = entry.pBitmap;
                    if (m_fTranslate && pMatrix)
                        pMatrix->SetTranslation(static_cast<float>(entry.ptOrigin.x), static_cast<float>(entry.ptOrigin.y));
                }
            }
            if (pTarget || !uCacheIndex)
                break;
            uCacheIndex = 0;
        }
    }
    else
    {
        UINT uDisplay;
        m_pDisplaySet->GetDisplayIndexFromDisplayId(id, &uDisplay);
        const MetaData &entry = m_pEntries[m_pEntries[uDisplay].uIndexOfRealRT];
        pTarget = entry.pBitmap;
        if (m_fTranslate && pMatrix)
            pMatrix->SetTranslation(static_cast<float>(entry.ptOrigin.x), static_cast<float>(entry.ptOrigin.y));
    }
    return pTarget;
}

// 0x7FF4E0E9C74 CMetaBitmapRenderTarget::GetCompatibleSubRenderTargetNoRef
HRESULT CMetaBitmapRenderTarget::GetCompatibleSubRenderTargetNoRef(ULONG uCacheIndex, DisplayId id,
                                                                   IMILRenderTargetBitmap **ppTarget, D2DMatrix *pMatrix)
{
    HRESULT hr = S_OK;
    IMILRenderTargetBitmap *pTarget = GetCompatibleSubRenderTargetNoRefInternal(uCacheIndex, id, static_cast<CBaseMatrix *>(pMatrix));
    if (!pTarget)
    {
        hr = MILERR_INTERNALERROR;
        DoStackCapture(hr, 1017);
    }
    *ppTarget = pTarget;
    return hr;
}

// 0x7FF4E160160 CMetaBitmapRenderTarget::GetBits
HRESULT CMetaBitmapRenderTarget::GetBits(RECT *prc, IMILBitmap *pBitmap, int x, int y)
{
    UNREFERENCED_PARAMETER(prc);
    UNREFERENCED_PARAMETER(pBitmap);
    UNREFERENCED_PARAMETER(x);
    UNREFERENCED_PARAMETER(y);
    return E_ACCESSDENIED;
}

// 0x7FF4E160188 CMetaBitmapRenderTarget::GetSize
HRESULT CMetaBitmapRenderTarget::GetSize(UINT *puiWidth, UINT *puiHeight)
{
    *puiWidth = m_uWidth;
    *puiHeight = m_uHeight;
    return S_OK;
}

// 0x7FF4E16019C CMetaBitmapRenderTarget::CaptureBits
// Each sub-target's pixels into the client's section, one texture after the other.
HRESULT CMetaBitmapRenderTarget::CaptureBits(UINT cOffsets, MAGN_ADAPTERTEXTURE_OFFSET *prgOffsets, UINT uBaseOffset,
                                             UINT cbTexture, UINT cbStride, DXGI_FORMAT format, bool fAlpha,
                                             ColorSpace colorSpace, BYTE *pbBuffer)
{
    RECT rcCopy = { 0, 0, static_cast<LONG>(m_uWidth), static_cast<LONG>(m_uHeight) };
    HRESULT hr = S_OK;

    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CClientMemoryBitmap));
    CClientMemoryBitmap *pBitmap = pv ? new (pv) CClientMemoryBitmap() : nullptr;
    if (!pBitmap)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 1178);
        return hr;
    }
    pBitmap->AddRef();

    IRenderTargetInternal *pDesktop = nullptr;
    hr = m_pComposition->GetDesktopTargetNoAddRef()->GetRenderInterface(true, &pDesktop);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1185);
    }
    else
    {
        const CDisplaySet *pDisplaySet = pDesktop->GetMetaRenderTarget()->m_pDisplaySet;
        UINT cCopied = 0;
        for (UINT i = 0; i < m_cEntries && cCopied < cOffsets; i++)
        {
            const MetaData &entry = m_pEntries[i];
            if (!entry.fEnable)
                continue;

            DisplayId id;
            UINT uDisplay;
            hr = entry.pInternalRT->GetDisplayId(&id);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1198);
                break;
            }
            hr = pDisplaySet->GetDisplayIndexFromDisplayId(id, &uDisplay);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1200);
                break;
            }

            const CDisplay *pDisplay = pDisplaySet->Display(uDisplay);
            MAGN_ADAPTERTEXTURE_OFFSET &offset = prgOffsets[cCopied];
            offset.hMonitor = pDisplay->GetMonitor();
            offset.luidAdapter = pDisplay->GetLuid();
            offset.uOffset = uBaseOffset;
            hr = pBitmap->HrInit(m_uWidth, m_uHeight, format, fAlpha, colorSpace, cbTexture, pbBuffer, cbStride);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1216);
                break;
            }
            hr = entry.pInternalRT->GetBits(&rcCopy, static_cast<IMILBitmap *>(pBitmap), 0, 0);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1218);
                break;
            }
            cCopied++;
            pbBuffer += cbTexture;
            uBaseOffset += cbTexture;
        }
    }
    if (pDesktop)
        pDesktop->Release();
    pBitmap->Release();
    return hr;
}

// PORT10: OpenDWM's slicer (docs/magnifier-plan.md §8; 10240's CMagnifierRenderTarget::SliceRect 0x1800EE260 and
// CHwDisplayRenderTarget::GetBits 0x18001F9D0). This target was made from the desktop target's displays, one entry each
// (CSlaveOffScreenRenderTarget::CreateInternal), so entry i's texture is on display i's device. Each display that shows
// part of rcSource copies that part into its texture at ptDest, moved as the part is within rcSource and cut to the
// texture. A display whose sub-target is not a texture of the client's kind (the dummy of a lost device) is left out.
HRESULT CMetaBitmapRenderTarget::SliceFrom(const CMetaRenderTarget *pDesktop, const RECT &rcSource, POINT ptDest)
{
    HRESULT hr = S_OK;
    UINT cEntries = m_cEntries < pDesktop->m_cEntries ? m_cEntries : pDesktop->m_cEntries;
    for (UINT i = 0; i < cEntries; i++)
    {
        const MetaData &entry = m_pEntries[i];
        const MetaData &display = pDesktop->m_pEntries[i];
        if (!entry.fEnable || entry.uIndexOfRealRT != i || !entry.pInternalRT || !display.fEnable || !display.pDisplayRT)
            continue;

        const CMILSurfaceRect &rcDisplay = display.rcVirtualBounds;
        LONG left = rcSource.left > rcDisplay.left ? rcSource.left : rcDisplay.left;
        LONG top = rcSource.top > rcDisplay.top ? rcSource.top : rcDisplay.top;
        LONG right = rcSource.right < rcDisplay.right ? rcSource.right : rcDisplay.right;
        LONG bottom = rcSource.bottom < rcDisplay.bottom ? rcSource.bottom : rcDisplay.bottom;
        POINT pt = { ptDest.x + (left - rcSource.left), ptDest.y + (top - rcSource.top) };
        if (pt.x < 0 || pt.y < 0 || static_cast<UINT>(pt.x) >= m_uWidth || static_cast<UINT>(pt.y) >= m_uHeight)
            continue;
        if (right - left > static_cast<LONG>(m_uWidth) - pt.x)
            right = left + static_cast<LONG>(m_uWidth) - pt.x;
        if (bottom - top > static_cast<LONG>(m_uHeight) - pt.y)
            bottom = top + static_cast<LONG>(m_uHeight) - pt.y;
        if (right <= left || bottom <= top)
            continue;

        CHwTextureRenderTarget *pTexture = nullptr;
        if (FAILED(entry.pInternalRT->QueryInterface(IID_CHwTextureRenderTarget, reinterpret_cast<void **>(&pTexture))))
            continue;
        RECT rcLocal = { left - display.ptOrigin.x, top - display.ptOrigin.y, right - display.ptOrigin.x,
                         bottom - display.ptOrigin.y };
        hr = display.pDisplayRT->CopyRectTo(rcLocal, pTexture, pt);
        pTexture->Release();
        if (FAILED(hr))
            return TraceHR(hr, 1240);
    }
    return hr;
}

// 0x7FF4E160460 CMetaBitmapRenderTarget::SetPosition
// The target now covers a rectangle of the desktop: a sub-target for what each display shows of it. (28.4 rounding.)
HRESULT CMetaBitmapRenderTarget::SetPosition(const MilRectF *prc)
{
    HRESULT hr;
    IRenderTargetInternal *pInternal = nullptr;

    int left = (static_cast<int>(floor(static_cast<double>(prc->left * 16.0f + 0.5f))) + 7) >> 4;
    int top = (static_cast<int>(floor(static_cast<double>(prc->top * 16.0f + 0.5f))) + 7) >> 4;
    int right = (static_cast<int>(floor(static_cast<double>(prc->right * 16.0f + 0.5f))) + 7) >> 4;
    int bottom = (static_cast<int>(floor(static_cast<double>(prc->bottom * 16.0f + 0.5f))) + 7) >> 4;

    DXGI_FORMAT format;
    hr = CMetaRenderTarget::GetPixelFormat(&format);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1301);
        return hr;
    }
    bool fAlpha = HasPremultipliedAlpha() != FALSE;
    ColorSpace colorSpace = GetColorSpace();

    for (UINT i = 0; i < m_cEntries; i++)
    {
        MetaData &entry = m_pEntries[i];
        if (!entry.fEnable)
            continue;

        DisplayId id;
        UINT uDisplay;
        hr = entry.pInternalRT->GetDisplayId(&id);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1315);
            goto Done;
        }
        hr = m_pDisplaySet->GetDisplayIndexFromDisplayId(id, &uDisplay);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1317);
            goto Done;
        }

        CMILSurfaceRect &rc = entry.rcVirtualBounds;
        rc = m_pDisplaySet->Display(uDisplay)->GetDisplayRect();
        if (left > rc.left)
            rc.left = left;
        if (top > rc.top)
            rc.top = top;
        if (right < rc.right)
            rc.right = right;
        if (bottom < rc.bottom)
            rc.bottom = bottom;
        if (rc.right <= rc.left || rc.bottom <= rc.top)
        {
            rc.left = 0;
            rc.top = 0;
            rc.right = 0;
            rc.bottom = 0;
        }
        if (rc.right > rc.left && rc.bottom > rc.top)
        {
            rc.left -= left;
            rc.right -= left;
            rc.top -= top;
            rc.bottom -= top;
            entry.rcLocalBounds = rc;
            entry.ptOrigin.x = rc.left;
            entry.ptOrigin.y = rc.top;
            UINT uWidth = rc.right - rc.left;
            UINT uHeight = rc.bottom - rc.top;
            if (entry.pBitmap)
            {
                entry.pBitmap->Release();
                entry.pBitmap = nullptr;
            }
            IRenderTargetCreator *pCreator =
                reinterpret_cast<IRenderTargetCreator *>(reinterpret_cast<BYTE *>(entry.pInternalRT) + sizeof(void *));
            hr = pCreator->CreateRenderTargetBitmap(uWidth, uHeight, m_usage, m_dwFlags, &format, fAlpha, colorSpace, nullptr,
                                                    &entry.pBitmap);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1345);
                goto Done;
            }
            hr = entry.pBitmap->QueryInterface(IID_IRenderTargetInternal, reinterpret_cast<void **>(&pInternal));
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1348);
                goto Done;
            }
            if (entry.pInternalRT)
            {
                entry.pInternalRT->Release();
                entry.pInternalRT = nullptr;
            }
            entry.pInternalRT = pInternal;
            pInternal = nullptr;
        }
    }

    m_fTranslate = true;
    m_uWidth = right - left;
    m_uHeight = bottom - top;

Done:
    if (pInternal)
        pInternal->Release();
    return hr;
}

// Defined inline in the header:
// 0x7FF4E0E5B24 CMetaBitmapRenderTarget::GetPixelFormat
// 0x7FF4E0E6020 CMetaBitmapRenderTarget::Release
// 0x7FF4E0E97E4 CMetaBitmapRenderTarget::QueryInterface
// 0x7FF4E0E9800 CMetaBitmapRenderTarget::AddRef
// 0x7FF4E160070 CMetaBitmapRenderTarget::GetColorSpace
