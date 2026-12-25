#pragma once

// Globals.md section 3.5: the two ETW providers (the mc.exe-generated registration helpers). The event descriptors and the Template_*
// writers are in EtwEvents.h (generated).

#include "dwmcore.h"
#include <evntprov.h>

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
static_assert(offsetof(MCGEN_TRACE_CONTEXT, IsEnabled) == 0x24, "MCGEN_TRACE_CONTEXT layout");
static_assert(offsetof(MCGEN_TRACE_CONTEXT, Level) == 0x28, "MCGEN_TRACE_CONTEXT layout");

extern const GUID Microsoft_Windows_Dwm_Core_Provider;                              // 0x7FF4E1809C8
extern const GUID Microsoft_Windows_DesktopWindowManager_Diag_Tracing_Provider;     // 0x7FF4E1809D8
extern MCGEN_TRACE_CONTEXT Microsoft_Windows_Dwm_Core_Provider_Context;             // 0x7FF4E18C5E0
extern MCGEN_TRACE_CONTEXT Microsoft_Windows_DesktopWindowManager_Diag_Tracing_Provider_Context;    // 0x7FF4E18FA20
extern REGHANDLE Microsoft_Windows_Dwm_CoreHandle;                                  // 0x7FF4E18CEA0
extern REGHANDLE Microsoft_Windows_DesktopWindowManager_DiagHandle;                 // 0x7FF4E18FA18

ULONG McGenEventRegister(LPCGUID pProviderId, PENABLECALLBACK pfnEnableCallback, PVOID pCallbackContext,
                         PREGHANDLE pRegHandle);
void NTAPI McGenControlCallbackV2(LPCGUID pSourceId, ULONG isEnabled, UCHAR level, ULONGLONG matchAnyKeyword,
                                  ULONGLONG matchAllKeyword, PEVENT_FILTER_DESCRIPTOR pFilterData, PVOID pCallbackContext);
ULONG McGenEventUnregister(PREGHANDLE pRegHandle);
ULONG TemplateEventDescriptor(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor);

// The original's inlined guard at each event: the provider is enabled at this level and for these keywords.
inline bool EtwEnabled(const EVENT_DESCRIPTOR &descriptor)
{
    const MCGEN_TRACE_CONTEXT &context = Microsoft_Windows_Dwm_Core_Provider_Context;
    return context.IsEnabled && (context.Level >= descriptor.Level || context.Level == 0) && (context.MatchAnyKeyword & descriptor.Keyword) != 0 &&
           (context.MatchAllKeyword & descriptor.Keyword) == context.MatchAllKeyword;
}

// The same for the diagnostics provider.
inline bool EtwDiagEnabled(const EVENT_DESCRIPTOR &descriptor)
{
    const MCGEN_TRACE_CONTEXT &context = Microsoft_Windows_DesktopWindowManager_Diag_Tracing_Provider_Context;
    return context.IsEnabled && (context.Level >= descriptor.Level || context.Level == 0) && (context.MatchAnyKeyword & descriptor.Keyword) != 0 &&
           (context.MatchAllKeyword & descriptor.Keyword) == context.MatchAllKeyword;
}

template <typename T> inline void EtwValue(EVENT_DATA_DESCRIPTOR *pData, const T *pValue)
{
    EventDataDescCreate(pData, pValue, sizeof(T));
}

inline void EtwBlob(EVENT_DATA_DESCRIPTOR *pData, const void *p, ULONG cb)
{
    EventDataDescCreate(pData, p, cb);
}

// Writes an event with the given Template_* writer when the provider wants it.
#define ETW_EVENT(writer, descriptor, ...)                                                                                                          do                                                                                                                                              {                                                                                                                                                   if (EtwEnabled(descriptor))                                                                                                                         writer(Microsoft_Windows_Dwm_CoreHandle, &descriptor, __VA_ARGS__);                                                                     } while (0)

// An event without payload.
#define ETW_EVENT0(descriptor)                                                                                                                      do                                                                                                                                              {                                                                                                                                                   if (EtwEnabled(descriptor))                                                                                                                         TemplateEventDescriptor(Microsoft_Windows_Dwm_CoreHandle, &descriptor);                                                                 } while (0)
