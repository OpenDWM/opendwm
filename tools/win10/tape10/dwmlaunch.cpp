// dwmlaunch.exe: the Image File Execution Options "Debugger" of dwm.exe in the 10240 VM while tape10_session.ps1
// records (Phase 3): in C:\opendwm\tape10\, it starts the genuine %SystemRoot%\System32\dwm.exe and, if dwmtape10.dll
// sits next to it, loads the recorder into it. (Until 2026-12-12 it also started OpenDWM's dwm.exe; a filtered IFEO
// value starts that one now: tools/win10/dwmswitch.ps1, docs/win10-plan.md section 6.)
//
// dwminit (in winlogon) runs CreateProcessAsUserW(DWM-n token, L"dwm.exe", ...); with the IFEO value set, Windows starts
// "<this exe> dwm.exe" instead, with the same token, desktop and flags. This launcher:
//   - waits for the session's previous DWM to be gone (below);
//   - starts the DWM suspended. DEBUG_ONLY_THIS_PROCESS makes CreateProcess skip the IFEO value (no loop); the debugger
//     is detached again before the first thread runs;
//   - makes the DWM end when this process ends (dwminit's TerminateProcess(launcher)), through a job that kills it;
//   - if dwmtape10.dll sits next to this exe, queues LoadLibraryW(dwmtape10.dll) as an APC on its first thread, which
//     runs once the static imports (dwmredir.dll among them) are loaded, before the entry point;
//   - becomes input-idle once the DWM is (below);
//   - waits for it and exits with its exit code, which is what dwminit's restart logic reads.
// Input idle: dwminit's DwmpCreateSessionProcessWorker (10240 dwminit 0x1800028C0) calls WaitForInputIdle(INFINITE) on
// the process it created, which is this launcher, while it holds its DWM state lock. A GUI-subsystem process becomes
// input-idle only when a thread of it waits for input, so with a plain WaitForSingleObject that wait never ended, and
// every later DWM step of winlogon waited on the lock: the user's logon (DwmpNotifyUserLogon), logoff and the session's
// end, so shutdown too (2026-11-13, dwmswitch).
// The previous DWM: the session's port, [\Sessions\<id>]\Windows\DwmApiPort, keeps its name until the DWM's handle to it
// is closed. A killed DWM's handles are closed last, after win32k has asked winlogon for the next DWM (when the killed
// one's last GUI thread ended), and dwminit starts the next one at once: it then failed to create the port
// (STATUS_OBJECT_NAME_COLLISION, exit code 0xD0000035), and dwminit started no other, which left the session without a
// DWM until Windows restarted (2026-11-21). So every dwm.exe of this session is waited for first, at most
// c_msPreviousDwm in all; a process is signaled once its handles are closed. (OpenDWM's dwm.exe waits the same way.)
// Every step goes to C:\opendwm\tapes\launch.log. No CRT: KERNEL32 and USER32 only.

#include <windows.h>
#include <tlhelp32.h>

extern "C" void *__cdecl memset(void *d, int v, size_t n);
#pragma function(memset)
extern "C" void *__cdecl memset(void *d, int v, size_t n) { BYTE *a = (BYTE *)d; while (n--) *a++ = (BYTE)v; return d; }

namespace
{
    HANDLE s_hLog = INVALID_HANDLE_VALUE;

    void Log(const char *psz, DWORD dwValue)
    {
        if (s_hLog == INVALID_HANDLE_VALUE)
            return;
        char rgb[256];
        int i = 0;
        SYSTEMTIME st;
        GetLocalTime(&st);
        WORD rgw[3] = { st.wHour, st.wMinute, st.wSecond };
        for (int k = 0; k < 3; ++k)
        {
            rgb[i++] = (char)('0' + rgw[k] / 10);
            rgb[i++] = (char)('0' + rgw[k] % 10);
            rgb[i++] = k < 2 ? ':' : ' ';
        }
        rgb[i++] = '[';
        DWORD pid = GetCurrentProcessId();
        char rgDigits[12];
        int c = 0;
        do { rgDigits[c++] = (char)('0' + pid % 10); pid /= 10; } while (pid);
        while (c)
            rgb[i++] = rgDigits[--c];
        rgb[i++] = ']';
        rgb[i++] = ' ';
        while (*psz && i < 200)
            rgb[i++] = *psz++;
        rgb[i++] = ' ';
        rgb[i++] = '0';
        rgb[i++] = 'x';
        for (int s = 28; s >= 0; s -= 4)
            rgb[i++] = "0123456789ABCDEF"[(dwValue >> s) & 15];
        rgb[i++] = '\r';
        rgb[i++] = '\n';
        DWORD cb;
        WriteFile(s_hLog, rgb, i, &cb, nullptr);
    }

    // Skips argv[0] of a command line.
    const wchar_t *SkipArg0(const wchar_t *p)
    {
        if (*p == L'"')
        {
            ++p;
            while (*p && *p != L'"')
                ++p;
            if (*p)
                ++p;
        }
        else
        {
            while (*p && *p != L' ' && *p != L'\t')
                ++p;
        }
        while (*p == L' ' || *p == L'\t')
            ++p;
        return p;
    }

    int Append(wchar_t *pDst, int i, int cMax, const wchar_t *pSrc)
    {
        while (*pSrc && i < cMax - 1)
            pDst[i++] = *pSrc++;
        pDst[i] = 0;
        return i;
    }

    // This exe's directory with a file name appended; cch of the directory part (with its backslash) in *pcchDir.
    void NextToMe(wchar_t *pwsz, const wchar_t *pszFile, DWORD *pcchDir)
    {
        DWORD cch = GetModuleFileNameW(nullptr, pwsz, MAX_PATH);
        while (cch && pwsz[cch - 1] != L'\\')
            --cch;
        Append(pwsz, cch, MAX_PATH, pszFile);
        if (pcchDir)
            *pcchDir = cch;
    }

    // Waits for every dwm.exe of this session (none of them ours yet) to end, at most c_msPreviousDwm in all (a DWM that
    // does not end is left to fail as before). Another session's are not opened (DWM-n's token reaches its own only).
    // Not inlined: in Run's frame, its PROCESSENTRY32W would take that past a page, which needs the CRT's __chkstk.
    __declspec(noinline) void WaitForPreviousDwm()
    {
        const DWORD c_msPreviousDwm = 20000;
        DWORD dwSession = 0;
        if (!ProcessIdToSessionId(GetCurrentProcessId(), &dwSession))
            return;
        HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (hSnapshot == INVALID_HANDLE_VALUE)
        {
            Log("process snapshot failed", GetLastError());
            return;
        }
        DWORD dwStart = GetTickCount();
        PROCESSENTRY32W pe;
        pe.dwSize = sizeof(pe);
        for (BOOL f = Process32FirstW(hSnapshot, &pe); f; f = Process32NextW(hSnapshot, &pe))
        {
            DWORD dwProcessSession = 0;
            if (lstrcmpiW(pe.szExeFile, L"dwm.exe") || !ProcessIdToSessionId(pe.th32ProcessID, &dwProcessSession) ||
                dwProcessSession != dwSession)
                continue;
            HANDLE hProcess = OpenProcess(SYNCHRONIZE, FALSE, pe.th32ProcessID);
            if (!hProcess)
            {
                Log("previous dwm.exe not opened, error", GetLastError());
                continue;
            }
            DWORD dwElapsed = GetTickCount() - dwStart;
            DWORD dwWait = WaitForSingleObject(hProcess, dwElapsed < c_msPreviousDwm ? c_msPreviousDwm - dwElapsed : 0);
            Log(dwWait == WAIT_OBJECT_0 ? "previous dwm.exe gone, pid" : "previous dwm.exe still running, pid",
                pe.th32ProcessID);
            CloseHandle(hProcess);
        }
        CloseHandle(hSnapshot);
    }

    DWORD Run()
    {
        wchar_t wszApp[MAX_PATH];
        UINT c = GetSystemDirectoryW(wszApp, MAX_PATH);
        if (!c || c > MAX_PATH - 16)
            return 1;
        Append(wszApp, c, MAX_PATH, L"\\dwm.exe");

        // The command line dwminit gave (normally "dwm.exe"); never empty.
        wchar_t wszCmd[1024];
        const wchar_t *pszTail = SkipArg0(GetCommandLineW());
        int i = Append(wszCmd, 0, 1024, *pszTail ? pszTail : L"dwm.exe");
        (void)i;

        wchar_t wszDll[MAX_PATH];
        DWORD cch = 0;
        NextToMe(wszDll, L"dwmtape10.dll", &cch);
        bool fRecord = GetFileAttributesW(wszDll) != INVALID_FILE_ATTRIBUTES;

        WaitForPreviousDwm();

        STARTUPINFOW si;
        GetStartupInfoW(&si);
        si.cb = sizeof(si);
        si.lpReserved = nullptr;
        si.cbReserved2 = 0;
        si.lpReserved2 = nullptr;
        PROCESS_INFORMATION pi = {};
        DWORD dwFlags = CREATE_SUSPENDED | DEBUG_ONLY_THIS_PROCESS | CREATE_UNICODE_ENVIRONMENT | CREATE_DEFAULT_ERROR_MODE;
        if (!CreateProcessW(wszApp, wszCmd, nullptr, nullptr, FALSE, dwFlags, nullptr, nullptr, &si, &pi))
        {
            Log("CreateProcessW failed", GetLastError());
            return 2;
        }
        Log("created dwm.exe, pid", pi.dwProcessId);
        DebugSetProcessKillOnExit(FALSE);
        if (!DebugActiveProcessStop(pi.dwProcessId))
            Log("DebugActiveProcessStop failed", GetLastError());

        HANDLE hJob = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli = {};
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!hJob || !SetInformationJobObject(hJob, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli)) ||
            !AssignProcessToJobObject(hJob, pi.hProcess))
            Log("job failed (the DWM outlives the launcher)", GetLastError());

        if (fRecord)
        {
            SIZE_T cb = (cch + 16) * sizeof(wchar_t);
            void *pvRemote = VirtualAllocEx(pi.hProcess, nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            SIZE_T cbDone = 0;
            FARPROC pfnLoad = GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW");
            if (!pvRemote || !WriteProcessMemory(pi.hProcess, pvRemote, wszDll, cb, &cbDone) ||
                !QueueUserAPC((PAPCFUNC)pfnLoad, pi.hThread, (ULONG_PTR)pvRemote))
                Log("recorder APC failed (recording off)", GetLastError());
            else
                Log("recorder queued", 0);
        }
        else
        {
            Log("no dwmtape10.dll: recording off", 0);
        }

        ResumeThread(pi.hThread);
        CloseHandle(pi.hThread);
        // What dwminit waits for is the DWM's input idle: wait for it, at most 30 s (a DWM stuck in its startup must
        // not hold winlogon), then become idle. Only a thread that waits for input is input-idle (a PeekMessage that
        // finds nothing is not), so the wait for the DWM's exit also waits for input; messages, if any, are dropped.
        Log("dwm.exe input idle", WaitForInputIdle(pi.hProcess, 30000));
        while (MsgWaitForMultipleObjectsEx(1, &pi.hProcess, INFINITE, QS_ALLINPUT, 0) == WAIT_OBJECT_0 + 1)
        {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
                ;
        }
        DWORD dwExit = 0;
        GetExitCodeProcess(pi.hProcess, &dwExit);
        Log("dwm.exe exited", dwExit);
        CloseHandle(pi.hProcess);
        return dwExit;
    }
}

extern "C" void LaunchEntry()
{
    CreateDirectoryW(L"C:\\opendwm\\tapes", nullptr);
    s_hLog = CreateFileW(L"C:\\opendwm\\tapes\\launch.log", FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                         OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    ExitProcess(Run());
}
