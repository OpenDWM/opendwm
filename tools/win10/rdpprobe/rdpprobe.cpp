// rdpprobe.exe [-o <file>] [draw|drawdm|drawic [seconds]] (docs/rdp-plan.md §7 step 1): what a remote session offers a DWM that
// composes it, on Windows 7 and Windows 10 alike.
//
// Reports the session (id, protocol, SM_REMOTESESSION, the OS build), every display device (name, string, flags,
// current mode), the display-config paths (adapter LUID, source and target, the source's GDI name), the kernel's
// adapters (D3DKMTEnumAdapters2, where the build has it: LUID, sources, adapter type bits, registry name, driver version,
// DX10 user-mode driver; an indirect display adapter such as RdpIdd has type bit 0x40), the DXGI adapters (LUID, flags)
// and their outputs, a D3D10.1 device made as dwmcore makes it (dwmcore's flags, 10.1 down to 9.1) on each adapter and
// on WARP, and, for each display device, its DC's caps and whether its driver supports escape 0x101C
// (rdsdwmdr's, QUERYESCSUPPORT only: nothing is sent to the driver). draw: paints four bars (red, green, blue, yellow)
// into the DC of the first display device attached to the desktop every 100 ms for the given seconds (default 10), so
// the RDP client shows whether a plain display DC reaches the session's display; drawdm and drawic do the same through a
// DC created with the device's current DEVMODE, or through CreateICW (other colours, lower down). Exit 0.
// Standalone tool (static CRT); runs on Windows 7 SP1 and later.
//
// Build (from the repo root, in a VS x64 prompt):
//   cl /nologo /O2 /MT /EHsc /D_WIN32_WINNT=0x0601 tools\win10\rdpprobe\rdpprobe.cpp /Fe:build\rdpprobe\rdpprobe.exe
//      /Fo:build\rdpprobe\ d3d10_1.lib dxgi.lib user32.lib gdi32.lib wtsapi32.lib

#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <wtsapi32.h>
#include <dxgi.h>
#include <d3d10_1.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *s_out = stdout;

static void Out(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    vfprintf(s_out, fmt, args);
    va_end(args);
    fflush(s_out);
}

static DWORD OsBuild()
{
    typedef LONG(WINAPI * PFN_RtlGetVersion)(OSVERSIONINFOW *);
    OSVERSIONINFOW info = {sizeof(info)};
    PFN_RtlGetVersion pfn = (PFN_RtlGetVersion)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (pfn && pfn(&info) == 0)
        return info.dwBuildNumber;
    return 0;
}

static void ReportSession()
{
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    USHORT protocol = 0xFFFF;
    LPWSTR pBuffer = nullptr;
    DWORD cb = 0;
    if (WTSQuerySessionInformationW(WTS_CURRENT_SERVER_HANDLE, WTS_CURRENT_SESSION, WTSClientProtocolType, &pBuffer, &cb))
    {
        if (cb >= sizeof(USHORT))
            protocol = *(USHORT *)pBuffer;
        WTSFreeMemory(pBuffer);
    }
    Out("session %lu, protocol %u, SM_REMOTESESSION %d, build %lu\n", session, protocol,
        GetSystemMetrics(SM_REMOTESESSION), OsBuild());
}

static void ReportDisplayDevices()
{
    Out("\n[display devices]\n");
    for (DWORD i = 0;; ++i)
    {
        DISPLAY_DEVICEW dd = {sizeof(dd)};
        if (!EnumDisplayDevicesW(nullptr, i, &dd, 0))
            break;
        // Flag 2 (undocumented, as dwmcore's CDisplaySet asks) adds 0x800000 for a WDDM device.
        DISPLAY_DEVICEW dd2 = {sizeof(dd2)};
        DWORD flags2 = EnumDisplayDevicesW(nullptr, i, &dd2, 2) ? dd2.StateFlags : 0;
        Out("%lu: %ls \"%ls\" flags 0x%08lX (with 2: 0x%08lX) id \"%ls\"\n", i, dd.DeviceName, dd.DeviceString,
            dd.StateFlags, flags2, dd.DeviceID);
        DEVMODEW dm = {};
        dm.dmSize = sizeof(dm);
        if (EnumDisplaySettingsW(dd.DeviceName, ENUM_CURRENT_SETTINGS, &dm))
            Out("   mode %lux%lu, %lu bpp, %lu Hz, at (%ld, %ld)\n", dm.dmPelsWidth, dm.dmPelsHeight, dm.dmBitsPerPel,
                dm.dmDisplayFrequency, dm.dmPosition.x, dm.dmPosition.y);
        for (DWORD j = 0;; ++j)
        {
            DISPLAY_DEVICEW mon = {sizeof(mon)};
            if (!EnumDisplayDevicesW(dd.DeviceName, j, &mon, 0))
                break;
            Out("   monitor %lu: %ls \"%ls\" flags 0x%08lX\n", j, mon.DeviceName, mon.DeviceString, mon.StateFlags);
        }
    }
}

static void ReportDisplayConfig()
{
    Out("\n[display config, active paths]\n");
    UINT32 cPaths = 0, cModes = 0;
    LONG err = GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &cPaths, &cModes);
    if (err != ERROR_SUCCESS)
    {
        Out("GetDisplayConfigBufferSizes: error %ld\n", err);
        return;
    }
    // A remote session has none (QueryDisplayConfig would answer a zero count with error 87).
    if (cPaths == 0)
    {
        UINT32 cAll = 0, cAllModes = 0;
        LONG errAll = GetDisplayConfigBufferSizes(QDC_ALL_PATHS, &cAll, &cAllModes);
        Out("no active paths (all paths: %u, error %ld)\n", cAll, errAll);
        return;
    }
    DISPLAYCONFIG_PATH_INFO *pPaths = (DISPLAYCONFIG_PATH_INFO *)calloc(cPaths ? cPaths : 1, sizeof(*pPaths));
    DISPLAYCONFIG_MODE_INFO *pModes = (DISPLAYCONFIG_MODE_INFO *)calloc(cModes ? cModes : 1, sizeof(*pModes));
    err = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &cPaths, pPaths, &cModes, pModes, nullptr);
    if (err != ERROR_SUCCESS)
        Out("QueryDisplayConfig: error %ld\n", err);
    else
    {
        Out("%u paths, %u modes\n", cPaths, cModes);
        for (UINT32 i = 0; i < cPaths; ++i)
        {
            const DISPLAYCONFIG_PATH_INFO &p = pPaths[i];
            DISPLAYCONFIG_SOURCE_DEVICE_NAME name = {};
            name.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
            name.header.size = sizeof(name);
            name.header.adapterId = p.sourceInfo.adapterId;
            name.header.id = p.sourceInfo.id;
            LONG errName = DisplayConfigGetDeviceInfo(&name.header);
            Out("%u: source adapter %08lX:%08lX id %u (%ls), target adapter %08lX:%08lX id %u, tech %d, flags 0x%X\n",
                i, p.sourceInfo.adapterId.HighPart, p.sourceInfo.adapterId.LowPart, p.sourceInfo.id,
                errName == ERROR_SUCCESS ? name.viewGdiDeviceName : L"?", p.targetInfo.adapterId.HighPart,
                p.targetInfo.adapterId.LowPart, p.targetInfo.id, (int)p.targetInfo.outputTechnology, p.flags);
        }
    }
    free(pPaths);
    free(pModes);
}

// The kernel's adapters. Declared here, as d3dkmthk.h's, so the tool needs no WDK header and still starts on Windows 7
// (D3DKMTEnumAdapters2 is Windows 8's).
namespace Kmt
{
struct AdapterInfo
{
    UINT hAdapter;
    LUID AdapterLuid;
    ULONG NumOfSources;
    BOOL bPrecisePresentRegionsPreferred;
};
struct EnumAdapters2
{
    ULONG NumAdapters;
    AdapterInfo *pAdapters;
};
struct QueryAdapterInfo
{
    UINT hAdapter;
    UINT Type;
    void *pPrivateDriverData;
    UINT PrivateDriverDataSize;
};
struct RegistryInfo
{
    WCHAR AdapterString[MAX_PATH];
    WCHAR BiosString[MAX_PATH];
    WCHAR DacType[MAX_PATH];
    WCHAR ChipType[MAX_PATH];
};
struct UmdFileNameInfo
{
    UINT Version;                       // KMTUMDVERSION: 1 is DX10
    WCHAR UmdFileName[MAX_PATH];
};
const UINT c_typeUmdDriverName = 1;     // KMTQAITYPE_UMDRIVERNAME
const UINT c_typeRegistryInfo = 8;      // KMTQAITYPE_ADAPTERREGISTRYINFO
const UINT c_typeDriverVersion = 13;    // KMTQAITYPE_DRIVERVERSION
const UINT c_typeAdapterType = 15;      // KMTQAITYPE_ADAPTERTYPE: bit 0 render, 1 display, 2 software, 6 indirect display
typedef LONG(APIENTRY *PFN_EnumAdapters2)(EnumAdapters2 *);
typedef LONG(APIENTRY *PFN_QueryAdapterInfo)(const QueryAdapterInfo *);
typedef LONG(APIENTRY *PFN_CloseAdapter)(const UINT *);
}

static void ReportKmtAdapters()
{
    Out("\n[kernel adapters]\n");
    HMODULE hGdi = GetModuleHandleW(L"gdi32.dll");
    Kmt::PFN_EnumAdapters2 pfnEnum = (Kmt::PFN_EnumAdapters2)GetProcAddress(hGdi, "D3DKMTEnumAdapters2");
    Kmt::PFN_QueryAdapterInfo pfnQuery = (Kmt::PFN_QueryAdapterInfo)GetProcAddress(hGdi, "D3DKMTQueryAdapterInfo");
    Kmt::PFN_CloseAdapter pfnClose = (Kmt::PFN_CloseAdapter)GetProcAddress(hGdi, "D3DKMTCloseAdapter");
    if (!pfnEnum || !pfnQuery || !pfnClose)
    {
        Out("D3DKMTEnumAdapters2: not on this build\n");
        return;
    }
    Kmt::EnumAdapters2 en = {};
    LONG status = pfnEnum(&en);
    if (status < 0)
    {
        Out("D3DKMTEnumAdapters2 (count): 0x%08lX\n", status);
        return;
    }
    en.pAdapters = (Kmt::AdapterInfo *)calloc(en.NumAdapters ? en.NumAdapters : 1, sizeof(Kmt::AdapterInfo));
    status = pfnEnum(&en);
    if (status < 0)
        Out("D3DKMTEnumAdapters2: 0x%08lX\n", status);
    for (ULONG i = 0; status >= 0 && i < en.NumAdapters; ++i)
    {
        const Kmt::AdapterInfo &a = en.pAdapters[i];
        UINT type = 0;
        Kmt::QueryAdapterInfo q = {a.hAdapter, Kmt::c_typeAdapterType, &type, sizeof(type)};
        LONG stType = pfnQuery(&q);
        Kmt::RegistryInfo *pReg = (Kmt::RegistryInfo *)calloc(1, sizeof(Kmt::RegistryInfo));
        q.Type = Kmt::c_typeRegistryInfo;
        q.pPrivateDriverData = pReg;
        q.PrivateDriverDataSize = sizeof(*pReg);
        LONG stReg = pfnQuery(&q);
        Out("%lu: LUID %08lX:%08lX, %lu sources, type 0x%X (0x%08lX), \"%ls\" (0x%08lX)\n", i, a.AdapterLuid.HighPart,
            a.AdapterLuid.LowPart, a.NumOfSources, type, stType, stReg >= 0 ? pReg->AdapterString : L"?", stReg);
        free(pReg);
        // What dwmcore's CDisplaySet::EnumerateDevices asks a display's adapter (docs/rdp-plan.md Q6).
        UINT driverVersion = 0;
        q.Type = Kmt::c_typeDriverVersion;
        q.pPrivateDriverData = &driverVersion;
        q.PrivateDriverDataSize = sizeof(driverVersion);
        LONG stVersion = pfnQuery(&q);
        Kmt::UmdFileNameInfo *pUmd = (Kmt::UmdFileNameInfo *)calloc(1, sizeof(Kmt::UmdFileNameInfo));
        pUmd->Version = 1;
        q.Type = Kmt::c_typeUmdDriverName;
        q.pPrivateDriverData = pUmd;
        q.PrivateDriverDataSize = sizeof(*pUmd);
        LONG stUmd = pfnQuery(&q);
        Out("   driver version %u (0x%08lX), DX10 user-mode driver \"%ls\" (0x%08lX)\n", driverVersion, stVersion,
            stUmd >= 0 ? pUmd->UmdFileName : L"?", stUmd);
        free(pUmd);
        pfnClose(&a.hAdapter);
    }
    free(en.pAdapters);
}

// dwmcore's way (CD3DDeviceTable::CreateD3DDevice): its flags, the best level from 10.1 down to 9.1.
static void TryDevice(IDXGIAdapter *pAdapter, D3D10_DRIVER_TYPE type)
{
    static const D3D10_FEATURE_LEVEL1 c_rgLevels[] = {D3D10_FEATURE_LEVEL_10_1, D3D10_FEATURE_LEVEL_10_0,
                                                      D3D10_FEATURE_LEVEL_9_3, D3D10_FEATURE_LEVEL_9_2,
                                                      D3D10_FEATURE_LEVEL_9_1};
    static const char *const c_rgNames[] = {"10.1", "10.0", "9.3", "9.2", "9.1"};
    HRESULT hr = E_FAIL;
    for (int i = 0; i < ARRAYSIZE(c_rgLevels); ++i)
    {
        ID3D10Device1 *pDevice = nullptr;
        hr = D3D10CreateDevice1(pAdapter, type, nullptr, 0x99, c_rgLevels[i], D3D10_1_SDK_VERSION, &pDevice);
        if (SUCCEEDED(hr))
        {
            Out("   D3D10.1 device: level %s\n", c_rgNames[i]);
            pDevice->Release();
            return;
        }
    }
    Out("   D3D10.1 device: failed, 0x%08lX (last level tried)\n", hr);
}

static void ReportDxgi()
{
    Out("\n[DXGI]\n");
    IDXGIFactory1 *pFactory = nullptr;
    HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void **)&pFactory);
    if (FAILED(hr))
    {
        Out("CreateDXGIFactory1: 0x%08lX\n", hr);
        return;
    }
    for (UINT i = 0;; ++i)
    {
        IDXGIAdapter1 *pAdapter = nullptr;
        if (pFactory->EnumAdapters1(i, &pAdapter) != S_OK)
            break;
        DXGI_ADAPTER_DESC1 desc = {};
        pAdapter->GetDesc1(&desc);
        Out("adapter %u: \"%ls\" LUID %08lX:%08lX vendor 0x%04X device 0x%04X flags 0x%X\n", i, desc.Description,
            desc.AdapterLuid.HighPart, desc.AdapterLuid.LowPart, desc.VendorId, desc.DeviceId, desc.Flags);
        for (UINT j = 0;; ++j)
        {
            IDXGIOutput *pOutput = nullptr;
            if (pAdapter->EnumOutputs(j, &pOutput) != S_OK)
                break;
            DXGI_OUTPUT_DESC od = {};
            pOutput->GetDesc(&od);
            UINT cModes = 0;
            HRESULT hrModes = pOutput->GetDisplayModeList(DXGI_FORMAT_B8G8R8A8_UNORM, 0, &cModes, nullptr);
            Out("   output %u: %ls (%ld, %ld)-(%ld, %ld) attached %d, BGRA modes %u (0x%08lX)\n", j, od.DeviceName,
                od.DesktopCoordinates.left, od.DesktopCoordinates.top, od.DesktopCoordinates.right,
                od.DesktopCoordinates.bottom, od.AttachedToDesktop, cModes, hrModes);
            pOutput->Release();
        }
        TryDevice(pAdapter, D3D10_DRIVER_TYPE_HARDWARE);
        pAdapter->Release();
    }
    pFactory->Release();
    Out("WARP:\n");
    TryDevice(nullptr, D3D10_DRIVER_TYPE_WARP);
}

static void ReportDeviceDc(const wchar_t *pszDriver, const wchar_t *pszDevice)
{
    HDC hdc = CreateDCW(pszDriver, pszDevice, nullptr, nullptr);
    if (!hdc)
    {
        Out("%ls: CreateDCW failed, %lu\n", pszDevice ? pszDevice : pszDriver, GetLastError());
        return;
    }
    DWORD code = 0x101C;
    int support = ExtEscape(hdc, QUERYESCSUPPORT, sizeof(code), (LPCSTR)&code, 0, nullptr);
    Out("%ls: technology %d, %dx%d, %d bpp, escape 0x101C %d\n", pszDevice ? pszDevice : pszDriver,
        GetDeviceCaps(hdc, TECHNOLOGY), GetDeviceCaps(hdc, HORZRES), GetDeviceCaps(hdc, VERTRES),
        GetDeviceCaps(hdc, BITSPIXEL), support);
    DeleteDC(hdc);
}

static void ReportDcs()
{
    Out("\n[display DCs]\n");
    ReportDeviceDc(L"DISPLAY", nullptr);
    for (DWORD i = 0;; ++i)
    {
        DISPLAY_DEVICEW dd = {sizeof(dd)};
        if (!EnumDisplayDevicesW(nullptr, i, &dd, 0))
            break;
        if (dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)
            ReportDeviceDc(dd.DeviceName, dd.DeviceName);
    }
}

// How the DC is made. On Windows 7, a display DC (gdi32 passes bDisplay for any \\.\DISPLAY name, iType direct) is the
// desktop window's (win32k hdcOpenDCW -> UserGetMonitorDC), which the DWM redirects; with a DEVMODE, or for another
// iType, win32k makes a DC on the device itself (DrvCreateMDEV or DrvGetHDEV, then GreCreateDisplayDC(hdev, 0, 0)) (docs/
// rdp-plan.md step 6). The other two draw magenta, cyan, white and orange bars from (100, 400).
enum DrawDc
{
    DrawPlain,      // CreateDCW(device, device, NULL, NULL)
    DrawDevmode,    // CreateDCW(device, device, NULL, current DEVMODE)
    DrawIc,         // CreateICW(device, device, NULL, NULL)
};

static void Draw(int seconds, DrawDc how)
{
    const bool fDevmode = how == DrawDevmode;
    DISPLAY_DEVICEW dd = {sizeof(dd)};
    DWORD i = 0;
    while (EnumDisplayDevicesW(nullptr, i, &dd, 0) && !(dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP))
    {
        ++i;
        dd.cb = sizeof(dd);
    }
    if (!(dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP))
    {
        Out("\ndraw: no display device attached to the desktop\n");
        return;
    }
    DEVMODEW dm = {};
    dm.dmSize = sizeof(dm);
    if (fDevmode && !EnumDisplaySettingsW(dd.DeviceName, ENUM_CURRENT_SETTINGS, &dm))
    {
        Out("\ndraw: EnumDisplaySettingsW(%ls) failed, %lu\n", dd.DeviceName, GetLastError());
        return;
    }
    static const char *const c_rgHow[] = {"CreateDCW", "CreateDCW with its current DEVMODE", "CreateICW"};
    HDC hdc = how == DrawIc ? CreateICW(dd.DeviceName, dd.DeviceName, nullptr, nullptr)
                            : CreateDCW(dd.DeviceName, dd.DeviceName, nullptr, fDevmode ? &dm : nullptr);
    if (!hdc)
    {
        Out("\ndraw: %s(%ls) failed, %lu\n", c_rgHow[how], dd.DeviceName, GetLastError());
        return;
    }
    static const COLORREF c_rgPlain[4] = {RGB(255, 0, 0), RGB(0, 255, 0), RGB(0, 0, 255), RGB(255, 255, 0)};
    static const COLORREF c_rgOther[4] = {RGB(255, 0, 255), RGB(0, 255, 255), RGB(255, 255, 255), RGB(255, 128, 0)};
    const COLORREF *c_rgColors = how == DrawPlain ? c_rgPlain : c_rgOther;
    const int y = how == DrawPlain ? 100 : 400;
    Out("\ndraw: %ls (\"%ls\") through %s for %d s: %s bars 80x240 from (100, %d)\n", dd.DeviceName, dd.DeviceString,
        c_rgHow[how], seconds, how == DrawPlain ? "red, green, blue, yellow" : "magenta, cyan, white, orange", y);
    int failed = 0, frames = 0;
    for (DWORD start = GetTickCount(); GetTickCount() - start < (DWORD)seconds * 1000; Sleep(100))
    {
        for (int b = 0; b < 4; ++b)
        {
            HBRUSH hbr = CreateSolidBrush(c_rgColors[b]);
            RECT rc = {100 + b * 80, y, 180 + b * 80, y + 240};
            if (!FillRect(hdc, &rc, hbr))
                ++failed;
            DeleteObject(hbr);
        }
        GdiFlush();
        ++frames;
    }
    Out("draw: %d frames, %d failed fills\n", frames, failed);
    DeleteDC(hdc);
}

int main(int argc, char **argv)
{
    int drawSeconds = 0;
    DrawDc how = DrawPlain;
    for (int i = 1; i < argc; ++i)
    {
        if (!strcmp(argv[i], "-o") && i + 1 < argc)
        {
            FILE *f = fopen(argv[++i], "w");
            if (f)
                s_out = f;
        }
        else if (!strcmp(argv[i], "draw") || !strcmp(argv[i], "drawdm") || !strcmp(argv[i], "drawic"))
        {
            how = !strcmp(argv[i], "drawdm") ? DrawDevmode : !strcmp(argv[i], "drawic") ? DrawIc : DrawPlain;
            drawSeconds = 10;
            if (i + 1 < argc && atoi(argv[i + 1]) > 0)
                drawSeconds = atoi(argv[++i]);
        }
    }
    ReportSession();
    ReportDisplayDevices();
    ReportDisplayConfig();
    ReportKmtAdapters();
    ReportDxgi();
    ReportDcs();
    if (drawSeconds)
        Draw(drawSeconds, how);
    if (s_out != stdout)
        fclose(s_out);
    return 0;
}
