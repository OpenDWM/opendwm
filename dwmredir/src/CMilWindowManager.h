#pragma once

// docs/CMilWindowManager.md: the singleton behind every export. Layer 4 has everything that is true with no windows; the
// methods about a window are stubs, marked in CMilWindowManager.cpp.
//
// The constructor and destructor are the members': that the original destroys the array, the flush queue, the lock, the sprite
// table and the window table, in that order, is the reverse of the declarations below.

#include <windows.h>
#include <avrt.h>
#include <stddef.h>

#include "AsyncFlushQueue.h"
#include "CGenericTableMap.h"
#include "DynArrayImpl.h"
#include "dwmredir.h"
#include "milcore.h"

class CMilWindowContext;
struct IPortMessage;
struct MILCMD_DWM_REDIRECTION_DIRTYSPRITE;
struct MILCMD_DWM_REDIRECTION_NOTIFYCHILDMOVESIZE;
struct MILCMD_DWM_WINDOWATTRIBUTE;
struct _DWM_TIMING_INFO_EX;

// The dwmcore row reader behind MilCompositionEngine_GetFeedbackReader: slots by contract (../dwmcore/docs/CMrowReader.md).
struct IFeedbackReader
{
    virtual void *DeletingDestructor(UINT flags) = 0;               // +0x00
    virtual HRESULT Read(UINT uFlags, const void **ppvData) = 0;    // +0x08
    virtual void Unlock(const void *pvData) = 0;                    // +0x10
};

// Composition_SetCurrentMmTask reads the handle at +0x88.
struct DWM_MMTASK
{
    WCHAR szTaskName[64];       // +0x00
    DWORD dwTaskIndex;          // +0x80
    AVRT_PRIORITY priority;     // +0x84
    HANDLE hTask;               // +0x88
};
static_assert(sizeof(DWM_MMTASK) == 0x90, "DWM_MMTASK layout");

// MilCompositionDeviceState: what ProcessDeviceStateChange gets, and the initial value is 1.
namespace MilCompositionDeviceState
{
    enum Enum
    {
        Normal = 0,
        NoDevice = 1,
        Occluded = 2,   // (guess)
    };
}

class CMilWindowManager : public IDwmRedirectionManager
{
public:
    // What both tables hold.
    struct HWND_WINDOW_CONTEXT_MAP_ENTRY
    {
        void *key;                      // +0x00 an HWND or an HSPRITE
        CMilWindowContext *pContext;    // +0x08 a reference
    };

    // The lock of the whole object.
    class CLock
    {
    public:
        CLock() { InitializeCriticalSection(&m_cs); }
        ~CLock() { DeleteCriticalSection(&m_cs); }

        void Enter() { EnterCriticalSection(&m_cs); }
        void Leave() { LeaveCriticalSection(&m_cs); }

        CRITICAL_SECTION m_cs;
    };

    class CGuard
    {
    public:
        explicit CGuard(CLock &lock) : m_lock(lock) { m_lock.Enter(); }
        ~CGuard() { m_lock.Leave(); }

        CGuard(const CGuard &) = delete;
        CGuard &operator=(const CGuard &) = delete;

    private:
        CLock &m_lock;
    };

    CMilWindowManager();

    IDwmWindow *LookupSprite(HSPRITE hSprite) override;
    IDwmWindow *LookupWindow(HWND hwnd) override;

    // ---- Lifetime ----
    HRESULT InitDwm(IDwmRedirectionClient *pClient, HMIL_CONNECTION__ *hConnection, HRESULT (*const pfnCallback)(const MIL_MESSAGE *));
    HRESULT DeInitDwm();
    HRESULT EnsureRootWindow();
    void SetClientChannel(MIL_CHANNEL__ *pChannel);
    HRESULT SetClientRenderTarget(MIL_CHANNEL__ *pChannel, UINT hRenderTarget);
    HRESULT GetChannel(MIL_CHANNEL__ **ppChannel);
    HRESULT LookupContext(HWND hwnd, CMilWindowContext **ppContext);
    HRESULT LookupContext(HSPRITE hSprite, CMilWindowContext **ppContext);

    // ---- Back channel ----
    HRESULT WaitForMultipleObjects(DWORD cHandles, const HANDLE *phHandles, DWORD *pdwIndex);
    HRESULT ProcessBackChannelMessage(const MIL_MESSAGE *pMessage);

    // ---- Flush ----
    HRESULT AsyncFlush(DWORD dwProcessId, IPortMessage *pMessage);
    HRESULT CompleteAsyncFlush(IPortMessage *pMessage, HRESULT hrResult);
    HRESULT QueuePendingWriteToScreenUpdate(MIL_CHANNEL__ *pChannel);
    HRESULT WaitForPendingWriteToScreenUpdates(MIL_CHANNEL__ *pChannel);

    // ---- Scheduling ----
    HRESULT EnableMMCSS(bool fEnable);
    HRESULT PlayingVideo(bool fPlaying);
    HRESULT SetTuningScheme(TUNING_SCHEME scheme, bool fEnable);
    HRESULT LockMemoryAllocations(bool fLock);
    HRESULT RecreateDisplaySet();
    HRESULT ShouldHibernateDwm(bool *pfHibernate);
    HRESULT CaptureScreenBits(int x, int y, int cx, int cy, unsigned __int64 hSection, DXGI_FORMAT *pFormat, void **phSection, LONG *phr);

    // ---- About a window: layers 5 to 9 ----
    HRESULT CreateSprite(HSPRITE hSprite, HWND hwnd, const RECT *prc, UINT flags, const void *pInfo);
    HRESULT DestroySprite(HSPRITE hSprite);
    HRESULT DirtySprite(MILCMD_DWM_REDIRECTION_DIRTYSPRITE *pCommand);
    HRESULT ZOrderSprite(HSPRITE hSprite, HSPRITE hSpriteInsertAfter);
    HRESULT UpdateSprite(HSPRITE hSprite, void *pFlags, void *pInfo, void *pCachedAttributes, HLSURF hSurface, UINT style, DWORD cx, DWORD cy);
    HRESULT ShowSprite(HSPRITE hSprite, int fShow);
    HRESULT NotifyActivationChange(HWND hwnd, int fActive);
    // dwExStyle2: PORT10, OpenDWM's ChildCreate's (0 from Windows 7's).
    HRESULT NotifyChildCreate(HWND hwnd, HWND hwndParent, DWORD dwStyle, DWORD dwExStyle, DWORD dwClassStyle, int fDpiAware, RECT *prc,
                              DWORD dwExStyle2);
    HRESULT NotifyChildLink(HWND hwnd, HWND hwndParent, HWND hwndInsertAfter);
    HRESULT NotifyChildUnlink(HWND hwnd, HWND hwndParent);
    HRESULT NotifyChildDestroy(HWND hwnd);
    HRESULT NotifyChildMoveSize(MILCMD_DWM_REDIRECTION_NOTIFYCHILDMOVESIZE *pCommand);
    HRESULT NotifyChildStyleChange(HWND hwnd, int nIndex, DWORD dwValue);
    HRESULT NotifyChildClipRgnChange(HWND hwnd);
    HRESULT NotifyOwnerChange(HWND hwnd, HWND hwndOwner);
    HRESULT NotifyGhostChange(HWND hwndFirst, HWND hwndSecond);
    HRESULT NotifyExtendFrameIntoClientAreaRequest(HWND hwnd, const MARGINS &margins);
    HRESULT NotifyBlurBehindWindowRequest(HWND hwnd, const DWM_BLURBEHIND *pBlurBehind, const RGNDATA *pRegion);
    HRESULT SetWindowAttribute(HWND hwnd, const MILCMD_DWM_WINDOWATTRIBUTE *pCommand);
    HRESULT DxBindSwapChain(HWND hwnd, unsigned __int64 hSwapChain);
    HRESULT GetDxWindowSharedSurface(DWORD dwProcessId, DWORD dwThreadId, HWND hwnd, LUID luid, HMONITOR hMonitor, UINT flags,
                                     DXGI_FORMAT *pFormat, void **phSurface, unsigned __int64 *puToken, UINT *puEventId);
    HRESULT UpdateDxWindowSharedSurface(DWORD dwProcessId, DWORD dwThreadId, HWND hwnd, unsigned __int64 uToken, UINT flags, const RECT *prc);
    HRESULT UpdateDxWindowRedirBltSurface(DWORD dwProcessId, DWORD dwThreadId, HWND hwnd, LUID luid, HMONITOR hMonitor, void *hSurface,
                                          unsigned __int64 uToken, UINT flags, const RECT *prc);
    HRESULT SetContentHostingInformation(DWORD dwProcessId, DWORD dwThreadId, HWND hwnd, UINT flags);
    HRESULT GetCompositionTimingInfo(DWORD dwProcessId, DWORD dwThreadId, HWND hwnd, _DWM_TIMING_INFO_EX *pInfo);
    HRESULT SetPresentParameters(DWORD dwProcessId, DWORD dwThreadId, HWND hwnd, DWM_PRESENT_PARAMETERS *pParameters);
    HRESULT ModifyFrameDuration(HWND hwnd, int fRelative, int cRefreshes);
    HRESULT SetFrameDuration(HWND hwnd, int cRefreshes);
    HRESULT SFMCreateLogicalSurface(HWND hwnd, HLSURF hSurface);
    HRESULT SFMDestroyLogicalSurface(HWND hwnd);
    HRESULT SFMLogicalSurfaceUpdateClip(HWND hwnd, HLSURF hSurface);
    HRESULT SnapshotWindow(HWND hwnd);
    // PROTOCOL 1.2: our dwmapi wrote the window's Flip3D policy property (RedirectionCommands.h,
    // MILCMD_OPENDWM_FLIP3DPOLICYCHANGE).
    HRESULT Flip3DPolicyChange(HWND hwnd);

    // PORT10: the desktop to show (RedirectionCommands.h, MILCMD_OPENDWM_DESKTOPSWITCH).
    HRESULT DesktopSwitch(HWND hwndDesktop);
    // PROTOCOL 1.5: the desktop's next frame in full (RedirectionCommands.h, MILCMD_OPENDWM_ENABLEDDASUPPORT).
    HRESULT RenderDesktopForDDA();
    // PORT10: OpenDWM's DirectComposition hwnd targets (docs/dcomp-plan.md D2f). The target handle is closed here when
    // it goes nowhere.
    HRESULT CreateDCompTarget(HWND hwnd, bool fTopmost, HANDLE hTarget);
    HRESULT DestroyDCompTarget(HWND hwnd, bool fTopmost);
    HRESULT RegisterSharedThumbnail(HWND hwndDestination, HWND hwndSource, BOOL fDesktop, BOOL fNotify,
                                    const DWM_THUMBNAIL_PROPERTIES &properties, LARGE_INTEGER id, HANDLE hVisual);
    HRESULT RegisterSharedVirtualDesktop(HWND hwndDestination, LARGE_INTEGER id, HANDLE hVisual);   // PORT10: D5b
    // PORT10: OpenDWM's FlipEx content (docs/win10-plan.md section 4). The handle is closed here when it goes nowhere.
    HRESULT DxBindCompositionSurface(HWND hwnd, HANDLE hSurface);
    HRESULT SetWindowDpi(HSPRITE hSprite, const WINDOW_DPI &dpi);      // PORT10: docs/dpi-plan.md
    bool IsOnHiddenDesktop(const CMilWindowContext *pContext) const;
    // PORT10: not in the original (RedirectionCommands.h, c_uOpenDwmAttributeCloaked).
    bool IsCloaked(const CMilWindowContext *pContext) const;
    HRESULT SetCloaked(const CMilWindowContext *pContext, bool fCloaked);
    // PORT10: not in the original (RedirectionCommands.h, c_uOpenDwmAttributeAccentPolicy; docs/accent-plan.md section 5
    // decision 3). Each window's accent policy, all zero for a window with none: a set of all zero forgets the window.
    ACCENT_POLICY GetAccentPolicy(const CMilWindowContext *pContext) const;
    HRESULT SetAccentPolicy(const CMilWindowContext *pContext, const ACCENT_POLICY &policy);
    // PORT10: not in the original (docs/dcomp-plan.md D2f, D2g, D2h). The windows with DirectComposition hwnd targets:
    // which of the two each holds, and, for a child window, the node its own node hangs under (10240 dwmredir keeps both
    // in its CWindowContext: the targets at +0x1D0 and +0x1D8, the ancestor at +0x108 with its flag 0x20; ours keeps
    // Windows 7's layout). A handful at most: the shell's, UWP applications' and pages' windows. And the layered child
    // windows (CMilWindowContext::IsLayeredChild), whose nodes hang the same way, scaled when their DPI is another.
    struct DCompWindow
    {
        const CMilWindowContext *pContext;
        UINT targets;                       // 1 the bottom one, 2 the topmost one
        CMilWindowContext *pAncestor;       // its node hangs under this one's (CMilWindowContext::ConnectChild), or null
        HMIL_RESOURCE hAncestorNode;        // that node, when it was connected
        // PORT10: cached target clip RGNDATA per slot (0 bottom, 1 topmost) and last sent child offset.
        RGNDATA *rgpClipData[2];
        UINT rgcbClipData[2];
        // PORT10: per slot, the target's visible region as win32k reported it last (19041), in window coordinates, or null.
        HRGN rghrgnReported[2];
        bool fHasOffset;
        double lastOffsetX;
        double lastOffsetY;
        HMIL_RESOURCE hScale;               // the node's transform, or 0 at a scale of 1
        double scale;                       // that of hScale
        bool fClientNodeTaken;              // udwm gave its handle of the node up, and has no other yet
    };
    bool HasDCompTargets(const CMilWindowContext *pContext) const;
    const DCompWindow *FindDCompWindow(const CMilWindowContext *pContext) const;
    DCompWindow *FindDCompWindowMutable(const CMilWindowContext *pContext);
    HRESULT SetDCompTarget(const CMilWindowContext *pContext, bool fTopmost, bool fHas);
    HRESULT SetDCompConnection(const CMilWindowContext *pContext, CMilWindowContext *pAncestor, HMIL_RESOURCE hAncestorNode);
    // Returns true if the clip changed (taking ownership of *ppData on change).
    bool UpdateDCompTargetClipCache(const CMilWindowContext *pContext, bool fTopmost, RGNDATA **ppData, UINT cbData);
    HRESULT NotifyDCompTargetRgnChange(HWND hwnd, bool fTopmost, UINT cRects, const RECT *prc);     // PORT10: 19041
    // The windows connected under the context's node, which goes: dwmcore lets them go with it.
    void ForgetDCompConnectionsTo(const CMilWindowContext *pAncestor);
    bool HasDCompConnectionsTo(const CMilWindowContext *pAncestor) const;
    bool IsDCompConnected(const CMilWindowContext *pContext) const;
    bool HasDCompConnections() const;
    UINT GetDCompWindowCount() const { return m_rgDCompWindows.GetCount(); }
    const DCompWindow &GetDCompWindow(UINT i) const { return m_rgDCompWindows[i]; }
    // The context is gone: its entry, and the connections to it.
    void ForgetDCompWindow(const CMilWindowContext *pContext);

    // Per-DX-window cache (only for windows with HasDxContent): avoids recreating identical MIL clip/transform
    // resources and holds win32k's pushed visible region on 19041+ (0x4F000027, fTopmost == false, type 1).
    struct DxWindowState
    {
        const CMilWindowContext *pContext;
        RGNDATA *pClipData;         // last sent DX clip RGNDATA (nullptr when fEmptyClip or unset)
        UINT cbClipData;
        bool fHasClip;              // true when m_hDxClip matches pClipData / fEmptyClip
        bool fEmptyClip;
        bool fHasTransform;         // true when m_hDxTransform matches (lastTransformX, lastTransformY)
        int lastTransformX;
        int lastTransformY;
        HRGN hrgnReported;          // PORT10 (19041+): pushed visible region in window coords, or nullptr
    };
    const DxWindowState *FindDxWindow(const CMilWindowContext *pContext) const;
    DxWindowState *FindDxWindowMutable(const CMilWindowContext *pContext);
    DxWindowState *EnsureDxWindow(const CMilWindowContext *pContext);
    bool MatchesDxClipCache(const CMilWindowContext *pContext, bool fEmpty, const RGNDATA *pData, UINT cbData) const;
    // Takes ownership of *ppData when non-empty.
    void SetDxClipCache(const CMilWindowContext *pContext, bool fEmpty, RGNDATA **ppData, UINT cbData);
    void ClearDxClipCache(const CMilWindowContext *pContext);
    bool MatchesDxTransformCache(const CMilWindowContext *pContext, int x, int y) const;
    void SetDxTransformCache(const CMilWindowContext *pContext, int x, int y);
    void ClearDxTransformCache(const CMilWindowContext *pContext);
    HRGN GetDxReportedRgn(const CMilWindowContext *pContext) const;
    void ClearDxReportedRgn(const CMilWindowContext *pContext);
    void ForgetDxWindow(const CMilWindowContext *pContext);

    // Rigid top-level translation tracking: coalesces ChildMoveSize bursts sent before UpdateSprite into a single
    // move check so multi-child windows with DX/DComp children do not re-validate the subtree per child.
    void ClearRigidTopMove(const CMilWindowContext *pTop = nullptr);
    bool TryMatchRigidTopMove(const CMilWindowContext *pTop, int dx, int dy);
    void MarkRigidTopSpriteUpdated(const CMilWindowContext *pTop, const RECT &rcWindow);
    bool ConsumeRigidTopMoveSize(const CMilWindowContext *pTop, const RECT &rcWindow);

    IDwmRedirectionClient *GetClient() const { return m_pClient; }
    CLock &Lock() { return m_lock; }

private:
    void ProcessDeviceStateChange(MilCompositionDeviceState::Enum state);
    void ProcessSharedSurfaceValidations();
    void SetSharedSurfacesWithDxContentToInvalid();
    static bool AddContext(RTL_GENERIC_TABLE *pTable, void *key, CMilWindowContext *pContext);
    HRESULT AttachSprite(CMilWindowContext *pContext, HSPRITE hSprite, const RECT *prc, UINT flags, const void *pInfo);
    HRESULT AddWindowContextForWindow(CMilWindowContext *pContext, HWND hwnd);
    void RemoveWindowContextForWindow(CMilWindowContext *pContext);
    HRESULT AddWindowContextForSprite(CMilWindowContext *pContext, HSPRITE hSprite);
    void RemoveWindowContextForSprite(CMilWindowContext *pContext);
    HRESULT ApplyMmTask();
    HRESULT RevertMmTask();

    MIL_CHANNEL__ *m_pChannel;                  // +0x08 own channel, created on first use
    HMIL_RESOURCE m_hRenderTarget;              // +0x10
    HMIL_CONNECTION__ *m_hConnection;           // +0x18 a reference
    MIL_CHANNEL__ *m_pClientChannel;            // +0x20
    IDwmRedirectionClient *m_pClient;           // +0x28 never null
    CGenericTableMap<HWND__ *, HWND_WINDOW_CONTEXT_MAP_ENTRY> m_windows;    // +0x30
    CGenericTableMap<HWND__ *, HWND_WINDOW_CONTEXT_MAP_ENTRY> m_sprites;    // +0x78
    IFeedbackReader *m_pFeedbackReader;         // +0xC0 created by the first GetCompositionTimingInfo
    CMilWindowContext *m_pRoot;                 // +0xC8
    CLock m_lock;                               // +0xD0
    DWM_MMTASK m_mmTask;                        // +0xF8
    bool m_fMmcssEnabled;                       // +0x188
    UINT m_cVideos;                             // +0x18C
    HRESULT (*m_pfnCallback)(const MIL_MESSAGE *);  // +0x190
    UINT m_deviceState;                         // +0x198 MilCompositionDeviceState
    AsyncFlushQueue m_flushQueue;               // +0x1A0
    DynArray<UINT> m_rgPendingWrites;           // +0x200 write-to-screen ids not yet answered
    HWND m_hwndShownDesktop;                    // PORT10: not in the original. Null: every desktop (Windows 7)
    DynArray<const CMilWindowContext *> m_rgCloaked;    // PORT10: not in the original. The cloaked windows (none on Windows 7)
    DynArray<DCompWindow> m_rgDCompWindows;     // PORT10: not in the original. FindDCompWindow (none on Windows 7)
    // PORT10: not in the original. The windows with an accent policy (GetAccentPolicy; none on Windows 7): the shell's
    // surfaces (each CoreWindow carries flags 0x400) and the applications that ask, a few dozen at most.
    struct AccentWindow
    {
        const CMilWindowContext *pContext;
        ACCENT_POLICY policy;
    };
    DynArray<AccentWindow> m_rgAccents;
    DynArray<DxWindowState> m_rgDxWindows;      // cached DX clips/transforms and 19041 pushed visrgns
    struct RigidTopMove
    {
        const CMilWindowContext *pTop;
        int dx;
        int dy;
        RECT rcTarget;
        bool fPending;
        bool fSkipTopMove;
    };
    RigidTopMove m_rigidTopMove;

    friend struct CMilWindowManagerLayout;
};

struct CMilWindowManagerLayout
{
    static_assert(offsetof(CMilWindowManager, m_pChannel) == 0x08, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_hConnection) == 0x18, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_pClient) == 0x28, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_windows) == 0x30, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_sprites) == 0x78, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_pFeedbackReader) == 0xC0, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_pRoot) == 0xC8, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_lock) == 0xD0, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_mmTask) == 0xF8, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_fMmcssEnabled) == 0x188, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_cVideos) == 0x18C, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_pfnCallback) == 0x190, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_deviceState) == 0x198, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_flushQueue) == 0x1A0, "CMilWindowManager layout");
    static_assert(offsetof(CMilWindowManager, m_rgPendingWrites) == 0x200, "CMilWindowManager layout");
};

extern CMilWindowManager g_windowManager;       // 0x7FF7199C0D0
