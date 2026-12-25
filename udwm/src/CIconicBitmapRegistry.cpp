#include "CIconicBitmapRegistry.h"
#include "CBitmapSource.h"
#include "CDesktopManager.h"
#include "CWindowData.h"
#include "CWindowIconic.h"
#include "CWindowList.h"
#include "CWindowSnapshot.h"
#include "Globals.h"
#include "UdwmEtw.h"
#include "WPF.h"
#include <dwmapi.h>
#include <winternl.h>

// SystemBasicInformation (NtQuerySystemInformation class 0), 0x40 bytes; only the page size and count are read.
struct SYSTEM_BASIC_INFORMATION_UDWM
{
    ULONG Reserved;
    ULONG TimerResolution;
    ULONG PageSize;                 // +0x08
    ULONG NumberOfPhysicalPages;    // +0x0C
    BYTE Rest[0x30];
};
static_assert(sizeof(SYSTEM_BASIC_INFORMATION_UDWM) == 0x40, "SYSTEM_BASIC_INFORMATION");

// 0x7FF72FE47F0: E_INVALIDARG is an expected failure of the bitmap paths (apps send bad bitmaps).
static const LONG c_rgIgnoreInvalidArg[] = { E_INVALIDARG };
#define TRACE_ALLOWING_INVALIDARG(hr, line) \
    MilInstrumentationCheckHR(5, c_rgIgnoreInvalidArg, ARRAYSIZE(c_rgIgnoreInvalidArg), (hr), (line))

// How long an app has to answer a request (seconds of global time).
static const double c_requestTimeout = 10.0;

CWindowData *const CIconicBitmapRegistry::c_pLivePreview = (CWindowData *)(LONG_PTR)-1;

// PORT10: the process of the shown desktop's shell window; 0 without one.
static DWORD ShellProcessId()
{
    HWND hwndShell = CDesktopManager::s_pDesktopManagerInstance->m_pWindowList->m_hwndShell;
    DWORD dwProcessId = 0;
    if (!hwndShell || !GetWindowThreadProcessId(hwndShell, &dwProcessId))
        return 0;
    return dwProcessId;
}

// PORT10: the size of the plate an immersive window's logo is asked on, both ways: 10240's
// CImmersiveIconicBitmapRegistry::GetImmersiveIconContainerSize (udwm 0x1800708A0) for a thumbnail narrower than 320
// pixels, 30 scaled, plus 2. 10240 scales by the device scale factor and asks for 310 or 620 for its larger views;
// Windows 7's thumbnails are small, and the DPI scales here.
static int ImmersiveLogoContainerSize()
{
    DWORD dpi = CDesktopManager::s_pDesktopManagerInstance->m_dpiX;
    return MulDiv(30, dpi ? (int)dpi : 96, 96) + 2;
}

// The appends of the binary's inlined DynArray::Add (overflow check 0xB0, growth failure 0xBB).
template <typename T>
static HRESULT AppendChecked(DynArray<T> &array, const T &value)
{
    if (array.GetCount() + 1 < array.GetCount())
    {
        MilTrace(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 0xB0);
        return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    }
    HRESULT hr = array.Add(value);
    if (FAILED(hr))
        MilTrace(hr, 0xBB);
    return hr;
}

// 0x7FF72FB69E8 CIconicBitmapRegistry::CIconicBitmapRegistry
// The other fields rely on the zeroed allocation (CDesktopManager::Initialize).
CIconicBitmapRegistry::CIconicBitmapRegistry()
{
}

// 0x7FF72FC0730 CIconicBitmapRegistry::~CIconicBitmapRegistry
CIconicBitmapRegistry::~CIconicBitmapRegistry()
{
    if (m_pLivePreviewIconic)
        m_pLivePreviewIconic->Release();
}

// The deleting destructor frees through the process heap (it was allocated there).
void __cdecl CIconicBitmapRegistry::operator delete(void *pv)
{
    WPF::g_pProcessHeap->Free(pv);
}

// 0x7FF72FB6A40 CIconicBitmapRegistry::Init
// The budget: 8 bitmaps up to 1 GiB of RAM, then 4 more per 768 MiB (rounded down, plus a third).
HRESULT CIconicBitmapRegistry::Init()
{
    HRESULT hr = S_OK;
    SYSTEM_BASIC_INFORMATION_UDWM info;
    NTSTATUS status = NtQuerySystemInformation(SystemBasicInformation, &info, sizeof(info), nullptr);
    if (status < 0)
    {
        hr = status | 0x10000000;
        MilTrace(hr, 0x2C);
        return hr;
    }
    // BUG FIX (udwm.md §16.2): the original multiplies in 32 bits, which wraps at 4 GiB and gives machines with
    // more memory the smallest budget.
    unsigned __int64 cbRam = (unsigned __int64)info.NumberOfPhysicalPages * info.PageSize;
    if (cbRam <= 0x40000000)
        m_cMaxBitmaps = 8;
    else
        m_cMaxBitmaps = (UINT)(4 * (3 * cbRam + 0x40000000) / 0xC0000000) + 8;
    return hr;
}

// 0x7FF72FA2B50 CIconicBitmapRegistry::FindWindowDataIndex
UINT CIconicBitmapRegistry::FindWindowDataIndex(CWindowData *pWindowData)
{
    UINT i = 0;
    while (i < m_requests.GetCount() && m_requests[i].pWindowData != pWindowData)
        i++;
    return i;
}

// 0x7FF72FD6BF4 CIconicBitmapRegistry::CanAcceptBitmap
// A window that wants iconic bitmaps can have one when it already has one or a request, or within the budget
// (idle bitmaps do not count: they are evicted).
// PORT10: an immersive window wants one too while the shell can be asked for its logo (IsImmersiveIconic).
bool CIconicBitmapRegistry::CanAcceptBitmap(CWindowData *pWindowData)
{
    BYTE flags2 = pWindowData->m_flags2;
    return ((flags2 & WD2_HAS_ICONIC_BITMAP) || IsImmersiveIconic(pWindowData))
           && (pWindowData->m_pIconicBitmap || (flags2 & WD2_ICONIC_REQUEST_PENDING)
               || m_cInUse + m_cPending < m_cMaxBitmaps);
}

// PORT10: not in the original. 10240's immersive iconics (CImmersiveWindowIconic, CImmersiveIconicBitmapRegistry): the
// shell draws an immersive window's logo for its iconic representations, asked through the window it named
// (SetImmersiveNotifyWindow).
bool CIconicBitmapRegistry::IsImmersiveIconic(CWindowData *pWindowData) const
{
    return m_hwndImmersiveNotify && pWindowData->IsImmersiveWindow();
}

// PORT10: not in the original. 10240's CImmersiveIconicBitmapRegistry::SetNotifyWindow (udwm 0x180047BFC): a window of the
// shell's process; any other is ignored.
void CIconicBitmapRegistry::SetImmersiveNotifyWindow(HWND hwnd)
{
    DWORD dwShell = ShellProcessId();
    DWORD dwProcessId;
    if (dwShell && GetWindowThreadProcessId(hwnd, &dwProcessId) && dwProcessId == dwShell)
        m_hwndImmersiveNotify = hwnd;
}

// 0x7FF72FD6E1C CIconicBitmapRegistry::RegisterBitmapInUse
void CIconicBitmapRegistry::RegisterBitmapInUse(CWindowData *pWindowData, bool fInUse)
{
    if (fInUse)
    {
        m_cInUse++;
        m_idleBitmaps.Remove(pWindowData);
    }
    else
    {
        m_cInUse--;
        // BUG FIX (udwm.md §16.17): RegisterIconicRepresentation calls this when a bitmap representation loses its
        // bitmap (expired request, ClearBitmap, capability change), so the original lists a window without a
        // bitmap as idle. ClearBitmap never removes such an entry, so it outlives the window (a dangling pointer
        // that AcceptBitmap's eviction later uses) and blocks the eviction.
        if (pWindowData->m_pIconicBitmap)
            AppendChecked(m_idleBitmaps, pWindowData);
    }
}

// 0x7FF72FD6F00 CIconicBitmapRegistry::RegisterBitmapPending
void CIconicBitmapRegistry::RegisterBitmapPending(CWindowData *pWindowData, bool fPending)
{
    if (!pWindowData->m_pIconicBitmap)
    {
        if (fPending)
        {
            if (!(pWindowData->m_flags2 & WD2_ICONIC_REQUEST_PENDING))
                m_cPending++;
        }
        else if (pWindowData->m_flags2 & WD2_ICONIC_REQUEST_PENDING)
        {
            m_cPending--;
        }
    }
    pWindowData->m_flags2 &= ~WD2_ICONIC_REQUEST_PENDING;
    pWindowData->m_flags2 |= fPending ? WD2_ICONIC_REQUEST_PENDING : 0;
}

// 0x7FF72FA2AA0 CIconicBitmapRegistry::ClearBitmap
// The iconic representation goes back to having no bitmap.
void CIconicBitmapRegistry::ClearBitmap(CWindowData *pWindowData)
{
    CWindowIconic *pIconic;
    if (pWindowData == c_pLivePreview)
    {
        pIconic = m_pLivePreviewIconic;
        m_fLivePreviewBitmap = false;
    }
    else
    {
        if (!pWindowData->m_pIconicBitmap)
            return;
        m_idleBitmaps.Remove(pWindowData);
        ReleaseInterface(pWindowData->m_pIconicBitmap);
        pIconic = pWindowData->m_pIconic;
        EtwManageIconicThumbnail(2, pWindowData->m_hwnd);
    }
    if (pIconic)
        pIconic->SetBitmap(nullptr, false, true);
}

// 0x7FF72FA2AE0 CIconicBitmapRegistry::RequestBitmap
// fRequest queues a request (the message goes out unless one was already queued); otherwise cancels it.
HRESULT CIconicBitmapRegistry::RequestBitmap(CWindowData *pWindowData, bool fRequest)
{
    HRESULT hr = S_OK;
    bool fWasQueued = false;
    UINT index = FindWindowDataIndex(pWindowData);
    if (index < m_requests.GetCount())
    {
        fWasQueued = true;
        for (UINT i = index; i + 1 < m_requests.GetCount(); i++)
            m_requests[i] = m_requests[i + 1];
        m_requests.m_cCount--;
    }

    CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
    if (!fRequest)
    {
        if (fWasQueued)
        {
            if (pWindowData == c_pLivePreview)
                m_fLivePreviewRequested = false;
            else
                RegisterBitmapPending(pWindowData, false);
            pDesk->m_fIconicRequestsPending = m_requests.GetCount() != 0;
        }
        return hr;
    }

    Request request;
    request.expiry = CDesktopManager::GetGlobalTime() + c_requestTimeout;
    request.pWindowData = pWindowData;
    hr = AppendChecked(m_requests, request);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x118);
        return hr;
    }

    HWND hwnd;
    if (pWindowData == c_pLivePreview)
    {
        hwnd = m_pLivePreviewIconic->m_pSourceWindow->m_hwnd;
        m_fLivePreviewRequested = true;
        if (!fWasQueued)
            PostMessageW(hwnd, WM_DWMSENDICONICLIVEPREVIEWBITMAP, 0, 0);
    }
    else
    {
        hwnd = pWindowData->m_hwnd;
        RegisterBitmapPending(pWindowData, true);
        SIZE size;
        if (!fWasQueued && IsImmersiveIconic(pWindowData))
        {
            // PORT10: the shell is asked for an immersive window's logo (10240's CImmersiveIconicBitmapRegistry): the
            // window in wParam, the plate's size both ways in lParam. It answers with DwmpSetImmersiveIconic.
            int cxPlate = ImmersiveLogoContainerSize();
            PostMessageW(m_hwndImmersiveNotify, WM_DWMSENDICONICTHUMBNAIL, (WPARAM)hwnd, MAKELPARAM(cxPlate, cxPlate));
        }
        else if (!fWasQueued && DwmGetIdealIconicThumbnailSize(&size))
        {
            // PORT10: an application that is not DPI aware counts in pixels at 96 DPI, and its dwmapi accepts no larger
            // bitmap (19041 udwm 0x180044490, DwmGetIdealIconicThumbnailSize's first argument).
            if (pWindowData->m_dpi.dpiWindow == 96 && pDesk->m_dpiX)
            {
                size.cx = MulDiv(size.cx, 96, pDesk->m_dpiX);
                size.cy = MulDiv(size.cy, 96, pDesk->m_dpiX);
            }
            PostMessageW(hwnd, WM_DWMSENDICONICTHUMBNAIL, 0, MAKELPARAM(size.cy, size.cx));
        }
    }
    EtwManageIconicThumbnail(3, hwnd);

    if (!pDesk->m_fIconicRequestsPending)
    {
        pDesk->m_fIconicRequestsPending = true;
        hr = pDesk->PostStartAnimations();
        if (FAILED(hr))
            MilTrace(hr, 0x135);
    }
    return hr;
}

// 0x7FF72FD6C2C CIconicBitmapRegistry::RegisterIconicRepresentation
// Picks what the iconic representation shows: the bitmap if there is one, the spinner while one can still come
// (the request goes out now), else the icon.
HRESULT CIconicBitmapRegistry::RegisterIconicRepresentation(CWindowIconic *pIconic, IconicRepresentationType *pType)
{
    HRESULT hr = S_OK;
    CWindowData *pKey = pIconic->m_pSourceWindow;
    HWND hwnd = pKey->m_hwnd;
    bool fWasBitmap = pIconic->m_representationType == IconicRepresentationBitmap;
    bool fExpired, fHasBitmap, fRequested, fCanAccept;
    if (pIconic->m_fLivePreview)
    {
        if (m_pLivePreviewIconic && m_pLivePreviewIconic != pIconic)
            OnLivePreviewDismissed();
        if (!m_pLivePreviewIconic)
        {
            m_pLivePreviewIconic = pIconic;
            pIconic->AddRef();
        }
        fExpired = m_fLivePreviewExpired;
        fHasBitmap = m_fLivePreviewBitmap;
        fRequested = m_fLivePreviewRequested;
        fCanAccept = (pKey->m_flags2 & WD2_HAS_ICONIC_BITMAP) != 0;
        pKey = c_pLivePreview;
    }
    else
    {
        fCanAccept = CanAcceptBitmap(pKey);
        fExpired = (pKey->m_flags2 & WD2_ICONIC_REQUEST_EXPIRED) != 0;
        fHasBitmap = pKey->m_pIconicBitmap != nullptr;
        fRequested = (pKey->m_flags2 & WD2_ICONIC_REQUEST_PENDING) != 0;
    }

    IconicRepresentationType type;
    if (fHasBitmap)
        type = IconicRepresentationBitmap;
    else
        type = fCanAccept && !fExpired ? IconicRepresentationWaiting : IconicRepresentationIcon;
    *pType = type;

    if (type == IconicRepresentationWaiting && !fRequested)
    {
        hr = RequestBitmap(pKey, true);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x8B);
            return hr;
        }
    }
    bool fIsBitmap = *pType == IconicRepresentationBitmap;
    if (fWasBitmap != fIsBitmap && pKey != c_pLivePreview)
        RegisterBitmapInUse(pKey, fIsBitmap);
    EtwSelectIconicRepresentation(*pType == IconicRepresentationWaiting ? 5 : *pType == IconicRepresentationBitmap ? 6 : 4,
                                  hwnd);
    return hr;
}

// 0x7FF72FD6DEC CIconicBitmapRegistry::IconicRepresentationDestroyed
void CIconicBitmapRegistry::IconicRepresentationDestroyed(CWindowData *pWindowData)
{
    pWindowData->m_flags2 &= ~WD2_ICONIC_REQUEST_EXPIRED;
    RegisterBitmapPending(pWindowData, false);
    if (pWindowData->m_pIconicBitmap)
        RegisterBitmapInUse(pWindowData, false);
}

// 0x7FF72FA2A60 CIconicBitmapRegistry::WindowDestroyed
void CIconicBitmapRegistry::WindowDestroyed(CWindowData *pWindowData)
{
    pWindowData->m_flags2 &= ~(WD2_ICONIC_DISPLAYFRAME | WD2_ICONIC_REQUEST_PENDING | WD2_ICONIC_REQUEST_EXPIRED);
    RequestBitmap(pWindowData, false);
    ClearBitmap(pWindowData);
}

// 0x7FF72FA6BC4 CIconicBitmapRegistry::WindowCanHaveIconicBitmapChanged
// DWMWA_HAS_ICONIC_BITMAP changed: the window's (and, for the peek window, the live-preview) state starts over.
HRESULT CIconicBitmapRegistry::WindowCanHaveIconicBitmapChanged(CWindowData *pWindowData)
{
    HRESULT hr = S_OK;
    if (pWindowData->m_pIconic)
    {
        pWindowData->m_flags2 &= ~(WD2_ICONIC_DISPLAYFRAME | WD2_ICONIC_REQUEST_EXPIRED);
        ReleaseInterface(pWindowData->m_pIconicBitmap);
        HRESULT hrCancel = RequestBitmap(pWindowData, false);
        if (FAILED(hrCancel))
            MilTrace(hrCancel, 0x2BB);
        ClearBitmap(pWindowData);
        hr = pWindowData->m_pIconic->OnRepresentationTypeUpdated();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x2BD);
            return hr;
        }
    }
    if (m_pLivePreviewIconic && m_pLivePreviewIconic->m_pSourceWindow == pWindowData)
    {
        m_fLivePreviewExpired = false;
        m_fLivePreviewBitmap = false;
        m_fLivePreviewRequested = false;
        HRESULT hrCancel = RequestBitmap(c_pLivePreview, false);
        if (FAILED(hrCancel))
            MilTrace(hrCancel, 0x2C5);
        ClearBitmap(c_pLivePreview);
        hr = m_pLivePreviewIconic->OnRepresentationTypeUpdated();
        if (FAILED(hr))
            MilTrace(hr, 0x2C7);
    }
    return hr;
}

// 0x7FF72FD6F48 CIconicBitmapRegistry::AcceptBitmap
// Over budget, the oldest idle bitmap goes, if there is one (the original takes the first without a look). A first
// bitmap starts idle until its representation shows it.
void CIconicBitmapRegistry::AcceptBitmap(CWindowData *pWindowData, CBitmapSource *pBitmap)
{
    bool fFirst = pWindowData->m_pIconicBitmap == nullptr;
    pWindowData->m_flags2 &= ~WD2_ICONIC_REQUEST_EXPIRED;
    RequestBitmap(pWindowData, false);
    const UINT cIdle = m_idleBitmaps.GetCount();
    if (cIdle && cIdle + m_cInUse + m_cPending > m_cMaxBitmaps)
        ClearBitmap(m_idleBitmaps[0]);
    if (fFirst)
        AppendChecked(m_idleBitmaps, pWindowData);
    ReplaceInterface(pWindowData->m_pIconicBitmap, pBitmap);
    EtwManageIconicThumbnail(0, pWindowData->m_hwnd);
    if (pWindowData->m_pIconic)
    {
        pWindowData->m_pIconic->SetBitmap(pWindowData->m_pIconicBitmap,
                                          (pWindowData->m_flags2 & WD2_ICONIC_DISPLAYFRAME) != 0, true);
        if (fFirst)
            pWindowData->m_pIconic->OnRepresentationTypeUpdated();
    }
}

// Whether cbBits hold cx x cy pixels of 32 bits. The original multiplies the size in 32 bits, where it can wrap.
static bool HoldsPixels(unsigned __int64 cbBits, UINT cx, UINT cy)
{
    return cbBits / 4 >= (unsigned __int64)cx * cy;
}

// 0x7FF72FD70F4 CIconicBitmapRegistry::BitmapReceived
// DwmSetIconicThumbnail: the bitmap (PBGRA, cx x cy) from the window's process, scaled down to fit the ideal
// iconic thumbnail size. A window over budget drops it silently.
// PORT10: an immersive window's logo on its plate also comes from the shell's process (10240's
// CImmersiveIconicBitmapRegistry::BitmapReceived 0x1800704F4), and the plate's first pixel is the window's colour.
HRESULT CIconicBitmapRegistry::BitmapReceived(CWindowData *pWindowData, DWORD dwProcessId, UINT cx, UINT cy,
                                              void *pvBits, unsigned __int64 cbBits, DWORD flags)
{
    HRESULT hr = S_OK;
    bool fImmersive = IsImmersiveIconic(pWindowData);
    DWORD dwOwner;
    if (!((pWindowData->m_flags2 & WD2_HAS_ICONIC_BITMAP) || fImmersive) || !HoldsPixels(cbBits, cx, cy)
        || !GetWindowThreadProcessId(pWindowData->m_hwnd, &dwOwner)
        || (dwProcessId != dwOwner && !(fImmersive && dwProcessId == ShellProcessId())))
    {
        EtwManageIconicThumbnail(1, pWindowData->m_hwnd);
        hr = E_INVALIDARG;
        TRACE_ALLOWING_INVALIDARG(hr, 0x1B3);
        return hr;
    }
    if (!CanAcceptBitmap(pWindowData))
    {
        EtwManageIconicThumbnail(1, pWindowData->m_hwnd);
        return hr;
    }
    SIZE ideal;
    if (!DwmGetIdealIconicThumbnailSize(&ideal))
    {
        EtwManageIconicThumbnail(1, pWindowData->m_hwnd);
        hr = E_FAIL;
        TRACE_ALLOWING_INVALIDARG(hr, 0x1C3);
        return hr;
    }

    int width = (int)cx;
    int height = (int)cy;
    UINT cxDest = cx;
    UINT cyDest = cy;
    if (width <= ideal.cx || width * ideal.cy > height * ideal.cx)
    {
        if (height > ideal.cy && width * ideal.cy > height * ideal.cx)
        {
            cxDest = MulDiv(width, ideal.cy, height);
            cyDest = ideal.cy;
        }
    }
    else
    {
        cyDest = MulDiv(height, ideal.cx, width);
        cxDest = ideal.cx;
    }

    CBitmapSource *pBitmap = nullptr;
    hr = CBitmapSource::Create(cx, cy, cxDest, cyDest, pvBits, CDesktopManager::s_pDesktopManagerInstance->m_pChannel,
                               &pBitmap);
    if (FAILED(hr))
    {
        TRACE_ALLOWING_INVALIDARG(hr, 0x1D4);
    }
    else
    {
        if (fImmersive && cx && cy)
        {
            const BYTE *pb = static_cast<const BYTE *>(pvBits);
            pWindowData->m_crImmersiveIconic = RGB(pb[2], pb[1], pb[0]);
            pWindowData->m_flags4 |= WD4_IMMERSIVE_ICONIC_COLOR;
        }
        pWindowData->m_flags2 &= ~WD2_ICONIC_DISPLAYFRAME;
        pWindowData->m_flags2 |= (flags & DWM_SIT_DISPLAYFRAME) ? WD2_ICONIC_DISPLAYFRAME : 0;
        AcceptBitmap(pWindowData, pBitmap);
    }
    if (pBitmap)
        pBitmap->Release();
    return hr;
}

// 0x7FF72FD73F8 CIconicBitmapRegistry::LivePreviewBitmapReceived
// DwmSetIconicLivePreviewBitmap: taken unscaled, if it fits the window's restore rectangle and the window is the
// one Aero Peek shows.
HRESULT CIconicBitmapRegistry::LivePreviewBitmapReceived(CWindowData *pWindowData, DWORD dwProcessId, UINT cx,
                                                         UINT cy, const POINT *pptOffset, const void *pvBits,
                                                         unsigned __int64 cbBits, DWORD flags)
{
    HRESULT hr = S_OK;
    DWORD dwOwner;
    if (!(pWindowData->m_flags2 & WD2_HAS_ICONIC_BITMAP) || !HoldsPixels(cbBits, cx, cy)
        || !GetWindowThreadProcessId(pWindowData->m_hwnd, &dwOwner) || dwProcessId != dwOwner)
    {
        EtwManageIconicThumbnail(1, pWindowData->m_hwnd);
        hr = E_INVALIDARG;
        TRACE_ALLOWING_INVALIDARG(hr, 513);
        return hr;
    }

    CWindowData *pWindow = pWindowData->GetMDIOwner();
    if (!pWindow)
        pWindow = pWindowData;
    RECT rc;
    hr = pWindow->GetWindowRestoreRect(&rc, false);
    if (FAILED(hr))
    {
        TRACE_ALLOWING_INVALIDARG(hr, 0x20C);
        return hr;
    }
    UINT cxMax = rc.right - rc.left < 0 ? 0 : rc.right - rc.left;
    UINT cyMax = rc.bottom - rc.top < 0 ? 0 : rc.bottom - rc.top;
    if (pWindow->m_pSnapshot)
    {
        const RECT &rcSnapshot = pWindow->m_pSnapshot->m_pData->m_rcVisual;
        UINT cxSnapshot = rcSnapshot.right - rcSnapshot.left < 0 ? 0 : rcSnapshot.right - rcSnapshot.left;
        if (cxMax > cxSnapshot)
            cxSnapshot = cxMax;
        cxMax = cxSnapshot;
        UINT cySnapshot = rcSnapshot.bottom - rcSnapshot.top < 0 ? 0 : rcSnapshot.bottom - rcSnapshot.top;
        if (cyMax > cySnapshot)
            cySnapshot = cyMax;
        cyMax = cySnapshot;
    }
    if (cx > cxMax || cy > cyMax)
    {
        EtwManageIconicThumbnail(1, pWindowData->m_hwnd);
        hr = E_INVALIDARG;
        TRACE_ALLOWING_INVALIDARG(hr, 535);
        return hr;
    }

    if (!m_pLivePreviewIconic || m_pLivePreviewIconic->m_pSourceWindow != pWindowData)
    {
        EtwManageIconicThumbnail(1, pWindowData->m_hwnd);
        return hr;
    }

    CBitmapSource *pBitmap = nullptr;
    hr = CBitmapSource::Create(cx, cy, cx, cy, pvBits, CDesktopManager::s_pDesktopManagerInstance->m_pChannel,
                               &pBitmap);
    if (FAILED(hr))
    {
        TRACE_ALLOWING_INVALIDARG(hr, 0x223);
    }
    else
    {
        if (m_fLivePreviewRequested)
        {
            hr = RequestBitmap(c_pLivePreview, false);
            if (FAILED(hr))
                TRACE_ALLOWING_INVALIDARG(hr, 0x228);
        }
        bool fFirst = !m_fLivePreviewBitmap;
        m_fLivePreviewExpired = false;
        m_fLivePreviewBitmap = true;
        m_fLivePreviewRequested = false;
        m_ptLivePreviewOffset = *pptOffset;
        m_pLivePreviewIconic->SetBitmap(pBitmap, (flags & DWM_SIT_DISPLAYFRAME) != 0, true);
        if (fFirst)
            m_pLivePreviewIconic->OnRepresentationTypeUpdated();
        EtwManageIconicThumbnail(0, pWindowData->m_hwnd);
    }
    if (pBitmap)
        pBitmap->Release();
    return hr;
}

// 0x7FF72FBFC28 CIconicBitmapRegistry::OnLivePreviewDismissed
void CIconicBitmapRegistry::OnLivePreviewDismissed()
{
    if (m_fLivePreviewRequested)
        RequestBitmap(c_pLivePreview, false);
    m_fLivePreviewExpired = false;
    m_fLivePreviewBitmap = false;
    m_fLivePreviewRequested = false;
    ReleaseInterface(m_pLivePreviewIconic);
}

// 0x7FF72FC4AE4 CIconicBitmapRegistry::InvalidateBitmaps
// DwmInvalidateIconicBitmaps: a window with a bitmap asks again (or just drops it without a representation);
// the live preview asks again unless a request is out.
HRESULT CIconicBitmapRegistry::InvalidateBitmaps(CWindowData *pWindowData, DWORD dwProcessId)
{
    HRESULT hr = S_OK;
    DWORD dwOwner;
    if (!GetWindowThreadProcessId(pWindowData->m_hwnd, &dwOwner) || dwProcessId != dwOwner)
    {
        hr = E_INVALIDARG;
        TRACE_ALLOWING_INVALIDARG(hr, 602);
        return hr;
    }
    if (pWindowData->m_pIconicBitmap && CanAcceptBitmap(pWindowData))
    {
        pWindowData->m_flags2 &= ~(WD2_ICONIC_DISPLAYFRAME | WD2_ICONIC_REQUEST_EXPIRED);
        if (pWindowData->m_pIconic)
        {
            hr = RequestBitmap(pWindowData, true);
            if (FAILED(hr))
            {
                TRACE_ALLOWING_INVALIDARG(hr, 613);
                return hr;
            }
        }
        else
        {
            ClearBitmap(pWindowData);
        }
    }
    if (m_pLivePreviewIconic && m_pLivePreviewIconic->m_pSourceWindow == pWindowData && !m_fLivePreviewRequested)
    {
        m_fLivePreviewExpired = false;
        hr = RequestBitmap(c_pLivePreview, true);
        if (FAILED(hr))
            TRACE_ALLOWING_INVALIDARG(hr, 625);
    }
    return hr;
}

// 0x7FF72FD77FC CIconicBitmapRegistry::ProcessTick
// Expired requests (the queue is in expiry order): the window shows its icon from now on.
HRESULT CIconicBitmapRegistry::ProcessTick()
{
    HRESULT hr = S_OK;
    double now = CDesktopManager::GetGlobalTime();
    UINT cExpired = 0;
    while (cExpired < m_requests.GetCount() && m_requests[cExpired].expiry <= now)
    {
        CWindowData *pWindowData = m_requests[cExpired].pWindowData;
        CWindowIconic *pIconic;
        if (pWindowData == c_pLivePreview)
        {
            pIconic = m_pLivePreviewIconic;
            m_fLivePreviewExpired = true;
            m_fLivePreviewRequested = false;
        }
        else
        {
            RegisterBitmapPending(pWindowData, false);
            pWindowData->m_flags2 |= WD2_ICONIC_REQUEST_EXPIRED;
            pIconic = pWindowData->m_pIconic;
        }
        ClearBitmap(pWindowData);
        if (pIconic)
        {
            HRESULT hrUpdate = pIconic->OnRepresentationTypeUpdated();
            if (FAILED(hrUpdate))
                MilTrace(hrUpdate, 0x2F6);
        }
        cExpired++;
    }
    if (cExpired)
    {
        UINT cRemaining = m_requests.GetCount() - cExpired;
        if (cRemaining)
            memmove(m_requests.GetData(), m_requests.GetData() + cExpired, cRemaining * sizeof(Request));
        m_requests.m_cCount = cRemaining;
    }
    CDesktopManager::s_pDesktopManagerInstance->m_fIconicRequestsPending = m_requests.GetCount() != 0;
    return hr;
}
