// docs/CMilGdiSpriteBitmap.md.

#include "CMilGdiSpriteBitmap.h"
#include "CBitmapOfDeviceBitmaps.h"
#include "CSystemMemoryBitmap.h"
#include "CComposition.h"
#include "CDisplaySet.h"
#include "CMetaRenderTarget.h"
#include "CLogicalSurfaceHandleMap.h"
#include "CSlaveHWndRenderTarget.h"
#include "CSurfaceManager.h"
#include "CWindowNode.h"
#include "platform/Tokens10240.h"
#include "IMILRenderTarget.h"
#include "IMilRedirectedGDISurfaceManager.h"
#include "MilImaging.h"
#include "NtDll.h"
#include "PixelConvert.h"
#include "PixelFormat.h"
#include "EtwEvents.h"

// The HRESULTs the failure traces ignore (filled on first use in the binary, which is why three of them live in .data).
static const HRESULT s_rgIgnoredNotifyDirty[] = {(HRESULT)0xC026200B, HRESULT_FROM_WIN32(ERROR_NOT_FOUND), E_HANDLE,
                                                 E_INVALIDARG};                            // 0x7FF4E189FF0
static const HRESULT s_rgIgnoredUpdate[] = {(HRESULT)0xC026200B, HRESULT_FROM_WIN32(ERROR_NOT_FOUND), E_HANDLE};
                                                                                            // 0x7FF4E189FD0
static const HRESULT s_rgIgnoredSignaling[] = {HRESULT_FROM_WIN32(ERROR_NOT_FOUND)};        // 0x7FF4E1890E4
static const HRESULT s_rgIgnoredColorKey[] = {(HRESULT)0x88982F0C, (HRESULT)0x8898008D};    // 0x7FF4E182B00
static const HRESULT s_rgIgnoredTextures[] = {(HRESULT)0x88982F0C, (HRESULT)0x88980006, (HRESULT)0x8898008D,
                                              E_INVALIDARG, (HRESULT)0xC026200B, (HRESULT)0x8898009E};   // 0x7FF4E182AE8
static const HRESULT s_rgIgnoredValid[] = {E_HANDLE, (HRESULT)0xC026200B};                  // 0x7FF4E182B08

static const float c_rColorKeyStep = 0.001953125f;

// 0x7FF4E0E2784 (no symbol)
// Pins a section's view when the composition runs at high memory priority. When the working set quota stops the lock,
// the working set grows in steps from 50 MB up to a quarter of the memory, at most 2 GB. A failed resize holds further
// tries off for 10 s.
static SIZE_T s_cbMaxWorkingSet = 0;                // 0x7FF4E189198
static SIZE_T s_cbWorkingSetStep = 0;               // 0x7FF4E1891A0
static UINT64 s_utcLastWorkingSetFailure = (UINT64)-1;  // 0x7FF4E18F9B8

static void LockSectionPages(void *pv, SIZE_T cb, CComposition *pComposition)
{
    static const SIZE_T c_cbMinWorkingSet = 50 * 1024 * 1024;
    if (VirtualLock(pv, cb) || GetLastError() != ERROR_WORKING_SET_QUOTA)
        return;
    if (s_utcLastWorkingSetFailure != (UINT64)-1 &&
        pComposition->m_utcFrameStart <= s_utcLastWorkingSetFailure + 100000000)
        return;

    SIZE_T cbMin, cbMax;
    if (!GetProcessWorkingSetSize(GetCurrentProcess(), &cbMin, &cbMax))
        return;

    SIZE_T cbLimit = s_cbMaxWorkingSet;
    SIZE_T cbStep = s_cbWorkingSetStep;
    if (!cbLimit)
    {
        UINT64 cbTotal = pComposition->GetTotalSysmemAvailable();
        float rTotal = (float)(__int64)cbTotal;
        if ((__int64)cbTotal < 0)
            rTotal += 18446744073709551616.0f;
        cbLimit = (UINT)(int)(rTotal * 0.25f);
        if (cbLimit > 0x80000000)
            cbLimit = 0x7FFFFFFF;
        s_cbMaxWorkingSet = cbLimit;
        cbStep = (cbLimit - c_cbMinWorkingSet) / 10;
        s_cbWorkingSetStep = cbStep;
    }

    SIZE_T cbSize = c_cbMinWorkingSet;
    if (cbMin >= c_cbMinWorkingSet)
    {
        if (cbMin >= cbLimit)
            return;
        cbSize = cbStep + cbMin;
    }

    for (bool fMore = true; fMore;)
    {
        if (cbSize > cbLimit)
        {
            cbSize = cbLimit;
            fMore = false;
        }
        if (!SetProcessWorkingSetSize(GetCurrentProcess(), cbSize, 0x80000000))
        {
            s_utcLastWorkingSetFailure = pComposition->m_utcFrameStart;
            return;
        }
        if (VirtualLock(pv, cb) || GetLastError() != ERROR_WORKING_SET_QUOTA)
            return;
        cbSize += s_cbWorkingSetStep;
        cbLimit = s_cbMaxWorkingSet;
    }
}

static IMILBitmap *AsBitmap(CBitmapOfDeviceBitmaps *pBitmap)
{
    return pBitmap ? static_cast<IMILBitmap *>(pBitmap) : nullptr;
}

// 0x7FF4E0E2A84 CMilGdiSpriteBitmap::CMilGdiSpriteBitmap
CMilGdiSpriteBitmap::CMilGdiSpriteBitmap(CComposition *pComposition)
    : CMilSlaveBitmap(pComposition), CDeviceDependentResource(pComposition)
{
    m_pCompositionRef = pComposition;
    if (pComposition)
        pComposition->AddRef();
    m_fReportedSize = false;
}

// 0x7FF4E0F09E0 CMilGdiSpriteBitmap::~CMilGdiSpriteBitmap
CMilGdiSpriteBitmap::~CMilGdiSpriteBitmap()
{
    if (m_fReportedSize)
        m_pCompositionRef->m_memoryStats.value0--;
    CMilGdiSpriteBitmap::ReleaseDeviceResources();
    for (UINT i = 0; i < m_cShared; i++)
    {
        m_rgShared[i] = 0;
        m_rgLuid[i].LowPart = 0;
        m_rgLuid[i].HighPart = 0;
    }
    if (m_pSurface)
    {
        m_pSurface->SetInformation(RedirectGDISurfaceCloseCompositorRef, 0, nullptr);
        m_pSurface->Release();
    }
    m_pCompositionRef->m_logicalSurfaces.RemoveLogicalSurfaceEntry(this, m_hSurface);
    if (m_spriteFlags & FlagDxShared)
    {
        m_pCompositionRef->m_logicalSurfaces.RemoveDxSharedEntry(this);
        m_spriteFlags &= ~FlagDxShared;
    }
    if (m_pCompositionRef)
        m_pCompositionRef->Release();
}

// 0x7FF4E0B55D0 CMilGdiSpriteBitmap::IsOfType
bool CMilGdiSpriteBitmap::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_GDISPRITEBITMAP || type == TYPE_BITMAPSOURCE || type == TYPE_IMAGESOURCE;
}

// 0x7FF4E0BAE84 CMilGdiSpriteBitmap::GetBitmapSource
// With a colour-keyed window showing a device surface, the source is an intermediate with the key applied.
HRESULT CMilGdiSpriteBitmap::GetBitmapSource(IMILBitmapSource **ppSource)
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_windowNodes.GetCount(); i++)
    {
        CWindowNode *pNode = m_windowNodes[i];
        if ((pNode->m_sourceModifications & 2) && m_pDeviceBitmap)
        {
            bool fNew = m_pColorKeyBitmap == nullptr;
            hr = EnsureColorKeyIntermediate();
            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(4, s_rgIgnoredColorKey, 2, hr, 1264);
                goto Cleanup;
            }
            if (fNew || !(m_colorKey == pNode->m_colorKey))
            {
                memcpy(&m_colorKey, &pNode->m_colorKey, sizeof(CColorKey));
                m_colorKeyMin = pNode->m_colorKeyMin;
                m_colorKeyMax = pNode->m_colorKeyMax;
                Convert_MilColorB_sRGB_To_MilColorF_sRGB(m_colorKeyMin, m_colorKeyRange.m_min);
                Convert_MilColorB_sRGB_To_MilColorF_sRGB(m_colorKeyMax, m_colorKeyRange.m_max);
                float r = m_colorKeyRange.m_max.r + c_rColorKeyStep;
                m_colorKeyRange.m_max.r = r > 1.0f ? 1.0f : r;
                r = m_colorKeyRange.m_max.g + c_rColorKeyStep;
                m_colorKeyRange.m_max.g = r > 1.0f ? 1.0f : r;
                r = m_colorKeyRange.m_max.b + c_rColorKeyStep;
                m_colorKeyRange.m_max.b = r > 1.0f ? 1.0f : r;
                r = m_colorKeyRange.m_min.r - c_rColorKeyStep;
                m_colorKeyRange.m_min.r = r < 0.0f ? 0.0f : r;
                r = m_colorKeyRange.m_min.g - c_rColorKeyStep;
                m_colorKeyRange.m_min.g = r < 0.0f ? 0.0f : r;
                r = m_colorKeyRange.m_min.b - c_rColorKeyStep;
                m_colorKeyRange.m_min.b = r < 0.0f ? 0.0f : r;
                EnsureFullSurfaceColorKey();
            }
        }
        else
        {
            if (m_pColorKeyBitmap)
            {
                m_pColorKeyBitmap->Release();
                m_pColorKeyBitmap = nullptr;
            }
            if (m_pColorKeyTarget)
            {
                m_pColorKeyTarget->Release();
                m_pColorKeyTarget = nullptr;
            }
        }
    }

    if (!m_pColorKeyBitmap)
    {
        IMILBitmapSource *pBitmap = m_pBitmap;
        if (pBitmap)
            pBitmap->AddRef();
        *ppSource = pBitmap;
        return hr;
    }

    hr = m_pColorKeyBitmap->GetBitmapSource(ppSource);
    if (SUCCEEDED(hr))
        return hr;
    MilInstrumentationCheckHR(4, s_rgIgnoredColorKey, 2, hr, 1311);

Cleanup:
    if (hr == (HRESULT)0x88982F0C || hr == (HRESULT)0x8898008D)
    {
        hr = S_OK;
        *ppSource = nullptr;
    }
    return hr;
}

// 0x7FF4E0BAF7C CMilGdiSpriteBitmap::GetBounds
// The margins were taken off the memory bitmap (RecreateBitmap), not off the device bitmap.
HRESULT CMilGdiSpriteBitmap::GetBounds(CContentBounder *pBounder, CMilRectF *prcBounds)
{
    UNREFERENCED_PARAMETER(pBounder);
    if (m_pDeviceBitmap)
    {
        float rLeft = (float)m_margins.cxLeftWidth;
        float rTop = (float)m_margins.cyTopHeight;
        prcBounds->left = rLeft;
        prcBounds->top = rTop;
        float rRight = (float)(int)(m_width - m_margins.cxRightWidth);
        prcBounds->right = rLeft > rRight ? rLeft : rRight;
        float rBottom = (float)(int)(m_height - m_margins.cyBottomHeight);
        prcBounds->bottom = rTop > rBottom ? rTop : rBottom;
    }
    else
    {
        prcBounds->left = 0.0f;
        prcBounds->top = 0.0f;
        prcBounds->right = (float)(int)m_width;
        prcBounds->bottom = (float)(int)m_height;
    }
    return S_OK;
}

// 0x7FF4E0DC740 CMilGdiSpriteBitmap::ReleaseDeviceResources
void CMilGdiSpriteBitmap::ReleaseDeviceResources()
{
    if (m_pDeviceBitmap)
    {
        m_pDeviceBitmap->Release();
        m_pDeviceBitmap = nullptr;
        m_pBitmap = nullptr;
    }
    if (m_pColorKeyBitmap)
    {
        m_pColorKeyBitmap->Release();
        m_pColorKeyBitmap = nullptr;
    }
    if (m_pColorKeyTarget)
    {
        m_pColorKeyTarget->Release();
        m_pColorKeyTarget = nullptr;
    }
    m_spriteFlags &= ~FlagHasToken;
    m_spriteFlags |= FlagTexturesLost;
    m_fTexturesEnsured = false;
    if (m_hrgnAccum)
    {
        DeleteObject(m_hrgnAccum);
        m_hrgnAccum = nullptr;
    }
    m_rcAccum.left = m_rcAccum.top = m_rcAccum.right = m_rcAccum.bottom = 0;
    CDeviceDependentResource::ReleaseDeviceResources();
}

// 0x7FF4E0B4F50 CMilGdiSpriteBitmap::NotifyDirty
// flags: 1 the dirty region, 2 the visible region, 4 with 1: the visible region replaces the dirty one. All three at
// once, from a command, is a whole refresh (Dirty).
HRESULT CMilGdiSpriteBitmap::NotifyDirty(CMilSlaveHandleTable *pTable, ULONG flags, UINT64 id)
{
    HRESULT hr = S_OK;
    HRESULT hrOut = S_OK;
    RGNDATA *pRgnData = nullptr;
    HGDIOBJ hrgnDirty = nullptr;
    HGDIOBJ hrgnVisible = nullptr;
    REDIRECT_SURFACE_DIRTYREGION info = {};
    ULONG cbInfo = sizeof(info);

    IMilRedirectedGDISurfaceManager *pManager = m_pCompositionRef->m_pSurfaceManager;
    if (pManager)
        pManager->AddRef();

    if (!m_pSurface)
    {
        hr = pManager->GetRedirSurface(m_hSurface, &m_pSurface);
        hrOut = hr;
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(4, s_rgIgnoredNotifyDirty, 4, hr, 1112);
            goto Cleanup;
        }
    }

    if (m_spriteFlags & FlagNoSection)
        goto Cleanup;

    if (pTable && (flags & 6) == 6)
    {
        hr = Dirty();
        hrOut = hr;
        if (FAILED(hr))
            MilInstrumentationCheckHR(4, s_rgIgnoredNotifyDirty, 4, hr, 1130);
        goto Cleanup;
    }

    info.id = id;
    info.phrgnDirty = (flags & 1) ? reinterpret_cast<HRGN *>(&hrgnDirty) : nullptr;
    info.phrgnVisible = (flags & 2) ? reinterpret_cast<HRGN *>(&hrgnVisible) : nullptr;
    if (FAILED(m_pSurface->GetInformation(RedirectGDISurfaceDirtyRegion, &cbInfo, &info)))
        goto Cleanup;

    // BUG FIX (dwmcore.md §16.43): a surface's first token can come without a dirty region, when win32k filled the surface
    // before it gave it to us. What was drawn so far (the visible region, id 0) is dirty then, as in 19041's DirtyFromAccum
    // (0x180031BE8). The original took nothing, so the sprite never showed: the pointer, while a window is moved or resized.
    // No surface has the id 0: CWindowNode::SetSpriteImage asks with it for what was drawn before any token.
    if ((flags & 1) && !hrgnDirty && !(m_spriteFlags & FlagHasToken))
    {
        REDIRECT_SURFACE_DIRTYREGION drawn = {};
        drawn.phrgnVisible = reinterpret_cast<HRGN *>(&hrgnDirty);
        if (FAILED(m_pSurface->GetInformation(RedirectGDISurfaceDirtyRegion, &cbInfo, &drawn)))
            goto Cleanup;
        RECT rc;
        if (!id && (!hrgnDirty || GetRgnBox(static_cast<HRGN>(hrgnDirty), &rc) == NULLREGION))
            goto Cleanup;       // nothing drawn yet: still no content
    }

    if (flags & 5)
        m_spriteFlags |= FlagHasDirtyRegion;

    {
        HRGN hrgn;
        if ((flags & 4) && hrgnVisible)
        {
            if (hrgnDirty)
            {
                DeleteObject(hrgnDirty);
                hrgnDirty = nullptr;
            }
            hrgn = static_cast<HRGN>(hrgnVisible);
        }
        else
        {
            hrgn = static_cast<HRGN>(hrgnDirty);
        }

        if (hrgn)
        {
            hr = HrgnToRgnData(hrgn, &pRgnData);
            hrOut = hr;
            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(4, s_rgIgnoredNotifyDirty, 4, hr, 1165);
                goto Cleanup;
            }

            int cRects = pRgnData->rdh.nCount;
            const RECT *prgRects = reinterpret_cast<const RECT *>(pRgnData->Buffer);
            for (int i = 0; i < cRects; i++)
            {
                hr = AddDirtyRect(prgRects[i]);
                hrOut = hr;
                if (FAILED(hr))
                {
                    MilInstrumentationCheckHR(4, s_rgIgnoredNotifyDirty, 4, hr, 1173);
                    goto Cleanup;
                }
            }
            for (UINT i = 0; i < m_windowNodes.GetCount(); i++)
            {
                hr = m_windowNodes[i]->NotifyDirtySurface(prgRects, cRects, (UINT)info.result,
                                                          !(m_spriteFlags & FlagHasToken));
                hrOut = hr;
                if (FAILED(hr))
                {
                    MilInstrumentationCheckHR(4, s_rgIgnoredNotifyDirty, 4, hr, 1181);
                    goto Cleanup;
                }
            }
            m_spriteFlags |= FlagHasToken;
        }
    }

    if (hrgnVisible)
    {
        RECT rc;
        if (GetRgnBox(static_cast<HRGN>(hrgnVisible), &rc) != NULLREGION)
        {
            for (UINT i = 0; i < m_windowNodes.GetCount(); i++)
            {
                hr = m_windowNodes[i]->NotifyDirtyClip(pTable, static_cast<HRGN>(hrgnVisible));
                hrOut = hr;
                if (FAILED(hr))
                {
                    MilInstrumentationCheckHR(4, s_rgIgnoredNotifyDirty, 4, hr, 1192);
                    goto Cleanup;
                }
            }
        }
    }

Cleanup:
    TranslateDXGIorD3DErrorInContext(hr, static_cast<DXGIFunctionContext::Enum>(15), &hrOut);
    if (pManager)
        pManager->Release();
    if (pRgnData)
        WPF::g_pProcessHeap->Free(pRgnData);
    if (hrgnDirty)
        DeleteObject(hrgnDirty);
    if (hrgnVisible)
        DeleteObject(hrgnVisible);
    return hrOut;
}

// 0x7FF4E0B51D8 CMilGdiSpriteBitmap::AddDirtyRect
// The rectangle is in the surface; the memory bitmap starts at the margins.
HRESULT CMilGdiSpriteBitmap::AddDirtyRect(const RECT &rc)
{
    HRESULT hr = S_OK;
    IMILBitmap *pBitmap = static_cast<IMILBitmap *>(m_pBitmap);
    if (pBitmap)
    {
        pBitmap->AddRef();
        int left = rc.left - m_margins.cxLeftWidth;
        if (left < 0)
            left = 0;
        int top = rc.top - m_margins.cyTopHeight;
        if (top < 0)
            top = 0;
        int width = rc.right - rc.left;
        if (width < 0)
            width = 0;
        int right = left + width;
        int height = rc.bottom - rc.top;
        if (height < 0)
            height = 0;
        int bottom = top + height;
        if ((int)m_width < right)
            right = m_width;
        if ((int)m_height < bottom)
            bottom = m_height;
        RECT rcBitmap = {left, top, right, bottom};
        if (right > left && bottom > top)
        {
            hr = pBitmap->AddDirtyRect(&rcBitmap);
            if (FAILED(hr))
                DoStackCapture(hr, 703);
        }
        pBitmap->Release();
    }
    return hr;
}

// 0x7FF4E0E1110 CMilGdiSpriteBitmap::RegisterForSignaling
// Asks win32k to signal the compositor when the surface gets dirty.
HRESULT CMilGdiSpriteBitmap::RegisterForSignaling()
{
    HRESULT hr = S_OK;
    HRESULT hrOut = S_OK;
    IMilRedirectedGDISurfaceManager *pManager = m_pCompositionRef->m_pSurfaceManager;
    if (pManager)
        pManager->AddRef();

    if (!m_pSurface)
    {
        hr = pManager->GetRedirSurface(m_hSurface, &m_pSurface);
        hrOut = hr;
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(4, s_rgIgnoredSignaling, 1, hr, 1842);
            goto Cleanup;
        }
    }

    if (m_surfaceType == 1)
    {
        UINT fSignal = 1;
        hr = m_pSurface->SetInformation(RedirectGDISurfaceSignalOnDirty, sizeof(fSignal), &fSignal);
        hrOut = hr;
        if (FAILED(hr))
            MilInstrumentationCheckHR(4, s_rgIgnoredSignaling, 1, hr, 1849);
    }
    else if (m_surfaceType == 3)
    {
        REDIRECT_SURFACE_STYLE style = {};
        style.value08 = 1;
        style.value0C = m_format;
        for (UINT i = 0; i < m_cShared; i++)
        {
            style.value10 = *reinterpret_cast<const UINT64 *>(&m_rgLuid[i]);
            style.hShared = m_rgShared[i];
            hr = m_pSurface->SetInformation(RedirectGDISurfaceSignalOnDirtyDx, sizeof(style), &style);
            hrOut = hr;
            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(4, s_rgIgnoredSignaling, 1, hr, 1863);
                break;
            }
        }
    }

Cleanup:
    TranslateDXGIorD3DErrorInContext(hr, static_cast<DXGIFunctionContext::Enum>(13), &hrOut);
    if (pManager)
        pManager->Release();
    return hrOut;
}

// 0x7FF4E0E1E8C CMilGdiSpriteBitmap::ProcessUpdateMargins
HRESULT CMilGdiSpriteBitmap::ProcessUpdateMargins(CMilSlaveHandleTable *pTable,
                                                  const MILCMD_GDISPRITEBITMAP_UPDATEMARGINS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr = S_OK;
    const MARGINS &margins = pCmd->margins;
    if (margins.cxLeftWidth < 0 || margins.cxRightWidth < 0 || margins.cyTopHeight < 0 || margins.cyBottomHeight < 0)
        IFCFAIL(E_INVALIDARG, 605);

    if (m_margins.cxLeftWidth != margins.cxLeftWidth || m_margins.cxRightWidth != margins.cxRightWidth ||
        m_margins.cyTopHeight != margins.cyTopHeight || m_margins.cyBottomHeight != margins.cyBottomHeight)
    {
        m_margins = margins;
        if (!m_pDeviceBitmap)
            IFC(RecreateBitmap(), 618);
    }
Cleanup:
    return hr;
}

// 0x7FF4E0E2090 CMilGdiSpriteBitmap::AddWindowNode
HRESULT CMilGdiSpriteBitmap::AddWindowNode(CWindowNode *pNode)
{
    HRESULT hr = S_OK;
    if (m_windowNodes.Find(pNode) == m_windowNodes.GetCount())
    {
        hr = m_windowNodes.Add(pNode);
        if (FAILED(hr))
            DoStackCapture(hr, 99);
    }
    return hr;
}

// 0x7FF4E0E24CC CMilGdiSpriteBitmap::UpdateSurface
HRESULT CMilGdiSpriteBitmap::UpdateSurface(DXGI_FORMAT format)
{
    HRESULT hr;
    REDIRECT_SURFACE_DATA data;
    memset(&data, 0, sizeof(data));
    data.format = format;
    ULONG cbData = sizeof(data);
    IMilRedirectedGDISurfaceManager *pManager = m_pCompositionRef->m_pSurfaceManager;
    if (pManager)
        pManager->AddRef();

    if (m_pSurface || SUCCEEDED(pManager->GetRedirSurface(m_hSurface, &m_pSurface)))
    {
        HRESULT hrInfo = m_pSurface->GetInformation(RedirectGDISurfaceData, &cbData, &data);
        m_cShared = 0;
        m_surfaceType = 0;
        m_stride = data.stride;
        if (SUCCEEDED(hrInfo))
        {
            m_updateId = data.updateId;
            m_surfaceType = data.type;
            if (data.type == 1)
            {
                m_surfaceWidth = data.width;
                m_surfaceHeight = data.height;
                UINT64 cbStride = (UINT64)data.width * 4;
                if (cbStride > 0xFFFFFFFF)
                {
                    m_stride = (UINT)-1;
                    IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 273);
                }
                m_stride = (UINT)cbStride;
                m_offset = 0;
                static_cast<CDeviceDependentResource *>(this)->ReleaseDeviceResources();
                if (m_spriteFlags & FlagDxShared)
                {
                    m_pCompositionRef->m_logicalSurfaces.RemoveDxSharedEntry(this);
                    m_spriteFlags &= ~FlagDxShared;
                }
            }
            else
            {
                data.hSection = nullptr;
                if (data.type == 3)
                {
                    for (UINT i = 0; i < data.cShared; i++)
                    {
                        m_rgShared[i] = data.rgShared[i].hShared;
                        m_rgLuid[i] = data.rgShared[i].luidAdapter;
                    }
                    m_cShared = data.cShared;
                }
            }
        }
    }

    m_format = data.format;
    hr = S_OK;
    m_fPremultiplied = HasAlphaChannel(data.format);
    switch (data.format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        m_colorSpace = static_cast<ColorSpace>(2);
        break;
    case DXGI_FORMAT_R16G16B16A16_UNORM:
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        m_colorSpace = static_cast<ColorSpace>(1);
        break;
    default:
        IFCFAIL((HRESULT)0x88982F48, 361);
    }

    IFC(HandleSectionChange(data.hSection, m_pSurface), 367);
    if (m_surfaceType == 3)
        IFC(CreateDeviceBitmap(m_pSurface, data.width, data.height), 373);

Cleanup:
    if (pManager)
        pManager->Release();
    return hr;
}

// 0x7FF4E0E26A0 CMilGdiSpriteBitmap::HandleSectionChange
HRESULT CMilGdiSpriteBitmap::HandleSectionChange(HANDLE hSection, IMilRedirectedGDISurface *pSurface)
{
    UNREFERENCED_PARAMETER(pSurface);
    HRESULT hr = S_OK;
    Dispose();
    if (!hSection)
        return hr;

    SIZE_T cbView = 0;
    LARGE_INTEGER offset = {};
    NTSTATUS status = NtMapViewOfSection(hSection, GetCurrentProcess(), &m_pvView, 0, 0, &offset, &cbView, 2, 0,
                                         PAGE_READWRITE);
    if (status < 0)
    {
        hr = status | 0x10000000;
        DoStackCapture(hr, 546);
        CloseHandle(hSection);
        return hr;
    }

    m_hSection = hSection;
    hr = RecreateBitmap();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 554);
        return hr;
    }
    DiagnosticsReportSpriteCreation(cbView);
    if (m_pCompositionRef->m_fHighMemoryPriority)
        LockSectionPages(m_pvView, cbView, m_pCompositionRef);
    return hr;
}

// 0x7FF4E0E27E0 CMilGdiSpriteBitmap::DiagnosticsReportSpriteCreation
void CMilGdiSpriteBitmap::DiagnosticsReportSpriteCreation(SIZE_T cbSection)
{
    if (!m_fReportedSize && cbSection > 0x75300)
    {
        m_pCompositionRef->m_memoryStats.value0++;
        m_fReportedSize = true;
    }
}

// 0x7FF4E0E2B2C CMilGdiSpriteBitmap::ProcessUpdate
HRESULT CMilGdiSpriteBitmap::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_GDISPRITEBITMAP *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    HRESULT hrOut;
    m_spriteFlags ^= (m_spriteFlags ^ ((pCmd->hSection == 0) << 6)) & FlagNoSection;
    m_hSurface = pCmd->hSurface;

    IMilRedirectedGDISurfaceManager *pManager = m_pCompositionRef->m_pSurfaceManager;
    if (pManager)
        pManager->AddRef();

    hr = pManager->GetRedirSurface(m_hSurface, &m_pSurface);
    hrOut = hr;
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredUpdate, 3, hr, 117);
        goto Cleanup;
    }

    hr = m_pCompositionRef->m_logicalSurfaces.CreateLogicalSurfaceEntry(m_hSurface, this);
    hrOut = hr;
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredUpdate, 3, hr, 119);
        goto Cleanup;
    }

    hr = m_pSurface->SetInformation(RedirectGDISurfaceOpenCompositorRef, 0, nullptr);
    hrOut = hr;
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredUpdate, 3, hr, 123);
        goto Cleanup;
    }
    ETW_EVENT(Template_xx, EVTDESC_PROCESS_GDISPRITE_LOGICALSURFACE_ASSOCIATION, reinterpret_cast<UINT64>(this), m_hSurface);

Cleanup:
    TranslateDXGIorD3DErrorInContext(hr, static_cast<DXGIFunctionContext::Enum>(14), &hrOut);
    pManager->Release();
    return hrOut;
}

// 0x7FF4E0E2C58 CMilGdiSpriteBitmap::ProcessUpdateSurface
HRESULT CMilGdiSpriteBitmap::ProcessUpdateSurface(CMilSlaveHandleTable *pTable,
                                                  const MILCMD_GDISPRITEBITMAP_UPDATESURFACE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    return UpdateSurface(pCmd->format);
}

// 0x7FF4E0E2C68 CMilGdiSpriteBitmap::RecreateBitmap
// The memory bitmap over the view, without the margins.
HRESULT CMilGdiSpriteBitmap::RecreateBitmap()
{
    HRESULT hr = S_OK;
    if (m_pBitmap)
    {
        m_pBitmap->Release();
        m_pBitmap = nullptr;
    }
    if (m_hSection)
    {
        int left = m_margins.cxLeftWidth;
        int top = m_margins.cyTopHeight;
        UINT stride = m_stride;
        UINT offset = top * stride + 4 * left;
        m_offset = offset;
        int marginX = m_margins.cxRightWidth + left;
        int marginY = top + m_margins.cyBottomHeight;
        if (marginX < 0)
            marginX = 0;
        if (m_surfaceWidth < (UINT)marginX)
            marginX = m_surfaceWidth;
        UINT width = m_surfaceWidth - marginX;
        if (marginY < 0)
            marginY = 0;
        m_width = width;
        if (m_surfaceHeight < (UINT)marginY)
            marginY = m_surfaceHeight;
        UINT height = m_surfaceHeight - marginY;
        m_height = height;
        if (width && height)
        {
            BYTE bpp;
            switch (m_format)
            {
            case DXGI_FORMAT_R32G32B32A32_FLOAT:
                bpp = 128;
                break;
            case DXGI_FORMAT_R16G16B16A16_FLOAT:
            case DXGI_FORMAT_R16G16B16A16_UNORM:
                bpp = 64;
                break;
            case DXGI_FORMAT_R10G10B10A2_UNORM:
            case DXGI_FORMAT_R8G8B8A8_UNORM:
            case DXGI_FORMAT_B8G8R8A8_UNORM:
            case DXGI_FORMAT_B8G8R8X8_UNORM:
                bpp = 32;
                break;
            case DXGI_FORMAT_R8_UNORM:
                bpp = 8;
                break;
            default:
                bpp = 0;
                break;
            }
            IMILBitmap *pBitmap = nullptr;
            hr = MILCreateBitmapFromMemory(width, height, m_format, m_fPremultiplied, m_colorSpace, stride,
                                           stride * (height - 1) + (int)(width * bpp + 7) / 8,
                                           static_cast<BYTE *>(m_pvView) + offset, &pBitmap);
            m_pBitmap = pBitmap;
            if (FAILED(hr))
            {
                DoStackCapture(hr, 663);
                return hr;
            }
        }
    }
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0F6198 CMilGdiSpriteBitmap::ClipWithDeviceBitmapAccumRgn
HRESULT CMilGdiSpriteBitmap::ClipWithDeviceBitmapAccumRgn(HRGN hrgn)
{
    HRESULT hr = S_OK;
    HRGN hrgnRect = nullptr;
    if (!m_pDeviceBitmap || m_accumMode != 1)
        return hr;

    if (!m_hrgnAccum)
    {
        SetLastError(0);
        hrgnRect = CreateRectRgnIndirect(&m_rcAccum);
        if (!hrgnRect)
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            if (SUCCEEDED(hr))
                hr = CheckGUIHandleQuota(0, E_OUTOFMEMORY, MILERR_WIN32ERROR);
            DoStackCapture(hr, 1686);
            return hr;
        }
    }
    SetLastError(0);
    if (!CombineRgn(hrgn, hrgn, m_hrgnAccum ? m_hrgnAccum : hrgnRect, RGN_AND))
    {
        hr = HrFromLastError();
        DoStackCapture(hr, 1689);
    }
    if (hrgnRect)
        DeleteObject(hrgnRect);
    return hr;
}

// 0x7FF4E116780 CMilGdiSpriteBitmap::ProcessUnmapSection
// The memory bitmap's bits go with the view; a realization that still needs them keeps the section mapped.
HRESULT CMilGdiSpriteBitmap::ProcessUnmapSection(CMilSlaveHandleTable *pTable,
                                                 const MILCMD_GDISPRITEBITMAP_UNMAPSECTION *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    if (m_pDeviceBitmap)
        return S_OK;
    if (m_pBitmap)
    {
        CBitmap *pBitmap = static_cast<CBitmap *>(static_cast<IMILBitmap *>(m_pBitmap));
        CSlaveHWndRenderTarget *pTarget = m_pCompositionRef->GetDesktopTargetNoAddRef();
        if (pTarget && !pTarget->KeepOnlyFullValidRealizations(pBitmap))
            return S_OK;
        static_cast<CSystemMemoryBitmap *>(pBitmap)->m_pPixels = nullptr;
        static_cast<CSystemMemoryBitmap *>(pBitmap)->m_stride = 0;
    }
    UnmapSection();
    return S_OK;
}

// 0x7FF4E11C1BC CMilGdiSpriteBitmap::ProcessNotifyDirty
HRESULT CMilGdiSpriteBitmap::ProcessNotifyDirty(CMilSlaveHandleTable *pTable,
                                                const MILCMD_GDISPRITEBITMAP_NOTIFYDIRTY *pCmd)
{
    return NotifyDirty(pTable, pCmd->flags, pCmd->id);
}

// 0x7FF4E14B8A8 CMilGdiSpriteBitmap::CreateDeviceBitmap
HRESULT CMilGdiSpriteBitmap::CreateDeviceBitmap(IMilRedirectedGDISurface *pSurface, UINT uWidth, UINT uHeight)
{
    HRESULT hr;
    static_cast<CDeviceDependentResource *>(this)->ReleaseDeviceResources();
    if (uWidth && uHeight)
    {
        hr = CBitmapOfDeviceBitmaps::Create(uWidth, uHeight, m_format, m_fPremultiplied, m_colorSpace, &m_pDeviceBitmap);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 786);
            return hr;
        }
    }
    m_width = uWidth;
    m_height = uHeight;
    m_pBitmap = AsBitmap(m_pDeviceBitmap);
    hr = EnsureTextures(pSurface, static_cast<DXGIFunctionContext::Enum>(11));
    if (FAILED(hr))
    {
        DoStackCapture(hr, 795);
        return hr;
    }
    // PORT10: on 19041-19045 the surface win32k names is shown as it is (Tokens10240::SurfaceIsShownWhenNamed). Waiting
    // for its GDI tokens, as Windows 7 does, left a resized window's surfaces empty: each was replaced by the next before
    // they came, and the window's content vanished while it was resized (docs/win10-19041-plan.md §6, 2026-12-19). Our
    // redirected surfaces have one shared handle (CMilRedirectedGDISurface's RedirectGDISurfaceData).
    if (m_pDeviceBitmap && m_cShared == 1 && Tokens10240::SurfaceIsShownWhenNamed())
    {
        CMilRectU rc;
        rc.left = 0;
        rc.top = 0;
        rc.right = m_width;
        rc.bottom = m_height;
        m_pDeviceBitmap->AddUpdateRect(reinterpret_cast<void *>(m_rgShared[0]), rc);
    }
    if (!(m_spriteFlags & FlagDxShared))
    {
        hr = m_pCompositionRef->m_logicalSurfaces.CreateDxSharedEntry(this);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 799);
            return hr;
        }
        m_spriteFlags |= FlagDxShared;
    }
    return hr;
}

// 0x7FF4E14B9A8 CMilGdiSpriteBitmap::EnsureTextures
// Opens each shared handle as a device bitmap on the desktop target.
HRESULT CMilGdiSpriteBitmap::EnsureTextures(IMilRedirectedGDISurface *pSurface, DXGIFunctionContext::Enum context)
{
    UNREFERENCED_PARAMETER(pSurface);
    HRESULT hr = S_OK;
    HRESULT hrOut = S_OK;
    IRenderTargetInternal *pTarget = nullptr;
    IMILRenderTargetHWND *pHwndTarget = nullptr;

    if (m_fTexturesEnsured || !m_pDeviceBitmap)
        return hr;

    hr = GetRenderInterface(true, &pTarget);
    hrOut = hr;
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredTextures, 6, hr, 840);
        goto Cleanup;
    }

    hr = pTarget->QueryInterface(IID_IMILRenderTargetHWND, reinterpret_cast<void **>(&pHwndTarget));
    hrOut = hr;
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredTextures, 6, hr, 842);
        goto Cleanup;
    }

    {
        const CDisplaySet *pDisplaySet = pTarget->GetMetaRenderTarget()->m_pDisplaySet;
        MilRectU rc = {0, 0, m_width, m_height};
        DXGI_FORMAT format = m_format;
        for (UINT i = 0; i < m_cShared; i++)
        {
            UINT uDisplay = 0;
            hr = pDisplaySet->GetDisplayIndexFromAdapterLUID(m_rgLuid[i], &uDisplay);
            hrOut = hr;
            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(4, s_rgIgnoredTextures, 6, hr, 865);
                goto Cleanup;
            }
            hr = pHwndTarget->GetBitmapSharedHandle(AsBitmap(m_pDeviceBitmap), m_rgLuid[i], 0, nullptr, nullptr, rc, false,
                                                    &format, reinterpret_cast<void **>(&m_rgShared[i]));
            hrOut = hr;
            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(4, s_rgIgnoredTextures, 6, hr, 879);
                goto Cleanup;
            }
        }
        m_spriteFlags &= ~FlagTexturesLost;
        m_fTexturesEnsured = true;
    }

Cleanup:
    if (FAILED(hr))
    {
        TranslateDXGIorD3DErrorInContext(hr, context, &hrOut);
        hr = hrOut;
    }
    if (pHwndTarget)
        pHwndTarget->Release();
    if (pTarget)
        pTarget->Release();
    return hr;
}

// 0x7FF4E14BC30 CMilGdiSpriteBitmap::RecreateTextures
HRESULT CMilGdiSpriteBitmap::RecreateTextures()
{
    HRESULT hr = S_OK;
    if (!m_pDeviceBitmap)
    {
        hr = UpdateSurface(m_format);
        if (FAILED(hr))
            DoStackCapture(hr, 918);
    }
    return hr;
}

// 0x7FF4E14BC6C CMilGdiSpriteBitmap::ProcessPresentHistoryToken
// A present into the surface: token kind 1 (GDI, dirty rects at +0x18) or 3 (blt, at +0x20).
HRESULT CMilGdiSpriteBitmap::ProcessPresentHistoryToken(const BYTE *pToken)
{
    HRESULT hr = S_OK;
    if (!m_pDeviceBitmap)
        return hr;

    bool fDirtyAccumChanged = false;
    bool fFailed = false;
    BYTE oldFlags = m_spriteFlags;
    m_spriteFlags = oldFlags | FlagHasToken;
    bool fFirst = !(oldFlags & FlagHasToken);

    UINT tokenType = *reinterpret_cast<const UINT *>(pToken);
    const BYTE *pbRects = tokenType == 1 ? pToken + 24 : pToken + 32;
    UINT cRects = *reinterpret_cast<const UINT *>(pbRects);
    const RECT *prgRects = reinterpret_cast<const RECT *>(pbRects + 4);
    void *hShared = *reinterpret_cast<void *const *>(pToken + 16);

    IFC(UpdateDirtyAccum(prgRects, cRects, &fDirtyAccumChanged), 975);

    for (UINT i = 0; i < cRects; i++)
    {
        CMilRectF rc;
        rc.left = (float)prgRects[i].left;
        rc.top = (float)prgRects[i].top;
        rc.right = (float)prgRects[i].right;
        rc.bottom = (float)prgRects[i].bottom;
        m_pDeviceBitmap->AddUpdateRect(hShared, rc);
        if (m_pColorKeyTarget)
            IFC(m_pColorKeyTarget->ColorKey(AsBitmap(m_pDeviceBitmap), &m_colorKeyRange, &rc), 1003);
    }

    for (UINT i = 0; i < m_windowNodes.GetCount(); i++)
    {
        if (fFirst)
        {
            ETW_EVENT(Template_xxxxx, EVTDESC_BIND_GDISPRITEBITMAP_FIRST_TOKEN, reinterpret_cast<UINT64>(this), reinterpret_cast<UINT64>(hShared),
                      reinterpret_cast<UINT64>(m_windowNodes[i]), reinterpret_cast<UINT64>(m_windowNodes[i]->GetParent()), m_hSurface);
        }
        IFC(m_windowNodes[i]->NotifyDirtySurface2(prgRects, cRects, fFirst, &fFailed), 1029);
    }

    if (m_pColorKeyTarget && fFailed)
        IFC(EnsureFullSurfaceColorKey(), 1038);

    if (fDirtyAccumChanged)
        IFC(NotifyDirty(nullptr, 2, 0), 1048);

    if (tokenType == 3)
    {
        __int64 id = *reinterpret_cast<const __int64 *>(pToken + 24);
        if (id >= 0)
        {
            if (id)
                IFC(m_pCompositionRef->GetSfmSurfaceManager()->AddDxBltEventId(id), 1067);
        }
        else
        {
            m_spriteFlags |= FlagTokenPending;
            m_token.kind = 1;
            m_token.value = m_hSurface;
            m_token.handle = id;
        }
    }

Cleanup:
    return hr;
}

// 0x7FF4E14BF98 CMilGdiSpriteBitmap::Dirty
// Pretends the whole dirty region of the surface was presented, one token per shared handle and 16 rectangles.
HRESULT CMilGdiSpriteBitmap::Dirty()
{
    HRESULT hr = S_OK;
    if (m_cShared || m_fTexturesEnsured)
    {
#pragma pack(push, 4)
        struct GdiToken
        {
            UINT type;          // +0x00
            UINT cb;
            UINT64 reserved;
            UINT64 hShared;     // +0x10
            UINT cRects;        // +0x18
            RECT rgRects[16];   // +0x1C
        };
#pragma pack(pop)
        static_assert(offsetof(GdiToken, rgRects) == 0x1C, "GdiToken layout");

        GdiToken token;
        memset(&token, 0, sizeof(token));
        token.type = 1;

        HGDIOBJ hrgn = nullptr;
        RGNDATA *pRgnData = nullptr;
        REDIRECT_SURFACE_DIRTYREGION info = {};
        ULONG cbInfo = sizeof(info);
        info.phrgnVisible = reinterpret_cast<HRGN *>(&hrgn);
        hr = m_pSurface->GetInformation(RedirectGDISurfaceDirtyRegion, &cbInfo, &info);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1367);
        }
        else
        {
            hr = HrgnToRgnData(static_cast<HRGN>(hrgn), &pRgnData);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1369);
            }
            else
            {
                DWORD cTotal = pRgnData->rdh.nCount;
                const RECT *prgRects = reinterpret_cast<const RECT *>(pRgnData->Buffer);
                for (DWORD iRect = 0; iRect < cTotal && SUCCEEDED(hr);)
                {
                    UINT cBatch = cTotal - iRect < 16 ? cTotal - iRect : 16;
                    memcpy(token.rgRects, &prgRects[iRect], cBatch * sizeof(RECT));
                    token.cRects = cBatch;
                    for (UINT i = 0; i < m_cShared; i++)
                    {
                        token.hShared = m_rgShared[i];
                        hr = ProcessPresentHistoryToken(reinterpret_cast<const BYTE *>(&token));
                        if (FAILED(hr))
                        {
                            DoStackCapture(hr, 1395);
                            break;
                        }
                    }
                    iRect += cBatch;
                }
            }
            if (pRgnData)
                WPF::g_pProcessHeap->Free(pRgnData);
        }
        if (hrgn)
            DeleteObject(hrgn);
        return hr;
    }

    if (!m_hSection)
        return hr;

    hr = NotifyDirty(nullptr, 7, m_updateId);
    if (FAILED(hr))
        DoStackCapture(hr, 1405);
    return hr;
}

// 0x7FF4E14C1F0 CMilGdiSpriteBitmap::ForceDirty
HRESULT CMilGdiSpriteBitmap::ForceDirty(DXGIFunctionContext::Enum context)
{
    UNREFERENCED_PARAMETER(context);
    HRESULT hr = Dirty();
    HRESULT hrOut = hr;
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1437);
        TranslateDXGIorD3DErrorInContext(hr, static_cast<DXGIFunctionContext::Enum>(15), &hrOut);
    }
    return hrOut;
}

// 0x7FF4E14C234 CMilGdiSpriteBitmap::EnsureColorKeyIntermediate
HRESULT CMilGdiSpriteBitmap::EnsureColorKeyIntermediate()
{
    HRESULT hr = S_OK;
    IRenderTargetInternal *pTarget = nullptr;
    if (m_pColorKeyBitmap)
        return hr;

    DXGI_FORMAT format = DXGI_FORMAT_B8G8R8A8_UNORM;
    IntermediateRTUsage usage = {1, 0};
    hr = GetRenderInterface(true, &pTarget);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredColorKey, 2, hr, 1476);
        goto Failed;
    }

    hr = reinterpret_cast<IRenderTargetCreator *>(reinterpret_cast<void **>(pTarget) + 1)
             ->CreateRenderTargetBitmap(m_width, m_height, usage, 0, &format, true, m_colorSpace, nullptr,
                                        &m_pColorKeyBitmap);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredColorKey, 2, hr, 1486);
        goto Failed;
    }

    hr = m_pColorKeyBitmap->QueryInterface(IID_IRenderTargetInternal, reinterpret_cast<void **>(&m_pColorKeyTarget));
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredColorKey, 2, hr, 1489);
        goto Failed;
    }
    goto Done;

Failed:
    if (m_pColorKeyBitmap)
    {
        m_pColorKeyBitmap->Release();
        m_pColorKeyBitmap = nullptr;
    }
Done:
    if (pTarget)
        pTarget->Release();
    return hr;
}

// 0x7FF4E14C38C CMilGdiSpriteBitmap::EnsureFullSurfaceColorKey
HRESULT CMilGdiSpriteBitmap::EnsureFullSurfaceColorKey()
{
    HRESULT hr = S_OK;
    if (m_pColorKeyTarget)
    {
        CMilRectF rc;
        rc.left = 0.0f;
        rc.top = 0.0f;
        rc.right = (float)(int)m_width;
        rc.bottom = (float)(int)m_height;
        hr = m_pColorKeyTarget->ColorKey(AsBitmap(m_pDeviceBitmap), &m_colorKeyRange, &rc);
        if (FAILED(hr))
            DoStackCapture(hr, 1527);
    }
    return hr;
}

// 0x7FF4E14C424 CMilGdiSpriteBitmap::UpdateDirtyAccum
// The area of the surface that has content. It stays a rectangle while each update touches it or lies inside it;
// *pfChanged says it grew, so the window's clip has to be redone.
HRESULT CMilGdiSpriteBitmap::UpdateDirtyAccum(const RECT *prgRects, UINT cRects, bool *pfChanged)
{
    HRESULT hr = S_OK;
    HRGN hrgnScratch = nullptr;
    HRGN hrgnUpdate = nullptr;
    bool fChanged = false;
    const RECT *prcNext = prgRects;
    UINT cLeft = cRects;

    if (m_accumMode == 2)
        goto Done;

    if (!m_hrgnAccum)
    {
        UINT i;
        bool fGrew = false;
        for (i = 0; i < cRects; i++)
        {
            const RECT &rc = prgRects[i];
            if (m_rcAccum.left <= rc.left && m_rcAccum.top <= rc.top && m_rcAccum.right >= rc.right &&
                m_rcAccum.bottom >= rc.bottom)
                continue;
            fGrew = true;
            if (rc.left > m_rcAccum.left || rc.top > m_rcAccum.top || rc.right < m_rcAccum.right ||
                rc.bottom < m_rcAccum.bottom)
                break;
            m_rcAccum = rc;
        }
        if (i < cRects)
        {
            SetLastError(0);
            m_hrgnAccum = CreateRectRgnIndirect(&m_rcAccum);
            if (!m_hrgnAccum)
            {
                hr = HRESULT_FROM_WIN32(GetLastError());
                if (SUCCEEDED(hr))
                    hr = CheckGUIHandleQuota(0, E_OUTOFMEMORY, MILERR_WIN32ERROR);
                DoStackCapture(hr, 1585);
                return hr;
            }
            prcNext = &prgRects[i];
            cLeft = cRects - i;
        }
        fChanged = fGrew;
    }

    if (m_hrgnAccum && cLeft)
    {
        SetLastError(0);
        hrgnUpdate = CreateRectRgn(prcNext->left, prcNext->top, prcNext->right, prcNext->bottom);
        if (!hrgnUpdate)
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            if (SUCCEEDED(hr))
                hr = CheckGUIHandleQuota(0, E_OUTOFMEMORY, MILERR_WIN32ERROR);
            DoStackCapture(hr, 1604);
            goto Cleanup;
        }

        SetLastError(0);
        hrgnScratch = CreateRectRgn(0, 0, 0, 0);
        if (!hrgnScratch)
        {
            hr = HRESULT_FROM_WIN32(GetLastError());
            if (SUCCEEDED(hr))
                hr = CheckGUIHandleQuota(0, E_OUTOFMEMORY, MILERR_WIN32ERROR);
            DoStackCapture(hr, 1606);
            goto Cleanup;
        }

        for (UINT i = 1; i < cLeft; i++)
        {
            SetLastError(0);
            if (!SetRectRgn(hrgnScratch, prcNext[i].left, prcNext[i].top, prcNext[i].right, prcNext[i].bottom))
                IFCFAIL(HrFromLastError(), 1617);
            SetLastError(0);
            if (!CombineRgn(hrgnUpdate, hrgnUpdate, hrgnScratch, RGN_OR))
                IFCFAIL(HrFromLastError(), 1619);
        }

        if (CombineRgn(hrgnScratch, hrgnUpdate, m_hrgnAccum, RGN_DIFF) != NULLREGION)
        {
            fChanged = true;
            SetLastError(0);
            if (!CombineRgn(m_hrgnAccum, m_hrgnAccum, hrgnUpdate, RGN_OR))
                IFCFAIL(HrFromLastError(), 1633);
            if (GetRgnBox(m_hrgnAccum, &m_rcAccum) == SIMPLEREGION)
            {
                DeleteObject(m_hrgnAccum);
                m_hrgnAccum = nullptr;
            }
        }
    }

Done:
    *pfChanged = fChanged;
Cleanup:
    if (hrgnScratch)
        DeleteObject(hrgnScratch);
    if (hrgnUpdate)
        DeleteObject(hrgnUpdate);
    return hr;
}

// 0x7FF4E14C7A0 CMilGdiSpriteBitmap::HasValidDeviceBitmapObject
// The surface may have moved to another shared handle while the sprite was off; then the device resources are stale.
bool CMilGdiSpriteBitmap::HasValidDeviceBitmapObject(IMilRedirectedGDISurface **ppSurface)
{
    bool fValid = false;
    if (!m_pDeviceBitmap)
        return fValid;

    HRESULT hr = S_OK;
    IMilRedirectedGDISurfaceManager *pManager = m_pCompositionRef->m_pSurfaceManager;
    if (pManager)
        pManager->AddRef();

    if (!m_pSurface)
    {
        hr = pManager->GetRedirSurface(m_hSurface, &m_pSurface);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(4, s_rgIgnoredValid, 2, hr, 1758);
            goto Cleanup;
        }
    }

    if (!m_rgShared[0])
    {
        fValid = true;
        *ppSurface = m_pSurface;
        m_pSurface->AddRef();
    }
    else
    {
        REDIRECT_SURFACE_STYLE style = {};
        ULONG cbStyle = sizeof(style);
        hr = m_pSurface->GetInformation(RedirectGDISurfaceStyle, &cbStyle, &style);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(4, s_rgIgnoredValid, 2, hr, 1775);
        }
        else if (style.type == 3 && m_rgShared[0] == style.hShared && !ExternallyDeviceResourceReleased())
        {
            *ppSurface = m_pSurface;
            m_pSurface->AddRef();
            fValid = true;
        }
        else
        {
            static_cast<CDeviceDependentResource *>(this)->ReleaseDeviceResources();
            ClearSharedHandles();
            m_cShared = 0;
        }
    }

Cleanup:
    if (pManager)
        pManager->Release();
    return fValid;
}

void CMilGdiSpriteBitmap::ClearSharedHandles()
{
    for (UINT i = 0; i < m_cShared; i++)
    {
        m_rgShared[i] = 0;
        m_rgLuid[i].LowPart = 0;
        m_rgLuid[i].HighPart = 0;
    }
}

// 0x7FF4E14C960 CMilGdiSpriteBitmap::ExternallyDeviceResourceReleased
bool CMilGdiSpriteBitmap::ExternallyDeviceResourceReleased()
{
    return m_cShared != m_pDeviceBitmap->GetValidCount();
}
