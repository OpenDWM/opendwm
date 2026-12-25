#pragma once

// docs/Globals.md section 5, docs/dwmredir.md section 10: the Microsoft-Windows-Dwm-Redir provider. Like dwm.exe, this module imports
// the Etw* functions from ntdll, not the Event* ones from advapi32.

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
ULONG NTAPI EtwEventWrite(REGHANDLE RegHandle, PCEVENT_DESCRIPTOR EventDescriptor, ULONG UserDataCount,
                          PEVENT_DATA_DESCRIPTOR UserData);
}

extern const GUID Microsoft_Windows_Dwm_Redir_Provider;             // 0x7FF71997B80
extern MCGEN_TRACE_CONTEXT Microsoft_Windows_Dwm_Redir_Provider_Context;    // 0x7FF7199C9B0
extern REGHANDLE Microsoft_Windows_Dwm_RedirHandle;                 // 0x7FF7199C9F0

extern const EVENT_DESCRIPTOR RedirGetSharedHandle_Info;            // 0x7FF71997C90
extern const EVENT_DESCRIPTOR RedirUpdateSharedSurface_Info;        // 0x7FF71997CA0
extern const EVENT_DESCRIPTOR RedirAsyncFlush_Info;                 // 0x7FF71997CB0
extern const EVENT_DESCRIPTOR RedirDxResize_Info;                   // 0x7FF71997CC0
extern const EVENT_DESCRIPTOR RedirGetCompositionTimingInfo_Info;   // 0x7FF71997CD0
extern const EVENT_DESCRIPTOR RedirModifyFrameDuration_Info;        // 0x7FF71997CE0
extern const EVENT_DESCRIPTOR RedirDwmUpdate_Info;                  // 0x7FF71997CF0
extern const EVENT_DESCRIPTOR RedirSetLivePreviewExcludeHwnd_Info;  // 0x7FF71997D00
extern const EVENT_DESCRIPTOR RedirProcessLogicalSurface_GotLogicalSurface;     // 0x7FF71997D10

ULONG McGenEventRegister(LPCGUID pProviderId, PENABLECALLBACK pfnEnableCallback, PVOID pCallbackContext,
                         PREGHANDLE pRegHandle);
void NTAPI McGenControlCallbackV2(LPCGUID pSourceId, ULONG isEnabled, UCHAR level, ULONGLONG matchAnyKeyword,
                                  ULONGLONG matchAllKeyword, PEVENT_FILTER_DESCRIPTOR pFilterData,
                                  PVOID pCallbackContext);
ULONG McGenEventUnregister(PREGHANDLE pRegHandle);

// Named after the manifest's field types: p a pointer, q a 32-bit value, x a 64-bit value, t a BOOL, n a binary blob. All take
// the handle and descriptor, as each call site does; the original has both built in where there is one caller's worth of them.
ULONG Template_pt(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, const void *p1, BOOL t2);
ULONG Template_pqqpqqp(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, const void *p1, ULONG q2, ULONG q3,
                       const void *p4, ULONG q5, ULONG q6, const void *p7);
ULONG Template_xxx(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONGLONG x1, ULONGLONG x2, ULONGLONG x3);
ULONG Template_qqqqq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, ULONG q2, ULONG q3, ULONG q4,
                     ULONG q5);
ULONG Template_xn(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONGLONG x1, ULONGLONG cbBlob, const void *pBlob);
ULONG Template_qqqqqp(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, ULONG q2, ULONG q3, ULONG q4,
                      ULONG q5, const void *p6);
ULONG Template_pqq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, const void *p1, ULONG q2, ULONG q3);
ULONG Template_qq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, ULONG q2);

// The original's inlined guard at each event: the provider is enabled at this level and for these keywords.
inline bool EtwEnabled(const EVENT_DESCRIPTOR &descriptor)
{
    const MCGEN_TRACE_CONTEXT &context = Microsoft_Windows_Dwm_Redir_Provider_Context;
    return context.IsEnabled && (context.Level >= descriptor.Level || context.Level == 0) &&
           (context.MatchAnyKeyword & descriptor.Keyword) != 0 &&
           (context.MatchAllKeyword & descriptor.Keyword) == context.MatchAllKeyword;
}
