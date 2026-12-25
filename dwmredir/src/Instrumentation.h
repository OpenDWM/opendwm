#pragma once

// docs/Globals.md section 4: MilInstrumentation* error reporting, stack capture and asserts.

#include <windows.h>

// The HRESULTs of this module, by value: winerror.h's MILERR_* names are not all the ones this binary means.
const HRESULT c_hrWin32Error = (HRESULT)0x88980003;             // MILERR_WIN32ERROR: a failed Win32 call that left no error code
const HRESULT c_hrMrowReadLockFailed = (HRESULT)0x88980097;     // a reader holds the write lock
const HRESULT c_hrNotInitialized = (HRESULT)0x88982F0C;         // WINCODEC_ERR_NOTINITIALIZED: a row with no data
const HRESULT c_hrArithmeticOverflow = (HRESULT)0x80070216;     // HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW)
const HRESULT c_hrTransportUnavailable = (HRESULT)0x88980416;   // UCEERR_TRANSPORTUNAVAILABLE
const HRESULT c_hrFlushAbandoned = (HRESULT)0x88980414;         // a held flush at shutdown
const HRESULT c_hrCompositionDisabled = (HRESULT)0x80263001;    // DWM_E_COMPOSITIONDISABLED
const HRESULT c_hrVersionMismatch = (HRESULT)0x88982F0B;        // DwmVersionCheck with the wrong number
const HRESULT c_hrNoRenderTarget = (HRESULT)0x88980006;         // a capture with no render target

// One record of the stack capture ring, registered with WER so that it lands in crash dumps.
struct StackCaptureFrame
{
    LONG hr;
    DWORD threadId;
    UINT line;
    DWORD reserved;
    void *frames[3];
};
static_assert(sizeof(StackCaptureFrame) == 40, "StackCaptureFrame layout");

extern StackCaptureFrame g_StackCaptureFrames[256];     // 0x7FF7199CC00
extern volatile LONG g_nCurrentStackCaptureIndex;       // 0x7FF7199CB90

// One entry per GetGuiResources flag; only the first is used here. The value is read when the count first reaches the
// cached quota, which starts at 0.
struct GUIHandleQuotaInfo
{
    DWORD cHandles;
    const WCHAR *pszValueName;
};
extern GUIHandleQuotaInfo g_GUIHandleQuota[2];          // 0x7FF7199CB98

// The flags of MilInstrumentationCheckHR: 1 break, 2 the list holds the failures (otherwise the codes to ignore),
// 4 stack capture, 8 break only with a kernel debugger, 0x10 exit on out of memory. Nearly every check passes 5.
void MilInstrumentationCheckHR(ULONG flags, const LONG *const rgList, UINT cList, LONG hr, UINT line);
void MilInstrumentationHandleFailure(UINT category, LONG hr, ULONG flags, UINT line);
void MilInstrumentationBreak(ULONG flags, bool unused = false);
bool IsOOM(LONG hr);
bool IsHRInList(LONG hr, const LONG *const rg, UINT c);
void EnsureStackCaptureRegisteredWithWER();
void DoStackCapture(UINT skip, LONG hr, UINT line);
void DoStackCapture(LONG hr, UINT line);
bool BreakForInstrumentation();
BOOL IsKernelDebuggerEnabled();
BOOL IsKernelDebuggerPresent();
void AssertW(const WCHAR *pszExpression, const WCHAR *pszMessage, const WCHAR *pszFunction, const WCHAR *pszFile,
             ULONG line);
HRESULT CheckGUIHandleQuota(DWORD uiFlags, HRESULT hrExceeded, HRESULT hrNotExceeded);

// The check nearly every failure goes through.
inline HRESULT TraceHR(HRESULT hr, UINT line)
{
    MilInstrumentationCheckHR(5, nullptr, 0, hr, line);
    return hr;
}

// The last error as an HRESULT, with c_hrWin32Error when the failed call left none.
inline HRESULT HrFromLastError()
{
    HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
    return hr >= 0 ? c_hrWin32Error : hr;
}
