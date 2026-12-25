#pragma once

// docs/CDXGIAdapterLimited.md: one DXGI adapter with its description, its outputs and their descriptions, and the
// WDDM version of its kernel driver (KMTQAITYPE_DRIVERVERSION).

#include "CMILRefCountBase.h"
#include "DynArray.h"
#include <dxgi.h>

class CDXGIAdapterLimited : public CMILRefCountBase
{
public:
    // Vtable 0x7FF4E175888.
    ~CDXGIAdapterLimited() override;

    static HRESULT Create(IDXGIAdapter *pAdapter, UINT index, CDXGIAdapterLimited **ppAdapter);

    const LUID &GetLuid() const { return m_desc.AdapterLuid; }
    const DXGI_ADAPTER_DESC &GetDesc() const { return m_desc; }
    IDXGIAdapter *GetAdapterNoRef() const { return m_pAdapter; }
    UINT GetDriverVersion() const { return m_uDriverVersion; }
    UINT GetOutputCount() const { return m_rgpOutputs.GetCount(); }
    IDXGIOutput *GetOutputNoRef(UINT i) const { return m_rgpOutputs[i]; }
    const DXGI_OUTPUT_DESC &GetOutputDesc(UINT i) const { return m_rgOutputDescs[i]; }

    CDXGIAdapterLimited(UINT index, IDXGIAdapter *pAdapter);     // use Create

private:
    HRESULT Initialize();

public:
    UINT m_index;                               // +0x10 the EnumAdapters index
    IDXGIAdapter *m_pAdapter;                   // +0x18 AddRef'd
    DXGI_ADAPTER_DESC m_desc;                   // +0x20 (AdapterLuid at +0x148)
    UINT m_uDriverVersion;                      // +0x150 KMTQAITYPE_DRIVERVERSION (KMT_DRIVERVERSION_WDDM_1_0 = 1000,
                                                //        1_1 = 1105); 0 for a display device without the 0x800000 state
                                                //        and, on Windows 7, for an adapter without outputs
    DynArray<IDXGIOutput *> m_rgpOutputs;       // +0x158 AddRef'd
    DynArray<DXGI_OUTPUT_DESC> m_rgOutputDescs; // +0x178
};
static_assert(offsetof(CDXGIAdapterLimited, m_desc) == 0x20, "CDXGIAdapterLimited layout");
static_assert(offsetof(CDXGIAdapterLimited, m_uDriverVersion) == 0x150, "CDXGIAdapterLimited layout");
static_assert(offsetof(CDXGIAdapterLimited, m_rgpOutputs) == 0x158, "CDXGIAdapterLimited layout");
static_assert(offsetof(CDXGIAdapterLimited, m_rgOutputDescs) == 0x178, "CDXGIAdapterLimited layout");
static_assert(sizeof(CDXGIAdapterLimited) == 0x198, "CDXGIAdapterLimited layout");
