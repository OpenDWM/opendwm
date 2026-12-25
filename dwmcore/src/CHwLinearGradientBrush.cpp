// docs/CHwLinearGradientBrush.md

#include "CHwLinearGradientBrush.h"
#include "CD3DDeviceLevel1.h"
#include "CHwBrushContext.h"
#include "CHwLinearGradientColorSource.h"
#include "CMILBrushGradient.h"
#include "Instrumentation.h"

// 0x7FF4E15CCD0 CHwLinearGradientBrush::CHwLinearGradientBrush
CHwLinearGradientBrush::CHwLinearGradientBrush(IMILPoolManager *pManager, CD3DDeviceLevel1 *pDevice)
    : CHwCacheablePoolBrush(pManager, pDevice), m_pColorSource(nullptr)
{
}

// 0x7FF4E15CD94 CHwLinearGradientBrush::~CHwLinearGradientBrush
CHwLinearGradientBrush::~CHwLinearGradientBrush()
{
    if (m_pColorSource)
        m_pColorSource->Release();
}

// 0x7FF4E15CE30 CHwLinearGradientBrush::IsValid
bool CHwLinearGradientBrush::IsValid()
{
    if (m_fValid)
        return m_pColorSource != nullptr;
    return false;
}

// 0x7FF4E15CE4C CHwLinearGradientBrush::SetBrushAndContext
HRESULT CHwLinearGradientBrush::SetBrushAndContext(CMILBrush *pBrush, const CHwBrushContext &context)
{
    HRESULT hr;
    if (!m_pColorSource)
    {
        hr = CHwLinearGradientColorSource::Create(m_pDevice, &m_pColorSource);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 99);
            return hr;
        }
    }
    hr = SetBrushAndContextInternal(pBrush, context);
    if (FAILED(hr))
        DoStackCapture(hr, 108);
    return hr;
}

// 0x7FF4E15CEC8 CHwLinearGradientBrush::SetBrushAndContextInternal
// The texture is regenerated when the gradient changed (or a new brush meets it). A brush not referenced yet (new or
// reused from the pool) is cached in the MIL brush under the device's index.
HRESULT CHwLinearGradientBrush::SetBrushAndContextInternal(CMILBrush *pBrush, const CHwBrushContext &context)
{
    CMILBrushGradient *pGradient = pBrush ? static_cast<CMILBrushGradient *>(pBrush) : nullptr;
    bool fCacheInBrush = false;

    UINT uToken;
    if (SUCCEEDED(pGradient->GetUniquenessToken(&uToken)))
    {
        if (m_cRef)
        {
            if (m_uGradientUniqueness == uToken)
                goto SetContext;
        }
        else
        {
            fCacheInBrush = true;
        }
        m_uGradientUniqueness = uToken;
    }
    m_pColorSource->InvalidateRealization();

SetContext:
    HRESULT hr = m_pColorSource->SetBrushAndContext(pGradient, context.m_pmatWorldToSampleSpace,
                                                    context.m_pContextState);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 211);
        return hr;
    }
    if (fCacheInBrush)
    {
        ULONG index = m_pDevice->GetIndex();
        if (index != 0xFFFFFFFF)
            static_cast<IMILResourceCache *>(pGradient)->SetResource(index, static_cast<IMILCacheableResource *>(this));
    }
    return hr;
}

// 0x7FF4E15CF88 CHwLinearGradientBrush::SendOperations
HRESULT CHwLinearGradientBrush::SendOperations(CHwPipelineBuilder *pBuilder)
{
    HRESULT hr = pBuilder->Set_Texture(m_pColorSource);
    if (FAILED(hr))
        DoStackCapture(hr, 277);
    return hr;
}
