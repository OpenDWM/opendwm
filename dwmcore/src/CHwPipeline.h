#pragma once

// docs/CHwPipeline.md: one primitive's rendering pipeline: the colour-source items (from CHwPipelineBuilder), the vertex
// builder of the geometry, and the blend. The concrete pipeline is CHwShaderPipeline (built on the stack of the
// render-target draw code). The scratch dispenser holds the per-primitive objects (vertex builders, alpha sources).

#include "CBufferDispenser.h"
#include "CHwSurfaceRenderTargetSharedData.h"
#include "CHwVertexBuffer.h"
#include "DynArray.h"
#include "ShaderFunctions.h"
#include "TMilRect.h"
#include "milcore.h"

class CD3DDeviceLevel1;
class CHwBrushContext;
class CHwColorSource;
class CHwSurfaceRenderTarget;
class CHwVertexBuffer;
class IGeometryGenerator;
struct IHwPrimaryColorSource;
struct IMILEffectList;

// One step of the pipeline (56 bytes): a colour source and the shader fragments that apply it.
struct HwPipelineItem
{
    DWORD dwStage;                          // +0x00 the item's sequence number (CHwPipelineBuilder::m_iCurrentStage)
    DWORD dwSampler;                        // +0x04 the texture sampler of a texture item, else 0xFFFFFFFF
    CHwColorSource *pHwColorSource;         // +0x08 AddRef'd (NULL for the base item)
    ShaderFunctionDefinition oShaderDef;    // +0x10
    MilVertexFormatAttribute mvfaSourceLocation;    // +0x30 the vertex attribute the source fills (0 = none)

    // The fixed-function item layout (WPF) kept its source location at +0x1C, which is oShaderDef.ExpandData here.
    // Only CHwPipelineBuilder::SetupVertexBuilder's fixed-function branch reads it.
    MilVertexFormatAttribute FixedFunctionSourceLocation() const
    {
        return (MilVertexFormatAttribute)oShaderDef.ExpandData;
    }
};
static_assert(offsetof(HwPipelineItem, oShaderDef) == 0x10, "HwPipelineItem layout");
static_assert(offsetof(HwPipelineItem, mvfaSourceLocation) == 0x30, "HwPipelineItem layout");
static_assert(sizeof(HwPipelineItem) == 0x38, "HwPipelineItem layout");

class CHwPipeline
{
    friend class CHwPipelineBuilder;
    friend class CHwShaderPipelineBuilder;
    friend struct DeviceTestAccess;     // tests

public:
    DECLARE_PROCESS_HEAP_DELETE

    // Vtable 0x7FF4E17DBC8 (CHwShaderPipeline 0x7FF4E17DBA0 implements the pure slots).
    virtual ~CHwPipeline();                                                                     // +0x00
    virtual HRESULT Execute();                                                                  // +0x08
    virtual HRESULT RealizeColorSourcesAndSendState(const CHwVertexBuffer *pVertexBuffer) = 0;  // +0x10
    virtual HRESULT InitializeForRendering(MilCompositingMode::Enum compositingMode,
                                           IGeometryGenerator *pGeometryGenerator, VertexType::Enum *pVertexType,
                                           IHwPrimaryColorSource *pPrimarySource, const IMILEffectList *pEffects,
                                           const CHwBrushContext *pEffectContext, const CMILSurfaceRect *prcOutside,
                                           bool fNeedInside) = 0;                               // +0x18

protected:
    virtual HRESULT SendDeviceStates(const CHwVertexBuffer *pVertexBuffer) = 0;                 // +0x20

public:
    CHwPipeline(CHwSurfaceRenderTarget *pRenderTarget);

    void ReleaseExpensiveResources();

    UINT GetNumPipelineItems() const { return m_rgItem.GetCount(); }
    HwPipelineItem &GetItem(UINT i) const { return m_rgItem[i]; }
    CD3DDeviceLevel1 *GetDevice() const { return m_pDevice; }
    CHwSurfaceRenderTarget *GetRenderTarget() const { return m_pRenderTarget; }
    CBufferDispenser *GetDispenser() { return &m_dbScratch; }

protected:
    void SetupCompositionMode(MilCompositingMode::Enum compositingMode);
    HRESULT RealizeColorSources();

public:
    CHwSurfaceRenderTarget *m_pRenderTarget;    // +0x08
    CD3DDeviceLevel1 *m_pDevice;                // +0x10 the target's device
    int m_blendMode;                            // +0x18 BlendModeType for CD3DRenderState::SetAlphaBlendMode; 10 = none
    DWORD m_reserved1C;                         // +0x1C zeroed
    CHwVertexBuffer::Builder *m_pVBB;           // +0x20 the vertex builder (dispenser memory; deleted, not released)
    IGeometryGenerator *m_pGG;                  // +0x28 the primitive's geometry (not owned)
    CHwVertexBuffer *m_pVB;                     // +0x30 the filled vertex buffer once the geometry was sent
    CBufferDispenser m_dbScratch;               // +0x38
    BYTE m_rgbScratch[0x318];                   // +0x58 the dispenser's buffer
    DynArray<HwPipelineItem> m_rgItem;          // +0x370
    HwPipelineItem m_rgItemInline[4];           // +0x390
};
static_assert(offsetof(CHwPipeline, m_blendMode) == 0x18, "CHwPipeline layout");
static_assert(offsetof(CHwPipeline, m_pVBB) == 0x20, "CHwPipeline layout");
static_assert(offsetof(CHwPipeline, m_dbScratch) == 0x38, "CHwPipeline layout");
static_assert(offsetof(CHwPipeline, m_rgItem) == 0x370, "CHwPipeline layout");
static_assert(offsetof(CHwPipeline, m_rgItemInline) == 0x390, "CHwPipeline layout");
static_assert(sizeof(CHwPipeline) == 0x470, "CHwPipeline layout");
