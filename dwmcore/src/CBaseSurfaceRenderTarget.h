#pragma once

// docs/CBaseSurfaceRenderTarget.md, docs/CRenderTargetLayerStack.md: the layer stack of a surface target. A layer is a
// group drawn with an opacity and a clip: the content under it is saved to a destination texture, and put back through
// the clip when the layer ends. The binary's only instance is the one for CHwRenderTargetLayerData.

#include "CBaseRenderTarget.h"
#include "DynArray.h"
#include "WPF.h"

class CHwDestinationTexture;
class CShape;

// One layer (72 bytes).
struct CRenderTargetLayer
{
    CMILSurfaceRect rcLayer;                // +0x00 empty for a dropped layer
    CMILSurfaceRect rcPrevSurface;          // +0x10
    CShape *pGeometricMask;                 // +0x20 the clip in device space
    float rOpacity;                         // +0x28
    CBrushRealizer *pAlphaMaskBrush;        // +0x30 (no brush reaches here: BeginLayerInternal refuses one)
    UINT uFlags;                            // +0x38 nonzero: a capture inflated by uFlags, never put back
                                            //       (c_uWindowBackdropLayer)
    CHwDestinationTexture *pHwData;         // +0x40 the saved content (CHwRenderTargetLayerData)
};
static_assert(offsetof(CRenderTargetLayer, pHwData) == 0x40, "CRenderTargetLayer layout");
static_assert(sizeof(CRenderTargetLayer) == 0x48, "CRenderTargetLayer layout");

class CRenderTargetLayerStack : public DynArray<CRenderTargetLayer, 0>
{
public:
    CRenderTargetLayerStack(CRenderTargetLayer *pInline, UINT cInline) : DynArray<CRenderTargetLayer, 0>(pInline, cInline) {}
    ~CRenderTargetLayerStack();

    HRESULT Push(CRenderTargetLayer **ppLayer);
    void Pop();
    CRenderTargetLayer &Top() const { return (*this)[GetCount() - 1]; }     // 0x7FF4E0CD748
};

class CBaseSurfaceRenderTarget : public CBaseRenderTarget
{
public:
    DECLARE_PROCESS_HEAP_DELETE
    // Vtable 0x7FF4E17B3C0.
    HRESULT BeginLayer(const MilRectF &rcBounds, const CShapeBase *pClip,
                       const CMultiOutSpaceMatrix<CoordinateSpace::LocalRenderingHPC> *pClipTransform, float rOpacity,
                       CBrushRealizer *pBrush, UINT uFlags) override;                   // +0xB0
    HRESULT EndLayer() override;                                                        // +0xB8
    void EndAndIgnoreAllLayers() override;                                              // +0xC0
    virtual HRESULT BeginLayerInternal(CRenderTargetLayer *pLayer) = 0;                 // +0x108
    virtual HRESULT EndLayerInternal() = 0;                                             // +0x110

protected:
    explicit CBaseSurfaceRenderTarget(DisplayId id);
    ~CBaseSurfaceRenderTarget() override {}

    bool GetPartialLayerCaptureRects(CRenderTargetLayer *pLayer, CMILSurfaceRect *prgRects, UINT *pcRects);

public:
    CRenderTargetLayerStack m_layers;       // +0x90
    CRenderTargetLayer m_rgInlineLayers[16];    // +0xB0
    DisplayId m_displayId;                  // +0x530
};
static_assert(offsetof(CBaseSurfaceRenderTarget, m_uWidth) == 0x10, "CBaseSurfaceRenderTarget layout");
static_assert(offsetof(CBaseSurfaceRenderTarget, m_deviceTransform) == 0x18, "CBaseSurfaceRenderTarget layout");
static_assert(offsetof(CBaseSurfaceRenderTarget, m_rcSurface) == 0x58, "CBaseSurfaceRenderTarget layout");
static_assert(offsetof(CBaseSurfaceRenderTarget, m_rOpacityCutoff) == 0x78, "CBaseSurfaceRenderTarget layout");
static_assert(offsetof(CBaseSurfaceRenderTarget, m_pInvalid) == 0x80, "CBaseSurfaceRenderTarget layout");
static_assert(offsetof(CBaseSurfaceRenderTarget, m_fInvalidAll) == 0x88, "CBaseSurfaceRenderTarget layout");
static_assert(offsetof(CBaseSurfaceRenderTarget, m_layers) == 0x90, "CBaseSurfaceRenderTarget layout");
static_assert(offsetof(CBaseSurfaceRenderTarget, m_rgInlineLayers) == 0xB0, "CBaseSurfaceRenderTarget layout");
static_assert(offsetof(CBaseSurfaceRenderTarget, m_displayId) == 0x530, "CBaseSurfaceRenderTarget layout");
static_assert(sizeof(CBaseSurfaceRenderTarget) == 0x538, "CBaseSurfaceRenderTarget layout");
