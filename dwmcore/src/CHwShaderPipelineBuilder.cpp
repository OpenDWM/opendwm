// docs/CHwShaderPipelineBuilder.md

#include "CHwShaderPipelineBuilder.h"
#include "CHwColorComponentSource.h"
#include "CHwColorTransformColorSource.h"
#include "CHwConstantColorSource.h"
#include "CHwPipelineShader.h"
#include "CHwShaderPipeline.h"
#include "CHwSurfaceRenderTarget.h"
#include "CHwTexturedColorSource.h"
#include "Instrumentation.h"

static ShaderFunctionDefinition MakeDefinition(UINT lightingSetup, UINT mapInputData, UINT transformData,
                                               UINT expandData, UINT calculateColor, UINT transformColor,
                                               UINT translateColorSpace, UINT multiplyResult)
{
    ShaderFunctionDefinition def;
    def.LightingSetup = lightingSetup;
    def.MapInputData = mapInputData;
    def.TransformData = transformData;
    def.ExpandData = expandData;
    def.CalculateColor = calculateColor;
    def.TransformColor = transformColor;
    def.TranslateColorSpace = translateColorSpace;
    def.MultiplyResult = multiplyResult;
    return def;
}

// 0x7FF4E0C0C9C CHwShaderPipelineBuilder::CHwShaderPipelineBuilder
CHwShaderPipelineBuilder::CHwShaderPipelineBuilder(CHwShaderPipeline *pShaderPipeline)
    : CHwPipelineBuilder(pShaderPipeline, HwPipeline::Shader), m_pShaderPipeline(pShaderPipeline)
{
}

// 0x7FF4E0BCC9C CHwShaderPipelineBuilder::Setup
// The first item transforms the geometry (2-D, or the 3-D world-view-projection); then the brush, the effects and
// the geometry add theirs.
HRESULT CHwShaderPipelineBuilder::Setup(bool f2D, MilCompositingMode::Enum compositingMode,
                                        IGeometryGenerator *pGeometryGenerator, IHwPrimaryColorSource *pPrimarySource,
                                        const IMILEffectList *pEffects, const CHwBrushContext *pEffectContext)
{
    m_uNextVertexRegister = 0;
    m_uNextPixelRegister = c_uPixelShaderRegisterFlag;
    InitializePipelineMembers(compositingMode, pGeometryGenerator);
    m_f2D = f2D;

    ShaderFunctionDefinition def;
    if (f2D)
        def = MakeDefinition(VertexLightingSetup::TransformWorld2DByMatrix4x4, 0, 0, 0, 0, 0, 0, 0);
    else
        def = MakeDefinition(VertexLightingSetup::Get3DTransforms, 0, 0, 0, 0, 0, 0, 0);

    HRESULT hr = AddShaderPipelineItem(nullptr, -1, MILVFAttrNone, def);
    if (FAILED(hr))
    {
        DoStackCapture(hr, f2D ? 99 : 138);
        return hr;
    }
    // The transform's registers are known (vertex register 0 and on); the handles are not kept.
    UINT rgHandles[8];
    GetShaderParameterHandles(def, f2D ? 1 : 2, rgHandles, 0, nullptr);

    hr = SendPipelineOperations(pPrimarySource, pEffects, pEffectContext, pGeometryGenerator);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 159);
        return hr;
    }
    FinalizeOperations(compositingMode);
    return hr;
}

// 0x7FF4E0BCDFC CHwShaderPipelineBuilder::FinalizeOperations
// SourceOver becomes SourceCopy when nothing in the pipeline can be transparent (no anti-aliasing, every item
// opaque). A Z the geometry does not supply is generated.
void CHwShaderPipelineBuilder::FinalizeOperations(MilCompositingMode::Enum compositingMode)
{
    if (compositingMode == MilCompositingMode::SourceOver && !m_fAntiAliasUsed)
    {
        bool fOpaque = true;
        for (int i = (int)m_pShaderPipeline->GetNumPipelineItems(); i != 0;)
        {
            i--;
            const HwPipelineItem &item = m_pShaderPipeline->GetItem(i);
            if (GetTransparencyEffect(item.oShaderDef) == TransparencyEffect::BlendsColorSource)
                continue;
            if (GetTransparencyEffect(item.oShaderDef) == TransparencyEffect::HasTransparency ||
                (item.pHwColorSource && !item.pHwColorSource->IsOpaque()))
            {
                fOpaque = false;
                break;
            }
        }
        if (fOpaque)
            compositingMode = MilCompositingMode::SourceCopy;
    }

    if (m_mvfAvailable & MILVFAttrZ)
    {
        m_mvfGenerated |= MILVFAttrZ;
        m_mvfAvailable &= ~MILVFAttrZ;
    }
    m_pShaderPipeline->SetupCompositionMode(compositingMode);
}

// 0x7FF4E0BD770 CHwShaderPipelineBuilder::AddShaderPipelineItem
HRESULT CHwShaderPipelineBuilder::AddShaderPipelineItem(CHwColorSource *pSource, int iSampler,
                                                        MilVertexFormatAttribute mvfaSourceLocation,
                                                        ShaderFunctionDefinition oDefinition)
{
    HwPipelineItem *pItem = nullptr;
    HRESULT hr = m_pHP->m_rgItem.AddMultiple(1, &pItem);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1064);
        return hr;
    }

    m_iCurrentStage++;
    pItem->dwStage = m_iCurrentStage;
    pItem->pHwColorSource = pSource;
    pItem->dwSampler = iSampler;
    pItem->oShaderDef = oDefinition;
    pItem->mvfaSourceLocation = mvfaSourceLocation;
    if (pItem->pHwColorSource)
    {
        pItem->pHwColorSource->AddRef();
        pItem->pHwColorSource->ResetForPipelineReuse();
    }

    MilVertexFormat mvfa = pItem->mvfaSourceLocation;
    if (mvfa & m_mvfAvailable)
    {
        m_mvfGenerated |= mvfa;
        m_mvfAvailable &= ~mvfa;
    }
    return hr;
}

// 0x7FF4E0BCB80 CHwShaderPipelineBuilder::GetShaderParameterHandles
// Gives each constant of the definition's fragments the next registers (one per float4: 1 for types 0-3, 2 for
// type 4, 4 for the others) and returns the first register of each, vertex and pixel side apart. The counts are
// not checked (the callers' arrays are large enough).
void CHwShaderPipelineBuilder::GetShaderParameterHandles(ShaderFunctionDefinition oDefinition, UINT cVertexHandles,
                                                         UINT *rgVertexHandles, UINT cPixelHandles,
                                                         UINT *rgPixelHandles)
{
    UNREFERENCED_PARAMETER(cVertexHandles);
    UNREFERENCED_PARAMETER(cPixelHandles);

    UINT iHandle = 0;
    for (UINT uStage = 0; uStage < 4; uStage++)
    {
        const VertexShaderFunction *pFunction = GetVertexShaderFunction(uStage, oDefinition.rgVertex[uStage]);
        for (UINT i = 0; i < pFunction->cConstants; i++)
        {
            if (rgVertexHandles)
                rgVertexHandles[iHandle] = m_uNextVertexRegister;
            UINT uType = pFunction->rgConstants[i].uType;
            m_uNextVertexRegister += uType <= 3 ? 1 : uType == 4 ? 2 : 4;
            iHandle++;
        }
    }

    iHandle = 0;
    for (UINT uStage = 0; uStage < 4; uStage++)
    {
        const PixelShaderFunction *pFunction = GetPixelShaderFunction(uStage, oDefinition.rgPixel[uStage]);
        for (UINT i = 0; i < pFunction->cConstants; i++)
        {
            if (rgPixelHandles)
                rgPixelHandles[iHandle] = m_uNextPixelRegister;
            UINT uType = pFunction->rgConstants[i].uType;
            m_uNextPixelRegister += uType <= 3 ? 1 : uType == 4 ? 2 : 4;
            iHandle++;
        }
    }
}

// 0x7FF4E0EC100 CHwShaderPipelineBuilder::Set_Constant
// A 2-D primitive whose diffuse is free carries the colour in its vertices; otherwise the colour is a pixel constant.
HRESULT CHwShaderPipelineBuilder::Set_Constant(CHwConstantColorSource *pConstant)
{
    HRESULT hr;
    if ((m_mvfAvailable & MILVFAttrDiffuse) && m_f2D)
    {
        ShaderFunctionDefinition def = MakeDefinition(
            0, VertexMapInputData::SetStageColorToInputDiffuse, 0, VertexExpandData::MoveColorToInterpolator,
            PixelCalculateColor::MoveInterpolatorToColor, 0, 0,
            m_eMultiplyType == HwPipelineMultiplyType::Premultiplied ? PixelMultiplyResult::MultiplyPremultiplied
                                                                     : PixelMultiplyResult::MultiplyNonPremultiplied);
        hr = AddShaderPipelineItem(pConstant, -1, MILVFAttrDiffuse, def);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 465);
            return hr;
        }
        m_iAntiAliasingPiggybackedByItem = m_pHP->GetNumPipelineItems() - 1;
        GetShaderParameterHandles(def, 0, nullptr, 0, nullptr);
    }
    else
    {
        ShaderFunctionDefinition def = MakeDefinition(0, 0, 0, 0, PixelCalculateColor::SetColorValue, 0, 0,
                                                      PixelMultiplyResult::MultiplyPremultiplied);
        hr = AddShaderPipelineItem(pConstant, -1, MILVFAttrNone, def);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 513);
            return hr;
        }
        UINT rgPixelHandles[8];
        GetShaderParameterHandles(def, 0, nullptr, 1, rgPixelHandles);
        pConstant->m_hParameter = rgPixelHandles[0];
    }
    m_iAlphaMultiplyOkayAtItem = m_pHP->GetNumPipelineItems() - 1;
    return hr;
}

// 0x7FF4E0BDBB8 CHwShaderPipelineBuilder::Set_Texture
// Sampled (or super-sampled) through the texture coordinates; drawn opaque when the source asks for it or is
// opaque; converted when its colour space is not the target's.
HRESULT CHwShaderPipelineBuilder::Set_Texture(CHwTexturedColorSource *pTexture)
{
    UINT transformColor = PixelTransformColor::None;
    if ((pTexture->m_sourceModifications & MilSourceModification::RemoveAlpha) || pTexture->IsOpaque())
        transformColor = PixelTransformColor::MakeOpaque;

    UINT translateColorSpace = PixelTranslateColorSpace::None;
    ColorSpace colorSpace = pTexture->m_colorSpace;
    if (colorSpace != m_pShaderPipeline->GetRenderTarget()->GetColorSpace())
    {
        if (colorSpace == ColorSpace_sRGB)
            translateColorSpace = PixelTranslateColorSpace::sRGBToscRGB;
        else if (colorSpace == ColorSpace_scRGB)
            translateColorSpace = PixelTranslateColorSpace::scRGBTosRGB;
    }

    // Super-sampled only with a positive step in both directions (a NaN step is not).
    UINT expandData, calculateColor;
    if (pTexture->m_vecSuperSampleStep.x > 0.0f && pTexture->m_vecSuperSampleStep.y > 0.0f)
    {
        expandData = VertexExpandData::ExpandUVToSuperSampleUV;
        calculateColor = PixelCalculateColor::SuperSampleTexture;
    }
    else
    {
        expandData = VertexExpandData::MoveUVToInterpolator;
        calculateColor = PixelCalculateColor::SampleTexture;
    }

    ShaderFunctionDefinition def = MakeDefinition(0, VertexMapInputData::SetStageUVToInputUV,
                                                  (m_mvfIn & MILVFAttrUV1) ? VertexTransformData::TransformStageUV
                                                                           : VertexTransformData::None,
                                                  expandData, calculateColor, transformColor, translateColorSpace,
                                                  PixelMultiplyResult::MultiplyPremultiplied);
    HRESULT hr = Mul_TextureInternal(pTexture, def);
    if (FAILED(hr))
        DoStackCapture(hr, 392);
    else
        m_iAlphaMultiplyOkayAtItem = m_pHP->GetNumPipelineItems() - 1;
    return hr;
}

// 0x7FF4E0BCA80 CHwShaderPipelineBuilder::Mul_TextureInternal
// The next sampler; the texture coordinate is the geometry's UV0 when it has one, else the sampler's own. The
// texture's UV transform and super-sample step registers are noted in the source.
HRESULT CHwShaderPipelineBuilder::Mul_TextureInternal(CHwTexturedColorSource *pTexture,
                                                      ShaderFunctionDefinition oDefinition)
{
    int iSampler = ++m_iCurrentSampler;
    UINT mvfaLocation = MILVFAttrUV1;
    if (!(m_mvfIn & MILVFAttrUV1))
        mvfaLocation = ((WORD)(0x100 << (iSampler + 1)) - 1) & 0xFF00;

    HRESULT hr = AddShaderPipelineItem(pTexture, iSampler, (MilVertexFormatAttribute)mvfaLocation, oDefinition);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 825);
        return hr;
    }

    UINT rgVertexHandles[8];
    UINT cHandles = 0;
    UINT *phTransform = nullptr;
    UINT *phSuperSampleStep = nullptr;
    if (oDefinition.TransformData != VertexTransformData::None)
    {
        phTransform = &rgVertexHandles[0];
        cHandles = 1;
    }
    if (oDefinition.ExpandData == VertexExpandData::ExpandUVToSuperSampleUV)
        phSuperSampleStep = &rgVertexHandles[cHandles++];
    GetShaderParameterHandles(oDefinition, cHandles, rgVertexHandles, 0, nullptr);
    if (phTransform)
        pTexture->m_hTextureTransform = *phTransform;
    if (phSuperSampleStep)
        pTexture->m_hSuperSampleStep = *phSuperSampleStep;
    return hr;
}

// 0x7FF4E0D4220 CHwShaderPipelineBuilder::Mul_BlendColorsInternal
// The vertex diffuse (the coverage) multiplies the colour.
HRESULT CHwShaderPipelineBuilder::Mul_BlendColorsInternal(CHwColorComponentSource *pComponent)
{
    ShaderFunctionDefinition def = MakeDefinition(
        0, VertexMapInputData::SetStageColorToInputDiffuse, 0, VertexExpandData::MoveColorToInterpolator,
        PixelCalculateColor::MoveInterpolatorToColor, 0, 0,
        m_eMultiplyType == HwPipelineMultiplyType::Premultiplied ? PixelMultiplyResult::MultiplyPremultiplied
                                                                 : PixelMultiplyResult::MultiplyNonPremultiplied);
    HRESULT hr = AddShaderPipelineItem(pComponent, -1, MILVFAttrDiffuse, def);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 933);
        return hr;
    }
    GetShaderParameterHandles(def, 0, nullptr, 0, nullptr);
    return hr;
}

// 0x7FF4E0D7E90 CHwShaderPipelineBuilder::Mul_ConstAlpha
// Folded into an earlier item when possible; else carried by the vertex diffuse (a 2-D primitive with the diffuse
// free) or a pixel constant multiplying the alpha.
HRESULT CHwShaderPipelineBuilder::Mul_ConstAlpha(CHwConstantAlphaColorSource *pAlpha)
{
    HRESULT hr = S_OK;
    float flAlpha = pAlpha->GetAlpha();
    CHwConstantAlphaScalableColorSource *pScalable = nullptr;

    if (TryToMultiplyConstantAlphaToExistingStage(pAlpha))
        return hr;

    if ((m_mvfAvailable & MILVFAttrDiffuse) && m_f2D)
    {
        ShaderFunctionDefinition def = MakeDefinition(
            0, VertexMapInputData::SetStageColorToInputDiffuse, 0, VertexExpandData::MoveColorToInterpolator,
            PixelCalculateColor::MoveInterpolatorToColor, 0, 0,
            m_eMultiplyType == HwPipelineMultiplyType::Premultiplied ? PixelMultiplyResult::MultiplyPremultiplied
                                                                     : PixelMultiplyResult::MultiplyNonPremultiplied);
        hr = CHwConstantAlphaScalableColorSource::Create(m_pHP->GetDevice(), flAlpha, nullptr, m_pHP->GetDispenser(),
                                                         &pScalable);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 617);
        }
        else
        {
            hr = AddShaderPipelineItem(pScalable, -1, MILVFAttrDiffuse, def);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 622);
            }
            else
            {
                m_iAntiAliasingPiggybackedByItem = m_pHP->GetNumPipelineItems() - 1;
                GetShaderParameterHandles(def, 0, nullptr, 0, nullptr);
            }
        }
    }
    else
    {
        ShaderFunctionDefinition def = MakeDefinition(
            0, 0, 0, 0, PixelCalculateColor::SetColorValue, 0, 0,
            m_eMultiplyType == HwPipelineMultiplyType::NonPremultiplied
                ? PixelMultiplyResult::MultiplyAlphaOnlyNonPremultiplied
                : PixelMultiplyResult::MultiplyAlphaOnlyPremultiplied);
        hr = AddShaderPipelineItem(pAlpha, -1, MILVFAttrNone, def);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 678);
            return hr;
        }
        UINT rgPixelHandles[8];
        GetShaderParameterHandles(def, 0, nullptr, 1, rgPixelHandles);
        pAlpha->m_hAlphaScaleRegister = rgPixelHandles[0];
    }

    if (pScalable)
        pScalable->Release();
    return hr;
}

// 0x7FF4E15FE34 CHwShaderPipelineBuilder::Mul_AlphaMask
// The texture's alpha multiplies the colour.
HRESULT CHwShaderPipelineBuilder::Mul_AlphaMask(CHwTexturedColorSource *pAlphaMask)
{
    ShaderFunctionDefinition def = MakeDefinition(0, VertexMapInputData::SetStageUVToInputUV,
                                                  (m_mvfIn & MILVFAttrUV1) ? VertexTransformData::TransformStageUV
                                                                           : VertexTransformData::None,
                                                  VertexExpandData::MoveUVToInterpolator,
                                                  PixelCalculateColor::SampleTexture, 0, 0,
                                                  PixelMultiplyResult::MultiplyAlphaOnlyPremultiplied);
    HRESULT hr = Mul_TextureInternal(pAlphaMask, def);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 761);
        return hr;
    }
    if (pAlphaMask->IsAlphaScalable())
        m_iLastAlphaScalableItem = m_pHP->GetNumPipelineItems() - 1;
    return hr;
}

// 0x7FF4E15FF10 CHwShaderPipelineBuilder::TransformColor
// The colour matrix and offset (two pixel constants) transform the current colour.
HRESULT CHwShaderPipelineBuilder::TransformColor(CHwColorTransformColorSource *pTransform)
{
    ShaderFunctionDefinition def = MakeDefinition(0, 0, 0, 0, PixelCalculateColor::SetColorValueNoConstant,
                                                  PixelTransformColor::TransformColor, 0,
                                                  PixelMultiplyResult::SetPipelineColor);
    HRESULT hr = AddShaderPipelineItem(pTransform, -1, MILVFAttrNone, def);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 997);
        return hr;
    }
    m_iAlphaMultiplyOkayAtItem = m_pHP->GetNumPipelineItems() - 1;
    m_iLastAlphaScalableItem = m_pHP->GetNumPipelineItems() - 1;
    UINT rgPixelHandles[8];
    GetShaderParameterHandles(def, 0, nullptr, 2, rgPixelHandles);
    pTransform->SetTransformHandles(rgPixelHandles[0], rgPixelHandles[1]);
    return hr;
}
