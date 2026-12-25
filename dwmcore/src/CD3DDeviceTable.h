#pragma once

// docs/CD3DDeviceTable.md: the process's ID3D10Device1 per adapter (by LUID), with the adapter's description and
// interface. Creating a device picks the feature level (10.1 down to 9.1) after the driver checks.

#include "CMILRefCountBase.h"
#include "DynArray.h"
#include <d3d10_1.h>
#include <dxgi.h>

class CDXGIAdapterLimited;
class CDXGIEnumeration;
class CDirect3DCaps;

class CD3DDeviceTable : public CMILRefCountBase
{
public:
    CD3DDeviceTable();
    // Vtable 0x7FF4E175858.
    ~CD3DDeviceTable() override;

    static CD3DDeviceTable *GetD3DDeviceTable();

    HRESULT GetD3DDeviceForAdapter(CDXGIAdapterLimited *pAdapter, ID3D10Device1 **ppDevice);
    HRESULT GetDeviceCapsForAdapter(CDXGIAdapterLimited *pAdapter, CDirect3DCaps *pCaps);
    BOOL RemoveDeviceFromTable(ID3D10Device *pDevice);
    void SynchronizeValidAdapters(CDXGIEnumeration *pEnumeration);
    void DestroyResources();

private:
    BOOL FindAdapter(const DXGI_ADAPTER_DESC &desc, UINT *pIndex);
    HRESULT CreateAdapterDevicePair(CDXGIAdapterLimited *pAdapter, UINT *pIndex);
    HRESULT CreateD3DDevice(CDXGIAdapterLimited *pAdapter, IDXGIAdapter *pDXGIAdapter, ID3D10Device1 **ppDevice);
    static HRESULT CheckForBadDx10Drivers(IDXGIAdapter *pDXGIAdapter, D3D10_FEATURE_LEVEL1 *pMaxLevel);

public:
    DynArray<DXGI_ADAPTER_DESC> m_rgAdapterDescs;  // +0x10 (0x7FF4E189370)
    DynArray<IDXGIAdapter *> m_rgpAdapters;         // +0x30 AddRef'd
    DynArray<ID3D10Device1 *> m_rgpDevices;         // +0x50 AddRef'd; entry i is the device of adapter i
};
static_assert(offsetof(CD3DDeviceTable, m_rgAdapterDescs) == 0x10, "CD3DDeviceTable layout");
static_assert(offsetof(CD3DDeviceTable, m_rgpDevices) == 0x50, "CD3DDeviceTable layout");
static_assert(sizeof(CD3DDeviceTable) == 0x70, "CD3DDeviceTable layout");

extern CD3DDeviceTable g_deviceTable;      // 0x7FF4E189360
