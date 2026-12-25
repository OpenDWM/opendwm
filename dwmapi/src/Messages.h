#pragma once

// docs/dwmapi.md section 4: the payloads (and replies) of the session port messages, as dwmapi builds them. Each
// starts with its id; CPortClient adds the PORT_MESSAGE, the id and the HRESULT slot in front. The payloads are packed
// to 4 bytes: HWNDs and 64-bit values sit at +4 and +0xC. Every size is checked by the receiver named with it; none of
// them may change.

#include <windows.h>
#include <stddef.h>

#include "Exports.h"    // MARGINS and DWM_PRESENT_PARAMETERS

// Message ids (docs/dwmapi.md sections 4.1 and 4.2).
const ULONG DWMCMD_GET_TRANSPORT_ATTRIBUTES = 0x4000000D;
const ULONG DWMCMD_TRANSPORT_ATTRIBUTES_REPLY = 0x4000000F;     // a reply tag, not a message
const ULONG DWMCMD_ENABLE_COMPOSITION = 0x4000001C;
const ULONG DWMCMD_REGISTER_THUMBNAIL = 0x4000001D;
const ULONG DWMCMD_UPDATE_THUMBNAIL_PROPERTIES = 0x4000001E;
const ULONG DWMCMD_UNREGISTER_THUMBNAIL = 0x4000001F;
const ULONG DWMCMD_QUERY_THUMBNAIL_SOURCE_SIZE = 0x40000021;
const ULONG DWMCMD_SET_COLORIZATION_PARAMETERS = 0x40000027;
const ULONG DWMCMD_GET_COLORIZATION_PARAMETERS = 0x40000028;
const ULONG DWMCMD_RESTART_COMPOSITION = 0x4000002A;
const ULONG DWMCMD_START_OR_STOP_FLIP3D = 0x4000002B;
const ULONG DWMCMD_ENABLE_MMCSS = 0x4000002D;
const ULONG DWMCMD_IS_COMPOSITION_CAPABLE = 0x40000030;
const ULONG DWMCMD_GET_GLOBAL_STATE = 0x40000035;
const ULONG DWMCMD_ACTIVATE_LIVE_PREVIEW = 0x4000003D;
const ULONG DWMCMD_QUERY_THUMBNAIL_TYPE = 0x40000040;
const ULONG DWMCMD_GET_COMPOSITION_TIMING_INFO = 0x8000000C;
const ULONG DWMCMD_FLUSH = 0x80000011;
// Layer 6.
const ULONG DWMCMD_HIT_TEST_QUERY = 0x40000017;
const ULONG DWMCMD_EXTEND_FRAME_INTO_CLIENT_AREA = 0x40000019;
const ULONG DWMCMD_MOUSE_LEAVE_WINDOW = 0x4000001A;
const ULONG DWMCMD_ENABLE_BLUR_BEHIND_WINDOW = 0x40000020;
const ULONG DWMCMD_SET_ICONIC_THUMBNAIL = 0x4000003E;
const ULONG DWMCMD_SET_ICONIC_LIVE_PREVIEW_BITMAP = 0x40000041;
const ULONG DWMCMD_INVALIDATE_ICONIC_BITMAPS = 0x40000042;
// Layer 7.
const ULONG DWMCMD_DX_GET_WINDOW_SHARED_SURFACE = 0x80000001;
const ULONG DWMCMD_DX_SHARED_SURFACE_REPLY = 0x80000002;        // a reply tag, not a message
const ULONG DWMCMD_DX_UPDATE_WINDOW_SHARED_SURFACE = 0x80000003;
const ULONG DWMCMD_DX_UPDATE_WINDOW_REDIRECTION_BLT_SURFACE = 0x80000004;
const ULONG DWMCMD_DX_SET_CONTENT_HOSTING_INFORMATION = 0x80000005;
const ULONG DWMCMD_SET_PRESENT_PARAMETERS = 0x8000000D;
const ULONG DWMCMD_PRESENT_PARAMETERS_REPLY = 0x8000000E;       // a reply tag, not a message
const ULONG DWMCMD_MODIFY_PREVIOUS_DX_FRAME_DURATION = 0x8000000F;
const ULONG DWMCMD_SET_DX_FRAME_DURATION = 0x80000010;

#pragma pack(push, 4)

// 0x4000000D DwmGetTransportAttributes: the request is the id alone. Reply (12): dwm
// CRedirectionInfo::ProcessRedirectionGetTransportAttributes.
struct DWM_TRANSPORT_ATTRIBUTES_REPLY
{
    ULONG uTag;                 // +0x00 0x4000000F
    BOOL fIsConnected;          // +0x04
    DWORD dwUnused;             // +0x08
};
static_assert(sizeof(DWM_TRANSPORT_ATTRIBUTES_REPLY) == 12, "DWM_TRANSPORT_ATTRIBUTES_REPLY layout");

// 0x4000001C DwmEnableComposition (8): dwm CRedirectionState::ProcessCommand, DataLength 16.
struct DWM_ENABLE_COMPOSITION
{
    ULONG uCommand;             // +0x00
    UINT uCompositionAction;    // +0x04 0..2
};
static_assert(sizeof(DWM_ENABLE_COMPOSITION) == 8, "DWM_ENABLE_COMPOSITION layout");

// 0x4000002D DwmEnableMMCSS (8): dwm EnableMMCSS, DataLength 16.
struct DWM_ENABLE_MMCSS
{
    ULONG uCommand;             // +0x00
    BOOL fEnableMMCSS;          // +0x04
};
static_assert(sizeof(DWM_ENABLE_MMCSS) == 8, "DWM_ENABLE_MMCSS layout");

// 0x40000030 DwmpIsCompositionCapable (12, the reply in the same buffer): dwm IsCompositionCapable, DataLength 20.
struct DWM_IS_COMPOSITION_CAPABLE
{
    ULONG uCommand;             // +0x00
    DWORD dwReserved;           // +0x04 the export's first argument
    BOOL fCapable;              // +0x08 the reply; the original leaves it uninitialized in the request
};
static_assert(sizeof(DWM_IS_COMPOSITION_CAPABLE) == 12, "DWM_IS_COMPOSITION_CAPABLE layout");

// 0x40000035 DwmpGetGlobalState (24, the reply in the same buffer): udwm GetGlobalState.
struct DWM_GLOBAL_STATE
{
    ULONG uCommand;             // +0x00
    BYTE rgbState[20];          // +0x04 in and out
};
static_assert(sizeof(DWM_GLOBAL_STATE) == 24, "DWM_GLOBAL_STATE layout");

// 0x4000003D DwmpActivateLivePreview (32): udwm PostActivateLivePreview.
struct DWM_ACTIVATE_LIVE_PREVIEW
{
    ULONG uCommand;             // +0x00
    BOOL fActivate;             // +0x04
    HWND hwndTarget;            // +0x08
    HWND hwndOwner;             // +0x10
    DWORD dwMode;               // +0x18 1..6
    DWORD dwSequence;           // +0x1C the per-process sequence number
};
static_assert(sizeof(DWM_ACTIVATE_LIVE_PREVIEW) == 32, "DWM_ACTIVATE_LIVE_PREVIEW layout");
static_assert(offsetof(DWM_ACTIVATE_LIVE_PREVIEW, hwndTarget) == 8, "DWM_ACTIVATE_LIVE_PREVIEW layout");

// 0x40000027 DwmpSetColorizationParameters (36): udwm SetColorizationParameters. PROTOCOL: 1.6: after Windows 7 the DWM
// reads the user's saved parameters again, and with dwFlags takes the first five of these.
struct DWM_SET_COLORIZATION_PARAMETERS
{
    ULONG uCommand;             // +0x00
    DWORD rgdwParams[7];        // +0x04
    DWORD dwFlags;              // +0x20 the export's second argument
};
static_assert(sizeof(DWM_SET_COLORIZATION_PARAMETERS) == 36, "DWM_SET_COLORIZATION_PARAMETERS layout");

// 0x40000028 DwmpGetColorizationParameters (32, the reply in the same buffer): udwm GetColorizationParameters.
struct DWM_GET_COLORIZATION_PARAMETERS
{
    ULONG uCommand;             // +0x00
    DWORD rgdwParams[7];        // +0x04 zero in the request
};
static_assert(sizeof(DWM_GET_COLORIZATION_PARAMETERS) == 32, "DWM_GET_COLORIZATION_PARAMETERS layout");

// 0x8000000C DwmpGetCompositionTimingInfoEx (12): dwmredir CWin32Redirection::DwmGetCompositionTimingInfo, DataLength
// 20. The reply is DWM_TIMING_INFO in the port view (g_PortClientWithData's section).
struct DWM_GET_COMPOSITION_TIMING_INFO
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
};
static_assert(sizeof(DWM_GET_COMPOSITION_TIMING_INFO) == 12, "DWM_GET_COMPOSITION_TIMING_INFO layout");

// A thumbnail on the wire: the low dword of the HTHUMBNAIL (the process-wide counter) and the pid (docs/dwmapi.md
// section 12.5).
struct DWM_THUMBNAIL_ID
{
    DWORD dwId;                 // +0x00
    DWORD dwProcessId;          // +0x04
};

// 0x4000001D DwmpRegisterThumbnail (36): udwm RegisterThumbnail.
struct DWM_REGISTER_THUMBNAIL
{
    ULONG uCommand;             // +0x00
    DWM_THUMBNAIL_ID id;        // +0x04
    HWND hwndDestination;       // +0x0C
    HWND hwndSource;            // +0x14
    DWORD dwReserved1;          // +0x1C
    DWORD dwReserved2;          // +0x20
};
static_assert(sizeof(DWM_REGISTER_THUMBNAIL) == 36, "DWM_REGISTER_THUMBNAIL layout");
static_assert(offsetof(DWM_REGISTER_THUMBNAIL, hwndDestination) == 0x0C, "DWM_REGISTER_THUMBNAIL layout");

// 0x4000001F DwmUnregisterThumbnail (12): udwm UnregisterThumbnail.
struct DWM_UNREGISTER_THUMBNAIL
{
    ULONG uCommand;             // +0x00
    DWM_THUMBNAIL_ID id;        // +0x04
};
static_assert(sizeof(DWM_UNREGISTER_THUMBNAIL) == 12, "DWM_UNREGISTER_THUMBNAIL layout");

// 0x40000021 DwmQueryThumbnailSourceSize (20, the reply in the same buffer): udwm QueryThumbnailSourceSize.
struct DWM_QUERY_THUMBNAIL_SOURCE_SIZE
{
    ULONG uCommand;             // +0x00
    DWM_THUMBNAIL_ID id;        // +0x04
    SIZE size;                  // +0x0C zero in the request; the reply
};
static_assert(sizeof(DWM_QUERY_THUMBNAIL_SOURCE_SIZE) == 20, "DWM_QUERY_THUMBNAIL_SOURCE_SIZE layout");

// 0x40000040 DwmpQueryThumbnailType (16, the reply in the same buffer): udwm QueryThumbnailType.
struct DWM_QUERY_THUMBNAIL_TYPE
{
    ULONG uCommand;             // +0x00
    DWM_THUMBNAIL_ID id;        // +0x04
    DWORD dwType;               // +0x0C zero in the request; the reply
};
static_assert(sizeof(DWM_QUERY_THUMBNAIL_TYPE) == 16, "DWM_QUERY_THUMBNAIL_TYPE layout");

// ---- layer 6 -------------------------------------------------------------------------------------------------------

// 0x40000017 DwmDefWindowProc (52, the reply in the same buffer): udwm CWindowList::ProcessSyncDwmMessage, the hit-test
// query.
struct DWM_HIT_TEST_QUERY
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
    UINT msg;                   // +0x0C WM_NCHITTEST or WM_NCLBUTTONDOWN
    POINT pt;                   // +0x10 the lParam's point, in physical coordinates
    WPARAM wParam;              // +0x18
    LPARAM lParam;              // +0x20
    INT iReserved;              // +0x28 -2
    DWORD dwHitTest;            // +0x2C 0 in the request; the reply's hit-test code
    BOOL fHandled;              // +0x30 0 in the request; the reply's
};
static_assert(sizeof(DWM_HIT_TEST_QUERY) == 52, "DWM_HIT_TEST_QUERY layout");
static_assert(offsetof(DWM_HIT_TEST_QUERY, pt) == 0x10, "DWM_HIT_TEST_QUERY layout");
static_assert(offsetof(DWM_HIT_TEST_QUERY, dwHitTest) == 0x2C, "DWM_HIT_TEST_QUERY layout");

// 0x40000019 DwmExtendFrameIntoClientArea (28): dwmredir DwmProcessSyncRequest, NotifyExtendFrameIntoClientAreaRequest;
// DataLength 36.
struct DWM_EXTEND_FRAME_INTO_CLIENT_AREA
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
    MARGINS margins;            // +0x0C
};
static_assert(sizeof(DWM_EXTEND_FRAME_INTO_CLIENT_AREA) == 28, "DWM_EXTEND_FRAME_INTO_CLIENT_AREA layout");

// 0x4000001A DwmDefWindowProc on WM_NCMOUSELEAVE and WM_MOUSELEAVE (12, async): udwm ProcessAsyncDwmMessage,
// MouseLeaveWindow.
struct DWM_MOUSE_LEAVE_WINDOW
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
};
static_assert(sizeof(DWM_MOUSE_LEAVE_WINDOW) == 12, "DWM_MOUSE_LEAVE_WINDOW layout");

// 0x40000020 DwmEnableBlurBehindWindow (28): dwmredir DwmProcessSyncRequest, NotifyBlurBehindWindowRequest; DataLength
// 36. The region's RGNDATA is in the port view (a per-call client's section) when fHasRegion is set and the region is
// not empty.
struct DWM_ENABLE_BLUR_BEHIND_WINDOW
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
    DWORD dwFlags;              // +0x0C DWM_BB_*, 1..7
    BOOL fEnable;               // +0x10
    BOOL fHasRegion;            // +0x14 DWM_BB_BLURREGION with a region handle
    BOOL fTransitionOnMaximized;    // +0x18
};
static_assert(sizeof(DWM_ENABLE_BLUR_BEHIND_WINDOW) == 28, "DWM_ENABLE_BLUR_BEHIND_WINDOW layout");

// 0x4000003E DwmSetIconicThumbnail (24): udwm SetIconicThumbnail. The pixels (top-down 32 bpp, cx * cy * 4 bytes) are in
// the port view (a per-call client's section).
struct DWM_SET_ICONIC_THUMBNAIL
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
    LONG cx;                    // +0x0C
    LONG cy;                    // +0x10
    DWORD dwSITFlags;           // +0x14
};
static_assert(sizeof(DWM_SET_ICONIC_THUMBNAIL) == 24, "DWM_SET_ICONIC_THUMBNAIL layout");

// 0x40000041 DwmSetIconicLivePreviewBitmap (32): udwm SetIconicLivePreviewBitmap. Pixels as 0x4000003E.
struct DWM_SET_ICONIC_LIVE_PREVIEW_BITMAP
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
    LONG cx;                    // +0x0C
    LONG cy;                    // +0x10
    POINT ptClient;             // +0x14 (0, 0) without one
    DWORD dwSITFlags;           // +0x1C
};
static_assert(sizeof(DWM_SET_ICONIC_LIVE_PREVIEW_BITMAP) == 32, "DWM_SET_ICONIC_LIVE_PREVIEW_BITMAP layout");

// 0x40000042 DwmInvalidateIconicBitmaps (12): udwm InvalidateIconicBitmaps.
struct DWM_INVALIDATE_ICONIC_BITMAPS
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
};
static_assert(sizeof(DWM_INVALIDATE_ICONIC_BITMAPS) == 12, "DWM_INVALIDATE_ICONIC_BITMAPS layout");

// ---- layer 7 -------------------------------------------------------------------------------------------------------

// 0x80000001 DwmpDxGetWindowSharedSurface (40): dwmredir CWin32Redirection::DxGetWindowSharedSurface, DataLength 48.
struct DWM_DX_GET_WINDOW_SHARED_SURFACE
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
    ULONGLONG luidAdapter;      // +0x0C
    ULONGLONG ullReserved;      // +0x14 the export's third argument
    DWORD dwFormat;             // +0x1C *pFormat
    DWORD dwFlags;              // +0x20
    DWORD dwAttempt;            // +0x24 0 for the first request, then one more for each retry
};
static_assert(sizeof(DWM_DX_GET_WINDOW_SHARED_SURFACE) == 40, "DWM_DX_GET_WINDOW_SHARED_SURFACE layout");

// Its reply (28; reply DataLength 36). DwmGetDxSharedSurface writes dwFormat and ullSurface of the same buffer when the
// export answers without the DWM.
struct DWM_DX_SHARED_SURFACE_REPLY
{
    ULONG uTag;                 // +0x00 0x80000002
    DWORD dwFormat;             // +0x04
    ULONGLONG ullSurface;       // +0x08
    ULONGLONG ullHandle;        // +0x10 what the export hands back in its last argument
    DWORD dwReserved;           // +0x18
};
static_assert(sizeof(DWM_DX_SHARED_SURFACE_REPLY) == 28, "DWM_DX_SHARED_SURFACE_REPLY layout");

// 0x80000003 DwmpDxUpdateWindowSharedSurface (40, async): dwmredir DxUpdateWindowSharedSurface, DataLength 48.
struct DWM_DX_UPDATE_WINDOW_SHARED_SURFACE
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
    ULONGLONG ullUpdateId;      // +0x0C
    DWORD dwFlags;              // +0x14
    RECT rcDirty;               // +0x18 clipped to the monitor under flag 4; 0 without a rectangle
};
static_assert(sizeof(DWM_DX_UPDATE_WINDOW_SHARED_SURFACE) == 40, "DWM_DX_UPDATE_WINDOW_SHARED_SURFACE layout");

// 0x80000004 DwmpDxUpdateWindowRedirectionBltSurface (64, async): dwmredir DxUpdateWindowRedirBltSurface, DataLength 72.
struct DWM_DX_UPDATE_WINDOW_REDIRECTION_BLT_SURFACE
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
    ULONGLONG rgull[4];         // +0x0C the export's arguments 2 to 5
    DWORD dwFlags;              // +0x2C
    RECT rcDirty;               // +0x30 0 without a rectangle
};
static_assert(sizeof(DWM_DX_UPDATE_WINDOW_REDIRECTION_BLT_SURFACE) == 64,
              "DWM_DX_UPDATE_WINDOW_REDIRECTION_BLT_SURFACE layout");

// 0x80000005 DwmpDxSetContentHostingInformation (16, async): dwmredir DxSetContentHostingInfo, DataLength 24.
struct DWM_DX_SET_CONTENT_HOSTING_INFORMATION
{
    ULONG uCommand;             // +0x00
    ULONGLONG ullHost;          // +0x04
    DWORD dwInfo;               // +0x0C
};
static_assert(sizeof(DWM_DX_SET_CONTENT_HOSTING_INFORMATION) == 16, "DWM_DX_SET_CONTENT_HOSTING_INFORMATION layout");

// 0x8000000D DwmSetPresentParameters (52): dwmredir CWin32Redirection::DwmSetPresentParameters, DataLength 60.
struct DWM_SET_PRESENT_PARAMETERS
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
    DWM_PRESENT_PARAMETERS params;  // +0x0C 40 bytes, as the caller gave them
};
static_assert(sizeof(DWM_SET_PRESENT_PARAMETERS) == 52, "DWM_SET_PRESENT_PARAMETERS layout");

// Its reply (8; reply DataLength 16).
struct DWM_PRESENT_PARAMETERS_REPLY
{
    ULONG uTag;                 // +0x00 0x8000000E
    UINT cBuffer;               // +0x04 written back into the caller's parameters
};
static_assert(sizeof(DWM_PRESENT_PARAMETERS_REPLY) == 8, "DWM_PRESENT_PARAMETERS_REPLY layout");

// 0x8000000F DwmModifyPreviousDxFrameDuration (20, async): dwmredir DxModifyFrameDuration, DataLength 28.
struct DWM_MODIFY_PREVIOUS_DX_FRAME_DURATION
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
    BOOL fRelative;             // +0x0C
    INT cRefreshes;             // +0x10
};
static_assert(sizeof(DWM_MODIFY_PREVIOUS_DX_FRAME_DURATION) == 20, "DWM_MODIFY_PREVIOUS_DX_FRAME_DURATION layout");

// 0x80000010 DwmSetDxFrameDuration (16, async): dwmredir DxSetFrameDuration, DataLength 24.
struct DWM_SET_DX_FRAME_DURATION
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
    INT cRefreshes;             // +0x0C
};
static_assert(sizeof(DWM_SET_DX_FRAME_DURATION) == 16, "DWM_SET_DX_FRAME_DURATION layout");

// ---- PROTOCOL: OpenDWM 1.1 (docs/protocol.md; docs/dcomp-plan.md D5) ----------------------------------------------
// OpenDWM's own requests, sent only on a connection of minor 1.1 or later (CApiPortClient::SendRequest), in the layouts
// of 10240's dwmapi (whose ids the DWM's translator renames to these). Receiver: udwm CWindowList::ProcessSyncDwmMessage.

const ULONG DWMCMD_OPENDWM_QUERY_WINDOW_THUMBNAIL_SOURCE_SIZE = 0x4F000014;
const ULONG DWMCMD_OPENDWM_UPDATE_SHARED_VIRTUAL_DESKTOP_VISUAL = 0x4F000016;

// 0x4F000014 DwmpQueryWindowThumbnailSourceSize (24, the reply in the same buffer): udwm QueryWindowThumbnailSourceSize.
// 10240: 0x40000023 (10240 dwmapi 0x180003940).
struct DWM_QUERY_WINDOW_THUMBNAIL_SOURCE_SIZE
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04 the window a thumbnail would show
    BOOL fSourceClientAreaOnly; // +0x0C its client area only
    SIZE size;                  // +0x10 zero in the request; the reply
};
static_assert(sizeof(DWM_QUERY_WINDOW_THUMBNAIL_SOURCE_SIZE) == 24, "DWM_QUERY_WINDOW_THUMBNAIL_SOURCE_SIZE layout");

// 0x4F000016 DwmpUpdateSharedVirtualDesktopVisual (52, no reply payload): udwm UpdateSharedVirtualDesktopVisual. The
// windows are in the request's section: cIncluded HWNDs (8 bytes each), then cExcluded. 10240: 0x40000052 (10240
// dwmapi 0x18000AAF0, its doubles at +0x24 and +0x2C unaligned as here).
struct DWM_UPDATE_SHARED_VIRTUAL_DESKTOP_VISUAL
{
    ULONG uCommand;             // +0x00
    DWM_THUMBNAIL_ID id;        // +0x04 the virtual desktop thumbnail (DwmpCreateSharedVirtualDesktopVisual)
    UINT cIncluded;             // +0x0C windows shown although cloaked (the desktop's own)
    UINT cExcluded;             // +0x10 windows left out although not cloaked
    RECT rcSource;              // +0x14 the part of the screen shown
    double cx;                  // +0x24 the size it is shown at
    double cy;                  // +0x2C
};
static_assert(sizeof(DWM_UPDATE_SHARED_VIRTUAL_DESKTOP_VISUAL) == 52, "DWM_UPDATE_SHARED_VIRTUAL_DESKTOP_VISUAL layout");

// ---- PROTOCOL: OpenDWM 1.2 (docs/protocol.md; docs/flip3d-policy-10240.md §8) ----------------------------------------
// DWMWA_FLIP3D_POLICY. Windows 7's win32k kept a window's Flip3D policy and told the DWM; Windows 8 and later have no
// such attribute. Our dwmapi keeps it in a property of the window on every build, and tells the DWM to read it again.
// The DWM also reads it for each window it learns of, so a policy outlives a DWM restart, as win32k's did. Sent only on
// a connection of 1.2 or later (CApiPortClient::SendNotification). Receiver: dwmredir DwmProcessAsyncMessage.

const ULONG DWMCMD_OPENDWM_FLIP3D_POLICY_CHANGE = 0x4F00001A;

// The property: the FLIP3DRENDERPOLICY, absent for DWMFLIP3D_DEFAULT. An integer atom, so no atom table is involved
// and the DWM finds it whatever its window station.
const ATOM c_atomFlip3DPolicy = 0x4F01;

// 0x4F00001A DwmSetWindowAttribute(DWMWA_FLIP3D_POLICY) (12, async): dwmredir CMilWindowManager::Flip3DPolicyChange.
// No policy: the DWM reads the property.
struct DWM_FLIP3D_POLICY_CHANGE
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04 the window whose property was written
};
static_assert(sizeof(DWM_FLIP3D_POLICY_CHANGE) == 12, "DWM_FLIP3D_POLICY_CHANGE layout");

// ---- PROTOCOL: OpenDWM 1.3 (docs/protocol.md; docs/accent-plan.md section 3, flag 0x200) ---------------------------
// 10240's DwmpUpdateAccentBlurRect (#159): the part of a window its accent covers. Sent only on a connection of 1.3 or
// later (CApiPortClient::SendRequest), in 10240's layout (whose id the DWM's translator renames to this one). Receiver:
// udwm CWindowList::ProcessSyncDwmMessage.

const ULONG DWMCMD_OPENDWM_UPDATE_ACCENT_BLUR_RECT = 0x4F00001B;

// 0x4F00001B DwmpUpdateAccentBlurRect (28, no reply payload): udwm UpdateAccentBlurRect. 10240: 0x4000006C (10240
// dwmapi 0x180001130).
struct DWM_UPDATE_ACCENT_BLUR_RECT
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04 the window with the accent
    RECT rc;                    // +0x0C in window pixels; an empty one takes the clip away
};
static_assert(sizeof(DWM_UPDATE_ACCENT_BLUR_RECT) == 28, "DWM_UPDATE_ACCENT_BLUR_RECT layout");

// ---- PROTOCOL: OpenDWM 1.4 (docs/protocol.md; docs/dwmapi-stubs-plan.md section 3.2) -------------------------------
// 10240's transitions: a storyboard begins (#138, #145, #148), the caller tags windows with targets (#139, #141, through
// win32k) and changes them, and the storyboard ends (#140); the DWM then animates the tagged windows. Sent only on a
// connection of 1.4 or later, in 10240's layouts (whose ids the DWM's translator renames to these). Receiver: udwm
// CWindowList::ProcessSyncDwmMessage and ProcessAsyncDwmMessage.

const ULONG DWMCMD_OPENDWM_BEGIN_TRANSITION = 0x4F00001C;
const ULONG DWMCMD_OPENDWM_END_TRANSITION = 0x4F00001D;

// 0x4F00001C DwmpBeginTransitionRequestWithGUIDEx (48, the reply in the same buffer): udwm StartTransition. 10240:
// 0x40000047 (10240 dwmapi 0x18000AF10).
struct DWM_BEGIN_TRANSITION
{
    ULONG uCommand;             // +0x00
    int iStoryboard;            // +0x04 the storyboard (DWMTRANSITION_STORYBOARD)
    GUID guid;                  // +0x08 the caller's, or GUID_NULL
    GUID guidClock;             // +0x18 reply: the storyboard's animation clock (GUID_NULL from OpenDWM)
    LARGE_INTEGER liTime;       // +0x28 QueryPerformanceCounter when sent
};
static_assert(sizeof(DWM_BEGIN_TRANSITION) == 48, "DWM_BEGIN_TRANSITION layout");

// 0x4F00001D DwmpEndTransitionRequest (8, async): udwm EndTransition. 10240: 0x40000048 (10240 dwmapi 0x18000B050).
struct DWM_END_TRANSITION
{
    ULONG uCommand;             // +0x00
    int iStoryboard;            // +0x04
};
static_assert(sizeof(DWM_END_TRANSITION) == 8, "DWM_END_TRANSITION layout");

// ---- PROTOCOL: OpenDWM 1.5 (docs/protocol.md; docs/dwmapi-stubs-plan.md sections 3.2, 3.4, 3.6) --------------------
// 10240's DwmpEnableDDASupport (#143), DwmpTransitionBitmap (#144) and the shell's immersive iconic bitmaps (#160, #161).
// Sent only on a connection of 1.5 or later, in 10240's layouts (whose ids the DWM's translator renames to these). On 1.5
// the DWM also takes Windows 7's 0x4000003E SetIconicThumbnail from the shell for an immersive window (#160 with a
// bitmap). Receivers: dwmredir's DwmProcessSyncRequest (0x4F00001F), udwm's CWindowList::ProcessSyncDwmMessage and
// ProcessAsyncDwmMessage (the others).

const ULONG DWMCMD_OPENDWM_ENABLE_DDA_SUPPORT = 0x4F00001F;
const ULONG DWMCMD_OPENDWM_TRANSITION_BITMAP = 0x4F000020;
const ULONG DWMCMD_OPENDWM_SET_IMMERSIVE_ICONIC_COLOR = 0x4F000021;
const ULONG DWMCMD_OPENDWM_SET_IMMERSIVE_ICONIC_NOTIFY_WINDOW = 0x4F000022;

// 0x4F00001F DwmpEnableDDASupport (4, no reply payload): dwmredir. 10240: 0x4000004A (10240 dwmapi 0x180008C50).
struct DWM_ENABLE_DDA_SUPPORT
{
    ULONG uCommand;             // +0x00
};
static_assert(sizeof(DWM_ENABLE_DDA_SUPPORT) == 4, "DWM_ENABLE_DDA_SUPPORT layout");

// 0x4F000020 DwmpTransitionBitmap (64, the pixels in the section as 0x4000003E's, no reply payload): udwm
// TransitionBitmap. 10240: 0x40000069 (10240 dwmapi 0x18000B100).
struct DWM_TRANSITION_BITMAP
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04
    DWORD dwTarget;             // +0x0C DWMTRANSITION_TARGET (0x16: the divider between windows)
    RECT rc1;                   // +0x10
    RECT rc2;                   // +0x20
    RECT rcBitmap;              // +0x30 {0, 0, cx, cy}: the pixels' size
};
static_assert(sizeof(DWM_TRANSITION_BITMAP) == 64, "DWM_TRANSITION_BITMAP layout");

// 0x4F000021 DwmpSetImmersiveIconic without a bitmap (16, no reply payload): udwm SetImmersiveIconicColor. 10240:
// 0x40000055 (10240 dwmapi 0x18000A3C0).
struct DWM_SET_IMMERSIVE_ICONIC_COLOR
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04 an immersive window
    COLORREF crColor;           // +0x0C
};
static_assert(sizeof(DWM_SET_IMMERSIVE_ICONIC_COLOR) == 16, "DWM_SET_IMMERSIVE_ICONIC_COLOR layout");

// 0x4F000022 DwmpSetImmersiveIconicNotifyWindow (12, async): udwm SetImmersiveIconicNotifyWindow. 10240: 0x40000054
// (10240 dwmapi 0x1800046D0).
struct DWM_SET_IMMERSIVE_ICONIC_NOTIFY_WINDOW
{
    ULONG uCommand;             // +0x00
    HWND hwnd;                  // +0x04 a window of the shell's process
};
static_assert(sizeof(DWM_SET_IMMERSIVE_ICONIC_NOTIFY_WINDOW) == 12, "DWM_SET_IMMERSIVE_ICONIC_NOTIFY_WINDOW layout");

#pragma pack(pop)

// The first 45 of the 48 bytes of DWM_THUMBNAIL_PROPERTIES (docs/dwmapi.md section 12.4).
const size_t c_cbThumbnailPropertiesOnWire = 45;

#pragma pack(push, 1)
// 0x4000001E DwmUpdateThumbnailProperties (57): udwm UpdateThumbnailProperties.
struct DWM_UPDATE_THUMBNAIL_PROPERTIES
{
    ULONG uCommand;                                         // +0x00
    DWM_THUMBNAIL_ID id;                                    // +0x04
    BYTE rgbProperties[c_cbThumbnailPropertiesOnWire];      // +0x0C
};
#pragma pack(pop)
static_assert(sizeof(DWM_UPDATE_THUMBNAIL_PROPERTIES) == 57, "DWM_UPDATE_THUMBNAIL_PROPERTIES layout");
