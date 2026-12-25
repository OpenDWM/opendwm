#pragma once

// docs/CWin32Redirection.md: one static method per message. Each reads its payload and calls the manager, and most fire
// RedirDwmUpdate. The results of the void ones go nowhere, because win32k is not waiting for any of them: docs/plan.md.

#include "LpcTypes.h"
#include "RedirectionCommands.h"

class CWin32Redirection
{
public:
    static void CreateSprite(MILCMD_DWM_REDIRECTION_CREATESPRITE *pCommand, ULONG messageId);
    static void DestroySprite(MILCMD_DWM_REDIRECTION_DESTROYSPRITE *pCommand, ULONG messageId);
    static void DirtySprite(MILCMD_DWM_REDIRECTION_DIRTYSPRITE *pCommand, ULONG messageId);
    static void ZorderSprite(MILCMD_DWM_REDIRECTION_ZORDERSPRITE *pCommand, ULONG messageId);
    static void UpdateSprite(MILCMD_DWM_REDIRECTION_UPDATESPRITE *pCommand, ULONG messageId);
    static void ShowSprite(MILCMD_DWM_REDIRECTION_SHOWSPRITE *pCommand, ULONG messageId);
    static void NotifyActivationChange(MILCMD_DWM_REDIRECTION_NOTIFYACTIVATIONCHANGE *pCommand, ULONG messageId);
    static void NotifyChildCreate(MILCMD_DWM_REDIRECTION_NOTIFYCHILDCREATE *pCommand, ULONG messageId);
    static void NotifyChildCreateEx(MILCMD_OPENDWM_NOTIFYCHILDCREATE *pCommand, ULONG messageId);     // PORT10
    static void NotifyChildLink(MILCMD_DWM_REDIRECTION_NOTIFYCHILDLINK *pCommand, ULONG messageId);
    static void NotifyChildUnlink(MILCMD_DWM_REDIRECTION_NOTIFYCHILDUNLINK *pCommand, ULONG messageId);
    static void NotifyChildDestroy(MILCMD_DWM_REDIRECTION_NOTIFYCHILDDESTROY *pCommand, ULONG messageId);
    static void NotifyChildMoveSize(MILCMD_DWM_REDIRECTION_NOTIFYCHILDMOVESIZE *pCommand, ULONG messageId);
    static void NotifyChildStyleChange(MILCMD_DWM_REDIRECTION_NOTIFYCHILDSTYLECHANGE *pCommand, ULONG messageId);
    static void NotifyChildClipRgnChange(MILCMD_DWM_REDIRECTION_NOTIFYCHILDCLIPRGNCHANGE *pCommand, ULONG messageId);
    static void NotifyOwnerChange(MILCMD_DWM_REDIRECTION_NOTIFYOWNERCHANGE *pCommand, ULONG messageId);
    static void NotifyGhostChange(MILCMD_DWM_REDIRECTION_NOTIFYGHOSTCHANGE *pCommand, ULONG messageId);
    static void SetWindowAttribute(const MILCMD_DWM_WINDOWATTRIBUTE *pCommand, ULONG messageId, LONG *phr);
    static void SetTuningScheme(const MILCMD_DWM_REDIRECTION_SETTUNINGSCHEME *pCommand, ULONG messageId);
    static HRESULT DxBindSwapChain(const MILCMD_DWM_REDIRECTION_DXBINDSWAPCHAIN *pCommand, ULONG messageId);
    static HRESULT SFMCreateLogicalSurface(const MILCMD_DWM_REDIRECTION_SFMCREATELOGICALSURFACE *pCommand, ULONG messageId);
    static HRESULT SFMDestroyLogicalSurface(const MILCMD_DWM_REDIRECTION_SFMDESTROYLOGICALSURFACE *pCommand, ULONG messageId);
    static HRESULT SFMLogicalSurfaceUpdateClip(const MILCMD_DWM_REDIRECTION_SFMLOGICALSURFACEUPDATECLIP *pCommand, ULONG messageId);
    static void SnapshotWindow(MILCMD_SNAPSHOT_WINDOW *pCommand, ULONG messageId);
    // PORT10: OpenDWM's DirectComposition hwnd targets (docs/dcomp-plan.md D2f).
    static void CreateDCompTarget(MILCMD_OPENDWM_CREATEDCOMPTARGET *pCommand, ULONG messageId);
    static void DestroyDCompTarget(MILCMD_OPENDWM_DESTROYDCOMPTARGET *pCommand, ULONG messageId);
    static void RegisterSharedThumbnail(MILCMD_OPENDWM_REGISTERSHAREDTHUMBNAIL *pCommand, ULONG messageId);
    static void RegisterSharedVirtualDesktop(MILCMD_OPENDWM_REGISTERSHAREDVIRTUALDESKTOP *pCommand, ULONG messageId);
    // PORT10: OpenDWM's FlipEx content (docs/win10-plan.md section 4).
    static void DxBindCompositionSurface(MILCMD_OPENDWM_DXBINDCOMPOSITIONSURFACE *pCommand, ULONG messageId);
    static void WindowDpi(MILCMD_OPENDWM_WINDOWDPI *pCommand, ULONG messageId);      // PORT10
    static void NotifyDCompTargetRgnChange(const MILCMD_OPENDWM_TARGETRGNCHANGE *pCommand, ULONG messageId);      // PORT10
    static void RecreateDisplaySet();
    static void CaptureScreenBits(MILCMD_CAPTURE_SCREENBITS *pCommand, MILCMD_CAPTURE_SCREENBITSREPLY *pReply);

    static void NotifyExtendFrameIntoClientAreaRequest(MILCMD_DWM_REDIRECTION_NOTIFYEXTENDFRAMEINTOCLIENTAREAREQUEST *pCommand,
                                                       ULONG messageId, LONG *phr);
    static void NotifyBlurBehindWindowRequest(MILCMD_DWM_REDIRECTION_NOTIFYBLURBEHINDWINDOWREQUEST *pCommand, const _REMOTE_PORT_VIEW *pView,
                                              ULONG messageId, LONG *phr);
    static void DxGetWindowSharedSurface(DWORD dwProcessId, DWORD dwThreadId, MILCMD_DX_GETSHAREDSURFACE *pCommand,
                                         MILCMD_DX_GETSHAREDSURFACEREPLY *pReply, ULONG messageId, LONG *phr);
    static HRESULT DxUpdateWindowSharedSurface(DWORD dwProcessId, DWORD dwThreadId, const MILCMD_DX_UPDATESHAREDSURFACE *pCommand, ULONG messageId);
    static HRESULT DxUpdateWindowRedirBltSurface(DWORD dwProcessId, DWORD dwThreadId, const MILCMD_DX_UPDATEBLTREDIRECTIONSURFACE *pCommand,
                                                 ULONG messageId);
    static HRESULT DxSetContentHostingInfo(DWORD dwProcessId, DWORD dwThreadId, const MILCMD_DX_SETCONTENTHOSTINGINFO *pCommand, ULONG messageId);
    static void DwmGetCompositionTimingInfo(DWORD dwProcessId, DWORD dwThreadId, MILCMD_VIDEO_GETCOMPOSITIONTIMINGINFO *pCommand,
                                            const _REMOTE_PORT_VIEW *pView, ULONG messageId, LONG *phr);
    static void DwmSetPresentParameters(DWORD dwProcessId, DWORD dwThreadId, MILCMD_VIDEO_SETPRESENTPARAMETERS *pCommand,
                                        MILCMD_VIDEO_SETPRESENTPARAMETERS_REPLY *pReply, ULONG messageId, LONG *phr);
    static void DxModifyFrameDuration(DWORD dwProcessId, DWORD dwThreadId, const MILCMD_DX_MODIFYFRAMEDURATION *pCommand, ULONG messageId);
    static void DxSetFrameDuration(DWORD dwProcessId, DWORD dwThreadId, const MILCMD_DX_SETFRAMEDURATION *pCommand, ULONG messageId);
};
