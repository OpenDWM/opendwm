#include "Etw.h"

// {57E0B31D-DE8C-4181-BCD1-F70E880B49FC}
const GUID Microsoft_Windows_Dwm_Redir_Provider =
    {0x57E0B31D, 0xDE8C, 0x4181, {0xBC, 0xD1, 0xF7, 0x0E, 0x88, 0x0B, 0x49, 0xFC}};

MCGEN_TRACE_CONTEXT Microsoft_Windows_Dwm_Redir_Provider_Context;
REGHANDLE Microsoft_Windows_Dwm_RedirHandle;

namespace
{
    const UCHAR c_chAnalytic = 0x10;
    const UCHAR c_levelInfo = 4;
    const ULONGLONG c_keyword = 0x8000000000000001;
}

// Each event's task is its id.
#define REDIR_EVENT(name, id) \
    const EVENT_DESCRIPTOR name = {id, 0, c_chAnalytic, c_levelInfo, 0, id, c_keyword}

REDIR_EVENT(RedirGetSharedHandle_Info, 1);
REDIR_EVENT(RedirUpdateSharedSurface_Info, 2);
REDIR_EVENT(RedirAsyncFlush_Info, 3);
REDIR_EVENT(RedirDxResize_Info, 4);
REDIR_EVENT(RedirGetCompositionTimingInfo_Info, 5);
REDIR_EVENT(RedirModifyFrameDuration_Info, 6);
REDIR_EVENT(RedirDwmUpdate_Info, 7);
REDIR_EVENT(RedirSetLivePreviewExcludeHwnd_Info, 8);
REDIR_EVENT(RedirProcessLogicalSurface_GotLogicalSurface, 9);

// 0x7FF71987428 McGenEventRegister
// Registers once: a handle that is already set is kept. The original has all four arguments built in.
ULONG McGenEventRegister(LPCGUID pProviderId, PENABLECALLBACK pfnEnableCallback, PVOID pCallbackContext,
                         PREGHANDLE pRegHandle)
{
    if (*pRegHandle)
        return ERROR_SUCCESS;
    return EtwEventRegister(pProviderId, pfnEnableCallback, pCallbackContext, pRegHandle);
}

// 0x7FF719929B8 McGenControlCallbackV2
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

// 0x7FF71992988 McGenEventUnregister
ULONG McGenEventUnregister(PREGHANDLE pRegHandle)
{
    if (!*pRegHandle)
        return ERROR_SUCCESS;

    ULONG result = EtwEventUnregister(*pRegHandle);
    *pRegHandle = 0;
    return result;
}

// 0x7FF719939C0 Template_pt
ULONG Template_pt(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, const void *p1, BOOL t2)
{
    EVENT_DATA_DESCRIPTOR rgData[2];
    EventDataDescCreate(&rgData[0], &p1, sizeof(p1));
    EventDataDescCreate(&rgData[1], &t2, sizeof(t2));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x7FF71993A24 Template_pqqpqqp
ULONG Template_pqqpqqp(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, const void *p1, ULONG q2, ULONG q3,
                       const void *p4, ULONG q5, ULONG q6, const void *p7)
{
    EVENT_DATA_DESCRIPTOR rgData[7];
    EventDataDescCreate(&rgData[0], &p1, sizeof(p1));
    EventDataDescCreate(&rgData[1], &q2, sizeof(q2));
    EventDataDescCreate(&rgData[2], &q3, sizeof(q3));
    EventDataDescCreate(&rgData[3], &p4, sizeof(p4));
    EventDataDescCreate(&rgData[4], &q5, sizeof(q5));
    EventDataDescCreate(&rgData[5], &q6, sizeof(q6));
    EventDataDescCreate(&rgData[6], &p7, sizeof(p7));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x7FF71993ADC Template_xxx
ULONG Template_xxx(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONGLONG x1, ULONGLONG x2, ULONGLONG x3)
{
    EVENT_DATA_DESCRIPTOR rgData[3];
    EventDataDescCreate(&rgData[0], &x1, sizeof(x1));
    EventDataDescCreate(&rgData[1], &x2, sizeof(x2));
    EventDataDescCreate(&rgData[2], &x3, sizeof(x3));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x7FF71993F08 Template_qqqqq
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

// 0x7FF71993F98 Template_xn
// The blob's size is built in as 316, sizeof(_DWM_TIMING_INFO_EX), the value its one caller passes in the unused parameter.
ULONG Template_xn(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONGLONG x1, ULONGLONG, const void *pBlob)
{
    EVENT_DATA_DESCRIPTOR rgData[2];
    EventDataDescCreate(&rgData[0], &x1, sizeof(x1));
    EventDataDescCreate(&rgData[1], pBlob, 316);
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x7FF71993FF8 Template_qqqqqp
ULONG Template_qqqqqp(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, ULONG q2, ULONG q3, ULONG q4,
                      ULONG q5, const void *p6)
{
    EVENT_DATA_DESCRIPTOR rgData[6];
    EventDataDescCreate(&rgData[0], &q1, sizeof(q1));
    EventDataDescCreate(&rgData[1], &q2, sizeof(q2));
    EventDataDescCreate(&rgData[2], &q3, sizeof(q3));
    EventDataDescCreate(&rgData[3], &q4, sizeof(q4));
    EventDataDescCreate(&rgData[4], &q5, sizeof(q5));
    EventDataDescCreate(&rgData[5], &p6, sizeof(p6));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x7FF7199452C Template_pqq
ULONG Template_pqq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, const void *p1, ULONG q2, ULONG q3)
{
    EVENT_DATA_DESCRIPTOR rgData[3];
    EventDataDescCreate(&rgData[0], &p1, sizeof(p1));
    EventDataDescCreate(&rgData[1], &q2, sizeof(q2));
    EventDataDescCreate(&rgData[2], &q3, sizeof(q3));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}

// 0x7FF7199577C Template_qq
ULONG Template_qq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, ULONG q2)
{
    EVENT_DATA_DESCRIPTOR rgData[2];
    EventDataDescCreate(&rgData[0], &q1, sizeof(q1));
    EventDataDescCreate(&rgData[1], &q2, sizeof(q2));
    return EtwEventWrite(hProvider, pDescriptor, ARRAYSIZE(rgData), rgData);
}
