// docs/CHwPipeline.md

#include "CHwPipeline.h"
#include "CFillTessellator.h"
#include "CHwColorSource.h"
#include "CHwSurfaceRenderTarget.h"
#include "CShapeBase.h"
#include "Instrumentation.h"

// 0x7FF4E0C0A6C CHwPipeline::CHwPipeline
CHwPipeline::CHwPipeline(CHwSurfaceRenderTarget *pRenderTarget)
    : m_pRenderTarget(pRenderTarget),
      m_pDevice(pRenderTarget->GetDeviceNoRef()),
      m_dbScratch(m_rgbScratch, sizeof(m_rgbScratch)),
      m_rgItem(m_rgItemInline, ARRAYSIZE(m_rgItemInline))
{
    // The inline items' definitions are zeroed (the item constructor).
    for (int i = 3; i >= 0; i--)
        memset(&m_rgItemInline[i].oShaderDef, 0, sizeof(m_rgItemInline[i].oShaderDef));
    m_blendMode = 10;
    m_reserved1C = 0;
    m_pVBB = nullptr;
    m_pGG = nullptr;
    m_pVB = nullptr;
}

// 0x7FF4E0BD49C CHwPipeline::~CHwPipeline
CHwPipeline::~CHwPipeline()
{
    for (UINT i = 0; i < m_rgItem.GetCount(); i++)
    {
        if (m_rgItem[i].pHwColorSource)
            m_rgItem[i].pHwColorSource->Release();
    }
    if (m_pVBB)
        delete m_pVBB;
}

// 0x7FF4E0BB9F4 CHwPipeline::ReleaseExpensiveResources
// Drops the items' sources and the vertex builder, so the pipeline can be set up again (the multi-pass shaders).
void CHwPipeline::ReleaseExpensiveResources()
{
    for (UINT i = 0; i < m_rgItem.GetCount(); i++)
    {
        if (m_rgItem[i].pHwColorSource)
        {
            m_rgItem[i].pHwColorSource->Release();
            m_rgItem[i].pHwColorSource = nullptr;
        }
    }
    m_rgItem.SetCount(0);
    if (m_pVBB)
    {
        delete m_pVBB;
        m_pVBB = nullptr;
    }
    m_pGG = nullptr;
    m_pVB = nullptr;
}

// 0x7FF4E0BCEB4 CHwPipeline::SetupCompositionMode
void CHwPipeline::SetupCompositionMode(MilCompositingMode::Enum compositingMode)
{
    switch (compositingMode)
    {
    case MilCompositingMode::SourceOver:
        m_blendMode = BlendModeType::SourceOver;
        break;
    case MilCompositingMode::SourceCopy:
        m_blendMode = BlendModeType::Copy;
        break;
    case MilCompositingMode::SourceAdd:
        m_blendMode = BlendModeType::CopyAdd;
        break;
    case MilCompositingMode::SourceAlphaMultiply:
        m_blendMode = BlendModeType::AlphaMask;
        break;
    case MilCompositingMode::SourceInverseAlphaMultiply:
        m_blendMode = BlendModeType::Erase;
        break;
    case MilCompositingMode::SourceUnder:
        m_blendMode = BlendModeType::DestinationOver;
        break;
    case MilCompositingMode::SourceOverNonPremultiplied:
        m_blendMode = BlendModeType::SourceOverNonPremultiplied;
        break;
    case MilCompositingMode::SourceInverseAlphaOverNonPremultiplied:
        m_blendMode = BlendModeType::InverseAlphaMask;
        break;
    case MilCompositingMode::DCompDestinationInvert:    // PORT10: OpenDWM's
        m_blendMode = BlendModeType::DCompDestinationInvert;
        break;
    case MilCompositingMode::DCompMinBlend:             // PORT10: OpenDWM's
        m_blendMode = BlendModeType::DCompMinBlend;
        break;
    case MilCompositingMode::SourceOverNonPremultipliedColor:   // OpenDWM's (EndLayerInternal)
        m_blendMode = BlendModeType::SourceOverNonPremultipliedColor;
        break;
    default:
        m_blendMode = BlendModeType::Invert;
        break;
    }
}

// 0x7FF4E0BCED0 CHwPipeline::RealizeColorSources
// Realizes the texture sources (types 2 and 3); constants, component and colour-transform sources need nothing.
HRESULT CHwPipeline::RealizeColorSources()
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_rgItem.GetCount(); i++)
    {
        CHwColorSource *pSource = m_rgItem[i].pHwColorSource;
        if (!pSource)
            continue;

        int type = pSource->GetSourceType();
        if (type == CHwColorSource::Constant)
            continue;
        if (type <= CHwColorSource::Constant)
        {
            hr = MILERR_INTERNALERROR;
            DoStackCapture(hr, 298);
            return hr;
        }
        if (type <= (CHwColorSource::Constant | CHwColorSource::Texture))
        {
            hr = pSource->Realize();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 290);
                return hr;
            }
            continue;
        }
        if (type != CHwColorSource::Programmatic && type != CHwColorSource::ColorTransform)
        {
            hr = MILERR_INTERNALERROR;
            DoStackCapture(hr, 298);
            return hr;
        }
    }
    return hr;
}

// 0x7FF4E0C09B8 CHwPipeline::Execute
// With a vertex buffer already filled, sends the states and draws it. Otherwise has the geometry generator send the
// geometry into the vertex builder, which realizes the sources, sends the states and draws as it flushes.
HRESULT CHwPipeline::Execute()
{
    HRESULT hr;

    if (m_pVB)
    {
        hr = SendDeviceStates(m_pVB);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 106);
            goto Cleanup;
        }
        hr = m_pVB->DrawPrimitive(m_pDevice);
        if (FAILED(hr))
            DoStackCapture(hr, 107);
        goto Cleanup;
    }

    hr = m_pVBB->BeginBuilding();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 120);
        goto Cleanup;
    }
    hr = m_pGG->SendGeometry(m_pVBB);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 123);
        goto Cleanup;
    }
    if (hr == S_NOTHING_TO_FILL)
    {
        // Nothing inside: only the outside geometry (if any) is drawn.
        hr = S_OK;
        if (!m_pVBB->HasOutsideBounds())
            goto Cleanup;
    }
    hr = m_pVBB->FlushInternal(&m_pVB);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 135);
        goto Cleanup;
    }
    if (m_pVBB)
        delete m_pVBB;
    m_pVBB = nullptr;

Cleanup:
    if (m_pVBB)
        delete m_pVBB;
    m_pVBB = nullptr;
    return hr;
}
