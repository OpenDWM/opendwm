#pragma once

#include <windows.h>
#include <unknwn.h>
#include <uxtheme.h>
#include <d3d9types.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <float.h>

struct MIL_MESSAGE;
struct MIL_CHANNEL__;
struct HMIL_CONNECTION__;
struct HMIL_CONNECTIONMANAGER__;

// Built by dwm.exe (CRedirectionState::StartDesktopComposition) and passed to DwmClientStartup.
// See docs/CDesktopManager.md, "StartupInfo and CompositionInfo".
struct StartupInfo
{
    DWORD dwPreferences;            // +0x00 HKCU/HKLM Software\Microsoft\Windows\DWM bits
    DWORD dwPolicies;               // +0x04 HKLM/HKCU Software\Policies\Microsoft\Windows\DWM bits
    int   dpiX;                     // +0x08 LOGPIXELSX when UseDPIScaling, else 0
    int   dpiY;                     // +0x0C LOGPIXELSY
    BYTE  bReserved10;              // +0x10 0 (Windows 7: fRemoting, dwmredir's TS transport; ../docs/rdp-plan.md D8)
    DWORD dwTransport;              // +0x14 transport only
    UINT  cxMaxTexture;             // +0x18 device max texture width
    UINT  cyMaxTexture;             // +0x1C device max texture height
    bool  fAssessmentRecommendsOpaqueBlend;  // +0x20
    bool  fPowerStateRecommendsOpaqueBlend;  // +0x21
    HRESULT (*pfnTriggeredInfoNotification)(const MIL_MESSAGE *);  // +0x28
    DWORD dwCompositionAssessmentResult;     // +0x30
    HWND  hwndNotify;               // +0x38 OpenDWM: dwm.exe's own window (MitHitTest's rings)
};
static_assert(offsetof(StartupInfo, cxMaxTexture) == 0x18, "StartupInfo layout");
static_assert(offsetof(StartupInfo, fAssessmentRecommendsOpaqueBlend) == 0x20, "StartupInfo layout");
static_assert(offsetof(StartupInfo, pfnTriggeredInfoNotification) == 0x28, "StartupInfo layout");
static_assert(sizeof(StartupInfo) == 0x40, "StartupInfo layout");

// StartupInfo::dwPreferences
enum : DWORD
{
    DWM_PREF_COMPOSITION                  = 0x01,
    DWM_PREF_USE_DPI_SCALING              = 0x02,
    DWM_PREF_ANIMATIONS_SHIFT_KEY         = 0x04,
    DWM_PREF_STARTUP_IN_PROGRESS          = 0x10,   // udwm's own bit: set during startup and redirection shutdown
    DWM_PREF_DISABLE_DYNAMIC_SHUTDOWN_UI  = 0x20,
    DWM_PREF_DISABLE_LOCKING_MEMORY       = 0x40,
};

// StartupInfo::dwPolicies
enum : DWORD
{
    DWM_POLICY_DISALLOW_ANIMATIONS                  = 0x01,
    DWM_POLICY_DISALLOW_COLORIZATION_COLOR_CHANGES  = 0x02,
    DWM_POLICY_DISALLOW_COMPOSITION                 = 0x04,
    DWM_POLICY_DISALLOW_FLIP3D                      = 0x08,
    DWM_POLICY_DEFAULT_COLORIZATION_COLOR_STATE     = 0x10,
};

// Head of dwm.exe's CRedirectionInfo; filled by dwmredir!DwmInitializeTransport.
struct CompositionInfo
{
    HMIL_CONNECTIONMANAGER__ *hConnectionManager;  // +0x00
    HMIL_CONNECTION__        *hConnection;         // +0x08
    MIL_CHANNEL__            *pChannel;            // +0x10 dwm.exe's channel (parent for udwm's)
    // +0x18..: dwm.exe-private (udwm entry points at +0x28/+0x30/+0x38); not read by udwm.
};

// Ordinal exports (src/udwm.def).
HRESULT DwmClientStartup(const StartupInfo *pStartupInfo, CompositionInfo *pCompositionInfo);  // @101
HRESULT DwmClientNotifyRedirectionShutdown();                                                  // @102
HRESULT DwmClientShutdown();                                                                   // @103
