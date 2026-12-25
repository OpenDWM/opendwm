// PORT10: dwm.exe --probe [report file] (docs/win10-plan.md, Phase 2 exit). It starts the process as far as the
// loader and the platform layer, and stops before anything touches the session: no port, no redirection, no window.
// It writes what it found (UTF-16 text) to the report file, by default dwmprobe.txt next to dwm.exe, and exits with 0
// when everything the running OS needs is there, else 1.
//
// Checked: the build; every binding for that build (Bindings.inl); that dwmcore.dll and
// dwmredir.dll (static imports) are loaded, uDWM.dll loads from dwm.exe's folder as CRedirectionInfo::EnsurexDWM loads it, and has
// ordinals 101-103; the theme source's backend and whether it opens DWMWindow (reported only: on Windows 7 a process
// without a window is not themed yet, docs/win10-plan.md §6).

#define _CRT_SECURE_NO_WARNINGS     // _vsnwprintf is the import the original uses (Globals.cpp)
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "Globals.h"

#include "platform/Platform.h"
#include "platform/Probe.h"
#include "platform/ThemeSource.h"
#include "platform/Translate.h"

namespace
{
struct Report
{
    WCHAR sz[8192];
    size_t cch;
    int cFailures;

    void Append(const WCHAR *pszPrefix, const WCHAR *pszFormat, va_list args)
    {
        WCHAR szLine[512];
        int n = _vsnwprintf(szLine, ARRAYSIZE(szLine) - 1, pszFormat, args);
        if (n < 0 || n > (int)ARRAYSIZE(szLine) - 1)
            n = (int)ARRAYSIZE(szLine) - 1;
        *(szLine + n) = 0;      // (no GS range check: msvcrt.lib has no __report_rangecheckfailure)
        StringCchCatW(sz, ARRAYSIZE(sz), pszPrefix);
        StringCchCatW(sz, ARRAYSIZE(sz), szLine);
        StringCchCatW(sz, ARRAYSIZE(sz), L"\r\n");
        cch = wcslen(sz);
    }

    // On a build the stack has no data for (not Windows 7, 10240 or 19041-19045, no message table), a failure is
    // reported but not counted: such a build may lack what the audited ones have (an import gone, an ordinal renumbered).
    bool fAudited;

    void Line(bool fOk, const WCHAR *pszFormat, ...)
    {
        va_list args;
        va_start(args, pszFormat);
        if (!fOk && fAudited)
            ++cFailures;
        Append(fOk ? L"ok   " : fAudited ? L"FAIL " : L"warn ", pszFormat, args);
        va_end(args);
    }

    void Info(const WCHAR *pszFormat, ...)
    {
        va_list args;
        va_start(args, pszFormat);
        Append(L"     ", pszFormat, args);
        va_end(args);
    }
};

Report s_report;

// The --probe argument's value, or the default path, into szPath.
void ReportPath(const char *pszArgs, WCHAR *szPath, DWORD cchPath)
{
    while (*pszArgs == ' ')
        ++pszArgs;
    if (*pszArgs)
    {
        const char *pszEnd = pszArgs;
        bool fQuoted = *pszArgs == '"';
        if (fQuoted)
            pszEnd = ++pszArgs;
        while (*pszEnd && (fQuoted ? *pszEnd != '"' : *pszEnd != ' '))
            ++pszEnd;
        int cch = MultiByteToWideChar(CP_ACP, 0, pszArgs, (int)(pszEnd - pszArgs), szPath, (int)cchPath - 1);
        szPath[cch] = 0;
        if (cch > 0)
            return;
    }
    BesideExe(L"dwmprobe.txt", szPath, cchPath);
}

// Where a loaded module lives, for the report.
const WCHAR *ModulePath(HMODULE hModule, WCHAR *szPath, DWORD cchPath)
{
    if (!hModule || !GetModuleFileNameW(hModule, szPath, cchPath))
        StringCchCopyW(szPath, cchPath, L"?");
    return szPath;
}

// The rest of the command line after a leading --probe token, which may be quoted (vmrun quotes every argument), or
// nullptr when the command line does not start with it.
const char *AfterProbeToken(const char *pszCmdLine)
{
    const char c_szProbe[] = "--probe";
    if (!pszCmdLine)
        return nullptr;
    while (*pszCmdLine == ' ')
        ++pszCmdLine;
    bool fQuoted = *pszCmdLine == '"';
    if (fQuoted)
        ++pszCmdLine;
    for (int i = 0; c_szProbe[i]; ++i, ++pszCmdLine)
    {
        if (*pszCmdLine != c_szProbe[i])
            return nullptr;
    }
    if (fQuoted)
    {
        if (*pszCmdLine != '"')
            return nullptr;
        ++pszCmdLine;
    }
    return *pszCmdLine == 0 || *pszCmdLine == ' ' ? pszCmdLine : nullptr;
}
}

bool Platform::IsProbeCommandLine(const char *pszCmdLine)
{
    return AfterProbeToken(pszCmdLine) != nullptr;
}

int Platform::RunProbe(const char *pszCmdLine)
{
    Report &r = s_report;
    r.cch = 0;
    r.sz[0] = 0;
    r.cFailures = 0;

    // The builds the stack has data for: Windows 7, each build with a message table (Translate.h), and 19041-19045,
    // whose imports and bindings are audited (docs/win10-19041-plan.md P1) before their message table exists (P2).
    DWORD dwBuild = GetOsBuild();
    bool fTable = Translate::TableForBuild(dwBuild) != nullptr;
    r.fAudited = IsWin7() || fTable || (dwBuild >= c_build19041 && dwBuild <= c_build19045);
    r.Info(L"opendwm dwm.exe --probe");
    r.Info(L"os build %lu, %s%s", dwBuild,
           IsWin7() ? L"Windows 7" : fTable ? L"later Windows, message table" : L"later Windows, no message table",
           r.fAudited ? L"" : L" (build not audited: failures are warnings)");

    for (int i = 0; i < Bind_Count; ++i)
    {
        BindingId id = static_cast<BindingId>(i);
        if (!IsBindingForBuild(id))
            continue;
        FARPROC pfn = Resolve(id);
        r.Line(pfn != nullptr, L"binding %S", GetBindingName(id));
    }

    WCHAR szModule[MAX_PATH];
    HMODULE hCore = GetModuleHandleW(L"dwmcore.dll");
    r.Line(hCore != nullptr, L"dwmcore.dll loaded: %s", ModulePath(hCore, szModule, ARRAYSIZE(szModule)));
    HMODULE hRedir = GetModuleHandleW(L"dwmredir.dll");
    r.Line(hRedir != nullptr, L"dwmredir.dll loaded: %s", ModulePath(hRedir, szModule, ARRAYSIZE(szModule)));
    WCHAR szUdwm[MAX_PATH];
    BesideExe(L"uDWM.dll", szUdwm, ARRAYSIZE(szUdwm));
    HMODULE hUdwm = LoadLibraryW(szUdwm);
    r.Line(hUdwm != nullptr, L"uDWM.dll loads by path (error %lu): %s", hUdwm ? 0 : GetLastError(),
           ModulePath(hUdwm, szModule, ARRAYSIZE(szModule)));
    if (hUdwm)
    {
        for (WORD ordinal = 101; ordinal <= 103; ++ordinal)
            r.Line(GetProcAddress(hUdwm, MAKEINTRESOURCEA(ordinal)) != nullptr, L"uDWM.dll #%u", ordinal);
    }

    // dwm.exe's own dwmapi import is the system's (a KnownDLL on 10240); ours is loaded from this folder by path.
    // A Windows 7 private ordinal, a public name, 10240's NONAME #138 and name DwmShowContact (a stub), and 19041's
    // NONAME #168 (a stub) and #136, a name its d3d9 imports by ordinal.
    WCHAR szDwmapi[MAX_PATH];
    BesideExe(L"dwmapi.dll", szDwmapi, ARRAYSIZE(szDwmapi));
    HMODULE hDwmapi = LoadLibraryW(szDwmapi);
    r.Line(hDwmapi != nullptr, L"our dwmapi.dll loads by path (error %lu): %s", hDwmapi ? 0 : GetLastError(),
           ModulePath(hDwmapi, szModule, ARRAYSIZE(szModule)));
    if (hDwmapi)
    {
        r.Line(GetProcAddress(hDwmapi, MAKEINTRESOURCEA(118)) != nullptr, L"dwmapi.dll #118 (DwmpGetAssessment)");
        r.Line(GetProcAddress(hDwmapi, "DwmIsCompositionEnabled") != nullptr, L"dwmapi.dll DwmIsCompositionEnabled");
        r.Line(GetProcAddress(hDwmapi, MAKEINTRESOURCEA(138)) != nullptr, L"dwmapi.dll #138 (10240)");
        r.Line(GetProcAddress(hDwmapi, "DwmShowContact") != nullptr, L"dwmapi.dll DwmShowContact (10240, stub)");
        r.Line(GetProcAddress(hDwmapi, MAKEINTRESOURCEA(168)) != nullptr, L"dwmapi.dll #168 (19041, stub)");
        r.Line(GetProcAddress(hDwmapi, MAKEINTRESOURCEA(136)) != nullptr &&
                   GetProcAddress(hDwmapi, MAKEINTRESOURCEA(136)) ==
                       GetProcAddress(hDwmapi, "DwmpAllocateSecurityDescriptor"),
               L"dwmapi.dll #136 is DwmpAllocateSecurityDescriptor (10240, 19041)");
    }

    ThemeSource::Backend backend = ThemeSource::GetBackend();
    HTHEME hTheme = ThemeSource::OpenTheme(L"DWMWindow");
    r.Info(L"theme backend %s, DWMWindow %s (error %lu)", backend == ThemeSource::BackendFile ? L"File" : L"System",
           hTheme ? L"opens" : L"does not open", hTheme ? 0 : GetLastError());
    if (hTheme)
        ThemeSource::CloseTheme(hTheme);

    r.Info(L"result: %d failure(s)", r.cFailures);

    WCHAR szPath[MAX_PATH];
    const char *pszArgs = AfterProbeToken(pszCmdLine);
    ReportPath(pszArgs ? pszArgs : "", szPath, ARRAYSIZE(szPath));
    HANDLE hFile = CreateFileW(szPath, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                               nullptr);
    if (hFile != INVALID_HANDLE_VALUE)
    {
        DWORD cbWritten = 0;
        const WCHAR wBom = 0xFEFF;
        WriteFile(hFile, &wBom, sizeof(wBom), &cbWritten, nullptr);
        WriteFile(hFile, r.sz, (DWORD)(r.cch * sizeof(WCHAR)), &cbWritten, nullptr);
        CloseHandle(hFile);
    }
    return r.cFailures ? 1 : 0;
}
