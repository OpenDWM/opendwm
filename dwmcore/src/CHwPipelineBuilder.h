#pragma once

// docs/CHwPipelineBuilder.md: turns a primitive's brush (its primary colour source), effect list and geometry into the
// items of a CHwPipeline and its vertex builder. The colour sources call back into the builder (Set_Constant,
// Set_Texture, Mul_*), whose concrete form is CHwShaderPipelineBuilder. Lives on the stack of
// CHwShaderPipeline::InitializeForRendering.

#include "CHwVertexBuffer.h"
#include "milcore.h"

class CHwBrushContext;
class CHwColorComponentSource;
class CHwColorTransformColorSource;
class CHwConstantAlphaColorSource;
class CHwConstantColorSource;
class CHwPipeline;
class CHwTexturedColorSource;
class IGeometryGenerator;
struct IMILEffectList;

class CHwPipelineBuilder;

// What a brush gives the builder: its colour source operations (CHwSolidBrush, CHwBitmapBrush, ...).
struct IHwPrimaryColorSource
{
    virtual HRESULT SendOperations(CHwPipelineBuilder *pBuilder) = 0;      // +0x00
};

namespace HwPipeline
{
    enum Type
    {
        Shader = 1,         // the only type in this binary (CHwShaderPipelineBuilder's constructor)
    };
}

// How the pipeline's colours are multiplied (m_eMultiplyType): premultiplied unless the compositing mode blends
// non-premultiplied colours (MilCompositingMode 6 and 7). Values from the binary, names (guess).
namespace HwPipelineMultiplyType
{
    enum Enum
    {
        Premultiplied = 1,
        NonPremultiplied = 6,
    };
}

class CHwPipelineBuilder
{
public:
    // Vtable 0x7FF4E17DB68 (no destructor slot): the operations the colour sources request.
    virtual HRESULT Set_Constant(CHwConstantColorSource *pConstant) = 0;                   // +0x00
    virtual HRESULT Set_Texture(CHwTexturedColorSource *pTexture) = 0;                     // +0x08
    virtual HRESULT Mul_ConstAlpha(CHwConstantAlphaColorSource *pAlpha) = 0;                // +0x10
    virtual HRESULT Set_BumpMap(CHwTexturedColorSource *pBumpMap);                          // +0x18
    virtual HRESULT Mul_AlphaMask(CHwTexturedColorSource *pAlphaMask);                      // +0x20
    virtual HRESULT TransformColor(CHwColorTransformColorSource *pTransform) = 0;            // +0x28

protected:
    virtual HRESULT Mul_BlendColorsInternal(CHwColorComponentSource *pComponent) = 0;      // +0x30

public:
    HRESULT SetupVertexBuilder(CHwVertexBuffer::Builder **ppVertexBuilder);
    HRESULT Mul_BlendColors(CHwColorComponentSource *pComponent);
    HRESULT Set_AAColorSource(CHwColorComponentSource *pComponent);

    MilVertexFormat GetAvailableForReference() const { return m_mvfAvailable; }

protected:
    CHwPipelineBuilder(CHwPipeline *pPipeline, HwPipeline::Type type);

    void InitializePipelineMembers(MilCompositingMode::Enum compositingMode, const IGeometryGenerator *pGeometryGenerator);
    HRESULT SendPipelineOperations(IHwPrimaryColorSource *pPrimarySource, const IMILEffectList *pEffects,
                                   const CHwBrushContext *pEffectContext, IGeometryGenerator *pGeometryGenerator);
    HRESULT SendLighting();
    HRESULT ChooseVertexBuilder(CHwVertexBuffer::Builder **ppVertexBuilder);
    bool TryToMultiplyConstantAlphaToExistingStage(const CHwConstantAlphaColorSource *pAlpha);
    HRESULT CheckForBlendAlreadyPresentAtAALocation(bool *pfBlendPresent);

private:
    HRESULT ProcessEffectList(const IMILEffectList *pEffects, const CHwBrushContext *pEffectContext);
    HRESULT ProcessAlphaScaleEffect(const IMILEffectList *pEffects, UINT uIndex, UINT cbParams, UINT cResources);
    HRESULT ProcessAlphaMaskEffect(const CHwBrushContext *pEffectContext, const IMILEffectList *pEffects, UINT uIndex,
                                   UINT cbParams, UINT cResources);
    HRESULT ProcessColorTransformEffect(const IMILEffectList *pEffects, UINT uIndex, UINT cbParams, UINT cResources);

protected:
public:
    int m_eMultiplyType;                    // +0x08 HwPipelineMultiplyType (0xFFFFFFFF until InitializePipelineMembers)
    MilVertexFormat m_mvfIn;                // +0x0C what the geometry supplies
    MilVertexFormat m_mvfGenerated;         // +0x10 what the items ask the vertex builder to generate
    bool m_fAntiAliasUsed;                  // +0x14 the coverage is used (the vertex builder scales the diffuse)
    CHwPipeline *m_pHP;                     // +0x18
    BOOL m_fShaderItems;                    // +0x20 1: the items have the shader layout (SetupVertexBuilder)
    int m_iCurrentSampler;                  // +0x24 the last texture sampler used
    int m_iCurrentStage;                    // +0x28 the last item's sequence number
    int m_iAlphaMultiplyOkayAtItem;         // +0x2C the first item an alpha may be folded into
    int m_iLastAlphaScalableItem;           // +0x30 the last item whose source can scale its alpha
    int m_iAntiAliasingPiggybackedByItem;   // +0x34 the item that carries the vertex diffuse (coverage)
    MilVertexFormat m_mvfAvailable;         // +0x38 the attributes not yet taken (of XY, Z, diffuse, UV0-3)
};
static_assert(offsetof(CHwPipelineBuilder, m_pHP) == 0x18, "CHwPipelineBuilder layout");
static_assert(offsetof(CHwPipelineBuilder, m_mvfAvailable) == 0x38, "CHwPipelineBuilder layout");
static_assert(sizeof(CHwPipelineBuilder) == 0x40, "CHwPipelineBuilder layout");
