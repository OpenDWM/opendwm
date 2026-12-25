#pragma once

// dwmredir.dll interfaces as seen from udwm. Slot order and signatures come from dwmredir's symbols
// (CMilWindowContext, CMilWindowManager) and udwm's decorated CWindowList methods; both sides of these
// vtables are binary contracts (docs/CWindowData.md "IDwmWindow", docs/CWindowList.md).

#include "milcore.h"
#include <dwmapi.h>

// HSPRITE (the win32k sprite handle) is declared by minwindef.h.

// winuser.h maps CreateWindow to CreateWindowW; the interface method has the plain name.
#undef CreateWindow

struct _REMOTE_PORT_VIEW;

namespace MilSourceModification
{
    enum FlagsEnum : UINT
    {
        None = 0,
        ColorKey = 2,   // the layered window's colour key is in use (CWindowData+0x108 bit 1)
    };
}

// The DWMWA_FLIP3D_POLICY values.
enum FLIP3DRENDERPOLICY : UINT
{
    FLIP3D_POLICY_DEFAULT = 0,
    FLIP3D_POLICY_EXCLUDEBELOW = 1,
    FLIP3D_POLICY_EXCLUDEABOVE = 2,
};

// PORT10: not in Windows 7. A window's accent policy (docs/accent-plan.md sections 2, 3): win32k's ACCENT_POLICY, as later
// builds keep it at +8 of a window's composition info and send it (10240: attribute 19; OpenDWM's attribute 0x50 here).
// All zero is no accent; Windows 7 never has one.
struct ACCENT_POLICY
{
    DWORD dwState;          // +0x00 0 none, 1 an opaque fill, 2 a fill at the colour's alpha, 3 a blur of what is behind;
                            //       19041: 4 acrylic, 5 the host backdrop, 6 none (docs/accent-plan.md section 9)
    DWORD dwFlags;          // +0x04 2 the colour is the application's (for 3: a tint), 0x10 clipped to the window region
    DWORD dwColor;          // +0x08 0xAABBGGRR
    DWORD dwAnimationId;    // +0x0C
};
static_assert(sizeof(ACCENT_POLICY) == 16, "ACCENT_POLICY layout");

// PORT10: not in Windows 7. How the DWM scales and places a window, and the DPI its frame is drawn for (docs/dpi-plan.md
// section 4): win32k's, as OpenDWM's window DPI message carries it (dwmredir's RedirectionCommands.h). A window's
// coordinates are win32k's messages'; on the screen, a point of it is (pt - ptLogical) * scale + ptPhysical.
#pragma pack(push, 4)
struct WINDOW_DPI
{
    enum : UINT
    {
        UniformSpace = 1,   // the display's coordinates scale as a whole: the origins do not count
        ChildBoundary = 4,  // a child window of another DPI than its parent's
    };

    double scale;           // +0x00 0: not known (always on Windows 7): the session's
    UINT dpiFrame;          // +0x08 0 likewise
    POINT ptLogical;        // +0x0C the origin of the window's monitor in the window's coordinates
    POINT ptPhysical;       // +0x14 and in pixels
    UINT dpiWindow;         // +0x1C 0: a per-monitor window
    UINT flags;             // +0x20

    bool HasOrigins() const { return scale != 0.0 && !(flags & UniformSpace); }
};
#pragma pack(pop)
static_assert(sizeof(WINDOW_DPI) == 36, "WINDOW_DPI layout");

// dwmredir's CMilWindowContext: one window (HWND) and its win32k sprite (HSPRITE).
struct __declspec(novtable) IDwmWindow
{
    virtual void SetClientData(void *pv) = 0;                                       // +0x00
    virtual void *GetClientData() = 0;                                              // +0x08
    virtual HSPRITE GetSpriteHandle() = 0;                                          // +0x10
    virtual HWND GetWindowHandle() = 0;                                             // +0x18
    virtual DWORD GetStyle() = 0;                                                   // +0x20
    virtual DWORD GetExStyle() = 0;                                                 // +0x28
    virtual DWORD GetClsStyle() = 0;                                                // +0x30
    virtual bool IsVisible() = 0;                                                   // +0x38
    virtual void GetRect(RECT *prc) = 0;                                            // +0x40
    virtual void GetClientRect(RECT *prc) = 0;                                      // +0x48
    virtual void GetContentRect(RECT *prc) = 0;                                     // +0x50
    virtual void GetClientMargins(MARGINS *pMargins) = 0;                           // +0x58
    virtual int GetBorderThickness() = 0;                                           // +0x60
    virtual bool IsDpiAware() = 0;                                                  // +0x68
    virtual bool IsForeground() = 0;                                                // +0x70
    virtual BYTE GetSourceConstantAlpha() = 0;                                      // +0x78
    virtual void GetClientGlassMargins(MARGINS *pMargins) = 0;                      // +0x80
    virtual bool ShouldNcRender() = 0;                                              // +0x88
    virtual bool IsNonClientRTLLayout() = 0;                                        // +0x90
    virtual bool HasDXContent() = 0;                                                // +0x98
    virtual bool HasProtectedContent() = 0;                                         // +0xA0
    virtual bool IsGDIContentOpaque() = 0;                                          // +0xA8
    virtual bool ShouldForceIconicRepresentation() = 0;                             // +0xB0
    virtual FLIP3DRENDERPOLICY GetFlip3DWindowPolicy() = 0;                         // +0xB8
    virtual bool HasIconicBitmap() = 0;                                             // +0xC0
    virtual bool ShouldForceTransitionsDisabled() = 0;                              // +0xC8
    virtual bool IsExcludedFromLivePreview() = 0;                                   // +0xD0
    virtual bool IsForceActiveWindowAppearance() = 0;                               // +0xD8
    virtual bool IsPeekDisallowed() = 0;                                            // +0xE0
    virtual bool IsDeviceBitmap() = 0;                                              // +0xE8
    virtual HRESULT GetClientNode(MIL_CHANNEL__ *pChannel, UINT *phNode) = 0;       // +0xF0
    virtual HRESULT GetClientNodeClone(MIL_CHANNEL__ *pChannel, UINT *phNode) = 0;  // +0xF8
    virtual HRESULT GetBlurBehindGeometry(HRGN *phrgn) = 0;                         // +0x100
    virtual HRESULT GetClipGeometry(MIL_CHANNEL__ *pChannel, UINT *phGeometry) = 0; // +0x108
    virtual HRESULT GetGDISurface(MIL_CHANNEL__ *pChannel, UINT *phSurface) = 0;    // +0x110
    virtual void GetSourceModifications(MilSourceModification::FlagsEnum *pFlags, DWORD *pColorKey) = 0; // +0x118
    virtual DWORD GetExStyle2() = 0;                                                // +0x120
    virtual bool IsRenderForCapture() = 0;                                          // +0x128
    virtual bool GetNeedsContextualizedOpacity() = 0;                               // +0x130
    virtual double GetContextualizedOpacity() = 0;                                  // +0x138
    // PORT10: not in Windows 7's interface. 10240's has it (dwmredir CWindowContext::IsCloaked 0x1800062C0, at +0x108 of
    // its own layout); here it comes after Windows 7's slots, which keep their places. Called only off Windows 7
    // (CWindowList::SyncWindowData, CloakChange): Windows 7's dwmredir lacks the slot.
    virtual bool IsCloaked() = 0;                                                   // +0x140
    // PORT10: not in Windows 7's interface. 10240's has it (dwmredir CWindowContext::GetAccentPolicy 0x18000EBB0); after
    // OpenDWM's IsCloaked. The window's last accent policy, all 16 bytes; all zero for none. Called only off Windows 7,
    // whose dwmredir lacks the slot.
    virtual ACCENT_POLICY GetAccentPolicy() = 0;                                    // +0x148
    // PORT10: not in Windows 7's interface (19041 dwmredir CWindowContext::GetDpiInfo). All zero until win32k says it.
    virtual WINDOW_DPI GetDpi() = 0;                                                // +0x150
};

// dwmredir's CMilWindowManager.
struct __declspec(novtable) IDwmRedirectionManager
{
    virtual IDwmWindow *LookupSprite(HSPRITE hSprite) = 0;  // +0x00
    virtual IDwmWindow *LookupWindow(HWND hwnd) = 0;        // +0x08
};

enum DWMCMD : UINT;

// The notification sink dwmredir calls (implemented by CWindowList). No virtual destructor: CWindowList's
// destructor comes after these 35 slots and OpenDWM's four.
struct __declspec(novtable) IDwmRedirectionClient
{
    virtual HRESULT CreateWindow(IDwmWindow *pWindow) = 0;                                          // +0x00
    virtual HRESULT DestroyWindow(IDwmWindow *pWindow) = 0;                                         // +0x08
    virtual HRESULT CreateSprite(IDwmWindow *pWindow) = 0;                                          // +0x10
    virtual HRESULT DestroySprite(IDwmWindow *pWindow) = 0;                                         // +0x18
    virtual HRESULT ShowHide(IDwmWindow *pWindow) = 0;                                              // +0x20
    virtual HRESULT MoveSize(IDwmWindow *pWindow) = 0;                                              // +0x28
    virtual HRESULT ZOrder(IDwmWindow *pWindow, IDwmWindow *pInsertAfter) = 0;                      // +0x30
    virtual HRESULT ReparentingFromDesktop(IDwmWindow *pWindow) = 0;                                // +0x38
    virtual HRESULT StyleChange(IDwmWindow *pWindow) = 0;                                           // +0x40
    virtual HRESULT OwnerChange(IDwmWindow *pWindow, IDwmWindow *pOwner) = 0;                       // +0x48
    virtual HRESULT ClientMarginsChange(IDwmWindow *pWindow) = 0;                                   // +0x50
    virtual HRESULT ClientGlassChange(IDwmWindow *pWindow) = 0;                                     // +0x58
    virtual HRESULT ActivationChange(IDwmWindow *pWindow) = 0;                                      // +0x60
    virtual HRESULT AlphaChange(IDwmWindow *pWindow) = 0;                                           // +0x68
    virtual HRESULT BlurBehindChange(IDwmWindow *pWindow, const DWM_BLURBEHIND *pBlurBehind) = 0;   // +0x70
    virtual HRESULT ClipChange(IDwmWindow *pWindow) = 0;                                            // +0x78
    virtual HRESULT DXContentChange(IDwmWindow *pWindow) = 0;                                       // +0x80
    virtual HRESULT ContentProtectionChange(IDwmWindow *pWindow) = 0;                               // +0x88
    virtual HRESULT GDISurfaceChange(IDwmWindow *pWindow) = 0;                                      // +0x90
    virtual HRESULT GhostChange(IDwmWindow *pWindow) = 0;                                           // +0x98
    virtual HRESULT ForceIconicRepresentationChange(IDwmWindow *pWindow) = 0;                       // +0xA0
    virtual HRESULT Flip3DWindowPolicyChange(IDwmWindow *pWindow) = 0;                              // +0xA8
    virtual HRESULT ForceDisconnectClientNode(IDwmWindow *pWindow) = 0;                             // +0xB0
    virtual HRESULT HasIconicBitmapChange(IDwmWindow *pWindow) = 0;                                 // +0xB8
    virtual HRESULT TransitionsForceDisabledChange(IDwmWindow *pWindow) = 0;                        // +0xC0
    virtual HRESULT LivePreviewExcludeChange(IDwmWindow *pWindow) = 0;                              // +0xC8
    virtual HRESULT ForceActiveWindowAppearanceChange(IDwmWindow *pWindow) = 0;                     // +0xD0
    virtual HRESULT DisallowPeekChange(IDwmWindow *pWindow) = 0;                                    // +0xD8
    virtual HRESULT GetWindowBounds(HWND hwnd, RECT *prc) = 0;                                      // +0xE0
    virtual HRESULT GetClientVideoMemory(IDwmWindow *pWindow, unsigned __int64 *pcb) = 0;           // +0xE8
    virtual HRESULT ProcessAsyncDwmMessage(DWMCMD cmd, const void *pv, UINT cb, bool fRemote) = 0;  // +0xF0
    virtual HRESULT ProcessSyncDwmMessage(DWMCMD cmd, void *pv, UINT cb, bool fRemote, DWORD dwProcessId,
                                          const _REMOTE_PORT_VIEW *pView, LONG *pResult, UINT *pcbReply) = 0; // +0xF8
    virtual HRESULT ProcessBackChannelMessage(const MIL_MESSAGE *pMessage) = 0;                     // +0x100
    virtual HRESULT UpdateScene() = 0;                                                              // +0x108
    virtual HRESULT ParametrizedRenderingChange(IDwmWindow *pWindow) = 0;                           // +0x110
    // PORT10: not in Windows 7's interface (10240 udwm CWindowList::CloakChange 0x18002AA20, whose two other arguments are
    // for child layered windows, which this stack does not have). After Windows 7's slots; OpenDWM's dwmredir calls it
    // for a cloak message only, which Windows 7 never sends.
    virtual HRESULT CloakChange(IDwmWindow *pWindow) = 0;                                           // +0x118
    // PORT10: not in Windows 7's interface (10240 udwm CWindowList::RegisterSharedThumbnailVisual 0x18002BF40, which takes
    // the visual as a handle on dwmredir's channel). A thumbnail of hwndSource that hwndDestination's application shows in
    // its DirectComposition tree, through the shared visual hVisual (a handle of this process, the client's to close or
    // to hand to dwmcore, whatever the result). Called only for OpenDWM's c_uOpenDwmRegisterSharedThumbnail.
    virtual HRESULT RegisterSharedThumbnailVisual(HWND hwndDestination, HWND hwndSource, BOOL fDesktop, BOOL fNotify,
                                                  const DWM_THUMBNAIL_PROPERTIES &properties, LARGE_INTEGER id,
                                                  HANDLE hVisual) = 0;                              // +0x120
    // PORT10: not in Windows 7's interface (10240 udwm CWindowList::RegisterSharedVirtualDesktopVisual 0x180079460). A
    // virtual desktop of hwndDestination's desktop that its application shows in its DirectComposition tree, through the
    // shared visual hVisual (as RegisterSharedThumbnailVisual's: the client's to close or to hand to dwmcore). Called only
    // for OpenDWM's c_uOpenDwmRegisterSharedVirtualDesktop.
    virtual HRESULT RegisterSharedVirtualDesktopVisual(HWND hwndDestination, LARGE_INTEGER id,
                                                       HANDLE hVisual) = 0;                         // +0x128
    // PORT10: not in Windows 7's interface (10240 udwm CWindowList::AccentPolicyChange 0x18002B1D0). The window's accent
    // policy changed in its first 12 bytes (IDwmWindow::GetAccentPolicy). OpenDWM's dwmredir calls it for an accent
    // message only (c_uOpenDwmAttributeAccentPolicy), which Windows 7 never sends.
    virtual HRESULT AccentPolicyChange(IDwmWindow *pWindow) = 0;                                    // +0x130
    // PORT10: not in Windows 7's interface (19041 udwm CWindowList::DPIChange 0x18001ACD0). The window's DPI changed
    // (IDwmWindow::GetDpi): it got a sprite, went to another monitor, or its monitor's scale was set.
    virtual HRESULT DpiChange(IDwmWindow *pWindow) = 0;                                             // +0x138
};

// dwmredir exports (src/import/dwmredir.def), undecorated.
extern "C" {
HRESULT DwmVersionCheck(UINT version);
HRESULT DwmRedirectionManagerInitialize(CompositionInfo *pInfo, IDwmRedirectionClient *pClient,
                                        HRESULT (*pfnCallback)(const MIL_MESSAGE *),
                                        IDwmRedirectionManager **ppManager);
void DwmRedirectionManagerSetClientChannel(MIL_CHANNEL__ *pChannel);
HRESULT DwmRedirectionManagerSetClientRenderTarget(MIL_CHANNEL__ *pChannel, UINT hRenderTarget);
HRESULT DwmRedirectionManagerShutdown();
// PORT10: OpenDWM's own (dwmredir's src/platform/UserKeys.h; platform/UserKeys.h here).
BOOL DwmRedirectionManagerOpenUserKey(BOOL fPolicy, HKEY *phKey);
}
