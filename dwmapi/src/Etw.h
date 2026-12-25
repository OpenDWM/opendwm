#pragma once

// docs/Globals.md section 3, docs/dwmapi.md section 11: the two ETW providers. dwmapi.dll imports the Etw* functions
// from ntdll, not the Event* ones from advapi32. The Dwm-Api provider's manifest is this DLL's WEVT_TEMPLATE resource.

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

extern const GUID Microsoft_Windows_Shell_Core_Provider;                    // 0x7FF70F6B840
extern const GUID Microsoft_Windows_Dwm_Api_Provider;                       // 0x7FF70F6B850

extern MCGEN_TRACE_CONTEXT Microsoft_Windows_Dwm_Api_Provider_Context;      // 0x7FF70F6E780
extern MCGEN_TRACE_CONTEXT Microsoft_Windows_Shell_Core_Provider_Context;   // 0x7FF70F6E828

extern REGHANDLE Microsoft_Windows_Shell_CoreHandle;                        // 0x7FF70F6E810
extern REGHANDLE Microsoft_Windows_Dwm_ApiHandle;                           // 0x7FF70F6E818

// Microsoft-Windows-Shell-Core (DwmpActivateLivePreview). IDA's names, from COMDAT-folded descriptors (guess).
extern const EVENT_DESCRIPTOR PerfTrack_InspectorWindow_Begin_Info;         // 0x7FF70F6BAB8 id 0x6A52
extern const EVENT_DESCRIPTOR PerfTrack_InspectorGadget_Begin_Info;         // 0x7FF70F6BAE8 id 0x6A51

// Microsoft-Windows-Dwm-Api, 0x7FF70F6BB58 to 0x7FF70F6BEC8 in this order.
extern const EVENT_DESCRIPTOR ApiEnableBlurBehindWindow_Start;
extern const EVENT_DESCRIPTOR ApiEnableBlurBehindWindow_Stop;
extern const EVENT_DESCRIPTOR ApiExtendFrameIntoClientArea_Start;
extern const EVENT_DESCRIPTOR ApiExtendFrameIntoClientArea_Stop;
extern const EVENT_DESCRIPTOR ApiGetColorizationColor_Start;
extern const EVENT_DESCRIPTOR ApiGetColorizationColor_Stop;
extern const EVENT_DESCRIPTOR ApiGetCompositionTimingInfo_Start;
extern const EVENT_DESCRIPTOR ApiGetCompositionTimingInfo_Stop;
extern const EVENT_DESCRIPTOR ApiRegisterThumbnail_Start;
extern const EVENT_DESCRIPTOR ApiRegisterThumbnail_Stop;
extern const EVENT_DESCRIPTOR ApiUnregisterThumbnail_Start;
extern const EVENT_DESCRIPTOR ApiUnregisterThumbnail_Stop;
extern const EVENT_DESCRIPTOR ApiUpdateThumbnailProperties_Start;
extern const EVENT_DESCRIPTOR ApiUpdateThumbnailProperties_Stop;
extern const EVENT_DESCRIPTOR ApiSetPresentParameters_Start;
extern const EVENT_DESCRIPTOR ApiSetPresentParameters_Stop;
extern const EVENT_DESCRIPTOR ApiEnableMMCSS_Start;
extern const EVENT_DESCRIPTOR ApiEnableMMCSS_Stop;
extern const EVENT_DESCRIPTOR ApiFlush_Start;
extern const EVENT_DESCRIPTOR ApiFlush_Stop;
extern const EVENT_DESCRIPTOR ApiSetIconicThumbnail_Start;
extern const EVENT_DESCRIPTOR ApiSetIconicThumbnail_Stop;
extern const EVENT_DESCRIPTOR ApipSetColorizationColor_Start;
extern const EVENT_DESCRIPTOR ApipSetColorizationColor_Stop;
extern const EVENT_DESCRIPTOR ApipStartupViaUserInit_Start;
extern const EVENT_DESCRIPTOR ApipStartupViaUserInit_Stop;
extern const EVENT_DESCRIPTOR ApipDxGetWindowSharedSurface_Start;
extern const EVENT_DESCRIPTOR ApipDxGetWindowSharedSurface_Stop;
extern const EVENT_DESCRIPTOR ApipDxUpdateWindowSharedSurface_Start;
extern const EVENT_DESCRIPTOR ApipDxUpdateWindowSharedSurface_Stop;
extern const EVENT_DESCRIPTOR ApipEnableComposition_Start;
extern const EVENT_DESCRIPTOR ApipEnableComposition_Stop;
extern const EVENT_DESCRIPTOR ApipQueryThumbnailSourceSize_Start;
extern const EVENT_DESCRIPTOR ApipQueryThumbnailSourceSize_Stop;
extern const EVENT_DESCRIPTOR ApipRestartComposition_Start;
extern const EVENT_DESCRIPTOR ApipRestartComposition_Stop;
extern const EVENT_DESCRIPTOR ApipIsCompositionCapable_Start;
extern const EVENT_DESCRIPTOR ApipIsCompositionCapable_Stop;
extern const EVENT_DESCRIPTOR ApipGetAssessment_Start;
extern const EVENT_DESCRIPTOR ApipGetAssessment_Stop;
extern const EVENT_DESCRIPTOR ApipGetAssessmentUsage_Start;
extern const EVENT_DESCRIPTOR ApipGetAssessmentUsage_Stop;
extern const EVENT_DESCRIPTOR ApipSetAssessmentUsage_Start;
extern const EVENT_DESCRIPTOR ApipSetAssessmentUsage_Stop;
extern const EVENT_DESCRIPTOR ApipGetGlobalState_Start;
extern const EVENT_DESCRIPTOR ApipGetGlobalState_Stop;
extern const EVENT_DESCRIPTOR ApipActivateLivePreview_Start;
extern const EVENT_DESCRIPTOR ApipActivateLivePreview_Stop;
extern const EVENT_DESCRIPTOR ApiSetIconicLivePreviewBitmap_Start;
extern const EVENT_DESCRIPTOR ApiSetIconicLivePreviewBitmap_Stop;
extern const EVENT_DESCRIPTOR ApiInvalidateIconicBitmaps_Start;
extern const EVENT_DESCRIPTOR ApiInvalidateIconicBitmaps_Stop;
extern const EVENT_DESCRIPTOR ApipDxUpdateWindowRedirectionBltSurface_Start;
extern const EVENT_DESCRIPTOR ApipDxUpdateWindowRedirectionBltSurface_Stop;
extern const EVENT_DESCRIPTOR ApipDxSetContentHostingInformation_Start;
extern const EVENT_DESCRIPTOR ApipDxSetContentHostingInformation_Stop;

ULONG McGenEventRegister(LPCGUID pProviderId, PENABLECALLBACK pfnEnableCallback, PVOID pCallbackContext,
                         PREGHANDLE pRegHandle);
void NTAPI McGenControlCallbackV2(LPCGUID pSourceId, ULONG isEnabled, UCHAR level, ULONGLONG matchAnyKeyword,
                                  ULONGLONG matchAllKeyword, PEVENT_FILTER_DESCRIPTOR pFilterData,
                                  PVOID pCallbackContext);
ULONG McGenEventUnregister(PREGHANDLE pRegHandle);

// The event writers. q is a 4-byte integer, t a 4-byte BOOL, p a pointer and x an 8-byte integer. The original has the
// Dwm-Api handle built into all but Template_q, and the descriptor into Template_qq, Template_qpq and Template_qpxxqqxp
// (their only callers' arguments); here every caller passes both.
ULONG TemplateEventDescriptor(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor);
ULONG Template_q(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1);
ULONG Template_p(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, const void *p1);
ULONG Template_qp(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, const void *p2);
ULONG Template_qq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, ULONG q2);
ULONG Template_tpq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, BOOL t1, const void *p2, ULONG q3);
ULONG Template_qpq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, const void *p2, ULONG q3);
ULONG Template_qpqqqq(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, const void *p2, ULONG q3,
                      ULONG q4, ULONG q5, ULONG q6);
ULONG Template_qpxxqqxp(REGHANDLE hProvider, const EVENT_DESCRIPTOR *pDescriptor, ULONG q1, const void *p2,
                        ULONGLONG x3, ULONGLONG x4, ULONG q5, ULONG q6, ULONGLONG x7, const void *p8);

// The original's inlined guard at each event: the provider is enabled at this level and for these keywords.
inline bool EtwEnabled(const MCGEN_TRACE_CONTEXT &context, const EVENT_DESCRIPTOR &descriptor)
{
    return context.IsEnabled && (context.Level >= descriptor.Level || context.Level == 0) &&
           (context.MatchAnyKeyword & descriptor.Keyword) != 0 &&
           (context.MatchAllKeyword & descriptor.Keyword) == context.MatchAllKeyword;
}

// The guard for a Dwm-Api event (level 4, keyword 0x8000000000000001), the form every API's Start and Stop use.
inline bool DwmApiEventEnabled(const EVENT_DESCRIPTOR &descriptor)
{
    return EtwEnabled(Microsoft_Windows_Dwm_Api_Provider_Context, descriptor);
}
