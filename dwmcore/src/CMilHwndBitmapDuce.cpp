// docs/CMilHwndBitmapDuce.md (OpenDWM; 10240's CHwndBitmap)

#include "CMilHwndBitmapDuce.h"

#include "CComposition.h"
#include "CDrawingContext.h"
#include "CMILMatrix.h"
#include "CMilCachedVisualImageDuce.h"
#include "CPreComputeContext.h"
#include "CWindowManager.h"
#include "CWindowNode.h"
#include "milcore.h"

CMilHwndBitmapDuce::~CMilHwndBitmapDuce()
{
    m_pComposition->m_pWindowManager->RemoveHwndBitmap(this);
    UnRegisterNotifier(m_pNode);
}

bool CMilHwndBitmapDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_HWNDBITMAP || type == TYPE_DCOMPCONTENT;
}

// 10240's ProcessUpdate 0x18010B550: the window manager shows the window's node (CWindowManager::AddHwndBitmap
// 0x1800E8E7C).
HRESULT CMilHwndBitmapDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_HWNDBITMAP *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_hwnd = pCmd->hwnd;
    return TraceHR(m_pComposition->m_pWindowManager->AddHwndBitmap(this), 43501);
}

// 10240's SetVisual 0x180006E44: registered on the node, a change in its tree is a change of the bitmap
// (CMilVisual::PropagateFlags notifies the tree's listeners).
HRESULT CMilHwndBitmapDuce::SetNode(CWindowNode *pNode)
{
    if (pNode == m_pNode)
        return S_OK;
    if (pNode)
    {
        HRESULT hr = RegisterNotifier(pNode);
        if (FAILED(hr))
            return TraceHR(hr, 43502);
    }
    CWindowNode *pOld = m_pNode;
    m_pNode = pNode;
    UnRegisterNotifierInternal(pOld);
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// 10240's Draw 0x180006F90: the node's tree (CDrawingContext::DrawVisual) without the node's own offset, as 10240's
// DrawVisual draws it with the flag ProcessUpdate sets.
HRESULT CMilHwndBitmapDuce::Draw(CDrawingContext *pContext)
{
    if (!m_pNode || m_fInUse)
        return S_OK;
    float x, y;
    m_pNode->GetWalkOffset(&x, &y);
    CMILMatrix matrix;
    matrix.SetToIdentity();
    matrix.SetTranslation(-x, -y);
    HRESULT hr = pContext->PushTransform(&matrix, true);
    if (FAILED(hr))
        return TraceHR(hr, 43503);
    m_fInUse = true;
    hr = pContext->DrawVisual(m_pNode);
    m_fInUse = false;
    pContext->PopTransform();
    return TraceHR(hr, 43504);
}

// 10240's GetBoundsInternal 0x180007040: the node tree's bounds without the node's own offset, brought up to date first
// as DrawVisual brings them.
HRESULT CMilHwndBitmapDuce::GetBounds(CMilRectF *prcBounds)
{
    *prcBounds = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
    if (!m_pNode || m_fInUse)
        return S_OK;
    CPreComputeContext *pPreCompute = nullptr;
    HRESULT hr = CPreComputeContext::Create(m_pComposition, &pPreCompute);
    if (FAILED(hr))
        return TraceHR(hr, 43505);
    m_fInUse = true;
    hr = CMilCachedVisualImageDuce::PreComputeHelper(pPreCompute, m_pNode);
    m_fInUse = false;
    delete pPreCompute;
    if (FAILED(hr))
        return TraceHR(hr, 43506);
    float x, y;
    m_pNode->GetWalkOffset(&x, &y);
    const CMilRectF &rc = m_pNode->m_rcBounds;
    *prcBounds = CMilRectF(rc.left - x, rc.top - y, rc.right - x, rc.bottom - y);
    return S_OK;
}
