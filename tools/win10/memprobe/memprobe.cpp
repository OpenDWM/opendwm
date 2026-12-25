// memprobe.exe <log> [-n <image name>] [-i <seconds> <count>] [-v]: how much memory the session's DWM holds.
//
// One line a sample: private bytes (commit), working set and its private part, handles, GDI and USER objects, and the
// display adapter's memory by segment that the process has committed ("local" is the card's, "shared" the system's).
// -v adds the address space: commit by kind (heaps and other private memory, mapped sections, images, stacks) and the
// largest allocations. -n: another process of the session (default dwm.exe). -i: a sample every so many seconds, to
// look for growth. Run it elevated: it opens the process. Standalone tool (static CRT).
//
// Build (from the repo root, in a VS x64 prompt):
//   cl /nologo /O2 /MT /W4 tools\win10\memprobe\memprobe.cpp /Fe:build\memprobe\memprobe.exe
//      /Fo:build\memprobe\ user32.lib gdi32.lib psapi.lib advapi32.lib ntdll.lib

#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <winternl.h>
#include <d3dkmthk.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *g_pLog;

static double MB(ULONG64 cb) { return cb / 1048576.0; }

static DWORD FindProcess(const char *pszName)
{
    DWORD session = 0, found = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    if (!session)
        session = WTSGetActiveConsoleSessionId();
    HANDLE h = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 pe = {sizeof(pe)};
    for (BOOL f = Process32First(h, &pe); f; f = Process32Next(h, &pe))
    {
        DWORD s;
        if (!_stricmp(pe.szExeFile, pszName) && ProcessIdToSessionId(pe.th32ProcessID, &s) && s == session)
            found = pe.th32ProcessID;
    }
    CloseHandle(h);
    return found;
}

// The private part of the working set, from the pages themselves.
static ULONG64 PrivateWorkingSet(HANDLE hProcess)
{
    ULONG64 cb = 0;
    MEMORY_BASIC_INFORMATION mbi;
    static PSAPI_WORKING_SET_EX_INFORMATION rg[4096];
    for (BYTE *p = nullptr; VirtualQueryEx(hProcess, p, &mbi, sizeof(mbi)); p = (BYTE *)mbi.BaseAddress + mbi.RegionSize)
    {
        if (mbi.State != MEM_COMMIT)
            continue;
        SIZE_T cPages = mbi.RegionSize / 4096;
        for (SIZE_T i = 0; i < cPages; i += 4096)
        {
            SIZE_T c = min(cPages - i, (SIZE_T)4096);
            for (SIZE_T k = 0; k < c; ++k)
                rg[k].VirtualAddress = (BYTE *)mbi.BaseAddress + (i + k) * 4096;
            if (!QueryWorkingSetEx(hProcess, rg, (DWORD)(c * sizeof(rg[0]))))
                continue;
            for (SIZE_T k = 0; k < c; ++k)
                if (rg[k].VirtualAttributes.Valid && !rg[k].VirtualAttributes.Shared)
                    cb += 4096;
        }
    }
    return cb;
}

struct Region
{
    BYTE *pBase;
    ULONG64 cbCommit;
    DWORD type, protect;
    bool fGuard;
};

static int __cdecl ByCommit(const void *a, const void *b)
{
    ULONG64 x = ((const Region *)a)->cbCommit, y = ((const Region *)b)->cbCommit;
    return x < y ? 1 : x > y ? -1 : 0;
}

static void AddressSpace(HANDLE hProcess)
{
    static Region rg[65536];
    int c = 0;
    MEMORY_BASIC_INFORMATION mbi;
    for (BYTE *p = nullptr; VirtualQueryEx(hProcess, p, &mbi, sizeof(mbi)); p = (BYTE *)mbi.BaseAddress + mbi.RegionSize)
    {
        if (mbi.State == MEM_FREE)
            continue;
        if (!c || rg[c - 1].pBase != mbi.AllocationBase)
        {
            if (c == ARRAYSIZE(rg))
                break;
            rg[c++] = {(BYTE *)mbi.AllocationBase, 0, mbi.Type, mbi.AllocationProtect, false};
        }
        if (mbi.State == MEM_COMMIT)
        {
            rg[c - 1].cbCommit += mbi.RegionSize;
            rg[c - 1].fGuard |= (mbi.Protect & PAGE_GUARD) != 0;
        }
    }
    ULONG64 cbPrivate = 0, cbStack = 0, cbMapped = 0, cbImage = 0, cbWC = 0;
    for (int i = 0; i < c; ++i)
    {
        if (rg[i].type == MEM_IMAGE)
            cbImage += rg[i].cbCommit;
        else if (rg[i].type == MEM_MAPPED)
            cbMapped += rg[i].cbCommit;
        else if (rg[i].fGuard)
            cbStack += rg[i].cbCommit;
        else if (rg[i].protect & (PAGE_WRITECOMBINE | PAGE_NOCACHE))
            cbWC += rg[i].cbCommit;
        else
            cbPrivate += rg[i].cbCommit;
    }
    fprintf(g_pLog, "  address space: private %.2f  write-combined %.2f  stacks %.2f  mapped %.2f  images %.2f MB\n",
            MB(cbPrivate), MB(cbWC), MB(cbStack), MB(cbMapped), MB(cbImage));
    qsort(rg, c, sizeof(rg[0]), ByCommit);
    for (int i = 0, n = 0; i < c && n < 60 && rg[i].cbCommit >= 65536 * 4; ++i)
    {
        char szName[MAX_PATH] = "";
        if (rg[i].type != MEM_PRIVATE)
            GetMappedFileNameA(hProcess, rg[i].pBase, szName, MAX_PATH);
        if (rg[i].type == MEM_IMAGE)
            continue;
        const char *pszFile = strrchr(szName, '\\');
        fprintf(g_pLog, "    %p %9.2f KB %s%s protect %lx %s\n", rg[i].pBase, rg[i].cbCommit / 1024.0,
                rg[i].type == MEM_MAPPED ? "mapped" : "private", rg[i].fGuard ? " stack" : "", rg[i].protect,
                pszFile ? pszFile + 1 : "");
        ++n;
    }
}

static void GpuOf(HANDLE hProcess, LUID luid, bool fVerbose)
{
    NTSTATUS st;
    D3DKMT_QUERYSTATISTICS q = {D3DKMT_QUERYSTATISTICS_ADAPTER, luid};
    ULONG cSegments = D3DKMTQueryStatistics(&q) >= 0 ? q.QueryResult.AdapterInformation.NbSegments : 0;
    ULONG64 cbLocal = 0, cbShared = 0;
    for (ULONG i = 0; i < cSegments; ++i)
    {
        q = {D3DKMT_QUERYSTATISTICS_SEGMENT, luid};
        q.QuerySegment.SegmentId = i;
        if (D3DKMTQueryStatistics(&q) < 0)
            continue;
        bool fAperture = q.QueryResult.SegmentInformation.Aperture != 0;
        ULONG64 cbAll = q.QueryResult.SegmentInformation.BytesCommitted;
        q = {D3DKMT_QUERYSTATISTICS_PROCESS_SEGMENT, luid, hProcess};
        q.QueryProcessSegment.SegmentId = i;
        st = D3DKMTQueryStatistics(&q);
        ULONG64 cb = st >= 0 ? q.QueryResult.ProcessSegmentInformation.BytesCommitted : 0;
        (fAperture ? cbShared : cbLocal) += cb;
        if (fVerbose)
            fprintf(g_pLog, "    segment %lu%s: process %.2f, everyone %.2f MB (%lx)\n", i, fAperture ? " (aperture)" : "", MB(cb),
                    MB(cbAll), st);
    }
    q = {D3DKMT_QUERYSTATISTICS_PROCESS, luid, hProcess};
    st = D3DKMTQueryStatistics(&q);
    D3DKMT_QUERYSTATISTICS_SYSTEM_MEMORY sm = {};
    if (st >= 0)
        sm = q.QueryResult.ProcessInformation.SystemMemory;
    fprintf(g_pLog, "  gpu: local %.2f  shared %.2f  kernel-allocated system memory %.2f MB\n", MB(cbLocal), MB(cbShared),
            MB(sm.BytesAllocated));
}

static void Gpu(HANDLE hProcess, bool fVerbose)
{
    // Windows 8 and later: works from session 0 too, which has no display DC.
    static const auto pfnEnum = (NTSTATUS(APIENTRY *)(D3DKMT_ENUMADAPTERS *))GetProcAddress(GetModuleHandleW(L"gdi32.dll"), "D3DKMTEnumAdapters");
    D3DKMT_ENUMADAPTERS adapters = {};
    if (pfnEnum && pfnEnum(&adapters) >= 0)
    {
        for (ULONG i = 0; i < adapters.NumAdapters; ++i)
        {
            fprintf(g_pLog, "  adapter %lu%s", i, fVerbose ? "\n" : "");
            GpuOf(hProcess, adapters.Adapters[i].AdapterLuid, fVerbose);
            D3DKMT_CLOSEADAPTER close = {adapters.Adapters[i].hAdapter};
            D3DKMTCloseAdapter(&close);
        }
        return;
    }
    D3DKMT_OPENADAPTERFROMHDC open = {GetDC(nullptr)};
    if (D3DKMTOpenAdapterFromHdc(&open) >= 0)
    {
        GpuOf(hProcess, open.AdapterLuid, fVerbose);
        D3DKMT_CLOSEADAPTER close = {open.hAdapter};
        D3DKMTCloseAdapter(&close);
    }
    ReleaseDC(nullptr, open.hDc);
}

int main(int argc, char **argv)
{
    if (argc < 2 || fopen_s(&g_pLog, argv[1], "w"))
        return 1;
    const char *pszName = "dwm.exe";
    double seconds = 0;
    int cSamples = 1;
    bool fVerbose = false;
    for (int a = 2; a < argc; ++a)
    {
        if (!strcmp(argv[a], "-v"))
            fVerbose = true;
        else if (!strcmp(argv[a], "-n") && a + 1 < argc)
            pszName = argv[++a];
        else if (!strcmp(argv[a], "-i") && a + 2 < argc)
        {
            seconds = atof(argv[a + 1]);
            cSamples = atoi(argv[a + 2]);
            a += 2;
        }
    }
    HANDLE hToken;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &hToken))
    {
        TOKEN_PRIVILEGES tp = {1};
        LookupPrivilegeValueW(nullptr, L"SeDebugPrivilege", &tp.Privileges[0].Luid);
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        AdjustTokenPrivileges(hToken, FALSE, &tp, 0, nullptr, nullptr);
        CloseHandle(hToken);
    }
    DWORD pid = FindProcess(pszName);
    HANDLE hProcess = pid ? OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid) : nullptr;
    if (!hProcess)
    {
        fprintf(g_pLog, "%s: pid %lu, error %lu\n", pszName, pid, GetLastError());
        return 1;
    }
    char szPath[MAX_PATH] = "";
    GetModuleFileNameExA(hProcess, nullptr, szPath, MAX_PATH);
    fprintf(g_pLog, "%s pid %lu\n", szPath, pid);
    for (int i = 0; i < cSamples; ++i)
    {
        if (i)
            Sleep((DWORD)(seconds * 1000));
        PROCESS_MEMORY_COUNTERS_EX pmc = {sizeof(pmc)};
        GetProcessMemoryInfo(hProcess, (PROCESS_MEMORY_COUNTERS *)&pmc, sizeof(pmc));
        DWORD cHandles = 0;
        GetProcessHandleCount(hProcess, &cHandles);
        fprintf(g_pLog, "private %.2f (peak %.2f)  working set %.2f  private working set %.2f MB  handles %lu  gdi %lu  user %lu\n",
                MB(pmc.PrivateUsage), MB(pmc.PeakPagefileUsage), MB(pmc.WorkingSetSize), MB(PrivateWorkingSet(hProcess)), cHandles,
                GetGuiResources(hProcess, GR_GDIOBJECTS), GetGuiResources(hProcess, GR_USEROBJECTS));
        Gpu(hProcess, fVerbose);
        if (fVerbose)
            AddressSpace(hProcess);
        fflush(g_pLog);
    }
    fprintf(g_pLog, "done\n");
    fclose(g_pLog);
    return 0;
}
