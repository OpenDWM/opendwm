// Globals.md section 3: MilInstrumentation* error reporting, stack capture, asserts, DXGI error translation.
// Source file of the original: d:\w7rtm\windows\dwm\shared\util\utillib\debugbreak.cpp.

#include "Instrumentation.h"
#include "Registry.h"
#include <winternl.h>
#include <strsafe.h>
#include <intrin.h>

#include "platform/Log.h"

// PORT10: a logged 10240 takeover records dwmcore's checks with their callers (docs/win10-plan.md, Phase 4), as dwm.exe's
// and udwm's do. The first 3,000 per process.
static void LogCheck(const wchar_t *pszKind, HRESULT hr, UINT line, void *pvCaller)
{
    static volatile LONG s_cLogged;
    if (InterlockedIncrement(&s_cLogged) <= 3000)
        PlatformLog::Write(L"%s hr 0x%08X line %u (0x%X) caller %p", pszKind, (UINT)hr, line, line, pvCaller);
}

extern "C" {
ULONG __cdecl DbgPrintEx(ULONG ComponentId, ULONG Level, PCSTR Format, ...);
ULONG NTAPI DbgPrompt(PCCH Prompt, PCH Response, ULONG Length);
}

namespace
{
    const ULONG DPFLTR_DEFAULT_ID = 101;
    const SYSTEM_INFORMATION_CLASS SystemKernelDebuggerInformation = (SYSTEM_INFORMATION_CLASS)35;
    const WCHAR c_szDebugBreakFile[] = L"d:\\w7rtm\\windows\\dwm\\shared\\util\\utillib\\debugbreak.cpp";
    const WCHAR c_szAvalonGraphicsKey[] = L"Software\\Microsoft\\Avalon.Graphics";

    struct SYSTEM_KERNEL_DEBUGGER_INFORMATION
    {
        BOOLEAN KernelDebuggerEnabled;
        BOOLEAN KernelDebuggerNotPresent;
    };

    // HRESULTs that mean "out of memory": the IsOOM table (0x7FF4E18A0D8) and the default ignore list of
    // MilInstrumentationCheckHR (0x7FF4E18A0B0) hold the same nine codes. The original fills both on first use.
    // 0xD00000xx are NTSTATUS codes with the customer bit set.
    const HRESULT c_rgOOMHResults[9] =
    {
        E_OUTOFMEMORY,
        HRESULT_FROM_WIN32(ERROR_OUTOFMEMORY),
        HRESULT_FROM_WIN32(ERROR_NOT_ENOUGH_MEMORY),
        HRESULT_FROM_WIN32(ERROR_NO_SYSTEM_RESOURCES),
        HRESULT_FROM_WIN32(ERROR_COMMITMENT_LIMIT),
        (HRESULT)0xD000009A,    // STATUS_INSUFFICIENT_RESOURCES
        (HRESULT)0xD000012D,    // STATUS_COMMITMENT_LIMIT
        (HRESULT)0xD0000017,    // STATUS_NO_MEMORY
        (HRESULT)0xD0000044,    // STATUS_QUOTA_EXCEEDED
    };

    volatile LONG s_fStackCaptureRegistered;            // 0x7FF4E18904C

    DWORD g_GUIHandleQuota;                             // 0x7FF4E195210

    SYSTEM_KERNEL_DEBUGGER_INFORMATION s_kdEnabled;     // 0x7FF4E19534C, filled once by IsKernelDebuggerEnabled
    bool s_fKdEnabledValid;                             // 0x7FF4E195348
    SYSTEM_KERNEL_DEBUGGER_INFORMATION s_kdPresent = { TRUE, TRUE };   // 0x7FF4E195274
}

bool g_fDisableInstrumentationBreaks;
StackCaptureFrame g_StackCaptureFrames[256];
volatile LONG g_nCurrentStackCaptureIndex;

// 0x7FF4E0F6F40 IsHRInList
bool IsHRInList(HRESULT hr, const HRESULT *const rg, UINT c)
{
    for (UINT i = 0; i < c; ++i)
    {
        if (rg[i] == hr)
            return true;
    }
    return false;
}

// 0x7FF4E0F6E40 IsOOM
bool IsOOM(HRESULT hr)
{
    return IsHRInList(hr, c_rgOOMHResults, ARRAYSIZE(c_rgOOMHResults));
}

// 0x7FF4E0F6EA8 MilInstrumentationCheckHR
// Without MILINSTRUMENTATION_TRAPLIST the list holds the expected codes (default: the OOM codes) and any other code is
// reported; with it, only the listed codes are reported. An OOM code is always reported with OOMISFATAL.
void MilInstrumentationCheckHR(ULONG flags, const HRESULT *const rgList, UINT cList, HRESULT hr, UINT line)
{
    LogCheck(L"check", hr, line, _ReturnAddress());
    bool fOOM = IsOOM(hr);
    if ((flags & MILINSTRUMENTATION_OOMISFATAL) && fOOM)
    {
        MilInstrumentationHandleFailure(1, hr, flags, line);
        return;
    }

    if (flags & MILINSTRUMENTATION_TRAPLIST)
    {
        if (IsHRInList(hr, rgList, cList))
        {
            MilInstrumentationHandleFailure(1, hr, flags, line);
            return;
        }
    }
    else
    {
        const HRESULT *rg = rgList;
        UINT c = cList;
        if (!rg || !c)
        {
            rg = c_rgOOMHResults;
            c = ARRAYSIZE(c_rgOOMHResults);
        }
        if (!IsHRInList(hr, rg, c))
        {
            MilInstrumentationHandleFailure(1, hr, flags, line);
            return;
        }
    }

    if ((flags & MILINSTRUMENTATION_STACKCAPTURE) && fOOM)
        DoStackCapture(1, hr, line);
}

// 0x7FF4E154D38 MilInstrumentationHandleFailure
void MilInstrumentationHandleFailure(UINT kind, HRESULT hr, ULONG flags, UINT line)
{
    UNREFERENCED_PARAMETER(kind);

    if (flags & MILINSTRUMENTATION_STACKCAPTURE)
        DoStackCapture(2, hr, line);
    if ((flags & MILINSTRUMENTATION_OOMISFATAL) && IsOOM(hr) && !IsDebuggerPresent())
        ExitProcess(hr);
    if (flags & MILINSTRUMENTATION_BREAK)
        MilInstrumentationBreak(flags, false);
}

// 0x7FF4E110D68 EnsureStackCaptureRegisteredWithWER
void EnsureStackCaptureRegisteredWithWER()
{
    if (InterlockedCompareExchange(&s_fStackCaptureRegistered, 1, 0) != 0)
        return;

    HMODULE hKernel32 = GetModuleHandleW(L"kernel32.dll");
    if (!hKernel32)
        return;

    typedef HRESULT(WINAPI *PFNWERREGISTERMEMORYBLOCK)(PVOID, DWORD);
    PFNWERREGISTERMEMORYBLOCK pfn = (PFNWERREGISTERMEMORYBLOCK)GetProcAddress(hKernel32, "WerRegisterMemoryBlock");
    if (pfn)
    {
        pfn(g_StackCaptureFrames, sizeof(g_StackCaptureFrames));
        pfn((PVOID)&g_nCurrentStackCaptureIndex, sizeof(g_nCurrentStackCaptureIndex));
    }
}

// 0x7FF4E110CB4 DoStackCapture
// Records hr, the thread and the line in the next slot of a 256-entry ring, with three return addresses above the
// caller (skip more frames when called from a helper). 0xE0 bytes mark a failed capture.
void DoStackCapture(UINT skip, HRESULT hr, UINT line)
{
    LogCheck(L"capture", hr, line, _ReturnAddress());
    EnsureStackCaptureRegisteredWithWER();

    LONG current, next;
    do
    {
        current = g_nCurrentStackCaptureIndex;
        next = (BYTE)(current + 1);
    } while (InterlockedCompareExchange(&g_nCurrentStackCaptureIndex, next, current) != current);

    StackCaptureFrame *pFrame = &g_StackCaptureFrames[next];
    pFrame->hr = hr;
    pFrame->threadId = GetCurrentThreadId();
    pFrame->line = line;
    memset(pFrame->frames, 0, sizeof(pFrame->frames));
    if (!RtlCaptureStackBackTrace(skip + 1, 3, pFrame->frames, nullptr))
        memset(pFrame->frames, 0xE0, 18);

#ifdef DWMCORE_TRACE
    // The VM's diagnostics (cmake -DDWMCORE_TRACE=ON): every failed check, with the RVAs of its callers.
    HANDLE hFile = CreateFileW(L"C:\\dwmcore_test\\trace.txt", FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (hFile != INVALID_HANDLE_VALUE)
    {
        HMODULE hModule = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(const_cast<LONG *>(&g_nCurrentStackCaptureIndex)), &hModule);
        void *rgpFrames[14] = {};
        USHORT cFrames = RtlCaptureStackBackTrace(skip + 1, 14, rgpFrames, nullptr);
        char szLine[256];
        int cch = wsprintfA(szLine, "%08X line %u t%u:", hr, line, GetCurrentThreadId());
        for (USHORT i = 0; i < cFrames; i++)
            cch += wsprintfA(szLine + cch, " %X", (UINT)(reinterpret_cast<UINT64>(rgpFrames[i]) - reinterpret_cast<UINT64>(hModule)));
        cch += wsprintfA(szLine + cch, "\r\n");
        DWORD cbWritten;
        WriteFile(hFile, szLine, cch, &cbWritten, nullptr);
        CloseHandle(hFile);
    }
#endif
}

// 0x7FF4E110CA4 DoStackCapture
void DoStackCapture(HRESULT hr, UINT line)
{
    DoStackCapture(0, hr, line);
}

// 0x7FF4E155104 IsKernelDebuggerEnabled
BOOL IsKernelDebuggerEnabled()
{
    if (!s_fKdEnabledValid)
    {
        if (NT_SUCCESS(NtQuerySystemInformation(SystemKernelDebuggerInformation, &s_kdEnabled, sizeof(s_kdEnabled),
                                                nullptr)))
            s_fKdEnabledValid = true;
    }
    return s_kdEnabled.KernelDebuggerEnabled;
}

// 0x7FF4E155154 IsKernelDebuggerPresent
// Re-queries while a debugger looks attached; a failed query is treated as "no debugger" from then on.
BOOL IsKernelDebuggerPresent()
{
    if (!s_kdPresent.KernelDebuggerEnabled)
        return FALSE;

    if (s_kdPresent.KernelDebuggerNotPresent)
    {
        if (!NT_SUCCESS(NtQuerySystemInformation(SystemKernelDebuggerInformation, &s_kdPresent, sizeof(s_kdPresent),
                                                 nullptr)))
        {
            s_kdPresent.KernelDebuggerEnabled = TRUE;
            s_kdPresent.KernelDebuggerNotPresent = TRUE;
        }
    }

    return s_kdPresent.KernelDebuggerEnabled && !s_kdPresent.KernelDebuggerNotPresent;
}

// 0x7FF4E1551C4 AssertW
// Prints the assertion and asks the debugger what to do (break, go, terminate process or thread).
void AssertW(const WCHAR *pszExpr, const WCHAR *pszMessage, const WCHAR *pszFunction, const WCHAR *pszFile, ULONG line)
{
    const char *pszFunctionLabel = "";
    const WCHAR *pszFunctionName = L"";
    const char *pszSeparator = "";
    if (pszFunction)
    {
        pszSeparator = ", ";
        pszFunctionName = pszFunction;
        pszFunctionLabel = "Function: ";
    }
    const WCHAR *pszMessageText = pszMessage ? pszMessage : L"";
    const WCHAR *pszExprText = pszExpr ? pszExpr : L"";

    for (;;)
    {
        BOOL fKernelDebugger = IsKernelDebuggerPresent();
        char response[2] = { '?', 0 };
        if (!fKernelDebugger && IsDebuggerPresent())
            response[0] = 'g';

        DbgPrintEx(DPFLTR_DEFAULT_ID, 0, "\n*** Assertion failed: %ls%ls%ls\n***   %s%ls%sSource: `%ls:%ld`\n\n",
                   pszExprText, (pszExpr && pszMessage) ? L"\n***  " : L"", pszMessageText, pszFunctionLabel,
                   pszFunctionName, pszSeparator, pszFile, line);

        if (!fKernelDebugger)
        {
            DbgPrintEx(DPFLTR_DEFAULT_ID, 0,
                       "(No kernel debugger is present.) Respond with:\n"
                       "  g                    -- Go (continue)\n"
                       "  eb 0x%p 'p';g  -- terminate Process\n"
                       "  eb 0x%p 't';g  -- terminate Thread\n"
                       " or regular debugging.\n",
                       response, response);
            __debugbreak();
        }

        DbgPrompt("Break, Go (continue), terminate Process, or terminate Thread (bgpt)? ", response, 2);

        switch (response[0])
        {
        case 'b':
        case 'B':
            __debugbreak();
            return;
        case 'g':
        case 'G':
            return;
        case 'i':
        case 'I':
            DbgPrintEx(DPFLTR_DEFAULT_ID, 0, "'i' is only supported with debug builds.\n");
            continue;
        case 'p':
        case 'P':
            TerminateProcess(GetCurrentProcess(), 0xC0000001);
            break;
        case 't':
        case 'T':
            TerminateThread(GetCurrentThread(), 0xC0000001);
            break;
        }
        DbgPrintEx(DPFLTR_DEFAULT_ID, 0, "Unrecognized response.\n");
    }
}

// 0x7FF4E154FB8 sub_7FF4E154FB8
// Breaks only when HKLM\Software\Microsoft\Avalon.Graphics\DisableInstrumentationBreaking exists and is 0.
bool AreInstrumentationBreaksEnabled()
{
    if (g_fDisableInstrumentationBreaks)
        return false;

    DWORD value = 0;
    if (RegGetHKLMDword(c_szAvalonGraphicsKey, L"DisableInstrumentationBreaking", &value))
        return value == 0;
    return false;
}

// 0x7FF4E154F78 sub_7FF4E154F78
// HKLM\Software\Microsoft\Avalon.Graphics\BreakOnUnexpectedErrors != 0.
bool IsBreakOnUnexpectedErrorsEnabled()
{
    DWORD value = 0;
    if (RegGetHKLMDword(c_szAvalonGraphicsKey, L"BreakOnUnexpectedErrors", &value))
        return value != 0;
    return false;
}

// 0x7FF4E1550A0 MilInstrumentationBreak
void MilInstrumentationBreak(ULONG flags, bool unused)
{
    UNREFERENCED_PARAMETER(unused);

    if (AreInstrumentationBreaksEnabled()
        && (!(flags & MILINSTRUMENTATION_BREAKONKERNELDEBUGGER) || IsKernelDebuggerPresent()
            || (!IsDebuggerPresent() && IsKernelDebuggerEnabled())))
    {
        AssertW(L"Unexpected HRESULT in MilInstrumentation* caller", nullptr, L"MilInstrumentationBreak",
                c_szDebugBreakFile, 222);
    }
}

// 0x7FF4E155004 MilUnexpectedError
void MilUnexpectedError(HRESULT hr, const WCHAR *pszCaller)
{
    WCHAR szMessage[256];
    StringCchPrintfW(szMessage, ARRAYSIZE(szMessage), L"MIL FAILURE: Unexpected HRESULT 0x%08x in caller: %s", hr,
                     pszCaller);
    DbgPrintEx(DPFLTR_DEFAULT_ID, 0, "%S\n", szMessage);
    if (IsBreakOnUnexpectedErrorsEnabled())
    {
        AssertW(L"This break is due to an unexpected HRESULT in the caller, not this method.\n"
                L"***   Investigate the stack capture to determine the source of the HRESULT.\n",
                nullptr, L"MilUnexpectedError", c_szDebugBreakFile, 178);
    }
}

// 0x7FF4E16C26C MilShipAssert
// The binary always reports code 86017 (its only caller's value).
void MilShipAssert(ULONG code, HRESULT hr)
{
    HMODULE hNtdll = LoadLibraryW(L"ntdll.dll");
    if (hNtdll)
    {
        typedef void(NTAPI *PFNSHIPASSERT)(ULONG, ULONG);
        PFNSHIPASSERT pfn = (PFNSHIPASSERT)GetProcAddress(hNtdll, "ShipAssert");
        if (pfn)
            pfn(code, hr);
        FreeLibrary(hNtdll);
    }
}

// 0x7FF4E154D9C CheckGUIHandleQuota
// Called after a GDI failure that left no error code: hrOverQuota when the process is within 1/8 of its GDI handle
// quota (HKLM ...\Windows\GDIProcessHandleQuota, default 10000), else hrDefault. The binary hard-codes E_OUTOFMEMORY and
// MILERR_WIN32ERROR, which every caller passes.
HRESULT CheckGUIHandleQuota(DWORD uiFlags, HRESULT hrOverQuota, HRESULT hrDefault)
{
    DWORD cObjects = GetGuiResources(GetCurrentProcess(), uiFlags);
    if (cObjects >= g_GUIHandleQuota)
    {
        if (!g_GUIHandleQuota)
        {
            DWORD quota = 10000;
            HKEY hKey;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Windows", 0,
                              KEY_QUERY_VALUE, &hKey) == ERROR_SUCCESS)
            {
                DWORD type, data, cb = sizeof(data);
                if (RegQueryValueExW(hKey, L"GDIProcessHandleQuota", nullptr, &type, (BYTE *)&data, &cb) == ERROR_SUCCESS
                    && type == REG_DWORD && data)
                    quota = data;
                RegCloseKey(hKey);
            }
            g_GUIHandleQuota = quota - (quota >> 3);
        }
        if (cObjects >= g_GUIHandleQuota)
            return hrOverQuota;
    }
    return hrDefault;
}

// 0x7FF4E0B1864 TranslateDXGIorD3DErrorInContext
// Maps the failures a DXGI/D3D call may return in a given context to the HRESULT dwmcore reports: TRUE with *phrOut set
// when the code is one the context knows, FALSE otherwise. Context 12 sets *phrOut but returns FALSE.
BOOL TranslateDXGIorD3DErrorInContext(HRESULT hr, DXGIFunctionContext::Enum context, HRESULT *phrOut)
{
    // Device lost: removed, reset, not currently available, driver internal error.
    const bool fDeviceLost = hr == DXGI_ERROR_DEVICE_RESET || hr == DXGI_ERROR_DEVICE_REMOVED
                          || hr == DXGI_ERROR_NOT_CURRENTLY_AVAILABLE || hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR;
    // NTSTATUS failures with the customer bit set.
    const bool fStatus = hr == (HRESULT)0xD000007A || hr == (HRESULT)0xD000000D || hr == (HRESULT)0xD0000056
                      || hr == (HRESULT)0xD0000001;
    const HRESULT D3DERR_8876_0873 = (HRESULT)0x88760873;
    const HRESULT D3DERR_OUTOFVIDEOMEMORY_ = (HRESULT)0x8876017C;

    switch ((int)context)
    {
    case 0:
        if (fDeviceLost)
        {
            *phrOut = MILERR_NO_HARDWARE_DEVICE;
            return TRUE;
        }
        return FALSE;

    case 1:
        if (fDeviceLost || hr == DXGI_ERROR_DEVICE_HUNG || hr == D3DERR_OUTOFVIDEOMEMORY_ || hr == DXGI_STATUS_MODE_CHANGED)
        {
            *phrOut = MILERR_NO_HARDWARE_DEVICE;
            return TRUE;
        }
        return FALSE;

    case 2:
        if (hr == DXGI_ERROR_NOT_FOUND || hr == E_INVALIDARG)
        {
            *phrOut = MILERR_DISPLAYSTATEINVALID;
            return TRUE;
        }
        if (fDeviceLost)
        {
            *phrOut = MILERR_NO_HARDWARE_DEVICE;
            return TRUE;
        }
        return FALSE;

    case 3:
        if (hr == DXGI_ERROR_UNSUPPORTED)
        {
            *phrOut = MILERR_DISPLAYSTATEINVALID;
            return TRUE;
        }
        if (fDeviceLost || hr == DXGI_ERROR_NOT_FOUND || hr == DXGI_STATUS_MODE_CHANGED
            || hr == DXGI_ERROR_MODE_CHANGE_IN_PROGRESS)
        {
            *phrOut = MILERR_NO_HARDWARE_DEVICE;
            return TRUE;
        }
        return FALSE;

    case 4:
        if (fStatus || hr == E_INVALIDARG || hr == HRESULT_FROM_WIN32(ERROR_GEN_FAILURE)
            || hr == HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED) || hr == E_ACCESSDENIED)
        {
            *phrOut = MILERR_DISPLAYSTATEINVALID;
            return TRUE;
        }
        if (fDeviceLost)
        {
            *phrOut = MILERR_NO_HARDWARE_DEVICE;
            return TRUE;
        }
        return FALSE;

    case 5:
        if (fStatus || hr == MILERR_WIN32ERROR)
        {
            *phrOut = MILERR_DISPLAYSTATEINVALID;
            return TRUE;
        }
        return FALSE;

    case 6:
        if (fDeviceLost)
        {
            *phrOut = MILERR_NO_HARDWARE_DEVICE;
            return TRUE;
        }
        return FALSE;

    case 7:
        if (hr == D3DERR_8876_0873 || hr == E_INVALIDARG || hr == DXGI_ERROR_DEVICE_REMOVED
            || hr == DXGI_ERROR_DEVICE_RESET || hr == MILERR_DISPLAYSTATEINVALID || hr == MILERR_NO_HARDWARE_DEVICE)
        {
            *phrOut = S_OK;
            return TRUE;
        }
        return FALSE;

    case 8:
        if (hr == D3DERR_8876_0873 || hr == E_INVALIDARG || hr == D3DERR_OUTOFVIDEOMEMORY_ || hr == DXGI_ERROR_NOT_FOUND)
        {
            *phrOut = S_OK;
            return TRUE;
        }
        if (hr == MILERR_ADAPTER_NOT_FOUND)
        {
            *phrOut = MILERR_ADAPTER_NOT_FOUND;
            return TRUE;
        }
        return FALSE;

    case 9:
        if (hr == D3DERR_8876_0873 || hr == E_INVALIDARG || hr == DXGI_ERROR_DEVICE_REMOVED
            || hr == DXGI_ERROR_DEVICE_RESET || hr == D3DERR_OUTOFVIDEOMEMORY_)
        {
            *phrOut = S_OK;
            return TRUE;
        }
        return FALSE;

    case 10:
        if (hr == WINCODEC_ERR_UNSUPPORTEDOPERATION)
        {
            *phrOut = E_OUTOFMEMORY;
            return TRUE;
        }
        return FALSE;

    case 11:
        if (hr == WINCODEC_ERR_NOTINITIALIZED || hr == MILERR_NO_HARDWARE_DEVICE || hr == MILERR_DISPLAYSTATEINVALID
            || hr == D3DERR_8876_0873 || hr == E_INVALIDARG || hr == DXGI_ERROR_DEVICE_REMOVED
            || hr == DXGI_ERROR_DEVICE_RESET || hr == D3DERR_OUTOFVIDEOMEMORY_
            || hr == ERROR_GRAPHICS_PRESENT_REDIRECTION_DISABLED || hr == MILERR_ADAPTER_NOT_FOUND)
        {
            *phrOut = S_OK;
            return TRUE;
        }
        return FALSE;

    case 12:
        if (hr == DXGI_ERROR_DEVICE_RESET || hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_NOT_CURRENTLY_AVAILABLE
            || hr == DXGI_ERROR_DRIVER_INTERNAL_ERROR || hr == D3DERR_8876_0873 || hr == E_INVALIDARG)
        {
            *phrOut = MILERR_DISPLAYSTATEINVALID;
        }
        return FALSE;

    case 13:
        if (hr == E_HANDLE || hr == E_INVALIDARG || hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND)
            || hr == ERROR_GRAPHICS_PRESENT_REDIRECTION_DISABLED)
        {
            *phrOut = S_OK;
            return TRUE;
        }
        return FALSE;

    case 14:
        if (hr == ERROR_GRAPHICS_PRESENT_REDIRECTION_DISABLED || hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) || hr == E_HANDLE)
        {
            *phrOut = S_OK;
            return TRUE;
        }
        return FALSE;

    case 15:
        if (hr == ERROR_GRAPHICS_PRESENT_REDIRECTION_DISABLED || hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) || hr == E_HANDLE
            || hr == E_INVALIDARG)
        {
            *phrOut = S_OK;
            return TRUE;
        }
        return FALSE;
    }
    return FALSE;
}
