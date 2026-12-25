// docs/Globals.md section 2: failure instrumentation. Copied from ../dwm/src/Instrumentation.cpp and checked against
// this binary, function by function.

#include "Instrumentation.h"

#include <winternl.h>
#include <string.h>

#include "Registry.h"

extern "C" {
ULONG __cdecl DbgPrintEx(ULONG ComponentId, ULONG Level, PCSTR Format, ...);
ULONG NTAPI DbgPrompt(PCCH Prompt, PCH Response, ULONG Length);
}

StackCaptureFrame g_StackCaptureFrames[256];
volatile LONG g_nCurrentStackCaptureIndex;
bool g_fDisableInstrumentationBreaks;

namespace
{
    const ULONG DPFLTR_DEFAULT_ID = 101;
    const SYSTEM_INFORMATION_CLASS SystemKernelDebuggerInformation = (SYSTEM_INFORMATION_CLASS)35;

    const WCHAR c_szDebugBreakCpp[] = L"d:\\w7rtm\\windows\\dwm\\shared\\util\\utillib\\debugbreak.cpp";

    struct SYSTEM_KERNEL_DEBUGGER_INFORMATION
    {
        BOOLEAN KernelDebuggerEnabled;
        BOOLEAN KernelDebuggerNotPresent;
    };

    volatile LONG s_fStackCaptureRegistered;        // 0x7FF70F6E148

    DWORD g_GUIHandleQuota;                         // 0x7FF70F711A0: 7/8 of GDIProcessHandleQuota, read once

    SYSTEM_KERNEL_DEBUGGER_INFORMATION s_kdEnabled; // 0x7FF70F711E4, filled once by IsKernelDebuggerEnabled
    bool s_fKdEnabledValid;                         // 0x7FF70F711E0
    SYSTEM_KERNEL_DEBUGGER_INFORMATION s_kdPresent = {TRUE, TRUE};  // 0x7FF70F711CC

    // The codes that mean out of memory, which are also MilInstrumentationCheckHR's default ignore list. The original
    // keeps two copies (0x7FF70F6E730 and 0x7FF70F6E758), each filled at its first use; nothing else writes them. The
    // first two entries are the same code.
    const LONG s_rgOOMHResults[9] =
    {
        E_OUTOFMEMORY,
        HRESULT_FROM_WIN32(ERROR_OUTOFMEMORY),
        HRESULT_FROM_WIN32(ERROR_NOT_ENOUGH_MEMORY),
        HRESULT_FROM_WIN32(ERROR_NO_SYSTEM_RESOURCES),
        HRESULT_FROM_WIN32(ERROR_COMMITMENT_LIMIT),
        (LONG)0xD000009A,   // STATUS_INSUFFICIENT_RESOURCES
        (LONG)0xD000012D,   // STATUS_COMMITMENT_LIMIT
        (LONG)0xD0000017,   // STATUS_NO_MEMORY
        (LONG)0xD0000044,   // STATUS_QUOTA_EXCEEDED
    };
}

// 0x7FF70F61D38 MilDisableInstrumentationBreaks
// DllMain calls it at attach, so this DLL never breaks into a debugger on a failed check (docs/dwmapi.md section 10).
void MilDisableInstrumentationBreaks()
{
    g_fDisableInstrumentationBreaks = true;
}

// 0x7FF70F62E10 IsHRInList
bool IsHRInList(LONG hr, const LONG *const rg, UINT c)
{
    for (UINT i = 0; i < c; ++i)
    {
        if (rg[i] == hr)
            return true;
    }
    return false;
}

// 0x7FF70F62E34 IsOOM
bool IsOOM(LONG hr)
{
    return IsHRInList(hr, s_rgOOMHResults, ARRAYSIZE(s_rgOOMHResults));
}

// 0x7FF70F63164 MilInstrumentationCheckHR
// Flag 2: the list holds the failures. Otherwise it holds the codes to ignore, and a null or empty list means the
// default (the out-of-memory codes). An ignored out-of-memory code is still captured under flag 4.
void MilInstrumentationCheckHR(ULONG flags, const LONG *const rgList, UINT cList, LONG hr, UINT line)
{
    bool fOOM = IsOOM(hr);
    if ((flags & 0x10) && fOOM)
    {
        MilInstrumentationHandleFailure(1, hr, flags, line);
        return;
    }

    const LONG *rg = rgList;
    UINT c = cList;
    if (!(flags & 2) && (!rg || !c))
    {
        rg = s_rgOOMHResults;
        c = ARRAYSIZE(s_rgOOMHResults);
    }

    if (IsHRInList(hr, rg, c) == ((flags & 2) != 0))
    {
        MilInstrumentationHandleFailure(1, hr, flags, line);
        return;
    }

    if ((flags & 4) && fOOM)
        DoStackCapture(1, hr, line);
}

// 0x7FF70F63250 MilInstrumentationHandleFailure
void MilInstrumentationHandleFailure(UINT, LONG hr, ULONG flags, UINT line)
{
    if (flags & 4)
        DoStackCapture(2, hr, line);
    if ((flags & 0x10) && IsOOM(hr) && !IsDebuggerPresent())
        ExitProcess(hr);
    if (flags & 1)
        MilInstrumentationBreak(flags, false);
}

// 0x7FF70F62434 EnsureStackCaptureRegisteredWithWER
void EnsureStackCaptureRegisteredWithWER()
{
    if (InterlockedCompareExchange(&s_fStackCaptureRegistered, 1, 0) != 0)
        return;

    HMODULE hKernel32 = GetModuleHandleW(L"kernel32.dll");
    if (!hKernel32)
        return;

    // Resolved at run time, so the import table stays free of WER.
    typedef HRESULT(WINAPI * PFNWERREGISTERMEMORYBLOCK)(PVOID, DWORD);
    PFNWERREGISTERMEMORYBLOCK pfn = (PFNWERREGISTERMEMORYBLOCK)GetProcAddress(hKernel32, "WerRegisterMemoryBlock");
    if (pfn)
    {
        pfn(g_StackCaptureFrames, sizeof(g_StackCaptureFrames));
        pfn((PVOID)&g_nCurrentStackCaptureIndex, sizeof(g_nCurrentStackCaptureIndex));
    }
}

// 0x7FF70F62380 DoStackCapture
// The ring's index is a byte: record 0 is written last, after 255 captures.
void DoStackCapture(UINT skip, LONG hr, UINT line)
{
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
        memset(pFrame->frames, 0xE0, sizeof(pFrame->frames));
}

// 0x7FF70F62370 DoStackCapture
void DoStackCapture(LONG hr, UINT line)
{
    DoStackCapture(0, hr, line);
}

// 0x7FF70F69714 CheckGUIHandleQuota
// The original has GR_GDIOBJECTS, E_OUTOFMEMORY and MILERR_WIN32ERROR built in, its only caller's arguments, and so only
// the GDI quota: 7/8 of HKLM\...\Windows\GDIProcessHandleQuota (default 10000), read when the count first reaches the
// cached quota, which starts at 0.
HRESULT CheckGUIHandleQuota(DWORD uiFlags, HRESULT hrExceeded, HRESULT hrNotExceeded)
{
    DWORD cObjects = GetGuiResources(GetCurrentProcess(), uiFlags);
    if (cObjects >= g_GUIHandleQuota)
    {
        if (!g_GUIHandleQuota)
        {
            DWORD cHandles = 10000;
            HKEY hKey;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Windows", 0,
                              KEY_QUERY_VALUE, &hKey) == ERROR_SUCCESS)
            {
                DWORD type, data, cb = sizeof(data);
                if (RegQueryValueExW(hKey, L"GDIProcessHandleQuota", nullptr, &type, (BYTE *)&data, &cb) ==
                        ERROR_SUCCESS &&
                    type == REG_DWORD && data)
                {
                    cHandles = data;
                }
                RegCloseKey(hKey);
            }
            g_GUIHandleQuota = cHandles - (cHandles >> 3);
        }
        if (cObjects >= g_GUIHandleQuota)
            return hrExceeded;
    }
    return hrNotExceeded;
}

// 0x7FF70F632C0 (unnamed; dwm.exe's BreakForInstrumentation)
// Breaks only when HKLM\Software\Microsoft\Avalon.Graphics\DisableInstrumentationBreaking exists and is 0, and never
// in this DLL, whose DllMain sets g_fDisableInstrumentationBreaks.
bool BreakForInstrumentation()
{
    if (g_fDisableInstrumentationBreaks)
        return false;

    DWORD value = 0;
    if (RegGetHKLMDword(L"Software\\Microsoft\\Avalon.Graphics", L"DisableInstrumentationBreaking", &value))
        return value == 0;
    return false;
}

// 0x7FF70F6329C MilInstrumentationBreak
void MilInstrumentationBreak(ULONG flags, bool)
{
    if (BreakForInstrumentation() &&
        (!(flags & 8) || IsKernelDebuggerPresent() || (!IsDebuggerPresent() && IsKernelDebuggerEnabled())))
    {
        AssertW(L"Unexpected HRESULT in MilInstrumentation* caller", nullptr, L"MilInstrumentationBreak",
                c_szDebugBreakCpp, 0xDE);
    }
}

// 0x7FF70F69DA0 IsKernelDebuggerEnabled
BOOL IsKernelDebuggerEnabled()
{
    if (!s_fKdEnabledValid)
    {
        if (NT_SUCCESS(NtQuerySystemInformation(SystemKernelDebuggerInformation, &s_kdEnabled, sizeof(s_kdEnabled),
                                                nullptr)))
        {
            s_fKdEnabledValid = true;
        }
    }
    return s_kdEnabled.KernelDebuggerEnabled;
}

// 0x7FF70F69DF0 IsKernelDebuggerPresent
// Queries again while a debugger looks attached. A failed query keeps the "not present" reading from then on.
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

// 0x7FF70F69E60 AssertW
// Prints the assertion and asks the debugger what to do (break, go, terminate the process or the thread).
void AssertW(const WCHAR *pszExpression, const WCHAR *pszMessage, const WCHAR *pszFunction, const WCHAR *pszFile,
             ULONG line)
{
    const char *pszFunctionLabel = "";
    const WCHAR *pszFunctionName = L"";
    const char *pszSeparator = "";
    if (pszFunction)
    {
        pszFunctionLabel = "Function: ";
        pszFunctionName = pszFunction;
        pszSeparator = ", ";
    }
    const WCHAR *pszSecond = pszMessage ? pszMessage : L"";
    const WCHAR *pszFirst = pszExpression ? pszExpression : L"";

    for (;;)
    {
        BOOL fKernelDebugger = IsKernelDebuggerPresent();
        char response[2] = {'?', 0};
        if (!fKernelDebugger && IsDebuggerPresent())
            response[0] = 'g';

        DbgPrintEx(DPFLTR_DEFAULT_ID, 0, "\n*** Assertion failed: %ls%ls%ls\n***   %s%ls%sSource: `%ls:%ld`\n\n",
                   pszFirst, (pszExpression && pszMessage) ? L"\n***  " : L"", pszSecond, pszFunctionLabel,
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
