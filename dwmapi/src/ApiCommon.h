#pragma once

// What the exports share: the HRESULT lists of their checks (docs/Globals.md section 2.2), the ETW Start/Stop pair of
// most exports, the MIL error table (docs/dwmapi.md section 7.3) and the Win32 error form.

#include <windows.h>

#include "Etw.h"
#include "Instrumentation.h"

const HRESULT c_hrCompositionDisabled = (HRESULT)0x80263001;   // DWM_E_COMPOSITIONDISABLED
const HRESULT c_hrBadLength = (HRESULT)0x88980090;             // MILERR: a cbSize that is not the expected one

// The lists MilInstrumentationCheckHR gets with flags 4 at the API sites: the failures that are expected (no capture
// unless out of memory).
extern const LONG c_rgApiListTransport[2];      // 0x7FF70F6BEE0 DWM_E_COMPOSITIONDISABLED, E_UNEXPECTED
extern const LONG c_rgApiListPort[1];           // 0x7FF70F6BEE8 DWM_E_COMPOSITIONDISABLED
extern const LONG c_rgApiListArgs[2];           // 0x7FF70F6BEF0 DWM_E_COMPOSITIONDISABLED, E_INVALIDARG
extern const LONG c_rgApiListAccess[3];         // 0x7FF70F6B8C8 DWM_E_COMPOSITIONDISABLED, E_ACCESSDENIED, E_INVALIDARG
extern const LONG c_rgApiListFlip3D[3];         // 0x7FF70F711C0 DWM_E_COMPOSITIONDISABLED, E_ACCESSDENIED, ERROR_NOT_SUPPORTED

extern volatile LONG g_cThumbnailIds;           // 0x7FF70F6E144 the last thumbnail id handed out
extern DWORD g_dwLivePreviewSequence;           // 0x7FF70F6E164 DwmpActivateLivePreview's (not interlocked)

// MilInstrumentationCheckHR(4, list, ...): the form of most API checks.
template <UINT N>
inline void CheckApiHR(const LONG (&rgList)[N], HRESULT hr, UINT line)
{
    MilInstrumentationCheckHR(4, rgList, N, hr, line);
}

// The Start event (no data) and the Stop event (the HRESULT) of an API on Microsoft-Windows-Dwm-Api.
inline void ApiEventStart(const EVENT_DESCRIPTOR &descriptor)
{
    if (DwmApiEventEnabled(descriptor))
        TemplateEventDescriptor(Microsoft_Windows_Dwm_ApiHandle, &descriptor);
}

inline void ApiEventStop(const EVENT_DESCRIPTOR &descriptor, HRESULT hr)
{
    if (DwmApiEventEnabled(descriptor))
        Template_q(Microsoft_Windows_Dwm_ApiHandle, &descriptor, (ULONG)hr);
}

// HRESULT_FROM_WIN32 as the original inlines it: a positive code becomes 0x8007xxxx, anything else passes.
inline HRESULT HResultFromWin32(LONG error)
{
    return error <= 0 ? (HRESULT)error : (HRESULT)((error & 0xFFFF) | 0x80070000);
}

// docs/dwmapi.md section 7.3: the MIL codes the DWM answers with, made public. Inlined in each user.
inline HRESULT TranslateMilError(HRESULT hr)
{
    switch ((ULONG)hr)
    {
    case 0x88980090: return (HRESULT)0x80070018;    // HRESULT_FROM_WIN32(ERROR_BAD_LENGTH)
    case 0x88980091: return (HRESULT)0x80263003;
    case 0x88980092: return (HRESULT)0x80263002;
    case 0x88980094: return (HRESULT)0x80263004;
    case 0x88980095: return (HRESULT)0x80263003;
    case 0x8898009E: return (HRESULT)0x80263005;
    case 0x88982F0C: return (HRESULT)0x80263003;
    }
    return hr;
}
