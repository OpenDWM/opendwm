// PORT10: dwmcore's takeover log (Log.h).

#define _CRT_SECURE_NO_WARNINGS     // _vsnwprintf is the original's import; no other printf is
#include "platform/Log.h"

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "platform/Platform.h"

namespace
{
// _vsnwprintf only: no other printf is the original's import.
int Format(WCHAR *psz, size_t cch, const WCHAR *pszFormat, ...)
{
    va_list args;
    va_start(args, pszFormat);
    int c = _vsnwprintf(psz, cch - 1, pszFormat, args);
    va_end(args);
    if (c < 0)
        c = (int)cch - 1;
    *(psz + c) = 0;     // through a pointer: msvcrt.lib has no __report_rangecheckfailure (Platform.cpp)
    return c;
}

volatile LONG s_state;          // 0 undecided, 1 on, 2 off
HANDLE s_hLog = INVALID_HANDLE_VALUE;
volatile LONG s_lock;

bool OpenLog()
{
    WCHAR szFile[MAX_PATH] = {};
    DWORD cb = sizeof(szFile) - 16 * sizeof(WCHAR);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\OpenDWM", L"LogDir", RRF_RT_REG_SZ, nullptr, szFile, &cb) !=
            ERROR_SUCCESS || cb < 2 * sizeof(WCHAR))
        return false;
    memcpy(szFile + cb / sizeof(WCHAR) - 1, L"\\dwmcore.log", sizeof(L"\\dwmcore.log"));
    s_hLog = CreateFileW(szFile, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
    return s_hLog != INVALID_HANDLE_VALUE;
}
}

void PlatformLog::Write(const wchar_t *pszFormat, ...)
{
    if (s_state == 0)
    {
        DWORD dwError = GetLastError();
        LONG state = (!Platform::IsWin7() && OpenLog()) ? 1 : 2;
        InterlockedCompareExchange(&s_state, state, 0);
        SetLastError(dwError);
    }
    if (s_state != 1)
        return;
    WCHAR wsz[768];     // a dump line with a brush (DCompDump.cpp) runs long
    int cchHead = Format(wsz, 32, L"%08lu [%5lu] ", GetTickCount(), GetCurrentThreadId());
    va_list args;
    va_start(args, pszFormat);
    int cchBody = _vsnwprintf(wsz + cchHead, ARRAYSIZE(wsz) - cchHead - 1, pszFormat, args);
    va_end(args);
    WCHAR *pEnd = cchBody < 0 ? wsz + ARRAYSIZE(wsz) - 1 : wsz + cchHead + cchBody;
    *pEnd = 0;
    char sz[ARRAYSIZE(wsz) + 2];
    int cch = 0;
    while (wsz[cch] && cch < (int)ARRAYSIZE(wsz))
    {
        sz[cch] = wsz[cch] < 0x80 ? (char)wsz[cch] : '?';
        ++cch;
    }
    sz[cch++] = '\r';
    sz[cch++] = '\n';
    DWORD dwError = GetLastError();
    while (InterlockedCompareExchange(&s_lock, 1, 0))
        YieldProcessor();
    DWORD cbDone;
    WriteFile(s_hLog, sz, (DWORD)cch, &cbDone, nullptr);
    InterlockedExchange(&s_lock, 0);
    SetLastError(dwError);
}
