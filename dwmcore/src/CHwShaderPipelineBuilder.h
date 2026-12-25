#pragma once

// docs/CHwShaderPipelineBuilder.md: the shader form of the pipeline builder. Each colour-source operation becomes a
// pipeline item naming the HLSL fragments that apply it (ShaderFunctionDefinition), and the fragments' constants get
// consecutive registers (vertex from 0, pixel from 0x80000000).

#include "CHwPipelineBuilder.h"
#include "ShaderFunctions.h"

class CHwColorSource;
class CHwShaderPipeline;

class CHwShaderPipelineBuilder : public CHwPipelineBuilder
{
public:
    CHwShaderPipelineBuilder(CHwShaderPipeline *pShaderPipeline);

    HRESULT Setup(bool f2D, MilCompositingMode::Enum compositingMode, IGeometryGenerator *pGeometryGenerator,
                  IHwPrimaryColorSource *pPrimarySource, const IMILEffectList *pEffects,
                  const CHwBrushContext *pEffectContext);

    // Vtable 0x7FF4E17DBF0.
    HRESULT Set_Constant(CHwConstantColorSource *pConstant) override;
    HRESULT Set_Texture(CHwTexturedColorSource *pTexture) override;
    HRESULT Mul_ConstAlpha(CHwConstantAlphaColorSource *pAlpha) override;
    HRESULT Mul_AlphaMask(CHwTexturedColorSource *pAlphaMask) override;
    HRESULT TransformColor(CHwColorTransformColorSource *pTransform) override;

    HRESULT AddShaderPipelineItem(CHwColorSource *pSource, int iSampler, MilVertexFormatAttribute mvfaSourceLocation,
                                  ShaderFunctionDefinition oDefinition);
    void GetShaderParameterHandles(ShaderFunctionDefinition oDefinition, UINT cVertexHandles, UINT *rgVertexHandles,
                                   UINT cPixelHandles, UINT *rgPixelHandles);

private:
    HRESULT Mul_BlendColorsInternal(CHwColorComponentSource *pComponent) override;
    HRESULT Mul_TextureInternal(CHwTexturedColorSource *pTexture, ShaderFunctionDefinition oDefinition);
    void FinalizeOperations(MilCompositingMode::Enum compositingMode);

public:
    CHwShaderPipeline *m_pShaderPipeline;   // +0x40
    UINT m_uNextPixelRegister;              // +0x48 starts at 0x80000000 (the pixel-register flag)
    UINT m_uNextVertexRegister;             // +0x4C
    bool m_f2D;                             // +0x50 the primitive is 2-D geometry (its vertices carry the colours)
};
static_assert(offsetof(CHwShaderPipelineBuilder, m_pShaderPipeline) == 0x40, "CHwShaderPipelineBuilder layout");
static_assert(offsetof(CHwShaderPipelineBuilder, m_f2D) == 0x50, "CHwShaderPipelineBuilder layout");
static_assert(sizeof(CHwShaderPipelineBuilder) == 0x58, "CHwShaderPipelineBuilder layout");
