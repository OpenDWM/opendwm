#pragma once

// docs/CRedirectionInfo.md: what the lifecycle owns besides its state. CompositionInfo at the head is the contract with
// dwmredir and udwm; the rest is private to dwm.exe.

#include <stddef.h>

#include "CGenericTableMap.h"
#include "DwmImports.h"

class CPortClient;
class CRedirectionState;

struct StartupInfo
{
    DWORD dwPreferences;                    // +0x00
    DWORD dwPolicies;                       // +0x04
    int dpiX;                               // +0x08 LOGPIXELSX with UseDPIScaling, else 0
    int dpiY;                               // +0x0C
    BYTE bReserved10;                       // +0x10 0 (Windows 7: fRemoting, the TS transport; docs/rdp-plan.md D8)
    DWORD dwTransport;                      // +0x14 transport only, always 0 here
    UINT cxMaxTexture;                      // +0x18
    UINT cyMaxTexture;                      // +0x1C
    bool fAssessmentRecommendsOpaqueBlend;  // +0x20
    bool fPowerStateRecommendsOpaqueBlend;  // +0x21
    HRESULT (*pfnTriggeredInfoNotification)(const MIL_MESSAGE *);   // +0x28
    DWORD dwCompositionAssessmentResult;    // +0x30
    HWND hwndNotify;                        // +0x38 OpenDWM: s_hWndNotify
};
static_assert(sizeof(StartupInfo) == 0x40, "StartupInfo layout");
static_assert(offsetof(StartupInfo, cxMaxTexture) == 0x18, "StartupInfo layout");
static_assert(offsetof(StartupInfo, fAssessmentRecommendsOpaqueBlend) == 0x20, "StartupInfo layout");
static_assert(offsetof(StartupInfo, pfnTriggeredInfoNotification) == 0x28, "StartupInfo layout");

typedef HRESULT (*PFN_UDWM_STARTUP)(const StartupInfo *pStartupInfo, CompositionInfo *pCompositionInfo);     // ordinal 101
typedef HRESULT (*PFN_UDWM_VOID)();                                                                         // 102, 103

struct CompositionInfo
{
    HMIL_CONNECTIONMANAGER__ *hConnectionManager;   // +0x00 DwmInitializeTransport
    HMIL_CONNECTION__ *hConnection;                 // +0x08 DwmInitializeTransport
    MIL_CHANNEL__ *pChannel;                        // +0x10
    HANDLE hSessionEvent;                           // +0x18
    bool fHasComposition;                           // +0x20 from the start of bring-up to the end of teardown
    PFN_UDWM_STARTUP pfnStartup;                    // +0x28 uDWM.dll ordinal 101
    PFN_UDWM_VOID pfnStopRedirection;               // +0x30 ordinal 102
    PFN_UDWM_VOID pfnShutdown;                      // +0x38 ordinal 103
};
static_assert(sizeof(CompositionInfo) == 0x40, "CompositionInfo layout");
static_assert(offsetof(CompositionInfo, pChannel) == 0x10, "CompositionInfo layout");
static_assert(offsetof(CompositionInfo, pfnStartup) == 0x28, "CompositionInfo layout");

struct MILCMD_DWM_REDIRECTION_GETTRANSPORTATTRIBUTESREPLY
{
    DWORD uCommand;     // 0x4000000F
    BOOL fIsConnected;  // always 1
    BOOL fIsRemoting;   // the channel's marshal type is 4; dwmapi does not read it
};
static_assert(sizeof(MILCMD_DWM_REDIRECTION_GETTRANSPORTATTRIBUTESREPLY) == 12, "reply layout");

class CRedirectionInfo : public CompositionInfo
{
public:
    ~CRedirectionInfo();

private:
    friend class CRedirectionState;
    friend struct CRedirectionInfoTestAccess;

    // {pid, count}. Pid 4 stands for the kernel.
    struct PROCESSMAPELEMENT
    {
        DWORD dwProcessId;
        DWORD cRefs;
    };

    CRedirectionInfo();

    static void LayoutCheck();

    bool IsDesktopCompositionOverridden();
    HRESULT EnsurexDWM();
    HRESULT KernelRedirectionStartup(CPortClient *pClient);
    HRESULT KernelRedirectionShutdown();
    HRESULT EnableMMCSS(DWORD dwProcessId, bool fEnable, bool fRemoveAll);
    HRESULT PlayingVideo(DWORD dwProcessId, bool fPlaying, bool fRemoveAll);
    HRESULT ProcessRequestEnableChange(DWORD dwProcessId, UINT uAction, bool fRemoveAll, bool *pfNotify);
    HRESULT ProcessRedirectionGetTransportAttributes(MILCMD_DWM_REDIRECTION_GETTRANSPORTATTRIBUTESREPLY *pReply);

    RTL_GENERIC_TABLE m_overrides;      // +0x40 processes that hold composition off
    RTL_GENERIC_TABLE m_mmcss;          // +0x88
    RTL_GENERIC_TABLE m_video;          // +0xD0
    HMODULE m_hUdwm;                    // +0x118 stays loaded once its exports are found
    bool m_fReserved;                   // +0x120 cleared by the constructor, read by nothing
};
static_assert(sizeof(CRedirectionInfo) == 0x128, "CRedirectionInfo layout");
