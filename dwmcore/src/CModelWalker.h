#pragma once

// docs/CModelWalker.md, CModelRenderWalker.md, CPrerenderWalker.md: the walks of a 3-D scene's model tree. The pre-render walk
// collects lights and the depth span, the render walk draws each mesh.

#include "CBaseMatrixStack.h"
#include "CWatermarkStack.h"

class CDrawingContext;
class CMILLightData;
class CMILMatrix;
class CMILMesh3D;
class CMilBrushDuce;
class CMilGeometryModel3DDuce;
class CMilModel3DDuce;
class CMilModel3DGroupDuce;
struct CContextState;
struct IRenderTargetInternal;

struct IModelIteratorSink
{
    virtual HRESULT PreSubgraph(CMilModel3DDuce *pModel, bool *pfVisitChildren) = 0;    // +0x00
    virtual HRESULT PostSubgraph(CMilModel3DDuce *pModel) = 0;                          // +0x08
};

class CModelWalker
{
public:
    struct CFrame
    {
        CMilModel3DGroupDuce *pParent;  // +0x00
        UINT index;                     // +0x08
    };

    CModelWalker();

    void BeginWalk(CMilModel3DDuce *pRoot);
    void EndWalk();
    HRESULT GotoFirstChild(CMilModel3DDuce **ppModel);
    HRESULT GotoSibling(CMilModel3DDuce **ppModel);
    HRESULT GotoParent(CMilModel3DDuce **ppModel);

protected:
    UINT m_cDepth;                                  // +0x00
    CMilModel3DDuce *m_pNode;                       // +0x08
    CMilModel3DGroupDuce *m_pParent;                // +0x10
    UINT m_index;                                   // +0x18
    CWatermarkStack<CFrame, 64, 2, 10> m_frames;    // +0x20
};
static_assert(sizeof(CModelWalker) == 0x40, "CModelWalker layout");

class CModelIterator : public CModelWalker
{
public:
    HRESULT Walk(CMilModel3DDuce *pRoot, IModelIteratorSink *pSink);
};

class CPrerenderWalker : public IModelIteratorSink
{
    friend class CMilAmbientLightDuce;

public:
    CPrerenderWalker();

    HRESULT RenderLightsAndPossiblyComputeDepthSpan(CMilModel3DDuce *pRoot, const CMILMatrix *pUnused, const CMILMatrix &viewTransform,
                                                    CMILLightData *pLightData, bool fComputeDepthSpan);

    // Vtable 0x7FF4E17DC10 region (see the class doc).
    HRESULT PreSubgraph(CMilModel3DDuce *pModel, bool *pfVisitChildren) override;
    HRESULT PostSubgraph(CMilModel3DDuce *pModel) override;

    const float *GetDepthSpan() const { return &m_rNear; }

private:
    HRESULT AddDepthSpan(CMilModel3DDuce *pModel);

    bool m_fComputeDepthSpan;       // +0x08
    CBaseMatrixStack m_matrixStack; // +0x10
    float m_rNear;                  // +0x30
    float m_rFar;                   // +0x34
    CModelIterator m_iterator;      // +0x38
    CMILLightData *m_pLightData;    // +0x78
};
static_assert(sizeof(CPrerenderWalker) == 0x80, "CPrerenderWalker layout");

class CModelRenderWalker : public IModelIteratorSink
{
    friend class CMilModel3DGroupDuce;

public:
    explicit CModelRenderWalker(CDrawingContext *pContext);

    HRESULT RenderModels(CMilModel3DDuce *pRoot, IRenderTargetInternal *pTarget, CContextState *pState, float rWidth, float rHeight);
    HRESULT RenderGeometryModel3D(CMilGeometryModel3DDuce *pModel);

    // Vtable (see the class doc).
    HRESULT PreSubgraph(CMilModel3DDuce *pModel, bool *pfVisitChildren) override;
    HRESULT PostSubgraph(CMilModel3DDuce *pModel) override;

private:
    HRESULT ProcessBrushAndRender(CMilBrushDuce *pBrush, CMILMesh3D *pMesh);
    HRESULT RealizeBrushAndRender(CMilBrushDuce *pBrush, CMILMesh3D *pMesh);

    CDrawingContext *m_pContext;        // +0x08
    CContextState *m_pState;            // +0x10
    CBaseMatrixStack m_matrixStack;     // +0x18
    CModelIterator m_iterator;          // +0x38
    IRenderTargetInternal *m_pTarget;   // +0x78
    float m_rWidth;                     // +0x80
    float m_rHeight;                    // +0x84
};
static_assert(sizeof(CModelRenderWalker) == 0x88, "CModelRenderWalker layout");
