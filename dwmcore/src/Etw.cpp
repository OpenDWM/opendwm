// Globals.md section 3.5: ETW provider registration.

#include "Etw.h"

// {8C9DD1AD-E6E5-4B07-B455-684A9D879900}
const GUID Microsoft_Windows_Dwm_Core_Provider =
    { 0x8C9DD1AD, 0xE6E5, 0x4B07, { 0xB4, 0x55, 0x68, 0x4A, 0x9D, 0x87, 0x99, 0x00 } };
// {31F60101-3703-48EA-8143-451F8DE779D2}
const GUID Microsoft_Windows_DesktopWindowManager_Diag_Tracing_Provider =
    { 0x31F60101, 0x3703, 0x48EA, { 0x81, 0x43, 0x45, 0x1F, 0x8D, 0xE7, 0x79, 0xD2 } };

MCGEN_TRACE_CONTEXT Microsoft_Windows_Dwm_Core_Provider_Context;
MCGEN_TRACE_CONTEXT Microsoft_Windows_DesktopWindowManager_Diag_Tracing_Provider_Context;
REGHANDLE Microsoft_Windows_Dwm_CoreHandle;
REGHANDLE Microsoft_Windows_DesktopWindowManager_DiagHandle;

// 0x7FF4E107250 McGenEventRegister
// Registers once: a handle that is already set is kept.
ULONG McGenEventRegister(LPCGUID pProviderId, PENABLECALLBACK pfnEnableCallback, PVOID pCallbackContext,
                         PREGHANDLE pRegHandle)
{
    if (*pRegHandle)
        return ERROR_SUCCESS;
    return EventRegister(pProviderId, pfnEnableCallback, pCallbackContext, pRegHandle);
}

// 0x7FF4E107278 McGenControlCallbackV2
// Records the session's level and keywords in the provider's context (enable: isEnabled 1; disable: 0; other control
// codes, such as capture state, are ignored).
void NTAPI McGenControlCallbackV2(LPCGUID pSourceId, ULONG isEnabled, UCHAR level, ULONGLONG matchAnyKeyword,
                                  ULONGLONG matchAllKeyword, PEVENT_FILTER_DESCRIPTOR pFilterData, PVOID pCallbackContext)
{
    UNREFERENCED_PARAMETER(pSourceId);
    UNREFERENCED_PARAMETER(pFilterData);

    MCGEN_TRACE_CONTEXT *pContext = static_cast<MCGEN_TRACE_CONTEXT *>(pCallbackContext);
    if (!pContext)
        return;

    if (isEnabled == 0 /* EVENT_CONTROL_CODE_DISABLE_PROVIDER */)
    {
        pContext->IsEnabled = 0;
        pContext->Level = 0;
        pContext->MatchAnyKeyword = 0;
        pContext->MatchAllKeyword = 0;
    }
    else if (isEnabled == 1 /* EVENT_CONTROL_CODE_ENABLE_PROVIDER */)
    {
        pContext->Level = level;
        pContext->MatchAnyKeyword = matchAnyKeyword;
        pContext->IsEnabled = 1;
        pContext->MatchAllKeyword = matchAllKeyword;
    }
}

// 0x7FF4E153F80 McGenEventUnregister
ULONG McGenEventUnregister(PREGHANDLE pRegHandle)
{
    if (!*pRegHandle)
        return ERROR_SUCCESS;

    ULONG result = EventUnregister(*pRegHandle);
    *pRegHandle = 0;
    return result;
}

// 0x7FF4E141180 TemplateEventDescriptor
// An event without payload. The binary always writes to the Dwm-Core provider (every caller passes it).
ULONG TemplateEventDescriptor(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor)
{
    return EventWrite(hProvider, pDescriptor, 0, nullptr);
}
