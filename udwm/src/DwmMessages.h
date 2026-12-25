#pragma once

// The DWM API messages dwmredir hands to CWindowList (ProcessAsyncDwmMessage / ProcessSyncDwmMessage) and the MIL
// back-channel message. Layouts are read from the handlers (docs/CWindowList.md); every message starts with its
// DWMCMD code and packs 8-byte fields at 4-byte alignment.

#include "udwm.h"
#include <dwmapi.h>

// DWMCMD codes (RTM values, from CWindowList's dispatchers).
enum DWMCMD : UINT
{
    DWMCMD_NOTIFYMINIMIZING             = 0x40000001,
    DWMCMD_NOTIFYICONCHANGE             = 0x40000008,
    DWMCMD_NOTIFYTEXTCHANGE             = 0x40000009,
    DWMCMD_NOTIFYSHELLWINDOWCHANGE      = 0x4000000E,
    DWMCMD_HITTESTQUERY                 = 0x40000017,
    DWMCMD_GETTITLEBARINFO              = 0x40000018,
    DWMCMD_MOUSELEAVEWINDOW             = 0x4000001A,
    DWMCMD_REGISTERTHUMBNAIL            = 0x4000001D,
    DWMCMD_UPDATETHUMBNAILPROPERTIES    = 0x4000001E,
    DWMCMD_UNREGISTERTHUMBNAIL          = 0x4000001F,
    DWMCMD_QUERYTHUMBNAILSOURCESIZE     = 0x40000021,
    DWMCMD_STARTUPBEGIN                 = 0x40000022,
    DWMCMD_STARTUPEND                   = 0x40000023,
    DWMCMD_SETCOLORIZATIONPARAMETERS    = 0x40000027,
    DWMCMD_GETCOLORIZATIONPARAMETERS    = 0x40000028,
    DWMCMD_WINDOWATTRIBUTE              = 0x40000029,   // get (sync) or set (async)
    DWMCMD_STARTORSTOPFLIP3D            = 0x4000002B,
    DWMCMD_NOTIFYANIMATIONCHANGE        = 0x4000002C,
    DWMCMD_MODECHANGE                   = 0x4000002E,
    DWMCMD_NOTIFYSETTINGSCHANGE         = 0x4000002F,
    DWMCMD_GETGLOBALSTATE               = 0x40000035,
    DWMCMD_ACTIVATELIVEPREVIEW          = 0x4000003D,
    DWMCMD_SETICONICTHUMBNAIL           = 0x4000003E,
    DWMCMD_QUERYTHUMBNAILTYPE           = 0x40000040,
    DWMCMD_SETICONICLIVEPREVIEWBITMAP   = 0x40000041,
    DWMCMD_INVALIDATEICONICBITMAPS      = 0x40000042,
    DWMCMD_MAGNIFIER_FIRST              = 0x40000047,   // async magnifier API: 0x47..0x4B and 0x4E..0x4F
    DWMCMD_MAGNIFIER_LAST               = 0x4000004B,
    DWMCMD_MAGNIFIERSYNC                = 0x4000004C,
    DWMCMD_MAGNIFIER2_FIRST             = 0x4000004E,
    DWMCMD_MAGNIFIER2_LAST              = 0x4000004F,
    DWMCMD_WINDOWARRANGEMENT            = 0x40000050,
    // PROTOCOL: OpenDWM 1.1's own (docs/protocol.md; docs/dcomp-plan.md D5), in 10240's layouts. Our dwmapi sends them
    // on a connection of 1.1 or later; dwm.exe's translator renames 10240's dwmapi's ids (0x40000023, 0x40000052).
    DWMCMD_OPENDWM_QUERYWINDOWTHUMBNAILSOURCESIZE   = 0x4F000014,
    DWMCMD_OPENDWM_UPDATESHAREDVIRTUALDESKTOPVISUAL = 0x4F000016,
    // PORT10: OpenDWM's own kernel messages for the magnifier's slicer (docs/magnifier-plan.md §8), which dwm.exe's
    // translator makes from 10240's 0x40000068 and 0x40000063. Windows 7's kernel sends neither; from anyone else they
    // are refused (CMagnifierControl).
    DWMCMD_OPENDWM_MAGNIFIER_SETSLICER              = 0x4F000017,
    DWMCMD_OPENDWM_MAGNIFIER_CAPTURERTBITS          = 0x4F000018,   // sync: OpenDWM's form of 0x4000004C
    // PORT10: OpenDWM's own kernel message for Windows 10's colour filter (docs/magnifier-plan.md §9), which dwm.exe's
    // translator makes from 19041's 0x4000006C, in the layout of 0x4000004E. Refused from anyone but the kernel.
    DWMCMD_OPENDWM_SETDESKTOPCOLORFILTER            = 0x4F000025,
    // PROTOCOL: OpenDWM 1.3's own (docs/protocol.md; docs/accent-plan.md section 3, flag 0x200), in 10240's layout. Our
    // dwmapi sends it on a connection of 1.3 or later; dwm.exe's translator renames 10240's dwmapi's id (0x4000006C).
    DWMCMD_OPENDWM_UPDATEACCENTBLURRECT             = 0x4F00001B,
    // PROTOCOL: OpenDWM 1.4's own (docs/protocol.md; docs/dwmapi-stubs-plan.md section 3.2), in 10240's layouts: a
    // transition storyboard begins (sync) and ends (async, from any process). Our dwmapi sends them on a connection of
    // 1.4 or later; dwm.exe's translator renames 10240's dwmapi's ids (0x40000047, 0x40000048).
    DWMCMD_OPENDWM_BEGINTRANSITION                  = 0x4F00001C,
    DWMCMD_OPENDWM_ENDTRANSITION                    = 0x4F00001D,
    // PORT10: OpenDWM's own kernel message for a window's transition target, which dwm.exe's translator makes from
    // 10240's 0x4000002B (SetWindowCompositionTransition). Windows 7's kernel never sends it; from anyone else it is
    // refused.
    DWMCMD_OPENDWM_WINDOWTRANSITION                 = 0x4F00001E,
    // PROTOCOL: OpenDWM 1.5's own (docs/protocol.md; docs/dwmapi-stubs-plan.md sections 3.2, 3.4), in 10240's layouts:
    // a transition's bitmap (sync, the pixels in the section), an immersive window's iconic colour (sync) and the
    // shell's window that is asked for immersive logos (async). Our dwmapi sends them on a connection of 1.5 or later;
    // dwm.exe's translator renames 10240's dwmapi's ids (0x40000069, 0x40000055, 0x40000054).
    DWMCMD_OPENDWM_TRANSITIONBITMAP                 = 0x4F000020,
    DWMCMD_OPENDWM_SETIMMERSIVEICONICCOLOR          = 0x4F000021,
    DWMCMD_OPENDWM_SETIMMERSIVEICONICNOTIFYWINDOW   = 0x4F000022,
    // PORT10: OpenDWM's own kernel message for 19041's 0x40000057 (EditionUpdateCursorAsync). When MIT is active,
    // CMouseProcessor::MoveMouseWindowManagement sends it instead of synthesizing a move, expecting DWM to signal
    // NtMITGetCursorUpdateHandle().
    DWMCMD_OPENDWM_UPDATECURSORASYNC                = 0x4F000024,
};

// ntdll's REMOTE_PORT_VIEW: the client's shared section for a sync message (iconic bitmaps).
struct _REMOTE_PORT_VIEW
{
    ULONG Length;
    SIZE_T ViewSize;    // +0x08
    void *ViewBase;     // +0x10
};

// MIL back-channel message (ProcessBackChannelMessage).
struct MIL_MESSAGE
{
    UINT Type;          // +0x00 5 device state change, 8 round-trip reply
    UINT Reserved;      // +0x04
    UINT Param1;        // +0x08 round-trip counter
    UINT Param2;        // +0x0C MilCompositionDeviceState
};

const UINT MilMessageDeviceStateChange = 5;
const UINT MilMessageRoundTripReply = 8;

namespace MilCompositionDeviceState
{
    enum Enum : UINT
    {
        Normal = 0,
        Lost = 1,   // (guess) the device was lost; snapshots are dropped
    };
}

// MILCMD_DWM_REDIRECTION_GETATTRIBUTE's NCADORNMENT_INFO (DWMWA 13, 20 bytes); filled by CTopLevelWindow.
struct NCADORNMENT_INFO
{
    UINT element;       // 0 help, 1 minimize, 2 maximize, 3 close, 4 icon
    RECT rcElement;     // screen coordinates
};
static_assert(sizeof(NCADORNMENT_INFO) == 20, "NCADORNMENT_INFO");

#pragma pack(push, 4)

struct MILCMD_DWM_REDIRECTION_HWND      // the shape of every message that only names a window (12 bytes)
{
    DWMCMD Type;
    HWND hwnd;                          // +0x04
};

typedef MILCMD_DWM_REDIRECTION_HWND MILCMD_DWM_REDIRECTION_NOTIFYMINIMIZING;
typedef MILCMD_DWM_REDIRECTION_HWND MILCMD_DWM_REDIRECTION_NOTIFYTEXTCHANGE;
typedef MILCMD_DWM_REDIRECTION_HWND MILCMD_DWM_REDIRECTION_NOTIFYSHELLWINDOWCHANGE;
typedef MILCMD_DWM_REDIRECTION_HWND MILCMD_DWM_REDIRECTION_MOUSELEAVEWINDOW;
typedef MILCMD_DWM_REDIRECTION_HWND MILCMD_DWM_REDIRECTION_INVALIDATEICONICBITMAPS;
static_assert(sizeof(MILCMD_DWM_REDIRECTION_HWND) == 12, "MILCMD_DWM_REDIRECTION_HWND");

struct MILCMD_DWM_REDIRECTION_NOTIFYICONCHANGE
{
    DWMCMD Type;
    HWND hwnd;                          // +0x04
    ULONGLONG iconA;                    // +0x0C -> CWindowData::m_qwIconA
    ULONGLONG iconB;                    // +0x14 -> CWindowData::m_qwIconB
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYICONCHANGE) == 28, "NOTIFYICONCHANGE");

struct MILCMD_DWM_REDIRECTION_NOTIFYSETTINGSCHANGE
{
    DWMCMD Type;
    UINT flags;                         // +0x04 CDesktopManager::UpdateSettings flags
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYSETTINGSCHANGE) == 8, "NOTIFYSETTINGSCHANGE");

struct MILCMD_DWM_REDIRECTION_NOTIFYANIMATIONCHANGE
{
    DWMCMD Type;
    HWND hwnd;                          // +0x04 NULL = the global minimize-animation setting
    UINT fEnabled;                      // +0x0C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_NOTIFYANIMATIONCHANGE) == 16, "NOTIFYANIMATIONCHANGE");

struct MILCMD_DWM_REDIRECTION_HITTESTQUERY
{
    DWMCMD Type;
    HWND hwnd;                          // +0x04
    UINT message;                       // +0x0C WM_LBUTTONDOWN / WM_NCLBUTTONDOWN count as a button press
    POINT pt;                           // +0x10
    UINT flags;                         // +0x18 bit 0: a button is down
    BYTE reserved1C[12];                // +0x1C
    UINT hitTestFlags;                  // +0x28 passed to CTopLevelWindow::HitTestQuery
    UINT hitTest;                       // +0x2C out: HT* code, HTERROR (-2) when not handled
    BOOL fHandled;                      // +0x30 out
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_HITTESTQUERY) == 52, "HITTESTQUERY");

struct MILCMD_DWM_REDIRECTION_GETTITLEBARINFO
{
    DWMCMD Type;
    HWND hwnd;                          // +0x04
    TITLEBARINFOEX info;                // +0x0C out
    BOOL fHandled;                      // +0x98 out (written as a bool)
};
static_assert(offsetof(MILCMD_DWM_REDIRECTION_GETTITLEBARINFO, fHandled) == 152, "GETTITLEBARINFO");
static_assert(sizeof(MILCMD_DWM_REDIRECTION_GETTITLEBARINFO) == 156, "GETTITLEBARINFO");

struct MILCMD_DWM_WINDOWATTRIBUTE
{
    DWMCMD Type;
    UINT fGet;                          // +0x04 non-zero for DwmGetWindowAttribute
    HWND hwnd;                          // +0x08
    UINT attribute;                     // +0x10 DWMWINDOWATTRIBUTE
    UINT cbData;                        // +0x14
    BYTE data[1];                       // +0x18 cbData bytes
};
static_assert(offsetof(MILCMD_DWM_WINDOWATTRIBUTE, data) == 0x18, "WINDOWATTRIBUTE");

struct MILCMD_DWM_REDIRECTION_SETCOLORIZATIONPARAMETERS
{
    DWMCMD Type;
    DWORD color;                        // +0x04
    DWORD afterglow;                    // +0x08
    DWORD colorBalance;                 // +0x0C the four balances are clamped to 120
    DWORD afterglowBalance;             // +0x10
    DWORD blurBalance;                  // +0x14
    DWORD glassReflectionIntensity;     // +0x18
    DWORD opaqueBlend;                  // +0x1C
    DWORD fPersist;                     // +0x20 ApplyColorizationParameters' "loaded" flag
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_SETCOLORIZATIONPARAMETERS) == 36, "SETCOLORIZATIONPARAMETERS");

struct MILCMD_DWM_REDIRECTION_GETCOLORIZATIONPARAMETERS
{
    DWMCMD Type;
    DWORD parameters[7];                // +0x04 out: CDesktopManager::m_colorization
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_GETCOLORIZATIONPARAMETERS) == 32, "GETCOLORIZATIONPARAMETERS");

struct MILCMD_DWM_REDIRECTION_GETGLOBALSTATE
{
    DWMCMD Type;
    UINT cb;                            // +0x04 must be 20
    UINT mask;                          // +0x08 which fields to fill
    BOOL fTransparencyAllowed;          // +0x0C mask 1
    BOOL fColorizationAllowed;          // +0x10 mask 2
    DWORD compositionAssessment;        // +0x14 mask 4
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_GETGLOBALSTATE) == 24, "GETGLOBALSTATE");

struct MILCMD_DWM_REDIRECTION_ACTIVATELIVEPREVIEW
{
    DWMCMD Type;
    UINT fActivate;                     // +0x04
    HWND hwndPeek;                      // +0x08
    HWND hwndOwner;                     // +0x10
    UINT trigger;                       // +0x18 LIVEPREVIEW_TRIGGER (SQM); 2 = from the taskbar (guess)
    UINT flags;                         // +0x1C passed to CLivePreview::Activate
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_ACTIVATELIVEPREVIEW) == 32, "ACTIVATELIVEPREVIEW");

// Thumbnail ids carry the registering process id in the high DWORD.
struct MILCMD_DWM_REDIRECTION_REGISTERTHUMBNAIL
{
    DWMCMD Type;
    LARGE_INTEGER id;                   // +0x04
    HWND hwndDestination;               // +0x0C
    HWND hwndSource;                    // +0x14
    UINT fSourceFlag;                   // +0x1C -> CThumbnailData::m_fSourceFlag (same process only)
    UINT fNotify;                       // +0x20 -> CThumbnailData::m_fNotify
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_REGISTERTHUMBNAIL) == 36, "REGISTERTHUMBNAIL");

struct MILCMD_DWM_REDIRECTION_UNREGISTERTHUMBNAIL
{
    DWMCMD Type;
    LARGE_INTEGER id;                   // +0x04
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_UNREGISTERTHUMBNAIL) == 12, "UNREGISTERTHUMBNAIL");

#pragma pack(push, 1)
// DWM_THUMBNAIL_PROPERTIES packed to 45 bytes.
struct DWM_THUMBNAIL_PROPERTIES_PACKED
{
    DWORD dwFlags;
    RECT rcDestination;
    RECT rcSource;
    BYTE opacity;
    BOOL fVisible;
    BOOL fSourceClientAreaOnly;
};
#pragma pack(pop)
static_assert(sizeof(DWM_THUMBNAIL_PROPERTIES_PACKED) == 45, "DWM_THUMBNAIL_PROPERTIES_PACKED");

// 57 bytes, unpadded (the dispatcher compares the size with 57).
#pragma pack(push, 1)
struct MILCMD_DWM_REDIRECTION_UPDATETHUMBNAILPROPERTIES
{
    DWMCMD Type;
    LARGE_INTEGER id;                   // +0x04
    DWM_THUMBNAIL_PROPERTIES_PACKED properties; // +0x0C
};
#pragma pack(pop)
static_assert(sizeof(MILCMD_DWM_REDIRECTION_UPDATETHUMBNAILPROPERTIES) == 57, "UPDATETHUMBNAILPROPERTIES");

struct MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILSOURCESIZE
{
    DWMCMD Type;
    LARGE_INTEGER id;                   // +0x04
    SIZE size;                          // +0x0C out
};

// PROTOCOL: OpenDWM 1.1 (10240's MILCMD_DWM_REDIRECTION_QUERYWINDOWTHUMBNAILSOURCESIZE, udwm 0x18003CF6C).
struct MILCMD_DWM_REDIRECTION_QUERYWINDOWTHUMBNAILSOURCESIZE
{
    DWMCMD Type;
    HWND hwnd;                          // +0x04
    BOOL fSourceClientAreaOnly;         // +0x0C
    SIZE size;                          // +0x10 out
};

// PROTOCOL: OpenDWM 1.1 (10240's MILCMD_DWM_REDIRECTION_UPDATESHAREDVIRTUALDESKTOPVISUAL, udwm 0x18007A130). The
// request's section holds cIncluded HWNDs (8 bytes each), then cExcluded.
struct MILCMD_DWM_REDIRECTION_UPDATESHAREDVIRTUALDESKTOPVISUAL
{
    DWMCMD Type;
    LARGE_INTEGER id;                   // +0x04 {the thumbnail's id, the application's process id}
    UINT cIncluded;                     // +0x0C shown although cloaked
    UINT cExcluded;                     // +0x10 left out although not cloaked
    RECT rcSource;                      // +0x14 the part of the screen shown
    double cx;                          // +0x24 the size it is shown at
    double cy;                          // +0x2C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILSOURCESIZE) == 20, "QUERYTHUMBNAILSOURCESIZE");
static_assert(sizeof(MILCMD_DWM_REDIRECTION_QUERYWINDOWTHUMBNAILSOURCESIZE) == 24, "QUERYWINDOWTHUMBNAILSOURCESIZE");
static_assert(sizeof(MILCMD_DWM_REDIRECTION_UPDATESHAREDVIRTUALDESKTOPVISUAL) == 52,
              "UPDATESHAREDVIRTUALDESKTOPVISUAL");

// PROTOCOL: OpenDWM 1.3 (10240's MILCMD_DWM_REDIRECTION_ACCENTBLURRECTUPDATE, udwm 0x1800022B0).
struct MILCMD_DWM_REDIRECTION_ACCENTBLURRECTUPDATE
{
    DWMCMD Type;
    HWND hwnd;                          // +0x04
    RECT rc;                            // +0x0C in window pixels; empty: no clip
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_ACCENTBLURRECTUPDATE) == 28, "ACCENTBLURRECTUPDATE");

// PROTOCOL: OpenDWM 1.4 (10240's MILCMD_DWM_REDIRECTION_STARTTRANSITION, udwm 0x18002BCF8 CWindowList::StartTransition).
struct MILCMD_DWM_REDIRECTION_STARTTRANSITION
{
    DWMCMD Type;
    int storyboard;                     // +0x04 DWMTRANSITION_STORYBOARD
    GUID guid;                          // +0x08 the caller's, or GUID_NULL
    GUID guidClock;                     // +0x18 out: the animation clock (GUID_NULL: OpenDWM has none)
    LARGE_INTEGER time;                 // +0x28 the caller's QueryPerformanceCounter
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_STARTTRANSITION) == 48, "STARTTRANSITION");

// PROTOCOL: OpenDWM 1.4 (10240's MILCMD_DWM_REDIRECTION_ENDTRANSITION, udwm 0x18002BC64 CWindowList::EndTransition).
struct MILCMD_DWM_REDIRECTION_ENDTRANSITION
{
    DWMCMD Type;
    int storyboard;                     // +0x04; -1 is ignored
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_ENDTRANSITION) == 8, "ENDTRANSITION");

// PORT10: the kernel's transition target of a window (10240's 0x4000002B, win32kfull; 10240 udwm
// CWindowList::WindowTransitionChange 0x18002A7E0). The rectangles are in screen pixels; the target's flags say which
// are set (CTransitionScheduler.h).
struct MILCMD_DWM_REDIRECTION_WINDOWTRANSITION
{
    DWMCMD Type;
    HWND hwnd;                          // +0x04
    DWORD target;                       // +0x0C DWMTRANSITION_TARGET and its flags
    RECT rc[5];                         // +0x10
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_WINDOWTRANSITION) == 96, "WINDOWTRANSITION");

struct MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILTYPE
{
    DWMCMD Type;
    LARGE_INTEGER id;                   // +0x04
    UINT type;                          // +0x0C out
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILTYPE) == 16, "QUERYTHUMBNAILTYPE");

struct MILCMD_DWM_REDIRECTION_SETICONICTHUMBNAIL
{
    DWMCMD Type;
    HWND hwnd;                          // +0x04
    UINT cx;                            // +0x0C
    UINT cy;                            // +0x10
    DWORD flags;                        // +0x14
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_SETICONICTHUMBNAIL) == 24, "SETICONICTHUMBNAIL");

struct MILCMD_DWM_REDIRECTION_SETICONICLIVEPREVIEWBITMAP
{
    DWMCMD Type;
    HWND hwnd;                          // +0x04
    UINT cx;                            // +0x0C
    UINT cy;                            // +0x10
    POINT ptOffset;                     // +0x14
    DWORD flags;                        // +0x1C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_SETICONICLIVEPREVIEWBITMAP) == 32, "SETICONICLIVEPREVIEWBITMAP");

// PROTOCOL: OpenDWM 1.5 (10240's MILCMD_DWM_REDIRECTION_TRANSITIONBITMAP, udwm 0x180079F88 CWindowList::TransitionBitmap):
// the bitmap's pixels (PBGRA, rcBitmap's size, top-down) are in the client's section.
struct MILCMD_DWM_REDIRECTION_TRANSITIONBITMAP
{
    DWMCMD Type;
    HWND hwnd;                          // +0x04
    DWORD target;                       // +0x0C DWMTRANSITION_TARGET; 0x16: the gutter
    RECT rc1;                           // +0x10
    RECT rc2;                           // +0x20
    RECT rcBitmap;                      // +0x30 {0, 0, cx, cy}
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_TRANSITIONBITMAP) == 64, "TRANSITIONBITMAP");

// PROTOCOL: OpenDWM 1.5 (10240's MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICDEFAULTCOLOR, udwm 0x180079AF4
// CWindowList::SetIconicBitmapBackgroundColor).
struct MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICDEFAULTCOLOR
{
    DWMCMD Type;
    HWND hwnd;                          // +0x04
    COLORREF crColor;                   // +0x0C
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICDEFAULTCOLOR) == 16, "SETIMMERSIVEICONICDEFAULTCOLOR");

// PROTOCOL: OpenDWM 1.5 (10240 udwm 0x180047BFC CImmersiveIconicBitmapRegistry::SetNotifyWindow).
struct MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICNOTIFYWINDOW
{
    DWMCMD Type;
    HWND hwnd;                          // +0x04
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICNOTIFYWINDOW) == 12, "SETIMMERSIVEICONICNOTIFYWINDOW");

struct MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION
{
    DWMCMD Type;
    UINT kind;                          // +0x04 0 start, 1 continue, 2 end
    HWND hwnd;                          // +0x08
    RECT rcTarget;                      // +0x10
    POINT ptGrab;                       // +0x20 where the drag started (the ripple's centre)
};

#pragma pack(pop)

// The sizes CWindowList::ProcessSyncDwmMessage accepts (0x7FF72FBC050, the original's constants).
static_assert(sizeof(MILCMD_DWM_REDIRECTION_HITTESTQUERY) == 52, "HITTESTQUERY");
static_assert(sizeof(MILCMD_DWM_REDIRECTION_GETTITLEBARINFO) == 156, "GETTITLEBARINFO");
static_assert(sizeof(MILCMD_DWM_REDIRECTION_SETCOLORIZATIONPARAMETERS) == 36, "SETCOLORIZATIONPARAMETERS");
static_assert(sizeof(MILCMD_DWM_REDIRECTION_GETCOLORIZATIONPARAMETERS) == 32, "GETCOLORIZATIONPARAMETERS");
static_assert(sizeof(MILCMD_DWM_REDIRECTION_GETGLOBALSTATE) == 24, "GETGLOBALSTATE");
static_assert(sizeof(MILCMD_DWM_REDIRECTION_ACTIVATELIVEPREVIEW) == 32, "ACTIVATELIVEPREVIEW");
static_assert(sizeof(MILCMD_DWM_REDIRECTION_SETICONICTHUMBNAIL) == 24, "SETICONICTHUMBNAIL");
static_assert(sizeof(MILCMD_DWM_REDIRECTION_SETICONICLIVEPREVIEWBITMAP) == 32, "SETICONICLIVEPREVIEWBITMAP");
static_assert(sizeof(MILCMD_DWM_REDIRECTION_INVALIDATEICONICBITMAPS) == 12, "INVALIDATEICONICBITMAPS");
