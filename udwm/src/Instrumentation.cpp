// Globals.md section 4: MilInstrumentation* error reporting, stack capture and asserts.

#include "Globals.h"
#include <winternl.h>
#include <intrin.h>
#include "platform/Hosted.h"

extern "C" {
ULONG __cdecl DbgPrintEx(ULONG ComponentId, ULONG Level, PCSTR Format, ...);
ULONG NTAPI DbgPrompt(PCCH Prompt, PCH Response, ULONG Length);
}

const ULONG DPFLTR_DEFAULT_ID = 101;
const SYSTEM_INFORMATION_CLASS SystemKernelDebuggerInformation = (SYSTEM_INFORMATION_CLASS)35;

struct SYSTEM_KERNEL_DEBUGGER_INFORMATION
{
    BOOLEAN KernelDebuggerEnabled;
    BOOLEAN KernelDebuggerNotPresent;
};

// One record of the stack capture ring, registered with WER so it lands in crash dumps.
struct StackCaptureFrame
{
    LONG hr;
    DWORD threadId;
    UINT line;
    DWORD reserved;
    void *frames[3];
};
static_assert(sizeof(StackCaptureFrame) == 40, "StackCaptureFrame layout");

static StackCaptureFrame g_StackCaptureFrames[256];
static volatile LONG g_nCurrentStackCaptureIndex;
static volatile LONG s_fStackCaptureRegistered;

static bool g_fDisableInstrumentationBreaks;
static DWORD g_GUIHandleQuota;

static SYSTEM_KERNEL_DEBUGGER_INFORMATION s_kdEnabled;     // filled once by IsKernelDebuggerEnabled
static bool s_fKdEnabledValid;
static SYSTEM_KERNEL_DEBUGGER_INFORMATION s_kdPresent = { TRUE, TRUE };

// HRESULTs that mean "out of memory". The default ignore list of MilInstrumentationCheckHR is the same set.
// E_OUTOFMEMORY appears twice in the original (also as HRESULT_FROM_WIN32(ERROR_OUTOFMEMORY)).
static const LONG s_rgOOMHResults[9] =
{
    E_OUTOFMEMORY,
    HRESULT_FROM_WIN32(ERROR_OUTOFMEMORY),
    HRESULT_FROM_WIN32(ERROR_NOT_ENOUGH_MEMORY),
    HRESULT_FROM_WIN32(ERROR_NO_SYSTEM_RESOURCES),
    HRESULT_FROM_WIN32(ERROR_COMMITMENT_LIMIT),
    (LONG)0xD000009A,   // STATUS_INSUFFICIENT_RESOURCES as an HRESULT
    (LONG)0xD000012D,   // STATUS_COMMITMENT_LIMIT
    (LONG)0xD0000017,   // STATUS_NO_MEMORY
    (LONG)0xD0000044,   // STATUS_QUOTA_EXCEEDED
};

// 0x7FF72FDEDCC IsHRInList
bool IsHRInList(LONG hr, const LONG *const rg, UINT c)
{
    for (UINT i = 0; i < c; ++i)
    {
        if (rg[i] == hr)
            return true;
    }
    return false;
}

// 0x7FF72FDEFFC IsOOM
bool IsOOM(LONG hr)
{
    return IsHRInList(hr, s_rgOOMHResults, ARRAYSIZE(s_rgOOMHResults));
}

// 0x7FF72FDEDF0 MilInstrumentationCheckHR
// Flags: 1 break, 2 invert the list (listed codes are failures), 4 stack capture, 0x10 exit on OOM.
// Without flag 2, a code in the ignore list (default: the OOM codes) is not a failure.
void MilInstrumentationCheckHR(ULONG flags, const LONG *const rgIgnore, UINT cIgnore, LONG hr, UINT line)
{
    // PORT10: hosted mode logs every check (docs/win10-plan.md, Phase 3).
    Hosted::LogCheck(hr, line, _ReturnAddress());
    bool fOOM = IsOOM(hr);
    if ((flags & 0x10) && fOOM)
    {
        MilInstrumentationHandleFailure(1, hr, flags, line);
        return;
    }

    const LONG *rg = rgIgnore;
    UINT c = cIgnore;
    if (!(flags & 2) && (!rg || !c))
    {
        rg = s_rgOOMHResults;
        c = ARRAYSIZE(s_rgOOMHResults);
    }

    bool fListed = IsHRInList(hr, rg, c);
    if (fListed == ((flags & 2) != 0))
    {
        MilInstrumentationHandleFailure(1, hr, flags, line);
        return;
    }

    if ((flags & 4) && fOOM)
        DoStackCapture(1, hr, line);
}

// 0x7FF72FDED68 MilInstrumentationHandleFailure
void MilInstrumentationHandleFailure(UINT category, LONG hr, ULONG flags, UINT line)
{
    UNREFERENCED_PARAMETER(category);

    if (flags & 4)
        DoStackCapture(2, hr, line);
    if ((flags & 0x10) && IsOOM(hr) && !IsDebuggerPresent())
        ExitProcess(hr);
    if (flags & 1)
        MilInstrumentationBreak(flags);
}

// 0x7FF72FDEC20 EnsureStackCaptureRegisteredWithWER
void EnsureStackCaptureRegisteredWithWER()
{
    if (InterlockedCompareExchange(&s_fStackCaptureRegistered, 1, 0) != 0)
        return;

    HMODULE hKernel32 = GetModuleHandleW(L"kernel32.dll");
    if (!hKernel32)
        return;

    typedef HRESULT(WINAPI *PFNWERREGISTERMEMORYBLOCK)(PVOID, DWORD);
    PFNWERREGISTERMEMORYBLOCK pfn =
        (PFNWERREGISTERMEMORYBLOCK)GetProcAddress(hKernel32, "WerRegisterMemoryBlock");
    if (pfn)
    {
        pfn(g_StackCaptureFrames, sizeof(g_StackCaptureFrames));
        pfn((PVOID)&g_nCurrentStackCaptureIndex, sizeof(g_nCurrentStackCaptureIndex));
    }
}

// 0x7FF72FDEC90 DoStackCapture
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
        memset(pFrame->frames, 0xE0, 18);
}

// 0x7FF72FDED54 DoStackCapture
void DoStackCapture(LONG hr, UINT line)
{
    DoStackCapture(0, hr, line);
}

// 0x7FF72FDF08C IsKernelDebuggerEnabled
BOOL IsKernelDebuggerEnabled()
{
    if (!s_fKdEnabledValid)
    {
        if (NT_SUCCESS(NtQuerySystemInformation(SystemKernelDebuggerInformation, &s_kdEnabled,
                                                sizeof(s_kdEnabled), nullptr)))
            s_fKdEnabledValid = true;
    }
    return s_kdEnabled.KernelDebuggerEnabled;
}

// 0x7FF72FDF0DC IsKernelDebuggerPresent
// Re-queries while a debugger looks attached; a failed query is treated as "no debugger" from then on.
BOOL IsKernelDebuggerPresent()
{
    if (!s_kdPresent.KernelDebuggerEnabled)
        return FALSE;

    if (s_kdPresent.KernelDebuggerNotPresent)
    {
        if (!NT_SUCCESS(NtQuerySystemInformation(SystemKernelDebuggerInformation, &s_kdPresent,
                                                 sizeof(s_kdPresent), nullptr)))
        {
            s_kdPresent.KernelDebuggerEnabled = TRUE;
            s_kdPresent.KernelDebuggerNotPresent = TRUE;
        }
    }

    return s_kdPresent.KernelDebuggerEnabled && !s_kdPresent.KernelDebuggerNotPresent;
}

// 0x7FF72FDF14C AssertW
// Prints the assertion and asks the debugger what to do (break, go, terminate process or thread).
void AssertW(const WCHAR *expr, const WCHAR *message, const WCHAR *function, const WCHAR *file, ULONG line)
{
    const char *pszFunctionLabel = "";
    const WCHAR *pszFunction = L"";
    const char *pszSeparator = "";
    if (function)
    {
        pszFunctionLabel = "Function: ";
        pszFunction = function;
        pszSeparator = ", ";
    }
    const WCHAR *pszMessage = message ? message : L"";
    const WCHAR *pszExpr = expr ? expr : L"";

    for (;;)
    {
        BOOL fKernelDebugger = IsKernelDebuggerPresent();
        char response[2] = { '?', 0 };
        if (!fKernelDebugger && IsDebuggerPresent())
            response[0] = 'g';

        DbgPrintEx(DPFLTR_DEFAULT_ID, 0,
                   "\n*** Assertion failed: %ls%ls%ls\n***   %s%ls%sSource: `%ls:%ld`\n\n",
                   pszExpr, (expr && message) ? L"\n***  " : L"", pszMessage,
                   pszFunctionLabel, pszFunction, pszSeparator, file, line);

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

// 0x7FF72FDF3F0 RegGetDword
// The binary is specialized for its only caller and always reads "DisableInstrumentationBreaking".
bool RegGetDword(HKEY hKey, const WCHAR *const value, DWORD *pData)
{
    DWORD type, data, cb = sizeof(data);
    if (!hKey || RegQueryValueExW(hKey, value, nullptr, &type, (BYTE *)&data, &cb) != ERROR_SUCCESS)
        return false;

    *pData = data;
    return type == REG_DWORD;
}

// 0x7FF72FDF458 RegGetHKLMDword
bool RegGetHKLMDword(const WCHAR *const subKey, const WCHAR *const value, DWORD *pData)
{
    bool fResult = false;
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        fResult = RegGetDword(hKey, value, pData);
        RegCloseKey(hKey);
    }
    return fResult;
}

// 0x7FF72FDF340 BreakForInstrumentation
// Breaks only when HKLM\Software\Microsoft\Avalon.Graphics\DisableInstrumentationBreaking exists and is 0.
bool BreakForInstrumentation()
{
    if (g_fDisableInstrumentationBreaks)
        return false;

    DWORD value = 0;
    if (RegGetHKLMDword(L"Software\\Microsoft\\Avalon.Graphics", L"DisableInstrumentationBreaking", &value))
        return value == 0;
    return false;
}

// 0x7FF72FDF38C MilInstrumentationBreak
void MilInstrumentationBreak(ULONG flags, bool unused)
{
    UNREFERENCED_PARAMETER(unused);

    if (BreakForInstrumentation()
        && (!(flags & 8) || IsKernelDebuggerPresent() || (!IsDebuggerPresent() && IsKernelDebuggerEnabled())))
    {
        AssertW(L"Unexpected HRESULT in MilInstrumentation* caller", nullptr, L"MilInstrumentationBreak",
                L"d:\\w7rtm\\windows\\dwm\\shared\\util\\utillib\\debugbreak.cpp", 0xDE);
    }
}

// 0x7FF72FDEF10 CheckGUIHandleQuota
// Called after a GDI failure that left no error code: hrExceeded when the process is near its GDI handle
// quota (HKLM ...\Windows\GDIProcessHandleQuota, default 10000, minus 1/8), else hrNotExceeded. The binary
// hard-codes E_OUTOFMEMORY / WGXERR_WIN32ERROR, which every caller passes.
HRESULT CheckGUIHandleQuota(DWORD uiFlags, HRESULT hrExceeded, HRESULT hrNotExceeded)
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
            return hrExceeded;
    }
    return hrNotExceeded;
}
