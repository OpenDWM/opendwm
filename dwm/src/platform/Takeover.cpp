// PORT10: takeover (Takeover.h, docs/win10-plan.md Phase 4).

#include "platform/Takeover.h"

#include "Globals.h"
#include "Instrumentation.h"
#include "LpcTypes.h"
#include "platform/Hosted.h"
#include "platform/Platform.h"

#include <tlhelp32.h>

namespace
{
typedef BOOL(WINAPI *PFN_ConvertStringSecurityDescriptorToSecurityDescriptorW)(LPCWSTR, DWORD, PSECURITY_DESCRIPTOR *,
                                                                              PULONG);

// 10240 dwmredir's string, byte for byte (SDDL_REVISION_1): SYSTEM all (0x001F0001: standard rights and
// PORT_CONNECT), Everyone READ_CONTROL | PORT_CONNECT, AppContainers PORT_CONNECT.
const WCHAR c_szApiPortSddl[] = L"D:(A;;0x001F0001;;;SY)(A;;0x00020001;;;WD)(A;;0x00000001;;;AC)";

const WCHAR c_szIfeoKey[] = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Image File Execution Options\\dwm.exe";

// WatchChoice's key, event and callback, for the process's life.
HKEY s_hkeyIfeo;
HANDLE s_hIfeoChanged;
WAITORTIMERCALLBACK s_pfnNotChosen;
void *s_pvNotChosen;
LONG s_fNotChosen;

// Does the Debugger value of hkey (or of its subkey pszSubKey) contain this executable's path, case ignored? A cdb
// command line (vm_takeover.ps1 -Debug) names it too.
bool NamesThisExe(HKEY hkey, const WCHAR *pszSubKey)
{
    WCHAR szValue[512];
    DWORD cb = sizeof(szValue);
    if (RegGetValueW(hkey, pszSubKey, L"Debugger", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND, nullptr, szValue,
                     &cb) != ERROR_SUCCESS)
        return false;
    WCHAR szExe[MAX_PATH];
    const int cchExe = (int)GetModuleFileNameW(nullptr, szExe, MAX_PATH);
    const int cchValue = (int)wcslen(szValue);
    for (int i = 0; cchExe > 0 && cchExe < MAX_PATH && i + cchExe <= cchValue; ++i)
    {
        if (CompareStringOrdinal(szValue + i, cchExe, szExe, cchExe, TRUE) == CSTR_EQUAL)
            return true;
    }
    return false;
}

// The key's own Debugger, or a filter subkey's (UseFilter with FilterFullPath, ntdll RtlpProcessIFEOKeyFilter), names
// this executable. Which subkey Windows applies is not checked: dwmswitch writes one.
bool IsChosen(HKEY hkey)
{
    if (NamesThisExe(hkey, nullptr))
        return true;
    for (DWORD i = 0;; ++i)
    {
        WCHAR szSubKey[256];
        DWORD cch = ARRAYSIZE(szSubKey);
        const LONG l = RegEnumKeyExW(hkey, i, szSubKey, &cch, nullptr, nullptr, nullptr, nullptr);
        if (l == ERROR_MORE_DATA)
            continue;
        if (l != ERROR_SUCCESS)     // ERROR_NO_MORE_ITEMS, or the key is gone
            return false;
        if (NamesThisExe(hkey, szSubKey))
            return true;
    }
}

void CALLBACK OnIfeoChanged(void *, BOOLEAN)
{
    // Watched again before it is read, so that no change is missed. REG_NOTIFY_THREAD_AGNOSTIC (Windows 8 and later):
    // the watch outlives the thread-pool thread that set it.
    const LONG lNotify = RegNotifyChangeKeyValue(s_hkeyIfeo, TRUE,
                                                 REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET |
                                                     REG_NOTIFY_THREAD_AGNOSTIC,
                                                 s_hIfeoChanged, TRUE);
    if (IsChosen(s_hkeyIfeo))
        return;
    if (InterlockedExchange(&s_fNotChosen, 1))
        return;
    Hosted::Log(L"dwm.exe's IFEO value no longer names this DWM (watch %d)", lNotify);
    s_pfnNotChosen(s_pvNotChosen, FALSE);
}
}

bool Takeover::IsTakeover()
{
    return !Platform::IsWin7() && !Hosted::IsHosted();
}

HRESULT Takeover::GetApiPortName(DWORD dwSessionId, WCHAR *pszName, DWORD cchName)
{
    // Session 0 has no prefix, as 10240's (and as the Windows 7 name's).
    if (dwSessionId)
        return StringCchPrintfW(pszName, cchName, L"\\Sessions\\%d\\Windows\\DwmApiPort", dwSessionId);
    return StringCchPrintfW(pszName, cchName, L"\\Windows\\DwmApiPort");
}

HRESULT Takeover::CreateApiPortSecurity(PSECURITY_DESCRIPTOR *ppsd)
{
    *ppsd = nullptr;
    PFN_ConvertStringSecurityDescriptorToSecurityDescriptorW pfn = PLATFORM_CALL(
        ConvertStringSecurityDescriptorToSecurityDescriptorW, PFN_ConvertStringSecurityDescriptorToSecurityDescriptorW);
    if (!pfn)
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    SetLastError(0);
    if (!pfn(c_szApiPortSddl, 1 /* SDDL_REVISION_1 */, ppsd, nullptr))
        return HrFromLastError();
    return *ppsd ? S_OK : E_OUTOFMEMORY;
}

DWORD Takeover::ParentOf(HANDLE hProcess)
{
    ULONG_PTR rgInfo[6] = {};   // PROCESS_BASIC_INFORMATION: InheritedFromUniqueProcessId is the last field
    return NtQueryInformationProcess(hProcess, static_cast<PROCESSINFOCLASS>(0), rgInfo, sizeof(rgInfo), nullptr) >= 0 ? (DWORD)rgInfo[5] : 0;
}

// Not inlined: its PROCESSENTRY32W would take a caller's frame past a page.
__declspec(noinline) void Takeover::WaitForPreviousDwm()
{
    const DWORD c_msPreviousDwm = 20000;
    DWORD dwSession = 0;
    if (!ProcessIdToSessionId(GetCurrentProcessId(), &dwSession))
        return;
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE)
    {
        Hosted::Log(L"previous DWM: no process snapshot (error %u)", GetLastError());
        return;
    }
    const DWORD dwStart = GetTickCount();
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    for (BOOL f = Process32FirstW(hSnapshot, &pe); f; f = Process32NextW(hSnapshot, &pe))
    {
        DWORD dwProcessSession = 0;
        if (pe.th32ProcessID == GetCurrentProcessId() || lstrcmpiW(pe.szExeFile, L"dwm.exe") ||
            !ProcessIdToSessionId(pe.th32ProcessID, &dwProcessSession) || dwProcessSession != dwSession)
            continue;
        HANDLE hProcess = OpenProcess(SYNCHRONIZE, FALSE, pe.th32ProcessID);
        if (!hProcess)
        {
            Hosted::Log(L"previous dwm.exe %u not opened (error %u)", pe.th32ProcessID, GetLastError());
            continue;
        }
        const DWORD dwElapsed = GetTickCount() - dwStart;
        const DWORD dwWait =
            WaitForSingleObject(hProcess, dwElapsed < c_msPreviousDwm ? c_msPreviousDwm - dwElapsed : 0);
        Hosted::Log(dwWait == WAIT_OBJECT_0 ? L"previous dwm.exe %u gone" : L"previous dwm.exe %u still running",
                    pe.th32ProcessID);
        CloseHandle(hProcess);
    }
    CloseHandle(hSnapshot);
}

DWORD Takeover::Winlogon()
{
    const DWORD dwParent = ParentOf(GetCurrentProcess());
    if (!dwParent || !IsDebuggerPresent())
        return dwParent;
    HANDLE hParent = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, dwParent);
    const DWORD dwWinlogon = hParent ? ParentOf(hParent) : 0;
    if (hParent)
        CloseHandle(hParent);
    return dwWinlogon;
}

HRESULT Takeover::WatchChoice(WAITORTIMERCALLBACK pfn, void *pv)
{
    // The key and the event stay open for the process's life, as Windows 7's uxsms handle does
    // (CSessionPort::SetSessionInitInfo).
    LONG l = RegOpenKeyExW(HKEY_LOCAL_MACHINE, c_szIfeoKey, 0, KEY_NOTIFY | KEY_QUERY_VALUE | KEY_ENUMERATE_SUB_KEYS,
                           &s_hkeyIfeo);
    if (l != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(l);
    SetLastError(0);
    s_hIfeoChanged = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!s_hIfeoChanged)
        return HrFromLastError();
    s_pfnNotChosen = pfn;
    s_pvNotChosen = pv;
    l = RegNotifyChangeKeyValue(s_hkeyIfeo, TRUE,
                                REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_THREAD_AGNOSTIC,
                                s_hIfeoChanged, TRUE);
    if (l != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(l);
    HANDLE hWait;
    SetLastError(0);
    if (!RegisterWaitForSingleObject(&hWait, s_hIfeoChanged, OnIfeoChanged, nullptr, INFINITE, WT_EXECUTEDEFAULT))
        return HrFromLastError();
    Hosted::Log(L"IFEO watched; named there: %d", IsChosen(s_hkeyIfeo));
    return S_OK;
}
