// docs/CD3DDeviceManager.md

#include "CD3DDeviceManager.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DDeviceTable.h"
#include "CD3DRegistryDatabase.h"
#include "CDXGIEnumeration.h"
#include "CDisplayManager.h"
#include "Instrumentation.h"

CD3DDeviceManager g_D3DDeviceManager;

// The layout (the globals 0x7FF4E189408..0x7FF4E189468 are its fields).
struct CD3DDeviceManagerLayout
{
    static_assert(offsetof(CD3DDeviceManager, m_cs) == 0x08, "CD3DDeviceManager layout");
    static_assert(offsetof(CD3DDeviceManager, m_cCallers) == 0x38, "CD3DDeviceManager layout");
    static_assert(offsetof(CD3DDeviceManager, m_fD3DReferencesInitialized) == 0x3C, "CD3DDeviceManager layout");
    static_assert(offsetof(CD3DDeviceManager, m_pEnumeration) == 0x40, "CD3DDeviceManager layout");
    static_assert(offsetof(CD3DDeviceManager, m_rgDevices) == 0x48, "CD3DDeviceManager layout");
    static_assert(offsetof(CD3DDeviceManager, m_cUsableDevices) == 0x68, "CD3DDeviceManager layout");
    static_assert(sizeof(CD3DDeviceManager::DeviceRecord) == 40, "CD3DDeviceManager layout");
    static_assert(offsetof(CD3DDeviceManager::DeviceRecord, guidKey) == 0x14, "CD3DDeviceManager layout");
};

// 0x7FF4E10B3F0 CD3DDeviceManager::CD3DDeviceManager
CD3DDeviceManager::CD3DDeviceManager() : m_cCallers(0), m_fD3DReferencesInitialized(false), m_pEnumeration(nullptr),
                                         m_cUsableDevices(0)
{
    m_cs.m_fInitialized = false;
}

// 0x7FF4E15544C CD3DDeviceManager::~CD3DDeviceManager
CD3DDeviceManager::~CD3DDeviceManager()
{
    if (m_fD3DReferencesInitialized && m_pEnumeration)
        m_pEnumeration->Release();
    m_cs.DeInit();
}

// 0x7FF4E107484 CD3DDeviceManager::Create
HRESULT CD3DDeviceManager::Create()
{
    HRESULT hr = g_D3DDeviceManager.Init();
    if (FAILED(hr))
        DoStackCapture(hr, 65);
    return hr;
}

// 0x7FF4E1074B0 CD3DDeviceManager::Init
HRESULT CD3DDeviceManager::Init()
{
    if (m_fD3DReferencesInitialized)
    {
        DoStackCapture(E_UNEXPECTED, 213);
        return E_UNEXPECTED;
    }
    if (m_cs.IsInitialized())
    {
        DoStackCapture(E_UNEXPECTED, 218);
        return E_UNEXPECTED;
    }
    HRESULT hr = m_cs.Init();
    if (FAILED(hr))
        DoStackCapture(hr, 221);
    return hr;
}

// 0x7FF4E155410 CD3DDeviceManager::Delete
void CD3DDeviceManager::Delete()
{
    if (g_D3DDeviceManager.m_fD3DReferencesInitialized)
    {
        if (g_D3DDeviceManager.m_pEnumeration)
        {
            g_D3DDeviceManager.m_pEnumeration->Release();
            g_D3DDeviceManager.m_pEnumeration = nullptr;
        }
        g_D3DDeviceManager.m_fD3DReferencesInitialized = false;
    }
}

// 0x7FF4E0FB6D8 CD3DDeviceManager::Get
CD3DDeviceManager *CD3DDeviceManager::Get()
{
    g_D3DDeviceManager.IncCallers();
    return &g_D3DDeviceManager;
}

// 0x7FF4E0FB72C CD3DDeviceManager::Release
void CD3DDeviceManager::Release()
{
    g_D3DDeviceManager.DecCallers();
}

// 0x7FF4E0FB6FC CD3DDeviceManager::IncCallers
void CD3DDeviceManager::IncCallers()
{
    m_cs.Enter();
    m_cCallers++;
    m_cs.Leave();
}

// 0x7FF4E0FB73C CD3DDeviceManager::DecCallers
// The last caller (every live device counts as one) drops the enumeration and the adapter error table.
void CD3DDeviceManager::DecCallers()
{
    m_cs.Enter();
    if (m_cCallers-- == 1 && m_fD3DReferencesInitialized)
    {
        if (m_pEnumeration)
        {
            CD3DRegistryDatabase::Cleanup();
            m_pEnumeration->Release();
            m_pEnumeration = nullptr;
        }
        m_fD3DReferencesInitialized = false;
    }
    m_cs.Leave();
}

// 0x7FF4E11B8F0 CD3DDeviceManager::NotifyDXGIEnumerationChange
void CD3DDeviceManager::NotifyDXGIEnumerationChange()
{
    g_D3DDeviceManager.HandleDXGIEnumerationChange();
}

// 0x7FF4E11B900 CD3DDeviceManager::HandleDXGIEnumerationChange
// Every device becomes unusable (the render targets recreate theirs), and the enumeration is dropped.
void CD3DDeviceManager::HandleDXGIEnumerationChange()
{
    m_cs.Enter();
    while (m_cUsableDevices)
    {
        m_cUsableDevices--;
        m_rgDevices[m_cUsableDevices].pDevice->MarkUnusable(true);
    }
    if (m_fD3DReferencesInitialized && m_pEnumeration)
    {
        CD3DRegistryDatabase::Cleanup();
        m_pEnumeration->Release();
        m_pEnumeration = nullptr;
    }
    m_cs.Leave();
}

bool CD3DDeviceManager::TrimMemory()
{
    bool fKept = false;
    g_D3DDeviceManager.m_cs.Enter();
    for (UINT i = 0; i < g_D3DDeviceManager.m_cUsableDevices; i++)
    {
        CD3DDeviceLevel1 *pDevice = g_D3DDeviceManager.m_rgDevices[i].pDevice;
        pDevice->Enter();
        if (pDevice->TrimMemory())
            fKept = true;
        pDevice->Leave();
    }
    g_D3DDeviceManager.m_cs.Leave();
    return fKept;
}

// 0x7FF4E0FC3B0 CD3DDeviceManager::GetD3DDeviceCreationParams
// The cached device for the adapter and key, or a new one. Unless dwFlags has 0x10, the adapter must not be disabled
// and hwnd must be a window.
HRESULT CD3DDeviceManager::GetD3DDeviceCreationParams(const GUID &guidKey, HWND hwnd, DWORD dwFlags, LUID luidAdapter,
                                                      CD3DDeviceLevel1 **ppDevice)
{
    HRESULT hr = S_OK;
    D3DDeviceCreationParameters params;
    UINT line;
    *ppDevice = nullptr;
    m_cs.Enter();

    if (!m_pEnumeration)
    {
        hr = InitializeD3DReferences(g_DisplayManager.m_pEnumeration);
        if (FAILED(hr))
        {
            line = 548;
            goto Error;
        }
    }
    if (!(dwFlags & 0x10))
    {
        bool fEnabled;
        hr = CD3DRegistryDatabase::IsAdapterEnabled(luidAdapter, &fEnabled);
        if (FAILED(hr))
        {
            line = 571;
            goto Error;
        }
        if (!fEnabled)
        {
            hr = MILERR_NO_HARDWARE_DEVICE;
            line = 578;
            goto Error;
        }
    }
    hr = ComposeCreateParameters(hwnd, dwFlags, luidAdapter, &params);
    if (FAILED(hr))
    {
        line = 588;
        goto Error;
    }
    hr = GetAvailableDevice(guidKey, &params, ppDevice);
    if (FAILED(hr))
    {
        hr = CreateNewDevice(guidKey, &params, ppDevice);
        if (FAILED(hr))
        {
            line = 604;
            goto Error;
        }
    }
    goto Done;

Error:
    DoStackCapture(hr, line);
Done:
    m_cs.Leave();
    return hr;
}

// 0x7FF4E0FD310 CD3DDeviceManager::ComposeCreateParameters
HRESULT CD3DDeviceManager::ComposeCreateParameters(HWND hwnd, DWORD dwFlags, LUID luidAdapter,
                                                   D3DDeviceCreationParameters *pParams) const
{
    if ((!(dwFlags & 0x10) || hwnd) && !IsWindow(hwnd))
    {
        HRESULT hr = HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE);
        DoStackCapture(hr, 845);
        return hr;
    }
    pParams->dwFlags = dwFlags;
    pParams->luidAdapter = luidAdapter;
    return S_OK;
}

// 0x7FF4E0FD398 CD3DDeviceManager::GetAvailableDevice
HRESULT CD3DDeviceManager::GetAvailableDevice(const GUID &guidKey, D3DDeviceCreationParameters *pParams,
                                              CD3DDeviceLevel1 **ppDevice) const
{
    return FindDeviceMatch(guidKey, pParams, 0, m_cUsableDevices, ppDevice);
}

// 0x7FF4E0FD3BC CD3DDeviceManager::FindDeviceMatch
// A usable device of the same adapter and key (the flags are not compared). The binary always searches from 0 (its
// only caller); uStart is honored here.
HRESULT CD3DDeviceManager::FindDeviceMatch(const GUID &guidKey, D3DDeviceCreationParameters *pParams, UINT uStart,
                                           UINT uEnd, CD3DDeviceLevel1 **ppDevice) const
{
    for (UINT i = uStart; i < uEnd; i++)
    {
        const DeviceRecord &record = m_rgDevices[i];
        if (record.params.luidAdapter.LowPart == pParams->luidAdapter.LowPart &&
            record.params.luidAdapter.HighPart == pParams->luidAdapter.HighPart && record.guidKey == guidKey)
        {
            if (ppDevice)
            {
                record.pDevice->AddRef();
                *ppDevice = record.pDevice;
            }
            return S_OK;
        }
    }
    return E_FAIL;
}

// 0x7FF4E1027E8 CD3DDeviceManager::InitializeD3DReferences
HRESULT CD3DDeviceManager::InitializeD3DReferences(CDXGIEnumeration *pEnumeration)
{
    HRESULT hr = S_OK;
    if (m_pEnumeration != pEnumeration)
    {
        hr = CD3DRegistryDatabase::InitializeFromRegistry(pEnumeration);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 320);
        }
        else
        {
            m_pEnumeration = pEnumeration;
            pEnumeration->AddRef();
            m_fD3DReferencesInitialized = true;
        }
    }
    return hr;
}

// 0x7FF4E1033C0 CD3DDeviceManager::CreateNewDevice
// Wraps the device table's ID3D10Device1 of the adapter in a new CD3DDeviceLevel1 and adds it after the usable
// records (the first unusable one moves to the end). Each device holds a caller reference.
HRESULT CD3DDeviceManager::CreateNewDevice(const GUID &guidKey, D3DDeviceCreationParameters *pParams,
                                           CD3DDeviceLevel1 **ppDevice)
{
    ID3D10Device1 *pD3DDevice = nullptr;
    CD3DDeviceLevel1 *pDevice = nullptr;
    CDXGIAdapterLimited *pAdapter = nullptr;
    *ppDevice = nullptr;

    HRESULT hr = m_pEnumeration->GetAdapterNoRefFromLuid(pParams->luidAdapter, &pAdapter);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 899);
    }
    else
    {
        hr = CD3DDeviceTable::GetD3DDeviceTable()->GetD3DDeviceForAdapter(pAdapter, &pD3DDevice);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 907);
            if (hr == DXGI_ERROR_DEVICE_RESET || hr == DXGI_ERROR_DEVICE_REMOVED)
            {
                hr = MILERR_NO_HARDWARE_DEVICE;
                DoStackCapture(hr, 933);
            }
        }
    }

    if (SUCCEEDED(hr))
    {
        UINT line;
        pAdapter = nullptr;
        hr = m_pEnumeration->GetAdapterNoRefFromLuid(pParams->luidAdapter, &pAdapter);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 953);
            goto Cleanup;
        }
        hr = CD3DDeviceLevel1::Create(guidKey, pD3DDevice, m_pEnumeration, pAdapter, this, &pDevice);
        if (FAILED(hr))
        {
            line = 964;
            goto Error;
        }
        hr = m_rgDevices.Grow(sizeof(DeviceRecord), 1, FALSE);
        if (FAILED(hr))
        {
            line = 971;
            goto Error;
        }

        {
            UINT c = m_rgDevices.GetCount();
            m_rgDevices.SetCount(c + 1);
            if (m_cUsableDevices < c)
                memcpy(&m_rgDevices[c], &m_rgDevices[m_cUsableDevices], sizeof(DeviceRecord));
            *ppDevice = pDevice;
            DeviceRecord &record = m_rgDevices[m_cUsableDevices];
            record.pDevice = pDevice;
            record.params = *pParams;
            record.guidKey = guidKey;
            m_cUsableDevices++;
            m_cCallers++;
        }
        goto Cleanup;

    Error:
        DoStackCapture(hr, line);
        if (pDevice)
        {
            pDevice->Release();
            delete pDevice;
        }
    }

Cleanup:
    if (pD3DDevice)
        pD3DDevice->Release();
    return hr;
}

// 0x7FF4E1176D8 CD3DDeviceManager::UnusedNotification
// The last reference of a device: it is deleted and its record removed (keeping the usable records first).
void CD3DDeviceManager::UnusedNotification(CMILPoolResource *pUnused)
{
    if (!m_fD3DReferencesInitialized)
        return;

    m_cs.Enter();
    UINT c = m_rgDevices.GetCount();
    for (UINT i = 0; i < c; i++)
    {
        if (m_rgDevices[i].pDevice != pUnused)
            continue;
        if (pUnused->GetRefCount() == 0)
        {
            delete pUnused;
            UINT iLast = c - 1;
            if (i < m_cUsableDevices)
            {
                m_cUsableDevices--;
                memcpy(&m_rgDevices[i], &m_rgDevices[m_cUsableDevices], sizeof(DeviceRecord));
                memcpy(&m_rgDevices[m_cUsableDevices], &m_rgDevices[iLast], sizeof(DeviceRecord));
            }
            else
            {
                memcpy(&m_rgDevices[i], &m_rgDevices[iLast], sizeof(DeviceRecord));
            }
            m_rgDevices.SetCount(iLast);
            if (c == 1)
                m_rgDevices.ShrinkToSize(sizeof(DeviceRecord));
            DecCallers();
        }
        break;
    }
    m_cs.Leave();
}

// 0x7FF4E11B208 CD3DDeviceManager::UnusableNotification
// The device leaves the usable records (it stays recorded until its last reference goes).
void CD3DDeviceManager::UnusableNotification(CMILPoolResource *pUnusable)
{
    m_cs.Enter();
    for (UINT i = 0; i < m_cUsableDevices; i++)
    {
        if (m_rgDevices[i].pDevice != pUnusable)
            continue;
        m_cUsableDevices--;
        if (i != m_cUsableDevices)
        {
            DeviceRecord temp;
            memcpy(&temp, &m_rgDevices[i], sizeof(temp));
            memcpy(&m_rgDevices[i], &m_rgDevices[m_cUsableDevices], sizeof(DeviceRecord));
            memcpy(&m_rgDevices[m_cUsableDevices], &temp, sizeof(DeviceRecord));
        }
        break;
    }
    m_cs.Leave();
}
