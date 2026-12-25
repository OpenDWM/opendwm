// In the guest: loads a dwm.exe as a module, points its WinSqmAddToStreamEx at a logger, and calls CWmiEdidInfo::RecordEdidInfo
// on the primary display, with the real EnumDisplayDevicesW and WMI. So the same real data goes through the original and ours.
//   edidprobe <dwm.exe> <hex rva of RecordEdidInfo> <log>
// The original's rva is 2EB8; for ours see dwm.map. An EXE loaded this way has no entry point run, which this function does not need.
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#pragma comment(lib, "user32.lib")

static FILE *s_pf;

struct Entry
{
    DWORD cbEntry;
    DWORD dwType;
    ULONG_PTR value;
};

static void WINAPI LogStream(void *hSession, DWORD dwId, DWORD c, const Entry *p, DWORD dwFlags)
{
    fprintf(s_pf, "WinSqmAddToStreamEx %p %u %u %u\n", hSession, dwId, c, dwFlags);
    for (DWORD i = 0; i < c; ++i)
    {
        if (p[i].dwType == 2)
            fprintf(s_pf, "  %u %u %ls\n", p[i].cbEntry, p[i].dwType, reinterpret_cast<const WCHAR *>(p[i].value));
        else
            fprintf(s_pf, "  %u %u %Iu\n", p[i].cbEntry, p[i].dwType, p[i].value);
    }
}

// The loader leaves the imports of an EXE unresolved. Delay imports need no help: the module's own helper does them.
static bool ResolveImports(BYTE *pBase)
{
    IMAGE_NT_HEADERS *pNt = reinterpret_cast<IMAGE_NT_HEADERS *>(pBase + reinterpret_cast<IMAGE_DOS_HEADER *>(pBase)->e_lfanew);
    const IMAGE_DATA_DIRECTORY &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (IMAGE_IMPORT_DESCRIPTOR *pImport = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(pBase + dir.VirtualAddress); pImport->Name; ++pImport)
    {
        const char *pszDll = reinterpret_cast<const char *>(pBase + pImport->Name);
        HMODULE hDll = LoadLibraryA(pszDll);
        if (!hDll)
        {
            fprintf(s_pf, "no %s: %u\n", pszDll, GetLastError());
            return false;
        }
        IMAGE_THUNK_DATA *pName = reinterpret_cast<IMAGE_THUNK_DATA *>(pBase + pImport->OriginalFirstThunk);
        IMAGE_THUNK_DATA *pSlot = reinterpret_cast<IMAGE_THUNK_DATA *>(pBase + pImport->FirstThunk);
        for (; pName->u1.AddressOfData; ++pName, ++pSlot)
        {
            const char *pszName = IMAGE_SNAP_BY_ORDINAL(pName->u1.Ordinal)
                                      ? reinterpret_cast<const char *>(IMAGE_ORDINAL(pName->u1.Ordinal))
                                      : reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(pBase + pName->u1.AddressOfData)->Name;
            FARPROC pfn = GetProcAddress(hDll, pszName);
            if (!pfn)
            {
                fprintf(s_pf, "no import in %s: %u\n", pszDll, GetLastError());
                return false;
            }
            DWORD dwOld;
            VirtualProtect(pSlot, sizeof(*pSlot), PAGE_READWRITE, &dwOld);
            pSlot->u1.Function = reinterpret_cast<ULONG_PTR>(pfn);
            VirtualProtect(pSlot, sizeof(*pSlot), dwOld, &dwOld);
        }
    }
    return true;
}

static BOOL WINAPI OtherMonitor(LPCWSTR pszDevice, DWORD i, DISPLAY_DEVICEW *p, DWORD dwFlags)
{
    BOOL f = EnumDisplayDevicesW(pszDevice, i, p, dwFlags);
    wcscpy_s(p->DeviceID, L"\\\\?\\DISPLAY#VMW0000#4&2b6b4fe2&0&UID0#{e6f07b5f-ee97-4a90-b076-33f57bf4eaa7}");
    return f;
}

static bool PatchImport(BYTE *pBase, const char *pszName, void *pfn)
{
    IMAGE_NT_HEADERS *pNt = reinterpret_cast<IMAGE_NT_HEADERS *>(pBase + reinterpret_cast<IMAGE_DOS_HEADER *>(pBase)->e_lfanew);
    const IMAGE_DATA_DIRECTORY &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (IMAGE_IMPORT_DESCRIPTOR *pImport = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(pBase + dir.VirtualAddress); pImport->Name; ++pImport)
    {
        IMAGE_THUNK_DATA *pName = reinterpret_cast<IMAGE_THUNK_DATA *>(pBase + pImport->OriginalFirstThunk);
        IMAGE_THUNK_DATA *pSlot = reinterpret_cast<IMAGE_THUNK_DATA *>(pBase + pImport->FirstThunk);
        for (; pName->u1.AddressOfData; ++pName, ++pSlot)
        {
            if (IMAGE_SNAP_BY_ORDINAL(pName->u1.Ordinal))
                continue;
            if (strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(pBase + pName->u1.AddressOfData)->Name, pszName) == 0)
            {
                DWORD dwOld;
                VirtualProtect(pSlot, sizeof(*pSlot), PAGE_READWRITE, &dwOld);
                pSlot->u1.Function = reinterpret_cast<ULONG_PTR>(pfn);
                VirtualProtect(pSlot, sizeof(*pSlot), dwOld, &dwOld);
                return true;
            }
        }
    }
    return false;
}

int wmain(int argc, WCHAR **argv)
{
    if (argc < 4 || _wfopen_s(&s_pf, argv[3], L"w"))
        return 2;

    HMODULE hModule = LoadLibraryExW(argv[1], nullptr, 0);
    if (!hModule)
    {
        fprintf(s_pf, "load failed: %u\n", GetLastError());
        fclose(s_pf);
        return 1;
    }
    if (!ResolveImports(reinterpret_cast<BYTE *>(hModule)))
    {
        fclose(s_pf);
        return 1;
    }
    if (!PatchImport(reinterpret_cast<BYTE *>(hModule), "WinSqmAddToStreamEx", reinterpret_cast<void *>(&LogStream)))
        fprintf(s_pf, "no import\n");

    DISPLAY_DEVICEW adapter = {sizeof(adapter)};
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &adapter, 0); ++i)
    {
        if (adapter.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE)
            break;
    }
    DISPLAY_DEVICEW monitor = {sizeof(monitor)};
    BOOL fMonitor = EnumDisplayDevicesW(adapter.DeviceName, 0, &monitor, EDD_GET_DEVICE_INTERFACE_NAME);
    fprintf(s_pf, "adapter %ls monitor %d state 0x%X id %ls\n", adapter.DeviceName, fMonitor, monitor.StateFlags, monitor.DeviceID);

    DEVMODEW mode = {};
    mode.dmSize = sizeof(mode);
    EnumDisplaySettingsW(adapter.DeviceName, ENUM_CURRENT_SETTINGS, &mode);

    typedef HRESULT (*PFNRECORD)(void *, WCHAR *, DWORD, DWORD, DWORD);
    PFNRECORD pfn = reinterpret_cast<PFNRECORD>(reinterpret_cast<BYTE *>(hModule) + wcstoul(argv[2], nullptr, 16));
    HRESULT hr = pfn(nullptr, adapter.DeviceName, mode.dmPelsWidth, mode.dmPelsHeight, mode.dmLogPixels);
    fprintf(s_pf, "-> 0x%08X\n", hr);

    // With a default monitor RecordEdidInfo never reaches WMI. With an id that has an EDID it does: the delay load, the real
    // query, and the expected failure for a monitor WMI does not know, which leaves no record.
    PatchImport(reinterpret_cast<BYTE *>(hModule), "EnumDisplayDevicesW", reinterpret_cast<void *>(&OtherMonitor));
    hr = pfn(nullptr, adapter.DeviceName, mode.dmPelsWidth, mode.dmPelsHeight, mode.dmLogPixels);
    fprintf(s_pf, "other monitor -> 0x%08X\n", hr);
    fclose(s_pf);
    return 0;
}
