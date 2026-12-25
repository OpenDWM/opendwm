#pragma once

// docs/dwmredir.md section 4: the payloads of the port messages dwmredir handles. Each starts at the command id for a kernel
// sender, and after the id and the reply's HRESULT for a user sender. Fields are unaligned, so all of it is packed. The field
// names of a handler that comes later are that layer's to refine. The sizes are contracts.

#include <windows.h>
#include <dwmapi.h>
#include <dxgiformat.h>

#include "dwmredir.h"

#pragma pack(push, 1)

// ---- From win32k: DataLength is sizeof, and +0x00 is the id -------------------------------------------------------------------

struct MILCMD_DWM_REDIRECTION_CREATESPRITE
{
    UINT id;
    HSPRITE hSprite;            // +0x04
    HWND hwnd;                  // +0x0C
    RECT rc;                    // +0x14
    UINT flags;                 // +0x24 _DWMREDIR_SPRITEFLAGS
    BYTE miniWindowInfo[44];    // +0x28 tagMINIWINDOWINFO
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_CREATESPRITE) == 84, "MILCMD");

struct MILCMD_DWM_REDIRECTION_DESTROYSPRITE
{
    UINT id;
    HSPRITE hSprite;            // +0x04
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_DESTROYSPRITE) == 12, "MILCMD");

struct MILCMD_DWM_REDIRECTION_DIRTYSPRITE
{
    UINT id;
    UINT uToken;                // +0x04
    HSPRITE hSprite;            // +0x08
    UINT64 uValue;              // +0x10
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_DIRTYSPRITE) == 24, "MILCMD");

struct MILCMD_DWM_REDIRECTION_ZORDERSPRITE
{
    UINT id;
    HSPRITE hSprite;            // +0x04
    HSPRITE hSpriteInsertAfter; // +0x0C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_ZORDERSPRITE) == 20, "MILCMD");

struct MILCMD_DWM_REDIRECTION_UPDATESPRITE
{
    UINT id;
    HSPRITE hSprite;            // +0x04
    UINT flags;                 // +0x0C
    UINT fHasWindowInfo;        // +0x10
    RECT rcWindow;              // +0x14 the first 32 bytes of tagMINIWINDOWINFO
    RECT rcClient;              // +0x24
    UINT dwStyle;               // +0x34
    UINT dwExStyle;             // +0x38
    BYTE cachedAttributes[12];  // +0x3C _SpriteCachedAttributes
    UINT64 hLogicalSurface;     // +0x48 HLSURF
    UINT redirectionStyle;      // +0x50 _HLSURF_REDIRECTIONSTYLE
    UINT cxSurface;             // +0x54
    UINT cySurface;             // +0x58
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_UPDATESPRITE) == 92, "MILCMD");

struct MILCMD_DWM_REDIRECTION_SHOWSPRITE
{
    UINT id;
    HSPRITE hSprite;            // +0x04
    UINT fShow;                 // +0x0C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_SHOWSPRITE) == 16, "MILCMD");

struct MILCMD_DWM_REDIRECTION_NOTIFYACTIVATIONCHANGE
{
    UINT id;
    HWND hwnd;                  // +0x04
    UINT fActive;               // +0x0C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYACTIVATIONCHANGE) == 16, "MILCMD");

struct MILCMD_DWM_REDIRECTION_NOTIFYCHILDCREATE
{
    UINT id;
    HWND hwnd;                  // +0x04
    HWND hwndParent;            // +0x0C
    UINT dwStyle;               // +0x14
    UINT dwExStyle;             // +0x18
    RECT rc;                    // +0x1C
    UINT dwClassStyle;          // +0x2C
    UINT fDpiAware;             // +0x30
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYCHILDCREATE) == 52, "MILCMD");

struct MILCMD_DWM_REDIRECTION_NOTIFYCHILDLINK
{
    UINT id;
    HWND hwnd;                  // +0x04
    HWND hwndParent;            // +0x0C
    HWND hwndInsertAfter;       // +0x14 1 has a meaning of its own
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYCHILDLINK) == 28, "MILCMD");

struct MILCMD_DWM_REDIRECTION_NOTIFYCHILDUNLINK
{
    UINT id;
    HWND hwnd;                  // +0x04
    HWND hwndParent;            // +0x0C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYCHILDUNLINK) == 20, "MILCMD");

struct MILCMD_DWM_REDIRECTION_NOTIFYCHILDDESTROY
{
    UINT id;
    HWND hwnd;                  // +0x04
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYCHILDDESTROY) == 12, "MILCMD");

struct MILCMD_DWM_REDIRECTION_NOTIFYCHILDMOVESIZE
{
    UINT id;
    HWND hwnd;                  // +0x04
    RECT rcWindow;              // +0x0C
    RECT rcClient;              // +0x1C
    RECT rcContent;             // +0x2C the margins are the difference from rcWindow
    int iBorderThickness;       // +0x3C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYCHILDMOVESIZE) == 64, "MILCMD");

struct MILCMD_DWM_REDIRECTION_NOTIFYCHILDSTYLECHANGE
{
    UINT id;
    HWND hwnd;                  // +0x04
    int nIndex;                 // +0x0C
    UINT dwValue;               // +0x10
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYCHILDSTYLECHANGE) == 20, "MILCMD");

struct MILCMD_DWM_REDIRECTION_NOTIFYCHILDCLIPRGNCHANGE
{
    UINT id;
    HWND hwnd;                  // +0x04
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYCHILDCLIPRGNCHANGE) == 12, "MILCMD");

// More than 24 bytes: the attribute's data follows.
struct MILCMD_DWM_WINDOWATTRIBUTE
{
    UINT id;
    UINT uFirst;                // +0x04 not 0: the message is the client's
    HWND hwnd;                  // +0x08
};

struct MILCMD_DWM_REDIRECTION_NOTIFYGHOSTCHANGE
{
    UINT id;
    HWND hwndFirst;             // +0x04
    HWND hwndSecond;            // +0x0C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYGHOSTCHANGE) == 20, "MILCMD");

struct MILCMD_DWM_REDIRECTION_NOTIFYOWNERCHANGE
{
    UINT id;
    HWND hwnd;                  // +0x04
    HWND hwndOwner;             // +0x0C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYOWNERCHANGE) == 20, "MILCMD");

// 12 bytes from win32k. dwmapi's form has it at +0x30 of the message.
struct MILCMD_DWM_REDIRECTION_SETTUNINGSCHEME
{
    UINT id;
    UINT scheme;                // +0x04
    UINT fEnable;               // +0x08
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_SETTUNINGSCHEME) == 12, "MILCMD");

struct MILCMD_DWM_REDIRECTION_DXBINDSWAPCHAIN
{
    UINT id;
    HWND hwnd;                  // +0x04
    UINT64 hSwapChain;          // +0x0C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_DXBINDSWAPCHAIN) == 20, "MILCMD");

struct MILCMD_DWM_REDIRECTION_SFMCREATELOGICALSURFACE
{
    UINT id;
    HWND hwnd;                  // +0x04
    HLSURF hSurface;            // +0x0C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_SFMCREATELOGICALSURFACE) == 20, "MILCMD");

struct MILCMD_DWM_REDIRECTION_SFMDESTROYLOGICALSURFACE
{
    UINT id;
    HWND hwnd;                  // +0x04
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_SFMDESTROYLOGICALSURFACE) == 12, "MILCMD");

typedef MILCMD_DWM_REDIRECTION_SFMCREATELOGICALSURFACE MILCMD_DWM_REDIRECTION_SFMLOGICALSURFACEUPDATECLIP;

struct MILCMD_SNAPSHOT_WINDOW
{
    UINT id;
    HWND hwnd;                  // +0x04
};
static_assert(sizeof(MILCMD_SNAPSHOT_WINDOW) == 12, "MILCMD");

struct MILCMD_CAPTURE_SCREENBITS
{
    UINT id;
    int x;                      // +0x04
    int y;                      // +0x08
    int cx;                     // +0x0C
    int cy;                     // +0x10
    DXGI_FORMAT format;         // +0x14 0 means B8G8R8X8
    UINT64 hSection;            // +0x18
};
static_assert(sizeof(MILCMD_CAPTURE_SCREENBITS) == 32, "MILCMD");

// Built over the request.
struct MILCMD_CAPTURE_SCREENBITSREPLY
{
    UINT id;                    // +0x00 0x80000007
    LONG hr;                    // +0x04
    DXGI_FORMAT format;         // +0x08
    void *hSection;             // +0x0C
};
static_assert(sizeof(MILCMD_CAPTURE_SCREENBITSREPLY) == 20, "MILCMD");

// ---- From dwmapi: these sit at +0x30 of the message, after the id and the HRESULT. Offsets are from there -----------------------

struct MILCMD_DWM_REDIRECTION_NOTIFYEXTENDFRAMEINTOCLIENTAREAREQUEST
{
    UINT reserved;
    HWND hwnd;                  // +0x04
    MARGINS margins;            // +0x0C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYEXTENDFRAMEINTOCLIENTAREAREQUEST) == 28, "MILCMD");

struct MILCMD_DWM_REDIRECTION_NOTIFYBLURBEHINDWINDOWREQUEST
{
    UINT reserved;
    HWND hwnd;                  // +0x04
    DWORD dwFlags;              // +0x0C
    BOOL fEnable;               // +0x10
    BOOL fHasRegion;            // +0x14 the region's RGNDATA is in the port view
    BOOL fTransitionOnMaximized;    // +0x18
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYBLURBEHINDWINDOWREQUEST) == 28, "MILCMD");

struct MILCMD_DX_GETSHAREDSURFACE
{
    UINT reserved;
    HWND hwnd;                  // +0x04
    LUID luidAdapter;           // +0x0C
    HMONITOR hMonitor;          // +0x14
    DXGI_FORMAT format;         // +0x1C
    UINT flags;                 // +0x20
    UINT reserved24;            // +0x24
};
static_assert(sizeof(MILCMD_DX_GETSHAREDSURFACE) == 40, "MILCMD");

// Built over the request.
struct MILCMD_DX_GETSHAREDSURFACEREPLY
{
    UINT id;                    // +0x00 0x80000002
    DXGI_FORMAT format;         // +0x04
    void *hSharedSurface;       // +0x08
    UINT64 uToken;              // +0x10
    UINT uComposedEventId;      // +0x18
};
static_assert(sizeof(MILCMD_DX_GETSHAREDSURFACEREPLY) == 28, "MILCMD");

struct MILCMD_DX_UPDATESHAREDSURFACE
{
    UINT reserved;
    HWND hwnd;                  // +0x04
    UINT64 uToken;              // +0x0C
    UINT flags;                 // +0x14
    RECT rcDirty;               // +0x18
};
static_assert(sizeof(MILCMD_DX_UPDATESHAREDSURFACE) == 40, "MILCMD");

struct MILCMD_DX_UPDATEBLTREDIRECTIONSURFACE
{
    UINT reserved;
    HWND hwnd;                  // +0x04
    LUID luidAdapter;           // +0x0C
    HMONITOR hMonitor;          // +0x14
    HANDLE hSurface;            // +0x1C
    UINT64 uToken;              // +0x24
    UINT flags;                 // +0x2C
    RECT rcDirty;               // +0x30
};
static_assert(sizeof(MILCMD_DX_UPDATEBLTREDIRECTIONSURFACE) == 64, "MILCMD");

struct MILCMD_DX_SETCONTENTHOSTINGINFO
{
    UINT reserved;
    HWND hwnd;                  // +0x04
    UINT flags;                 // +0x0C
};
static_assert(sizeof(MILCMD_DX_SETCONTENTHOSTINGINFO) == 16, "MILCMD");

struct MILCMD_VIDEO_GETCOMPOSITIONTIMINGINFO
{
    UINT reserved;
    HWND hwnd;                  // +0x04
};
static_assert(sizeof(MILCMD_VIDEO_GETCOMPOSITIONTIMINGINFO) == 12, "MILCMD");

struct MILCMD_VIDEO_SETPRESENTPARAMETERS
{
    UINT reserved;
    HWND hwnd;                  // +0x04
    BYTE parameters[40];        // +0x0C DWM_PRESENT_PARAMETERS
};
static_assert(sizeof(MILCMD_VIDEO_SETPRESENTPARAMETERS) == 52, "MILCMD");

// Built over the request.
struct MILCMD_VIDEO_SETPRESENTPARAMETERS_REPLY
{
    UINT id;                    // +0x00 0x8000000E
    UINT cBuffer;               // +0x04
};

struct MILCMD_DX_MODIFYFRAMEDURATION
{
    UINT reserved;
    HWND hwnd;                  // +0x04
    int fRelative;              // +0x0C (dwmapi's DwmModifyPreviousDxFrameDuration)
    int cRefreshes;             // +0x10
};
static_assert(sizeof(MILCMD_DX_MODIFYFRAMEDURATION) == 20, "MILCMD");

struct MILCMD_DX_SETFRAMEDURATION
{
    UINT reserved;
    HWND hwnd;                  // +0x04
    int cRefreshes;             // +0x0C
};
static_assert(sizeof(MILCMD_DX_SETFRAMEDURATION) == 16, "MILCMD");

#pragma pack(pop)

// PORT10: OpenDWM's own message, which no Windows sends (docs/win10-plan.md section 6, "desktops"). Windows 7's win32k
// composes one desktop at a time; later builds compose every desktop of the window station and name the one to show.
// dwm.exe's translator turns the build's desktop switch into this: the desktop is named by its desktop window (the
// window whose ChildCreate has no parent). From the kernel it is a sync request, answered after a flush; dwm.exe may
// also send it to itself as a datagram. Windows 7 never sends it, and every window then counts as on the shown desktop.
const UINT c_uOpenDwmDesktopSwitch = 0x4F000010;

// PORT10: OpenDWM's own window attribute, in Windows 7's attribute message (MILCMD_DWM_WINDOWATTRIBUTE, a 4-byte
// BOOL): the window is cloaked. Later builds keep windows that are shown (WS_VISIBLE, with a sprite) but cloaked: not
// to be seen, by the application's choice or the shell's (the Start menu and the other shell surfaces between uses).
// As on 10240, a cloaked window stays visible; the client hears the state apart (IDwmWindow::IsCloaked,
// IDwmRedirectionClient::CloakChange, OpenDWM's slots after Windows 7's) and keeps the window's visual in the scene,
// hidden. dwm.exe's translator turns the build's cloak attribute into this one. Windows 7 never sends it.
const UINT c_uOpenDwmAttributeCloaked = 0x4F;

// PORT10: OpenDWM's own window attribute, in the same message, with a 16-byte value (ACCENT_POLICY, dwmredir.h): the
// window's accent policy (docs/accent-plan.md §5 decision 2). dwm.exe's translator turns the build's (10240: 19,
// win32kfull SetWindowCompositionAccentPolicy 0x1C00EF258) into this one. Windows 7 never sends it.
const UINT c_uOpenDwmAttributeAccentPolicy = 0x50;

// PORT10: OpenDWM's own flags of an UpdateSprite (_DWMREDIR_SPRITEFLAGS), which dwm.exe's translator makes of 19041's
// 0x100 and 0x200. High bits: no win32k sends them.
namespace OpenDwmSpriteFlags
{
    enum FlagsEnum : UINT
    {
        SurfaceComplete = 0x40000000,       // win32k held the message back until the window's paint was in its surface
        SynchronizedLayout = 0x80000000,    // a window laid out together with its child (UWP) starts a resize: its new
                                            // rectangle comes later, with SurfaceComplete; the rest says nothing
    };
}

// PORT10: OpenDWM's own messages for DirectComposition hwnd targets (docs/dcomp-plan.md §5.4 item 1, D2f): what
// dwm.exe's translator makes of a build's (10240: 0x40000044 CreateDCompositionHwndTarget, 0x40000045
// DestroyDCompositionHwndTarget, the same layouts). hTarget is a handle of this process (win32k opened it for the DWM):
// whoever drops the message closes it; dwmredir hands it to dwmcore (WINDOWNODE_ATTACHDCOMPTARGET), which does.
const UINT c_uOpenDwmCreateDCompTarget = 0x4F000011;
const UINT c_uOpenDwmDestroyDCompTarget = 0x4F000012;

#pragma pack(push, 4)
struct MILCMD_OPENDWM_CREATEDCOMPTARGET
{
    UINT Type;          // +0x00 c_uOpenDwmCreateDCompTarget
    HWND hwnd;          // +0x04
    BOOL fTopmost;      // +0x0C
    UINT64 hTarget;     // +0x10 the target's system visual, or 0
};
static_assert(sizeof(MILCMD_OPENDWM_CREATEDCOMPTARGET) == 24, "MILCMD");

struct MILCMD_OPENDWM_DESTROYDCOMPTARGET
{
    UINT Type;          // +0x00 c_uOpenDwmDestroyDCompTarget
    HWND hwnd;          // +0x04
    BOOL fTopmost;      // +0x0C
};
static_assert(sizeof(MILCMD_OPENDWM_DESTROYDCOMPTARGET) == 16, "MILCMD");
#pragma pack(pop)

// PORT10: OpenDWM's own message for a window thumbnail shown in an application's DirectComposition tree (docs/dcomp-plan.md
// D5a): what dwm.exe's translator makes of a build's (10240: 0x40000050 RegisterSharedThumbnailVisual, win32kfull
// DwmAsyncRegisterSharedThumbnailVisual 0x1C0008138, the same layout), sent when dwmapi's DwmpCreateSharedThumbnailVisual
// registers the visual it made on the application's device. hVisual is a handle of this process to that visual (win32k
// opened it for the DWM): whoever drops the message closes it; dwmredir hands it to the client, which passes it to dwmcore
// (VISUAL_ATTACHTOSHAREDVISUAL) or closes it. The id is the one the application's later DwmUpdateThumbnailProperties and
// DwmUnregisterThumbnail send.
const UINT c_uOpenDwmRegisterSharedThumbnail = 0x4F000013;

#pragma pack(push, 1)
struct MILCMD_OPENDWM_REGISTERSHAREDTHUMBNAIL
{
    UINT Type;                              // +0x00 c_uOpenDwmRegisterSharedThumbnail
    HWND hwndDestination;                   // +0x04 the application's window the visual is for
    HWND hwndSource;                        // +0x0C the window shown
    BOOL fDesktop;                          // +0x14 the source is a desktop, not a window (dwmapi's flag 1)
    BOOL fNotify;                           // +0x18 the destination hears of the source's size (dwmapi's flag 2)
    DWM_THUMBNAIL_PROPERTIES properties;    // +0x1C the destination at (0, 0), visible
    LARGE_INTEGER id;                       // +0x49 {the thumbnail's id, the application's process id}
    UINT64 hVisual;                         // +0x51 the shared visual
};
static_assert(sizeof(MILCMD_OPENDWM_REGISTERSHAREDTHUMBNAIL) == 89, "MILCMD");
#pragma pack(pop)

// PORT10: OpenDWM's own message for a virtual desktop shown in an application's DirectComposition tree (docs/dcomp-plan.md
// D5b): what dwm.exe's translator makes of a build's (10240: 0x40000051 RegisterSharedVirtualDesktopVisual, win32kfull
// DwmAsyncRegisterSharedVirtualDesktopVisual 0x1C0261320, the same layout), sent when dwmapi's
// DwmpCreateSharedVirtualDesktopVisual registers the visual it made on the application's device. hVisual is a handle of
// this process to that visual, as for a shared thumbnail (whoever drops the message closes it). The id is the one the
// application's DwmpUpdateSharedVirtualDesktopVisual and DwmUnregisterThumbnail send.
const UINT c_uOpenDwmRegisterSharedVirtualDesktop = 0x4F000015;

#pragma pack(push, 4)
struct MILCMD_OPENDWM_REGISTERSHAREDVIRTUALDESKTOP
{
    UINT Type;                              // +0x00 c_uOpenDwmRegisterSharedVirtualDesktop
    HWND hwndDestination;                   // +0x04 the application's window the visual is for (its desktop is shown)
    LARGE_INTEGER id;                       // +0x0C {the thumbnail's id, the application's process id}
    UINT64 hVisual;                         // +0x14 the shared visual
};
static_assert(sizeof(MILCMD_OPENDWM_REGISTERSHAREDVIRTUALDESKTOP) == 28, "MILCMD");
#pragma pack(pop)

// PORT10: OpenDWM's own message for a FlipEx swap chain bound to a window (docs/win10-plan.md §4, "Windowed DX content on
// 10240"): what dwm.exe's translator makes of a build's DxBindSwapChain (10240: 0x4000003A, win32kfull
// DwmAsyncDxBindSwapChain 0x1C0109A14, the same layout). Windows 7's (0x4000003F) names an SfmDx swap chain; later
// builds' name a composition surface (win32kbase CFlipExBuffer) that win32k opened in this process. Whoever drops the
// message closes the handle; dwmredir hands it to dwmcore (WINDOWNODE_SETCOMPOSITIONSURFACE), which does.
const UINT c_uOpenDwmDxBindCompositionSurface = 0x4F000019;

#pragma pack(push, 4)
struct MILCMD_OPENDWM_DXBINDCOMPOSITIONSURFACE
{
    UINT Type;          // +0x00 c_uOpenDwmDxBindCompositionSurface
    HWND hwnd;          // +0x04
    UINT64 hSurface;    // +0x0C the swap chain's composition surface, or 0
};
static_assert(sizeof(MILCMD_OPENDWM_DXBINDCOMPOSITIONSURFACE) == 20, "MILCMD");
#pragma pack(pop)

// PROTOCOL 1.2 (docs/flip3d-policy-10240.md §8): OpenDWM's own user datagram, from our dwmapi's
// DwmSetWindowAttribute(DWMWA_FLIP3D_POLICY) on every build: the window's Flip3D policy property was written. It
// carries no policy: the context reads the property again (CMilWindowContext::RefreshFlip3DPolicyProperty), so a
// sender can change nothing that SetProp would not let it change. Windows' own dwmapi never sends it.
const UINT c_uOpenDwmFlip3DPolicyChange = 0x4F00001A;

// The property, as our dwmapi writes it (its Messages.h): the FLIP3DRENDERPOLICY, absent for FLIP3D_POLICY_DEFAULT,
// under an integer atom.
const ATOM c_atomFlip3DPolicy = 0x4F01;

#pragma pack(push, 4)
struct MILCMD_OPENDWM_FLIP3DPOLICYCHANGE
{
    UINT Type;          // +0x00 c_uOpenDwmFlip3DPolicyChange
    HWND hwnd;          // +0x04
};
static_assert(sizeof(MILCMD_OPENDWM_FLIP3DPOLICYCHANGE) == 12, "MILCMD");
#pragma pack(pop)

struct MILCMD_OPENDWM_DESKTOPSWITCH
{
    UINT Type;          // +0x00 c_uOpenDwmDesktopSwitch
    UINT flags;         // +0x04 the build's own (10240: DwmSyncDesktopSwitch's third argument); not used
    HWND hwndDesktop;   // +0x08
};
static_assert(sizeof(MILCMD_OPENDWM_DESKTOPSWITCH) == 16, "MILCMD");

// PORT10: OpenDWM's ChildCreate, from the kernel through dwm.exe's translator (10240's 0x40000011): Windows 7's, and
// the window's ExStyle2 at +0x34, whose 0x400000 marks an immersive window (docs/dwmapi-stubs-plan.md section 3.4).
// Later changes come as Windows 7's ChildStyleChange of index 0xF0000000. Windows 7's win32k never sends it.
const UINT c_uOpenDwmChildCreate = 0x4F000023;

#pragma pack(push, 4)
struct MILCMD_OPENDWM_NOTIFYCHILDCREATE
{
    MILCMD_DWM_REDIRECTION_NOTIFYCHILDCREATE create;    // +0x00, id c_uOpenDwmChildCreate
    UINT dwExStyle2;                                    // +0x34
};
static_assert(sizeof(MILCMD_OPENDWM_NOTIFYCHILDCREATE) == 56, "MILCMD");
#pragma pack(pop)

// PORT10: OpenDWM's window DPI, from the kernel through dwm.exe's translator (10240's 0x40000053 and 19041's 0x40000052,
// NotifySpriteDPIChange; docs/dpi-plan.md section 4). Sent for a window with a sprite, again when its monitor or that
// monitor's DPI changes. Windows 7's win32k never sends it.
const UINT c_uOpenDwmWindowDpi = 0x4F000026;

#pragma pack(push, 4)
struct MILCMD_OPENDWM_WINDOWDPI
{
    UINT Type;          // +0x00 c_uOpenDwmWindowDpi
    HSPRITE hSprite;    // +0x04
    WINDOW_DPI dpi;     // +0x0C
};
static_assert(sizeof(MILCMD_OPENDWM_WINDOWDPI) == 48, "MILCMD");
#pragma pack(pop)

// PORT10: the visible region of one of a window's DirectComposition targets changed, from the kernel through dwm.exe's
// translator (19041's UpdateVisRgn 0x40000081 and UpdateLargeVisRgn 0x40000082, types 0 and 1). win32k compares the
// regions itself and sends one for each change, the first when the target is made. Windows 7's and 10240's never do.
const UINT c_uOpenDwmTargetRgnChange = 0x4F000027;

#pragma pack(push, 4)
struct MILCMD_OPENDWM_TARGETRGNCHANGE
{
    UINT Type;          // +0x00 c_uOpenDwmTargetRgnChange
    HWND hwnd;          // +0x04
    BOOL fTopmost;      // +0x0C
    UINT cRects;        // +0x10, and as many RECTs after it, in window coordinates; ~0: not given, win32k is to be asked
};
static_assert(sizeof(MILCMD_OPENDWM_TARGETRGNCHANGE) == 20, "MILCMD");
#pragma pack(pop)

// PROTOCOL 1.5: OpenDWM's own user request, from our dwmapi's #143 DwmpEnableDDASupport (and, through the translator,
// 10240's): the desktop's next frame in full, for a desktop duplication client. The reply's HRESULT is the result.
const UINT c_uOpenDwmEnableDDASupport = 0x4F00001F;

struct MILCMD_OPENDWM_ENABLEDDASUPPORT
{
    UINT Type;          // +0x00 c_uOpenDwmEnableDDASupport
};
static_assert(sizeof(MILCMD_OPENDWM_ENABLEDDASUPPORT) == 4, "MILCMD");
