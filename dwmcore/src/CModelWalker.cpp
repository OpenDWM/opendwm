// docs/CModelWalker.md, CModelRenderWalker.md, CPrerenderWalker.md

#include "CModelWalker.h"
#include "CBrushRealizer.h"
#include "CDrawingContext.h"
#include "CMILLight.h"
#include "CMILMesh3D.h"
#include "CMilGeometryModel3DDuce.h"
#include "CMilMeshGeometry3DDuce.h"
#include "CMilModel3DGroupDuce.h"
#include "CMilBrushDuce.h"
#include "MilMath.h"

// 0x7FF4E0E8EB0 CModelWalker::CModelWalker
CModelWalker::CModelWalker()
{
    m_cDepth = 0xFFFFFFFF;
    m_pNode = nullptr;
    m_pParent = nullptr;
    m_index = 0;
}

// 0x7FF4E0E7AB0 CModelWalker::BeginWalk
void CModelWalker::BeginWalk(CMilModel3DDuce *pRoot)
{
    m_cDepth = 0;
    m_pParent = nullptr;
    m_index = 0xFFFFFFFF;
    m_pNode = pRoot;
}

// 0x7FF4E0E8774 CModelWalker::EndWalk
void CModelWalker::EndWalk()
{
    m_cDepth = 0xFFFFFFFF;
    m_pNode = nullptr;
    m_pParent = nullptr;
    m_index = 0;
    m_frames.Clear();
    m_frames.Optimize();
}

// 0x7FF4E0E8808 CModelWalker::GotoFirstChild
HRESULT CModelWalker::GotoFirstChild(CMilModel3DDuce **ppModel)
{
    *ppModel = nullptr;
    HRESULT hr = S_FALSE;
    if (m_pNode->IsOfType(TYPE_MODEL3DGROUP))
    {
        CMilModel3DGroupDuce *pGroup = static_cast<CMilModel3DGroupDuce *>(m_pNode);
        if (pGroup->m_cChildren)
        {
            CMilModel3DDuce *pChild = pGroup->m_rgpChildren[0];
            if (!pChild)
            {
                hr = HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE);
                DoStackCapture(hr, 100);
                return hr;
            }

            CFrame frame;
            frame.pParent = m_pParent;
            frame.index = m_index;
            hr = m_frames.Push(frame);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 103);
                return hr;
            }
            m_index = 0;
            ++m_cDepth;
            m_pParent = pGroup;
            hr = S_OK;
            m_pNode = pChild;
            *ppModel = pChild;
        }
    }
    return hr;
}

// 0x7FF4E0E7AC8 CModelWalker::GotoSibling
HRESULT CModelWalker::GotoSibling(CMilModel3DDuce **ppModel)
{
    *ppModel = nullptr;
    HRESULT hr = S_FALSE;
    if (m_pParent)
    {
        UINT next = m_index + 1;
        if (next < m_pParent->m_cChildren)
        {
            CMilModel3DDuce *pSibling = m_pParent->m_rgpChildren[next];
            m_pNode = pSibling;
            if (pSibling)
            {
                m_index = next;
                *ppModel = pSibling;
                return S_OK;
            }
            hr = HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE);
            DoStackCapture(hr, 147);
        }
    }
    return hr;
}

// 0x7FF4E0E8868 CModelWalker::GotoParent
HRESULT CModelWalker::GotoParent(CMilModel3DDuce **ppModel)
{
    if (!m_cDepth)
    {
        *ppModel = nullptr;
        return S_FALSE;
    }

    CFrame frame;
    if (!m_frames.Pop(&frame))
    {
        DoStackCapture(E_FAIL, 186);
        return E_FAIL;
    }
    CMilModel3DGroupDuce *pParent = m_pParent;
    --m_cDepth;
    *ppModel = pParent;
    m_pNode = pParent;
    m_pParent = frame.pParent;
    m_index = frame.index;
    return S_OK;
}

// 0x7FF4E0E8610 CModelIterator::Walk
HRESULT CModelIterator::Walk(CMilModel3DDuce *pRoot, IModelIteratorSink *pSink)
{
    HRESULT hr = S_OK;
    UINT line;
    BeginWalk(pRoot);
    CMilModel3DDuce *pNode = m_pNode;
    CMilModel3DDuce *pNext;

    if (pNode)
    {
        for (;;)
        {
            bool fSkipPost = false;
            if (pNode->EnterResource())
            {
                bool fVisitChildren;
                hr = pSink->PreSubgraph(pNode, &fVisitChildren);
                if (FAILED(hr))
                {
                    line = 241;
                    goto Failed;
                }
                if (fVisitChildren)
                {
                    pNext = nullptr;
                    hr = GotoFirstChild(&pNext);
                    if (FAILED(hr))
                    {
                        line = 247;
                        goto Failed;
                    }
                    if (pNext)
                    {
                        pNode = pNext;
                        continue;
                    }
                }
            }
            else
            {
                fSkipPost = true;
            }

            for (;;)
            {
                if (fSkipPost)
                {
                    fSkipPost = false;
                }
                else
                {
                    hr = pSink->PostSubgraph(pNode);
                    if (FAILED(hr))
                    {
                        line = 276;
                        goto Failed;
                    }
                }

                pNode->LeaveResource();
                pNext = nullptr;
                hr = GotoSibling(&pNext);
                if (FAILED(hr))
                {
                    line = 286;
                    goto Failed;
                }
                if (pNext)
                    break;

                pNext = nullptr;
                hr = GotoParent(&pNext);
                if (FAILED(hr))
                {
                    line = 295;
                    goto Failed;
                }
                pNode = pNext;
                if (!pNode)
                    goto Unwind;
            }
            pNode = pNext;
        }

    Failed:
        DoStackCapture(hr, line);

    Unwind:
        if (hr == S_FALSE)
            hr = S_OK;
        if (FAILED(hr))
        {
            while (pNode)
            {
                if (pNode->IsInResourceWalk())
                    pNode->LeaveResource();
                pNext = nullptr;
                GotoParent(&pNext);
                pNode = pNext;
            }
        }
    }

    EndWalk();
    return hr;
}

// 0x7FF4E0E7990 CPrerenderWalker::CPrerenderWalker
CPrerenderWalker::CPrerenderWalker() : m_rNear(FLT_MAX), m_rFar(-FLT_MAX)
{
}

// 0x7FF4E0E79D4 CPrerenderWalker::RenderLightsAndPossiblyComputeDepthSpan
HRESULT CPrerenderWalker::RenderLightsAndPossiblyComputeDepthSpan(CMilModel3DDuce *pRoot, const CMILMatrix *pUnused,
                                                                  const CMILMatrix &viewTransform, CMILLightData *pLightData,
                                                                  bool fComputeDepthSpan)
{
    UNREFERENCED_PARAMETER(pUnused);
    m_pLightData = pLightData;
    m_matrixStack.Clear();
    m_matrixStack.Push(&viewTransform, true);
    m_fComputeDepthSpan = fComputeDepthSpan;
    HRESULT hr = m_iterator.Walk(pRoot, this);
    if (FAILED(hr))
        DoStackCapture(hr, 93);
    return hr;
}

// 0x7FF4E0E8928 CPrerenderWalker::PreSubgraph
HRESULT CPrerenderWalker::PreSubgraph(CMilModel3DDuce *pModel, bool *pfVisitChildren)
{
    *pfVisitChildren = true;
    CMILMatrix matrix;
    HRESULT hr;
    CMilTransform3DDuce *pTransform = pModel->GetTransform();
    if (pTransform)
    {
        hr = pTransform->GetRealization(&matrix);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 127);
            return hr;
        }
        hr = m_matrixStack.Push(&matrix, true);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 128);
            return hr;
        }
    }

    if (m_fComputeDepthSpan)
    {
        hr = AddDepthSpan(pModel);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 133);
            return hr;
        }
    }

    m_matrixStack.Top(&matrix);
    hr = pModel->PreRender(this, &matrix);
    if (FAILED(hr))
        DoStackCapture(hr, 140);
    return hr;
}

// 0x7FF4E0E89D0 CPrerenderWalker::PostSubgraph
HRESULT CPrerenderWalker::PostSubgraph(CMilModel3DDuce *pModel)
{
    if (pModel->GetTransform())
        m_matrixStack.Pop();
    return S_OK;
}

// 0x7FF4E153C50 CPrerenderWalker::AddDepthSpan
HRESULT CPrerenderWalker::AddDepthSpan(CMilModel3DDuce *pModel)
{
    float rNear = FLT_MAX, rFar = -FLT_MAX;
    CMILMatrix matrix;
    m_matrixStack.Top(&matrix);
    HRESULT hr = pModel->GetDepthSpan(&matrix, rNear, rFar);
    if (SUCCEEDED(hr))
    {
        if (m_rNear > rNear)
            m_rNear = rNear;
        if (rFar > m_rFar)
            m_rFar = rFar;
    }
    else
    {
        DoStackCapture(hr, 173);
    }
    return hr;
}

// 0x7FF4E0E8E50 CModelRenderWalker::CModelRenderWalker
CModelRenderWalker::CModelRenderWalker(CDrawingContext *pContext)
    : m_pContext(pContext), m_pState(nullptr), m_pTarget(nullptr), m_rWidth(0.0f), m_rHeight(0.0f)
{
}

// 0x7FF4E0E8570 CModelRenderWalker::RenderModels
HRESULT CModelRenderWalker::RenderModels(CMilModel3DDuce *pRoot, IRenderTargetInternal *pTarget, CContextState *pState, float rWidth, float rHeight)
{
    m_pState = pState;
    m_pTarget = pTarget;
    m_rWidth = rWidth;
    m_rHeight = rHeight;
    m_matrixStack.Clear();

    HRESULT hr = m_matrixStack.Push(reinterpret_cast<const CMILMatrix *>(&pState->m_mat3DWorld), true);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 63);
    }
    else
    {
        hr = m_iterator.Walk(pRoot, this);
        if (FAILED(hr))
            DoStackCapture(hr, 66);
    }
    m_pState = nullptr;
    m_pTarget = nullptr;
    return hr;
}

// 0x7FF4E0E7A54 CModelRenderWalker::PreSubgraph
HRESULT CModelRenderWalker::PreSubgraph(CMilModel3DDuce *pModel, bool *pfVisitChildren)
{
    *pfVisitChildren = true;
    HRESULT hr = pModel->Render(this);
    if (FAILED(hr))
        DoStackCapture(hr, 98);
    return hr;
}

// 0x7FF4E0E7A90 CModelRenderWalker::PostSubgraph
HRESULT CModelRenderWalker::PostSubgraph(CMilModel3DDuce *pModel)
{
    pModel->PostRender(this);
    return S_OK;
}

// 0x7FF4E0E8480 CModelRenderWalker::RenderGeometryModel3D
HRESULT CModelRenderWalker::RenderGeometryModel3D(CMilGeometryModel3DDuce *pModel)
{
    HRESULT hr = S_OK;
    bool fPushed = false;
    CMILMesh3D *pMesh = nullptr;
    if (!pModel->m_pGeometry || !pModel->m_pMaterial)
        return hr;

    hr = pModel->m_pGeometry->GetRealization(&pMesh);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 140);
        goto Done;
    }
    if (!pMesh)
        return hr;

    if (pModel->m_pTransform)
    {
        CMILMatrix matrix;
        hr = pModel->m_pTransform->GetRealization(&matrix);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 156);
            goto Done;
        }
        fPushed = true;
        hr = m_matrixStack.Push(&matrix, true);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 158);
            goto Done;
        }
        m_matrixStack.Top(reinterpret_cast<CBaseMatrix *>(&m_pState->m_mat3DWorld));
    }

    if (m_pContext->IsBounding())
    {
        hr = m_pTarget->DrawMesh3D(m_pState, nullptr, pMesh, nullptr, nullptr);
        if (FAILED(hr))
            DoStackCapture(hr, 178);
    }
    else
    {
        hr = ProcessBrushAndRender(pModel->m_pMaterial, pMesh);
        if (FAILED(hr))
            DoStackCapture(hr, 166);
    }

    if (fPushed)
    {
        m_matrixStack.Pop();
        m_matrixStack.Top(reinterpret_cast<CBaseMatrix *>(&m_pState->m_mat3DWorld));
    }

Done:
    if (pMesh)
        pMesh->Release();
    return hr;
}

// 0x7FF4E0EAF9C CModelRenderWalker::ProcessBrushAndRender
// A mirrored world transform turns the cull mode around for the mesh.
HRESULT CModelRenderWalker::ProcessBrushAndRender(CMilBrushDuce *pBrush, CMILMesh3D *pMesh)
{
    HRESULT hr = S_OK;
    UINT savedCullMode = m_pState->m_cullMode;
    if (pBrush)
    {
        bool fMirrored = 0.0f > D2DMatrixDeterminant(&m_pState->m_mat3DWorld);
        m_pState->m_cullMode = 3 - (fMirrored != (savedCullMode == 2) ? 1 : 0);
        pMesh->m_fReservedA8 = false;
        hr = RealizeBrushAndRender(pBrush, pMesh);
        if (FAILED(hr))
            DoStackCapture(hr, 244);
    }
    m_pState->m_cullMode = savedCullMode;
    return hr;
}

// 0x7FF4E0EB030 CModelRenderWalker::RealizeBrushAndRender
HRESULT CModelRenderWalker::RealizeBrushAndRender(CMilBrushDuce *pBrush, CMILMesh3D *pMesh)
{
    HRESULT hr = S_OK;
    BrushContext *pBrushContext = nullptr;
    BitmapRenderOptions *pOptions = m_pState->m_pRenderOptions;
    MilBitmapInterpolationMode::Enum savedInterpolation = pOptions->interpolationMode;

    CMILSurfaceRect rcClipIn = CMILSurfaceRect::sc_rcInfinite;
    rcClipIn.left += 1;
    rcClipIn.top += 1;
    rcClipIn.right -= 1;
    rcClipIn.bottom -= 1;

    CMILSurfaceRect rcClip;
    if (IntersectCAliasedClipWithSurfaceRect(&m_pState->m_aliasedClip, rcClipIn, &rcClip))
    {
        CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::IdealSampling> matTextureToIdeal;
        CRectF<CoordinateSpace::BaseSampling> rcTexture;
        bool fVisible = false;
        hr = ApplyProjectedMeshTo2DState(m_pState, pMesh, rcClip, &matTextureToIdeal, nullptr, &fVisible, &rcTexture, nullptr);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 328);
        }
        else if (fVisible)
        {
            m_pContext->Get3DBrushContext(rcTexture, reinterpret_cast<const CMILMatrix *>(&matTextureToIdeal), &pBrushContext);
            if (!(m_pContext->m_flags & 0x20))
                pOptions->interpolationMode = (m_pContext->m_flags & 0x40) ? MilBitmapInterpolationMode::TriLinear
                                                                            : MilBitmapInterpolationMode::Anisotropic;

            CBrushRealizer *pRealizer = nullptr;
            hr = m_pContext->GetBrushRealizer(pBrush, pBrushContext, &pRealizer);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 367);
            }
            else
            {
                hr = m_pTarget->DrawMesh3D(m_pState, pBrushContext, pMesh, pRealizer, nullptr);
                if (FAILED(hr))
                    DoStackCapture(hr, 379);
            }
            if (pRealizer)
            {
                pRealizer->FreeRealizationResources();
                pRealizer->Release();
            }
        }
    }

    m_pState->m_pRenderOptions->interpolationMode = savedInterpolation;
    return hr;
}
