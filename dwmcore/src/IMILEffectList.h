#pragma once

// docs/CEffectList.md: the effect list interface (CEffectList implements it). The HW pipeline builder reads
// the alpha-scale, alpha-mask and colour-transform effects through slots 6-11.

#include "dwmcore.h"

extern const GUID CLSID_MILEffectAlphaScale;        // 0x7FF4E17E5E0
extern const GUID CLSID_MILEffectAlphaMask;         // 0x7FF4E180E58
extern const GUID CLSID_MILEffectColorTransform;    // 0x7FF4E180E68

struct IMILEffectList : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE Add(REFCLSID clsid, UINT cbParams, const void *pParams) = 0;                // +0x18
    virtual HRESULT STDMETHODCALLTYPE AddWithResources(REFCLSID clsid, UINT cbParams, const void *pParams, UINT cResources,
                                                       IUnknown **rgpResources) = 0;                              // +0x20
    virtual HRESULT STDMETHODCALLTYPE Clear() = 0;                                                                // +0x28
    virtual HRESULT STDMETHODCALLTYPE GetCount(UINT *pcEffects) const = 0;                                        // +0x30
    virtual HRESULT STDMETHODCALLTYPE GetCLSID(UINT idxEffect, CLSID *pClsid) const = 0;                          // +0x38
    virtual HRESULT STDMETHODCALLTYPE GetParameterSize(UINT idxEffect, UINT *pcbParams) const = 0;                // +0x40
    virtual HRESULT STDMETHODCALLTYPE GetParameters(UINT idxEffect, UINT cbParams, void *pParams) const = 0;      // +0x48
    virtual HRESULT STDMETHODCALLTYPE GetResourceCount(UINT idxEffect, UINT *pcResources) const = 0;              // +0x50
    virtual HRESULT STDMETHODCALLTYPE GetResources(UINT idxEffect, UINT cResources, IUnknown **rgpResources) const = 0;   // +0x58
    virtual void STDMETHODCALLTYPE GetParamRef(UINT idxEffect, const void **ppvParams) const = 0;                 // +0x60
    virtual void STDMETHODCALLTYPE GetResourcesNoAddRef(UINT idxEffect, UINT cResources, IUnknown **rgpResources) const = 0;  // +0x68
    virtual HRESULT STDMETHODCALLTYPE GetTotalResourceCount(UINT *pcResources) const = 0;                         // +0x70
    virtual HRESULT STDMETHODCALLTYPE GetResource(UINT idxResource, IUnknown **ppResource) const = 0;             // +0x78
    virtual HRESULT STDMETHODCALLTYPE ReplaceResource(UINT idxResource, IUnknown *pResource) = 0;                 // +0x80
};
