// PORT10: hosted mode, udwm's side (docs/win10-plan.md, Phase 3). See Hosted.h.

#include "platform/Hosted.h"

#include <string.h>

#include "platform/Platform.h"

namespace
{
int s_iHosted = -1;
HANDLE s_hLog = INVALID_HANDLE_VALUE;

// "--hosted" as a whole token of the process's command line, quoted or not.
bool IsHostedCommandLine()
{
    const WCHAR *p = GetCommandLineW();
    static const WCHAR c_szToken[] = L"--hosted";
    while (*p)
    {
        while (*p == L' ' || *p == L'\t')
            ++p;
        bool fQuoted = *p == L'"';
        const WCHAR *pStart = fQuoted ? p + 1 : p;
        const WCHAR *pEnd = pStart;
        while (*pEnd && (fQuoted ? *pEnd != L'"' : (*pEnd != L' ' && *pEnd != L'\t')))
            ++pEnd;
        if (pEnd - pStart == 8)
        {
            int i = 0;
            while (i < 8 && pStart[i] == c_szToken[i])
                ++i;
            if (i == 8)
                return true;
        }
        p = *pEnd ? pEnd + 1 : pEnd;
    }
    return false;
}

struct Line
{
    char sz[96];
    int c = 0;
    void Text(const char *psz)
    {
        while (*psz && c < 90)
            sz[c++] = *psz++;
    }
    void Hex(unsigned long long v, int cDigits)
    {
        for (int i = (cDigits - 1) * 4; i >= 0 && c < 90; i -= 4)
            sz[c++] = "0123456789ABCDEF"[(v >> i) & 15];
    }
};
}

bool Hosted::IsHosted()
{
    if (s_iHosted < 0)
        s_iHosted = IsHostedCommandLine() ? 1 : 0;
    return s_iHosted != 0;
}

HWND Hosted::GetHostWindow()
{
    if (!IsHosted())
        return nullptr;
    HWND hwnd = FindWindowW(L"OpenDwmHostedDesktop", nullptr);
    DWORD pid = 0;
    if (hwnd)
        GetWindowThreadProcessId(hwnd, &pid);
    return pid == GetCurrentProcessId() ? hwnd : nullptr;
}

// No printf: the original imports none that this could use, so hex by hand.
// Hosted mode logs to C:\opendwm\udwm.log. A 10240 takeover (Phase 4) logs to <LogDir>\udwm.log when
// HKLM\SOFTWARE\OpenDWM LogDir is set, as dwm.exe's log does.
void Hosted::LogCheck(LONG hr, UINT line, void *pvCaller)
{
    static int s_iLog = -1;
    static WCHAR s_szLogFile[MAX_PATH];
    if (s_iLog < 0)
    {
        s_iLog = 0;
        if (IsHosted())
        {
            memcpy(s_szLogFile, L"C:\\opendwm\\udwm.log", sizeof(L"C:\\opendwm\\udwm.log"));
            s_iLog = 1;
        }
        else if (!Platform::IsWin7())
        {
            DWORD cb = sizeof(s_szLogFile) - 16 * sizeof(WCHAR);
            if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\OpenDWM", L"LogDir", RRF_RT_REG_SZ, nullptr, s_szLogFile,
                             &cb) == ERROR_SUCCESS && cb > sizeof(WCHAR))
            {
                memcpy(s_szLogFile + cb / sizeof(WCHAR) - 1, L"\\udwm.log", sizeof(L"\\udwm.log"));
                s_iLog = 1;
            }
        }
    }
    if (!s_iLog)
        return;
    if (s_hLog == INVALID_HANDLE_VALUE)
        s_hLog = CreateFileW(s_szLogFile, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    if (s_hLog == INVALID_HANDLE_VALUE)
        return;
    Line l;
    l.Text("check hr ");
    l.Hex((ULONG)hr, 8);
    l.Text(" line ");
    l.Hex(line, 4);
    l.Text(" tid ");
    l.Hex(GetCurrentThreadId(), 5);
    l.Text(" caller ");
    l.Hex((ULONG_PTR)pvCaller, 16);
    l.sz[l.c++] = '\r';
    l.sz[l.c++] = '\n';
    DWORD cb;
    WriteFile(s_hLog, l.sz, (DWORD)l.c, &cb, nullptr);
}
