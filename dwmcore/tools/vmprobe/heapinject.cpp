// Loads heapwatch.dll into the running dwm.exe. Runs in the guest, elevated (vmrun runProgramInGuest without -interactive):
//   heapinject C:\dwmcore_test\heapwatch.dll
// dwm.exe is in another session, where CreateRemoteThread fails, hence NtCreateThreadEx.

#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>

typedef LONG(NTAPI *NtCreateThreadExFn)(PHANDLE, ACCESS_MASK, void *, HANDLE, void *, void *, ULONG, SIZE_T, SIZE_T, SIZE_T, void *);

static void EnableDebugPrivilege()
{
    HANDLE hToken;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &hToken))
    {
        TOKEN_PRIVILEGES privileges = {};
        privileges.PrivilegeCount = 1;
        privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        LookupPrivilegeValueW(nullptr, L"SeDebugPrivilege", &privileges.Privileges[0].Luid);
        AdjustTokenPrivileges(hToken, FALSE, &privileges, 0, nullptr, nullptr);
        CloseHandle(hToken);
    }
}

int wmain(int argc, wchar_t **argv)
{
    if (argc < 2)
        return 2;
    EnableDebugPrivilege();

    DWORD pid = 0;
    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry = {sizeof(entry)};
    for (BOOL f = Process32FirstW(hSnapshot, &entry); f; f = Process32NextW(hSnapshot, &entry))
    {
        if (!_wcsicmp(entry.szExeFile, L"dwm.exe"))
            pid = entry.th32ProcessID;
    }
    CloseHandle(hSnapshot);
    printf("dwm.exe %lu\n", pid);

    HANDLE hProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!hProcess)
    {
        printf("OpenProcess %lu\n", GetLastError());
        return 1;
    }
    SIZE_T cb = (wcslen(argv[1]) + 1) * sizeof(wchar_t);
    void *pRemote = VirtualAllocEx(hProcess, nullptr, cb, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    WriteProcessMemory(hProcess, pRemote, argv[1], cb, nullptr);
    auto pfnCreate = (NtCreateThreadExFn)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtCreateThreadEx");
    HANDLE hThread = nullptr;
    LONG status = pfnCreate(&hThread, THREAD_ALL_ACCESS, nullptr, hProcess, GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"),
                            pRemote, 0, 0, 0, 0, nullptr);
    printf("NtCreateThreadEx 0x%08X\n", (unsigned)status);
    if (status < 0)
        return 1;
    WaitForSingleObject(hThread, 10000);
    DWORD result = 0;
    GetExitCodeThread(hThread, &result);
    printf("LoadLibrary low part 0x%08X\n", (unsigned)result);
    return result ? 0 : 1;
}
