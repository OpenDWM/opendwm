#pragma once

#include "CGenericTableMap.h"
#include "DynArrayImpl.h"
#include "DwmMessages.h"
#include "dwmredir.h"

class CThumbnailData;
class CVirtualDesktopThumbnail;
class CVisual;
class CWindowArrangementTransition;
class CWindowData;

// docs/CWindowList.md: udwm's view of every window and sprite. dwmredir calls it as its IDwmRedirectionClient
// (the window notifications and the DWM API messages); every entry point takes CDesktopManager::s_csDwmInstance.
class CWindowList : public IDwmRedirectionClient
{
public:
    CWindowList();

    // IDwmRedirectionClient (slots 0..34)
    HRESULT CreateWindow(IDwmWindow *pWindow) override;
    HRESULT DestroyWindow(IDwmWindow *pWindow) override;
    HRESULT CreateSprite(IDwmWindow *pWindow) override;
    HRESULT DestroySprite(IDwmWindow *pWindow) override;
    HRESULT ShowHide(IDwmWindow *pWindow) override;
    HRESULT MoveSize(IDwmWindow *pWindow) override;
    HRESULT ZOrder(IDwmWindow *pWindow, IDwmWindow *pInsertAfter) override;
    HRESULT ReparentingFromDesktop(IDwmWindow *pWindow) override;
    HRESULT StyleChange(IDwmWindow *pWindow) override;
    HRESULT OwnerChange(IDwmWindow *pWindow, IDwmWindow *pOwner) override;
    HRESULT ClientMarginsChange(IDwmWindow *pWindow) override;
    HRESULT ClientGlassChange(IDwmWindow *pWindow) override;
    HRESULT ActivationChange(IDwmWindow *pWindow) override;
    HRESULT AlphaChange(IDwmWindow *pWindow) override;
    HRESULT BlurBehindChange(IDwmWindow *pWindow, const DWM_BLURBEHIND *pBlurBehind) override;
    HRESULT ClipChange(IDwmWindow *pWindow) override;
    HRESULT DXContentChange(IDwmWindow *pWindow) override;
    HRESULT ContentProtectionChange(IDwmWindow *pWindow) override;
    HRESULT GDISurfaceChange(IDwmWindow *pWindow) override;
    HRESULT GhostChange(IDwmWindow *pWindow) override;
    HRESULT ForceIconicRepresentationChange(IDwmWindow *pWindow) override;
    HRESULT Flip3DWindowPolicyChange(IDwmWindow *pWindow) override;
    HRESULT ForceDisconnectClientNode(IDwmWindow *pWindow) override;
    HRESULT HasIconicBitmapChange(IDwmWindow *pWindow) override;
    HRESULT TransitionsForceDisabledChange(IDwmWindow *pWindow) override;
    HRESULT LivePreviewExcludeChange(IDwmWindow *pWindow) override;
    HRESULT ForceActiveWindowAppearanceChange(IDwmWindow *pWindow) override;
    HRESULT DisallowPeekChange(IDwmWindow *pWindow) override;
    HRESULT GetWindowBounds(HWND hwnd, RECT *prc) override;
    HRESULT GetClientVideoMemory(IDwmWindow *pWindow, unsigned __int64 *pcb) override;
    HRESULT ProcessAsyncDwmMessage(DWMCMD cmd, const void *pv, UINT cb, bool fPrivileged) override;
    HRESULT ProcessSyncDwmMessage(DWMCMD cmd, void *pv, UINT cb, bool fPrivileged, DWORD dwProcessId,
                                  const _REMOTE_PORT_VIEW *pView, LONG *pResult, UINT *pcbReply) override;
    HRESULT ProcessBackChannelMessage(const MIL_MESSAGE *pMessage) override;
    HRESULT UpdateScene() override;
    HRESULT ParametrizedRenderingChange(IDwmWindow *pWindow) override;
    HRESULT CloakChange(IDwmWindow *pWindow) override;      // PORT10: not in the original
    HRESULT RegisterSharedThumbnailVisual(HWND hwndDestination, HWND hwndSource, BOOL fDesktop, BOOL fNotify,
                                          const DWM_THUMBNAIL_PROPERTIES &properties, LARGE_INTEGER id,
                                          HANDLE hVisual) override;     // PORT10: not in the original
    HRESULT RegisterSharedVirtualDesktopVisual(HWND hwndDestination, LARGE_INTEGER id,
                                               HANDLE hVisual) override;    // PORT10: not in the original
    HRESULT AccentPolicyChange(IDwmWindow *pWindow) override;   // PORT10: not in the original
    HRESULT DpiChange(IDwmWindow *pWindow) override;            // PORT10: not in the original
    virtual ~CWindowList();                                                                         // 35

    static void __cdecl operator delete(void *pv);

    HRESULT GetSyncedWindowData(IDwmWindow *pWindow, bool fStrict, CWindowData **ppWindowData);
    HRESULT GetSyncedWindowDataByHwnd(HWND hwnd, CWindowData **ppWindowData);
    CWindowData *FindWindowDataByHwnd(HWND hwnd);
    CWindowData *FindTabWindowData(HWND hwnd);
    void DestroyPendingSprites();
    HRESULT QueueDestroySprite(CWindowData *pWindowData);
    HRESULT ClearAllSnapshotRepresentations();
    HRESULT UnregisterThumbnail(CThumbnailData *pThumbnail);
    HRESULT RenderSharedThumbnails();       // PORT10: not in the original

    // DWM API messages (ProcessAsyncDwmMessage / ProcessSyncDwmMessage)
    HRESULT IconChange(const MILCMD_DWM_REDIRECTION_NOTIFYICONCHANGE *pMessage);
    HRESULT TextChange(const MILCMD_DWM_REDIRECTION_NOTIFYTEXTCHANGE *pMessage);
    HRESULT SettingsChange(const MILCMD_DWM_REDIRECTION_NOTIFYSETTINGSCHANGE *pMessage);
    HRESULT ShellWindowChange(const MILCMD_DWM_REDIRECTION_NOTIFYSHELLWINDOWCHANGE *pMessage);
    HRESULT AnimationChange(const MILCMD_DWM_REDIRECTION_NOTIFYANIMATIONCHANGE *pMessage);
    HRESULT WindowMinimizing(const MILCMD_DWM_REDIRECTION_NOTIFYMINIMIZING *pMessage);
    HRESULT MouseLeaveWindow(const MILCMD_DWM_REDIRECTION_MOUSELEAVEWINDOW *pMessage);
    HRESULT HitTestQuery(MILCMD_DWM_REDIRECTION_HITTESTQUERY *pMessage);
    HRESULT GetTitleBarInfo(MILCMD_DWM_REDIRECTION_GETTITLEBARINFO *pMessage);
    HRESULT GetWindowAttribute(MILCMD_DWM_WINDOWATTRIBUTE *pMessage);
    HRESULT SetWindowAttribute(const MILCMD_DWM_WINDOWATTRIBUTE *pMessage);
    HRESULT SetThemeAttributesAttribute(HWND hwnd, ULONG attributes);
    HRESULT GetCaptionButtonBounds(HWND hwnd, RECT *prc);
    HRESULT GetNcAdornmentInfoAttribute(HWND hwnd, NCADORNMENT_INFO *pInfo);
    HRESULT GetExtendedFrameBounds(HWND hwnd, RECT *prc);
    HRESULT SetColorizationParameters(const MILCMD_DWM_REDIRECTION_SETCOLORIZATIONPARAMETERS *pMessage);
    void GetColorizationParameters(MILCMD_DWM_REDIRECTION_GETCOLORIZATIONPARAMETERS *pMessage);
    HRESULT GetGlobalState(MILCMD_DWM_REDIRECTION_GETGLOBALSTATE *pMessage);
    HRESULT ModeChange();
    HRESULT StartupBegin();
    HRESULT StartupEnd();
    HRESULT PostStartOrStopFlip3D(bool fUnused);
    HRESULT PostActivateLivePreview(const MILCMD_DWM_REDIRECTION_ACTIVATELIVEPREVIEW *pMessage);
    HRESULT RegisterThumbnail(DWORD dwProcessId, MILCMD_DWM_REDIRECTION_REGISTERTHUMBNAIL *pMessage);
    HRESULT UnregisterThumbnail(DWORD dwProcessId, const MILCMD_DWM_REDIRECTION_UNREGISTERTHUMBNAIL *pMessage);
    HRESULT UpdateThumbnailProperties(DWORD dwProcessId, MILCMD_DWM_REDIRECTION_UPDATETHUMBNAILPROPERTIES *pMessage);
    HRESULT QueryThumbnailSourceSize(DWORD dwProcessId, MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILSOURCESIZE *pMessage);
    // PROTOCOL: OpenDWM 1.1 (10240's 0x18003CF6C, 0x18007A130): not in the original.
    HRESULT QueryWindowThumbnailSourceSize(MILCMD_DWM_REDIRECTION_QUERYWINDOWTHUMBNAILSOURCESIZE *pMessage);
    HRESULT UpdateSharedVirtualDesktopVisual(DWORD dwProcessId,
                                             const MILCMD_DWM_REDIRECTION_UPDATESHAREDVIRTUALDESKTOPVISUAL *pMessage,
                                             const _REMOTE_PORT_VIEW *pView);
    // PROTOCOL: OpenDWM 1.3 (10240's 0x1800022B0): not in the original.
    HRESULT UpdateAccentBlurRect(const MILCMD_DWM_REDIRECTION_ACCENTBLURRECTUPDATE *pMessage);
    // PROTOCOL: OpenDWM 1.4 (10240's 0x18002BCF8, 0x18002BC64) and PORT10 (0x18002A7E0): not in the original.
    HRESULT BeginTransition(MILCMD_DWM_REDIRECTION_STARTTRANSITION *pMessage);
    void EndTransition(const MILCMD_DWM_REDIRECTION_ENDTRANSITION *pMessage);
    HRESULT WindowTransitionChange(const MILCMD_DWM_REDIRECTION_WINDOWTRANSITION *pMessage);
    // PROTOCOL: OpenDWM 1.5 (10240's 0x180079F88, 0x180079AF4): not in the original.
    HRESULT TransitionBitmap(const MILCMD_DWM_REDIRECTION_TRANSITIONBITMAP *pMessage, const _REMOTE_PORT_VIEW *pView);
    HRESULT SetIconicBitmapBackgroundColor(const MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICDEFAULTCOLOR *pMessage);
    HRESULT QueryThumbnailType(DWORD dwProcessId, MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILTYPE *pMessage);
    HRESULT SetIconicThumbnail(DWORD dwProcessId, const MILCMD_DWM_REDIRECTION_SETICONICTHUMBNAIL *pMessage,
                               const _REMOTE_PORT_VIEW *pView);
    HRESULT SetIconicLivePreviewBitmap(DWORD dwProcessId,
                                       const MILCMD_DWM_REDIRECTION_SETICONICLIVEPREVIEWBITMAP *pMessage,
                                       const _REMOTE_PORT_VIEW *pView);
    HRESULT InvalidateIconicBitmaps(DWORD dwProcessId, const MILCMD_DWM_REDIRECTION_INVALIDATEICONICBITMAPS *pMessage);
    HRESULT EnsureWindowArrangementTransition();
    HRESULT OnWindowArrangementStart(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *pMessage);
    HRESULT OnWindowArrangementContinue(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *pMessage);
    HRESULT OnWindowArrangementEnd(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *pMessage);

private:
    HRESULT SyncWindowData(IDwmWindow *pWindow, CWindowData *pWindowData);
    HRESULT SetOwner(CWindowData *pWindowData, CWindowData *pOwner);
    void CheckForMaximizedChange(CWindowData *pWindowData);
    HRESULT ShowHide(CWindowData *pWindowData);
    bool IsSpecialViewWindow(const CWindowData *pWindowData);
    CVisual *FindPrecedingVisibleWindow(LIST_ENTRY *pStart);
    void OnPositionChange(CWindowData *pWindowData);
    HRESULT OnSizeChange(CWindowData *pWindowData);
    void OnContentBoundsChange(CWindowData *pWindowData);
    void OnClientMarginsChange(CWindowData *pWindowData);
    void OnClientGlassChange(CWindowData *pWindowData);
    void OnGDISurfaceChange(CWindowData *pWindowData);
    HRESULT UpdateThumbnailsForNewWindow(CWindowData *pWindowData);
    HRESULT UpdateDesktopWindowReplacement();
    void ImmediateDestroyWindow(CWindowData *pWindowData);
    void ImmediateDestroySprite(CWindowData *pWindowData);
    HRESULT ProcessDeviceStateChangeNotification(MilCompositionDeviceState::Enum state);
    bool IsBaseThumbnailDestinationReachable(CWindowData *pWindowData);
    CThumbnailData *LookupThumbnail(LONGLONG id);
    HRESULT AttachThumbnail(CThumbnailData *pThumbnail);
    HRESULT AddSharedThumbnail(HWND hwndDestination, HWND hwndSource, BOOL fNotify,
                               const DWM_THUMBNAIL_PROPERTIES &properties, LARGE_INTEGER id, HANDLE *phVisual);
    CVirtualDesktopThumbnail *FindVirtualDesktop(LONGLONG id);     // PORT10: not in the original
    void RemoveVirtualDesktop(CVirtualDesktopThumbnail *pThumbnail);

public:
    LIST_ENTRY m_listHead;                          // +0x08 bottom to top: Flink is the bottom-most window
    BYTE m_reserved18[0x90];                        // +0x18 not referenced
    DynArray<CWindowData *> m_pendingSprites;       // +0xA8 QueueDestroySprite
    RTL_GENERIC_TABLE m_pendingDestroySprites;      // +0xC8 CWindowData* keys
    RTL_GENERIC_TABLE m_thumbnails;                 // +0x110 CThumbnailData elements, keyed by id
    bool m_fStartupOwned;                           // +0x158
    CWindowData *m_pBaseThumbDest;                  // +0x160 during RegisterThumbnail's cycle check
    RTL_GENERIC_TABLE m_maximizedWindows;           // +0x168 CWindowData* keys
    DynArray<CWindowData *> m_iconicBitmapWindows;  // +0x1B0
    CWindowArrangementTransition *m_pArrangement;   // +0x1D0
    HWND m_hwndShell;                               // +0x1D8 the shell (desktop) window, -1 until set
    // PORT10: not in the original (docs/dcomp-plan.md D5a). The shared thumbnails (CThumbnailData::m_fShared), elements
    // of m_thumbnails, whose visuals are in applications' trees and not in udwm's: the scene renders them as roots.
    DynArray<CThumbnailData *> m_sharedThumbnails;  // +0x1E0
    // PORT10: not in the original (docs/dcomp-plan.md D5b). The virtual desktops shown in applications' trees, rendered
    // as roots too; their ids are thumbnail ids (DwmUnregisterThumbnail takes them), never in m_thumbnails.
    DynArray<CVirtualDesktopThumbnail *> m_virtualDesktops;  // +0x200
};
static_assert(offsetof(CWindowList, m_listHead) == 0x08, "CWindowList layout");
static_assert(offsetof(CWindowList, m_pendingSprites) == 0xA8, "CWindowList layout");
static_assert(offsetof(CWindowList, m_pendingDestroySprites) == 0xC8, "CWindowList layout");
static_assert(offsetof(CWindowList, m_thumbnails) == 0x110, "CWindowList layout");
static_assert(offsetof(CWindowList, m_fStartupOwned) == 0x158, "CWindowList layout");
static_assert(offsetof(CWindowList, m_maximizedWindows) == 0x168, "CWindowList layout");
static_assert(offsetof(CWindowList, m_iconicBitmapWindows) == 0x1B0, "CWindowList layout");
static_assert(offsetof(CWindowList, m_hwndShell) == 0x1D8, "CWindowList layout");
static_assert(offsetof(CWindowList, m_sharedThumbnails) == 0x1E0, "CWindowList layout");
static_assert(offsetof(CWindowList, m_virtualDesktops) == 0x200, "CWindowList layout");
static_assert(sizeof(CWindowList) == 0x220, "CWindowList layout");
