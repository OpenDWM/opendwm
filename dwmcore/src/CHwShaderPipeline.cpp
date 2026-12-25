// docs/CHwShaderPipeline.md

#include "CHwShaderPipeline.h"
#include "CD3DDeviceLevel1.h"
#include "CHwColorSource.h"
#include "CHwPipelineShader.h"
#include "CHwShaderCache.h"
#include "CHwShaderPipelineBuilder.h"
#include "Instrumentation.h"

CHwShaderPipeline::CHwShaderPipeline(CHwSurfaceRenderTarget *pRenderTarget, bool f2D)
    : CHwPipeline(pRenderTarget), m_pPipelineShader(nullptr), m_f2D(f2D), m_pVertexType(nullptr)
{
}

// 0x7FF4E0BD464 CHwShaderPipeline::~CHwShaderPipeline
CHwShaderPipeline::~CHwShaderPipeline()
{
    if (m_pPipelineShader)
        m_pPipelineShader->Release();
}

// 0x7FF4E0BD5C0 CHwShaderPipeline::InitializeForRendering
HRESULT CHwShaderPipeline::InitializeForRendering(MilCompositingMode::Enum compositingMode,
                                                  IGeometryGenerator *pGeometryGenerator, VertexType::Enum *pVertexType,
                                                  IHwPrimaryColorSource *pPrimarySource, const IMILEffectList *pEffects,
                                                  const CHwBrushContext *pEffectContext,
                                                  const CMILSurfaceRect *prcOutside, bool fNeedInside)
{
    CHwShaderPipelineBuilder builder(this);
    m_pVertexType = pVertexType;
    HRESULT hr = builder.Setup(m_f2D, compositingMode, pGeometryGenerator, pPrimarySource, pEffects, pEffectContext);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 365);
        return hr;
    }
    if (m_f2D)
    {
        hr = builder.SetupVertexBuilder(&m_pVBB);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 370);
            return hr;
        }
    }
    if (prcOutside)
        m_pVBB->SetOutsideBounds(prcOutside, fNeedInside);
    m_pGG = pGeometryGenerator;
    return hr;
}

// 0x7FF4E0C04D4 CHwShaderPipeline::SendDeviceStates
HRESULT CHwShaderPipeline::SendDeviceStates(const CHwVertexBuffer *pVertexBuffer)
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_rgItem.GetCount(); i++)
    {
        HwPipelineItem &item = m_rgItem[i];
        if (!item.pHwColorSource)
            continue;
        hr = item.pHwColorSource->SendDeviceStates(item.dwSampler, item.dwSampler);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 415);
            return hr;
        }
        hr = item.pHwColorSource->SendShaderData(m_pPipelineShader, m_pRenderTarget);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 418);
            return hr;
        }
    }
    if (m_f2D)
        pVertexBuffer->SendVertexFormat(m_pDevice);
    m_pDevice->SetAlphaBlendMode(m_blendMode, nullptr);
    m_pPipelineShader->SetState(m_f2D);
    return hr;
}

// 0x7FF4E0C0660 CHwShaderPipeline::RealizeColorSourcesAndSendState
HRESULT CHwShaderPipeline::RealizeColorSourcesAndSendState(const CHwVertexBuffer *pVertexBuffer)
{
    HRESULT hr = RealizeColorSources();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 606);
        return hr;
    }
    hr = SendDeviceStates(pVertexBuffer);
    if (FAILED(hr))
        DoStackCapture(hr, 607);
    return hr;
}

// 0x7FF4E183500: the codes the shader lookup traps on.
static const HRESULT s_rgShaderTrapList[] = { MILERR_SHADER_COMPILE_FAILED };

// 0x7FF4E0C06B4 CHwShaderPipeline::RealizeColorSources
// Realizes the sources and gets the pipeline shader of the item list for the vertex type. For 2-D primitives a
// shader failure (MILERR_SHADER_COMPILE_FAILED) is trapped by the instrumentation (break, stack capture).
HRESULT CHwShaderPipeline::RealizeColorSources()
{
    CHwShaderCache *pCache = nullptr;
    HRESULT hr = CHwPipeline::RealizeColorSources();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 554);
        return hr;
    }

    ULONG flags = m_f2D ? MILINSTRUMENTATION_BREAK | MILINSTRUMENTATION_TRAPLIST | MILINSTRUMENTATION_STACKCAPTURE : 0;
    hr = m_pDevice->GetHwShaderCache(&pCache);
    if (FAILED(hr))
    {
        if (flags)
            MilInstrumentationCheckHR(flags, s_rgShaderTrapList, ARRAYSIZE(s_rgShaderTrapList), hr, 572);
    }
    else
    {
        VertexType::Enum vertexType =
            m_pVertexType ? *m_pVertexType : (VertexType::Enum)m_pVBB->GetVertexType();
        hr = pCache->GetHwShader(m_rgItem.GetDataBuffer(), m_rgItem.GetCount(), vertexType, &m_pPipelineShader);
        if (FAILED(hr) && flags)
            MilInstrumentationCheckHR(flags, s_rgShaderTrapList, ARRAYSIZE(s_rgShaderTrapList), hr, 577);
    }

    if (pCache)
        pCache->Release();
    return hr;
}

// 0x7FF4E0C0988 CHwShaderPipeline::Execute
// 3-D primitives only send the states here (CHw3DGeometryRenderer draws them); 2-D ones run the pipeline.
HRESULT CHwShaderPipeline::Execute()
{
    HRESULT hr;
    if (!m_f2D)
    {
        hr = RealizeColorSourcesAndSendState(m_pVB);
        if (FAILED(hr))
            DoStackCapture(hr, 633);
        return hr;
    }
    hr = CHwPipeline::Execute();
    if (FAILED(hr))
        DoStackCapture(hr, 629);
    return hr;
}
