#pragma once

// docs/Globals.md section 2: MilInstrumentation* error reporting, stack capture and asserts. Copied from
// ../dwm/src/Instrumentation.h and checked against this binary (the same code; dwmapi has no MilUnexpectedError).

#include <windows.h>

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

extern StackCaptureFrame g_StackCaptureFrames[256];     // 0x7FF70F6E880
extern volatile LONG g_nCurrentStackCaptureIndex;       // 0x7FF70F6E140
extern bool g_fDisableInstrumentationBreaks;            // 0x7FF70F6E040

// The flags of MilInstrumentationCheckHR: 1 break, 2 the list holds the failures (otherwise the codes to ignore),
// 4 stack capture, 8 break only with a kernel debugger, 0x10 exit on out of memory. This binary passes 1 (the port
// clients and the colorization reader), 4 and 5 (the handles).
void MilInstrumentationCheckHR(ULONG flags, const LONG *const rgList, UINT cList, LONG hr, UINT line);
void MilInstrumentationHandleFailure(UINT category, LONG hr, ULONG flags, UINT line);
void MilInstrumentationBreak(ULONG flags, bool unused = false);
void MilDisableInstrumentationBreaks();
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

// MILERR_WIN32ERROR: what a failed Win32 call that left no error code becomes.
const HRESULT c_hrWin32Error = (HRESULT)0x88980003;

// The last error as an HRESULT (HRESULT_FROM_WIN32 of a positive code, the value itself otherwise), with
// MILERR_WIN32ERROR when the result is not a failure.
inline HRESULT HrFromLastError()
{
    LONG error = (LONG)GetLastError();
    HRESULT hr = error > 0 ? (HRESULT)((error & 0xFFFF) | 0x80070000) : error;
    return hr >= 0 ? c_hrWin32Error : hr;
}
