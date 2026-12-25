#pragma once

// docs/CDXGIEnumeration.md: the DXGI factory (and its DWM extension) and one CDXGIAdapterLimited per adapter, made
// once by CD3DModuleLoader::CreateD3DObjects. The device manager and the display set look adapters up by LUID.

#include "CMILRefCountBase.h"
#include "DynArray.h"
#include <dxgi.h>

class CDXGIAdapterLimited;
struct IDXGISwapChainDWM;

// The DWM's private extension of the DXGI factory (Windows 7 dxgi.dll; not in the SDK). Only the slot dwmcore calls
// is declared (CD3DDeviceLevel1::CreateSwapChain, layer 8).
MIDL_INTERFACE("713f394e-92ca-47e7-ab81-1159c2791e54")
IDXGIFactoryDWM : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE CreateSwapChain(IUnknown *pDevice, DXGI_SWAP_CHAIN_DESC *pDesc,
                                                      IDXGIOutput *pOutput, IDXGISwapChainDWM **ppSwapChain) = 0;  // +0x18
};

class CDXGIEnumeration : public CMILRefCountBase
{
public:
    // Vtable 0x7FF4E175870.
    ~CDXGIEnumeration() override;

    static HRESULT Create(CDXGIEnumeration **ppEnumeration);

    HRESULT GetAdapterNoRefFromLuid(LUID luid, CDXGIAdapterLimited **ppAdapter) const;

    UINT GetAdapterCount() const { return m_rgpAdapters.GetCount(); }
    CDXGIAdapterLimited *GetAdapterNoRef(UINT i) const { return m_rgpAdapters[i]; }
    IDXGIFactory *GetFactoryNoRef() const { return m_pFactory; }
    IDXGIFactoryDWM *GetFactoryDWMNoRef() const { return m_pFactoryDWM; }

    CDXGIEnumeration();     // use Create

private:
    HRESULT InitDXGI();

public:
    IDXGIFactory *m_pFactory;                       // +0x10
    IDXGIFactoryDWM *m_pFactoryDWM;                 // +0x18
    DynArray<CDXGIAdapterLimited *> m_rgpAdapters;  // +0x20 in EnumAdapters order (AddRef'd)
};
static_assert(offsetof(CDXGIEnumeration, m_rgpAdapters) == 0x20, "CDXGIEnumeration layout");
static_assert(sizeof(CDXGIEnumeration) == 0x40, "CDXGIEnumeration layout");
