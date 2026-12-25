#pragma once

// docs/Globals.md section 2: MilInstrumentation* error reporting, stack capture and asserts.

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

extern StackCaptureFrame g_StackCaptureFrames[256];     // 0x10001B6C0
extern volatile LONG g_nCurrentStackCaptureIndex;       // 0x10001B630

// The flags of MilInstrumentationCheckHR: 1 break, 2 the list holds the failures (otherwise the codes to ignore),
// 4 stack capture, 8 break only with a kernel debugger, 0x10 exit on out of memory. Nearly every check passes 5.
void MilInstrumentationCheckHR(ULONG flags, const LONG *const rgList, UINT cList, LONG hr, UINT line);
void MilInstrumentationHandleFailure(UINT category, LONG hr, ULONG flags, UINT line);
void MilInstrumentationBreak(ULONG flags, bool unused = false);
void MilUnexpectedError(LONG hr, const WCHAR *pszCaller);
bool IsOOM(LONG hr);
bool IsHRInList(LONG hr, const LONG *const rg, UINT c);
void EnsureStackCaptureRegisteredWithWER();
void DoStackCapture(UINT skip, LONG hr, UINT line);
void DoStackCapture(LONG hr, UINT line);
bool BreakOnUnexpectedErrors();
bool BreakForInstrumentation();
BOOL IsKernelDebuggerEnabled();
BOOL IsKernelDebuggerPresent();
void AssertW(const WCHAR *pszExpression, const WCHAR *pszMessage, const WCHAR *pszFunction, const WCHAR *pszFile,
             ULONG line);
HRESULT CheckGUIHandleQuota(DWORD uiFlags, HRESULT hrExceeded, HRESULT hrNotExceeded);

// The last error as an HRESULT, with MILERR_WIN32ERROR when the failed call left none.
inline HRESULT HrFromLastError()
{
    HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
    return hr >= 0 ? MILERR_WIN32ERROR : hr;
}
