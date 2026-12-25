// docs/Globals.md section 3, docs/dwmapi.md section 11: the ETW providers, their event descriptors and the event
// writers. The GUIDs and descriptors are a contract (the manifest in the WEVT_TEMPLATE resource names them).

#include "Etw.h"

// {30336ed4-e327-447c-9de0-51b652c86108}
const GUID Microsoft_Windows_Shell_Core_Provider =
    {0x30336ed4, 0xe327, 0x447c, {0x9d, 0xe0, 0x51, 0xb6, 0x52, 0xc8, 0x61, 0x08}};
// {92ae46d7-6d9c-4727-9ed5-e49af9c24cbf}
const GUID Microsoft_Windows_Dwm_Api_Provider =
    {0x92ae46d7, 0x6d9c, 0x4727, {0x9e, 0xd5, 0xe4, 0x9a, 0xf9, 0xc2, 0x4c, 0xbf}};

MCGEN_TRACE_CONTEXT Microsoft_Windows_Dwm_Api_Provider_Context;
MCGEN_TRACE_CONTEXT Microsoft_Windows_Shell_Core_Provider_Context;

REGHANDLE Microsoft_Windows_Shell_CoreHandle;
REGHANDLE Microsoft_Windows_Dwm_ApiHandle;

namespace
{
    const UCHAR c_chAnalytic = 0x10;
    const UCHAR c_levelInfo = 4;
    const UCHAR c_opStart = 1;
    const UCHAR c_opStop = 2;
    const ULONGLONG c_keywordDwmApi = 0x8000000000000001;
    const ULONGLONG c_keywordShellCore = 0x8001000002010000;
}

// {Id, Version, Channel, Level, Opcode, Task, Keyword}, read from the binary (tools/peek.py).
const EVENT_DESCRIPTOR PerfTrack_InspectorWindow_Begin_Info =
    {0x6A52, 0, c_chAnalytic, c_levelInfo, 0, 0x6A53, c_keywordShellCore};
const EVENT_DESCRIPTOR PerfTrack_InspectorGadget_Begin_Info =
    {0x6A51, 0, c_chAnalytic, c_levelInfo, 0, 0x6A51, c_keywordShellCore};

#define DWMAPI_EVENTS(name, idStart, task)                                                                         \
    const EVENT_DESCRIPTOR name##_Start = {idStart, 0, c_chAnalytic, c_levelInfo, c_opStart, task, c_keywordDwmApi};    \
    const EVENT_DESCRIPTOR name##_Stop = {idStart + 1, 0, c_chAnalytic, c_levelInfo, c_opStop, task, c_keywordDwmApi}

DWMAPI_EVENTS(ApiEnableBlurBehindWindow, 1, 1);
DWMAPI_EVENTS(ApiExtendFrameIntoClientArea, 3, 2);
DWMAPI_EVENTS(ApiGetColorizationColor, 5, 3);
DWMAPI_EVENTS(ApiGetCompositionTimingInfo, 7, 4);
DWMAPI_EVENTS(ApiRegisterThumbnail, 15, 8);
DWMAPI_EVENTS(ApiUnregisterThumbnail, 17, 9);
DWMAPI_EVENTS(ApiUpdateThumbnailProperties, 19, 10);
DWMAPI_EVENTS(ApiSetPresentParameters, 21, 11);
DWMAPI_EVENTS(ApiEnableMMCSS, 23, 12);
DWMAPI_EVENTS(ApiFlush, 25, 13);
DWMAPI_EVENTS(ApiSetIconicThumbnail, 27, 14);
DWMAPI_EVENTS(ApipSetColorizationColor, 41, 21);
DWMAPI_EVENTS(ApipStartupViaUserInit, 43, 22);
DWMAPI_EVENTS(ApipDxGetWindowSharedSurface, 45, 23);
DWMAPI_EVENTS(ApipDxUpdateWindowSharedSurface, 47, 24);
DWMAPI_EVENTS(ApipEnableComposition, 49, 25);
DWMAPI_EVENTS(ApipQueryThumbnailSourceSize, 51, 26);
DWMAPI_EVENTS(ApipRestartComposition, 55, 28);
DWMAPI_EVENTS(ApipIsCompositionCapable, 57, 29);
DWMAPI_EVENTS(ApipGetAssessment, 59, 30);
DWMAPI_EVENTS(ApipGetAssessmentUsage, 61, 31);
DWMAPI_EVENTS(ApipSetAssessmentUsage, 63, 32);
DWMAPI_EVENTS(ApipGetGlobalState, 69, 35);
DWMAPI_EVENTS(ApipActivateLivePreview, 73, 37);
DWMAPI_EVENTS(ApiSetIconicLivePreviewBitmap, 75, 38);
DWMAPI_EVENTS(ApiInvalidateIconicBitmaps, 77, 39);
DWMAPI_EVENTS(ApipDxUpdateWindowRedirectionBltSurface, 79, 40);
DWMAPI_EVENTS(ApipDxSetContentHostingInformation, 81, 41);

#undef DWMAPI_EVENTS

// 0x7FF70F61CC0 McGenEventRegister
// Registers once: a handle that is already set is kept. The original passes McGenControlCallbackV2 whatever the
// argument, which is also what every caller gives it.
ULONG McGenEventRegister(LPCGUID pProviderId, PENABLECALLBACK pfnEnableCallback, PVOID pCallbackContext,
                         PREGHANDLE pRegHandle)
{
    if (*pRegHandle)
        return ERROR_SUCCESS;
    return EtwEventRegister(pProviderId, pfnEnableCallback, pCallbackContext, pRegHandle);
}

// 0x7FF70F611D8 McGenControlCallbackV2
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

// 0x7FF70F641A8 McGenEventUnregister
ULONG McGenEventUnregister(PREGHANDLE pRegHandle)
{
    if (!*pRegHandle)
        return ERROR_SUCCESS;

    ULONG result = EtwEventUnregister(*pRegHandle);
    *pRegHandle = 0;
    return result;
}

// 0x7FF70F66DB8 TemplateEventDescriptor
ULONG TemplateEventDescriptor(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor)
{
    return EtwEventWrite(hProvider, pDescriptor, 0, nullptr);
}

// 0x7FF70F647B8 Template_q
// The one writer whose handle is an argument: DwmpActivateLivePreview writes to Shell-Core with it.
ULONG Template_q(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1)
{
    EVENT_DATA_DESCRIPTOR rgData[1];
    EventDataDescCreate(&rgData[0], &q1, sizeof(q1));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x7FF70F69540 Template_p
ULONG Template_p(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, const void *p1)
{
    EVENT_DATA_DESCRIPTOR rgData[1];
    EventDataDescCreate(&rgData[0], &p1, sizeof(p1));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x7FF70F694E0 Template_qp
ULONG Template_qp(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, const void *p2)
{
    EVENT_DATA_DESCRIPTOR rgData[2];
    EventDataDescCreate(&rgData[0], &q1, sizeof(q1));
    EventDataDescCreate(&rgData[1], &p2, sizeof(p2));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x7FF70F67610 Template_qq
// The original always writes ApipEnableComposition_Stop.
ULONG Template_qq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, ULONG q2)
{
    EVENT_DATA_DESCRIPTOR rgData[2];
    EventDataDescCreate(&rgData[0], &q1, sizeof(q1));
    EventDataDescCreate(&rgData[1], &q2, sizeof(q2));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x7FF70F66C40 Template_tpq
ULONG Template_tpq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, BOOL t1, const void *p2, ULONG q3)
{
    EVENT_DATA_DESCRIPTOR rgData[3];
    EventDataDescCreate(&rgData[0], &t1, sizeof(t1));
    EventDataDescCreate(&rgData[1], &p2, sizeof(p2));
    EventDataDescCreate(&rgData[2], &q3, sizeof(q3));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x7FF70F67E80 Template_qpq
// The original always writes ApipDxSetContentHostingInformation_Stop.
ULONG Template_qpq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, const void *p2, ULONG q3)
{
    EVENT_DATA_DESCRIPTOR rgData[3];
    EventDataDescCreate(&rgData[0], &q1, sizeof(q1));
    EventDataDescCreate(&rgData[1], &p2, sizeof(p2));
    EventDataDescCreate(&rgData[2], &q3, sizeof(q3));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x7FF70F67EF4 Template_qpqqqq
ULONG Template_qpqqqq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, const void *p2, ULONG q3,
                      ULONG q4, ULONG q5, ULONG q6)
{
    EVENT_DATA_DESCRIPTOR rgData[6];
    EventDataDescCreate(&rgData[0], &q1, sizeof(q1));
    EventDataDescCreate(&rgData[1], &p2, sizeof(p2));
    EventDataDescCreate(&rgData[2], &q3, sizeof(q3));
    EventDataDescCreate(&rgData[3], &q4, sizeof(q4));
    EventDataDescCreate(&rgData[4], &q5, sizeof(q5));
    EventDataDescCreate(&rgData[5], &q6, sizeof(q6));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x7FF70F67FA0 Template_qpxxqqxp
// The original always writes ApipDxGetWindowSharedSurface_Stop.
ULONG Template_qpxxqqxp(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, const void *p2,
                        ULONGLONG x3, ULONGLONG x4, ULONG q5, ULONG q6, ULONGLONG x7, const void *p8)
{
    EVENT_DATA_DESCRIPTOR rgData[8];
    EventDataDescCreate(&rgData[0], &q1, sizeof(q1));
    EventDataDescCreate(&rgData[1], &p2, sizeof(p2));
    EventDataDescCreate(&rgData[2], &x3, sizeof(x3));
    EventDataDescCreate(&rgData[3], &x4, sizeof(x4));
    EventDataDescCreate(&rgData[4], &q5, sizeof(q5));
    EventDataDescCreate(&rgData[5], &q6, sizeof(q6));
    EventDataDescCreate(&rgData[6], &x7, sizeof(x7));
    EventDataDescCreate(&rgData[7], &p8, sizeof(p8));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}
