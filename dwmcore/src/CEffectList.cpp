// docs/CEffectList.md

#include "CEffectList.h"
#include "Instrumentation.h"

const IID IID_IMILEffectList = { 0xF2A698A3, 0x5699, 0x4318, { 0x8C, 0x0A, 0xAA, 0x27, 0x72, 0x3B, 0x41, 0x1B } };
const IID IID_IEffectInternal = { 0xB3DF038B, 0xB57B, 0x448F, { 0xB2, 0x44, 0x03, 0xB5, 0x5C, 0x31, 0x82, 0x77 } };

// 0x7FF4E0D846C CEffectList::CEffectList
CEffectList::CEffectList()
{
}

// 0x7FF4E0D8550 CEffectList::~CEffectList
CEffectList::~CEffectList()
{
    for (UINT i = 0; i < m_rgpResources.GetCount(); i++)
        m_rgpResources[i]->Release();
}

// 0x7FF4E1714F0 CEffectList::HrFindInterface
HRESULT CEffectList::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid == IID_IMILEffectList || riid == IID_IEffectInternal)
    {
        *ppv = static_cast<IMILEffectList *>(this);
        return S_OK;
    }
    return E_NOINTERFACE;
}

// 0x7FF4E0D7820 CEffectList::Add
HRESULT CEffectList::Add(REFCLSID clsid, UINT cbParams, const void *pParams)
{
    return AddWithResources(clsid, cbParams, pParams, 0, nullptr);
}

// 0x7FF4E0D7840 CEffectList::AddWithResources
// All or nothing: a failure takes back what was added.
HRESULT CEffectList::AddWithResources(REFCLSID clsid, UINT cbParams, const void *pParams, UINT cResources,
                                      IUnknown **rgpResources)
{
    HRESULT hr = S_OK;
    if ((cbParams && !pParams) || (cResources && !rgpResources))
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 197);
    }
    else
    {
        for (UINT i = 0; i < cResources; i++)
        {
            if (!rgpResources[i])
            {
                hr = E_POINTER;
                DoStackCapture(hr, 204);
                goto Done;
            }
        }

        {
            UINT cbOldParams = m_rgbParams.GetCount();
            EffectItem item;
            item.clsid = clsid;
            item.cbParams = cbParams;
            item.ibParams = cbOldParams;
            item.cResources = cResources;
            item.iResources = m_rgpResources.GetCount();
            hr = m_rgItems.Add(item);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 215);
                goto Done;
            }

            if (cbParams)
            {
                hr = m_rgbParams.AddMultipleAndSet(static_cast<const BYTE *>(pParams), cbParams);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 187);
                    m_rgItems.SetCount(m_rgItems.GetCount() - 1);
                    goto Done;
                }
            }

            if (cResources)
            {
                hr = m_rgpResources.AddMultipleAndSet(rgpResources, cResources);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 187);
                    m_rgbParams.SetCount(cbOldParams);
                    m_rgItems.SetCount(m_rgItems.GetCount() - 1);
                    goto Done;
                }
                for (UINT i = 0; i < cResources; i++)
                    rgpResources[i]->AddRef();
            }
        }
    }

Done:
    if (FAILED(hr))
        DoStackCapture(hr, 246);
    return hr;
}

// 0x7FF4E0D8670 CEffectList::Clear
HRESULT CEffectList::Clear()
{
    m_rgItems.SetCount(0);
    m_rgbParams.SetCount(0);
    for (UINT i = 0; i < m_rgpResources.GetCount(); i++)
        m_rgpResources[i]->Release();
    m_rgpResources.SetCount(0);
    return S_OK;
}

// 0x7FF4E0D77EC CEffectList::GetCount
HRESULT CEffectList::GetCount(UINT *pcEffects) const
{
    if (!pcEffects)
    {
        DoStackCapture(E_INVALIDARG, 139);
        return E_INVALIDARG;
    }
    *pcEffects = m_rgItems.GetCount();
    return S_OK;
}

// 0x7FF4E0D7980 CEffectList::GetCLSID
HRESULT CEffectList::GetCLSID(UINT idxEffect, CLSID *pClsid) const
{
    if (!pClsid || idxEffect >= m_rgItems.GetCount())
    {
        DoStackCapture(E_INVALIDARG, 284);
        return E_INVALIDARG;
    }
    *pClsid = m_rgItems[idxEffect].clsid;
    return S_OK;
}

// 0x7FF4E0D79C0 CEffectList::GetParameterSize
HRESULT CEffectList::GetParameterSize(UINT idxEffect, UINT *pcbParams) const
{
    if (!pcbParams || idxEffect >= m_rgItems.GetCount())
    {
        DoStackCapture(E_INVALIDARG, 321);
        return E_INVALIDARG;
    }
    *pcbParams = m_rgItems[idxEffect].cbParams;
    return S_OK;
}

// 0x7FF4E0D79FC CEffectList::GetParameters
HRESULT CEffectList::GetParameters(UINT idxEffect, UINT cbParams, void *pParams) const
{
    if (idxEffect >= m_rgItems.GetCount() || cbParams < m_rgItems[idxEffect].cbParams || !pParams)
    {
        DoStackCapture(E_INVALIDARG, 354);
        DoStackCapture(E_INVALIDARG, 361);
        return E_INVALIDARG;
    }
    const EffectItem &item = m_rgItems[idxEffect];
    memcpy(pParams, m_rgbParams.GetDataBuffer() + item.ibParams, item.cbParams);
    return S_OK;
}

// 0x7FF4E0D7A54 CEffectList::GetResourceCount
HRESULT CEffectList::GetResourceCount(UINT idxEffect, UINT *pcResources) const
{
    if (idxEffect >= m_rgItems.GetCount() || !pcResources)
    {
        DoStackCapture(E_INVALIDARG, 392);
        DoStackCapture(E_INVALIDARG, 398);
        return E_INVALIDARG;
    }
    *pcResources = m_rgItems[idxEffect].cResources;
    return S_OK;
}

// 0x7FF4E17156C CEffectList::GetResources
HRESULT CEffectList::GetResources(UINT idxEffect, UINT cResources, IUnknown **rgpResources) const
{
    if (idxEffect >= m_rgItems.GetCount() || cResources != m_rgItems[idxEffect].cResources || !rgpResources)
    {
        DoStackCapture(E_INVALIDARG, 429);
        DoStackCapture(E_INVALIDARG, 441);
        return E_INVALIDARG;
    }
    memcpy(rgpResources, m_rgpResources.GetDataBuffer() + m_rgItems[idxEffect].iResources, sizeof(IUnknown *) * cResources);
    for (UINT i = 0; i < cResources; i++)
        rgpResources[i]->AddRef();
    return S_OK;
}

// 0x7FF4E171618 CEffectList::GetParamRef
void CEffectList::GetParamRef(UINT idxEffect, const void **ppvParams) const
{
    *ppvParams = m_rgbParams.GetDataBuffer() + m_rgItems[idxEffect].ibParams;
}

// 0x7FF4E171638 CEffectList::GetResourcesNoAddRef
void CEffectList::GetResourcesNoAddRef(UINT idxEffect, UINT cResources, IUnknown **rgpResources) const
{
    memcpy(rgpResources, m_rgpResources.GetDataBuffer() + m_rgItems[idxEffect].iResources, sizeof(IUnknown *) * cResources);
}

// 0x7FF4E171664 CEffectList::GetTotalResourceCount
HRESULT CEffectList::GetTotalResourceCount(UINT *pcResources) const
{
    if (!pcResources)
    {
        DoStackCapture(E_INVALIDARG, 550);
        DoStackCapture(E_INVALIDARG, 556);
        return E_INVALIDARG;
    }
    *pcResources = m_rgpResources.GetCount();
    return S_OK;
}

// 0x7FF4E1716A4 CEffectList::GetResource
HRESULT CEffectList::GetResource(UINT idxResource, IUnknown **ppResource) const
{
    if (!ppResource || idxResource >= m_rgpResources.GetCount())
    {
        DoStackCapture(E_INVALIDARG, 586);
        DoStackCapture(E_INVALIDARG, 593);
        return E_INVALIDARG;
    }
    *ppResource = m_rgpResources[idxResource];
    (*ppResource)->AddRef();
    return S_OK;
}

// 0x7FF4E1716F8 CEffectList::ReplaceResource
HRESULT CEffectList::ReplaceResource(UINT idxResource, IUnknown *pResource)
{
    if (idxResource >= m_rgpResources.GetCount())
    {
        DoStackCapture(E_INVALIDARG, 620);
        DoStackCapture(E_INVALIDARG, 627);
        return E_INVALIDARG;
    }
    IUnknown *&pSlot = m_rgpResources[idxResource];
    if (pSlot)
        pSlot->Release();
    pSlot = pResource;
    if (pResource)
        pResource->AddRef();
    return S_OK;
}

// 0x7FF4E0EFBA0 MILCreateEffectList
HRESULT MILCreateEffectList(IMILEffectList **ppEffects)
{
    if (!ppEffects)
        return E_INVALIDARG;
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CEffectList));
    CEffectList *pEffects = pv ? new (pv) CEffectList() : nullptr;
    if (!pEffects)
        return E_OUTOFMEMORY;
    *ppEffects = pEffects;
    pEffects->AddRef();
    return S_OK;
}
