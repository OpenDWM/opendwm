#pragma once

// docs/CEffectList.md: an ordered list of effects (a CLSID, parameters and resources for each). Pulled forward from
// layer 9: CHwSurfaceRenderTarget::EndLayerInternal builds one on the stack for a layer's opacity.

#include "CMILCOMBase.h"
#include "DynArray.h"
#include "IMILEffectList.h"

extern const IID IID_IMILEffectList;        // {F2A698A3-5699-4318-8C0A-AA27723B411B} (0x7FF4E183A28)
extern const IID IID_IEffectInternal;       // {B3DF038B-B57B-448F-B244-03B55C318277} (0x7FF4E183970)

HRESULT MILCreateEffectList(IMILEffectList **ppEffects);

class CEffectList : public IMILEffectList, public CMILCOMBase
{
public:
    CEffectList();
    ~CEffectList() override;

    // Vtables 0x7FF4E1765E0 (IMILEffectList), 0x7FF4E17E618 (CMILCOMBase).
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override { return InternalQueryInterface(riid, ppv); }
    ULONG STDMETHODCALLTYPE AddRef() override { return InternalAddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return InternalRelease(); }
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    HRESULT STDMETHODCALLTYPE Add(REFCLSID clsid, UINT cbParams, const void *pParams) override;
    HRESULT STDMETHODCALLTYPE AddWithResources(REFCLSID clsid, UINT cbParams, const void *pParams, UINT cResources,
                                               IUnknown **rgpResources) override;
    HRESULT STDMETHODCALLTYPE Clear() override;
    HRESULT STDMETHODCALLTYPE GetCount(UINT *pcEffects) const override;
    HRESULT STDMETHODCALLTYPE GetCLSID(UINT idxEffect, CLSID *pClsid) const override;
    HRESULT STDMETHODCALLTYPE GetParameterSize(UINT idxEffect, UINT *pcbParams) const override;
    HRESULT STDMETHODCALLTYPE GetParameters(UINT idxEffect, UINT cbParams, void *pParams) const override;
    HRESULT STDMETHODCALLTYPE GetResourceCount(UINT idxEffect, UINT *pcResources) const override;
    HRESULT STDMETHODCALLTYPE GetResources(UINT idxEffect, UINT cResources, IUnknown **rgpResources) const override;
    void STDMETHODCALLTYPE GetParamRef(UINT idxEffect, const void **ppvParams) const override;
    void STDMETHODCALLTYPE GetResourcesNoAddRef(UINT idxEffect, UINT cResources, IUnknown **rgpResources) const override;
    HRESULT STDMETHODCALLTYPE GetTotalResourceCount(UINT *pcResources) const override;
    HRESULT STDMETHODCALLTYPE GetResource(UINT idxResource, IUnknown **ppResource) const override;
    HRESULT STDMETHODCALLTYPE ReplaceResource(UINT idxResource, IUnknown *pResource) override;

private:
    struct EffectItem
    {
        CLSID clsid;            // +0x00
        UINT cbParams;          // +0x10
        UINT ibParams;          // +0x14 into m_rgbParams
        UINT cResources;        // +0x18
        UINT iResources;        // +0x1C into m_rgpResources
    };

public:
    DynArray<EffectItem> m_rgItems;         // +0x18
    DynArray<BYTE> m_rgbParams;             // +0x38
    DynArray<IUnknown *> m_rgpResources;    // +0x58
};
static_assert(offsetof(CEffectList, m_rgItems) == 0x18, "CEffectList layout");
static_assert(offsetof(CEffectList, m_rgpResources) == 0x58, "CEffectList layout");
static_assert(sizeof(CEffectList) == 0x78, "CEffectList layout");
