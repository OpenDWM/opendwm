// docs/CTessellator.md: triangulation of the swept chains.

#include "CTessellator.h"

typedef CScanner::CChain CChain;
typedef CTessellator::CVertexRef CVertexRef;

// Mask of the chains that do not bound a band.
static const WORD c_wNotABoundary = CScanner::CHAIN_REDUNDANT | CScanner::CHAIN_COINCIDENT_PAIR | CScanner::CHAIN_DISCARDED;

// ---------------------------------------------------------------------------------------------------------------------
// CVertexRef, CVertexRefPool

// 0x7FF4E0D1D44 CTessellator::CVertexRef::Initialize
void CTessellator::CVertexRef::Initialize(const CVertex *pVertex)
{
    m_pNext = nullptr;
    m_pPrev = nullptr;
    m_pVertex = pVertex;
}

// 0x7FF4E0D1AA8 CTessellator::CVertexRef::LinkTo
void CTessellator::CVertexRef::LinkTo(CVertexRef *pNext)
{
    m_pNext = pNext;
    if (pNext)
        pNext->m_pPrev = this;
}

// 0x7FF4E0D3458 CTessellator::CVertexRef::Split
// A copy of this reference takes over the rest of the chain; NULL when the pool cannot grow.
CVertexRef *CTessellator::CVertexRef::Split(CVertexRefPool &pool)
{
    CVertexRef *pRef = nullptr;
    HRESULT hr = pool.m_block.Allocate(&pRef);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 161);
        return pRef;
    }
    pRef->m_pVertex = m_pVertex;
    pRef->LinkTo(m_pNext);
    pRef->m_pPrev = nullptr;
    m_pNext = nullptr;
    return pRef;
}

// 0x7FF4E0D1D00 CTessellator::CVertexRefPool::AllocateVertexRef
CVertexRef *CTessellator::CVertexRefPool::AllocateVertexRef(const CVertex *pVertex)
{
    CVertexRef *pRef = nullptr;
    HRESULT hr = m_block.Allocate(&pRef);
    if (FAILED(hr))
        DoStackCapture(hr, 130);
    else
        pRef->Initialize(pVertex);
    return pRef;
}

// ---------------------------------------------------------------------------------------------------------------------
// CTessellator

// The triangle back in the input coordinates (double, then float).
HRESULT CTessellator::SendTriangle(const CVertex *pA, const CVertex *pB, const CVertex *pC, UINT line)
{
    double rScale = m_rInverseScale;
    MilPoint2F rgPoints[3];
    rgPoints[0].X = (float)(rScale * pA->m_pt.X + m_rCenterX);
    rgPoints[0].Y = (float)(rScale * pA->m_pt.Y + m_rCenterY);
    rgPoints[1].X = (float)(rScale * pB->m_pt.X + m_rCenterX);
    rgPoints[1].Y = (float)(rScale * pB->m_pt.Y + m_rCenterY);
    rgPoints[2].X = (float)(rScale * pC->m_pt.X + m_rCenterX);
    rgPoints[2].Y = (float)(rScale * pC->m_pt.Y + m_rCenterY);
    HRESULT hr = m_pSink->AddTriangle(rgPoints);
    if (FAILED(hr))
        DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0D1694 CTessellator::ProcessCurrentVertex
HRESULT CTessellator::ProcessCurrentVertex(CChain *pChain)
{
    CVertexRef *pRef = m_refs.AllocateVertexRef(pChain->m_pCursor);
    if (!pRef)
    {
        DoStackCapture(E_OUTOFMEMORY, 651);
        return E_OUTOFMEMORY;
    }
    if (IsRightBoundary(pChain))
        return ProcessAsRight(pChain, pRef);
    return ProcessAsLeft(pChain, pRef);
}

// 0x7FF4E0D1700 CTessellator::ProcessAsRight
// A new vertex on a band's right boundary: appended to the reflex chain, then triangles are cut off while the corner
// at the previous vertex is convex.
// The orientation test uses plain doubles on grid coordinates; the products can exceed 2^53 (dwmcore.md section 16.6).
HRESULT CTessellator::ProcessAsRight(CChain *pChain, CVertexRef *pRef)
{
    CVertexRef *pTail = (CVertexRef *)pChain->m_pOwnerData;
    double x = pRef->m_pVertex->m_pt.X;
    double y = pRef->m_pVertex->m_pt.Y;
    if (!pTail)
    {
        DoStackCapture(MILERR_SCANNER_FAILED, 693);
        return MILERR_SCANNER_FAILED;
    }

    pTail->LinkTo(pRef);
    pChain->m_pOwnerData = pRef;
    HRESULT hr = S_OK;
    for (CVertexRef *pA = pRef->m_pPrev; pA;)
    {
        CVertexRef *pB = pA->m_pPrev;
        if (!pB)
            break;
        const CVertex *a = pA->m_pVertex, *b = pB->m_pVertex;
        if ((a->m_pt.X - b->m_pt.X) * (y - a->m_pt.Y) - (x - a->m_pt.X) * (a->m_pt.Y - b->m_pt.Y) > 0.0)
            break;
        hr = SendTriangle(pRef->m_pVertex, a, b, 706);
        if (FAILED(hr))
            return hr;
        pB->LinkTo(pRef);
        m_refs.Free(pA);
        pA = pB;
    }
    return hr;
}

// 0x7FF4E0D1A10 CTessellator::ProcessAsLeft
// The mirror image of ProcessAsRight: the reflex chain is walked through m_pNext.
HRESULT CTessellator::ProcessAsLeft(CChain *pChain, CVertexRef *pRef)
{
    CVertexRef *pHead = (CVertexRef *)pChain->m_pOwnerData;
    double x = pRef->m_pVertex->m_pt.X;
    double y = pRef->m_pVertex->m_pt.Y;
    if (!pHead)
    {
        DoStackCapture(MILERR_SCANNER_FAILED, 741);
        return MILERR_SCANNER_FAILED;
    }

    pRef->LinkTo(pHead);
    pChain->m_pOwnerData = pRef;
    HRESULT hr = S_OK;
    for (CVertexRef *pA = pRef->m_pNext; pA;)
    {
        CVertexRef *pB = pA->m_pNext;
        if (!pB)
            break;
        const CVertex *a = pA->m_pVertex, *b = pB->m_pVertex;
        if ((a->m_pt.X - x) * (b->m_pt.Y - a->m_pt.Y) - (b->m_pt.X - a->m_pt.X) * (a->m_pt.Y - y) > 0.0)
            break;
        hr = SendTriangle(pRef->m_pVertex, a, b, 754);
        if (FAILED(hr))
            return hr;
        pRef->LinkTo(pB);
        m_refs.Free(pA);
        pA = pB;
    }
    return hr;
}

// 0x7FF4E0D1B30 CTessellator::ProcessTheJunction
// The band changes at a junction: the ending boundaries get their last vertex; then a band continues through the
// junction (the first starting chain is a right boundary that takes over the ending band), is split by the junction
// (no ending chains), or new bands start; when nothing starts, two bands merge.
HRESULT CTessellator::ProcessTheJunction()
{
    HRESULT hr = S_OK;
    UINT line;
    CChain *pStartFirst = CChain::GoRightWhileRedundant(m_junction.m_pSeqFirst, c_wNotABoundary);
    CChain *pStartLast = CChain::GoLeftWhileRedundant(m_junction.m_pSeqLast, c_wNotABoundary);
    CChain *pEndFirst = CChain::GoRightWhileRedundant(m_junction.m_pEndFirst, c_wNotABoundary);
    CChain *pEndLast = CChain::GoLeftWhileRedundant(m_junction.m_pEndLast, c_wNotABoundary);
    if (!pStartFirst && !pEndFirst)
        return hr;

    if (pEndFirst)
    {
        if (!pEndLast)
        {
            hr = MILERR_SCANNER_FAILED;
            DoStackCapture(hr, 228);
            return hr;
        }
        hr = ProcessAllTails(pEndFirst, pEndLast);
        if (FAILED(hr))
        {
            line = 231;
            goto Error;
        }
    }

    if (pStartFirst)
    {
        CChain *pLast = nullptr;
        if (!IsRightBoundary(pStartFirst))
        {
            pLast = pStartLast;
        }
        else if (pEndFirst)
        {
            pStartFirst->m_pOwnerData = pEndFirst->m_pOwnerData;
            pEndFirst->m_pOwnerData = nullptr;
            if (pStartFirst == pStartLast)
                return hr;
            pStartFirst = CChain::GoRightWhileRedundant(pStartFirst->m_pRight, c_wNotABoundary);
            pLast = pStartLast;
        }
        else
        {
            hr = SplitTheBand(pStartFirst, pStartLast);
            if (FAILED(hr))
            {
                line = 264;
                goto Error;
            }
            pStartFirst = CChain::GoRightWhileRedundant(pStartFirst->m_pRight, c_wNotABoundary);
            if (pStartFirst != pStartLast)
                pLast = CChain::GoLeftWhileRedundant(pStartLast->m_pLeft, c_wNotABoundary);
        }

        if (!pStartFirst || !pLast)
            return hr;
        hr = CreateBands(pStartFirst, pLast);
        if (FAILED(hr))
        {
            line = 280;
            goto Error;
        }
        return hr;
    }

    if (IsRightBoundary(pEndFirst))
    {
        hr = MergeTheBands(pEndFirst, pEndLast);
        if (FAILED(hr))
        {
            line = 288;
            goto Error;
        }
    }
    return hr;

Error:
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0D1C3C CTessellator::CreateBands
// Pairs the starting chains (left, right) into new bands with the junction vertex as their reflex chain; a left
// boundary without a right partner continues the band of the last ending chain.
HRESULT CTessellator::CreateBands(CChain *pFirst, CChain *pLast)
{
    HRESULT hr = S_OK;
    UINT line;
    CChain *pLeft = pFirst;
    while (pLeft != pLast)
    {
        if (IsRightBoundary(pLeft))
        {
            line = 378;
            goto Failed;
        }
        CChain *pRight = CChain::GoRightWhileRedundant(pLeft->m_pRight, c_wNotABoundary);
        if (!IsRightBoundary(pRight))
        {
            line = 383;
            goto Failed;
        }
        CVertexRef *pRef = m_refs.AllocateVertexRef(pLeft->m_pFirst);
        if (!pRef)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 387);
            return hr;
        }
        pLeft->m_pOwnerData = pRef;
        pRight->m_pOwnerData = pRef;
        if (pRight == pLast)
            return hr;
        pLeft = CChain::GoRightWhileRedundant(pRight->m_pRight, c_wNotABoundary);
    }

    {
        CChain *pEnd = CChain::GoLeftWhileRedundant(m_junction.m_pEndLast, c_wNotABoundary);
        if (pEnd)
        {
            pLeft->m_pOwnerData = pEnd->m_pOwnerData;
            pEnd->m_pOwnerData = nullptr;
            return hr;
        }
        line = 406;
    }
Failed:
    hr = MILERR_SCANNER_FAILED;
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0D1D60 CTessellator::ProcessAllTails
// The last vertex of each ending boundary (the result of the last one is returned; the others are not checked).
HRESULT CTessellator::ProcessAllTails(CChain *pFirst, CChain *pLast)
{
    HRESULT hr = S_OK;
    for (CChain *p = pFirst; p;)
    {
        CVertexRef *pRef = m_refs.AllocateVertexRef(p->m_pLast);
        if (!pRef)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 329);
            return hr;
        }
        if (IsRightBoundary(p))
            hr = ProcessAsRight(p, pRef);
        else
            hr = ProcessAsLeft(p, pRef);
        if (pLast == p)
            return hr;
        p = CChain::GoRightWhileRedundant(p->m_pRight, c_wNotABoundary);
    }
    return hr;
}

// 0x7FF4E0D3250 CTessellator::MergeTheBands
// Two bands meet at the junction (a right boundary and the next left boundary end there): their reflex chains join.
HRESULT CTessellator::MergeTheBands(CChain *pLeft, CChain *pRight)
{
    HRESULT hr = S_OK;
    UINT line;
    if (!pLeft || !pRight || pLeft == pRight)
    {
        line = 445;
        goto Failed;
    }
    {
        CVertexRef *pLeftRef = (CVertexRef *)pLeft->m_pOwnerData;
        CVertexRef *pRightRef = (CVertexRef *)pRight->m_pOwnerData;
        if (!pLeftRef || !pRightRef)
        {
            line = 452;
            goto Failed;
        }
        if (pLeftRef->m_pPrev)
        {
            pLeftRef->m_pPrev->LinkTo(pRightRef);
            m_refs.Free(pLeftRef);
        }
        else
        {
            CChain *pBoundary = CChain::GoLeftWhileRedundant(m_junction.m_pLeft, c_wNotABoundary);
            if (!pBoundary)
                return MILERR_SCANNER_FAILED;
            if (pBoundary->m_pOwnerData)
                m_refs.Free((CVertexRef *)pBoundary->m_pOwnerData);
            pBoundary->m_pOwnerData = pRightRef;
            pRightRef->m_pPrev = nullptr;
        }
        return hr;
    }

Failed:
    hr = MILERR_SCANNER_FAILED;
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0D34F4 CTessellator::SplitTheBand
// The junction lies inside a band: its reflex chain is cut at the lowest vertex, and the starting chains connect to
// the two halves.
HRESULT CTessellator::SplitTheBand(CChain *pLeft, CChain *pRight)
{
    HRESULT hr;
    UINT line;
    CVertexRef *pRef, *pNew;
    CChain *pNext, *pPrev;
    if (!pLeft || !pRight || pLeft == pRight)
    {
        line = 518;
        goto Failed;
    }
    {
        CChain *pBoundary = CChain::GoLeftWhileRedundant(m_junction.m_pLeft, c_wNotABoundary);
        if (!pBoundary)
        {
            line = 525;
            goto Failed;
        }

        pRef = (CVertexRef *)pBoundary->m_pOwnerData;
        for (CVertexRef *p = pRef->m_pNext; p; p = p->m_pNext)
        {
            double y = p->m_pVertex->m_pt.Y;
            double yRef = pRef->m_pVertex->m_pt.Y;
            if (yRef <= y && (y != yRef || pRef->m_pVertex->m_pt.X <= p->m_pVertex->m_pt.X))
                break;
            pRef = p;
        }
    }

    pNew = pRef->Split(m_refs);
    if (!pNew)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 536);
        return hr;
    }
    if (!pNew->m_pNext)
    {
        CChain *pBoundary = CChain::GoRightWhileRedundant(m_junction.m_pRight, c_wNotABoundary);
        if (!pBoundary)
        {
            line = 544;
            goto Failed;
        }
        pBoundary->m_pOwnerData = pNew;
    }

    hr = Connect(pLeft, pRef);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 551);
        return hr;
    }
    hr = Connect(pRight, pNew);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 554);
        return hr;
    }
    pNext = CChain::GoRightWhileRedundant(pLeft->m_pRight, c_wNotABoundary);
    if (!pNext)
    {
        line = 558;
        goto Failed;
    }
    if (pNext == pRight)
        return hr;
    pPrev = CChain::GoLeftWhileRedundant(pRight->m_pLeft, c_wNotABoundary);
    if (!pPrev)
    {
        line = 563;
        goto Failed;
    }
    hr = CreateBands(pNext, pPrev);
    if (FAILED(hr))
        DoStackCapture(hr, 565);
    return hr;

Failed:
    hr = MILERR_SCANNER_FAILED;
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0D362C CTessellator::Connect
// A starting chain joins an existing reflex chain at its first vertex.
HRESULT CTessellator::Connect(CChain *pChain, CVertexRef *pRef)
{
    CVertexRef *pNew = m_refs.AllocateVertexRef(pChain->m_pFirst);
    if (!pNew)
    {
        DoStackCapture(E_OUTOFMEMORY, 608);
        return E_OUTOFMEMORY;
    }
    pChain->m_pOwnerData = pRef;
    HRESULT hr;
    if (!IsRightBoundary(pChain))
    {
        hr = ProcessAsLeft(pChain, pNew);
        if (FAILED(hr))
            DoStackCapture(hr, 618);
    }
    else
    {
        hr = ProcessAsRight(pChain, pNew);
        if (FAILED(hr))
            DoStackCapture(hr, 614);
    }
    return hr;
}
