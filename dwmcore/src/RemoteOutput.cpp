// rdsdwmdr.dll, loaded from dwmcore's folder (RemoteOutput.h).

#include "RemoteOutput.h"

#include "Startup.h"
#include "platform/Adapters.h"
#include "platform/Log.h"

#include <string.h>
#include <winternl.h>
#include <d3dkmthk.h>
#include <setupapi.h>

namespace
{
INIT_ONCE s_initOnce = INIT_ONCE_STATIC_INIT;
DWORD s_dwLoadError;
PFN_DwmIndirectCreate s_pfnCreate;
PFN_DwmIndirectOutput s_pfnOutput;
PFN_DwmIndirectCreate s_pfnCreateForTests;
PFN_DwmIndirectOutput s_pfnOutputForTests;

// rdsdwmdr.dll next to dwmcore.dll, loaded for the life of the process.
BOOL CALLBACK Load(PINIT_ONCE, PVOID, PVOID *)
{
    WCHAR szPath[MAX_PATH];
    DWORD cch = GetModuleFileNameW(g_DllInstance, szPath, ARRAYSIZE(szPath));
    WCHAR *pszName = cch && cch < ARRAYSIZE(szPath) ? wcsrchr(szPath, L'\\') : nullptr;
    static const WCHAR c_szName[] = L"rdsdwmdr.dll";
    if (!pszName || (pszName + 1 - szPath) + ARRAYSIZE(c_szName) > ARRAYSIZE(szPath))
    {
        s_dwLoadError = ERROR_BAD_PATHNAME;
        return TRUE;
    }
    memcpy(pszName + 1, c_szName, sizeof(c_szName));

    HMODULE hModule = LoadLibraryExW(szPath, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!hModule)
    {
        s_dwLoadError = GetLastError();
        return TRUE;
    }
    s_pfnCreate = reinterpret_cast<PFN_DwmIndirectCreate>(GetProcAddress(hModule, "DwmIndirectCreate"));
    s_pfnOutput = reinterpret_cast<PFN_DwmIndirectOutput>(GetProcAddress(hModule, "DwmIndirectOutput"));
    if (!s_pfnCreate || !s_pfnOutput)
        s_dwLoadError = ERROR_PROC_NOT_FOUND;
    return TRUE;
}

HRESULT LoadError()
{
    HRESULT hr = HRESULT_FROM_WIN32(s_dwLoadError);
    return FAILED(hr) ? hr : E_FAIL;
}
}

HRESULT RemoteOutput::GetOutputMode(PCWSTR pszDevice, DXGI_MODE_DESC *pMode)
{
    if (s_pfnOutputForTests)
        return s_pfnOutputForTests(pszDevice, pMode);
    InitOnceExecuteOnce(&s_initOnce, Load, nullptr, nullptr);
    return s_pfnOutput ? s_pfnOutput(pszDevice, pMode) : LoadError();
}

HRESULT RemoteOutput::CreateIndirect(const DWMIndirectCreateContext &context, IDWMRemotingIndirect **ppIndirect)
{
    *ppIndirect = nullptr;
    if (s_pfnCreateForTests)
        return s_pfnCreateForTests(context, ppIndirect);
    InitOnceExecuteOnce(&s_initOnce, Load, nullptr, nullptr);
    if (!s_pfnCreate)
    {
        if (context.hSection)
            CloseHandle(context.hSection);
        return LoadError();
    }
    return s_pfnCreate(context, ppIndirect);
}

namespace
{
// The adapter of the DXGI output named pszDevice (OpenRenderAdapter). OpenDWM's (10240 dwmcore: CSurfaceManager::
// EnsureAdapterHandles 0x180071810 hands the token thread every DXGI adapter's handle, from the adapters themselves
// rather than from display DCs). It is opened as Windows 7's and 10240's dxgi.dll enumerate theirs, which works in a
// remote session on both (../../docs/rdp-plan.md step 1): each present GUID_DISPLAY_DEVICE_ARRIVAL interface through
// D3DKMTOpenAdapterFromDeviceName, kept if its LUID is the one wanted. Windows 7 has no D3DKMTOpenAdapterFromLuid.
LONG OpenOutputAdapter(PCWSTR pszDevice, UINT *phAdapter, LUID *pLuid)
{
    const LONG c_statusNotFound = (LONG)0xC0000225;
    // GUID_DISPLAY_DEVICE_ARRIVAL (ntddvdeo.h).
    static const GUID c_guidDisplayDevice = {0x1CA05180, 0xA699, 0x450A, {0x9A, 0x0C, 0xDE, 0x4F, 0xBE, 0x3D, 0xDD, 0x89}};

    // The adapter with an output of that name (step 1: the console's adapter shows the remote display).
    bool fFound = false;
    LUID luid = {};
    IDXGIFactory *pFactory = nullptr;
    if (SUCCEEDED(CreateDXGIFactory(__uuidof(IDXGIFactory), reinterpret_cast<void **>(&pFactory))))
    {
        IDXGIAdapter *pAdapter = nullptr;
        for (UINT iAdapter = 0; !fFound && pFactory->EnumAdapters(iAdapter, &pAdapter) == S_OK; ++iAdapter)
        {
            IDXGIOutput *pOutput = nullptr;
            for (UINT iOutput = 0; !fFound && pAdapter->EnumOutputs(iOutput, &pOutput) == S_OK; ++iOutput)
            {
                DXGI_OUTPUT_DESC outputDesc;
                DXGI_ADAPTER_DESC adapterDesc;
                if (SUCCEEDED(pOutput->GetDesc(&outputDesc)) && wcscmp(outputDesc.DeviceName, pszDevice) == 0 &&
                    SUCCEEDED(pAdapter->GetDesc(&adapterDesc)))
                {
                    luid = adapterDesc.AdapterLuid;
                    fFound = true;
                }
                pOutput->Release();
            }
            pAdapter->Release();
        }
        pFactory->Release();
    }
    if (!fFound)
        return c_statusNotFound;

    HDEVINFO hDevices = SetupDiGetClassDevsW(&c_guidDisplayDevice, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (hDevices == INVALID_HANDLE_VALUE)
        return c_statusNotFound;
    LONG status = c_statusNotFound;
    SP_DEVICE_INTERFACE_DATA iface = {};
    iface.cbSize = sizeof(iface);
    for (DWORD i = 0; status == c_statusNotFound && SetupDiEnumDeviceInterfaces(hDevices, nullptr, &c_guidDisplayDevice, i, &iface);
         ++i)
    {
        // A display adapter's interface path is far shorter than this.
        union
        {
            SP_DEVICE_INTERFACE_DETAIL_DATA_W detail;
            BYTE rgb[sizeof(DWORD) + 512 * sizeof(WCHAR)];
        } path;
        path.detail.cbSize = sizeof(path.detail);
        if (!SetupDiGetDeviceInterfaceDetailW(hDevices, &iface, &path.detail, sizeof(path), nullptr, nullptr))
            continue;
        D3DKMT_OPENADAPTERFROMDEVICENAME open = {};
        open.pDeviceName = path.detail.DevicePath;
        if (D3DKMTOpenAdapterFromDeviceName(&open) < 0)
            continue;
        if (open.AdapterLuid.LowPart == luid.LowPart && open.AdapterLuid.HighPart == luid.HighPart)
        {
            *phAdapter = open.hAdapter;
            *pLuid = luid;
            status = 0;
        }
        else
        {
            D3DKMT_CLOSEADAPTER close = {};
            close.hAdapter = open.hAdapter;
            D3DKMTCloseAdapter(&close);
        }
    }
    SetupDiDestroyDeviceInfoList(hDevices);
    return status;
}
}

LONG RemoteOutput::OpenRenderAdapter(PCWSTR pszDevice, HDC hdc, UINT *phAdapter, LUID *pLuid)
{
    if (!hdc)
        return OpenOutputAdapter(pszDevice, phAdapter, pLuid);

    D3DKMT_OPENADAPTERFROMHDC open = {};
    open.hDc = hdc;
    NTSTATUS status = D3DKMTOpenAdapterFromHdc(&open);
    if (status < 0 || !Platform::IsIndirectDisplayAdapter(open.hAdapter))
    {
        *phAdapter = open.hAdapter;
        *pLuid = open.AdapterLuid;
        return status;
    }
    // PORT10: an indirect display's adapter renders nothing, and its present queue (guess) never signals.
    D3DKMT_CLOSEADAPTER close = {};
    close.hAdapter = open.hAdapter;
    D3DKMTCloseAdapter(&close);
    status = OpenOutputAdapter(pszDevice, phAdapter, pLuid);
    PlatformLog::Write(L"adapters: %s is indirect (adapter %08X:%08X): its output's adapter %08X:%08X, open 0x%08X",
                       pszDevice, (UINT)open.AdapterLuid.HighPart, (UINT)open.AdapterLuid.LowPart,
                       status >= 0 ? (UINT)pLuid->HighPart : 0, status >= 0 ? (UINT)pLuid->LowPart : 0, (UINT)status);
    return status;
}

void RemoteOutput::SetForTests(PFN_DwmIndirectCreate pfnCreate, PFN_DwmIndirectOutput pfnOutput)
{
    s_pfnCreateForTests = pfnCreate;
    s_pfnOutputForTests = pfnOutput;
}
