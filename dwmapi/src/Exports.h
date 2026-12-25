#pragma once

// The 55 exports of dwmapi.dll (docs/dwmapi.md section 2, src/dwmapi.def). The public ones come from the SDK's dwmapi.h,
// with DWMAPI redefined so that it does not declare them dllimport. The SDK header is Windows 10's: it also declares
// exports Windows 7 does not have (never defined here), and its structures have members Windows 7's lack, so sizes and
// ranges come from the binary, not from the header. The private (NONAME) ones are declared below with the signatures
// read from the code; parameter names marked (guess) are not settled yet.
//
// Every export is extern "C" and __stdcall (which is the one x64 convention).

#include <windows.h>
#include <unknwn.h>     // PORT10: DwmpCreateSharedThumbnailVisual takes a DirectComposition device

#define DWMAPI          EXTERN_C HRESULT STDAPICALLTYPE
#define DWMAPI_(type)   EXTERN_C type STDAPICALLTYPE
#include <dwmapi.h>

struct _DWM_ASSESSMENT_INPUT;       // docs/Assessor.md (layer 4); shared with dwm.exe's DoAssessment

// #100 (layer 7) win32k DwmGetDxSharedSurface, port 0x80000001. Names: guess.
DWMAPI DwmpDxGetWindowSharedSurface(HWND hwnd, ULONGLONG luidAdapter, ULONGLONG ullReserved, DWORD dwFlags,
                                    DWORD *pFormat, ULONGLONG *phSurface, ULONGLONG *pullUpdateId);
// #101 (layer 7) win32k DwmHintDxUpdate, port 0x80000003 async.
DWMAPI DwmpDxUpdateWindowSharedSurface(HWND hwnd, ULONGLONG ullUpdateId, DWORD dwFlags, HMONITOR hMonitor,
                                       const RECT *prcDirty);
// #103 (layer 5) port 0x4000002A async.
DWMAPI DwmpRestartComposition();
// #104, #108: retired, E_NOTIMPL. Arguments unknown and unread.
DWMAPI DwmpSetColorizationColor();
// #105 (layer 5) port 0x4000002B.
DWMAPI DwmpStartOrStopFlip3D();
// #106 (layer 5) port 0x40000030.
DWMAPI DwmpIsCompositionCapable(DWORD dwReserved, BOOL *pfCapable);
// #107 (layer 5) port 0x40000035: 20 bytes in and out.
DWMAPI DwmpGetGlobalState(BYTE *pbState);
// #113 (layer 5) port 0x4000003D. mode 1..6.
DWMAPI DwmpActivateLivePreview(BOOL fActivate, HWND hwndTarget, HWND hwndOwner, DWORD dwMode);
// #114 (layer 5) port 0x40000040. Only the low dword of the handle goes on the wire (docs/dwmapi.md section 12.5).
DWMAPI DwmpQueryThumbnailType(HTHUMBNAIL hThumbnail, DWORD *pdwType);
// #115 (layer 3) uxsms message 3.
DWMAPI DwmpStartupViaUserInit(DWORD dwTimeoutMs);
// #118 (layer 4) local.
DWMAPI DwmpGetAssessment(_DWM_ASSESSMENT_INPUT *pInput, BOOL *pfComposition);
// #119 (layer 4) registry CompositionPolicy.
DWMAPI DwmpGetAssessmentUsage(DWORD dwReserved, DWORD *pdwUsage);
// #120 (layer 4) registry CompositionPolicy, usage <= 2.
DWMAPI DwmpSetAssessmentUsage(DWORD dwReserved, DWORD dwUsage);
// #121 (layer 3) uxsms 0x40000025.
DWMAPI DwmpIsSessionDWM(DWORD dwProcessId, BOOL *pfIsSessionDwm);
// #124 (layer 5) port 0x4000001D. The third argument must be 0 (E_INVALIDARG otherwise, docs/dwmapi.md section 13).
DWMAPI DwmpRegisterThumbnail(HWND hwndDestination, HWND hwndSource, DWORD dwReserved1, DWORD dwReserved2,
                             PHTHUMBNAIL phThumbnailId);
// #125 (layer 7) win32k SfmDxBindSwapChain: the window, the runtime's binding (0x218 bytes, src/DxRedirection.cpp) and
// the swap chain's handle out (types from NtUserSfmDxBindSwapChain).
DWMAPI DwmpDxBindSwapChain(HWND hwnd, const void *pBinding, ULONGLONG *phSwapChain);
// #126 (layer 7) win32k SfmDxReleaseSwapChain.
DWMAPI DwmpDxUnbindSwapChain(ULONGLONG ullSwapChain);
// #127 (layer 5) port 0x40000028, registry fallback. Seven dwords.
DWMAPI DwmpGetColorizationParameters(DWORD *pParams);
// #128 (layer 4) win32k IsThreadDesktopComposited.
DWMAPI DwmpDxgiIsThreadDesktopComposited(BOOL *pfComposited);
// #129 (layer 7) DwmEnableComposition(f ? 2 : 0).
DWMAPI DwmpDxgiDisableRedirection(BOOL fRestore);
// #130 (layer 7) DwmEnableComposition(1).
DWMAPI DwmpDxgiEnableRedirection();
// #131 (layer 5) port 0x40000027.
DWMAPI DwmpSetColorizationParameters(const DWORD *pParams, DWORD dwFlags);
// #132 (layer 5) port 0x8000000C, the reply in g_PortClientWithData's section. cbSize 292 or 316.
DWMAPI DwmpGetCompositionTimingInfoEx(HWND hwnd, DWM_TIMING_INFO *pTimingInfo);
// #133 (layer 7) win32k DwmHintDxUpdate, port 0x80000004 async.
DWMAPI DwmpDxUpdateWindowRedirectionBltSurface(HWND hwnd, ULONGLONG ull1, ULONGLONG ull2, ULONGLONG ull3,
                                               ULONGLONG ull4, DWORD dwFlags, const RECT *prcDirty);
// #134 (layer 7) port 0x80000005 async.
DWMAPI DwmpDxSetContentHostingInformation(ULONGLONG ullHost, DWORD dwInfo);

// PORT10: 10240's exports that this dwmapi implements (tools/gen_portable_exports.py's PORTABLE; the others are stubs,
// src/platform/Stubs.cpp).
// 10240's #147 (docs/dcomp-plan.md D5a): a visual made on the caller's DirectComposition device that shows a thumbnail of
// hwndSource, registered with the DWM through the kernel (dcomp's DCompositionRegisterThumbnailVisual). The thumbnail's
// id is a DwmRegisterThumbnail id: DwmUpdateThumbnailProperties and DwmUnregisterThumbnail take it. Names: guess.
DWMAPI DwmpCreateSharedThumbnailVisual(HWND hwndDestination, HWND hwndSource, DWORD dwThumbnailFlags,
                                       const DWM_THUMBNAIL_PROPERTIES *pProperties, IUnknown *pDCompDevice,
                                       void **ppVisual, PHTHUMBNAIL phThumbnailId);
// 10240's #162 (D5a): the size a thumbnail of hwnd shows at scale 1 (the window without its shadow, or its client area).
DWMAPI DwmpQueryWindowThumbnailSourceSize(HWND hwnd, BOOL fSourceClientAreaOnly, SIZE *pSize);
// 10240's #163 (D5b): a visual made on the caller's DirectComposition device that the DWM draws a virtual desktop of
// hwndDestination's desktop into, registered through the kernel (dcomp's DCompositionRegisterVirtualDesktopVisual).
DWMAPI DwmpCreateSharedVirtualDesktopVisual(HWND hwndDestination, IUnknown *pDCompDevice, void **ppVisual,
                                            PHTHUMBNAIL phThumbnailId);
// 10240's #164 (D5b): the windows a virtual desktop thumbnail shows (those not cloaked, less phwndsExcluded, plus
// phwndsIncluded), the part of the screen and the size.
DWMAPI DwmpUpdateSharedVirtualDesktopVisual(HTHUMBNAIL hThumbnailId, const HWND *phwndsIncluded, UINT cIncluded,
                                            const HWND *phwndsExcluded, UINT cExcluded, const RECT *prcSource,
                                            const SIZE *pSize);
// 10240's #159 (docs/accent-plan.md section 3, flag 0x200): the part of hwnd its accent covers, in window pixels (the
// taskbar thumbnails' glass). An empty rectangle takes the clip away.
DWMAPI DwmpUpdateAccentBlurRect(HWND hwnd, const RECT *prc);
// 10240's #139 and #141: the transition (animation) the DWM plays for hwnd, through win32k (user32's
// SetWindowCompositionTransition, kernel message 0x4000002B). The five rectangles are optional: the second needs the
// first, the fourth the third (win32k's check). The DWM plays them between #138 and #140 (docs/dwmapi-stubs-plan.md).
DWMAPI DwmpTransitionWindow(HWND hwnd, DWORD dwTarget);
DWMAPI DwmpTransitionWindowWithRects(HWND hwnd, DWORD dwTarget, const RECT *prc1, const RECT *prc2, const RECT *prc3,
                                     const RECT *prc4, const RECT *prc5);
// 10240's #138, #145 and #148: a storyboard begins (OpenDWM 1.4's 0x4F00001C). The windows tagged with its targets that
// change before #140 ends it are animated (docs/dwmapi-stubs-plan.md section 3.2). pGuid may be null; pGuidClock receives
// the storyboard's animation clock, GUID_NULL from OpenDWM.
DWMAPI DwmpBeginTransitionRequest(int iStoryboard);
DWMAPI DwmpBeginTransitionRequestWithGUID(int iStoryboard, const GUID *pGuid);
DWMAPI DwmpBeginTransitionRequestWithGUIDEx(int iStoryboard, const GUID *pGuid, GUID *pGuidClock);
// 10240's #140: the storyboard ends, and its transitions play (OpenDWM 1.4's 0x4F00001D, async).
DWMAPI DwmpEndTransitionRequest(int iStoryboard);
// 10240's #143: the DWM renders all of its next frame, for Desktop Duplication's clients (OpenDWM 1.5's 0x4F00001F).
DWMAPI DwmpEnableDDASupport();
// 10240's #144: a bitmap the DWM draws in transitions (OpenDWM 1.5's 0x4F000020): with target 0x16 the divider beside
// windows, else a bitmap of hwnd's for the target. Names: guess.
DWMAPI DwmpTransitionBitmap(HWND hwnd, HBITMAP hbm, DWORD dwTarget, const RECT *prc1, const RECT *prc2);
// 10240's #160 and #161, the shell's only: the picture of an immersive window the DWM shows without its content (the
// colour alone, or a logo on a plate of the colour), and the window the DWM asks for it (OpenDWM 1.5's 0x4F000021,
// 0x4F000022 and Windows 7's 0x4000003E). Names: guess.
DWMAPI DwmpSetImmersiveIconic(HWND hwnd, HBITMAP hbmLogo, COLORREF crColor, int cxPlate);
DWMAPI DwmpSetImmersiveIconicNotifyWindow(HWND hwnd);
// 10240's #180, DwmTransitionOwnedWindow (public from Windows 8 on; the SDK's dwmapi.h declares it): a transition for an
// owned top-level window of this process.
// 10240's #142: the desktop thumbnail of the default desktop, through win32k (user32's UpdateDefaultDesktopThumbnail,
// kernel message 0x40000049). Both rectangles are required. The DWM does not keep it yet (docs/dwmapi-stubs-plan.md).
DWMAPI DwmpUpdateDesktopThumbnail(HWND hwnd, const RECT *prc1, const RECT *prc2, BOOLEAN fFlag, DWORD dwValue);
// 10240's #205: a security descriptor whose DACL allows dwAccess to this session's DWM account (S-1-5-90-0-<session>),
// from the process heap; DwmpFreeSecurityDescriptor (#206) frees it.
DWMAPI DwmpAllocateSecurityDescriptor(PSECURITY_DESCRIPTOR *ppsd, ACCESS_MASK dwAccess);
DWMAPI_(BOOLEAN) DwmpFreeSecurityDescriptor(PSECURITY_DESCRIPTOR psd);
// 19041's #168 (uxtheme and UXInit, when a theme is loaded): the user's colorization values go from the registry.
DWMAPI DwmpResetColorizationParameters();
// 19041's #170 (lsm, for every session it starts): the session's event that tells lsm the DWM is beyond repair.
DWMAPI DwmpCreateSessionShutdownEvent(DWORD dwSessionId, HANDLE *phEvent);
// 19041's DwmGetUnmetTabRequirements, public: the SDK's dwmapi.h declares it from NTDDI_WIN10_RS4 on, above the version this
// project compiles for. The value is a DWM_TAB_WINDOW_REQUIREMENTS.
DWMAPI DwmGetUnmetTabRequirements(HWND hwndApp, DWORD *pdwRequirements);
