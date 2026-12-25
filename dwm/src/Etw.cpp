#include "Etw.h"

// {98583AF0-FC93-4E71-96D5-9F8DA716C6B8}
const GUID Microsoft_Windows_Dwm_Udwm_Provider =
    {0x98583AF0, 0xFC93, 0x4E71, {0x96, 0xD5, 0x9F, 0x8D, 0xA7, 0x16, 0xC6, 0xB8}};
// {BC2EEEEC-B77A-4A52-B6A4-DFFB1B1370CB}
const GUID Microsoft_Windows_Dwm_Dwm_Provider =
    {0xBC2EEEEC, 0xB77A, 0x4A52, {0xB6, 0xA4, 0xDF, 0xFB, 0x1B, 0x13, 0x70, 0xCB}};
// {E46EEAD8-0C54-4489-9898-8FA79D059E0E}
const GUID WERSVC_TRIGGER_PROVIDER_GUID =
    {0xE46EEAD8, 0x0C54, 0x4489, {0x98, 0x98, 0x8F, 0xA7, 0x9D, 0x05, 0x9E, 0x0E}};

MCGEN_TRACE_CONTEXT Microsoft_Windows_Dwm_Udwm_Provider_Context;
MCGEN_TRACE_CONTEXT Microsoft_Windows_Dwm_Dwm_Provider_Context;
MCGEN_TRACE_CONTEXT WERSVC_TRIGGER_PROVIDER_GUID_Context;

REGHANDLE Microsoft_Windows_Dwm_UdwmHandle;
REGHANDLE Microsoft_Windows_Dwm_DwmHandle;
REGHANDLE Microsoft_Windows_Feedback_Service_TriggerProviderHandle;

namespace
{
    const UCHAR c_chAnalytic = 0x10;
    const UCHAR c_levelInfo = 4;
    const ULONGLONG c_keyword = 0x8000000000000001;
}

#define DWM_EVENT(name, id, opcode, task) \
    const EVENT_DESCRIPTOR name = {id, 0, c_chAnalytic, c_levelInfo, opcode, task, c_keyword}

DWM_EVENT(RedirectionStateAndInput, 1, 0, 1);
DWM_EVENT(RedirectionStateOutput, 2, 0, 2);
DWM_EVENT(TraceGraphicsCapabilities, 3, 0, 3);
DWM_EVENT(CompositionOverriden, 4, 0, 4);
DWM_EVENT(CompositionEnabledByPolicy, 5, 0, 5);
DWM_EVENT(RemotingCaps, 6, 0, 6);

DWM_EVENT(UdwmProcessLPCMessage_Start, 3, 1, 2);
DWM_EVENT(UdwmProcessLPCMessage_Stop, 4, 2, 2);
DWM_EVENT(UdwmProcessModeChange_Info, 5, 0, 3);
DWM_EVENT(UdwmEstablishTransport_Start, 6, 1, 4);
DWM_EVENT(UdwmEstablishTransport_Stop, 7, 2, 4);
DWM_EVENT(UdwmEstablishDesktopComposition_Start, 10, 1, 6);
DWM_EVENT(UdwmEstablishDesktopComposition_Stop, 11, 2, 6);
DWM_EVENT(UdwmEstablishKernelRedirection_Start, 12, 1, 7);
DWM_EVENT(UdwmEstablishKernelRedirection_Stop, 13, 2, 7);
DWM_EVENT(UdwmRefreshDesktopComposition_Info, 14, 0, 8);

DWM_EVENT(StartTrigger, 0, 0, 1);

// 0x10000587C McGenEventRegister
// Registers once: a handle that is already set is kept. The original always passes McGenControlCallbackV2, which is
// also what every caller gives it.
ULONG McGenEventRegister(LPCGUID pProviderId, PENABLECALLBACK pfnEnableCallback, PVOID pCallbackContext,
                         PREGHANDLE pRegHandle)
{
    if (*pRegHandle)
        return ERROR_SUCCESS;
    return EtwEventRegister(pProviderId, pfnEnableCallback, pCallbackContext, pRegHandle);
}

// 0x1000058A4 McGenControlCallbackV2
// Records the session's level and keywords in the provider's context (enable: isEnabled 1; disable: 0; other control
// codes, such as capture state, are ignored).
void NTAPI McGenControlCallbackV2(LPCGUID, ULONG isEnabled, UCHAR level, ULONGLONG matchAnyKeyword,
                                  ULONGLONG matchAllKeyword, PEVENT_FILTER_DESCRIPTOR, PVOID pCallbackContext)
{
    MCGEN_TRACE_CONTEXT *pContext = static_cast<MCGEN_TRACE_CONTEXT *>(pCallbackContext);
    if (!pContext)
        return;

    if (isEnabled == 0)
    {
        pContext->IsEnabled = 0;
        pContext->Level = 0;
        pContext->MatchAnyKeyword = 0;
        pContext->MatchAllKeyword = 0;
    }
    else if (isEnabled == 1)
    {
        pContext->Level = level;
        pContext->MatchAnyKeyword = matchAnyKeyword;
        pContext->IsEnabled = 1;
        pContext->MatchAllKeyword = matchAllKeyword;
    }
}

// 0x10000EF80 McGenEventUnregister
ULONG McGenEventUnregister(PREGHANDLE pRegHandle)
{
    if (!*pRegHandle)
        return ERROR_SUCCESS;

    ULONG result = EtwEventUnregister(*pRegHandle);
    *pRegHandle = 0;
    return result;
}

// 0x100008800 TemplateEventDescriptor
ULONG TemplateEventDescriptor(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor)
{
    return EtwEventWrite(hProvider, pDescriptor, 0, nullptr);
}

// 0x10000F140 Template_q
ULONG Template_q(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1)
{
    EVENT_DATA_DESCRIPTOR rgData[1];
    EventDataDescCreate(&rgData[0], &q1, sizeof(q1));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x10000E200 Template_qq
// The original has the Dwm handle built in, which is what every caller passes.
ULONG Template_qq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, ULONG q2)
{
    EVENT_DATA_DESCRIPTOR rgData[2];
    EventDataDescCreate(&rgData[0], &q1, sizeof(q1));
    EventDataDescCreate(&rgData[1], &q2, sizeof(q2));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x10000EF10 Template_qqq
// The original has the Udwm handle and UdwmProcessModeChange_Info built in, its only caller's arguments.
ULONG Template_qqq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, ULONG q2, ULONG q3)
{
    EVENT_DATA_DESCRIPTOR rgData[3];
    EventDataDescCreate(&rgData[0], &q1, sizeof(q1));
    EventDataDescCreate(&rgData[1], &q2, sizeof(q2));
    EventDataDescCreate(&rgData[2], &q3, sizeof(q3));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x10000E258 Template_qqqqq
// The original has the Dwm handle and RemotingCaps built in, its only caller's arguments.
ULONG Template_qqqqq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, ULONG q2, ULONG q3, ULONG q4,
                     ULONG q5)
{
    EVENT_DATA_DESCRIPTOR rgData[5];
    EventDataDescCreate(&rgData[0], &q1, sizeof(q1));
    EventDataDescCreate(&rgData[1], &q2, sizeof(q2));
    EventDataDescCreate(&rgData[2], &q3, sizeof(q3));
    EventDataDescCreate(&rgData[3], &q4, sizeof(q4));
    EventDataDescCreate(&rgData[4], &q5, sizeof(q5));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}
