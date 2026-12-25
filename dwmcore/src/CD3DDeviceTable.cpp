// docs/CD3DDeviceTable.md

#include "CD3DDeviceTable.h"
#include "CDXGIAdapterLimited.h"
#include "CDXGIEnumeration.h"
#include "CDirect3DCaps.h"
#include "CCommonRegistryData.h"
#include "Instrumentation.h"

CD3DDeviceTable g_deviceTable;

// The D3D10 creation flags: SINGLETHREADED | PREVENT_INTERNAL_THREADING_OPTIMIZATIONS | ALLOW_NULL_FROM_MAP |
// PREVENT_ALTERING_LAYER_SETTINGS_FROM_REGISTRY (_notes answer 6-17).
static const UINT c_uCreateDeviceFlags = 0x99;

// The UMD version of the oldest NVIDIA driver trusted with 10.x (7.15.11.6369).
static const ULONGLONG c_ullMinNvidiaUmdVersion = 0x0007000F000B18E1;
static const UINT c_uVendorNvidia = 0x10DE;

// The WDDM version from which feature level 10 is used (KMT_DRIVERVERSION_WDDM_1_1).
static const int c_iWddm1_1 = 1105;

// 0x7FF4E10B2D4 CD3DDeviceTable::CD3DDeviceTable
// The singleton holds a reference to itself.
CD3DDeviceTable::CD3DDeviceTable()
{
    AddRef();
}

// 0x7FF4E154084 CD3DDeviceTable::~CD3DDeviceTable
// 0x7FF4E154044 CD3DDeviceTable::`scalar deleting destructor'
CD3DDeviceTable::~CD3DDeviceTable()
{
    DestroyResources();
}

// 0x7FF4E0F7B50 CD3DDeviceTable::GetD3DDeviceTable
CD3DDeviceTable *CD3DDeviceTable::GetD3DDeviceTable()
{
    return &g_deviceTable;
}

// 0x7FF4E0F8B80 CD3DDeviceTable::FindAdapter
BOOL CD3DDeviceTable::FindAdapter(const DXGI_ADAPTER_DESC &desc, UINT *pIndex)
{
    for (UINT i = 0; i < m_rgAdapterDescs.GetCount(); i++)
    {
        const LUID &luid = m_rgAdapterDescs[i].AdapterLuid;
        if (luid.LowPart == desc.AdapterLuid.LowPart && luid.HighPart == desc.AdapterLuid.HighPart)
        {
            *pIndex = i;
            return TRUE;
        }
    }
    return FALSE;
}

// 0x7FF4E0F8AD0 CD3DDeviceTable::GetDeviceCapsForAdapter
HRESULT CD3DDeviceTable::GetDeviceCapsForAdapter(CDXGIAdapterLimited *pAdapter, CDirect3DCaps *pCaps)
{
    UINT index = 0;
    DXGI_ADAPTER_DESC desc;
    memcpy(&desc, &pAdapter->GetDesc(), sizeof(desc));
    HRESULT hr;
    if (!FindAdapter(desc, &index))
    {
        hr = CreateAdapterDevicePair(pAdapter, &index);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 80);
            return hr;
        }
    }
    hr = pCaps->Initialize(pAdapter->GetLuid(), m_rgpDevices[index]);
    if (FAILED(hr))
        DoStackCapture(hr, 84);
    return hr;
}

// 0x7FF4E103FC0 CD3DDeviceTable::GetD3DDeviceForAdapter
HRESULT CD3DDeviceTable::GetD3DDeviceForAdapter(CDXGIAdapterLimited *pAdapter, ID3D10Device1 **ppDevice)
{
    HRESULT hr = S_OK;
    DXGI_ADAPTER_DESC desc;
    memcpy(&desc, &pAdapter->GetDesc(), sizeof(desc));
    UINT index = 0;
    if (!FindAdapter(desc, &index))
    {
        hr = CreateAdapterDevicePair(pAdapter, &index);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 117);
            return hr;
        }
    }
    m_rgpDevices[index]->AddRef();
    *ppDevice = m_rgpDevices[index];
    return hr;
}

// 0x7FF4E102DD8 CD3DDeviceTable::CreateAdapterDevicePair
HRESULT CD3DDeviceTable::CreateAdapterDevicePair(CDXGIAdapterLimited *pAdapter, UINT *pIndex)
{
    ID3D10Device1 *pDevice = nullptr;
    UINT line;
    HRESULT hr = CreateD3DDevice(pAdapter, pAdapter->GetAdapterNoRef(), &pDevice);
    if (FAILED(hr))
    {
        line = 154;
        goto Error;
    }

    hr = m_rgAdapterDescs.Add(pAdapter->GetDesc());
    if (FAILED(hr))
    {
        line = 156;
        goto Error;
    }
    hr = m_rgpAdapters.Add(pAdapter->GetAdapterNoRef());
    if (FAILED(hr))
    {
        line = 158;
        goto Error;
    }
    pAdapter->GetAdapterNoRef()->AddRef();
    hr = m_rgpDevices.Add(pDevice);
    if (FAILED(hr))
    {
        line = 161;
        goto Error;
    }
    pDevice = nullptr;
    *pIndex = m_rgAdapterDescs.GetCount() - 1;
    goto Cleanup;

Error:
    DoStackCapture(hr, line);
Cleanup:
    if (pDevice)
        pDevice->Release();
    return hr;
}

// 0x7FF4E102FB0 CD3DDeviceTable::CreateD3DDevice
// The best feature level the driver allows, from 10.1 down to 9.1; 10.x is not used on WDDM 1.0 (unless the registry
// forces it) or when Force10Level9 is set.
HRESULT CD3DDeviceTable::CreateD3DDevice(CDXGIAdapterLimited *pAdapter, IDXGIAdapter *pDXGIAdapter,
                                         ID3D10Device1 **ppDevice)
{
    static const D3D10_FEATURE_LEVEL1 c_rgLevels[] = {
        D3D10_FEATURE_LEVEL_10_1, D3D10_FEATURE_LEVEL_10_0, D3D10_FEATURE_LEVEL_9_3, D3D10_FEATURE_LEVEL_9_2,
        D3D10_FEATURE_LEVEL_9_1,
    };

    ID3D10Device1 *pDevice = nullptr;
    D3D10_FEATURE_LEVEL1 maxLevel;
    UINT line;
    HRESULT hr = CheckForBadDx10Drivers(pDXGIAdapter, &maxLevel);
    if (FAILED(hr))
    {
        line = 251;
        goto Error;
    }

    if (maxLevel >= D3D10_FEATURE_LEVEL_10_0)
    {
        if (CCommonRegistryData::Force10Level9())
            maxLevel = D3D10_FEATURE_LEVEL_9_3;
        else if ((int)pAdapter->GetDriverVersion() < c_iWddm1_1 && !CCommonRegistryData::Force10OnWDDM1_0())
            maxLevel = D3D10_FEATURE_LEVEL_9_3;
    }

    for (UINT i = 0; i < ARRAYSIZE(c_rgLevels); i++)
    {
        if (c_rgLevels[i] > maxLevel)
            continue;
        hr = D3D10CreateDevice1(pDXGIAdapter, D3D10_DRIVER_TYPE_HARDWARE, nullptr, c_uCreateDeviceFlags, c_rgLevels[i],
                                D3D10_1_SDK_VERSION, &pDevice);
        if (SUCCEEDED(hr))
            break;
        if (hr != E_NOINTERFACE && hr != DXGI_ERROR_UNSUPPORTED)
        {
            DoStackCapture(hr, 372);
            break;
        }
    }
    if (FAILED(hr))
    {
        hr = MILERR_NO_HARDWARE_DEVICE;
        line = 381;
        goto Error;
    }

    hr = pDevice->SetExceptionMode(0);
    if (FAILED(hr))
    {
        line = 388;
        goto Error;
    }
    *ppDevice = pDevice;
    pDevice = nullptr;
    goto Cleanup;

Error:
    DoStackCapture(hr, line);
Cleanup:
    if (pDevice)
        pDevice->Release();
    return hr;
}

// 0x7FF4E10304C CD3DDeviceTable::CheckForBadDx10Drivers
// 10.1 with a 10.1 driver; else 10.0 with a 10.0 driver, except that NVIDIA's 10.0 drivers newer than the minimum keep
// 10.1 (and older ones get 9.3); else 9.3.
HRESULT CD3DDeviceTable::CheckForBadDx10Drivers(IDXGIAdapter *pDXGIAdapter, D3D10_FEATURE_LEVEL1 *pMaxLevel)
{
    D3D10_FEATURE_LEVEL1 level = D3D10_FEATURE_LEVEL_10_1;
    DXGI_ADAPTER_DESC desc;
    LARGE_INTEGER umdVersion;

    HRESULT hr = pDXGIAdapter->GetDesc(&desc);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 426);
        return hr;
    }

    hr = pDXGIAdapter->CheckInterfaceSupport(__uuidof(ID3D10Device1), &umdVersion);
    if (FAILED(hr))
    {
        hr = pDXGIAdapter->CheckInterfaceSupport(__uuidof(ID3D10Device), &umdVersion);
        if (SUCCEEDED(hr))
        {
            if (desc.VendorId != c_uVendorNvidia)
                level = D3D10_FEATURE_LEVEL_10_0;
            else if ((ULONGLONG)umdVersion.QuadPart <= c_ullMinNvidiaUmdVersion)
                level = D3D10_FEATURE_LEVEL_9_3;
        }
        else if (hr == DXGI_ERROR_UNSUPPORTED)
        {
            hr = S_OK;
            level = D3D10_FEATURE_LEVEL_9_3;
        }
        else
        {
            DoStackCapture(hr, 495);
            return hr;
        }
    }
    *pMaxLevel = level;
    return hr;
}

// 0x7FF4E11961C CD3DDeviceTable::DestroyResources
// The adapter descriptions stay allocated; the counts are reset.
void CD3DDeviceTable::DestroyResources()
{
    for (UINT i = 0; i < m_rgpDevices.GetCount(); i++)
    {
        if (m_rgpDevices[i])
            m_rgpDevices[i]->Release();
    }
    for (UINT i = 0; i < m_rgpAdapters.GetCount(); i++)
    {
        if (m_rgpAdapters[i])
            m_rgpAdapters[i]->Release();
    }
    m_rgpDevices.SetCount(0);
    m_rgpAdapters.SetCount(0);
    m_rgAdapterDescs.SetCount(0);
}

// 0x7FF4E11B418 CD3DDeviceTable::RemoveDeviceFromTable
// Removes every entry of the device (the loop goes on after a removal, so the entry that moves into the removed
// slot is skipped, as in the original).
BOOL CD3DDeviceTable::RemoveDeviceFromTable(ID3D10Device *pDevice)
{
    BOOL fRemoved = FALSE;
    for (UINT i = 0; i < m_rgpDevices.GetCount(); i++)
    {
        if (m_rgpDevices[i] != pDevice)
            continue;
        if (m_rgpDevices[i])
            m_rgpDevices[i]->Release();
        if (m_rgpAdapters[i])
            m_rgpAdapters[i]->Release();
        m_rgAdapterDescs.RemoveAt(i);
        m_rgpDevices.RemoveAt(i);
        m_rgpAdapters.RemoveAt(i);
        fRemoved = TRUE;
    }
    return fRemoved;
}

// 0x7FF4E11B9A4 CD3DDeviceTable::SynchronizeValidAdapters
// Drops the devices of the adapters that are not in the enumeration (all of them without one).
void CD3DDeviceTable::SynchronizeValidAdapters(CDXGIEnumeration *pEnumeration)
{
    if (!pEnumeration)
    {
        DestroyResources();
        return;
    }

    UINT i = 0;
    while (i < m_rgAdapterDescs.GetCount())
    {
        const LUID &luid = m_rgAdapterDescs[i].AdapterLuid;
        bool fFound = false;
        for (UINT k = 0; k < pEnumeration->GetAdapterCount(); k++)
        {
            const LUID &luidAdapter = pEnumeration->GetAdapterNoRef(k)->GetLuid();
            if (luidAdapter.LowPart == luid.LowPart && luidAdapter.HighPart == luid.HighPart)
            {
                fFound = true;
                break;
            }
        }
        if (fFound)
            i++;
        else
            RemoveDeviceFromTable(m_rgpDevices[i]);
    }
}
