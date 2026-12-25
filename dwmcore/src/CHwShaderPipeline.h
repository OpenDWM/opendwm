#pragma once

// docs/CHwShaderPipeline.md: the shader pipeline. Its items are built by a CHwShaderPipelineBuilder; at draw time the
// sources are realized, the pipeline shader for the item list is looked up in the device's shader cache, and the
// states and constants are sent. Constructed on the stack (CHwSurfaceRenderTarget::ShaderAcceleratedFillPath with
// 2-D geometry, CHwShader::ShaderDrawMesh3D without).

#include "CHwPipeline.h"

class CHwPipelineShader;

class CHwShaderPipeline : public CHwPipeline
{
    friend class CHwShaderPipelineBuilder;

public:
    // The constructor is inlined at both construction sites (0x7FF4E0BD344, 0x7FF4E0EA900).
    CHwShaderPipeline(CHwSurfaceRenderTarget *pRenderTarget, bool f2D);
    ~CHwShaderPipeline() override;

    // Vtable 0x7FF4E17DBA0.
    HRESULT Execute() override;
    HRESULT RealizeColorSourcesAndSendState(const CHwVertexBuffer *pVertexBuffer) override;
    HRESULT InitializeForRendering(MilCompositingMode::Enum compositingMode, IGeometryGenerator *pGeometryGenerator,
                                   VertexType::Enum *pVertexType, IHwPrimaryColorSource *pPrimarySource,
                                   const IMILEffectList *pEffects, const CHwBrushContext *pEffectContext,
                                   const CMILSurfaceRect *prcOutside, bool fNeedInside) override;

    HRESULT RealizeColorSources();

private:
    HRESULT SendDeviceStates(const CHwVertexBuffer *pVertexBuffer) override;

public:
    CHwPipelineShader *m_pPipelineShader;   // +0x470 from the device's shader cache
    bool m_f2D;                             // +0x478 2-D geometry through the vertex builder (else 3-D, drawn apart)
    VertexType::Enum *m_pVertexType;        // +0x480 the 3-D vertex type (else the vertex builder's)
};
static_assert(offsetof(CHwShaderPipeline, m_pPipelineShader) == 0x470, "CHwShaderPipeline layout");
static_assert(offsetof(CHwShaderPipeline, m_f2D) == 0x478, "CHwShaderPipeline layout");
static_assert(sizeof(CHwShaderPipeline) == 0x488, "CHwShaderPipeline layout");
