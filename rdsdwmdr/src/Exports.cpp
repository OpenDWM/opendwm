// The exports (docs/Globals.md §1). By name; 10240's dwmcore looks them up with GetProcAddress, ours too.

#include "RemotingIndirect.h"

#include "DWMIndirect.h"
#include "Globals.h"

// 0x180001D90 DwmIndirectCreate (#1)
HRESULT WINAPI DwmIndirectCreate(DWMIndirectCreateContext context, IDWMRemotingIndirect **ppIndirect)
{
    return DWMIndirect::Create(context, ppIndirect);
}

// 0x180001C00 DwmIndirectOutput (#2)
// The mode of the DXGI output named pszDevice, on whichever adapter has it (EnumerateOutputs).
// BUG FIX: the original answers S_OK when no adapter has the output, with *pMode untouched; here that is
// DXGI_ERROR_NOT_FOUND, so a caller can tell.
HRESULT WINAPI DwmIndirectOutput(PCWSTR pszDevice, DXGI_MODE_DESC *pMode)
{
    IDXGIFactory1 *pFactory = nullptr;
    HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&pFactory));
    if (FAILED(hr))
        return hr;

    // Ends with the output's adapter (S_OK), an adapter that fails GetDesc1, or none left (DXGI_ERROR_NOT_FOUND). An
    // adapter whose outputs fail otherwise is passed over, as in the original.
    IDXGIAdapter1 *pAdapter = nullptr;
    for (UINT i = 0; SUCCEEDED(hr = pFactory->EnumAdapters1(i, &pAdapter)); ++i)
    {
        DXGI_ADAPTER_DESC1 desc;
        hr = pAdapter->GetDesc1(&desc);
        bool fDone = FAILED(hr);
        if (!fDone)
        {
            hr = EnumerateOutputs(pAdapter, pszDevice, pMode);
            fDone = SUCCEEDED(hr);
        }
        pAdapter->Release();
        if (fDone)
            break;
    }
    pFactory->Release();
    return hr;
}

// 0x180001BE0 DwmIndirectSetDebugFlag (#3)
// Turns the debug rectangles on (never off: the registry value DwmDirectRenderingFlags, read by every new surface,
// does that).
void WINAPI DwmIndirectSetDebugFlag(DWORD dwFlag)
{
    if (dwFlag)
        g_uiDwmDirectRenderingFlags |= c_uiDebugRectangles;
}
