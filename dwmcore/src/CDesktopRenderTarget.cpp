// docs/CDesktopRenderTarget.md

#include "CDesktopRenderTarget.h"
#include "CBitmap.h"
#include "CDesktopFullScreenRenderTarget.h"
#include "CDesktopHWNDRenderTarget.h"
#include "CDisplayManager.h"
#include "CDisplaySet.h"
#include "CDummyRenderTarget.h"
#include "CHwDisplayRenderTarget.h"
#include "CMediaControl.h"
#include "Instrumentation.h"
#include "MilMath.h"

// The expected failures of the statistics' instrumentation (0x7FF4E17F9D8).
static const HRESULT s_rgNoDeviceIgnore[] = { MILERR_NO_HARDWARE_DEVICE };

// 0x7FF4E189488: present the primary display even with nothing to show there. Nothing writes it (a debugging switch).
static int s_fForcePresentPrimary = 0;

// 0x7FF4E0FD4D0 CDesktopRenderTarget::CDesktopRenderTarget
CDesktopRenderTarget::CDesktopRenderTarget(MetaData *pEntries, UINT cEntries, const CDisplaySet *pDisplaySet)
    : CMetaRenderTarget(pEntries, cEntries, pDisplaySet),
      m_hwnd(nullptr),
      m_rcBounds(m_pDisplaySet->GetBounds()),
      m_dwFlags(0),
      m_state(0),
      m_rcPosition(0, 0, 0, 0)
{
}

// 0x7FF4E0FDE90 CDesktopRenderTarget::~CDesktopRenderTarget
// 0x7FF4E0FDE48 CDesktopFullScreenRenderTarget::`scalar deleting destructor' (folded)
CDesktopRenderTarget::~CDesktopRenderTarget()
{
    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (m_pEntries[i].pDisplayRT)
            m_pEntries[i].pDisplayRT->Release();
    }
}

// 0x7FF4E0B5928 CDesktopRenderTarget::HrFindInterface
HRESULT CDesktopRenderTarget::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid == IID_IMILRenderTargetHWND)
    {
        *ppv = static_cast<IMILRenderTargetHWND *>(this);
        return S_OK;
    }
    return CMetaRenderTarget::HrFindInterface(riid, ppv);
}

// 0x7FF4E0FBC1C CDesktopRenderTarget::Create
HRESULT CDesktopRenderTarget::Create(const GUID &guidKey, HWND hwnd, const CDisplaySet *pDisplaySet,
                                     MilWindowLayerType::Enum windowLayerType, DWORD dwFlags,
                                     IMILRenderTargetHWND **ppTarget)
{
    *ppTarget = nullptr;
    if (dwFlags & 0x10)
    {
        if (hwnd)
        {
            DoStackCapture(E_NOTIMPL, 88);
            return E_NOTIMPL;
        }
        if (windowLayerType != MilWindowLayerType::NotLayered)
        {
            DoStackCapture(E_INVALIDARG, 94);
            return E_INVALIDARG;
        }
    }

    UINT cDisplays = pDisplaySet->GetDisplayCount();
    if (!cDisplays)
    {
        DoStackCapture(MILERR_DISPLAYSTATEINVALID, 103);
        return MILERR_DISPLAYSTATEINVALID;
    }

    if (dwFlags & 0x10)
    {
        if (pDisplaySet->HasRemoteOrMirrorDisplay() || pDisplaySet->HasNonWddmDisplay() || !g_DisplayManager.m_pEnumeration)
        {
            DoStackCapture(MILERR_NO_HARDWARE_DEVICE, 117);
            return MILERR_NO_HARDWARE_DEVICE;
        }
    }
    else if (!g_DisplayManager.m_pEnumeration)
    {
        DoStackCapture(MILERR_NO_HARDWARE_DEVICE, 125);
        return MILERR_NO_HARDWARE_DEVICE;
    }

    CDesktopRenderTarget *pTarget = nullptr;
    if (dwFlags & 0x10)
    {
        void *pv = CDesktopFullScreenRenderTarget::operator new(sizeof(CDesktopFullScreenRenderTarget), cDisplays);
        if (pv)
            pTarget = new (pv) CDesktopFullScreenRenderTarget(cDisplays, pDisplaySet);
    }
    else
    {
        void *pv = CDesktopHWNDRenderTarget::operator new(sizeof(CDesktopHWNDRenderTarget), cDisplays);
        if (pv)
            pTarget = new (pv) CDesktopHWNDRenderTarget(cDisplays, pDisplaySet, windowLayerType);
    }
    if (!pTarget)
    {
        DoStackCapture(E_OUTOFMEMORY, 145);
        return E_OUTOFMEMORY;
    }

    pTarget->InternalAddRef();
    HRESULT hr = pTarget->Init(guidKey, hwnd, windowLayerType, dwFlags);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 151);
    }
    else
    {
        hr = pTarget->InternalQueryInterface(IID_IMILRenderTargetHWND, reinterpret_cast<void **>(ppTarget));
        if (FAILED(hr))
            DoStackCapture(hr, 154);
    }
    pTarget->InternalRelease();
    return hr;
}

// Swaps a rectangle's right and bottom (0x7FF4E160050).
static void SwapRightAndBottom(CMILSurfaceRect *prc)
{
    LONG right = prc->right;
    prc->right = prc->bottom;
    prc->bottom = right;
}

// 0x7FF4E0FBFEC CDesktopRenderTarget::Init
// Flag 0x800 (a non-prerotated output): one display, and a rotation of 90 or 270 degrees means rotated buffers (0x10000000).
HRESULT CDesktopRenderTarget::Init(const GUID &guidKey, HWND hwnd, MilWindowLayerType::Enum windowLayerType, DWORD dwFlags)
{
    m_hwnd = hwnd;
    m_dwFlags = dwFlags;
    if (dwFlags & 0x800)
    {
        DEVMODEW devMode;
        memset(&devMode, 0, sizeof(devMode));
        devMode.dmSize = sizeof(devMode);
        if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &devMode) && (devMode.dmFields & DM_DISPLAYORIENTATION))
        {
            if (m_cEntries != 1 || !devMode.dmDisplayOrientation)
            {
                DoStackCapture(MILERR_DISPLAYSTATEINVALID, 295);
                return MILERR_DISPLAYSTATEINVALID;
            }
            if (devMode.dmDisplayOrientation == DMDO_90 || devMode.dmDisplayOrientation == DMDO_270)
                dwFlags |= 0x10000000;
        }
    }

    if (dwFlags & 0x10000000)
        SwapRightAndBottom(&m_rcBounds);

    bool fDisplayRects = (dwFlags & 0x10) || !(dwFlags & 0x1000) || m_pDisplaySet->GetDisplayCount() > 1;
    UINT uCommonIndex = 0xFFFFFFFF;
    m_fSingleDevice = m_cEntries != 0;

    HRESULT hr;
    for (UINT i = 0; i < m_cEntries; i++)
    {
        MetaData &entry = m_pEntries[i];
        const CDisplay *pDisplay = m_pDisplaySet->Display(i);
        entry.rcDisplay = fDisplayRects ? pDisplay->GetDisplayRect() : CMILSurfaceRect::sc_rcInfinite;
        if (dwFlags & 0x10000000)
            SwapRightAndBottom(&entry.rcDisplay);

        hr = CHwDisplayRenderTarget::Create(guidKey, m_hwnd, windowLayerType, pDisplay, dwFlags, &entry.pDisplayRT);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 392);
            return hr;
        }

        CHwDisplayRenderTarget *pTarget = entry.pDisplayRT;
        if (pTarget)
        {
            entry.pInternalRT = pTarget;
            entry.pHwndInternal = pTarget;
            UINT uIndex = pTarget->GetRealizationCacheIndex();
            if (uIndex == 0xFFFFFFFF)
                m_fSingleDevice = false;
            else if (uCommonIndex == 0xFFFFFFFF)
                uCommonIndex = uIndex;
            else if (uCommonIndex != uIndex)
                m_fSingleDevice = false;
        }
        entry.pInternalRT->AddRef();
    }

    hr = EditMetaData();
    if (FAILED(hr))
        DoStackCapture(hr, 424);
    return hr;
}

// 0x7FF4E0B67BC CDesktopRenderTarget::GetBounds
void CDesktopRenderTarget::GetBounds(MilRectF *prcBounds)
{
    prcBounds->left = static_cast<float>(m_rcBounds.left);
    prcBounds->top = static_cast<float>(m_rcBounds.top);
    prcBounds->right = static_cast<float>(m_rcBounds.right);
    prcBounds->bottom = static_cast<float>(m_rcBounds.bottom);
}

// 0x7FF4E0EDA60 CDesktopRenderTarget::CreateRenderTargetBitmap
// With no display enabled, the dummy target.
HRESULT CDesktopRenderTarget::CreateRenderTargetBitmap(UINT uWidth, UINT uHeight, IntermediateRTUsage usage, DWORD dwFlags,
                                                       DXGI_FORMAT *pFormat, bool fAlpha, ColorSpace colorSpace,
                                                       void **ppSharedHandle, IMILRenderTargetBitmap **ppBitmap)
{
    if (uWidth > 0x1000000 || uHeight > 0x1000000)
    {
        DoStackCapture(E_INVALIDARG, 1244);
        return E_INVALIDARG;
    }
    UINT uFirst;
    if (!FindFirstEnabled(&uFirst))
    {
        *ppBitmap = g_DummyRenderTarget.AsBitmap();
        return S_OK;
    }
    return CMetaRenderTarget::CreateRenderTargetBitmap(uWidth, uHeight, usage, dwFlags, pFormat, fAlpha, colorSpace,
                                                       ppSharedHandle, ppBitmap);
}

// 0x7FF4E0C25D0 CDesktopRenderTarget::Present
// A rectangle must be the target's whole one, unless flag 8 asks for partial presents. Each display presents what it
// shows of it; a lost display ends the round (and the invalid rectangles stay).
HRESULT CDesktopRenderTarget::Present(const RECT *prc)
{
    HRESULT hr = S_OK;
    RECT rcPresent = m_rcBounds;
    bool fPresent = true;

    if (!(m_dwFlags & 8))
    {
        if (prc && memcmp(prc, &rcPresent, sizeof(RECT)) != 0)
        {
            hr = E_INVALIDARG;
            DoStackCapture(hr, 690);
            fPresent = false;
        }
    }
    else if (prc && !IntersectRect(&rcPresent, prc, &rcPresent))
    {
        fPresent = false;
    }

    if (fPresent)
    {
        for (UINT i = 0; i < m_cEntries; i++)
        {
            MetaData &entry = m_pEntries[i];
            if (!entry.fEnable)
                continue;
            bool fForce = s_fForcePresentPrimary && entry.pHwndInternal->IsPrimary();
            RECT rcDisplay = entry.rcVirtualBounds;
            if (IntersectRect(&rcDisplay, &rcPresent, &rcDisplay) || fForce)
            {
                OffsetRect(&rcDisplay, -entry.ptOrigin.x, -entry.ptOrigin.y);
                POINT ptOffset = { rcDisplay.left, rcDisplay.top };
                HRESULT hrPresent = entry.pHwndInternal->Present(&rcDisplay, &ptOffset, fForce);
                if (FAILED(hrPresent))
                {
                    hr = hrPresent;
                    if (hrPresent == MILERR_DISPLAYSTATEINVALID || hrPresent == MILERR_NO_HARDWARE_DEVICE)
                    {
                        m_state = c_stateDesktopDisplayLost;
                        break;
                    }
                }
                else if (hrPresent == DXGI_STATUS_OCCLUDED && SUCCEEDED(hr))
                {
                    hr = DXGI_STATUS_OCCLUDED;
                }
            }
        }
    }

    if (g_pMediaControl)
        g_pMediaControl->UpdatePerFrameCounters();
    if (m_state != c_stateDesktopDisplayLost)
    {
        for (UINT i = 0; i < m_cEntries; i++)
        {
            if (m_pEntries[i].fEnable)
                m_pEntries[i].pHwndInternal->ClearInvalidatedRects();
        }
    }
    return hr;
}

// 0x7FF4E0C2750 CDesktopRenderTarget::Invalidate
// NULL: the whole target. Each display gets its part, in its coordinates; an empty part means "nothing to show".
HRESULT CDesktopRenderTarget::Invalidate(const MilRectF *prc)
{
    CMILSurfaceRect rcInvalid;
    if (prc)
    {
        if (!IntersectAliasedBoundsRectFWithSurfaceRect(*prc, m_rcBounds, &rcInvalid))
            return S_OK;
    }
    else
    {
        rcInvalid = m_rcBounds;
    }

    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_cEntries; i++)
    {
        const MetaData &entry = m_pEntries[i];
        if (!entry.fEnable)
            continue;
        CMILSurfaceRect rc = entry.rcVirtualBounds;
        if (rcInvalid.left > rc.left)
            rc.left = rcInvalid.left;
        if (rcInvalid.top > rc.top)
            rc.top = rcInvalid.top;
        if (rcInvalid.right < rc.right)
            rc.right = rcInvalid.right;
        if (rcInvalid.bottom < rc.bottom)
            rc.bottom = rcInvalid.bottom;
        if (rc.right <= rc.left || rc.bottom <= rc.top)
        {
            rc = CMILSurfaceRect(0, 0, 0, 0);
        }
        else
        {
            rc.left -= entry.ptOrigin.x;
            rc.top -= entry.ptOrigin.y;
            rc.right -= entry.ptOrigin.x;
            rc.bottom -= entry.ptOrigin.y;
        }
        hr = entry.pHwndInternal->InvalidateRect(&rc);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1033);
            break;
        }
    }
    return hr;
}

// 0x7FF4E0C1A38 CDesktopRenderTarget::WaitForVBlank
// The first enabled display decides, but the wait is on entry 0's target.
HRESULT CDesktopRenderTarget::WaitForVBlank()
{
    UINT uFirst;
    if (!FindFirstEnabled(&uFirst))
        return MILERR_NO_HARDWARE_DEVICE;
    return m_pEntries[0].pHwndInternal->WaitForVBlank();
}

// 0x7FF4E0C3318 CDesktopRenderTarget::AdvanceFrame
void CDesktopRenderTarget::AdvanceFrame(UINT uFrame)
{
    for (UINT i = 0; i < m_cEntries; i++)
        m_pEntries[i].pHwndInternal->AdvanceFrame(uFrame);
}

// 0x7FF4E0C3380 CDesktopRenderTarget::GetLastPresentCount
HRESULT CDesktopRenderTarget::GetLastPresentCount(UINT *pcDisplays, UINT *pPresentCounts)
{
    HRESULT hr = S_OK;
    UINT cDone = 0;
    for (UINT i = 0; i < m_cEntries && cDone < *pcDisplays; i++)
    {
        if (m_pEntries[i].fEnable)
        {
            HRESULT hrCount = m_pEntries[i].pHwndInternal->GetLastPresentCount(&pPresentCounts[cDone]);
            if (FAILED(hrCount))
                MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgNoDeviceIgnore,
                                          ARRAYSIZE(s_rgNoDeviceIgnore), hrCount, 1580);
            if (SUCCEEDED(hr) && FAILED(hrCount))
                hr = hrCount;
            cDone++;
        }
    }
    *pcDisplays = cDone;
    return hr;
}

// 0x7FF4E0B3F04 CDesktopRenderTarget::GetPresentStatistics
HRESULT CDesktopRenderTarget::GetPresentStatistics(UINT *pcDisplays, DXGI_FRAME_STATISTICS *pStats)
{
    HRESULT hr = S_OK;
    UINT cDone = 0;
    for (UINT i = 0; i < m_cEntries && cDone < *pcDisplays; i++)
    {
        if (m_pEntries[i].fEnable)
        {
            HRESULT hrStats = m_pEntries[i].pHwndInternal->GetPresentStatistics(&pStats[cDone]);
            if (FAILED(hrStats))
                MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgNoDeviceIgnore,
                                          ARRAYSIZE(s_rgNoDeviceIgnore), hrStats, 1540);
            if (SUCCEEDED(hr) && FAILED(hrStats))
                hr = hrStats;
            cDone++;
        }
    }
    *pcDisplays = cDone;
    return hr;
}

// 0x7FF4E16007C CDesktopRenderTarget::GetNumberOfDisplays
HRESULT CDesktopRenderTarget::GetNumberOfDisplays(UINT *pcDisplays)
{
    *pcDisplays = m_cEntries;
    return S_OK;
}

// 0x7FF4E0F71F4 CDesktopRenderTarget::DestroyReleasedVideoMemoryResources
void CDesktopRenderTarget::DestroyReleasedVideoMemoryResources()
{
    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (m_pEntries[i].fEnable && m_pEntries[i].pDisplayRT)
            m_pEntries[i].pDisplayRT->DestroyReleasedVideoMemoryResources();
    }
}

// 0x7FF4E11715C CDesktopRenderTarget::TryReleaseNonResidentVideoMemoryResources
void CDesktopRenderTarget::TryReleaseNonResidentVideoMemoryResources()
{
    for (UINT i = 0; i < m_cEntries; i++)
    {
        if (m_pEntries[i].fEnable && m_pEntries[i].pDisplayRT)
            m_pEntries[i].pDisplayRT->TryReleaseNonResidentVideoMemoryResources();
    }
}

// 0x7FF4E116500 CDesktopRenderTarget::KeepOnlyFullValidRealizations
bool CDesktopRenderTarget::KeepOnlyFullValidRealizations(CBitmap *pBitmap)
{
    if (!m_fSingleDevice)
        return false;
    return m_pEntries[0].pDisplayRT->KeepOnlyFullValidRealizations(pBitmap);
}

// 0x7FF4E10F5CC CDesktopRenderTarget::GetBitmapSharedHandle
// A handle on the adapter's device for the bitmap, tied to a display when a monitor is given.
HRESULT CDesktopRenderTarget::GetBitmapSharedHandle(IMILBitmap *pBitmap, LUID luidAdapter, UINT uIndex, HMONITOR hMonitor,
                                                    HMONITOR *phMonitorFailed, const MilRectU &rc, bool fReuse,
                                                    DXGI_FORMAT *pFormat, void **phShared)
{
    DisplayId id = DisplayId::None;
    IDWMCBitmapThis *pThis = nullptr;
    CBitmap *pCBitmap = nullptr;
    HRESULT hr = pBitmap->QueryInterface(IID_IDWMCBitmapThis, reinterpret_cast<void **>(&pThis));
    if (SUCCEEDED(hr) && pThis)
    {
        hr = pThis->GetDWMCBitmapNoRef(&pCBitmap);
        if (FAILED(hr))
            DoStackCapture(hr, 481);
    }
    if (pThis)
        pThis->Release();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1364);
        hr = E_INVALIDARG;
        DoStackCapture(hr, 1368);
        DoStackCapture(hr, 1412);
        return hr;
    }

    UINT uDisplay;
    if (hMonitor)
    {
        hr = m_pDisplaySet->GetDisplayIndexFromMonitor(hMonitor, &uDisplay);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1377);
            *phMonitorFailed = hMonitor;
            DoStackCapture(hr, 1412);
            return hr;
        }
        *phMonitorFailed = nullptr;
        id.m_value = m_pDisplaySet->Display(uDisplay)->GetIndex();
    }

    hr = m_pDisplaySet->GetDisplayIndexFromAdapterLUID(luidAdapter, &uDisplay);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1394);
    }
    else if (uDisplay >= m_cEntries)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 1398);
    }
    else
    {
        hr = m_pEntries[uDisplay].pHwndInternal->GetBitmapSharedHandleInternal(
            pCBitmap, uIndex, id, static_cast<const TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> &>(rc), fReuse, pFormat,
            phShared);
        if (FAILED(hr))
            DoStackCapture(hr, 1409);
    }
    if (FAILED(hr))
        DoStackCapture(hr, 1412);
    return hr;
}

// Defined inline in the header:
// 0x7FF4E0EADB8 CDesktopRenderTarget::Begin3D
// 0x7FF4E160064 CDesktopRenderTarget::HasPremultipliedAlpha
// 0x7FF4E16017C CDesktopRenderTarget::GetNumQueuedPresents
