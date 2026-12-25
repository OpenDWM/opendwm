#include "CResource.h"
#include "Globals.h"

// 0x7FF72FA2CCC CResource::CResource
// The channel and handle come from the zeroed allocation.
CResource::CResource()
{
}

// 0x7FF72FA2D80 CResource::~CResource
// The original also calls MilResource_ReleaseOnChannel for handle 0 (a failed Initialize), which dwmcore
// rejects with E_INVALIDARG; that call is skipped here.
CResource::~CResource()
{
    if (m_hResource)
        MilResource_ReleaseOnChannel(m_pChannel, m_hResource, nullptr);
}

// 0x7FF72FA2F1C CResource::Create
HRESULT CResource::Create(MIL_RESOURCE_TYPE type, MIL_CHANNEL__ *const pChannel, CResource **ppResource)
{
    void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(CResource));
    CResource *pResource = pv ? new (pv) CResource() : nullptr;
    if (!pResource)
    {
        MilTrace(E_OUTOFMEMORY, 0x25);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pResource->Initialize(type, pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x27);
        pResource->Release();
        return hr;
    }

    *ppResource = pResource;
    return hr;
}

// 0x7FF72FA2FB0 CResource::Initialize
// The handle starts at 0, so dwmcore allocates a new one.
HRESULT CResource::Initialize(MIL_RESOURCE_TYPE type, MIL_CHANNEL__ *const pChannel)
{
    m_pChannel = pChannel;
    HRESULT hr = MilResource_CreateOrAddRefOnChannel(pChannel, type, &m_hResource);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x44);
        return hr;
    }
    if (!m_hResource)
    {
        MilTrace(E_OUTOFMEMORY, 0x45);
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

// 0x7FF72FAFA4C CResource::WrapExistingResource
// Adopts a handle created elsewhere, adding a dwmcore reference to it (a non-zero handle makes
// CreateOrAddRef ignore the type).
HRESULT CResource::WrapExistingResource(MIL_CHANNEL__ *const pChannel, HMIL_RESOURCE hResource,
                                        CResource **ppResource)
{
    void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(CResource));
    CResource *pResource = pv ? new (pv) CResource() : nullptr;
    if (!pResource)
    {
        MilTrace(E_OUTOFMEMORY, 0x62);
        return E_OUTOFMEMORY;
    }

    pResource->m_pChannel = pChannel;
    pResource->m_hResource = hResource;
    HMIL_RESOURCE hAddRef = hResource;
    HRESULT hr = MilResource_CreateOrAddRefOnChannel(pChannel, TYPE_NULL, &hAddRef);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x6C);
        pResource->Release();
        return hr;
    }

    *ppResource = pResource;
    return hr;
}

// 0x7FF72FA2BD0 CResource::Send
HRESULT CResource::Send(void *pCommand, UINT cbCommand)
{
    ((UINT *)pCommand)[1] = m_hResource;
    HRESULT hr = MilResource_SendCommand(pCommand, cbCommand, m_pChannel);
    if (FAILED(hr))
        MilTrace(hr, 0x88);
    return hr;
}

// 0x7FF72FA2E04 CResource::SendWithData
// The append and end results are not checked, as in the original.
HRESULT CResource::SendWithData(void *pCommand, UINT cbCommand, void *pData, UINT cbData)
{
    ((UINT *)pCommand)[1] = m_hResource;
    HRESULT hr = MilChannel_BeginCommand(m_pChannel, pCommand, cbCommand, cbData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xDD);
        return hr;
    }
    MilChannel_AppendCommandData(m_pChannel, pData, cbData);
    MilChannel_EndCommand(m_pChannel);
    return hr;
}

// 0x7FF72FA79A0 CResource::BeginCommand
HRESULT CResource::BeginCommand(void *pCommand, UINT cbCommand, UINT cbPayload)
{
    ((UINT *)pCommand)[1] = m_hResource;
    HRESULT hr = MilChannel_BeginCommand(m_pChannel, pCommand, cbCommand, cbPayload);
    if (FAILED(hr))
        MilTrace(hr, 0xA3);
    return hr;
}

// 0x7FF72FA79D0 CResource::AppendCommandData
HRESULT CResource::AppendCommandData(void *pData, UINT cbData)
{
    return MilChannel_AppendCommandData(m_pChannel, pData, cbData);
}

// 0x7FF72FA79E0 CResource::EndCommand
HRESULT CResource::EndCommand()
{
    return MilChannel_EndCommand(m_pChannel);
}
