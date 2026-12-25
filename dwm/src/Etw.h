#pragma once

// docs/Globals.md section 3, docs/dwm.md section 9: the three ETW providers. dwm.exe imports the Etw* functions from
// ntdll, not the Event* ones from advapi32. The Udwm provider's manifest is in uDWM.dll, which writes to it as well.

#include <windows.h>
#include <evntprov.h>
#include <stddef.h>

// The mc.exe trace context (Win7-era layout: the enable callback fills the fields up to Level).
struct MCGEN_TRACE_CONTEXT
{
    ULONGLONG RegistrationHandle;       // +0x00
    ULONGLONG Logger;                   // +0x08
    ULONGLONG MatchAnyKeyword;          // +0x10
    ULONGLONG MatchAllKeyword;          // +0x18
    ULONG Flags;                        // +0x20
    ULONG IsEnabled;                    // +0x24
    UCHAR Level;                        // +0x28
    UCHAR Reserve;
    USHORT EnableBitsCount;
};
static_assert(offsetof(MCGEN_TRACE_CONTEXT, MatchAnyKeyword) == 0x10, "MCGEN_TRACE_CONTEXT layout");
static_assert(offsetof(MCGEN_TRACE_CONTEXT, IsEnabled) == 0x24, "MCGEN_TRACE_CONTEXT layout");
static_assert(offsetof(MCGEN_TRACE_CONTEXT, Level) == 0x28, "MCGEN_TRACE_CONTEXT layout");

extern "C" {
ULONG NTAPI EtwEventRegister(LPCGUID ProviderId, PENABLECALLBACK EnableCallback, PVOID CallbackContext,
                             PREGHANDLE RegHandle);
ULONG NTAPI EtwEventUnregister(REGHANDLE RegHandle);
BOOLEAN NTAPI EtwEventEnabled(REGHANDLE RegHandle, PCEVENT_DESCRIPTOR EventDescriptor);
ULONG NTAPI EtwEventWrite(REGHANDLE RegHandle, PCEVENT_DESCRIPTOR EventDescriptor, ULONG UserDataCount,
                          PEVENT_DATA_DESCRIPTOR UserData);
}

extern const GUID Microsoft_Windows_Dwm_Udwm_Provider;              // 0x100014DE0
extern const GUID Microsoft_Windows_Dwm_Dwm_Provider;               // 0x100014DF0
extern const GUID WERSVC_TRIGGER_PROVIDER_GUID;                     // 0x100014E00

extern MCGEN_TRACE_CONTEXT Microsoft_Windows_Dwm_Udwm_Provider_Context;     // 0x10001B358
extern MCGEN_TRACE_CONTEXT Microsoft_Windows_Dwm_Dwm_Provider_Context;      // 0x10001B3C8
extern MCGEN_TRACE_CONTEXT WERSVC_TRIGGER_PROVIDER_GUID_Context;            // 0x10001B430

extern REGHANDLE Microsoft_Windows_Dwm_UdwmHandle;                          // 0x10001B410
extern REGHANDLE Microsoft_Windows_Dwm_DwmHandle;                           // 0x10001B508
extern REGHANDLE Microsoft_Windows_Feedback_Service_TriggerProviderHandle;  // 0x10001B428

// Microsoft-Windows-Dwm-Dwm
extern const EVENT_DESCRIPTOR RedirectionStateAndInput;             // 0x1000153F0
extern const EVENT_DESCRIPTOR RedirectionStateOutput;               // 0x100015400
extern const EVENT_DESCRIPTOR TraceGraphicsCapabilities;            // 0x100015410
extern const EVENT_DESCRIPTOR CompositionOverriden;                 // 0x100015420
extern const EVENT_DESCRIPTOR CompositionEnabledByPolicy;           // 0x100015430
extern const EVENT_DESCRIPTOR RemotingCaps;                         // 0x100015440

// Microsoft-Windows-Dwm-Udwm
extern const EVENT_DESCRIPTOR UdwmProcessLPCMessage_Start;          // 0x1000152E0
extern const EVENT_DESCRIPTOR UdwmProcessLPCMessage_Stop;           // 0x1000152F0
extern const EVENT_DESCRIPTOR UdwmProcessModeChange_Info;           // 0x100015130
extern const EVENT_DESCRIPTOR UdwmEstablishTransport_Start;         // 0x100015300
extern const EVENT_DESCRIPTOR UdwmEstablishTransport_Stop;          // 0x100015310
extern const EVENT_DESCRIPTOR UdwmEstablishDesktopComposition_Start;    // 0x100015320
extern const EVENT_DESCRIPTOR UdwmEstablishDesktopComposition_Stop;     // 0x100015330
extern const EVENT_DESCRIPTOR UdwmEstablishKernelRedirection_Start;     // 0x100015340
extern const EVENT_DESCRIPTOR UdwmEstablishKernelRedirection_Stop;      // 0x100015350
extern const EVENT_DESCRIPTOR UdwmRefreshDesktopComposition_Info;       // 0x100015360

// The WER service trigger
extern const EVENT_DESCRIPTOR StartTrigger;                         // 0x100015190

ULONG McGenEventRegister(LPCGUID pProviderId, PENABLECALLBACK pfnEnableCallback, PVOID pCallbackContext,
                         PREGHANDLE pRegHandle);
void NTAPI McGenControlCallbackV2(LPCGUID pSourceId, ULONG isEnabled, UCHAR level, ULONGLONG matchAnyKeyword,
                                  ULONGLONG matchAllKeyword, PEVENT_FILTER_DESCRIPTOR pFilterData,
                                  PVOID pCallbackContext);
ULONG McGenEventUnregister(PREGHANDLE pRegHandle);

ULONG TemplateEventDescriptor(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor);
ULONG Template_q(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1);
ULONG Template_qq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, ULONG q2);
ULONG Template_qqq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, ULONG q2, ULONG q3);
ULONG Template_qqqqq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, ULONG q2, ULONG q3, ULONG q4,
                     ULONG q5);

// The original's inlined guard at each event: the provider is enabled at this level and for these keywords.
inline bool EtwEnabled(const MCGEN_TRACE_CONTEXT &context, const EVENT_DESCRIPTOR &descriptor)
{
    return context.IsEnabled && (context.Level >= descriptor.Level || context.Level == 0) &&
           (context.MatchAnyKeyword & descriptor.Keyword) != 0 &&
           (context.MatchAllKeyword & descriptor.Keyword) == context.MatchAllKeyword;
}
