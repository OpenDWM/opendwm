// colorbalmon.exe [-o <file>] [-all] [-value <name>] [-nostack] [-nosym] [-sym <path>] [-duration <sec>]
//
// Monitors and logs every registry write/delete to ColorizationColorBalance (or all DWM / Colorization* values
// with -all) via ETW (Microsoft-Windows-Kernel-Registry + Microsoft-Windows-Kernel-Process). For each matching
// event, logs the timestamp, operation, NTSTATUS, key path, value name, type, previous and new data, process/thread
// identity (PID, TID, session, parent, full image path, command line, hosted Win32 services, thread start address),
// and the captured kernel+user call stack resolved to module!symbol+offset.
//
// Must be run elevated (Administrator) to start a kernel ETW session. Standalone tool (static CRT).
//
// Build (from the repo root, in a VS x64 prompt):
//   cl /nologo /O2 /MT /W4 /EHsc tools\win10\colorbalmon\colorbalmon.cpp /Fe:build\colorbalmon\colorbalmon.exe
//      /Fo:build\colorbalmon\ advapi32.lib tdh.lib psapi.lib dbghelp.lib

#define _CRT_SECURE_NO_WARNINGS
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <evntrace.h>
#include <evntcons.h>
#include <tdh.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <dbghelp.h>

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

// Microsoft-Windows-Kernel-Registry {70eb4f03-c1de-4f73-a051-33d13d5413bd}
static const GUID c_guidKernelRegistry = {
    0x70eb4f03, 0xc1de, 0x4f73, {0xa0, 0x51, 0x33, 0xd1, 0x3d, 0x54, 0x13, 0xbd}};

// Microsoft-Windows-Kernel-Process {22fb2cd6-0e7b-422b-a0c7-2fad1fd0e716}
static const GUID c_guidKernelProcess = {
    0x22fb2cd6, 0x0e7b, 0x422b, {0xa0, 0xc7, 0x2f, 0xad, 0x1f, 0xd0, 0xe7, 0x16}};

// Microsoft-Windows-Kernel-Registry keywords (from manifest)
static const ULONGLONG KW_REG_CLOSE_KEY = 0x0001ULL;
static const ULONGLONG KW_REG_SET_VALUE = 0x0100ULL;
static const ULONGLONG KW_REG_DELETE_VALUE = 0x0200ULL;
static const ULONGLONG KW_REG_CREATE_KEY = 0x1000ULL;
static const ULONGLONG KW_REG_OPEN_KEY = 0x2000ULL;
static const ULONGLONG KW_REG_DELETE_KEY = 0x4000ULL;

// Microsoft-Windows-Kernel-Registry event IDs
static const USHORT EV_REG_CREATE_KEY = 1;
static const USHORT EV_REG_OPEN_KEY = 2;
static const USHORT EV_REG_DELETE_KEY = 3;
static const USHORT EV_REG_SET_VALUE_KEY = 5;
static const USHORT EV_REG_DELETE_VALUE_KEY = 6;
static const USHORT EV_REG_CLOSE_KEY = 13;

// Microsoft-Windows-Kernel-Process keywords & event IDs
static const ULONGLONG KW_PROC_PROCESS = 0x0010ULL;
static const USHORT EV_PROC_START = 1;
static const USHORT EV_PROC_STOP = 2;

static const wchar_t *c_szSessionName = L"OpenDwmColorBalMon";
static const wchar_t *c_szDwmKeyPath = L"Software\\Microsoft\\Windows\\DWM";

// Minimal ntdll definitions (avoids winternl.h conflicts).
typedef LONG NTSTATUS;

struct UNICODE_STRING_LOCAL
{
    USHORT Length;
    USHORT MaximumLength;
    PWSTR Buffer;
};

struct PROCESS_BASIC_INFORMATION_LOCAL
{
    NTSTATUS ExitStatus;
    void *PebBaseAddress;
    ULONG_PTR AffinityMask;
    LONG BasePriority;
    ULONG_PTR UniqueProcessId;
    ULONG_PTR InheritedFromUniqueProcessId;
};

struct RTL_PROCESS_MODULE_INFORMATION_LOCAL
{
    HANDLE Section;
    void *MappedBase;
    void *ImageBase;
    ULONG ImageSize;
    ULONG Flags;
    USHORT LoadOrderIndex;
    USHORT InitOrderIndex;
    USHORT LoadCount;
    USHORT OffsetToFileName;
    UCHAR FullPathName[256];
};

struct RTL_PROCESS_MODULES_LOCAL
{
    ULONG NumberOfModules;
    RTL_PROCESS_MODULE_INFORMATION_LOCAL Modules[1];
};

typedef NTSTATUS(WINAPI *PFN_RtlGetVersion)(OSVERSIONINFOW *);
typedef NTSTATUS(WINAPI *PFN_NtQueryInformationProcess)(HANDLE, ULONG, void *, ULONG, ULONG *);
typedef NTSTATUS(WINAPI *PFN_NtQueryInformationThread)(HANDLE, ULONG, void *, ULONG, ULONG *);
typedef NTSTATUS(WINAPI *PFN_NtQuerySystemInformation)(ULONG, void *, ULONG, ULONG *);

static PFN_RtlGetVersion g_pfnRtlGetVersion = nullptr;
static PFN_NtQueryInformationProcess g_pfnNtQueryInformationProcess = nullptr;
static PFN_NtQueryInformationThread g_pfnNtQueryInformationThread = nullptr;
static PFN_NtQuerySystemInformation g_pfnNtQuerySystemInformation = nullptr;

// Options
static std::wstring g_targetValue = L"ColorizationColorBalance";
static std::wstring g_logPath;
static std::wstring g_symPath;
static bool g_fAllDwm = false;
static bool g_fNoStack = false;
static bool g_fNoSym = false;
static DWORD g_durationSec = 0;

// Output
static FILE *g_pLogFile = nullptr;

// State
static TRACEHANDLE g_hSession = 0;
static HANDLE g_hStopEvent = nullptr;
static volatile LONG g_fStopping = 0;
static ULONGLONG g_cRegEvents = 0;
static ULONGLONG g_cMatched = 0;
static ULONG g_eventsLost = 0;

struct KeyEntry
{
    std::wstring path;
    UINT refCount;
};

struct ProcCacheEntry
{
    std::wstring image;
    DWORD parentPid;
};

struct ModuleRange
{
    uint64_t base;
    uint64_t size;
    std::wstring name;
};

static std::unordered_map<uint64_t, KeyEntry> g_keyMap;
static std::unordered_map<DWORD, ProcCacheEntry> g_procMap;
static std::vector<ModuleRange> g_kernelModules;

// ---- Logging (UTF-8 to stdout and optional -o file) ----

static void WriteUtf8(const wchar_t *pszText)
{
    char szBuf[4096];
    int cch = (int)wcslen(pszText);
    if (cch == 0)
        return;

    int cb = WideCharToMultiByte(CP_UTF8, 0, pszText, cch, szBuf, sizeof(szBuf) - 1, nullptr, nullptr);
    if (cb > 0)
    {
        szBuf[cb] = '\0';
        fputs(szBuf, stdout);
        fflush(stdout);
        if (g_pLogFile)
        {
            fputs(szBuf, g_pLogFile);
            fflush(g_pLogFile);
        }
        return;
    }

    int cbNeed = WideCharToMultiByte(CP_UTF8, 0, pszText, cch, nullptr, 0, nullptr, nullptr);
    if (cbNeed <= 0)
        return;
    std::string utf8((size_t)cbNeed, '\0');
    WideCharToMultiByte(CP_UTF8, 0, pszText, cch, &utf8[0], cbNeed, nullptr, nullptr);
    fwrite(utf8.data(), 1, utf8.size(), stdout);
    fflush(stdout);
    if (g_pLogFile)
    {
        fwrite(utf8.data(), 1, utf8.size(), g_pLogFile);
        fflush(g_pLogFile);
    }
}

static void Log(const wchar_t *pszFmt, ...)
{
    wchar_t szStack[2048];
    va_list args;
    va_start(args, pszFmt);
    int n = _vsnwprintf_s(szStack, _countof(szStack), _TRUNCATE, pszFmt, args);
    va_end(args);
    if (n >= 0)
    {
        WriteUtf8(szStack);
        return;
    }

    va_start(args, pszFmt);
    int need = _vscwprintf(pszFmt, args);
    va_end(args);
    if (need <= 0)
        return;
    std::wstring buf((size_t)need + 1, L'\0');
    va_start(args, pszFmt);
    _vsnwprintf_s(&buf[0], buf.size(), _TRUNCATE, pszFmt, args);
    va_end(args);
    WriteUtf8(buf.c_str());
}

// ---- String & helper utilities ----

static bool EndsWithI(const std::wstring &s, const wchar_t *suffix)
{
    size_t len = wcslen(suffix);
    if (s.size() < len)
        return false;
    return _wcsicmp(s.c_str() + (s.size() - len), suffix) == 0;
}

static bool StartsWithI(const std::wstring &s, const wchar_t *prefix)
{
    size_t len = wcslen(prefix);
    if (s.size() < len)
        return false;
    return _wcsnicmp(s.c_str(), prefix, len) == 0;
}

static bool ContainsI(const std::wstring &s, const wchar_t *needle)
{
    size_t nlen = wcslen(needle);
    if (nlen == 0 || s.size() < nlen)
        return false;
    for (size_t i = 0; i + nlen <= s.size(); ++i)
    {
        if (_wcsnicmp(s.c_str() + i, needle, nlen) == 0)
            return true;
    }
    return false;
}

static std::wstring BaseNameOf(const std::wstring &path)
{
    size_t pos = path.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? path : path.substr(pos + 1);
}

static std::wstring JoinKeyPath(const std::wstring &base, const std::wstring &rel)
{
    if (!rel.empty() && rel[0] == L'\\')
        return rel;
    if (base.empty())
        return rel;
    if (rel.empty())
        return base;
    if (base.back() == L'\\')
        return base + rel;
    return base + L"\\" + rel;
}

static const wchar_t *RegTypeName(DWORD dwType)
{
    switch (dwType)
    {
    case REG_NONE:
        return L"REG_NONE";
    case REG_SZ:
        return L"REG_SZ";
    case REG_EXPAND_SZ:
        return L"REG_EXPAND_SZ";
    case REG_BINARY:
        return L"REG_BINARY";
    case REG_DWORD:
        return L"REG_DWORD";
    case REG_DWORD_BIG_ENDIAN:
        return L"REG_DWORD_BIG_ENDIAN";
    case REG_LINK:
        return L"REG_LINK";
    case REG_MULTI_SZ:
        return L"REG_MULTI_SZ";
    case REG_QWORD:
        return L"REG_QWORD";
    default:
        return L"REG_UNKNOWN";
    }
}

static std::wstring FormatRegData(DWORD dwType, const BYTE *pData, size_t cbCaptured, DWORD cbTotal)
{
    wchar_t sz[256];
    if (cbTotal == 0)
        return L"(empty)";
    if (!pData || cbCaptured == 0)
    {
        _snwprintf_s(sz, _countof(sz), _TRUNCATE, L"(%lu bytes, not captured)", (unsigned long)cbTotal);
        return sz;
    }

    if (dwType == REG_DWORD && cbCaptured >= 4)
    {
        DWORD v = 0;
        memcpy(&v, pData, sizeof(v));
        _snwprintf_s(sz, _countof(sz), _TRUNCATE, L"%lu (0x%08lX)", (unsigned long)v, (unsigned long)v);
        return sz;
    }
    if (dwType == REG_QWORD && cbCaptured >= 8)
    {
        unsigned long long v = 0;
        memcpy(&v, pData, sizeof(v));
        _snwprintf_s(sz, _countof(sz), _TRUNCATE, L"%llu (0x%016llX)", v, v);
        return sz;
    }
    if ((dwType == REG_SZ || dwType == REG_EXPAND_SZ) && cbCaptured >= 2)
    {
        size_t cch = cbCaptured / 2;
        std::wstring s((const wchar_t *)pData, cch);
        while (!s.empty() && s.back() == L'\0')
            s.pop_back();
        return L"\"" + s + L"\"";
    }

    std::wstring hex;
    size_t cbShow = (cbCaptured < 32) ? cbCaptured : 32;
    for (size_t i = 0; i < cbShow; ++i)
    {
        if (i > 0)
            hex += L' ';
        _snwprintf_s(sz, _countof(sz), _TRUNCATE, L"%02X", (unsigned)pData[i]);
        hex += sz;
    }
    if (cbTotal > cbShow)
    {
        _snwprintf_s(sz, _countof(sz), _TRUNCATE, L" ... (%lu bytes total)", (unsigned long)cbTotal);
        hex += sz;
    }
    return hex;
}

static std::wstring FormatTimestamp(LONGLONG rawTime)
{
    FILETIME ftUtc;
    ftUtc.dwLowDateTime = (DWORD)(rawTime & 0xFFFFFFFFULL);
    ftUtc.dwHighDateTime = (DWORD)((rawTime >> 32) & 0xFFFFFFFFULL);
    FILETIME ftLocal = {};
    SYSTEMTIME st = {};
    if (FileTimeToLocalFileTime(&ftUtc, &ftLocal) && FileTimeToSystemTime(&ftLocal, &st))
    {
        wchar_t sz[64];
        _snwprintf_s(sz, _countof(sz), _TRUNCATE, L"%04u-%02u-%02u %02u:%02u:%02u.%03u",
                     st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
        return sz;
    }
    return L"????-??-?? ??:??:??.???";
}

// ---- OS / Privilege / Baseline helpers ----

static void InitNtApi()
{
    HMODULE hNt = GetModuleHandleW(L"ntdll.dll");
    if (!hNt)
        return;
    g_pfnRtlGetVersion = (PFN_RtlGetVersion)GetProcAddress(hNt, "RtlGetVersion");
    g_pfnNtQueryInformationProcess = (PFN_NtQueryInformationProcess)GetProcAddress(hNt, "NtQueryInformationProcess");
    g_pfnNtQueryInformationThread = (PFN_NtQueryInformationThread)GetProcAddress(hNt, "NtQueryInformationThread");
    g_pfnNtQuerySystemInformation = (PFN_NtQuerySystemInformation)GetProcAddress(hNt, "NtQuerySystemInformation");
}

static void EnableDebugPrivilege()
{
    HANDLE hToken = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken))
        return;
    LUID luid = {};
    if (LookupPrivilegeValueW(nullptr, L"SeDebugPrivilege", &luid))
    {
        TOKEN_PRIVILEGES tp = {};
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Luid = luid;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr);
    }
    CloseHandle(hToken);
}

static void SeedProcessCache()
{
    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnap == INVALID_HANDLE_VALUE)
        return;
    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(hSnap, &pe))
    {
        do
        {
            ProcCacheEntry entry;
            entry.image = pe.szExeFile;
            entry.parentPid = pe.th32ParentProcessID;
            g_procMap[pe.th32ProcessID] = entry;
        } while (Process32NextW(hSnap, &pe));
    }
    CloseHandle(hSnap);
}

static void LoadKernelModules()
{
    g_kernelModules.clear();
    if (!g_pfnNtQuerySystemInformation)
        return;

    ULONG cb = 64 * 1024;
    std::vector<BYTE> buf;
    for (int attempt = 0; attempt < 6; ++attempt)
    {
        buf.resize(cb);
        ULONG cbNeeded = 0;
        NTSTATUS st = g_pfnNtQuerySystemInformation(11 /* SystemModuleInformation */, buf.data(), cb, &cbNeeded);
        if (st == 0)
        {
            const RTL_PROCESS_MODULES_LOCAL *pMods = (const RTL_PROCESS_MODULES_LOCAL *)buf.data();
            g_kernelModules.reserve(pMods->NumberOfModules);
            for (ULONG i = 0; i < pMods->NumberOfModules; ++i)
            {
                const RTL_PROCESS_MODULE_INFORMATION_LOCAL &m = pMods->Modules[i];
                const char *pszName = (const char *)m.FullPathName + m.OffsetToFileName;
                wchar_t wsz[260] = {};
                MultiByteToWideChar(CP_ACP, 0, pszName, -1, wsz, _countof(wsz));
                ModuleRange r;
                r.base = (uint64_t)(uintptr_t)m.ImageBase;
                r.size = m.ImageSize;
                r.name = wsz;
                g_kernelModules.push_back(r);
            }
            std::sort(g_kernelModules.begin(), g_kernelModules.end(),
                      [](const ModuleRange &a, const ModuleRange &b) { return a.base < b.base; });
            return;
        }
        if ((ULONG)st != 0xC0000004UL /* STATUS_INFO_LENGTH_MISMATCH */)
            return;
        cb = (cbNeeded > cb) ? (cbNeeded + 16384) : (cb * 2);
    }
}

static void DumpCurrentDwmValue(const wchar_t *pszLabel)
{
    HKEY hKey = nullptr;
    LONG err = RegOpenKeyExW(HKEY_CURRENT_USER, c_szDwmKeyPath, 0, KEY_QUERY_VALUE, &hKey);
    if (err != ERROR_SUCCESS)
    {
        Log(L"%s: HKCU\\%s open failed (%ld)\n", pszLabel, c_szDwmKeyPath, err);
        return;
    }

    if (!g_fAllDwm)
    {
        BYTE data[256] = {};
        DWORD cb = sizeof(data);
        DWORD dwType = 0;
        err = RegQueryValueExW(hKey, g_targetValue.c_str(), nullptr, &dwType, data, &cb);
        if (err == ERROR_SUCCESS)
        {
            std::wstring val = FormatRegData(dwType, data, cb, cb);
            Log(L"%s: HKCU\\%s\\%s = %s (%s)\n", pszLabel, c_szDwmKeyPath, g_targetValue.c_str(),
                val.c_str(), RegTypeName(dwType));
        }
        else if (err == ERROR_FILE_NOT_FOUND)
        {
            Log(L"%s: HKCU\\%s\\%s = (not set)\n", pszLabel, c_szDwmKeyPath, g_targetValue.c_str());
        }
        else
        {
            Log(L"%s: HKCU\\%s\\%s query failed (%ld)\n", pszLabel, c_szDwmKeyPath, g_targetValue.c_str(), err);
        }
    }
    else
    {
        Log(L"%s: HKCU\\%s values:\n", pszLabel, c_szDwmKeyPath);
        for (DWORD idx = 0;; ++idx)
        {
            wchar_t szName[256] = {};
            DWORD cchName = _countof(szName);
            BYTE data[256] = {};
            DWORD cbData = sizeof(data);
            DWORD dwType = 0;
            err = RegEnumValueW(hKey, idx, szName, &cchName, nullptr, &dwType, data, &cbData);
            if (err == ERROR_NO_MORE_ITEMS)
                break;
            if (err != ERROR_SUCCESS)
                continue;
            std::wstring val = FormatRegData(dwType, data, cbData, cbData);
            Log(L"  %-38s = %s (%s)\n", szName, val.c_str(), RegTypeName(dwType));
        }
    }

    RegCloseKey(hKey);
}

// ---- Process / Thread / Service / Stack inspection ----

static std::wstring QueryServicesForPid(DWORD pid)
{
    SC_HANDLE hScm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ENUMERATE_SERVICE);
    if (!hScm)
        return L"";

    DWORD cbNeeded = 0;
    DWORD cServices = 0;
    DWORD resume = 0;
    EnumServicesStatusExW(hScm, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_ACTIVE,
                          nullptr, 0, &cbNeeded, &cServices, &resume, nullptr);
    if (cbNeeded == 0)
    {
        CloseServiceHandle(hScm);
        return L"";
    }

    std::vector<BYTE> buf(cbNeeded);
    std::wstring result;
    resume = 0;
    if (EnumServicesStatusExW(hScm, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_ACTIVE,
                              buf.data(), cbNeeded, &cbNeeded, &cServices, &resume, nullptr))
    {
        const ENUM_SERVICE_STATUS_PROCESSW *pList = (const ENUM_SERVICE_STATUS_PROCESSW *)buf.data();
        for (DWORD i = 0; i < cServices; ++i)
        {
            if (pList[i].ServiceStatusProcess.dwProcessId == pid)
            {
                if (!result.empty())
                    result += L", ";
                result += pList[i].lpServiceName;
            }
        }
    }

    CloseServiceHandle(hScm);
    return result;
}

static std::wstring QueryProcessCommandLine(HANDLE hProcess)
{
    if (!hProcess || !g_pfnNtQueryInformationProcess)
        return L"";

    ULONG cb = 4096;
    std::vector<BYTE> buf(cb);
    ULONG cbNeeded = 0;
    NTSTATUS st = g_pfnNtQueryInformationProcess(hProcess, 60 /* ProcessCommandLineInformation */,
                                                 buf.data(), cb, &cbNeeded);
    if ((ULONG)st == 0xC0000004UL || (ULONG)st == 0xC0000023UL /* STATUS_BUFFER_TOO_SMALL */)
    {
        if (cbNeeded > 0 && cbNeeded < 1024 * 1024)
        {
            buf.resize(cbNeeded);
            st = g_pfnNtQueryInformationProcess(hProcess, 60, buf.data(), cbNeeded, &cbNeeded);
        }
    }
    if (st != 0)
        return L"";

    const UNICODE_STRING_LOCAL *pUs = (const UNICODE_STRING_LOCAL *)buf.data();
    if (!pUs->Buffer || pUs->Length == 0)
        return L"";
    return std::wstring(pUs->Buffer, pUs->Length / sizeof(wchar_t));
}

static DWORD QueryParentPid(HANDLE hProcess)
{
    if (!hProcess || !g_pfnNtQueryInformationProcess)
        return 0;
    PROCESS_BASIC_INFORMATION_LOCAL pbi = {};
    ULONG cb = 0;
    if (g_pfnNtQueryInformationProcess(hProcess, 0 /* ProcessBasicInformation */, &pbi, sizeof(pbi), &cb) == 0)
        return (DWORD)pbi.InheritedFromUniqueProcessId;
    return 0;
}

static uint64_t QueryThreadStartAddress(DWORD tid)
{
    if (!g_pfnNtQueryInformationThread || tid == 0)
        return 0;
    HANDLE hThread = OpenThread(THREAD_QUERY_INFORMATION, FALSE, tid);
    if (!hThread)
        hThread = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, tid);
    if (!hThread)
        return 0;
    void *pStart = nullptr;
    ULONG cb = 0;
    NTSTATUS st = g_pfnNtQueryInformationThread(hThread, 9 /* ThreadQuerySetWin32StartAddress */,
                                                &pStart, sizeof(pStart), &cb);
    CloseHandle(hThread);
    return (st == 0) ? (uint64_t)(uintptr_t)pStart : 0;
}

static std::vector<ModuleRange> SnapshotUserModules(HANDLE hProcess, DWORD pid)
{
    std::vector<ModuleRange> mods;
    if (hProcess)
    {
        DWORD cbNeeded = 0;
        std::vector<HMODULE> handles(256);
        if (EnumProcessModulesEx(hProcess, handles.data(), (DWORD)(handles.size() * sizeof(HMODULE)),
                                 &cbNeeded, LIST_MODULES_ALL))
        {
            if (cbNeeded > handles.size() * sizeof(HMODULE))
            {
                handles.resize(cbNeeded / sizeof(HMODULE));
                EnumProcessModulesEx(hProcess, handles.data(), cbNeeded, &cbNeeded, LIST_MODULES_ALL);
            }
            size_t count = cbNeeded / sizeof(HMODULE);
            mods.reserve(count);
            for (size_t i = 0; i < count; ++i)
            {
                MODULEINFO mi = {};
                wchar_t szPath[MAX_PATH] = {};
                if (GetModuleInformation(hProcess, handles[i], &mi, sizeof(mi)))
                {
                    DWORD cch = GetModuleFileNameExW(hProcess, handles[i], szPath, _countof(szPath));
                    ModuleRange r;
                    r.base = (uint64_t)(uintptr_t)mi.lpBaseOfDll;
                    r.size = mi.SizeOfImage;
                    r.name = (cch > 0) ? BaseNameOf(szPath) : L"?";
                    mods.push_back(r);
                }
            }
        }
    }

    if (mods.empty() && pid != 0 && pid != 4)
    {
        HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
        if (hSnap != INVALID_HANDLE_VALUE)
        {
            MODULEENTRY32W me = {};
            me.dwSize = sizeof(me);
            if (Module32FirstW(hSnap, &me))
            {
                do
                {
                    ModuleRange r;
                    r.base = (uint64_t)(uintptr_t)me.modBaseAddr;
                    r.size = me.modBaseSize;
                    r.name = me.szModule;
                    mods.push_back(r);
                } while (Module32NextW(hSnap, &me));
            }
            CloseHandle(hSnap);
        }
    }

    std::sort(mods.begin(), mods.end(),
              [](const ModuleRange &a, const ModuleRange &b) { return a.base < b.base; });
    return mods;
}

static const ModuleRange *FindModule(const std::vector<ModuleRange> &mods, uint64_t addr)
{
    if (mods.empty())
        return nullptr;
    auto it = std::upper_bound(mods.begin(), mods.end(), addr,
                               [](uint64_t a, const ModuleRange &m) { return a < m.base; });
    if (it == mods.begin())
        return nullptr;
    --it;
    if (addr >= it->base && addr < it->base + it->size)
        return &(*it);
    return nullptr;
}

static std::wstring FormatAddress(uint64_t addr, const std::vector<ModuleRange> &userMods,
                                  HANDLE hSymProcess, bool fSymReady)
{
    wchar_t sz[512];
    if (addr >= 0xFFFF000000000000ULL)
    {
        const ModuleRange *pMod = FindModule(g_kernelModules, addr);
        if (!pMod)
        {
            LoadKernelModules();
            pMod = FindModule(g_kernelModules, addr);
        }
        if (pMod)
        {
            _snwprintf_s(sz, _countof(sz), _TRUNCATE, L"%s+0x%llX (0x%016llX)",
                         pMod->name.c_str(), (unsigned long long)(addr - pMod->base), (unsigned long long)addr);
            return sz;
        }
        _snwprintf_s(sz, _countof(sz), _TRUNCATE, L"0x%016llX (kernel)", (unsigned long long)addr);
        return sz;
    }

    const ModuleRange *pMod = FindModule(userMods, addr);
    if (fSymReady && hSymProcess)
    {
        BYTE symBuf[sizeof(SYMBOL_INFOW) + MAX_SYM_NAME * sizeof(wchar_t)] = {};
        SYMBOL_INFOW *pSym = (SYMBOL_INFOW *)symBuf;
        pSym->SizeOfStruct = sizeof(SYMBOL_INFOW);
        pSym->MaxNameLen = MAX_SYM_NAME;
        DWORD64 disp = 0;
        if (SymFromAddrW(hSymProcess, addr, &disp, pSym))
        {
            if (pMod)
            {
                _snwprintf_s(sz, _countof(sz), _TRUNCATE, L"%s!%s+0x%llX (%s+0x%llX)",
                             pMod->name.c_str(), pSym->Name, (unsigned long long)disp,
                             pMod->name.c_str(), (unsigned long long)(addr - pMod->base));
                return sz;
            }
            _snwprintf_s(sz, _countof(sz), _TRUNCATE, L"%s+0x%llX (0x%016llX)",
                         pSym->Name, (unsigned long long)disp, (unsigned long long)addr);
            return sz;
        }
    }

    if (pMod)
    {
        _snwprintf_s(sz, _countof(sz), _TRUNCATE, L"%s+0x%llX (0x%016llX)",
                     pMod->name.c_str(), (unsigned long long)(addr - pMod->base), (unsigned long long)addr);
        return sz;
    }

    _snwprintf_s(sz, _countof(sz), _TRUNCATE, L"0x%016llX", (unsigned long long)addr);
    return sz;
}

static std::wstring LookupProcessShortName(DWORD pid)
{
    if (pid == 0)
        return L"Idle";
    if (pid == 4)
        return L"System";
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (h)
    {
        wchar_t szPath[MAX_PATH] = {};
        DWORD cch = _countof(szPath);
        bool ok = QueryFullProcessImageNameW(h, 0, szPath, &cch) != 0;
        CloseHandle(h);
        if (ok)
            return BaseNameOf(szPath);
    }
    auto it = g_procMap.find(pid);
    if (it != g_procMap.end() && !it->second.image.empty())
        return BaseNameOf(it->second.image);
    return L"?";
}

static void LogProcessAndStack(const EVENT_RECORD *pEvent)
{
    DWORD pid = pEvent->EventHeader.ProcessId;
    DWORD tid = pEvent->EventHeader.ThreadId;

    HANDLE hProc = nullptr;
    bool fHasVmRead = false;
    if (pid != 0 && pid != 4)
    {
        hProc = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
        if (hProc)
            fHasVmRead = true;
        else
            hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    }

    std::wstring imagePath;
    if (pid == 4)
    {
        imagePath = L"System";
    }
    else if (hProc)
    {
        wchar_t szPath[MAX_PATH] = {};
        DWORD cch = _countof(szPath);
        if (QueryFullProcessImageNameW(hProc, 0, szPath, &cch))
            imagePath = szPath;
    }

    DWORD parentPid = hProc ? QueryParentPid(hProc) : 0;
    auto itCache = g_procMap.find(pid);
    if (itCache != g_procMap.end())
    {
        if (imagePath.empty())
            imagePath = itCache->second.image;
        if (parentPid == 0)
            parentPid = itCache->second.parentPid;
    }

    std::wstring shortName = imagePath.empty() ? L"?" : BaseNameOf(imagePath);
    DWORD sessionId = 0xFFFFFFFF;
    ProcessIdToSessionId(pid, &sessionId);

    std::wstring parentName = (parentPid != 0) ? LookupProcessShortName(parentPid) : L"?";
    if (sessionId != 0xFFFFFFFF)
    {
        Log(L"  Process: %s (PID %lu, TID %lu, Session %lu, Parent: %s [%lu])\n",
            shortName.c_str(), (unsigned long)pid, (unsigned long)tid, (unsigned long)sessionId,
            parentName.c_str(), (unsigned long)parentPid);
    }
    else
    {
        Log(L"  Process: %s (PID %lu, TID %lu, Parent: %s [%lu])\n",
            shortName.c_str(), (unsigned long)pid, (unsigned long)tid,
            parentName.c_str(), (unsigned long)parentPid);
    }

    if (!imagePath.empty())
        Log(L"  Image:   %s\n", imagePath.c_str());

    std::wstring cmdLine = QueryProcessCommandLine(hProc);
    if (!cmdLine.empty())
        Log(L"  CmdLine: %s\n", cmdLine.c_str());

    std::wstring services = (pid != 0 && pid != 4) ? QueryServicesForPid(pid) : L"";
    if (!services.empty())
        Log(L"  Service: %s\n", services.c_str());

    // Collect user modules & optional dbghelp symbols (for thread start + stack)
    std::vector<ModuleRange> userMods;
    if (pid != 0 && pid != 4)
        userMods = SnapshotUserModules(fHasVmRead ? hProc : nullptr, pid);

    bool fSymReady = false;
    if (!g_fNoSym && fHasVmRead && hProc)
    {
        SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_NO_PROMPTS);
        const wchar_t *pszSym = g_symPath.empty() ? nullptr : g_symPath.c_str();
        if (SymInitializeW(hProc, pszSym, TRUE))
            fSymReady = true;
    }

    uint64_t startAddr = QueryThreadStartAddress(tid);
    if (startAddr != 0)
    {
        std::wstring startFmt = FormatAddress(startAddr, userMods, hProc, fSymReady);
        Log(L"  Thread:  start=%s\n", startFmt.c_str());
    }

    // Extract stack trace extended items (64-bit and/or 32-bit WOW64)
    std::vector<uint64_t> frames;
    if (!g_fNoStack && pEvent->ExtendedDataCount > 0 && pEvent->ExtendedData)
    {
        for (USHORT i = 0; i < pEvent->ExtendedDataCount; ++i)
        {
            const EVENT_HEADER_EXTENDED_DATA_ITEM &item = pEvent->ExtendedData[i];
            if (item.ExtType == EVENT_HEADER_EXT_TYPE_STACK_TRACE64 &&
                item.DataSize > FIELD_OFFSET(EVENT_EXTENDED_ITEM_STACK_TRACE64, Address))
            {
                const EVENT_EXTENDED_ITEM_STACK_TRACE64 *pStack =
                    (const EVENT_EXTENDED_ITEM_STACK_TRACE64 *)(uintptr_t)item.DataPtr;
                size_t count = (item.DataSize - FIELD_OFFSET(EVENT_EXTENDED_ITEM_STACK_TRACE64, Address)) /
                               sizeof(ULONG64);
                for (size_t f = 0; f < count; ++f)
                    frames.push_back(pStack->Address[f]);
            }
            else if (item.ExtType == EVENT_HEADER_EXT_TYPE_STACK_TRACE32 &&
                     item.DataSize > FIELD_OFFSET(EVENT_EXTENDED_ITEM_STACK_TRACE32, Address))
            {
                const EVENT_EXTENDED_ITEM_STACK_TRACE32 *pStack =
                    (const EVENT_EXTENDED_ITEM_STACK_TRACE32 *)(uintptr_t)item.DataPtr;
                size_t count = (item.DataSize - FIELD_OFFSET(EVENT_EXTENDED_ITEM_STACK_TRACE32, Address)) /
                               sizeof(ULONG);
                for (size_t f = 0; f < count; ++f)
                    frames.push_back(pStack->Address[f]);
            }
        }
    }

    if (!frames.empty())
    {
        Log(L"  Stack (%zu frames):\n", frames.size());
        for (size_t i = 0; i < frames.size(); ++i)
        {
            std::wstring fmt = FormatAddress(frames[i], userMods, hProc, fSymReady);
            Log(L"    [%02zu] %s\n", i, fmt.c_str());
        }
    }
    else if (!g_fNoStack)
    {
        Log(L"  Stack:   (none attached to ETW event)\n");
    }

    if (fSymReady && hProc)
        SymCleanup(hProc);
    if (hProc)
        CloseHandle(hProc);
}

// ---- Bounds-checked payload reader ----

struct ByteReader
{
    const BYTE *p;
    size_t cb;
    size_t pos;

    bool ReadU16(UINT16 &out)
    {
        if (pos + 2 > cb)
            return false;
        memcpy(&out, p + pos, 2);
        pos += 2;
        return true;
    }

    bool ReadU32(UINT32 &out)
    {
        if (pos + 4 > cb)
            return false;
        memcpy(&out, p + pos, 4);
        pos += 4;
        return true;
    }

    bool ReadPtr(size_t ptrSize, uint64_t &out)
    {
        if (pos + ptrSize > cb)
            return false;
        out = 0;
        if (ptrSize == 8)
            memcpy(&out, p + pos, 8);
        else
        {
            UINT32 v = 0;
            memcpy(&v, p + pos, 4);
            out = v;
        }
        pos += ptrSize;
        return true;
    }

    bool ReadWString(std::wstring &out)
    {
        out.clear();
        while (pos + 2 <= cb)
        {
            wchar_t ch = 0;
            memcpy(&ch, p + pos, 2);
            pos += 2;
            if (ch == L'\0')
                return true;
            out.push_back(ch);
        }
        return false;
    }

    bool ReadBytes(size_t n, const BYTE *&outPtr)
    {
        if (pos + n > cb)
            return false;
        outPtr = p + pos;
        pos += n;
        return true;
    }
};

// ---- TDH helper for Kernel-Process events ----

static bool TdhReadU32(PEVENT_RECORD pEvent, const wchar_t *pszProp, DWORD &out)
{
    PROPERTY_DATA_DESCRIPTOR desc = {};
    desc.PropertyName = (ULONGLONG)(uintptr_t)pszProp;
    desc.ArrayIndex = ULONG_MAX;
    DWORD val = 0;
    if (TdhGetProperty(pEvent, 0, nullptr, 1, &desc, sizeof(val), (PBYTE)&val) == ERROR_SUCCESS)
    {
        out = val;
        return true;
    }
    return false;
}

static bool TdhReadWString(PEVENT_RECORD pEvent, const wchar_t *pszProp, std::wstring &out)
{
    PROPERTY_DATA_DESCRIPTOR desc = {};
    desc.PropertyName = (ULONGLONG)(uintptr_t)pszProp;
    desc.ArrayIndex = ULONG_MAX;
    ULONG cb = 0;
    if (TdhGetPropertySize(pEvent, 0, nullptr, 1, &desc, &cb) != ERROR_SUCCESS || cb == 0 || cb > 65536)
        return false;
    std::vector<BYTE> buf(cb + 2, 0);
    if (TdhGetProperty(pEvent, 0, nullptr, 1, &desc, cb, buf.data()) != ERROR_SUCCESS)
        return false;
    out = (const wchar_t *)buf.data();
    return true;
}

// ---- Matching & Event Dispatch ----

static std::wstring ResolveKeyName(uint64_t keyObj, const std::wstring &eventKeyName)
{
    if (!eventKeyName.empty())
        return eventKeyName;
    auto it = g_keyMap.find(keyObj);
    if (it != g_keyMap.end())
        return it->second.path;
    return L"";
}

static bool IsDwmKeyPath(const std::wstring &keyPath)
{
    if (keyPath.empty())
        return false;
    return EndsWithI(keyPath, L"\\Windows\\DWM") || EndsWithI(keyPath, L"\\DWM") ||
           ContainsI(keyPath, L"\\Windows\\DWM\\");
}

static bool MatchesFilter(const std::wstring &keyPath, const std::wstring &valueName)
{
    if (!g_fAllDwm)
        return _wcsicmp(valueName.c_str(), g_targetValue.c_str()) == 0;

    if (IsDwmKeyPath(keyPath))
        return true;
    if (StartsWithI(valueName, L"Colorization"))
        return true;
    if (_wcsicmp(valueName.c_str(), L"AccentColor") == 0 ||
        _wcsicmp(valueName.c_str(), L"AccentColorInactive") == 0 ||
        _wcsicmp(valueName.c_str(), L"ColorPrevalence") == 0)
        return true;
    return false;
}

static void HandleProcessEvent(PEVENT_RECORD pEvent)
{
    USHORT id = pEvent->EventHeader.EventDescriptor.Id;
    if (id == EV_PROC_START)
    {
        DWORD pid = 0;
        DWORD ppid = 0;
        std::wstring img;
        if (TdhReadU32(pEvent, L"ProcessID", pid))
        {
            TdhReadU32(pEvent, L"ParentProcessID", ppid);
            TdhReadWString(pEvent, L"ImageName", img);
            ProcCacheEntry entry;
            entry.image = img;
            entry.parentPid = ppid;
            g_procMap[pid] = entry;
            if (g_procMap.size() > 8192)
                g_procMap.clear();
        }
    }
    else if (id == EV_PROC_STOP)
    {
        // Keep recently stopped process entries so delayed registry events can still look them up.
        if (g_procMap.size() > 8192)
        {
            DWORD pid = 0;
            if (TdhReadU32(pEvent, L"ProcessID", pid))
                g_procMap.erase(pid);
        }
    }
}

static void HandleRegistryEvent(PEVENT_RECORD pEvent)
{
    ++g_cRegEvents;
    USHORT id = pEvent->EventHeader.EventDescriptor.Id;
    size_t ptrSize = (pEvent->EventHeader.Flags & EVENT_HEADER_FLAG_64_BIT_HEADER) ? 8 : 4;
    ByteReader rd = {(const BYTE *)pEvent->UserData, pEvent->UserDataLength, 0};

    if (id == EV_REG_CREATE_KEY || id == EV_REG_OPEN_KEY)
    {
        uint64_t baseObj = 0, keyObj = 0;
        UINT32 status = 0, disp = 0;
        std::wstring baseName, relName;
        if (!rd.ReadPtr(ptrSize, baseObj) || !rd.ReadPtr(ptrSize, keyObj) ||
            !rd.ReadU32(status) || !rd.ReadU32(disp) ||
            !rd.ReadWString(baseName) || !rd.ReadWString(relName))
            return;
        if (status != 0 || keyObj == 0)
            return;

        if (baseName.empty() && baseObj != 0)
        {
            auto itBase = g_keyMap.find(baseObj);
            if (itBase != g_keyMap.end())
                baseName = itBase->second.path;
        }
        std::wstring full = JoinKeyPath(baseName, relName);
        if (full.empty())
            return;

        auto it = g_keyMap.find(keyObj);
        if (it != g_keyMap.end() && _wcsicmp(it->second.path.c_str(), full.c_str()) == 0)
        {
            it->second.refCount++;
        }
        else
        {
            if (g_keyMap.size() > 100000)
            {
                // Prune non-DWM keys to keep memory bounded during long runs.
                for (auto cur = g_keyMap.begin(); cur != g_keyMap.end();)
                {
                    if (!IsDwmKeyPath(cur->second.path))
                        cur = g_keyMap.erase(cur);
                    else
                        ++cur;
                }
            }
            KeyEntry ke;
            ke.path = full;
            ke.refCount = 1;
            g_keyMap[keyObj] = ke;
        }
        return;
    }

    if (id == EV_REG_CLOSE_KEY)
    {
        uint64_t keyObj = 0;
        if (!rd.ReadPtr(ptrSize, keyObj))
            return;
        auto it = g_keyMap.find(keyObj);
        if (it != g_keyMap.end())
        {
            if (it->second.refCount <= 1)
                g_keyMap.erase(it);
            else
                it->second.refCount--;
        }
        return;
    }

    if (id == EV_REG_SET_VALUE_KEY)
    {
        uint64_t keyObj = 0;
        UINT32 status = 0, type = 0, dataSize = 0;
        std::wstring keyName, valueName;
        if (!rd.ReadPtr(ptrSize, keyObj) || !rd.ReadU32(status) || !rd.ReadU32(type) || !rd.ReadU32(dataSize) ||
            !rd.ReadWString(keyName) || !rd.ReadWString(valueName))
            return;

        std::wstring resolvedKey = ResolveKeyName(keyObj, keyName);
        if (!MatchesFilter(resolvedKey, valueName))
            return;

        ++g_cMatched;

        UINT16 cbCaptured = 0;
        const BYTE *pCaptured = nullptr;
        bool hasCaptured = rd.ReadU16(cbCaptured) && rd.ReadBytes(cbCaptured, pCaptured);

        bool hasPrev = false;
        UINT32 prevType = 0, prevSize = 0;
        UINT16 cbPrevCaptured = 0;
        const BYTE *pPrevCaptured = nullptr;
        if (hasCaptured && rd.pos + 10 <= rd.cb)
        {
            if (rd.ReadU32(prevType) && rd.ReadU32(prevSize) && rd.ReadU16(cbPrevCaptured) &&
                rd.ReadBytes(cbPrevCaptured, pPrevCaptured))
                hasPrev = true;
        }

        std::wstring ts = FormatTimestamp(pEvent->EventHeader.TimeStamp.QuadPart);
        Log(L"\n[%s] SetValueKey  status=0x%08lX%s\n",
            ts.c_str(), (unsigned long)status, (status == 0) ? L" (OK)" : L"");
        if (!resolvedKey.empty())
            Log(L"  Key:     %s\n", resolvedKey.c_str());
        else
            Log(L"  Key:     (unknown; KeyObject=0x%016llX opened before trace)\n", (unsigned long long)keyObj);

        Log(L"  Value:   %s  (%s, %lu bytes)\n",
            valueName.c_str(), RegTypeName(type), (unsigned long)dataSize);

        std::wstring newFmt = FormatRegData(type, pCaptured, hasCaptured ? cbCaptured : 0, dataSize);
        if (hasPrev && (prevSize > 0 || prevType != 0))
        {
            std::wstring prevFmt = FormatRegData(prevType, pPrevCaptured, cbPrevCaptured, prevSize);
            Log(L"  Data:    prev=%s -> new=%s\n", prevFmt.c_str(), newFmt.c_str());
        }
        else if (hasPrev)
        {
            Log(L"  Data:    prev=(none) -> new=%s\n", newFmt.c_str());
        }
        else
        {
            Log(L"  Data:    new=%s\n", newFmt.c_str());
        }

        LogProcessAndStack(pEvent);
        return;
    }

    if (id == EV_REG_DELETE_VALUE_KEY)
    {
        uint64_t keyObj = 0;
        UINT32 status = 0;
        std::wstring keyName, valueName;
        if (!rd.ReadPtr(ptrSize, keyObj) || !rd.ReadU32(status) ||
            !rd.ReadWString(keyName) || !rd.ReadWString(valueName))
            return;

        std::wstring resolvedKey = ResolveKeyName(keyObj, keyName);
        if (!MatchesFilter(resolvedKey, valueName))
            return;

        ++g_cMatched;
        std::wstring ts = FormatTimestamp(pEvent->EventHeader.TimeStamp.QuadPart);
        Log(L"\n[%s] DeleteValueKey  status=0x%08lX%s\n",
            ts.c_str(), (unsigned long)status, (status == 0) ? L" (OK)" : L"");
        if (!resolvedKey.empty())
            Log(L"  Key:     %s\n", resolvedKey.c_str());
        else
            Log(L"  Key:     (unknown; KeyObject=0x%016llX opened before trace)\n", (unsigned long long)keyObj);
        Log(L"  Value:   %s\n", valueName.c_str());
        LogProcessAndStack(pEvent);
        return;
    }

    if (id == EV_REG_DELETE_KEY)
    {
        uint64_t keyObj = 0;
        UINT32 status = 0;
        std::wstring keyName;
        if (!rd.ReadPtr(ptrSize, keyObj) || !rd.ReadU32(status) || !rd.ReadWString(keyName))
            return;

        std::wstring resolvedKey = ResolveKeyName(keyObj, keyName);
        if (!IsDwmKeyPath(resolvedKey))
            return;

        ++g_cMatched;
        std::wstring ts = FormatTimestamp(pEvent->EventHeader.TimeStamp.QuadPart);
        Log(L"\n[%s] DeleteKey  status=0x%08lX%s\n",
            ts.c_str(), (unsigned long)status, (status == 0) ? L" (OK)" : L"");
        Log(L"  Key:     %s\n", resolvedKey.c_str());
        LogProcessAndStack(pEvent);
    }
}

static VOID WINAPI EventCallback(PEVENT_RECORD pEvent)
{
    if (!pEvent)
        return;
    if (IsEqualGUID(pEvent->EventHeader.ProviderId, c_guidKernelRegistry))
        HandleRegistryEvent(pEvent);
    else if (IsEqualGUID(pEvent->EventHeader.ProviderId, c_guidKernelProcess))
        HandleProcessEvent(pEvent);
}

// ---- ETW Session Control ----

struct TracePropsBuf
{
    EVENT_TRACE_PROPERTIES props;
    wchar_t szName[128];
};

static void InitTraceProps(TracePropsBuf &tp)
{
    memset(&tp, 0, sizeof(tp));
    tp.props.Wnode.BufferSize = sizeof(tp);
    tp.props.Wnode.Flags = WNODE_FLAG_TRACED_GUID;
    tp.props.Wnode.ClientContext = 1; // QPC
    tp.props.LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
    tp.props.BufferSize = 64;
    tp.props.MinimumBuffers = 8;
    tp.props.MaximumBuffers = 64;
    tp.props.FlushTimer = 1;
    tp.props.LoggerNameOffset = FIELD_OFFSET(TracePropsBuf, szName);
    wcscpy_s(tp.szName, c_szSessionName);
}

static void StopStaleSession()
{
    TracePropsBuf tp;
    InitTraceProps(tp);
    ControlTraceW(0, c_szSessionName, &tp.props, EVENT_TRACE_CONTROL_STOP);
}

static void StopSession()
{
    TracePropsBuf tp;
    InitTraceProps(tp);
    if (ControlTraceW(g_hSession, g_hSession ? nullptr : c_szSessionName, &tp.props, EVENT_TRACE_CONTROL_STOP) ==
        ERROR_SUCCESS)
    {
        g_eventsLost = tp.props.EventsLost;
    }
}

static BOOL WINAPI ConsoleCtrlHandler(DWORD dwCtrlType)
{
    switch (dwCtrlType)
    {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
    case CTRL_CLOSE_EVENT:
    case CTRL_SHUTDOWN_EVENT:
        if (InterlockedExchange(&g_fStopping, 1) == 0)
        {
            if (g_hStopEvent)
                SetEvent(g_hStopEvent);
            StopSession();
        }
        return TRUE;
    default:
        return FALSE;
    }
}

struct ConsumerCtx
{
    TRACEHANDLE hTrace;
    ULONG status;
};

static DWORD WINAPI ConsumerThreadProc(void *pParam)
{
    ConsumerCtx *pCtx = (ConsumerCtx *)pParam;
    pCtx->status = ProcessTrace(&pCtx->hTrace, 1, nullptr, nullptr);
    return 0;
}

// ---- CLI ----

static void PrintUsage()
{
    Log(L"Usage: colorbalmon.exe [options]\n"
        L"  -o <file>         Append UTF-8 log output to <file>\n"
        L"  -all              Log all writes/deletes under \\DWM and all Colorization*/AccentColor* values\n"
        L"  -value <name>     Monitor a specific registry value name (default: ColorizationColorBalance)\n"
        L"  -nostack          Disable ETW call stack capture\n"
        L"  -nosym            Disable dbghelp symbol resolution (still shows module+offset)\n"
        L"  -sym <path>       Symbol search path (default: _NT_SYMBOL_PATH, else C:\\symbols if present)\n"
        L"  -duration <sec>   Stop automatically after <sec> seconds\n"
        L"  -h, /?            Show this help\n");
}

static void DetectDefaultSymPath()
{
    wchar_t szEnv[1024] = {};
    DWORD cch = GetEnvironmentVariableW(L"_NT_SYMBOL_PATH", szEnv, _countof(szEnv));
    if (cch > 0 && cch < _countof(szEnv))
    {
        g_symPath = szEnv;
        return;
    }
    DWORD attr = GetFileAttributesW(L"C:\\symbols");
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY))
        g_symPath = L"C:\\symbols";
}

int wmain(int argc, wchar_t **argv)
{
    InitNtApi();

    bool fUserSymPath = false;
    for (int i = 1; i < argc; ++i)
    {
        const wchar_t *arg = argv[i];
        if (_wcsicmp(arg, L"-h") == 0 || _wcsicmp(arg, L"--help") == 0 || wcscmp(arg, L"/?") == 0)
        {
            PrintUsage();
            return 0;
        }
        else if (_wcsicmp(arg, L"-o") == 0 && i + 1 < argc)
        {
            g_logPath = argv[++i];
        }
        else if (_wcsicmp(arg, L"-all") == 0)
        {
            g_fAllDwm = true;
        }
        else if (_wcsicmp(arg, L"-value") == 0 && i + 1 < argc)
        {
            g_targetValue = argv[++i];
        }
        else if (_wcsicmp(arg, L"-nostack") == 0)
        {
            g_fNoStack = true;
        }
        else if (_wcsicmp(arg, L"-nosym") == 0)
        {
            g_fNoSym = true;
        }
        else if (_wcsicmp(arg, L"-sym") == 0 && i + 1 < argc)
        {
            g_symPath = argv[++i];
            fUserSymPath = true;
        }
        else if (_wcsicmp(arg, L"-duration") == 0 && i + 1 < argc)
        {
            g_durationSec = (DWORD)_wtol(argv[++i]);
        }
        else
        {
            Log(L"Unknown option: %s\n", arg);
            PrintUsage();
            return 2;
        }
    }

    if (!fUserSymPath && !g_fNoSym)
        DetectDefaultSymPath();

    if (!g_logPath.empty())
    {
        if (_wfopen_s(&g_pLogFile, g_logPath.c_str(), L"ab") != 0 || !g_pLogFile)
        {
            Log(L"Failed to open log file: %s\n", g_logPath.c_str());
            return 1;
        }
    }

    OSVERSIONINFOW osvi = {sizeof(osvi)};
    if (g_pfnRtlGetVersion)
        g_pfnRtlGetVersion(&osvi);

    Log(L"=== colorbalmon (OS %lu.%lu.%lu, PID %lu) ===\n",
        (unsigned long)osvi.dwMajorVersion, (unsigned long)osvi.dwMinorVersion,
        (unsigned long)osvi.dwBuildNumber, (unsigned long)GetCurrentProcessId());
    if (g_fAllDwm)
        Log(L"Filter:  ALL writes/deletes under \\DWM and Colorization*/AccentColor* values\n");
    else
        Log(L"Filter:  value \"%s\"\n", g_targetValue.c_str());
    if (!g_logPath.empty())
        Log(L"Log:     %s\n", g_logPath.c_str());
    Log(L"Symbols: %s\n",
        g_fNoSym ? L"disabled (-nosym)" : (g_symPath.empty() ? L"exports only (no local symbol path)" : g_symPath.c_str()));

    DumpCurrentDwmValue(L"Initial");

    EnableDebugPrivilege();
    SeedProcessCache();
    LoadKernelModules();

    // Stop any stale session from an earlier abnormal exit.
    StopStaleSession();

    TracePropsBuf tp;
    InitTraceProps(tp);
    ULONG err = StartTraceW(&g_hSession, c_szSessionName, &tp.props);
    if (err != ERROR_SUCCESS)
    {
        if (err == ERROR_ACCESS_DENIED)
            Log(L"StartTrace failed: ERROR_ACCESS_DENIED (5) - run from an elevated (Administrator) prompt.\n");
        else
            Log(L"StartTrace failed: %lu\n", (unsigned long)err);
        if (g_pLogFile)
            fclose(g_pLogFile);
        return 1;
    }

    // Enable Microsoft-Windows-Kernel-Registry with stack traces filtered to SetValueKey / DeleteValueKey / DeleteKey.
    bool fKeyPathTracking = true;
    bool fStackActive = false;
    ULONGLONG regKeywords = KW_REG_CLOSE_KEY | KW_REG_SET_VALUE | KW_REG_DELETE_VALUE |
                            KW_REG_CREATE_KEY | KW_REG_OPEN_KEY | KW_REG_DELETE_KEY;

    if (!g_fNoStack)
    {
        BYTE filterBuf[FIELD_OFFSET(EVENT_FILTER_EVENT_ID, Events) + 3 * sizeof(USHORT)] = {};
        EVENT_FILTER_EVENT_ID *pEvIds = (EVENT_FILTER_EVENT_ID *)filterBuf;
        pEvIds->FilterIn = TRUE;
        pEvIds->Count = 3;
        pEvIds->Events[0] = EV_REG_DELETE_KEY;
        pEvIds->Events[1] = EV_REG_SET_VALUE_KEY;
        pEvIds->Events[2] = EV_REG_DELETE_VALUE_KEY;

        EVENT_FILTER_DESCRIPTOR filterDesc = {};
        filterDesc.Ptr = (ULONGLONG)(uintptr_t)filterBuf;
        filterDesc.Size = sizeof(filterBuf);
        filterDesc.Type = EVENT_FILTER_TYPE_STACKWALK;

        ENABLE_TRACE_PARAMETERS params = {};
        params.Version = ENABLE_TRACE_PARAMETERS_VERSION_2;
        params.EnableProperty = EVENT_ENABLE_PROPERTY_STACK_TRACE;
        params.EnableFilterDesc = &filterDesc;
        params.FilterDescCount = 1;

        err = EnableTraceEx2(g_hSession, &c_guidKernelRegistry, EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                             TRACE_LEVEL_INFORMATION, regKeywords, 0, 0, &params);
        if (err == ERROR_SUCCESS)
        {
            fStackActive = true;
        }
        else if (err != ERROR_ACCESS_DENIED)
        {
            // Fallback for older builds without EVENT_FILTER_TYPE_STACKWALK: enable write/delete events only
            // so we still capture stacks without walking stacks on every OpenKey.
            Log(L"Note: EVENT_FILTER_TYPE_STACKWALK unavailable (%lu); capturing stacks on write/delete events only.\n",
                (unsigned long)err);
            fKeyPathTracking = false;
            ENABLE_TRACE_PARAMETERS paramsFallback = {};
            paramsFallback.Version = ENABLE_TRACE_PARAMETERS_VERSION_2;
            paramsFallback.EnableProperty = EVENT_ENABLE_PROPERTY_STACK_TRACE;
            err = EnableTraceEx2(g_hSession, &c_guidKernelRegistry, EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                                 TRACE_LEVEL_INFORMATION,
                                 KW_REG_SET_VALUE | KW_REG_DELETE_VALUE | KW_REG_DELETE_KEY, 0, 0, &paramsFallback);
            if (err == ERROR_SUCCESS)
            {
                fStackActive = true;
            }
            else if (err != ERROR_ACCESS_DENIED)
            {
                Log(L"Note: Stack trace capture unavailable (%lu); continuing without stacks.\n", (unsigned long)err);
                fKeyPathTracking = true;
                err = EnableTraceEx2(g_hSession, &c_guidKernelRegistry, EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                                     TRACE_LEVEL_INFORMATION, regKeywords, 0, 0, nullptr);
            }
        }
    }
    else
    {
        err = EnableTraceEx2(g_hSession, &c_guidKernelRegistry, EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                             TRACE_LEVEL_INFORMATION, regKeywords, 0, 0, nullptr);
    }

    if (err != ERROR_SUCCESS)
    {
        if (err == ERROR_ACCESS_DENIED)
            Log(L"EnableTraceEx2 (Kernel-Registry) failed: ERROR_ACCESS_DENIED (5) - run from an elevated (Administrator) prompt.\n");
        else
            Log(L"EnableTraceEx2 (Kernel-Registry) failed: %lu\n", (unsigned long)err);
        StopSession();
        if (g_pLogFile)
            fclose(g_pLogFile);
        return 1;
    }

    // Best-effort process start tracking so short-lived processes are still identified.
    EnableTraceEx2(g_hSession, &c_guidKernelProcess, EVENT_CONTROL_CODE_ENABLE_PROVIDER,
                   TRACE_LEVEL_INFORMATION, KW_PROC_PROCESS, 0, 0, nullptr);

    Log(L"Stacks:  %s (key-path tracking: %s)\n",
        fStackActive ? L"enabled" : L"disabled",
        fKeyPathTracking ? L"enabled" : L"minimal");

    EVENT_TRACE_LOGFILEW logFile = {};
    logFile.LoggerName = (LPWSTR)c_szSessionName;
    logFile.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD;
    logFile.EventRecordCallback = EventCallback;

    TRACEHANDLE hTrace = OpenTraceW(&logFile);
    if (hTrace == INVALID_PROCESSTRACE_HANDLE)
    {
        Log(L"OpenTrace failed: %lu\n", (unsigned long)GetLastError());
        StopSession();
        if (g_pLogFile)
            fclose(g_pLogFile);
        return 1;
    }

    g_hStopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);

    ConsumerCtx ctx = {hTrace, ERROR_SUCCESS};
    HANDLE hThread = CreateThread(nullptr, 0, ConsumerThreadProc, &ctx, 0, nullptr);
    if (!hThread)
    {
        Log(L"CreateThread failed: %lu\n", (unsigned long)GetLastError());
        CloseTrace(hTrace);
        StopSession();
        if (g_pLogFile)
            fclose(g_pLogFile);
        return 1;
    }

    if (g_durationSec > 0)
        Log(L"Listening for %lu seconds (or press Ctrl+C to stop)...\n", (unsigned long)g_durationSec);
    else
        Log(L"Listening... Press Ctrl+C to stop.\n");

    HANDLE waits[2] = {g_hStopEvent, hThread};
    DWORD waitMs = (g_durationSec > 0) ? (g_durationSec * 1000UL) : INFINITE;
    DWORD wr = WaitForMultipleObjects(2, waits, FALSE, waitMs);
    if (wr == WAIT_TIMEOUT && InterlockedExchange(&g_fStopping, 1) == 0)
        StopSession();

    WaitForSingleObject(hThread, 10000);
    CloseHandle(hThread);
    CloseTrace(hTrace);

    if (InterlockedExchange(&g_fStopping, 1) == 0)
        StopSession();

    Log(L"\n=== Stopped (registry events seen: %llu, matched: %llu, lost: %lu) ===\n",
        (unsigned long long)g_cRegEvents, (unsigned long long)g_cMatched, (unsigned long)g_eventsLost);
    DumpCurrentDwmValue(L"Final");

    if (g_hStopEvent)
        CloseHandle(g_hStopEvent);
    if (g_pLogFile)
        fclose(g_pLogFile);
    return 0;
}
