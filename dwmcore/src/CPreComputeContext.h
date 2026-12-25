#pragma once

// docs/CPreComputeContext.md: the first pass of a frame. It walks the changed part of the visual tree, refreshes each
// visual's bounds and flags, and collects the frame's dirty region.

#include "CBaseClipStack.h"
#include "CBaseMatrixStack.h"
#include "CDirtyRegion2.h"
#include "CGraphWalker.h"
#include "milcore.h"

class CComposition;
class CContentBounder;
class CMilVisual;

class CPreComputeContext : public IGraphIteratorSink
{
    friend class CDrawingContext;

public:
    DECLARE_PROCESS_HEAP_DELETE

    static HRESULT Create(CComposition *pComposition, CPreComputeContext **ppContext);
    ~CPreComputeContext();

    // Vtable 0x7FF4E17B4D8.
    HRESULT PreSubgraph(int *pfVisitChildren) override;
    HRESULT PostSubgraph() override;

    HRESULT PreCompute(CMilVisual *pRoot, const CBaseMatrix *pBase, const CMilRectF *prcBounds, UINT cDirty,
                       const MilRectF *prgDirty, float rThreshold, MilBitmapInterpolationMode::Enum interpolationMode,
                       int fUnused);

    CDirtyRegion2 *GetDirtyRegion() { return &m_dirtyRegion; }

private:
    CPreComputeContext();
    HRESULT ConvertInnerToOuterBounds(CMilVisual *pVisual, CMilRectF *prcBounds);
    HRESULT AddToDirtyRegion(CMilVisual *pVisual, const CMilRectF *prc);

public:
    CWatermarkStack<MilBitmapInterpolationMode::Enum, 64, 2, 10> m_interpolationStack;  // +0x008
    CDirtyRegion2 m_dirtyRegion;                                                        // +0x028
    CBaseMatrixStack m_matrixStack;                                                     // +0x370
    CClipStack<CoordinateSpace::PageInPixels> m_clipStack;                              // +0x390
    CGraphIterator *m_pWalker;                                                          // +0x3B8
    CContentBounder *m_pContentBounder;                                                 // +0x3C0
};
static_assert(offsetof(CPreComputeContext, m_dirtyRegion) == 0x28, "CPreComputeContext layout");
static_assert(offsetof(CPreComputeContext, m_matrixStack) == 0x370, "CPreComputeContext layout");
static_assert(offsetof(CPreComputeContext, m_clipStack) == 0x390, "CPreComputeContext layout");
static_assert(offsetof(CPreComputeContext, m_pWalker) == 0x3B8, "CPreComputeContext layout");
static_assert(sizeof(CPreComputeContext) == 0x3C8, "CPreComputeContext layout");
