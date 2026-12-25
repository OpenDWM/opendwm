// docs/CHwPipelineBuilder.md

#include "CHwPipelineBuilder.h"
#include "CD3DDeviceLevel1.h"
#include "CFillTessellator.h"
#include "CHwBitmapColorSource.h"
#include "CHwBrushContext.h"
#include "CHwColorComponentSource.h"
#include "CHwColorTransformColorSource.h"
#include "CHwConstantColorSource.h"
#include "CHwPipeline.h"
#include "IMILEffectList.h"
#include "Instrumentation.h"

const GUID CLSID_MILEffectAlphaScale = { 0x00000520, 0xA8F2, 0x4877, { 0xBA, 0x0A, 0xFD, 0x2B, 0x66, 0x45, 0xFB, 0x94 } };
const GUID CLSID_MILEffectAlphaMask = { 0x00000521, 0xA8F2, 0x4877, { 0xBA, 0x0A, 0xFD, 0x2B, 0x66, 0x45, 0xFB, 0x94 } };
const GUID CLSID_MILEffectColorTransform = { 0x00000522, 0xA8F2, 0x4877, { 0xBA, 0x0A, 0xFD, 0x2B, 0x66, 0x45, 0xFB, 0x94 } };

// 0x7FF4E0C0CCC CHwPipelineBuilder::CHwPipelineBuilder
// The type is not stored (m_eMultiplyType is set by InitializePipelineMembers).
CHwPipelineBuilder::CHwPipelineBuilder(CHwPipeline *pPipeline, HwPipeline::Type type) : m_pHP(pPipeline)
{
    UNREFERENCED_PARAMETER(type);
    m_fShaderItems = TRUE;
    m_mvfIn = MILVFAttrNone;
    m_mvfGenerated = MILVFAttrNone;
    m_fAntiAliasUsed = false;
    m_iCurrentSampler = -1;
    m_iCurrentStage = -1;
    m_eMultiplyType = -1;
    m_iAlphaMultiplyOkayAtItem = -1;
    m_iLastAlphaScalableItem = -1;
    m_iAntiAliasingPiggybackedByItem = -1;
}

// 0x7FF4E0BB89C CHwPipelineBuilder::InitializePipelineMembers
void CHwPipelineBuilder::InitializePipelineMembers(MilCompositingMode::Enum compositingMode,
                                                   const IGeometryGenerator *pGeometryGenerator)
{
    if (compositingMode == MilCompositingMode::SourceOverNonPremultiplied ||
        compositingMode == MilCompositingMode::SourceInverseAlphaOverNonPremultiplied ||
        compositingMode == MilCompositingMode::SourceOverNonPremultipliedColor)     // OpenDWM's (EndLayerInternal)
        m_eMultiplyType = HwPipelineMultiplyType::NonPremultiplied;
    else
        m_eMultiplyType = HwPipelineMultiplyType::Premultiplied;
    ULONG mvfIn;
    pGeometryGenerator->GetPerVertexDataType(mvfIn);
    m_mvfIn = mvfIn;
    m_mvfAvailable = ~(WORD)m_mvfIn & (MILVFAttrXYZ | MILVFAttrDiffuse | MILVFAttrUV4);
}

// 0x7FF4E0BB8F4 CHwPipelineBuilder::SendPipelineOperations
HRESULT CHwPipelineBuilder::SendPipelineOperations(IHwPrimaryColorSource *pPrimarySource,
                                                   const IMILEffectList *pEffects,
                                                   const CHwBrushContext *pEffectContext,
                                                   IGeometryGenerator *pGeometryGenerator)
{
    HRESULT hr = pPrimarySource->SendOperations(this);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 141);
        return hr;
    }
    if (pEffects)
    {
        hr = ProcessEffectList(pEffects, pEffectContext);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 146);
            return hr;
        }
    }
    hr = pGeometryGenerator->SendGeometryModifiers(this);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 149);
        return hr;
    }
    hr = SendLighting();
    if (FAILED(hr))
        DoStackCapture(hr, 152);
    return hr;
}

// 0x7FF4E0B44A8 (folded: an S_OK body, the binary calls it at CFillTessellator::SendGeometryModifiers' address)
// The lighting operations (WPF, guess: name); no lighting is sent in the 2-D pipeline.
HRESULT CHwPipelineBuilder::SendLighting()
{
    return S_OK;
}

// 0x7FF4E0BFFC0 CHwPipelineBuilder::ChooseVertexBuilder
HRESULT CHwPipelineBuilder::ChooseVertexBuilder(CHwVertexBuffer::Builder **ppVertexBuilder)
{
    HRESULT hr = CHwVertexBuffer::Builder::Create(m_mvfIn, m_mvfIn | m_mvfGenerated,
                                                  m_fAntiAliasUsed ? MILVFAttrDiffuse : MILVFAttrNone, m_pHP,
                                                  m_pHP->GetDevice(), m_pHP->GetDispenser(), ppVertexBuilder);
    if (FAILED(hr))
        DoStackCapture(hr, 582);
    return hr;
}

// 0x7FF4E0BD68C CHwPipelineBuilder::SetupVertexBuilder
// Creates the vertex builder and has every item's source map itself into it. When the geometry supplies texture
// coordinates the sources map without a builder (the shader transforms the coordinates).
HRESULT CHwPipelineBuilder::SetupVertexBuilder(CHwVertexBuffer::Builder **ppVertexBuilder)
{
    UINT line;
    HRESULT hr = ChooseVertexBuilder(ppVertexBuilder);
    if (FAILED(hr))
    {
        line = 826;
        goto Error;
    }

    {
        CHwVertexBuffer::Builder *pVBB = *ppVertexBuilder;
        if (m_mvfIn & MILVFAttrUV1)
            pVBB = nullptr;

        if (m_fShaderItems)
        {
            for (UINT i = 0; i < m_pHP->GetNumPipelineItems(); i++)
            {
                HwPipelineItem &item = m_pHP->GetItem(i);
                if (item.pHwColorSource && item.mvfaSourceLocation != MILVFAttrNone)
                {
                    hr = item.pHwColorSource->SendVertexMapping(pVBB, item.mvfaSourceLocation);
                    if (FAILED(hr))
                    {
                        line = 858;
                        goto Error;
                    }
                }
            }
        }
        else
        {
            for (UINT i = 0; i < m_pHP->GetNumPipelineItems(); i++)
            {
                HwPipelineItem &item = m_pHP->GetItem(i);
                if (item.pHwColorSource)
                {
                    hr = item.pHwColorSource->SendVertexMapping(pVBB, item.FixedFunctionSourceLocation());
                    if (FAILED(hr))
                    {
                        line = 847;
                        goto Error;
                    }
                }
            }
        }
    }

    hr = (*ppVertexBuilder)->FinalizeMappings();
    if (SUCCEEDED(hr))
        return hr;
    line = 864;

Error:
    DoStackCapture(hr, line);
    if (*ppVertexBuilder)
        delete *ppVertexBuilder;
    *ppVertexBuilder = nullptr;
    return hr;
}

// 0x7FF4E0D4C40 CHwPipelineBuilder::Mul_BlendColors
HRESULT CHwPipelineBuilder::Mul_BlendColors(CHwColorComponentSource *pComponent)
{
    HRESULT hr = Mul_BlendColorsInternal(pComponent);
    if (FAILED(hr))
        DoStackCapture(hr, 900);
    return hr;
}

// 0x7FF4E15D7A0 CHwPipelineBuilder::CheckForBlendAlreadyPresentAtAALocation
// Whether the coverage still needs a blend item: only when no item took the diffuse location after the alpha
// multiply point; an item there that is not the anti-aliasing one is an error.
HRESULT CHwPipelineBuilder::CheckForBlendAlreadyPresentAtAALocation(bool *pfBlendPresent)
{
    HRESULT hr = S_OK;
    *pfBlendPresent = false;
    if (m_iAntiAliasingPiggybackedByItem < m_iAlphaMultiplyOkayAtItem)
    {
        if (m_iAntiAliasingPiggybackedByItem == -1)
        {
            *pfBlendPresent = true;
        }
        else
        {
            hr = E_NOTIMPL;
            DoStackCapture(hr, 789);
        }
    }
    return hr;
}

// 0x7FF4E15D7DC CHwPipelineBuilder::Set_AAColorSource
// Called by the geometry generators that put the coverage in the diffuse colour.
HRESULT CHwPipelineBuilder::Set_AAColorSource(CHwColorComponentSource *pComponent)
{
    bool fNeedBlend = true;
    HRESULT hr = CheckForBlendAlreadyPresentAtAALocation(&fNeedBlend);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 934);
        return hr;
    }
    if (fNeedBlend)
    {
        hr = Mul_BlendColorsInternal(pComponent);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 938);
            return hr;
        }
    }
    m_fAntiAliasUsed = true;
    return hr;
}

// 0x7FF4E0D7FF0 CHwPipelineBuilder::TryToMultiplyConstantAlphaToExistingStage
// Folds a constant alpha into an earlier item: the last alpha-scalable source after the multiply point scales its
// alpha, or the last constant colour after it is wrapped in an alpha-scalable source. An alpha of 1 needs nothing.
bool CHwPipelineBuilder::TryToMultiplyConstantAlphaToExistingStage(const CHwConstantAlphaColorSource *pAlpha)
{
    float flAlpha = pAlpha->GetAlpha();
    int cItems = (int)m_pHP->GetNumPipelineItems();

    if (flAlpha == 1.0f)
        return true;

    if (m_iAlphaMultiplyOkayAtItem >= cItems)
        return false;

    if (m_iLastAlphaScalableItem >= m_iAlphaMultiplyOkayAtItem)
    {
        m_pHP->GetItem(m_iLastAlphaScalableItem).pHwColorSource->AlphaScale(flAlpha);
        return true;
    }

    int iItem = cItems - 1;
    CHwConstantColorSource *pConstant = nullptr;
    for (;;)
    {
        if (iItem < m_iAlphaMultiplyOkayAtItem)
            return false;
        CHwColorSource *pSource = m_pHP->GetItem(iItem).pHwColorSource;
        if (pSource && (pSource->GetSourceType() & CHwColorSource::Constant))
        {
            pConstant = static_cast<CHwConstantColorSource *>(pSource);
            break;
        }
        iItem--;
    }

    CHwConstantAlphaScalableColorSource *pScalable = nullptr;
    bool fDone = false;
    HRESULT hr = CHwConstantAlphaScalableColorSource::Create(m_pHP->GetDevice(), flAlpha, pConstant,
                                                             m_pHP->GetDispenser(), &pScalable);
    if (SUCCEEDED(hr))
    {
        // The new source takes the item's place (and the creation reference).
        m_pHP->GetItem(iItem).pHwColorSource = pScalable;
        pConstant->Release();
        pScalable->ResetForPipelineReuse();
        pScalable = nullptr;
        m_iLastAlphaScalableItem = iItem;
        fDone = true;
    }
    else
    {
        DoStackCapture(hr, 708);
    }
    if (pScalable)
        pScalable->Release();
    return hr == S_OK && fDone;
}

// 0x7FF4E15D3F0 CHwPipelineBuilder::Set_BumpMap
HRESULT CHwPipelineBuilder::Set_BumpMap(CHwTexturedColorSource *pBumpMap)
{
    UNREFERENCED_PARAMETER(pBumpMap);
    DoStackCapture(E_NOTIMPL, 186);
    return E_NOTIMPL;
}

// 0x7FF4E15D414 CHwPipelineBuilder::Mul_AlphaMask
HRESULT CHwPipelineBuilder::Mul_AlphaMask(CHwTexturedColorSource *pAlphaMask)
{
    UNREFERENCED_PARAMETER(pAlphaMask);
    DoStackCapture(E_NOTIMPL, 212);
    return E_NOTIMPL;
}

// 0x7FF4E0D7B34 CHwPipelineBuilder::ProcessEffectList
HRESULT CHwPipelineBuilder::ProcessEffectList(const IMILEffectList *pEffects, const CHwBrushContext *pEffectContext)
{
    UINT cEffects = 0;
    HRESULT hr = pEffects->GetCount(&cEffects);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 284);
        return hr;
    }

    for (UINT i = 0; i < cEffects; i++)
    {
        CLSID clsid;
        UINT cbParams;
        UINT cResources;
        hr = pEffects->GetCLSID(i, &clsid);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 294);
            return hr;
        }
        hr = pEffects->GetParameterSize(i, &cbParams);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 295);
            return hr;
        }
        hr = pEffects->GetResourceCount(i, &cResources);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 296);
            return hr;
        }

        if (clsid == CLSID_MILEffectAlphaScale)
        {
            hr = ProcessAlphaScaleEffect(pEffects, i, cbParams, cResources);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 303);
                return hr;
            }
        }
        else if (clsid == CLSID_MILEffectAlphaMask)
        {
            hr = ProcessAlphaMaskEffect(pEffectContext, pEffects, i, cbParams, cResources);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 311);
                return hr;
            }
        }
        else if (clsid == CLSID_MILEffectColorTransform)
        {
            hr = ProcessColorTransformEffect(pEffects, i, cbParams, cResources);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 318);
                return hr;
            }
        }
        else
        {
            hr = WINCODEC_ERR_UNSUPPORTEDOPERATION;
            DoStackCapture(hr, 322);
            return hr;
        }
    }
    return hr;
}

// 0x7FF4E0D7C68 CHwPipelineBuilder::ProcessAlphaScaleEffect
// One float in [0, 1] and no resources.
HRESULT CHwPipelineBuilder::ProcessAlphaScaleEffect(const IMILEffectList *pEffects, UINT uIndex, UINT cbParams,
                                                    UINT cResources)
{
    HRESULT hr;
    CHwConstantAlphaScalableColorSource *pAlpha = nullptr;

    if (cbParams != sizeof(float))
    {
        hr = WINCODEC_ERR_UNSUPPORTEDOPERATION;
        DoStackCapture(hr, 363);
        return hr;
    }
    if (cResources != 0)
    {
        hr = WINCODEC_ERR_UNSUPPORTEDOPERATION;
        DoStackCapture(hr, 368);
        return hr;
    }

    float flAlpha;
    hr = pEffects->GetParameters(uIndex, sizeof(flAlpha), &flAlpha);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 371);
        return hr;
    }
    if (flAlpha < 0.0f || flAlpha > 1.0f)
    {
        hr = WINCODEC_ERR_UNSUPPORTEDOPERATION;
        DoStackCapture(hr, 375);
        return hr;
    }

    hr = CHwConstantAlphaScalableColorSource::Create(m_pHP->GetDevice(), flAlpha, nullptr, m_pHP->GetDispenser(),
                                                     &pAlpha);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 384);
    }
    else
    {
        hr = Mul_ConstAlpha(pAlpha);
        if (FAILED(hr))
            DoStackCapture(hr, 386);
    }
    if (pAlpha)
        pAlpha->Release();
    return hr;
}

// 0x7FF4E15D438 CHwPipelineBuilder::ProcessAlphaMaskEffect
// A 64-byte bitmap-to-X-space matrix and one bitmap: the bitmap is realized as a texture whose alpha multiplies the
// pipeline's colour.
HRESULT CHwPipelineBuilder::ProcessAlphaMaskEffect(const CHwBrushContext *pEffectContext,
                                                   const IMILEffectList *pEffects, UINT uIndex, UINT cbParams,
                                                   UINT cResources)
{
    HRESULT hr;
    UINT line;
    IUnknown *pResource = nullptr;
    IMILBitmapSource *pBitmap = nullptr;
    CHwTexturedColorSource *pMask = nullptr;

    if (cbParams != sizeof(CMatrix<CoordinateSpace::RealizationSampling, CoordinateSpace::BaseSampling>))
    {
        hr = WINCODEC_ERR_UNSUPPORTEDOPERATION;
        line = 437;
        goto Error;
    }
    if (cResources != 1)
    {
        hr = WINCODEC_ERR_UNSUPPORTEDOPERATION;
        line = 442;
        goto Error;
    }

    {
        CMatrix<CoordinateSpace::RealizationSampling, CoordinateSpace::BaseSampling> matBitmapToWorld;
        hr = pEffects->GetParameters(uIndex, sizeof(matBitmapToWorld), &matBitmapToWorld);
        if (FAILED(hr))
        {
            line = 445;
            goto Error;
        }
        hr = pEffects->GetResources(uIndex, 1, &pResource);
        if (FAILED(hr))
        {
            line = 447;
            goto Error;
        }
        hr = pResource->QueryInterface(IID_IMILBitmapSource, (void **)&pBitmap);
        if (FAILED(hr))
        {
            line = 450;
            goto Error;
        }

        CMultiOutSpaceMatrix<CoordinateSpace::RealizationSampling> matBitmapToSample;
        BitmapToXSpaceTransform matBitmapToXSpace;
        CDelayComputedBounds<CoordinateSpace::RealizationSampling> rcRealizationBounds;
        pEffectContext->GetRealizationBoundsAndTransforms(matBitmapToWorld, matBitmapToSample, matBitmapToXSpace,
                                                          rcRealizationBounds);

        CHwBitmapColorSource::CacheContextParameters oContextCacheParameters(
            MilBitmapInterpolationMode::Linear, pEffectContext->GetPrefilterEnable(),
            pEffectContext->GetFormat(), pEffectContext->GetRenderTargetHasAlpha(),
            pEffectContext->GetColorSpace(), pEffectContext->GetDisplayId(), MilBitmapWrapMode::Extend);

        hr = CHwBitmapColorSource::DeriveFromBitmapAndContext(
            m_pHP->GetDevice(), pBitmap, nullptr, nullptr, rcRealizationBounds, &matBitmapToSample,
            &matBitmapToXSpace, pEffectContext->GetPrefilterThreshold(), pEffectContext->GetCanFallback(), nullptr,
            nullptr, oContextCacheParameters, &pMask);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 479);
            goto Cleanup;
        }
    }

    hr = Mul_AlphaMask(pMask);
    if (SUCCEEDED(hr))
        goto Cleanup;
    line = 481;

Error:
    DoStackCapture(hr, line);

Cleanup:
    if (pResource)
        pResource->Release();
    if (pBitmap)
        pBitmap->Release();
    if (pMask)
        pMask->Release();
    return hr;
}

// 0x7FF4E15D6A8 CHwPipelineBuilder::ProcessColorTransformEffect
// A 100-byte MilColorTransform and no resources: the device's colour-transform source takes it.
HRESULT CHwPipelineBuilder::ProcessColorTransformEffect(const IMILEffectList *pEffects, UINT uIndex, UINT cbParams,
                                                        UINT cResources)
{
    HRESULT hr;
    CHwColorTransformColorSource *pTransform = nullptr;

    if (cbParams != sizeof(MilColorTransform))
    {
        hr = WINCODEC_ERR_UNSUPPORTEDOPERATION;
        DoStackCapture(hr, 524);
        return hr;
    }
    if (cResources != 0)
    {
        hr = WINCODEC_ERR_UNSUPPORTEDOPERATION;
        DoStackCapture(hr, 529);
        return hr;
    }

    MilColorTransform transform;
    hr = pEffects->GetParameters(uIndex, sizeof(transform), &transform);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 532);
        return hr;
    }

    hr = m_pHP->GetDevice()->GetHwColorTransform(transform, &pTransform);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 535);
    }
    else
    {
        hr = TransformColor(pTransform);
        if (FAILED(hr))
            DoStackCapture(hr, 537);
    }
    if (pTransform)
        pTransform->Release();
    return hr;
}
