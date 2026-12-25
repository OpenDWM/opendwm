#pragma once

// docs/COcclusionContext.md: the occlusion pass. It walks the visual tree front to back (last child first), plays each
// visual's render data into its IDrawingContext, and collects what is opaque and what is glass into two coverage sets,
// each entry with its depth order. The drawing context then skips what is covered.

#include "CArrayBasedCoverageSet.h"
#include "CBaseClipStack.h"
#include "CBaseMatrixStack.h"
#include "CGraphWalker.h"
#include "DynArray.h"
#include "IDrawingContext.h"
#include "MilImaging.h"

class COcclusionContext : public IGraphIteratorSink, public IDrawingContext
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static HRESULT Create(COcclusionContext **ppContext);
    COcclusionContext();
    ~COcclusionContext();

    // Vtable 0x7FF4E179BD0.
    HRESULT PreSubgraph(int *pfVisitChildren) override;
    HRESULT PostSubgraph() override;

    // Vtable 0x7FF4E17A790.
    HRESULT DrawRectangle(const MilPointAndSizeD &rc, CMilBrushDuce *pBrush, CMilSlaveResource *pRectAnimations) override;
    HRESULT DrawGlass(CMilGeometryDuce *pGeometry1, CMilGeometryDuce *pGeometry2, CMilGeometryDuce *pGeometry3,
                      CMilGeometryDuce *pGeometry4, const CCapturedGlassColorizationParameters *pColorization) override;
    HRESULT DrawGeometry(CMilBrushDuce *, CMilGeometryDuce *) override { return S_OK; }
    HRESULT DrawImage(CMilSlaveResource *pImage, const MilPointAndSizeD *prc, CMilSlaveResource *pRectAnimations) override;
    HRESULT DrawGlyphRun(CMilBrushDuce *, CGlyphRunResource *) override { return S_OK; }
    HRESULT DrawBitmap(CMilSlaveResource *) override { return S_OK; }
    HRESULT DrawScene3D(CMilScene3DDuce *) override { return S_OK; }
    HRESULT DrawMesh2D(CMilGeometry2DDuce *, CMilImageSource *) override { return S_OK; }
    HRESULT DrawVisual(CMilVisual *) override { return S_OK; }
    HRESULT DrawOcclusionRectangle(const MilPointAndSizeD &rc) override;
    HRESULT PushClip(CMilGeometryDuce *pGeometry) override;
    HRESULT Pop() override;
    HRESULT PushOpacity(const double &rOpacity, CMilSlaveResource *pOpacityAnimations) override;
    HRESULT PushTransform(CMilTransformDuce *pTransform) override;
    BOOL IsBounding() override { return FALSE; }
    void ApplyRenderState() override {}

    HRESULT Compute(CMilVisual *pRoot, const CBaseMatrix *pBase, const CMilRectF *prcBounds, float rGlassInflate);
    HRESULT DrawImage(CMilSlaveResource *pImage, const MilPointAndSizeD *prc,
                      TMILFlagsEnum<MilSourceModification::FlagsEnum> flags);
    HRESULT DrawClippedImage(CMilSlaveResource *pImage, CMilRectF *prc, CShapeBase *pClip,
                             TMILFlagsEnum<MilSourceModification::FlagsEnum> flags);

    bool IsOccluded(const CMilRectF *prc, int id);
    bool IsGlassOnTop(const CMilRectF *prc, int id);
    bool IsGlassIntersectingOccluded(const CMilRectF *prc);
    HRESULT CollectGlassRectangle(const CMilRectF &rc);     // OpenDWM's

private:
    enum PushType
    {
        PushType_Clip = 0,
        PushType_Transform = 1,
    };

    enum CollectedType
    {
        Collected_Glass = 0,
        Collected_Occluder = 1,
    };

    struct CollectedRect
    {
        CMilRectF rc;           // +0x00
        CollectedType type;     // +0x10
    };

    HRESULT Initialize();
    void DisableOcclusionCollection();
    void EnableOcclusionCollection();
    HRESULT DoesImageOcclude(CMilSlaveResource *pImage, TMILFlagsEnum<MilSourceModification::FlagsEnum> flags, bool *pfOccludes);
    HRESULT CollectRectangleForOcclusion(const MilPointAndSizeD *prc);
    HRESULT CollectRectangleForOcclusion(const CMilRectF *prc);
    HRESULT CollectGlassGeometryForOcclusion(CMilGeometryDuce *pGeometry);
    HRESULT CollectOcclusion(CMilVisual *pVisual);
    HRESULT AddCollected();
    HRESULT CheckTransformAllowsOcclusion(CMilTransformDuce *pTransform, bool *pfAllows);
    HRESULT CheckClipAllowsOcclusion(CMilGeometryDuce *pGeometry, bool *pfAllows);
    HRESULT PushTransformInternal(CMilTransformDuce *pTransform);
    HRESULT PushClipInternal(CMilGeometryDuce *pGeometry);
    void PopTransform();
    void PopClip();

public:
    CBaseMatrixStack m_matrixStack;                         // +0x010
    CGraphIterator *m_pWalker;                              // +0x030
    CClipStack<CoordinateSpace::PageInPixels> m_clipStack;  // +0x038
    ICoverageSet *m_pOccluders;                             // +0x060 opaque rectangles
    ICoverageSet *m_pGlass;                                 // +0x068 glass
    DynArray<CollectedRect> m_rgCollected;                  // +0x070 of the current visual
    CollectedRect m_rgInlineCollected[10];                  // +0x090
    float m_rBoundsArea;                                    // +0x158
    CMilRectF m_rcBounds;                                   // +0x15C the rectangle being computed
    int m_order;                                            // +0x16C grows by 2 with each entry
    UINT m_uReserved170;                                    // +0x170
    BOOL m_fFoundOccluder;                                  // +0x174 the current visual drew an occluder
    float m_rGlassInflate;                                  // +0x178
    UINT m_cDisable;                                        // +0x17C collection is off while non-zero
    CWatermarkStack<PushType, 64, 2, 10> m_pushStack;       // +0x180 what PushClip and PushTransform pushed
};
static_assert(offsetof(COcclusionContext, m_matrixStack) == 0x10, "COcclusionContext layout");
static_assert(offsetof(COcclusionContext, m_pWalker) == 0x30, "COcclusionContext layout");
static_assert(offsetof(COcclusionContext, m_clipStack) == 0x38, "COcclusionContext layout");
static_assert(offsetof(COcclusionContext, m_pOccluders) == 0x60, "COcclusionContext layout");
static_assert(offsetof(COcclusionContext, m_rgCollected) == 0x70, "COcclusionContext layout");
static_assert(offsetof(COcclusionContext, m_rBoundsArea) == 0x158, "COcclusionContext layout");
static_assert(offsetof(COcclusionContext, m_order) == 0x16C, "COcclusionContext layout");
static_assert(offsetof(COcclusionContext, m_fFoundOccluder) == 0x174, "COcclusionContext layout");
static_assert(offsetof(COcclusionContext, m_rGlassInflate) == 0x178, "COcclusionContext layout");
static_assert(offsetof(COcclusionContext, m_pushStack) == 0x180, "COcclusionContext layout");
static_assert(sizeof(COcclusionContext) == 0x1A0, "COcclusionContext layout");

extern bool g_fOcclusionSupport_DisableOcclusionHint;   // 0x7FF4E195318
