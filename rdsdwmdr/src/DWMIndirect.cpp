// One remote surface (DWMIndirect.h).

#include "DWMIndirect.h"

#include "Globals.h"
#include "RdsDWMDirectUpdateProcessor.h"
#include "platform/Remote.h"

#include <string.h>

// 0x1800022A4 DWMIndirect::DWMIndirect
// The original also reads its session id, for a trace, and the counter's frequency, for a timestamp only its start of
// frame takes (and does not send).
DWMIndirect::DWMIndirect()
    : m_cRef(0), m_hSection(nullptr), m_hdcDisplay(nullptr), m_hdcMem(nullptr), m_hbmSurface(nullptr),
      m_pvBits(nullptr), m_cx(0), m_cy(0), m_hSyncThread(nullptr), m_hSyncEvent(nullptr), m_fStopSync(FALSE),
      m_cPresents(0), m_cSyncs(0), m_cSyncsAtLastPresent(0), m_iDebugPen(0), m_bDebugHatch(0), m_hrgnFull(nullptr),
      m_msFrameInterval(31), m_pProcessor(nullptr), m_fWholeSurface(false)
{
    QueryPerformanceCounter(&m_qpcLastSync);
    InitializeCriticalSection(&m_csSync);
    InitializeCriticalSection(&m_csOutput);
    ZeroMemory(m_rghpenDebug, sizeof(m_rghpenDebug));
    m_szDevice[0] = 0;
}

// 0x180002080 DWMIndirect::~DWMIndirect
// BUG FIX: the original deletes the surface's bitmap while its memory DC still holds it, which fails, and deletes the
// DC afterwards, so every surface leaked its DIB section. The DC goes first here.
DWMIndirect::~DWMIndirect()
{
    m_fStopSync = TRUE;
    if (m_hSyncThread)
    {
        WaitForSingleObject(m_hSyncThread, INFINITE);
        CloseHandle(m_hSyncThread);
    }
    for (HPEN hpen : m_rghpenDebug)
    {
        if (hpen)
            DeleteObject(hpen);
    }
    if (m_hdcMem)
        DeleteDC(m_hdcMem);
    if (m_hbmSurface)
        DeleteObject(m_hbmSurface);
    if (m_hrgnFull)
        DeleteObject(m_hrgnFull);
    if (m_hSection)
        CloseHandle(m_hSection);
    if (m_hdcDisplay)
        DeleteDC(m_hdcDisplay);
    DeleteCriticalSection(&m_csSync);
    DeleteCriticalSection(&m_csOutput);
    if (m_hSyncEvent)
        CloseHandle(m_hSyncEvent);
    if (m_pProcessor)
        m_pProcessor->Release();
}

// 0x180001D90 DwmIndirectCreate
// The section is rdsdwmdr's from the call on, whatever the result. The original closes it only once Init has stored
// it (so a failed display DC leaked it), and also fails a null ppIndirect before anything else.
HRESULT DWMIndirect::Create(const DWMIndirectCreateContext &context, IDWMRemotingIndirect **ppIndirect)
{
    if (!ppIndirect)
    {
        if (context.hSection)
            CloseHandle(context.hSection);
        return E_INVALIDARG;
    }
    *ppIndirect = nullptr;

    DWMIndirect *pIndirect = new DWMIndirect;
    if (!pIndirect)
    {
        if (context.hSection)
            CloseHandle(context.hSection);
        return E_OUTOFMEMORY;
    }
    pIndirect->AddRef();
    HRESULT hr = pIndirect->Init(context);
    if (FAILED(hr))
    {
        pIndirect->Release();
        return hr;
    }
    *ppIndirect = pIndirect;
    return S_OK;
}

// 0x1800024B0 DWMIndirect::Init
// The update processor is optional, as in the original, where failing to get it is only traced: without it the
// surface is copied with no frame escapes around it. Here it is only asked for where the build has the escapes.
HRESULT DWMIndirect::Init(const DWMIndirectCreateContext &context)
{
    m_hSection = context.hSection;

    if (Platform::HasFrameEscapes())
        RdsDWMDirectUpdateProcessor::Acquire(&m_pProcessor);

    // StringCchCopyW into 32 characters: a longer name is cut.
    size_t cch = wcslen(context.pszDevice);
    if (cch >= ARRAYSIZE(m_szDevice))
        cch = ARRAYSIZE(m_szDevice) - 1;
    memcpy(m_szDevice, context.pszDevice, cch * sizeof(WCHAR));
    m_szDevice[cch] = 0;

    m_hdcDisplay = Platform::CreateRemoteDisplayDC(context.pszDevice);
    if (!m_hdcDisplay)
        return E_FAIL;
    m_hdcMem = CreateCompatibleDC(nullptr);
    if (!m_hdcMem)
        return E_FAIL;

    m_cy = context.cy;
    m_cx = context.cx;
    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
    bmi.bmiHeader.biWidth = m_cx;
    bmi.bmiHeader.biHeight = m_cy;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    m_hbmSurface = CreateDIBSection(m_hdcMem, &bmi, DIB_RGB_COLORS, &m_pvBits, m_hSection, 0);
    if (!m_hbmSurface)
        return E_FAIL;
    SelectObject(m_hdcMem, m_hbmSurface);

    m_rghpenDebug[0] = CreatePen(PS_SOLID, 2, RGB(255, 0, 0));
    m_rghpenDebug[1] = CreatePen(PS_SOLID, 2, RGB(0, 255, 0));
    m_rghpenDebug[2] = CreatePen(PS_SOLID, 2, RGB(0, 0, 255));

    m_hrgnFull = CreateRectRgn(0, 0, m_cx, m_cy < 0 ? -m_cy : m_cy);
    if (!m_hrgnFull)
        return E_OUTOFMEMORY;

    // Missing values keep their defaults: 31 ms, and the flags DwmIndirectSetDebugFlag set.
    ReadRegistryUINT(L"DWMFRAMEINTERVAL", &m_msFrameInterval);
    ReadRegistryUINT(L"DwmDirectRenderingFlags", &g_uiDwmDirectRenderingFlags);

    m_hSyncEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!m_hSyncEvent)
        return E_FAIL;
    m_hSyncThread = CreateThread(nullptr, 0, SyncThread, this, 0, nullptr);
    if (!m_hSyncThread)
    {
        CloseHandle(m_hSyncEvent);
        m_hSyncEvent = nullptr;
        return E_FAIL;
    }

    Platform::NotifyRemotingOutputCreated();
    return S_OK;
}

// 0x180001110 DWMIndirect::NonDelegatingQueryInterface
// IDWMRemotingIndirectEx, which the original hands out when it has an update processor, is RemoteApp's: not yet.
HRESULT DWMIndirect::QueryInterface(REFIID riid, void **ppv)
{
    if (riid == IID_IUnknown || riid == __uuidof(IDWMRemotingIndirect))
    {
        *ppv = static_cast<IDWMRemotingIndirect *>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

// 0x180003BB0 CTSUnknown::NonDelegatingAddRef
ULONG DWMIndirect::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 0x180003C10 CTSUnknown::NonDelegatingRelease
ULONG DWMIndirect::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
        delete this;
    return cRef;
}

// 0x180003140 DWMIndirect::UpdateSurface -> 0x180002B5C UpdateMonitorSurface
// The frame: start of frame, the moves, the dirty region (the whole surface when the start found a reconnected
// session), end of frame. The region's box is copied one pixel wider and taller than GetRgnBox's exclusive edges; the
// clip (the region itself) cuts it off. The original also returns early, with no statistics, for an empty frame that
// HiDef RemoteApp updates carried, and computes a timestamp the escapes do not send.
// OpenDWM (Windows 7, Platform::ShowsComposedDesktop): nothing is copied while the display shows another desktop, and
// the first update after it shows ours again copies the whole surface, as a reconnection does.
HRESULT DWMIndirect::UpdateSurface(HRGN hrgnDirty, const DWMIndirectMoveMetaData *pMoves, UINT cMoves)
{
    EnterCriticalSection(&m_csOutput);
    BOOL fReconnect = FALSE;
    if (m_pProcessor)
    {
        m_pProcessor->SetUpdateContext(m_hdcMem, m_hdcDisplay);
        m_pProcessor->SendMonitorStartOfFrame(&fReconnect);
    }

    if (!Platform::ShowsComposedDesktop())
    {
        m_fWholeSurface = true;
        cMoves = 0;
        hrgnDirty = nullptr;
    }
    else if (m_fWholeSurface)
    {
        m_fWholeSurface = false;
        fReconnect = TRUE;
    }

    for (UINT i = 0; i < cMoves; ++i)
        CopyInTarget(pMoves[i]);

    if (fReconnect)
        hrgnDirty = m_hrgnFull;
    if (hrgnDirty)
        CopyRegion(hrgnDirty);

    if (m_pProcessor)
    {
        m_pProcessor->SendMonitorEndOfFrame();
        m_pProcessor->SetUpdateContext(nullptr, nullptr);
    }
    UpdatePresentStats();
    LeaveCriticalSection(&m_csOutput);
    return S_OK;
}

// Part of 0x180002B5C UpdateMonitorSurface: the surface's region into the display, clipped to it.
void DWMIndirect::CopyRegion(HRGN hrgn)
{
    SelectClipRgn(m_hdcDisplay, hrgn);
    RECT rc = {};
    GetRgnBox(hrgn, &rc);
    BitBlt(m_hdcDisplay, rc.left, rc.top, rc.right - rc.left + 1, rc.bottom - rc.top + 1, m_hdcMem, rc.left, rc.top,
           SRCCOPY);
    if (g_uiDwmDirectRenderingFlags & c_uiDebugRectangles)
        DrawDebugRegion(hrgn);
    SelectClipRgn(m_hdcDisplay, m_hrgnFull);
}

// OpenDWM (Windows 7, Platform::ShowsComposedDesktop): once the display shows our desktop again (a UAC prompt ended,
// the session reconnected), the whole surface, which holds the composed desktop as it is now. dwmcore's next update
// would do it, but a desktop that has not changed meanwhile sends none, and the other desktop's last picture would
// stay. Always true on later builds: nothing happens there.
void DWMIndirect::CheckShownDesktop()
{
    bool fShown = Platform::ShowsComposedDesktop();
    EnterCriticalSection(&m_csOutput);
    if (!fShown)
    {
        m_fWholeSurface = true;
    }
    else if (m_fWholeSurface)
    {
        m_fWholeSurface = false;
        CopyRegion(m_hrgnFull);
    }
    LeaveCriticalSection(&m_csOutput);
}

// Part of 0x180002B5C UpdateMonitorSurface: each rectangle of the region outlined in the next pen, hatched
// alternately vertically and horizontally.
void DWMIndirect::DrawDebugRegion(HRGN hrgn)
{
    DWORD cb = GetRegionData(hrgn, 0, nullptr);
    RGNDATA *pData = static_cast<RGNDATA *>(operator new(cb));
    if (!pData)
        return;
    GetRegionData(hrgn, cb, pData);
    const RECT *prc = reinterpret_cast<const RECT *>(pData->Buffer);
    for (DWORD i = 0; i < pData->rdh.nCount; ++i)
    {
        BYTE bHatch = m_bDebugHatch;
        m_iDebugPen = (m_iDebugPen + 1) % 3;
        DrawRectangleToDC(m_hdcDisplay, prc[i], m_rghpenDebug[m_iDebugPen], bHatch);
        m_bDebugHatch = static_cast<BYTE>((m_bDebugHatch + 1) % 2);
    }
    operator delete(pData);
}

// 0x180003524 DWMIndirect::CopyInTarget
// A move is a blit inside the display DC, clipped to the move's region; the debug outline is the destination, in the
// current pen, hatched both ways.
void DWMIndirect::CopyInTarget(const DWMIndirectMoveMetaData &move)
{
    const RECT &rc = move.rcSource;
    SelectClipRgn(m_hdcDisplay, move.hrgnClip);
    BitBlt(m_hdcDisplay, move.ptDelta.x + rc.left, rc.top + move.ptDelta.y, rc.right - rc.left, rc.bottom - rc.top,
           m_hdcDisplay, rc.left, rc.top, SRCCOPY);
    if (g_uiDwmDirectRenderingFlags & c_uiDebugRectangles)
    {
        RECT rcDest = {rc.left + move.ptDelta.x, rc.top + move.ptDelta.y, rc.right + move.ptDelta.x,
                       rc.bottom + move.ptDelta.y};
        DrawRectangleToDC(m_hdcDisplay, rcDest, m_rghpenDebug[m_iDebugPen], 2);
    }
    SelectClipRgn(m_hdcDisplay, nullptr);
}

// 0x1800039E4 DWMIndirect::UpdatePresentStats
void DWMIndirect::UpdatePresentStats()
{
    ++m_cPresents;
    EnterCriticalSection(&m_csSync);
    m_cSyncsAtLastPresent = m_cSyncs;
    LeaveCriticalSection(&m_csSync);
}

// 0x180003700 DWMIndirect::SyncThread
// rdsdwmdr's vblank: a tick every frame interval (less a millisecond for the work around Sleep). OpenDWM: each tick
// first checks the desktop the display shows (CheckShownDesktop), before the tick is signalled.
DWORD WINAPI DWMIndirect::SyncThread(void *pv)
{
    DWMIndirect *pThis = static_cast<DWMIndirect *>(pv);
    DWORD msSleep = pThis->m_msFrameInterval ? pThis->m_msFrameInterval - 1 : 0;
    while (!pThis->m_fStopSync)
    {
        Sleep(msSleep);
        pThis->CheckShownDesktop();
        EnterCriticalSection(&pThis->m_csSync);
        ++pThis->m_cSyncs;
        QueryPerformanceCounter(&pThis->m_qpcLastSync);
        SetEvent(pThis->m_hSyncEvent);
        LeaveCriticalSection(&pThis->m_csSync);
    }
    return 0;
}

// 0x180003790 DWMIndirect::GetLastUpdateCount
HRESULT DWMIndirect::GetLastUpdateCount(UINT *pcUpdates)
{
    *pcUpdates = m_cPresents;
    return S_OK;
}

// 0x1800037B0 DWMIndirect::GetUpdateStatistics
HRESULT DWMIndirect::GetUpdateStatistics(DWMIndirectUpdateStatistics *pStatistics)
{
    if (pStatistics)
    {
        pStatistics->PresentCount = m_cPresents;
        pStatistics->PresentRefreshCount = m_cSyncsAtLastPresent;
        EnterCriticalSection(&m_csSync);
        pStatistics->SyncRefreshCount = m_cSyncs;
        pStatistics->SyncQPCTime = m_qpcLastSync;
        LeaveCriticalSection(&m_csSync);
    }
    return S_OK;
}

// 0x1800038D0 DWMIndirect::WaitForUpdateSync
HRESULT DWMIndirect::WaitForUpdateSync()
{
    ResetEvent(m_hSyncEvent);
    WaitForSingleObject(m_hSyncEvent, INFINITE);
    return S_OK;
}

// 0x180003250 DWMIndirect::UpdateSurfaceEx
// RemoteApp's window surfaces (../docs/rdp-plan.md D2): not yet.
HRESULT DWMIndirect::UpdateSurfaceEx(const void *pMetaData, UINT cMetaData)
{
    UNREFERENCED_PARAMETER(pMetaData);
    UNREFERENCED_PARAMETER(cMetaData);
    return E_NOTIMPL;
}
