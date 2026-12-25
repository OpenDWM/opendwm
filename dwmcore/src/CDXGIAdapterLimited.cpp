// docs/CDXGIAdapterLimited.md

#include "CDXGIAdapterLimited.h"
#include "Instrumentation.h"
#include "platform/Adapters.h"
#include <winternl.h>
#include <d3dkmthk.h>

// The display device state that marks a device with a WDDM kernel driver (guess: not in the SDK headers).
static const DWORD c_dwDisplayDeviceWddm = 0x00800000;

// 0x7FF4E10294C CDXGIAdapterLimited::CDXGIAdapterLimited
CDXGIAdapterLimited::CDXGIAdapterLimited(UINT index, IDXGIAdapter *pAdapter)
    : m_index(index), m_pAdapter(pAdapter), m_uDriverVersion(0)
{
    pAdapter->AddRef();
}

// 0x7FF4E11A260 CDXGIAdapterLimited::~CDXGIAdapterLimited
// 0x7FF4E11A220 CDXGIAdapterLimited::`scalar deleting destructor'
CDXGIAdapterLimited::~CDXGIAdapterLimited()
{
    if (m_pAdapter)
        m_pAdapter->Release();
    for (UINT i = 0; i < m_rgpOutputs.GetCount(); i++)
    {
        if (m_rgpOutputs[i])
            m_rgpOutputs[i]->Release();
    }
}

// 0x7FF4E102A54 CDXGIAdapterLimited::Create
HRESULT CDXGIAdapterLimited::Create(IDXGIAdapter *pAdapter, UINT index, CDXGIAdapterLimited **ppAdapter)
{
    HRESULT hr;
    CDXGIAdapterLimited *pLimited = HeapNew<CDXGIAdapterLimited>(index, pAdapter);
    if (!pLimited)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 80);
        return hr;
    }

    pLimited->AddRef();
    hr = pLimited->Initialize();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 84);
    }
    else
    {
        *ppAdapter = pLimited;
        pLimited->AddRef();
    }
    pLimited->Release();
    return hr;
}

// 0x7FF4E102AE8 CDXGIAdapterLimited::Initialize
// The adapter and output descriptions, then the WDDM version of the driver behind the first output (through the
// kernel thunks, opened by the output's GDI device name); PORT10: of an adapter without outputs, or whose first output
// is an indirect display, from the platform layer.
HRESULT CDXGIAdapterLimited::Initialize()
{
    IDXGIOutput *pOutput = nullptr;
    UINT cOutputs = 0;
    UINT line;
    D3DKMT_OPENADAPTERFROMGDIDISPLAYNAME openAdapter = {};
    D3DKMT_QUERYADAPTERINFO queryInfo = {};
    D3DKMT_CLOSEADAPTER closeAdapter = {};
    UINT uDriverVersion = 0;
    DISPLAY_DEVICEW displayDevice;
    memset(displayDevice.DeviceName, 0, sizeof(displayDevice) - sizeof(displayDevice.cb));
    displayDevice.cb = sizeof(displayDevice);

    HRESULT hr = m_pAdapter->GetDesc(&m_desc);
    if (FAILED(hr))
    {
        line = 119;
        goto Error;
    }

    hr = m_pAdapter->EnumOutputs(0, &pOutput);
    while (SUCCEEDED(hr))
    {
        DXGI_OUTPUT_DESC *pDesc = nullptr;
        hr = m_rgpOutputs.Add(pOutput);
        if (FAILED(hr))
        {
            line = 127;
            goto Error;
        }
        pOutput = nullptr;

        hr = m_rgOutputDescs.AddMultiple(1, &pDesc);
        if (FAILED(hr))
        {
            line = 130;
            goto Error;
        }
        hr = m_rgpOutputs[cOutputs]->GetDesc(pDesc);
        if (FAILED(hr))
        {
            line = 132;
            goto Error;
        }

        cOutputs++;
        hr = m_pAdapter->EnumOutputs(cOutputs, &pOutput);
    }
    if (hr == DXGI_ERROR_NOT_FOUND)
        hr = S_OK;
    if (FAILED(hr))
    {
        line = 142;
        goto Error;
    }

    if (cOutputs)
    {
        memcpy(displayDevice.DeviceName, m_rgOutputDescs[0].DeviceName, sizeof(displayDevice.DeviceName));
        SetLastError(0);
        if (!EnumDisplayDevicesW(nullptr, 0, &displayDevice, 2))
        {
            hr = HrFromLastError();
            line = 153;
            goto Error;
        }

        if (!(displayDevice.StateFlags & c_dwDisplayDeviceWddm))
        {
            m_uDriverVersion = 0;
            goto Cleanup;
        }

        memcpy(openAdapter.DeviceName, m_rgOutputDescs[0].DeviceName, sizeof(openAdapter.DeviceName));
        NTSTATUS status = D3DKMTOpenAdapterFromGdiDisplayName(&openAdapter);
        if (!NT_SUCCESS(status))
        {
            hr = status | 0x10000000;
            line = 161;
            goto Error;
        }

        // PORT10: an indirect display is an output of the adapter that renders it, while its name opens the indirect
        // display adapter (../../docs/rdp-plan.md §8.3: the WDDM remote display's output is VMware's, its name opens
        // RdpIdd's, and dwmcore failed to start). The adapter is this one, its driver version this adapter's. Never on
        // Windows 7.
        if (Platform::IsIndirectDisplayAdapter(openAdapter.hAdapter))
        {
            m_uDriverVersion = Platform::GetAdapterDriverVersion(m_desc.AdapterLuid);
            goto Cleanup;
        }

        queryInfo.hAdapter = openAdapter.hAdapter;
        queryInfo.Type = KMTQAITYPE_DRIVERVERSION;
        queryInfo.pPrivateDriverData = &uDriverVersion;
        queryInfo.PrivateDriverDataSize = sizeof(uDriverVersion);
        status = D3DKMTQueryAdapterInfo(&queryInfo);
        if (!NT_SUCCESS(status))
        {
            hr = status | 0x10000000;
            line = 168;
            goto Error;
        }

        m_uDriverVersion = uDriverVersion;
        if (m_desc.AdapterLuid.LowPart != openAdapter.AdapterLuid.LowPart ||
            m_desc.AdapterLuid.HighPart != openAdapter.AdapterLuid.HighPart)
        {
            hr = MILERR_DISPLAYSTATEINVALID;
        }
    }
    else
    {
        // PORT10: Windows 7 leaves an adapter without outputs at 0, which holds its device at feature level 9.3
        // (CD3DDeviceTable::CreateD3DDevice), whose textures stop at 4096: a WARP client's wider buffers, on the Basic
        // Render Driver, would not open (../../docs/dcomp-plan.md §10). 0 on Windows 7 still.
        m_uDriverVersion = Platform::GetAdapterDriverVersion(m_desc.AdapterLuid);
    }
    goto Cleanup;

Error:
    DoStackCapture(hr, line);
Cleanup:
    if (openAdapter.hAdapter)
    {
        closeAdapter.hAdapter = openAdapter.hAdapter;
        D3DKMTCloseAdapter(&closeAdapter);
    }
    if (pOutput)
        pOutput->Release();
    return hr;
}
