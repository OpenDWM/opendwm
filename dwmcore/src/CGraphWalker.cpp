// docs/CGraphWalker.md

#include "CGraphWalker.h"

// 0x7FF4E0E4E60 CGraphWalker::CGraphWalker
CGraphWalker::CGraphWalker(Direction direction)
{
    m_direction = direction;
    Initialize();
}

// 0x7FF4E0B6720 CGraphWalker::Initialize
void CGraphWalker::Initialize()
{
    m_cDepth = 0;
    m_pNode = nullptr;
    m_pParent = nullptr;
    m_frames.Clear();
}

// 0x7FF4E0B63EC CGraphWalker::BeginWalk
void CGraphWalker::BeginWalk(IGraphNode *pRoot)
{
    m_pNode = pRoot;
    m_cDepth = 0;
    m_pParent = nullptr;
    m_index = 0;
}

// 0x7FF4E0B66A4 CGraphWalker::EndWalk
void CGraphWalker::EndWalk()
{
    Initialize();
    m_frames.Optimize();
}

// 0x7FF4E0B8530 CGraphWalker::GotoFirstChild
// S_FALSE when the node has no children.
HRESULT CGraphWalker::GotoFirstChild(IGraphNode **ppNode)
{
    UINT cChildren = m_pNode->GetChildrenCount();
    if (!cChildren)
    {
        *ppNode = nullptr;
        return S_FALSE;
    }

    CFrame frame;
    frame.pParent = m_pParent;
    frame.index = m_index;
    HRESULT hr = m_frames.Push(frame);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 121);
        return hr;
    }

    m_index = m_direction == DirectionEncrypt ? 0 : cChildren - 1;
    IGraphNode *pChild = m_pNode->GetChildAt(m_index);
    ++m_cDepth;
    m_pParent = m_pNode;
    m_pNode = pChild;
    *ppNode = pChild;
    return hr;
}

// 0x7FF4E0B6410 CGraphWalker::GotoSibling
// S_FALSE at the last sibling.
HRESULT CGraphWalker::GotoSibling(IGraphNode **ppNode)
{
    UINT index = m_index;
    if (m_pParent
        && ((m_direction == DirectionEncrypt && index != 0xFFFFFFFF && index + 1 < m_pParent->GetChildrenCount())
            || (m_direction == DirectionBackward && index != 0)))
    {
        UINT next = m_direction == DirectionEncrypt ? index + 1 : index - 1;
        IGraphNode *pNode = m_pParent->GetChildAt(next);
        m_index = next;
        m_pNode = pNode;
        *ppNode = pNode;
        return S_OK;
    }

    *ppNode = nullptr;
    return S_FALSE;
}

// 0x7FF4E0B674C CGraphWalker::GotoParent
void CGraphWalker::GotoParent(IGraphNode **ppNode)
{
    if (!m_cDepth)
    {
        *ppNode = nullptr;
        return;
    }

    CFrame frame = {};
    m_frames.Pop(&frame);
    IGraphNode *pNode = m_pParent;
    --m_cDepth;
    m_pNode = pNode;
    m_pParent = frame.pParent;
    *ppNode = pNode;
    m_index = frame.index;
}

// PORT10: OpenDWM: the parent, then each frame's parent, are the current node's ancestors in this walk.
bool CGraphWalker::IsOnPath(const IGraphNode *pNode) const
{
    if (!pNode)
        return false;
    if (m_pParent == pNode)
        return true;
    const CFrame *pFrames = m_frames.GetData();
    for (UINT i = 0; i < m_frames.GetCount(); ++i)
    {
        if ((pFrames + i)->pParent == pNode)
            return true;
    }
    return false;
}

// 0x7FF4E0B6570 CGraphIterator::Walk
// A node entered twice (a cycle) is left at once, without its sink calls.
HRESULT CGraphIterator::Walk(IGraphNode *pRoot, IGraphIteratorSink *pSink)
{
    HRESULT hr = S_OK;
    UINT line = 0;
    BeginWalk(pRoot);

    IGraphNode *pNode = m_pNode;
    IGraphNode *pNext;
    for (;;)
    {
        // Down the tree.
        bool fSkipPost = false;
        if (pNode->EnterNode())
        {
            int fVisitChildren;
            hr = pSink->PreSubgraph(&fVisitChildren);
            if (FAILED(hr))
            {
                line = 303;
                goto Failed;
            }
            if (fVisitChildren)
            {
                pNext = nullptr;
                hr = GotoFirstChild(&pNext);
                if (FAILED(hr))
                {
                    line = 309;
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

        // Up the tree, until a sibling is found.
        for (;;)
        {
            if (fSkipPost)
            {
                fSkipPost = false;
            }
            else
            {
                hr = pSink->PostSubgraph();
                if (FAILED(hr))
                {
                    line = 338;
                    goto Failed;
                }
            }

            pNode->LeaveNode();
            pNext = nullptr;
            hr = GotoSibling(&pNext);
            if (FAILED(hr))
            {
                line = 349;
                goto Failed;
            }
            if (pNext)
                break;

            pNext = nullptr;
            GotoParent(&pNext);
            if (!pNext)
                goto Done;
            pNode = pNext;
        }
        pNode = pNext;
    }

Failed:
    DoStackCapture(hr, line);

Done:
    if (hr == S_FALSE)
        hr = S_OK;
    if (FAILED(hr))
    {
        // Leave every node still entered.
        while (pNode)
        {
            if (!pNode->CanEnterNode())
                pNode->LeaveNode();
            GotoParent(&pNode);
        }
    }
    EndWalk();
    return hr;
}
