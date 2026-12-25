#include "Instrumentation.h"

#include <winternl.h>
#include <string.h>

#include "Globals.h"

extern "C" {
ULONG __cdecl DbgPrintEx(ULONG ComponentId, ULONG Level, PCSTR Format, ...);
ULONG NTAPI DbgPrompt(PCCH Prompt, PCH Response, ULONG Length);
}

StackCaptureFrame g_StackCaptureFrames[256];
volatile LONG g_nCurrentStackCaptureIndex;
GUIHandleQuotaInfo g_GUIHandleQuota[2] =
{
    {0, L"GDIProcessHandleQuota"},
    {0, L"USERProcessHandleQuota"},
};

namespace
{
    const ULONG DPFLTR_DEFAULT_ID = 101;
    const SYSTEM_INFORMATION_CLASS SystemKernelDebuggerInformation = (SYSTEM_INFORMATION_CLASS)35;

    const WCHAR c_szAvalonGraphics[] = L"Software\\Microsoft\\Avalon.Graphics";
    const WCHAR c_szDebugBreakCpp[] = L"d:\\w7rtm\\windows\\dwm\\shared\\util\\utillib\\debugbreak.cpp";

    struct SYSTEM_KERNEL_DEBUGGER_INFORMATION
    {
        BOOLEAN KernelDebuggerEnabled;
        BOOLEAN KernelDebuggerNotPresent;
    };

    volatile LONG s_fStackCaptureRegistered;        // 0x7FF7199F404

    bool g_fDisableInstrumentationBreaks;           // 0x7FF7199CBC0

    SYSTEM_KERNEL_DEBUGGER_INFORMATION s_kdEnabled; // 0x7FF7199F40C, filled once by IsKernelDebuggerEnabled
    bool s_fKdEnabledValid;                         // 0x7FF7199F408
    SYSTEM_KERNEL_DEBUGGER_INFORMATION s_kdPresent = {TRUE, TRUE};  // 0x7FF7199CBB8

    // The codes that mean out of memory, which are also the default ignore list. The original keeps two copies, each
    // filled on first use. The first two entries are the same code, as E_OUTOFMEMORY and as ERROR_OUTOFMEMORY.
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

// 0x7FF71987D3C IsHRInList
bool IsHRInList(LONG hr, const LONG *const rg, UINT c)
{
    for (UINT i = 0; i < c; ++i)
    {
        if (rg[i] == hr)
            return true;
    }
    return false;
}

// 0x7FF71987C68 IsOOM
bool IsOOM(LONG hr)
{
    return IsHRInList(hr, s_rgOOMHResults, ARRAYSIZE(s_rgOOMHResults));
}

// 0x7FF71987CB0 MilInstrumentationCheckHR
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

// 0x7FF71995928 MilInstrumentationHandleFailure
void MilInstrumentationHandleFailure(UINT, LONG hr, ULONG flags, UINT line)
{
    if (flags & 4)
        DoStackCapture(2, hr, line);
    if ((flags & 0x10) && IsOOM(hr) && !IsDebuggerPresent())
        ExitProcess(hr);
    if (flags & 1)
        MilInstrumentationBreak(flags, false);
}

// 0x7FF719957DC EnsureStackCaptureRegisteredWithWER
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

// 0x7FF71995850 DoStackCapture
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

// 0x7FF71995914 DoStackCapture
void DoStackCapture(LONG hr, UINT line)
{
    DoStackCapture(0, hr, line);
}

// 0x7FF71995990 CheckGUIHandleQuota
// Called after a GDI failure that left no error code. The original has uiFlags 0 and both results built in, which is
// what every caller passes: (0, E_OUTOFMEMORY, c_hrWin32Error).
HRESULT CheckGUIHandleQuota(DWORD uiFlags, HRESULT hrExceeded, HRESULT hrNotExceeded)
{
    GUIHandleQuotaInfo &quota = g_GUIHandleQuota[uiFlags];
    DWORD cObjects = GetGuiResources(GetCurrentProcess(), uiFlags);
    if (cObjects >= quota.cHandles)
    {
        if (!quota.cHandles)
        {
            DWORD cHandles = 10000;
            HKEY hKey;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Windows", 0,
                              KEY_QUERY_VALUE, &hKey) == ERROR_SUCCESS)
            {
                DWORD type, data, cb = sizeof(data);
                if (RegQueryValueExW(hKey, quota.pszValueName, nullptr, &type, (BYTE *)&data, &cb) == ERROR_SUCCESS &&
                    type == REG_DWORD && data)
                {
                    cHandles = data;
                }
                RegCloseKey(hKey);
            }
            quota.cHandles = cHandles - (cHandles >> 3);
        }
        if (cObjects >= quota.cHandles)
            return hrExceeded;
    }
    return hrNotExceeded;
}

// 0x7FF71995DB4 BreakForInstrumentation
// Breaks only when HKLM\Software\Microsoft\Avalon.Graphics\DisableInstrumentationBreaking exists and is 0.
bool BreakForInstrumentation()
{
    if (g_fDisableInstrumentationBreaks)
        return false;

    DWORD value = 0;
    if (RegGetHKLMDword(c_szAvalonGraphics, L"DisableInstrumentationBreaking", &value))
        return value == 0;
    return false;
}

// 0x7FF71995E00 MilInstrumentationBreak
void MilInstrumentationBreak(ULONG flags, bool)
{
    if (BreakForInstrumentation() &&
        (!(flags & 8) || IsKernelDebuggerPresent() || (!IsDebuggerPresent() && IsKernelDebuggerEnabled())))
    {
        AssertW(L"Unexpected HRESULT in MilInstrumentation* caller", nullptr, L"MilInstrumentationBreak",
                c_szDebugBreakCpp, 0xDE);
    }
}

// 0x7FF71995A7C IsKernelDebuggerEnabled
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

// 0x7FF71995ACC IsKernelDebuggerPresent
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

// 0x7FF71995B3C AssertW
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
