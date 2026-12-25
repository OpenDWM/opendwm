#pragma once

// Globals.md section 3: error reporting (MilInstrumentation*, stack capture), asserts and DXGI error translation.

#include "dwmcore.h"

// One record of the stack capture ring, registered with WER so it lands in crash dumps.
struct StackCaptureFrame
{
    HRESULT hr;             // +0x00
    DWORD threadId;         // +0x04
    UINT line;              // +0x08
    DWORD reserved;
    void *frames[3];        // +0x10 return addresses
};
static_assert(sizeof(StackCaptureFrame) == 40, "StackCaptureFrame layout");

extern StackCaptureFrame g_StackCaptureFrames[256];    // 0x7FF4E18FAC0
extern volatile LONG g_nCurrentStackCaptureIndex;      // 0x7FF4E189040 the last record written

void DoStackCapture(UINT skip, HRESULT hr, UINT line);
void DoStackCapture(HRESULT hr, UINT line);
void EnsureStackCaptureRegisteredWithWER();

bool IsOOM(HRESULT hr);
bool IsHRInList(HRESULT hr, const HRESULT *const rg, UINT c);

// Flags of MilInstrumentationCheckHR (Globals.md 3.2).
enum : ULONG
{
    MILINSTRUMENTATION_BREAK                = 0x01,     // MilInstrumentationBreak on a reported failure
    MILINSTRUMENTATION_TRAPLIST             = 0x02,     // the list holds the codes to report (else: the codes to ignore)
    MILINSTRUMENTATION_STACKCAPTURE         = 0x04,     // DoStackCapture on a reported failure (and on an ignored OOM)
    MILINSTRUMENTATION_BREAKONKERNELDEBUGGER = 0x08,    // break only when a kernel debugger can catch it
    MILINSTRUMENTATION_OOMISFATAL           = 0x10,     // report every OOM; exit the process when no debugger is attached
};

void MilInstrumentationCheckHR(ULONG flags, const HRESULT *const rgList, UINT cList, HRESULT hr, UINT line);
void MilInstrumentationHandleFailure(UINT kind, HRESULT hr, ULONG flags, UINT line);
void MilInstrumentationBreak(ULONG flags, bool unused = false);
void MilUnexpectedError(HRESULT hr, const WCHAR *pszCaller);
void MilShipAssert(ULONG code, HRESULT hr);

void AssertW(const WCHAR *pszExpr, const WCHAR *pszMessage, const WCHAR *pszFunction, const WCHAR *pszFile, ULONG line);
BOOL IsKernelDebuggerEnabled();
BOOL IsKernelDebuggerPresent();
bool AreInstrumentationBreaksEnabled();
bool IsBreakOnUnexpectedErrorsEnabled();

extern bool g_fDisableInstrumentationBreaks;    // 0x7FF4E195319

HRESULT CheckGUIHandleQuota(DWORD uiFlags, HRESULT hrOverQuota, HRESULT hrDefault);

// The functions that report DXGI and D3D failures to TranslateDXGIorD3DErrorInContext (the PDB's
// DXGIFunctionContext::Enum; the values are the switch cases, names not known).
namespace DXGIFunctionContext
{
    enum Enum {};
}

BOOL TranslateDXGIorD3DErrorInContext(HRESULT hr, DXGIFunctionContext::Enum context, HRESULT *phrOut);

// ---------------------------------------------------------------------------------------------------------------------
// Call-site helpers. The original traces almost every failure with DoStackCapture(hr, line), where line is the line of
// the check in the original source; keep the numbers, they identify the check.

// HRESULT of a failed Win32 call: HRESULT_FROM_WIN32(GetLastError()), or MILERR_WIN32ERROR when the last error is not a
// failure.
inline HRESULT HrFromLastError()
{
    HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
    if (SUCCEEDED(hr))
        hr = MILERR_WIN32ERROR;
    return hr;
}

// Traces hr when it is a failure; returns it.
inline HRESULT TraceHR(HRESULT hr, UINT line)
{
    if (FAILED(hr))
        DoStackCapture(hr, line);
    return hr;
}

// `hr = expr`; on failure trace it with the original line and go to Cleanup.
#define IFC(expr, line)                                                     \
    do                                                                      \
    {                                                                       \
        hr = (expr);                                                        \
        if (FAILED(hr))                                                     \
        {                                                                   \
            DoStackCapture(hr, line);                                       \
            goto Cleanup;                                                   \
        }                                                                   \
    } while (0)

// Sets hr to a failure code, traces it and goes to Cleanup.
#define IFCFAIL(code, line)                                                 \
    do                                                                      \
    {                                                                       \
        hr = (code);                                                        \
        DoStackCapture(hr, line);                                           \
        goto Cleanup;                                                       \
    } while (0)
