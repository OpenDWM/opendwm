#pragma once

// docs/CMilWindowContext.md: one window (HWND), its win32k sprite (HSPRITE), or both. Every field is at the original's offset.
// Layer 5 has the shadow: identity, tree, attributes, geometry and publication, with the window node. Layer 6 adds GDI content, clips and
// the DX tree as far as a bound swap chain reaches it, layer 7 the shared surface ring, layer 8 the other DX paths.

#include <stddef.h>
#include <dxgiformat.h>

#include "CMILRefCountBase.h"
#include "DynArrayImpl.h"
#include "dwmredir.h"

class CDxSharedHandleManager;
class CMilWindowManager;
struct IDwmRedirectionClient;
struct MILCMD_DWM_WINDOWATTRIBUTE;
struct _DWM_TIMING_INFO_EX;

// m_dwFlags, at +0x18. docs/CMilWindowContext.md says which names are guesses.
namespace WindowContextFlags
{
    enum Enum : DWORD
    {
        Visible = 0x00000001,
        DxConnected = 0x00000002,
        HasSpriteClip = 0x00000004,
        DpiAware = 0x00000008,          // set by the constructor, and then what ChildCreate says
        Foreground = 0x00000010,
        NcStyle = 0x00000020,           // WS_CAPTION in full, or WS_THICKFRAME
        NcRendering = 0x00000040,
        DxChild = 0x00000080,
        IgnoreAlphaChannel = 0x00000100,
        ClipFromWindow = 0x00000200,    // (guess) WindowNode_SetSpriteClip's last argument is its inverse
        ForceIconicInternal = 0x00000400,   // only ever cleared in this binary
        SharedSurfaceInvalid = 0x00000800,
        FlipModelSurface = 0x00001000,
        DeviceBitmap = 0x00002000,
        NeedsContextualizedOpacity = 0x00004000,
        Desktop = 0x00008000,           // a null parent in ChildCreate
        HasSprite = 0x00010000,
        HasDxContent = 0x00020000,
        Win32Window = 0x00040000,
        LogicalSurface = 0x00080000,    // a logical surface is bound (BindLogicalSurface): its image is the node's, and it is clipped
        NcRenderingTold = 0x00100000,   // ours: the window was sent WM_DWMNCRENDERINGCHANGED (SetNcRenderingPolicy)
    };
}

// m_uDxClipMode, at +0x1C4: why the DX clip is polled (IsDxClipRgnPollingRequired), besides a flip model surface and queued present
// parameters, which it also follows.
namespace DxClipMode
{
    enum Enum : UINT
    {
        None = 0,
        Polled = 1,             // a flip model surface (DxBindSwapChain), queued present parameters, or hosted content (0x80000005)
        LogicalSurface = 2,     // BindLogicalSurface: the LogicalSurface flag, not this value, is what the clip reads
    };
}

// GetWindowCompositionInfo's output: bits of WINDOW_COMPOSITION_INFO::dwFlags.
namespace CompositionInfoFlags
{
    enum Enum : DWORD
    {
        NcRenderingExiled = 0x001,
        AllowNCPaint = 0x002,
        NonClientRTLLayout = 0x004,
        ForceIconic = 0x008,
        ExcludedFromLivePreview = 0x010,
        HasIconicBitmap = 0x020,
        TransitionsForceDisabled = 0x040,
        VideoOverlayActive = 0x080,
        ForceActiveWindowAppearance = 0x100,
        DisallowPeek = 0x200,
    };
}

struct WINDOW_COMPOSITION_INFO
{
    DWORD dwFlags;              // +0x00 CompositionInfoFlags
    UINT ncRenderingPolicy;     // +0x04 DWMNCRENDERINGPOLICY
    FLIP3DRENDERPOLICY flip3dPolicy;    // +0x08
    BYTE rgb[12];               // +0x0C
};
static_assert(sizeof(WINDOW_COMPOSITION_INFO) == 24, "WINDOW_COMPOSITION_INFO layout");

class CMilWindowContext : public IDwmWindow, public CMILRefCountBase
{
public:
    static HRESULT Create(CMilWindowContext **ppContext);
    static HRESULT CreateWin32(HWND hwnd, CMilWindowContext **ppContext);

    IDwmWindow *AsWindow() { return this; }
    CMilWindowContext *GetParent() const { return m_pParent; }
    void SetParent(CMilWindowContext *pParent);
    bool IsDesktop() const { return (m_dwFlags & WindowContextFlags::Desktop) != 0; }
    bool IsChildOfDesktop() const { return m_pParent && m_pParent->IsDesktop(); }
    bool HasSprite() const { return (m_dwFlags & WindowContextFlags::HasSprite) != 0; }
    bool HasDxContentFlag() const { return (m_dwFlags & WindowContextFlags::HasDxContent) != 0; }
    HWND GetHwnd() const { return m_hwnd; }
    CMilWindowContext *FindTopLevelAncestor();
    bool IsSynchronizedLayoutInProgress();      // PORT10
    bool MatchesLiveRigidTranslation(int dx, int dy, RECT *prcLive) const;

    // ---- IDwmWindow -----------------------------------------------------------------------------------------------------------
    void SetClientData(void *pv) override;
    void *GetClientData() override;
    HSPRITE GetSpriteHandle() override;
    HWND GetWindowHandle() override;
    DWORD GetStyle() override;
    DWORD GetExStyle() override;
    DWORD GetClsStyle() override;
    bool IsVisible() override;
    void GetRect(RECT *prc) override;
    void GetClientRect(RECT *prc) override;
    void GetContentRect(RECT *prc) override;
    void GetClientMargins(MARGINS *pMargins) override;
    int GetBorderThickness() override;
    bool IsDpiAware() override;
    bool IsForeground() override;
    BYTE GetSourceConstantAlpha() override;
    void GetClientGlassMargins(MARGINS *pMargins) override;
    bool ShouldNcRender() override;
    bool IsNonClientRTLLayout() override;
    bool HasDXContent() override;
    bool HasProtectedContent() override;
    bool IsGDIContentOpaque() override;
    bool ShouldForceIconicRepresentation() override;
    FLIP3DRENDERPOLICY GetFlip3DWindowPolicy() override;
    bool HasIconicBitmap() override;
    bool ShouldForceTransitionsDisabled() override;
    bool IsExcludedFromLivePreview() override;
    bool IsForceActiveWindowAppearance() override;
    bool IsPeekDisallowed() override;
    bool IsDeviceBitmap() override;
    HRESULT GetClientNode(MIL_CHANNEL__ *pChannel, UINT *phNode) override;
    HRESULT GetClientNodeClone(MIL_CHANNEL__ *pChannel, UINT *phNode) override;
    HRESULT GetBlurBehindGeometry(HRGN *phrgn) override;
    HRESULT GetClipGeometry(MIL_CHANNEL__ *pChannel, UINT *phGeometry) override;
    HRESULT GetGDISurface(MIL_CHANNEL__ *pChannel, UINT *phSurface) override;
    void GetSourceModifications(MilSourceModification::FlagsEnum *pFlags, DWORD *pColorKey) override;
    DWORD GetExStyle2() override;
    bool IsRenderForCapture() override;
    bool GetNeedsContextualizedOpacity() override;
    double GetContextualizedOpacity() override;
    bool IsCloaked() override;      // PORT10: not in the original
    ACCENT_POLICY GetAccentPolicy() override;   // PORT10: not in the original
    WINDOW_DPI GetDpi() override { return m_dpi; }      // PORT10: not in the original

    // ---- Tree -------------------------------------------------------------------------------------------------------------------
    HRESULT InsertChild(CMilWindowContext *pChild, CMilWindowContext *pSibling, int fAtEnd);
    HRESULT RemoveChild(CMilWindowContext *pChild);
    BOOL VerifyLinked();

    // ---- Lifecycle --------------------------------------------------------------------------------------------------------------
    void ResetSpriteAttributes();
    HRESULT ResetSpriteObjects();
    HRESULT ReleaseResources();
    HRESULT EnsureWindowRootNode();
    HRESULT DetachWindowNode();
    // PORT10: OpenDWM's DirectComposition hwnd targets (docs/dcomp-plan.md D2f): handed to dwmcore on the window's node.
    // The handle is dwmcore's once sent, closed here otherwise.
    HRESULT AttachDCompTarget(bool fTopmost, HANDLE hTarget);
    HRESULT DetachDCompTarget(bool fTopmost);
    HRESULT RefreshDCompTargetClip(MIL_CHANNEL__ *pChannel);
    HRESULT SendDCompTargetClip(MIL_CHANNEL__ *pChannel, bool fTopmost);
    HRESULT RefreshDCompTargetClipAndCommit();
    // PORT10: a child window's node with targets hangs under its visual ancestor's (docs/dcomp-plan.md D2h; 10240's
    // UnlinkSubtree): the subtree's nodes that hang elsewhere let go, before it leaves its parent.
    HRESULT DisconnectSubtree(MIL_CHANNEL__ *pChannel);
    // A window without a redirection bitmap (WS_EX_NOREDIRECTIONBITMAP, from Windows 8 on) has no surface.
    bool HasNoRedirectionBitmap() { return (GetExStyle() & 0x00200000) != 0; }     // WS_EX_NOREDIRECTIONBITMAP
    HRESULT UpdateSpriteHandle(HSPRITE hSprite);

    // What the manager writes while it builds a context.
    void SetCreateWindowAttributes(int fDpiAware, const RECT *prc, DWORD dwStyle, DWORD dwExStyle, DWORD dwClassStyle,
                                   DWORD dwExStyle2);
    void SetCreateSpriteAttributes(const RECT *prc, const void *pInfo, UINT flags);
    void MarkDesktop() { m_dwFlags |= WindowContextFlags::Desktop; }
    void SetVisible(int fVisible);
    void ClearVisible() { m_dwFlags &= ~WindowContextFlags::Visible; }

    // ---- Notifications ----------------------------------------------------------------------------------------------------------
    HRESULT NotifyCreateWindow();
    HRESULT NotifyCreateSprite();
    HRESULT NotifyDestroy();
    HRESULT NotifyShow();
    HRESULT NotifyMoveSize();
    HRESULT NotifyClientRectChange();
    HRESULT NotifyClientGlassChange();
    HRESULT NotifyZorder(CMilWindowContext *pInsertAfter);
    HRESULT NotifyActivationChange(int fActive);
    HRESULT NotifyStyleChange(int nIndex, DWORD dwValue);
    HRESULT OnStyleChanged();
    HRESULT NotifyAlphaChange();
    HRESULT NotifyDXContentChange();
    HRESULT NotifyGDISurfaceChange();
    HRESULT NotifyParametrizedRendering();
    HRESULT NotifyProtectionChange(bool fProtected);
    HRESULT NotifyGhostChange(CMilWindowContext *pSource);

    // ---- Attributes -------------------------------------------------------------------------------------------------------------
    HRESULT SetWindowAttribute(const MILCMD_DWM_WINDOWATTRIBUTE *pCommand);
    HRESULT EnableNcRendering(bool fEnable, bool fNotifyStyle);
    void PostNcRenderingChanged(bool fEnable);
    HRESULT UpdateNcRenderingState();
    HRESULT SetNcRenderingExiled(bool f);
    HRESULT SetNcRenderingPolicy(UINT policy);
    HRESULT SetTransitionsForceDisabled(bool f);
    HRESULT SetAllowNCPaint(bool f);
    HRESULT SetNonClientRTLLayout(bool f);
    HRESULT SetForceIconicRepresentation(bool f);
    HRESULT SetForceIconicRepresentationInternal();
    HRESULT SetFlip3DPolicy(FLIP3DRENDERPOLICY policy);
    HRESULT RefreshFlip3DPolicyProperty();     // PROTOCOL 1.2: not in the original
    HRESULT SetHasIconicBitmap(bool f);
    HRESULT SetExcludedFromLivePreview(bool f);
    HRESULT SetForceActiveWindowAppearance(bool f);
    HRESULT SetDisallowPeek(bool f);
    HRESULT SetCloaked(bool f);     // PORT10: not in the original
    HRESULT SetAccentPolicy(const ACCENT_POLICY &policy);   // PORT10: not in the original
    bool IsLayeredChild();                      // PORT10: not in the original (docs/dpi-plan.md step 5)
    HRESULT SetDpi(const WINDOW_DPI &dpi);      // PORT10: not in the original (docs/dpi-plan.md)
    HRESULT SetVideoOverlayActive(bool f);
    HRESULT WinUpdateExtendFrameIntoClientAreaRequest(const MARGINS &margins);
    HRESULT WinUpdateBlurBehindWindowRequest(const DWM_BLURBEHIND *pBlurBehind);

    // ---- Geometry ---------------------------------------------------------------------------------------------------------------
    bool UpdateClientRect(const RECT *prc);
    HRESULT UpdateContentMargins(const MARGINS &margins, int iBorderThickness, bool *pfChanged = nullptr);
    void SetWindowRect(const RECT &rc) { m_rcWindow = rc; }
    // Pure-translation fast path and DX/DComp subtree state queries.
    static bool IsRigidRectTranslation(const RECT &rcOldWindow, const RECT &rcNewWindow,
                                       const RECT &rcOldClient, const RECT &rcNewClient)
    {
        return (rcNewWindow.right - rcNewWindow.left) == (rcOldWindow.right - rcOldWindow.left) &&
            (rcNewWindow.bottom - rcNewWindow.top) == (rcOldWindow.bottom - rcOldWindow.top) &&
            (rcNewClient.left - rcNewWindow.left) == (rcOldClient.left - rcOldWindow.left) &&
            (rcNewClient.top - rcNewWindow.top) == (rcOldClient.top - rcOldWindow.top) &&
            (rcNewClient.right - rcNewClient.left) == (rcOldClient.right - rcOldClient.left) &&
            (rcNewClient.bottom - rcNewClient.top) == (rcOldClient.bottom - rcOldClient.top);
    }
    bool HasDxContentInSubtree() const;
    bool HasDxOrDCompInSubtree() const;
    bool HasUntrackedSubtreeClips() const;
    bool AreSubtreeStatesReadyForRigidMove();
    HRESULT RefreshDxClipAndCommit();

    // ---- Content ------------------------------------------------------------------------------------------------------------------
    HRESULT UpdateSprite(UINT *pFlags, const void *pInfo, void *pCachedAttributes, HLSURF hSurface, UINT style, DWORD cx, DWORD cy);
    HRESULT DirtySprite(ULONG flags, unsigned __int64 token);
    HRESULT UpdateChildClipRgn();
    HRESULT DxBindSwapChain(unsigned __int64 hSwapChain);
    // PORT10: OpenDWM's FlipEx content (docs/win10-plan.md section 4): the handle is dwmcore's once sent, closed here
    // otherwise.
    HRESULT DxBindCompositionSurface(HANDLE hSurface);

    // ---- The shared surface ring (layer 7) ------------------------------------------------------------------------------------
    HRESULT GetSharedSurfaceHandle(DWORD dwProcessId, DWORD dwThreadId, LUID luidAdapter, HMONITOR hMonitor, UINT flags, DXGI_FORMAT *pFormat,
                                   void **phSurface, unsigned __int64 *puUpdate);
    HRESULT UpdateSharedSurface(DWORD dwProcessId, DWORD dwThreadId, unsigned __int64 uUpdate, UINT flags, const RECT *prcDirty);
    HRESULT ReadyForDx(MIL_CHANNEL__ *pChannel);
    HRESULT DxResizeMove(MIL_CHANNEL__ *pChannel, DXGI_FORMAT *pFormat);
    HRESULT GetCompositionTimingInfo(_DWM_TIMING_INFO_EX *pInfo);

    // ---- The other DX paths (layer 8) ---------------------------------------------------------------------------------------------
    HRESULT UpdateRedirBltSurface(DWORD dwProcessId, DWORD dwThreadId, LUID luidAdapter, HMONITOR hMonitor, void *hSurface, unsigned __int64 uToken,
                                  UINT flags, const RECT *prcDirty);
    HRESULT SetContentHostingInformation(UINT flags);
    HRESULT BindLogicalSurface(HLSURF hSurface);
    HRESULT UnBindLogicalSurface();
    HRESULT LogicalSurfaceUpdateClip();
    HRESULT SetPresentParameters(DWM_PRESENT_PARAMETERS *pParameters);
    HRESULT ModifyFrameDuration(int fRelative, int cRefreshes);
    HRESULT SetFrameDuration(int cRefreshes);

    // ---- Later layers -----------------------------------------------------------------------------------------------------------
    HRESULT DxValidate(bool fFromParent = true);
    HRESULT DxValidateSubtree(MIL_CHANNEL__ *pChannel);
    void ValidateDxSharedSurface();
    UINT64 GetVideoMemory();
    void MarkSharedSurfaceInvalid() { m_dwFlags |= WindowContextFlags::SharedSurfaceInvalid; }

private:
    friend struct CMilWindowContextLayout;
    friend struct CMilWindowContextTestAccess;

    CMilWindowContext();
    ~CMilWindowContext() override;

    IDwmRedirectionClient *GetDwmRedirectionClient();
    HRESULT GetChannel(MIL_CHANNEL__ **ppChannel);
    CMilWindowContext *FindTopLayeredChild();   // PORT10
    CMilWindowContext *GetZorderNeighbour(CMilWindowContext *pInsertAfter);     // PORT10
    bool HasWindowMovedOn();                    // PORT10
    bool ComputeNcRendering() const;
    bool UsesNcFrameByDefault() const;
    HRESULT UpdateSurfaceOffsets();
    bool UpdatePixelFormat();
    bool UpdateIgnoreAlphaChannel();
    void ChooseSurfacePixelFormat(DXGI_FORMAT *pFormat);
    HRESULT UpdatePixelFormatAndIgnoreAlpha();  // PORT10: not in the original
    bool HasAccent();                           // PORT10: not in the original
    BOOL HasDxClip();
    HRESULT RefreshNodeProperties(MIL_CHANNEL__ *pChannel, bool fImages);
    HRESULT ReleaseOutstandingSharedSurface(MIL_CHANNEL__ *pChannel);
    HRESULT DestroySharedHandleManager(MIL_CHANNEL__ *pChannel);
    HRESULT EnsureSharedHandleManager(MIL_CHANNEL__ *pChannel, DXGI_FORMAT *pFormat, SharedDisplaySurfaceFlags flags);
    HRESULT InternalGetSharedSurfaceHandle(MIL_CHANNEL__ *pChannel, DWORD dwProcessId, DWORD dwThreadId, LUID luidAdapter, HMONITOR hMonitor,
                                           UINT flags, DXGI_FORMAT *pFormat, void **phSurface, unsigned __int64 *puUpdate);
    HRESULT ChooseBltModelSurfacePixelFormat(DXGI_FORMAT *pFormat);
    HRESULT DxRecreateSurface(MIL_CHANNEL__ *pChannel, UINT cx, UINT cy, DXGI_FORMAT format);
    HRESULT SetPresentParametersInternal(MIL_CHANNEL__ *pChannel, DWM_PRESENT_PARAMETERS *pParameters);
    void ForceVistaBlt();

    // Sprite content
    void SetRedirectionStyle(UINT style);
    HRESULT CreateSurface(MIL_CHANNEL__ *pChannel, DXGI_FORMAT format, bool fSetImage);
    HRESULT RecreateSurface(MIL_CHANNEL__ *pChannel, bool fNew, bool fComplete = false);
    HRESULT SetGDISpriteImage(MIL_CHANNEL__ *pChannel, bool fNotify, bool fForce);

    // Clips
    HRESULT CreateEmptyClipRegion(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE *phGeometry);
    HRESULT GetClipRegion(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE *phGeometry);
    HRESULT RefreshSpriteClip(MIL_CHANNEL__ *pChannel);
    HRESULT RefreshSpriteClipAndNodeProperties(MIL_CHANNEL__ *pChannel);

    // The DX tree
    BOOL IsDxClipRgnPollingRequired() const;
    bool IsDestroyingTopLevelAncestor();
    HRESULT RefreshDxClip(MIL_CHANNEL__ *pChannel, bool *pfChanged);
    HRESULT GetWindowVisibleRegion(HRGN *phrgn);
    HRESULT DxCreateClip(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE *phClip);
    void DxUpdateRects();
    void GetDxOffset(int *px, int *py);
    HRESULT RefreshTransform(MIL_CHANNEL__ *pChannel);
    HRESULT DxConnectChild(MIL_CHANNEL__ *pChannel);
    HRESULT DxDisconnectChild(MIL_CHANNEL__ *pChannel);
    void DxClientGlassUpdated();

    // PORT10: DirectComposition targets on child windows (docs/dcomp-plan.md D2h; 10240 dwmredir's ConnectChild family).
    CMilWindowContext *CalcVisualAncestor();
    CMilWindowContext *FindDxHost();
    double GetChildScale(const CMilWindowContext *pAncestor) const;
    HRESULT RefreshChildScale(MIL_CHANNEL__ *pChannel, const CMilWindowContext *pAncestor);
    UINT CountConnectedWindows();
    HRESULT ConnectChild(MIL_CHANNEL__ *pChannel);
    HRESULT DisconnectChild(MIL_CHANNEL__ *pChannel);
    // PORT10: docs/dpi-plan.md. user32 answers this process in pixels; these in the window's coordinates, the messages'.
    const WINDOW_DPI &FindDpi() const;
    BOOL ReadWindowRect(RECT *prc) const;
    void ReadClientRect(RECT *prc) const;
    HRESULT RefreshChildOffset(MIL_CHANNEL__ *pChannel, CMilWindowContext *pAncestor, bool fUseCache = true);
    HRESULT RefreshChildPlacement(MIL_CHANNEL__ *pChannel, CMilWindowContext *pAncestor);
    HRESULT ValidateDCompChild(MIL_CHANNEL__ *pChannel);
    HRESULT CloneConnectedWindows(MIL_CHANNEL__ *pChannel, const CMilWindowContext *pAncestor, HMIL_RESOURCE hClone,
                                  UINT *pIndex);
    HRESULT ConnectDxRedirectionResource();

    DWORD m_dwFlags;                            // +0x18 WindowContextFlags
    CMilWindowContext *m_pParent;               // +0x20
    DynArray<CMilWindowContext *> m_rgChildren; // +0x28 count at +0x40
    RECT m_rcWindow;                            // +0x48
    RECT m_rcClient;                            // +0x58
    MARGINS m_marginsContent;                   // +0x68
    int m_iBorderThickness;                     // +0x78
    DWORD m_dwStyle;                            // +0x7C
    DWORD m_dwExStyle;                          // +0x80
    DWORD m_dwClassStyle;                       // +0x84
    DWORD m_dwExStyle2;                         // +0x88
    HMIL_RESOURCE m_hGdiSprite;                 // +0x8C
    HMIL_RESOURCE m_hDxImage;                   // +0x90 flip chain, or blt redirection surface
    HMIL_RESOURCE m_hFlipModelSurface;          // +0x94
    DXGI_FORMAT m_format;                       // +0x98
    DXGI_FORMAT m_formatDx;                     // +0x9C
    UINT m_uSpriteFlags;                        // +0xA0 _DWMREDIR_SPRITEFLAGS
    UINT m_rguCachedAttributes[3];              // +0xA4 _SpriteCachedAttributes, with the source constant alpha at +0xAA
    HMIL_RESOURCE m_hLogicalSurfaceImage;       // +0xB0
    BYTE m_rgbB4[4];                            // +0xB4
    HWND m_hwnd;                                // +0xB8
    HSPRITE m_hSprite;                          // +0xC0
    HLSURF m_hSurface;                          // +0xC8
    UINT m_uRedirectionStyle;                   // +0xD0
    UINT m_cxSurface;                           // +0xD4
    UINT m_cySurface;                           // +0xD8
    BYTE m_rgbDC[4];                            // +0xDC
    CMilWindowManager *m_pManager;              // +0xE0
    HMIL_RESOURCE m_hSpriteClip;                // +0xE8
    HMIL_RESOURCE m_hDxClip;                    // +0xEC
    HMIL_RESOURCE m_hDxTransform;               // +0xF0 (guess)
    UINT m_cxDx;                                // +0xF4 the size of the DX image at +0x90
    UINT m_cyDx;                                // +0xF8
    HMIL_RESOURCE m_hNode;                      // +0xFC
    HMIL_RESOURCE m_hSecondResource;            // +0x100 (guess)
    BYTE m_rgb104[4];                           // +0x104
    CMilWindowContext *m_pDxHost;               // +0x108 the top-level host of a DX child
    DynArray<CMilWindowContext *> m_rgDxChildren;   // +0x110 count at +0x128
    RECT m_rcPreviousDxImage;                   // +0x130 the window rectangle when +0x140 was handed out: written, never read
    HMIL_RESOURCE m_hPreviousDxImage;           // +0x140 the last surface updated: the flip chain the frame durations go to
    RECT m_rcOutstanding;                       // +0x144 the window rectangle when +0x164 was handed out
    BYTE m_rgb154[0x10];                        // +0x154
    HMIL_RESOURCE m_hOutstandingSurface;        // +0x164
    DWORD m_dwOutstandingThread;                // +0x168 the client thread that asked for it
    DWORD m_dwSyncLayoutStart;                  // +0x16C PORT10: when m_syncLayout became InProgress (padding in the original)
    MARGINS m_marginsGlass;                     // +0x170
    BOOL m_fBlurBehind;                         // +0x180
    // +0x184 PROTOCOL 1.2: the window's Flip3D policy property, our dwmapi's (padding in the original). Ahead of
    // m_compositionInfo's, win32k's, when not the default (GetFlip3DWindowPolicy).
    FLIP3DRENDERPOLICY m_flip3dPolicyProperty;
    HRGN m_hrgnBlurBehind;                      // +0x188
    WINDOW_COMPOSITION_INFO m_compositionInfo;  // +0x190 win32k's
    void *m_pClientData;                        // +0x1A8
    DWM_PRESENT_PARAMETERS *m_pPresentParameters;   // +0x1B0 a copy of the last parameters with fQueue set
    CDxSharedHandleManager *m_pSharedHandleManager;     // +0x1B8
    bool m_fPlayingVideo;                       // +0x1C0
    bool m_fRecreateManager;                    // +0x1C1 set when the flip chain answers present parameters with 0x08980004
    // +0x1C2 PORT10: a top-level window's synchronized resize (UpdateSprite; padding in the original).
    enum SyncLayout : BYTE { SyncLayoutNone, SyncLayoutInProgress, SyncLayoutEnding };
    SyncLayout m_syncLayout;
    BYTE m_rgb1C3[1];                           // +0x1C3
    UINT m_uDxClipMode;                         // +0x1C4 DxClipMode: why the DX clip is polled
    WINDOW_DPI m_dpi;                           // +0x1C8 PORT10: not in the original; all zero until win32k says it
};

struct CMilWindowContextLayout
{
    static_assert(sizeof(CMilWindowContext) == 496, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_dwFlags) == 0x18, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_pParent) == 0x20, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_rgChildren) == 0x28, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_rcWindow) == 0x48, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_marginsContent) == 0x68, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_dwStyle) == 0x7C, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_hGdiSprite) == 0x8C, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_uSpriteFlags) == 0xA0, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_hLogicalSurfaceImage) == 0xB0, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_hwnd) == 0xB8, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_hSurface) == 0xC8, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_pManager) == 0xE0, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_hSpriteClip) == 0xE8, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_cxDx) == 0xF4, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_hNode) == 0xFC, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_pDxHost) == 0x108, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_rgDxChildren) == 0x110, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_rcPreviousDxImage) == 0x130, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_hPreviousDxImage) == 0x140, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_rcOutstanding) == 0x144, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_hOutstandingSurface) == 0x164, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_dwOutstandingThread) == 0x168, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_marginsGlass) == 0x170, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_flip3dPolicyProperty) == 0x184, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_hrgnBlurBehind) == 0x188, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_compositionInfo) == 0x190, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_pClientData) == 0x1A8, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_pPresentParameters) == 0x1B0, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_pSharedHandleManager) == 0x1B8, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_fPlayingVideo) == 0x1C0, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_fRecreateManager) == 0x1C1, "CMilWindowContext layout");
    static_assert(offsetof(CMilWindowContext, m_uDxClipMode) == 0x1C4, "CMilWindowContext layout");
};
