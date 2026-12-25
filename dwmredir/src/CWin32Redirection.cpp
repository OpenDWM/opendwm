#include "CWin32Redirection.h"

#include <string.h>

#include "CMilWindowManager.h"
#include "Etw.h"
#include "Instrumentation.h"

namespace
{
    // RedirDwmUpdate: an HWND when the message has one, the port's message id, and the command.
    void TraceUpdate(const void *hwnd, ULONG messageId, ULONG id)
    {
        if (EtwEnabled(RedirDwmUpdate_Info))
            Template_pqq(Microsoft_Windows_Dwm_RedirHandle, &RedirDwmUpdate_Info, hwnd, messageId, id);
    }

    const LONG c_rgSharedSurfaceExpected[] = {                                                          // 0x7FF71997C08
        c_hrCompositionDisabled, 1400, (LONG)0x80070006, (LONG)0x8000000A, (LONG)0x80070005, (LONG)0x80070057,
        (LONG)0x88982F0C, (LONG)0x88980092, (LONG)0x88980091, (LONG)0x88980095, (LONG)0x8898009A, (LONG)0x8898009E};
    const LONG c_rgDxUpdateExpected[] = {c_hrCompositionDisabled, 1400, (LONG)0x80070005};              // 0x7FF71998FE8
    const LONG c_rgPresentExpected[] = {                                                                // 0x7FF7199CB10
        c_hrCompositionDisabled, (LONG)0x80070578, (LONG)0x80070005, (LONG)0x80070006, (LONG)0x88982F0C, (LONG)0x88980092};

    const UINT c_cbTimingInfo = 0x13C;
    const HRESULT c_hrViewTooSmall = (HRESULT)0x8007000B;   // HRESULT_FROM_WIN32(ERROR_BAD_FORMAT)
    const DXGI_FORMAT c_formatCaptureDefault = DXGI_FORMAT_B8G8R8X8_UNORM;
}

// 0x7FF71985440 CWin32Redirection::CreateSprite
void CWin32Redirection::CreateSprite(MILCMD_DWM_REDIRECTION_CREATESPRITE *pCommand, ULONG messageId)
{
    TraceUpdate(pCommand->hwnd, messageId, 0x40000002);
    g_windowManager.CreateSprite(pCommand->hSprite, pCommand->hwnd, &pCommand->rc, pCommand->flags, pCommand->miniWindowInfo);
}

// 0x7FF719839D8 CWin32Redirection::DestroySprite
void CWin32Redirection::DestroySprite(MILCMD_DWM_REDIRECTION_DESTROYSPRITE *pCommand, ULONG messageId)
{
    TraceUpdate(nullptr, messageId, 0x40000003);
    g_windowManager.DestroySprite(pCommand->hSprite);
}

// 0x7FF7198C7E0 CWin32Redirection::DirtySprite
void CWin32Redirection::DirtySprite(MILCMD_DWM_REDIRECTION_DIRTYSPRITE *pCommand, ULONG messageId)
{
    TraceUpdate(nullptr, messageId, 0x40000004);
    g_windowManager.DirtySprite(pCommand);
}

// 0x7FF719832A0 CWin32Redirection::ZorderSprite
void CWin32Redirection::ZorderSprite(MILCMD_DWM_REDIRECTION_ZORDERSPRITE *pCommand, ULONG messageId)
{
    TraceUpdate(nullptr, messageId, 0x40000005);
    g_windowManager.ZOrderSprite(pCommand->hSprite, pCommand->hSpriteInsertAfter);
}

// 0x7FF71983F60 CWin32Redirection::UpdateSprite
// The window info travels without its last field, and the manager gets it only if the message says it has one.
void CWin32Redirection::UpdateSprite(MILCMD_DWM_REDIRECTION_UPDATESPRITE *pCommand, ULONG messageId)
{
    TraceUpdate(nullptr, messageId, 0x40000006);

    struct
    {
        RECT rcWindow;
        RECT rcClient;
        UINT dwStyle;
        UINT dwExStyle;
        UINT uReserved;
    } info;
    static_assert(sizeof(info) == 44, "tagMINIWINDOWINFO");
    memcpy(&info.rcWindow, &pCommand->rcWindow, sizeof(RECT) * 2);
    info.dwStyle = pCommand->dwStyle;
    info.dwExStyle = pCommand->dwExStyle;
    info.uReserved = 0;

    g_windowManager.UpdateSprite(pCommand->hSprite, &pCommand->flags, pCommand->fHasWindowInfo ? &info : nullptr, pCommand->cachedAttributes,
                                 reinterpret_cast<HLSURF>(pCommand->hLogicalSurface), pCommand->redirectionStyle, pCommand->cxSurface,
                                 pCommand->cySurface);
}

// 0x7FF71982E68 CWin32Redirection::ShowSprite
void CWin32Redirection::ShowSprite(MILCMD_DWM_REDIRECTION_SHOWSPRITE *pCommand, ULONG messageId)
{
    TraceUpdate(nullptr, messageId, 0x40000007);
    g_windowManager.ShowSprite(pCommand->hSprite, pCommand->fShow);
}

// 0x7FF719833B0 CWin32Redirection::NotifyActivationChange
void CWin32Redirection::NotifyActivationChange(MILCMD_DWM_REDIRECTION_NOTIFYACTIVATIONCHANGE *pCommand, ULONG messageId)
{
    TraceUpdate(pCommand->hwnd, messageId, 0x4000000C);
    g_windowManager.NotifyActivationChange(pCommand->hwnd, pCommand->fActive);
}

// 0x7FF71982678 CWin32Redirection::NotifyChildCreate
void CWin32Redirection::NotifyChildCreate(MILCMD_DWM_REDIRECTION_NOTIFYCHILDCREATE *pCommand, ULONG)
{
    g_windowManager.NotifyChildCreate(pCommand->hwnd, pCommand->hwndParent, pCommand->dwStyle, pCommand->dwExStyle, pCommand->dwClassStyle,
                                      pCommand->fDpiAware, &pCommand->rc, 0);
}

// PORT10: not in the original. OpenDWM's ChildCreate (c_uOpenDwmChildCreate): Windows 7's, with the window's ExStyle2.
void CWin32Redirection::NotifyChildCreateEx(MILCMD_OPENDWM_NOTIFYCHILDCREATE *pCommand, ULONG)
{
    MILCMD_DWM_REDIRECTION_NOTIFYCHILDCREATE *pCreate = &pCommand->create;
    g_windowManager.NotifyChildCreate(pCreate->hwnd, pCreate->hwndParent, pCreate->dwStyle, pCreate->dwExStyle, pCreate->dwClassStyle,
                                      pCreate->fDpiAware, &pCreate->rc, pCommand->dwExStyle2);
}

// 0x7FF719823F0 CWin32Redirection::NotifyChildLink
void CWin32Redirection::NotifyChildLink(MILCMD_DWM_REDIRECTION_NOTIFYCHILDLINK *pCommand, ULONG)
{
    g_windowManager.NotifyChildLink(pCommand->hwnd, pCommand->hwndParent, pCommand->hwndInsertAfter);
}

// 0x7FF71981F98 CWin32Redirection::NotifyChildUnlink
void CWin32Redirection::NotifyChildUnlink(MILCMD_DWM_REDIRECTION_NOTIFYCHILDUNLINK *pCommand, ULONG)
{
    g_windowManager.NotifyChildUnlink(pCommand->hwnd, pCommand->hwndParent);
}

// 0x7FF719837E0 CWin32Redirection::NotifyChildDestroy
void CWin32Redirection::NotifyChildDestroy(MILCMD_DWM_REDIRECTION_NOTIFYCHILDDESTROY *pCommand, ULONG)
{
    g_windowManager.NotifyChildDestroy(pCommand->hwnd);
}

// 0x7FF7198185C CWin32Redirection::NotifyChildMoveSize
void CWin32Redirection::NotifyChildMoveSize(MILCMD_DWM_REDIRECTION_NOTIFYCHILDMOVESIZE *pCommand, ULONG)
{
    g_windowManager.NotifyChildMoveSize(pCommand);
}

// PORT10: OpenDWM's DirectComposition hwnd targets (docs/dcomp-plan.md section 5.4 item 1, D2f; 10240 dwmredir
// CWindowManager::CreateDCompositionHwndTarget 0x1800037A0, DestroyDCompositionHwndTarget 0x180003720).
void CWin32Redirection::CreateDCompTarget(MILCMD_OPENDWM_CREATEDCOMPTARGET *pCommand, ULONG)
{
    g_windowManager.CreateDCompTarget(pCommand->hwnd, pCommand->fTopmost != FALSE,
                                      reinterpret_cast<HANDLE>(pCommand->hTarget));
}

void CWin32Redirection::DestroyDCompTarget(MILCMD_OPENDWM_DESTROYDCOMPTARGET *pCommand, ULONG)
{
    g_windowManager.DestroyDCompTarget(pCommand->hwnd, pCommand->fTopmost != FALSE);
}

// PORT10: OpenDWM's shared thumbnail visuals (docs/dcomp-plan.md D5a; 10240 dwmredir
// CWindowManager::RegisterSharedThumbnailVisual 0x1800035DC).
void CWin32Redirection::RegisterSharedThumbnail(MILCMD_OPENDWM_REGISTERSHAREDTHUMBNAIL *pCommand, ULONG)
{
    g_windowManager.RegisterSharedThumbnail(pCommand->hwndDestination, pCommand->hwndSource, pCommand->fDesktop,
                                            pCommand->fNotify, pCommand->properties, pCommand->id,
                                            reinterpret_cast<HANDLE>(pCommand->hVisual));
}

// PORT10: OpenDWM's shared virtual desktops (docs/dcomp-plan.md D5b; 10240's dwmredir hands them to udwm the same way).
void CWin32Redirection::RegisterSharedVirtualDesktop(MILCMD_OPENDWM_REGISTERSHAREDVIRTUALDESKTOP *pCommand, ULONG)
{
    g_windowManager.RegisterSharedVirtualDesktop(pCommand->hwndDestination, pCommand->id,
                                                 reinterpret_cast<HANDLE>(pCommand->hVisual));
}

// PORT10: OpenDWM's FlipEx content (docs/win10-plan.md section 4; 10240 dwmredir CWindowManager::DxBindSwapChain
// 0x18000C02C).
void CWin32Redirection::DxBindCompositionSurface(MILCMD_OPENDWM_DXBINDCOMPOSITIONSURFACE *pCommand, ULONG)
{
    g_windowManager.DxBindCompositionSurface(pCommand->hwnd, reinterpret_cast<HANDLE>(pCommand->hSurface));
}

// PORT10: OpenDWM's window DPI (docs/dpi-plan.md; 10240 dwmredir CWindowManager::NotifySpriteDpiChange 0x180003830).
void CWin32Redirection::WindowDpi(MILCMD_OPENDWM_WINDOWDPI *pCommand, ULONG)
{
    g_windowManager.SetWindowDpi(pCommand->hSprite, pCommand->dpi);
}

// PORT10: OpenDWM's region of a DirectComposition target (19041 dwmredir CWindowManager::ProcessVisRgnUpdate 0x180003750).
void CWin32Redirection::NotifyDCompTargetRgnChange(const MILCMD_OPENDWM_TARGETRGNCHANGE *pCommand, ULONG)
{
    g_windowManager.NotifyDCompTargetRgnChange(pCommand->hwnd, pCommand->fTopmost != FALSE, pCommand->cRects,
                                               reinterpret_cast<const RECT *>(pCommand + 1));
}

// 0x7FF71981780 CWin32Redirection::NotifyChildStyleChange
void CWin32Redirection::NotifyChildStyleChange(MILCMD_DWM_REDIRECTION_NOTIFYCHILDSTYLECHANGE *pCommand, ULONG)
{
    g_windowManager.NotifyChildStyleChange(pCommand->hwnd, pCommand->nIndex, pCommand->dwValue);
}

// 0x7FF71984450 CWin32Redirection::NotifyChildClipRgnChange
void CWin32Redirection::NotifyChildClipRgnChange(MILCMD_DWM_REDIRECTION_NOTIFYCHILDCLIPRGNCHANGE *pCommand, ULONG messageId)
{
    TraceUpdate(pCommand->hwnd, messageId, 0x40000016);
    g_windowManager.NotifyChildClipRgnChange(pCommand->hwnd);
}

// 0x7FF71981B10 CWin32Redirection::NotifyOwnerChange
void CWin32Redirection::NotifyOwnerChange(MILCMD_DWM_REDIRECTION_NOTIFYOWNERCHANGE *pCommand, ULONG messageId)
{
    TraceUpdate(pCommand->hwnd, messageId, 0x40000037);
    g_windowManager.NotifyOwnerChange(pCommand->hwnd, pCommand->hwndOwner);
}

// 0x7FF719940A0 CWin32Redirection::NotifyGhostChange
void CWin32Redirection::NotifyGhostChange(MILCMD_DWM_REDIRECTION_NOTIFYGHOSTCHANGE *pCommand, ULONG messageId)
{
    TraceUpdate(pCommand->hwndSecond, messageId, 0x40000034);
    g_windowManager.NotifyGhostChange(pCommand->hwndFirst, pCommand->hwndSecond);
}

// 0x7FF719845E4 CWin32Redirection::SetWindowAttribute
void CWin32Redirection::SetWindowAttribute(const MILCMD_DWM_WINDOWATTRIBUTE *pCommand, ULONG messageId, LONG *phr)
{
    HWND hwnd = pCommand->hwnd;
    TraceUpdate(hwnd, messageId, 0x40000029);
    *phr = g_windowManager.SetWindowAttribute(hwnd, pCommand);
}

// 0x7FF7198CE98 CWin32Redirection::SetTuningScheme
void CWin32Redirection::SetTuningScheme(const MILCMD_DWM_REDIRECTION_SETTUNINGSCHEME *pCommand, ULONG)
{
    g_windowManager.SetTuningScheme(static_cast<TUNING_SCHEME>(pCommand->scheme), pCommand->fEnable != 0);
}

// 0x7FF71989160 CWin32Redirection::DxBindSwapChain
HRESULT CWin32Redirection::DxBindSwapChain(const MILCMD_DWM_REDIRECTION_DXBINDSWAPCHAIN *pCommand, ULONG)
{
    return g_windowManager.DxBindSwapChain(pCommand->hwnd, pCommand->hSwapChain);
}

// 0x7FF719941C0 CWin32Redirection::SFMCreateLogicalSurface
HRESULT CWin32Redirection::SFMCreateLogicalSurface(const MILCMD_DWM_REDIRECTION_SFMCREATELOGICALSURFACE *pCommand, ULONG)
{
    return g_windowManager.SFMCreateLogicalSurface(pCommand->hwnd, pCommand->hSurface);
}

// 0x7FF719941DC CWin32Redirection::SFMDestroyLogicalSurface
HRESULT CWin32Redirection::SFMDestroyLogicalSurface(const MILCMD_DWM_REDIRECTION_SFMDESTROYLOGICALSURFACE *pCommand, ULONG)
{
    return g_windowManager.SFMDestroyLogicalSurface(pCommand->hwnd);
}

// 0x7FF71994200 CWin32Redirection::SFMLogicalSurfaceUpdateClip
HRESULT CWin32Redirection::SFMLogicalSurfaceUpdateClip(const MILCMD_DWM_REDIRECTION_SFMLOGICALSURFACEUPDATECLIP *pCommand, ULONG)
{
    return g_windowManager.SFMLogicalSurfaceUpdateClip(pCommand->hwnd, pCommand->hSurface);
}

// 0x7FF71994128 CWin32Redirection::SnapshotWindow
void CWin32Redirection::SnapshotWindow(MILCMD_SNAPSHOT_WINDOW *pCommand, ULONG messageId)
{
    HWND hwnd = pCommand->hwnd;
    TraceUpdate(hwnd, messageId, 0x8000000A);
    g_windowManager.SnapshotWindow(hwnd);
}

// 0x7FF719941AC CWin32Redirection::RecreateDisplaySet
void CWin32Redirection::RecreateDisplaySet()
{
    g_windowManager.RecreateDisplaySet();
}

// 0x7FF71987FA0 CWin32Redirection::CaptureScreenBits
// The reply is built over the request, so all of the request is read first. A failed capture and a capture that failed are
// the same to the sender.
void CWin32Redirection::CaptureScreenBits(MILCMD_CAPTURE_SCREENBITS *pCommand, MILCMD_CAPTURE_SCREENBITSREPLY *pReply)
{
    DXGI_FORMAT format = pCommand->format ? pCommand->format : c_formatCaptureDefault;
    void *hSection = nullptr;
    LONG hrCapture = S_OK;

    HRESULT hr = g_windowManager.CaptureScreenBits(pCommand->x, pCommand->y, pCommand->cx, pCommand->cy, pCommand->hSection, &format, &hSection,
                                                   &hrCapture);
    if (SUCCEEDED(hr))
        hr = hrCapture;

    memset(pReply, 0, sizeof(*pReply));
    if (SUCCEEDED(hr))
    {
        pReply->format = format;
        pReply->hSection = hSection;
    }
    pReply->id = 0x80000007;
    pReply->hr = hr;
}

// 0x7FF71987828 CWin32Redirection::NotifyExtendFrameIntoClientAreaRequest
void CWin32Redirection::NotifyExtendFrameIntoClientAreaRequest(MILCMD_DWM_REDIRECTION_NOTIFYEXTENDFRAMEINTOCLIENTAREAREQUEST *pCommand,
                                                               ULONG messageId, LONG *phr)
{
    HWND hwnd = pCommand->hwnd;
    TraceUpdate(hwnd, messageId, 0x40000019);
    *phr = g_windowManager.NotifyExtendFrameIntoClientAreaRequest(hwnd, pCommand->margins);
}

// 0x7FF71986234 CWin32Redirection::NotifyBlurBehindWindowRequest
// A region travels in the port view, and the sender controls all of it, so it is checked before anything reads it.
void CWin32Redirection::NotifyBlurBehindWindowRequest(MILCMD_DWM_REDIRECTION_NOTIFYBLURBEHINDWINDOWREQUEST *pCommand,
                                                      const _REMOTE_PORT_VIEW *pView, ULONG messageId, LONG *phr)
{
    HWND hwnd = pCommand->hwnd;
    TraceUpdate(hwnd, messageId, 0x40000020);

    const RGNDATA *pRegion = nullptr;
    bool fValid = true;
    if (pCommand->fHasRegion)
    {
        pRegion = static_cast<const RGNDATA *>(pView->ViewBase);
        fValid = pRegion && pView->ViewSize >= sizeof(RGNDATAHEADER) && pRegion->rdh.nCount <= 0xFFFF &&
                 pView->ViewSize >= (static_cast<UINT64>(pRegion->rdh.nCount) + 2) * sizeof(RECT);
    }
    if (!fValid)
    {
        *phr = c_hrViewTooSmall;
        return;
    }

    DWM_BLURBEHIND blurBehind;
    memset(&blurBehind, 0, sizeof(blurBehind));
    blurBehind.dwFlags = pCommand->dwFlags;
    blurBehind.fEnable = pCommand->fEnable;
    blurBehind.fTransitionOnMaximized = pCommand->fTransitionOnMaximized;
    *phr = g_windowManager.NotifyBlurBehindWindowRequest(hwnd, &blurBehind, pRegion);
}

// 0x7FF719899F8 CWin32Redirection::DxGetWindowSharedSurface
// The reply is built over the request. It holds the event id whatever happened.
void CWin32Redirection::DxGetWindowSharedSurface(DWORD dwProcessId, DWORD dwThreadId, MILCMD_DX_GETSHAREDSURFACE *pCommand,
                                                 MILCMD_DX_GETSHAREDSURFACEREPLY *pReply, ULONG, LONG *phr)
{
    DXGI_FORMAT format = pCommand->format;
    void *hSurface = nullptr;
    unsigned __int64 uToken = 0;
    UINT uEventId = 0;

    HRESULT hr = g_windowManager.GetDxWindowSharedSurface(dwProcessId, dwThreadId, pCommand->hwnd, pCommand->luidAdapter, pCommand->hMonitor,
                                                          pCommand->flags, &format, &hSurface, &uToken, &uEventId);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, c_rgSharedSurfaceExpected, ARRAYSIZE(c_rgSharedSurfaceExpected), hr, 0x454);
    }
    else
    {
        pReply->id = 0x80000002;
        pReply->format = format;
        pReply->hSharedSurface = hSurface;
        pReply->uToken = uToken;
    }
    pReply->uComposedEventId = uEventId;
    *phr = hr;
}

// 0x7FF7198A1B0 CWin32Redirection::DxUpdateWindowSharedSurface
HRESULT CWin32Redirection::DxUpdateWindowSharedSurface(DWORD dwProcessId, DWORD dwThreadId, const MILCMD_DX_UPDATESHAREDSURFACE *pCommand,
                                                       ULONG messageId)
{
    HWND hwnd = pCommand->hwnd;
    TraceUpdate(hwnd, messageId, 0x80000003);
    HRESULT hr = g_windowManager.UpdateDxWindowSharedSurface(dwProcessId, dwThreadId, hwnd, pCommand->uToken, pCommand->flags, &pCommand->rcDirty);
    if (FAILED(hr))
        MilInstrumentationCheckHR(5, c_rgDxUpdateExpected, ARRAYSIZE(c_rgDxUpdateExpected), hr, 0x4A2);
    return hr;
}

// 0x7FF7199421C CWin32Redirection::DxUpdateWindowRedirBltSurface
HRESULT CWin32Redirection::DxUpdateWindowRedirBltSurface(DWORD dwProcessId, DWORD dwThreadId, const MILCMD_DX_UPDATEBLTREDIRECTIONSURFACE *pCommand,
                                                         ULONG messageId)
{
    HWND hwnd = pCommand->hwnd;
    TraceUpdate(hwnd, messageId, 0x80000004);
    HRESULT hr = g_windowManager.UpdateDxWindowRedirBltSurface(dwProcessId, dwThreadId, hwnd, pCommand->luidAdapter, pCommand->hMonitor,
                                                               pCommand->hSurface, pCommand->uToken, pCommand->flags, &pCommand->rcDirty);
    if (FAILED(hr))
        MilInstrumentationCheckHR(5, c_rgDxUpdateExpected, ARRAYSIZE(c_rgDxUpdateExpected), hr, 0x4D1);
    return hr;
}

// 0x7FF71994324 CWin32Redirection::DxSetContentHostingInfo
HRESULT CWin32Redirection::DxSetContentHostingInfo(DWORD dwProcessId, DWORD dwThreadId, const MILCMD_DX_SETCONTENTHOSTINGINFO *pCommand,
                                                   ULONG messageId)
{
    HWND hwnd = pCommand->hwnd;
    TraceUpdate(hwnd, messageId, 0x80000005);
    HRESULT hr = g_windowManager.SetContentHostingInformation(dwProcessId, dwThreadId, hwnd, pCommand->flags);
    if (FAILED(hr))
        MilInstrumentationCheckHR(5, c_rgDxUpdateExpected, ARRAYSIZE(c_rgDxUpdateExpected), hr, 0x4FB);
    return hr;
}

// 0x7FF71983D20 CWin32Redirection::DwmGetCompositionTimingInfo
// The answer goes into the port view, not the reply.
void CWin32Redirection::DwmGetCompositionTimingInfo(DWORD dwProcessId, DWORD dwThreadId, MILCMD_VIDEO_GETCOMPOSITIONTIMINGINFO *pCommand,
                                                    const _REMOTE_PORT_VIEW *pView, ULONG, LONG *phr)
{
    BYTE rgbInfo[328];
    HRESULT hr = g_windowManager.GetCompositionTimingInfo(dwProcessId, dwThreadId, pCommand->hwnd, reinterpret_cast<_DWM_TIMING_INFO_EX *>(rgbInfo));
    if (SUCCEEDED(hr))
    {
        void *pvView = pView->ViewBase;
        if (!pvView || pView->ViewSize < c_cbTimingInfo)
        {
            hr = c_hrViewTooSmall;
            pvView = nullptr;
        }
        if (pvView)
            memcpy(pvView, rgbInfo, c_cbTimingInfo);
    }
    *phr = hr;
}

// 0x7FF719943FC CWin32Redirection::DwmSetPresentParameters
void CWin32Redirection::DwmSetPresentParameters(DWORD dwProcessId, DWORD dwThreadId, MILCMD_VIDEO_SETPRESENTPARAMETERS *pCommand,
                                                MILCMD_VIDEO_SETPRESENTPARAMETERS_REPLY *pReply, ULONG, LONG *phr)
{
    DWM_PRESENT_PARAMETERS parameters;
    memcpy(&parameters, pCommand->parameters, sizeof(parameters));
    HRESULT hr = g_windowManager.SetPresentParameters(dwProcessId, dwThreadId, pCommand->hwnd, &parameters);
    if (SUCCEEDED(hr))
    {
        pReply->id = 0x8000000E;
        pReply->cBuffer = parameters.cBuffer;
    }
    else
    {
        MilInstrumentationCheckHR(5, c_rgPresentExpected, ARRAYSIZE(c_rgPresentExpected), hr, 0x55A);
    }
    *phr = hr;
}

// 0x7FF719944F0 CWin32Redirection::DxModifyFrameDuration
void CWin32Redirection::DxModifyFrameDuration(DWORD, DWORD, const MILCMD_DX_MODIFYFRAMEDURATION *pCommand, ULONG)
{
    g_windowManager.ModifyFrameDuration(pCommand->hwnd, pCommand->fRelative, pCommand->cRefreshes);
}

// 0x7FF71994510 CWin32Redirection::DxSetFrameDuration
void CWin32Redirection::DxSetFrameDuration(DWORD, DWORD, const MILCMD_DX_SETFRAMEDURATION *pCommand, ULONG)
{
    g_windowManager.SetFrameDuration(pCommand->hwnd, pCommand->cRefreshes);
}
