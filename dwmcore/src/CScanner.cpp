// docs/CScanner.md: the sweep-line scan converter.

#include "CScanner.h"

using namespace RobustIntersections;

typedef CScanner::CChain CChain;
typedef CScanner::CVertex CVertex;

// ---------------------------------------------------------------------------------------------------------------------
// CEdgeIntersection, CIntersectionResult

// 0x7FF4E16D360 CScanner::CEdgeIntersection::Copy
void CScanner::CEdgeIntersection::Copy(const CEdgeIntersection &other)
{
    m_fOnCD = other.m_fOnCD;
    m_location = other.m_location;
    m_pOtherEdge = other.m_pOtherEdge;
    m_pRecord = other.m_pRecord;
}

// 0x7FF4E16D384 CScanner::CEdgeIntersection::GetParameterAlongSegment
double CScanner::CEdgeIntersection::GetParameterAlongSegment() const
{
    if (m_fOnCD == 0)
        return m_pRecord->ParameterAlongAB();
    return m_pRecord->ParameterAlongCD();
}

// 0x7FF4E16D3A8 CScanner::CEdgeIntersection::CompareWithSameSegmentIntersection
// Two crossings on the same edge, by their parameter along it (negated: the sweep runs backwards along the edge).
RobustIntersections::COMPARISON CScanner::CEdgeIntersection::CompareWithSameSegmentIntersection(
    const CEdgeIntersection &other) const
{
    int pairing;
    if (m_fOnCD)
        pairing = (other.m_fOnCD != 0) + 2;
    else
        pairing = other.m_fOnCD != 0;
    return (COMPARISON)-(int)CLineSegmentIntersection::SortTransverseIntersectionsAlongCommonLineSegment(
        *m_pRecord, *other.m_pRecord, (CLineSegmentIntersection::PAIRING)pairing);
}

// 0x7FF4E0D0170 CScanner::CIntersectionResult::IntersectSegments
// Crosses the edges starting at the two vertices. True for a transverse crossing that is not at either start point;
// an end point is recorded exactly.
bool CScanner::CIntersectionResult::IntersectSegments(const CVertex *pEdgeA, const CVertex *pEdgeB,
                                                      CLineSegmentIntersection::LOCATION &locA,
                                                      CLineSegmentIntersection::LOCATION &locB)
{
    const CVertex *pStartA = pEdgeA->GetEdgeStart(), *pEndA = pEdgeA->GetEdgeEnd();
    const CVertex *pStartB = pEdgeB->GetEdgeStart(), *pEndB = pEdgeB->GetEdgeEnd();
    double rgA[4] = {pStartA->m_pt.X, pStartA->m_pt.Y, pEndA->m_pt.X, pEndA->m_pt.Y};
    double rgB[4] = {pStartB->m_pt.X, pStartB->m_pt.Y, pEndB->m_pt.X, pEndB->m_pt.Y};
    if (m_pRecord->PairwiseIntersect(rgA, rgB, locA, locB) != CLineSegmentIntersection::KIND_TRANSVERSE
        || locA == CLineSegmentIntersection::LOCATION_START || locB == CLineSegmentIntersection::LOCATION_START)
    {
        return false;
    }

    m_fOnCD = 0;
    m_pOtherEdge = pEdgeB;
    if (locA == CLineSegmentIntersection::LOCATION_END)
    {
        m_fExact = true;
        m_pt = pEdgeA->GetEdgeEnd()->m_pt;
    }
    else if (locB == CLineSegmentIntersection::LOCATION_END)
    {
        m_fExact = true;
        m_pt = pEdgeB->GetEdgeEnd()->m_pt;
    }
    else
    {
        m_fExact = false;
    }
    return true;
}

// 0x7FF4E0CE8F4 CScanner::CIntersectionResult::FormDualIntersectionOnCD
// The same crossing seen from the other edge (the record's CD side).
void CScanner::CIntersectionResult::FormDualIntersectionOnCD(const CIntersectionResult &other, const CVertex *pEdge)
{
    m_fOnCD = other.m_fOnCD;
    m_location = other.m_location;
    m_pOtherEdge = other.m_pOtherEdge;
    m_pRecord = other.m_pRecord;
    m_fExact = other.m_fExact;
    m_pt = other.m_pt;
    m_fOnCD = 1;
    m_pOtherEdge = pEdge;
}

// ---------------------------------------------------------------------------------------------------------------------
// CVertex

// 0x7FF4E0D0EE4 CScanner::CVertex::InitializeAtPoint
void CScanner::CVertex::InitializeAtPoint(const GpPointR &pt, bool fGridPoint)
{
    m_pt = pt;
    m_pPrev = nullptr;
    m_pNext = nullptr;
    m_fSmooth = false;
    m_pPartner = nullptr;
    if (fGridPoint)
    {
        m_kind = KIND_POINT;
    }
    else
    {
        m_edge.m_location = CLineSegmentIntersection::LOCATION_UNKNOWN;
        m_kind = KIND_SPLIT_POINT;
    }
}

// 0x7FF4E16D3E8 CScanner::CVertex::InitializeAtIntersection
void CScanner::CVertex::InitializeAtIntersection(const CEdgeIntersection &edge, const GpPointR &ptApprox)
{
    m_kind = KIND_INTERSECTION;
    m_edge.Copy(edge);
    m_edge.m_location = CLineSegmentIntersection::LOCATION_UNKNOWN;
    m_pt = ptApprox;
    m_pPrev = nullptr;
    m_pNext = nullptr;
    m_pPartner = nullptr;
    m_fSmooth = false;
}

// 0x7FF4E0D00C0 CScanner::CVertex::InitializeAsCopy
// Everything but the chain links.
void CScanner::CVertex::InitializeAsCopy(const CVertex &other)
{
    m_kind = other.m_kind;
    m_pt = other.m_pt;
    m_fSmooth = other.m_fSmooth;
    m_pPartner = other.m_pPartner;
    m_edge.m_fOnCD = other.m_edge.m_fOnCD;
    m_edge.m_location = other.m_edge.m_location;
    m_edge.m_pOtherEdge = other.m_edge.m_pOtherEdge;
    m_pPrev = nullptr;
    m_pNext = nullptr;
    m_edge.m_pRecord = other.m_edge.m_pRecord;
}

// 0x7FF4E0CE934 CScanner::CVertex::InsertAsTail
void CScanner::CVertex::InsertAsTail(CVertex *&pTail)
{
    pTail->m_pNext = this;
    pTail->m_pPartner = this;
    m_pNext = nullptr;
    m_pPartner = nullptr;
    m_pPrev = pTail;
    pTail = this;
}

// 0x7FF4E0CF0B8 CScanner::CVertex::InsertAsHead
void CScanner::CVertex::InsertAsHead(CVertex *&pHead)
{
    m_pNext = pHead;
    m_pPartner = pHead;
    pHead->m_pPrev = this;
    pHead = this;
}

// 0x7FF4E0D88CC CScanner::CVertex::LinkEdgeTo
// Makes pNext follow this vertex; the vertices on the edge up to the next grid point get the edge's start as partner,
// and the start gets that grid point.
void CScanner::CVertex::LinkEdgeTo(CVertex *pNext)
{
    m_pNext = pNext;
    if (pNext)
        pNext->m_pPrev = this;

    CVertex *pStart = m_kind ? m_pPartner : this;
    CVertex *p = m_pNext;
    if (!p)
        return;
    while (p && p->m_kind != KIND_POINT)
    {
        p->m_pPartner = pStart;
        p = p->m_pNext;
    }
    if (p && pStart)
        pStart->m_pPartner = p;
}

// 0x7FF4E16D440 CScanner::CVertex::Attach
// Takes over pOther's successors (the vertex that ends one chain replaces the start of the next).
void CScanner::CVertex::Attach(CVertex *pOther)
{
    m_pNext = pOther->m_pNext;
    m_pPartner = pOther->m_pPartner;
    if (m_pNext)
        m_pNext->m_pPrev = this;

    // The original's loop does not advance (it would spin on a vertex of kind 1 or 2); its only caller,
    // CChainList::EndFigure, joins chains of grid points, so the loop never runs.
    for (CVertex *p = m_pNext; p && p->m_kind != KIND_POINT; p = p->m_pNext)
        p->m_pPartner = this;
}

// 0x7FF4E0CEE18 CScanner::CVertex::CompareWith
// The sweep order: by y, then x (1: this comes first in the sweep, i.e. it is greater).
RobustIntersections::COMPARISON CScanner::CVertex::CompareWith(const CVertex *pOther) const
{
    if (IsPoint())
    {
        if (!pOther->IsPoint())
        {
            double rgPoint[2] = {m_pt.X, m_pt.Y};
            return (COMPARISON)-(int)CLineSegmentIntersection::YXSortTransverseIntersectionAndPoint(
                *pOther->m_edge.m_pRecord, rgPoint);
        }
        double y = m_pt.Y, x = m_pt.X;
        double yOther = pOther->m_pt.Y, xOther = pOther->m_pt.X;
        if (yOther <= y)
        {
            if (y != yOther)
                return GREATER;
            if (xOther <= x)
            {
                if (x == xOther)
                    return EQUAL;
                return GREATER;
            }
        }
        return LESS;
    }

    if (pOther->IsPoint())
    {
        double rgPoint[2] = {pOther->m_pt.X, pOther->m_pt.Y};
        return CLineSegmentIntersection::YXSortTransverseIntersectionAndPoint(*m_edge.m_pRecord, rgPoint);
    }
    if (m_edge.m_pRecord != pOther->m_edge.m_pRecord)
        return CLineSegmentIntersection::YXSortTransverseIntersectionPair(*m_edge.m_pRecord, *pOther->m_edge.m_pRecord);
    return EQUAL;
}

// 0x7FF4E0CF220 CScanner::CVertex::LocateVertex
// The side of pOther relative to this vertex's edge (0 for a crossing of this very edge).
CLineSegmentIntersection::SIDEINDICATOR CScanner::CVertex::LocateVertex(const CVertex *pOther) const
{
    const CVertex *pStart = GetEdgeStart(), *pEnd = GetEdgeEnd();
    double rgLine[4] = {pStart->m_pt.X, pStart->m_pt.Y, pEnd->m_pt.X, pEnd->m_pt.Y};
    if (pOther->IsPoint())
    {
        double rgPoint[2] = {pOther->m_pt.X, pOther->m_pt.Y};
        return CLineSegmentIntersection::LocatePointRelativeToLine(rgPoint, rgLine);
    }
    if (pOther->m_edge.m_pOtherEdge != pStart)
        return pOther->m_edge.m_pRecord->LocateTransverseIntersectionRelativeToLine(rgLine);
    return RobustIntersections::SIGN_ZERO;
}

// 0x7FF4E0D02E8 CScanner::CVertex::Intersect
// Crosses this vertex's edge with pOther's; fIntersect when the crossing lies on both current sub-edges.
HRESULT CScanner::CVertex::Intersect(const CVertex *pOther, bool &fIntersect, CIntersectionResult &resultThis,
                                     CIntersectionResult &resultOther) const
{
    HRESULT hr = S_OK;
    fIntersect = false;
    if (!GetEdgeEnd() || !pOther->GetEdgeEnd())
    {
        hr = MILERR_SCANNER_FAILED;
        DoStackCapture(hr, 671);
        return hr;
    }

    CLineSegmentIntersection::LOCATION locThis, locOther;
    fIntersect = resultThis.IntersectSegments(GetEdgeStart(), pOther->GetEdgeStart(), locThis, locOther);
    if (fIntersect)
    {
        resultOther.FormDualIntersectionOnCD(resultThis, GetEdgeStart());
        fIntersect = QueryAndSetEdgeIntersection(locThis, resultThis);
        if (fIntersect)
            fIntersect = pOther->QueryAndSetEdgeIntersection(locOther, resultOther);
    }
    return hr;
}

// 0x7FF4E16D480 CScanner::CVertex::IntersectWithSegment
HRESULT CScanner::CVertex::IntersectWithSegment(const CVertex *pEdge, bool &fIntersect,
                                                CIntersectionResult &result) const
{
    HRESULT hr = S_OK;
    CLineSegmentIntersection::LOCATION locThis, locOther;
    fIntersect = result.IntersectSegments(GetEdgeStart(), pEdge, locThis, locOther);
    if (fIntersect && !QueryAndSetEdgeIntersection(locThis, result))
    {
        hr = MILERR_SCANNER_FAILED;
        DoStackCapture(hr, 743);
    }
    return hr;
}

// The order of a crossing (exact point or record) against a point vertex.
static RobustIntersections::COMPARISON CompareResultWithPoint(const CScanner::CIntersectionResult &result,
                                                             const CVertex *pVertex)
{
    if (result.m_fExact)
    {
        double y = result.m_pt.Y, x = result.m_pt.X;
        if (pVertex->m_pt.Y > y)
            return LESS;
        if (y != pVertex->m_pt.Y)
            return GREATER;
        if (pVertex->m_pt.X > x)
            return LESS;
        if (x == pVertex->m_pt.X)
            return EQUAL;
        return GREATER;
    }
    double rgPoint[2] = {pVertex->m_pt.X, pVertex->m_pt.Y};
    return CLineSegmentIntersection::YXSortTransverseIntersectionAndPoint(*result.m_pRecord, rgPoint);
}

// The order of a crossing against a crossing vertex on the same edge.
static RobustIntersections::COMPARISON CompareResultWithIntersection(const CScanner::CIntersectionResult &result,
                                                                    const CVertex *pVertex)
{
    if (result.m_fExact)
    {
        double rgPoint[2] = {result.m_pt.X, result.m_pt.Y};
        return (RobustIntersections::COMPARISON)-(int)CScanner::CLineSegmentIntersection::YXSortTransverseIntersectionAndPoint(
            *pVertex->m_edge.m_pRecord, rgPoint);
    }
    return result.CompareWithSameSegmentIntersection(pVertex->m_edge);
}

// 0x7FF4E0CE960 CScanner::CVertex::QueryAndSetEdgeIntersection
// Whether the crossing lies on this vertex's sub-edge (after this vertex, not beyond the next); sets its location
// on the sub-edge (interior, or at the next vertex).
bool CScanner::CVertex::QueryAndSetEdgeIntersection(CLineSegmentIntersection::LOCATION location,
                                                    CIntersectionResult &result) const
{
    const CVertex *pNext = m_pNext;
    if (m_kind == KIND_POINT)
    {
        if (pNext->m_kind == KIND_POINT)
        {
            result.m_location = location;
            return true;
        }
    }
    else
    {
        int cmp;
        if (m_kind == KIND_SPLIT_POINT)
            cmp = CompareResultWithPoint(result, this);
        else
            cmp = CompareResultWithIntersection(result, this);
        if ((UINT)cmp < 2)
            return false;

        if (pNext->m_kind == KIND_POINT)
        {
            if (location == CLineSegmentIntersection::LOCATION_END)
            {
                result.m_location = CLineSegmentIntersection::LOCATION_END;
                return true;
            }
            goto CompareWithNextPoint;
        }
    }

    {
        int cmp;
        if (pNext->m_kind != KIND_SPLIT_POINT)
        {
            cmp = CompareResultWithIntersection(result, pNext);
            goto Decide;
        }
    CompareWithNextPoint:
        cmp = CompareResultWithPoint(result, pNext);
    Decide:
        if (cmp == LESS)
            return false;
        result.m_location = cmp ? CLineSegmentIntersection::LOCATION_INTERIOR : CLineSegmentIntersection::LOCATION_END;
        return true;
    }
}

// 0x7FF4E16D4FC CScanner::CVertex::EvalIntersectApproxCoordinates
// The crossing's point from its parameter along this vertex's edge.
GpPointR CScanner::CVertex::EvalIntersectApproxCoordinates(const CEdgeIntersection &edge) const
{
    double t = edge.GetParameterAlongSegment();
    const CVertex *pStart = GetEdgeStart();
    const CVertex *pEnd = pStart->m_pPartner;
    GpPointR pt;
    pt.X = (pEnd->m_pt.X - pStart->m_pt.X) * t + pStart->m_pt.X;
    pt.Y = (pEnd->m_pt.Y - pStart->m_pt.Y) * t + pStart->m_pt.Y;
    return pt;
}

// ---------------------------------------------------------------------------------------------------------------------
// CChain

// 0x7FF4E0D0FD0 CScanner::CChain::Initialize
void CScanner::CChain::Initialize(CVertexPool *pVertexPool, CChainPool *pChainPool, MilFillMode::Enum fillMode,
                                  WORD wFlags)
{
    m_pVertexPool = pVertexPool;
    m_pChainPool = pChainPool;
    m_pRight = nullptr;
    m_pLeft = nullptr;
    m_wFlags = wFlags;
    m_pLast = nullptr;
    m_pFirst = nullptr;
    m_pCursor = nullptr;
    m_nWinding = 0;
    m_pOwnerData = nullptr;
    m_pNextInFigure = nullptr;
    m_uHeapIndex = 0;
    if (fillMode == MilFillMode::Winding)
    {
        m_pfnClassify = &CChain::ClassifyWinding;
        m_pfnContinue = &CChain::ContinueWinding;
    }
    else
    {
        m_pfnClassify = &CChain::ClassifyAlternate;
        m_pfnContinue = &CChain::ContinueAlternate;
    }
}

// 0x7FF4E0D0670 CScanner::CChain::Reset
void CScanner::CChain::Reset()
{
    m_pCursor = m_pFirst;
    m_pOwnerData = nullptr;
    m_pRight = nullptr;
    m_pLeft = nullptr;
}

// 0x7FF4E0D0E38 CScanner::CChain::StartWith
HRESULT CScanner::CChain::StartWith(const GpPointR &pt)
{
    HRESULT hr = m_pVertexPool->AllocateVertexAtPoint(pt, true, m_pCursor);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1173);
        return hr;
    }
    m_pFirst = m_pCursor;
    m_pLast = m_pCursor;
    return hr;
}

// 0x7FF4E0D0010 CScanner::CChain::StartWithCopyOf
HRESULT CScanner::CChain::StartWithCopyOf(const CVertex *pVertex)
{
    HRESULT hr = m_pVertexPool->CopyVertex(pVertex, m_pCursor);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1199);
        return hr;
    }
    m_pFirst = m_pCursor;
    m_pLast = m_pCursor;
    return hr;
}

// 0x7FF4E0CEFA8 CScanner::CChain::TryAdd
// Adds the point unless it reverses the chain's direction (fAccepted false: the caller starts a new chain).
HRESULT CScanner::CChain::TryAdd(const GpPointR &pt, bool &fUp, bool &fAccepted)
{
    HRESULT hr = S_OK;
    const CVertex *pCursor = m_pCursor;
    fUp = pt.Y > pCursor->m_pt.Y || (pCursor->m_pt.Y == pt.Y && pt.X > pCursor->m_pt.X);

    if (!m_pFirst->m_pNext)
    {
        if (fUp)
            m_wFlags |= CHAIN_DIRECTION_UP;
        else
            m_wFlags &= ~CHAIN_DIRECTION_UP;
        hr = InsertVertexAt(pt);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1293);
            return hr;
        }
    }
    else
    {
        if (fUp != ((m_wFlags & CHAIN_DIRECTION_UP) != 0))
        {
            fAccepted = false;
            return hr;
        }
        hr = InsertVertexAt(pt);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1281);
            return hr;
        }
    }
    fAccepted = true;
    return hr;
}

// 0x7FF4E0CF050 CScanner::CChain::InsertVertexAt
// The new vertex becomes the cursor, at the head of an upward chain (so every chain runs downwards), else the tail.
HRESULT CScanner::CChain::InsertVertexAt(const GpPointR &pt)
{
    HRESULT hr = m_pVertexPool->AllocateVertexAtPoint(pt, true, m_pCursor);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1229);
        return hr;
    }
    if (m_wFlags & CHAIN_DIRECTION_UP)
        m_pCursor->InsertAsHead(m_pFirst);
    else
        m_pCursor->InsertAsTail(m_pLast);
    return hr;
}

// 0x7FF4E16D5D0 CScanner::CChain::Append
// Joins pOther (which starts where this chain ends) to this chain; pOther's first vertex is freed.
void CScanner::CChain::Append(CChain *pOther)
{
    m_pLast->Attach(pOther->m_pFirst);
    m_pVertexPool->Free(pOther->m_pFirst);
    m_pLast = pOther->m_pLast;
}

// 0x7FF4E0CE9B8 CScanner::CChain::MoveOn
void CScanner::CChain::MoveOn()
{
    m_pCursor = m_pCursor->m_pNext;
}

// 0x7FF4E0D10C0 CScanner::CChain::InsertBetween
void CScanner::CChain::InsertBetween(CChain *pLeft, CChain *pRight)
{
    m_pLeft = pLeft;
    m_pRight = pRight;
    if (pLeft)
        pLeft->m_pRight = this;
    if (pRight)
        pRight->m_pLeft = this;
}

// 0x7FF4E0D0C38 CScanner::CChain::LinkLeftRight
void CScanner::CChain::LinkLeftRight(CChain *pLeft, CChain *pRight)
{
    if (pLeft)
        pLeft->m_pRight = pRight;
    if (pRight)
        pRight->m_pLeft = pLeft;
}

// 0x7FF4E0CE9CC CScanner::CChain::GoLeftWhileRedundant
// The first chain from this one leftwards with none of the mask's flags.
CChain *CScanner::CChain::GoLeftWhileRedundant(CChain *pChain, WORD wMask)
{
    CChain *p = pChain;
    while (p && (wMask & p->m_wFlags))
        p = p->m_pLeft;
    return p;
}

// 0x7FF4E0D0CE0 CScanner::CChain::GoRightWhileRedundant
CChain *CScanner::CChain::GoRightWhileRedundant(CChain *pChain, WORD wMask)
{
    CChain *p = pChain;
    while (p && (wMask & p->m_wFlags))
        p = p->m_pRight;
    return p;
}

// 0x7FF4E0CE9F0 CScanner::CChain::CoincidesWith
// Two single-edge chains ending at the same point.
bool CScanner::CChain::CoincidesWith(const CChain *pOther) const
{
    if (m_pFirst->m_pNext == m_pLast && pOther->m_pFirst->m_pNext == pOther->m_pLast)
        return m_pLast->CompareWith(pOther->m_pLast) == EQUAL;
    return false;
}

// 0x7FF4E0D89D0 CScanner::CChain::SplitAtVertex
// Cuts the chain at pVertex: a copy of it starts a new chain with the rest.
HRESULT CScanner::CChain::SplitAtVertex(CVertex *pVertex, CChain *&pNewChain)
{
    HRESULT hr = S_OK;
    pNewChain = nullptr;
    if (pVertex == m_pFirst || !pVertex->m_pNext)
        return hr;

    CVertex *pCopy;
    hr = m_pVertexPool->CopyVertex(pVertex, pCopy);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1476);
        return hr;
    }
    CChain *pChain = m_pChainPool->AllocateChain(*m_pVertexPool);
    pNewChain = pChain;
    if (!pChain)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 1485);
        return hr;
    }
    pChain->m_pLast = m_pLast;
    pChain->m_wFlags = m_wFlags & (CHAIN_DIRECTION_UP | 0x0001);
    pChain->m_pfnClassify = m_pfnClassify;
    pChain->m_pfnContinue = m_pfnContinue;
    pChain->m_pCursor = pCopy;
    pChain->m_pFirst = pCopy;
    pCopy->LinkEdgeTo(pVertex->m_pNext);
    pCopy->m_fSmooth = false;
    pVertex->LinkEdgeTo(nullptr);
    m_pLast = pVertex;
    return hr;
}

// 0x7FF4E0D8E5C CScanner::CChain::SplitAtExactPoint
// Splits the current edge at a grid point (no split when the point is the edge's end and that ends the chain).
HRESULT CScanner::CChain::SplitAtExactPoint(const GpPointR &pt, CChain *&pNewChain)
{
    HRESULT hr = S_OK;
    CVertex *pNext = m_pCursor->m_pNext;
    CVertex *pVertex = nullptr;
    pNewChain = nullptr;
    if (!pNext)
        return hr;

    hr = m_pVertexPool->AllocateVertexAtPoint(pt, false, pVertex);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1601);
        return hr;
    }
    if (pVertex->CompareWith(pNext) != EQUAL)
    {
        pVertex->LinkEdgeTo(m_pCursor->m_pNext);
        m_pCursor->LinkEdgeTo(pVertex);
    }
    else
    {
        m_pVertexPool->Free(pVertex);
        if (pNext == m_pLast)
            return hr;
        pVertex = pNext;
    }
    hr = SplitAtVertex(pVertex, pNewChain);
    if (FAILED(hr))
        DoStackCapture(hr, 1631);
    return hr;
}

// 0x7FF4E10B8A0 CScanner::CChain::SplitAtIntersection
// Splits the current edge at a crossing: at its end vertex, or at a new vertex (exact point or crossing record).
HRESULT CScanner::CChain::SplitAtIntersection(const CIntersectionResult &result, CChain *&pNewChain)
{
    HRESULT hr = S_OK;
    pNewChain = nullptr;
    CVertex *pNext = m_pCursor->m_pNext;
    if (!pNext)
        return hr;

    if (result.m_location == CLineSegmentIntersection::LOCATION_END)
    {
        if (pNext != m_pLast)
        {
            hr = SplitAtVertex(pNext, pNewChain);
            if (FAILED(hr))
                DoStackCapture(hr, 1535);
        }
        return hr;
    }

    CVertex *pVertex;
    if (result.m_fExact)
    {
        GpPointR pt = result.m_pt;
        hr = m_pVertexPool->AllocateVertexAtPoint(pt, false, pVertex);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1547);
            return hr;
        }
    }
    else
    {
        GpPointR pt = m_pCursor->EvalIntersectApproxCoordinates(result);
        hr = m_pVertexPool->AllocateVertexAtIntersection(result, pt, pVertex);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1552);
            return hr;
        }
    }
    pVertex->LinkEdgeTo(m_pCursor->m_pNext);
    m_pCursor->LinkEdgeTo(pVertex);
    hr = SplitAtVertex(pVertex, pNewChain);
    if (FAILED(hr))
        DoStackCapture(hr, 1564);
    return hr;
}

// 0x7FF4E0D8E00 CScanner::CChain::SplitAtIncidentVertex
// Splits the current edge where pVertex (a point, or a crossing of another edge) lies on it.
HRESULT CScanner::CChain::SplitAtIncidentVertex(const CVertex *pVertex, CIntersectionPool &pool, CChain *&pNewChain)
{
    HRESULT hr;
    if (pVertex->IsPoint())
    {
        hr = SplitAtExactPoint(pVertex->m_pt, pNewChain);
        if (FAILED(hr))
            DoStackCapture(hr, 1857);
        return hr;
    }

    CLineSegmentIntersection *pRecord;
    hr = pool.AllocateIntersection(pRecord);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1866);
        return hr;
    }
    CIntersectionResult result;
    result.m_pRecord = pRecord;
    bool fIntersect;
    hr = m_pCursor->IntersectWithSegment(pVertex->m_edge.m_pOtherEdge, fIntersect, result);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1870);
        return hr;
    }
    if (!fIntersect)
    {
        hr = m_pCursor->IntersectWithSegment(pVertex->GetEdgeStart(), fIntersect, result);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1875);
            return hr;
        }
        if (!fIntersect)
        {
            hr = MILERR_SCANNER_FAILED;
            DoStackCapture(hr, 1876);
            return hr;
        }
    }
    hr = SplitAtIntersection(result, pNewChain);
    if (FAILED(hr))
        DoStackCapture(hr, 1880);
    return hr;
}

// 0x7FF4E0D2570 CScanner::CChain::ClassifyWinding
// Nonzero rule: the winding number right of this chain; inside on the left only, or on both sides (redundant).
void CScanner::CChain::ClassifyWinding(const CChain *pLeft)
{
    short nLeft = pLeft ? pLeft->m_nWinding : 0;
    WORD wFlags = m_wFlags;
    short n = (short)(nLeft - 1);
    if (!(wFlags & CHAIN_DIRECTION_UP))
        n = (short)(nLeft + 1);
    m_nWinding = n;
    if (nLeft)
    {
        m_wFlags = wFlags | (n == 0 ? CHAIN_INSIDE_LEFT : CHAIN_REDUNDANT);
    }
    else if (m_nWinding == 0)
    {
        m_wFlags = wFlags | CHAIN_REDUNDANT;
    }
}

// 0x7FF4E0D8B10 CScanner::CChain::ContinueWinding
// The first chain of a junction continues the classification of the chain it replaces.
void CScanner::CChain::ContinueWinding(const CChain *pLeft)
{
    WORD wFlags = m_wFlags;
    short nLeft = pLeft->m_nWinding;
    if (((pLeft->m_wFlags & CHAIN_DIRECTION_UP) != 0) == ((wFlags & CHAIN_DIRECTION_UP) != 0))
    {
        m_nWinding = nLeft;
        m_wFlags = wFlags | (pLeft->m_wFlags & (CHAIN_INSIDE_LEFT | CHAIN_REDUNDANT));
        return;
    }

    m_nWinding = (m_wFlags & CHAIN_DIRECTION_UP) ? (short)(nLeft - 2) : (short)(nLeft + 2);
    WORD wLeftClass = pLeft->m_wFlags & (CHAIN_INSIDE_LEFT | CHAIN_REDUNDANT);
    if (wLeftClass == CHAIN_INSIDE_LEFT)
    {
        m_wFlags = wFlags | CHAIN_REDUNDANT;
    }
    else if (wLeftClass == CHAIN_REDUNDANT)
    {
        m_wFlags = m_nWinding ? (wFlags | CHAIN_REDUNDANT) : (wFlags | CHAIN_INSIDE_LEFT);
    }
}

// 0x7FF4E11D994 CScanner::CChain::ClassifyAlternate
void CScanner::CChain::ClassifyAlternate(const CChain *pLeft)
{
    if (pLeft && !(pLeft->m_wFlags & CHAIN_INSIDE_LEFT))
        m_wFlags |= CHAIN_INSIDE_LEFT;
}

// 0x7FF4E11D9C8 CScanner::CChain::ContinueAlternate
void CScanner::CChain::ContinueAlternate(const CChain *pLeft)
{
    m_wFlags |= pLeft->m_wFlags & (CHAIN_INSIDE_LEFT | CHAIN_REDUNDANT);
}

// ---------------------------------------------------------------------------------------------------------------------
// Pools and the classifier

// 0x7FF4E0D0780 CScanner::CVertexPool::AllocateVertex
HRESULT CScanner::CVertexPool::AllocateVertex(CVertex *&pVertex)
{
    if ((int)m_cVertices >= 65534)
    {
        pVertex = nullptr;
        return E_FAIL;
    }
    HRESULT hr = m_block.Allocate(&pVertex);
    if (FAILED(hr))
        DoStackCapture(hr, 983);
    return hr;
}

// 0x7FF4E0D0E88 CScanner::CVertexPool::AllocateVertexAtPoint
HRESULT CScanner::CVertexPool::AllocateVertexAtPoint(const GpPointR &pt, bool fGridPoint, CVertex *&pVertex)
{
    HRESULT hr = AllocateVertex(pVertex);
    if (FAILED(hr))
        DoStackCapture(hr, 1014);
    else
        pVertex->InitializeAtPoint(pt, fGridPoint);
    return hr;
}

// 0x7FF4E16D564 CScanner::CVertexPool::AllocateVertexAtIntersection
HRESULT CScanner::CVertexPool::AllocateVertexAtIntersection(const CEdgeIntersection &edge, const GpPointR &ptApprox,
                                                            CVertex *&pVertex)
{
    HRESULT hr = AllocateVertex(pVertex);
    if (FAILED(hr))
        DoStackCapture(hr, 1042);
    else if (pVertex)
        pVertex->InitializeAtIntersection(edge, ptApprox);
    return hr;
}

// 0x7FF4E0D005C CScanner::CVertexPool::CopyVertex
HRESULT CScanner::CVertexPool::CopyVertex(const CVertex *pSource, CVertex *&pVertex)
{
    if ((int)m_cVertices >= 65534)
    {
        pVertex = nullptr;
        return E_FAIL;
    }
    HRESULT hr = m_block.Allocate(&pVertex);
    if (FAILED(hr))
        DoStackCapture(hr, 1069);
    else
        pVertex->InitializeAsCopy(*pSource);
    return hr;
}

// 0x7FF4E0D0F6C CScanner::CChainPool::AllocateChain
// NULL when the pool cannot grow.
CChain *CScanner::CChainPool::AllocateChain(CVertexPool &vertexPool)
{
    CChain *pChain = nullptr;
    HRESULT hr = m_block.Allocate(&pChain);
    if (FAILED(hr))
        DoStackCapture(hr, 1945);
    else
        pChain->Initialize(&vertexPool, this, m_fillMode, m_wFlags);
    return pChain;
}

// 0x7FF4E0D2550 CScanner::CChainPool::SetNext
// CBoolean: the chains of the second operand get flag 1.
HRESULT CScanner::CChainPool::SetNext()
{
    if (m_wFlags)
        return E_UNEXPECTED;
    m_wFlags = 1;
    return S_OK;
}

// 0x7FF4E0D0F18 CScanner::CIntersectionPool::AllocateIntersection
HRESULT CScanner::CIntersectionPool::AllocateIntersection(CLineSegmentIntersection *&pIntersection)
{
    HRESULT hr = m_block.Allocate(&pIntersection);
    if (FAILED(hr))
        DoStackCapture(hr, 72);
    else
        pIntersection->Initialize();
    return hr;
}

// 0x7FF4E0D1AC0 CScanner::CClassifier::Classify
// The fill rule over the chains starting at a junction: the first continues the chain left of it (when the
// junction lies on that chain's edge, pLeftNeighbour), the others are classified from their left neighbour.
void CScanner::CClassifier::Classify(CChain *pLeftNeighbour, CChain *pFirst, CChain *pLeft)
{
    CChain *pChain = pFirst;
    if (pLeftNeighbour)
    {
        (pChain->*pChain->m_pfnContinue)(pLeftNeighbour);
        pLeft = pChain;
        pChain = pChain->m_pRight;
    }
    for (; pChain; pChain = pChain->m_pRight)
    {
        (pChain->*pChain->m_pfnClassify)(pLeft);
        pLeft = pChain;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// CChainList

// 0x7FF4E0D0B54 CScanner::CChainList::CChainList
CScanner::CChainList::CChainList() : m_pCurrent(nullptr), m_pFirst(nullptr)
{
}

// 0x7FF4E0D0DC8 CScanner::CChainList::StartFigure
HRESULT CScanner::CChainList::StartFigure(const GpPointR &pt)
{
    m_ptLast = pt;
    m_ptStart = pt;
    CChain *pChain = m_chainPool.AllocateChain(m_vertexPool);
    m_pFirst = pChain;
    m_pCurrent = pChain;
    if (!pChain)
    {
        DoStackCapture(E_OUTOFMEMORY, 2019);
        return E_OUTOFMEMORY;
    }
    return pChain->StartWith(m_ptStart);
}

// 0x7FF4E0CFF1C CScanner::CChainList::AddVertex
// A turning point ends the current chain and starts the next one there (repeated points are skipped).
HRESULT CScanner::CChainList::AddVertex(const GpPointR &pt)
{
    HRESULT hr = S_OK;
    if (m_ptLast.X != pt.X || m_ptLast.Y != pt.Y)
    {
        bool fUp, fAccepted;
        hr = m_pCurrent->TryAdd(pt, fUp, fAccepted);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2059);
            goto Done;
        }
        if (!fAccepted)
        {
            CChain *pCurrent = m_pCurrent;
            const CVertex *pTurn = pCurrent->m_pCursor;
            if (pCurrent != m_pFirst)
            {
                hr = Insert(pCurrent);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 2068);
                    goto Done;
                }
            }
            m_pCurrent = m_chainPool.AllocateChain(m_vertexPool);
            if (!m_pCurrent)
            {
                hr = E_OUTOFMEMORY;
                DoStackCapture(hr, 2072);
                goto Done;
            }
            hr = m_pCurrent->StartWithCopyOf(pTurn);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 2073);
                goto Done;
            }
            if (fUp)
                m_pCurrent->m_wFlags |= CHAIN_DIRECTION_UP;
            else
                m_pCurrent->m_wFlags &= ~CHAIN_DIRECTION_UP;
            hr = m_pCurrent->InsertVertexAt(pt);
            if (FAILED(hr))
                DoStackCapture(hr, 2077);
        }
    }
Done:
    m_ptLast = pt;
    return hr;
}

// 0x7FF4E0D05A8 CScanner::CChainList::EndFigure
// Closes the figure (back to its start unless already closed), then joins the last chain with the first when they
// run the same way, and queues the chains.
HRESULT CScanner::CChainList::EndFigure(const GpPointR &pt, bool fClosed)
{
    UNREFERENCED_PARAMETER(pt);
    HRESULT hr = S_OK;
    if (!fClosed)
    {
        hr = AddVertex(m_ptStart);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2139);
            return hr;
        }
    }

    CChain *pFirst = m_pFirst, *pCurrent = m_pCurrent;
    if (pFirst == pCurrent)
        return hr;

    if (((pFirst->m_wFlags & CHAIN_DIRECTION_UP) != 0) == ((pCurrent->m_wFlags & CHAIN_DIRECTION_UP) != 0))
    {
        CChain *pFreed;
        if (pFirst->m_wFlags & CHAIN_DIRECTION_UP)
        {
            pFirst->Append(m_pCurrent);
            hr = Insert(m_pFirst);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 2153);
                return hr;
            }
            pFreed = m_pCurrent;
        }
        else
        {
            m_pCurrent->Append(m_pFirst);
            hr = Insert(m_pCurrent);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 2159);
                return hr;
            }
            pFreed = m_pFirst;
        }
        m_chainPool.Free(pFreed);
    }
    else
    {
        hr = Insert(m_pFirst);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2166);
            return hr;
        }
        hr = Insert(m_pCurrent);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2167);
            return hr;
        }
    }
    m_pCurrent = nullptr;
    m_pFirst = nullptr;
    return hr;
}

// 0x7FF4E0D0630 CScanner::CChainList::Insert
HRESULT CScanner::CChainList::Insert(CChain *pChain)
{
    HRESULT hr = m_masterHeap.InsertElement(CMasterChain(pChain));
    if (FAILED(hr))
        DoStackCapture(hr, 2200);
    else
        pChain->Reset();
    return hr;
}

// 0x7FF4E16D68C CScanner::CChainList::AcceptPoint
// A flattened curve point, rounded to the grid (the caller has already transformed it).
HRESULT CScanner::CChainList::AcceptPoint(const GpPointR &pt, double t, bool &fAborted)
{
    UNREFERENCED_PARAMETER(t);
    GpPointR ptGrid;
    ptGrid.X = (double)(int)floor(pt.X + 0.5);
    double y = floor(pt.Y + 0.5);
    fAborted = false;
    ptGrid.Y = (double)(int)y;
    HRESULT hr = AddVertex(ptGrid);
    if (FAILED(hr))
        DoStackCapture(hr, 2110);
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// CActiveList

// 0x7FF4E0D0708 CScanner::CActiveList::Locate
// Finds where a new chain's first vertex falls among the active chains; true when it lies on pRight's edge.
bool CScanner::CActiveList::Locate(CChain *pChain, CChain *&pLeft, CChain *&pRight)
{
    const CVertex *pVertex = pChain->m_pFirst;
    pLeft = nullptr;
    pRight = m_pHead;
    while (pRight)
    {
        int side = pRight->m_pCursor->LocateVertex(pVertex);
        if (side != 1)
            return side == 0;
        pLeft = pRight;
        pRight = pRight->m_pRight;
    }
    return false;
}

// 0x7FF4E0D0C04 CScanner::CActiveList::Insert
void CScanner::CActiveList::Insert(CChain *pFirst, CChain *pLast, CChain *pLeft, CChain *pRight)
{
    CChain::LinkLeftRight(pLeft, pFirst);
    CChain::LinkLeftRight(pLast, pRight);
    if (!pLeft)
        m_pHead = pFirst;
}

// 0x7FF4E0CEA18 CScanner::CActiveList::Remove
void CScanner::CActiveList::Remove(CChain *pFirst, CChain *pLast)
{
    CChain *pLeft = pFirst->m_pLeft;
    CChain *pRight = pLast->m_pRight;
    if (pLeft)
        pLeft->m_pRight = pRight;
    else
        m_pHead = pRight;
    if (pRight)
        pRight->m_pLeft = pLeft;
    pFirst->m_pLeft = nullptr;
    pLast->m_pRight = nullptr;
}

// ---------------------------------------------------------------------------------------------------------------------
// CJunction

// 0x7FF4E0D11F4 CScanner::CJunction::Initialize
void CScanner::CJunction::Initialize()
{
    m_pEndLast = nullptr;
    m_pEndFirst = nullptr;
    m_pSeqLast = nullptr;
    m_pSeqFirst = nullptr;
    m_pRight = nullptr;
    m_pLeft = nullptr;
    m_pVertex = nullptr;
}

// 0x7FF4E0CF4E0 CScanner::CJunction::ProcessAtHead
// A chain starts. When its first vertex lies on the edge of an active chain (fOnEdge, pRight), that chain and the
// chains coincident with it are split there; their lower parts join the starting chains.
HRESULT CScanner::CJunction::ProcessAtHead(CChain *pChain, CChain *pLeft, CChain *pRight, bool fOnEdge)
{
    HRESULT hr = S_OK;
    m_pSeqLast = pChain;
    m_pSeqFirst = pChain;
    m_pRight = pRight;
    m_pVertex = pChain->m_pFirst;
    m_pLeft = pLeft;
    if (fOnEdge)
    {
        CChain *pNewChain = nullptr;
        m_pEndFirst = pRight;
        m_pEndLast = pRight;
        while (m_pEndLast)
        {
            hr = m_pEndLast->SplitAtIncidentVertex(m_pVertex, *m_pIntersectionPool, pNewChain);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 2534);
                return hr;
            }
            if (!pNewChain)
            {
                hr = MILERR_SCANNER_FAILED;
                DoStackCapture(hr, 2543);
                return hr;
            }
            InsertHead(pNewChain);
            CChain *pEnd = m_pEndLast;
            if (!(pEnd->m_wFlags & CHAIN_COINCIDENT_RIGHT))
                break;
            m_pEndLast = pEnd->m_pRight;
        }
        m_pRight = m_pEndLast ? m_pEndLast->m_pRight : nullptr;
    }

    for (;;)
    {
        CChain *pCoincident = m_pScanner->GrabInactiveCoincidentChain(m_pVertex);
        if (!pCoincident)
            break;
        InsertHead(pCoincident);
    }
    return Flush();
}

// 0x7FF4E0CFCA8 CScanner::CJunction::ProcessAtTail
// A chain ends; so do its neighbours that end at the same vertex.
HRESULT CScanner::CJunction::ProcessAtTail(CChain *pChain, CChain *pLeft, CChain *pRight)
{
    m_pEndLast = pChain;
    m_pEndFirst = pChain;
    m_pLeft = pLeft;
    m_pVertex = pChain->m_pLast;
    if (pLeft)
    {
        do
        {
            if (m_pLeft->m_pLast->CompareWith(m_pVertex) != EQUAL)
                break;
            m_pEndFirst = m_pLeft;
            m_pLeft = m_pLeft->m_pLeft;
        } while (m_pLeft);
    }
    m_pRight = pRight;
    if (pRight)
    {
        do
        {
            if (m_pRight->m_pLast->CompareWith(m_pVertex) != EQUAL)
                break;
            m_pEndLast = m_pRight;
            m_pRight = m_pRight->m_pRight;
        } while (m_pRight);
    }

    for (;;)
    {
        CChain *pCoincident = m_pScanner->GrabInactiveCoincidentChain(m_pVertex);
        if (!pCoincident)
            break;
        InsertHead(pCoincident);
    }
    return Flush();
}

// 0x7FF4E0CFD40 CScanner::CJunction::Flush
// Ends the ending chains, splits the starting ones at their crossings with the neighbours and classifies them (or
// crosses the two neighbours when nothing starts), reports the junction, activates the starting chains.
HRESULT CScanner::CJunction::Flush()
{
    HRESULT hr;
    if (m_pEndFirst)
        m_pScanner->TerminateBatch(m_pEndFirst, m_pEndLast);

    if (m_pSeqFirst)
    {
        hr = m_pScanner->SplitAtIntersections(m_pSeqFirst, m_pSeqLast, m_pLeft, m_pRight);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2389);
            return hr;
        }
        Classify();
    }
    else
    {
        hr = m_pScanner->SplitPairAtIntersection(m_pLeft, m_pRight);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2398);
            return hr;
        }
    }

    hr = m_pScanner->ProcessTheJunction();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2402);
        return hr;
    }
    if (m_pSeqFirst)
        m_pScanner->ActivateBatch(m_pSeqFirst, m_pSeqLast, m_pLeft, m_pRight);
    Initialize();
    return hr;
}

// 0x7FF4E0D0C54 CScanner::CJunction::Classify
// Classifies the starting chains, then marks pairs of coincident single-edge chains.
void CScanner::CJunction::Classify()
{
    m_pClassifier->Classify(m_pEndFirst, m_pSeqFirst, m_pLeft);
    CChain *pChain = CChain::GoRightWhileRedundant(m_pSeqFirst, CHAIN_REDUNDANT | CHAIN_DISCARDED);
    while (pChain)
    {
        CChain *pNext = CChain::GoRightWhileRedundant(pChain->m_pRight, CHAIN_REDUNDANT | CHAIN_DISCARDED);
        if (!pNext)
            break;
        if (pChain->CoincidesWith(pNext))
        {
            pChain->m_wFlags |= CHAIN_COINCIDENT_PAIR;
            pNext->m_wFlags |= CHAIN_COINCIDENT_PAIR;
            pChain = CChain::GoRightWhileRedundant(pNext->m_pRight, CHAIN_REDUNDANT | CHAIN_DISCARDED);
        }
        else
        {
            pChain = pNext;
        }
    }
}

// 0x7FF4E0D1030 CScanner::CJunction::InsertHead
// Inserts a starting chain into the sequence, ordered by the side of its second vertex.
void CScanner::CJunction::InsertHead(CChain *pChain)
{
    CChain *pRight = m_pSeqFirst;
    CChain *pLeft = nullptr;
    if (!pRight)
    {
        m_pSeqLast = pChain;
        m_pSeqFirst = pChain;
        return;
    }

    const CVertex *pSecond = pChain->m_pCursor->m_pNext;
    if (m_pSeqLast)
    {
        do
        {
            if (pRight->m_pCursor->LocateVertex(pSecond) != 1)
                break;
            pLeft = pRight;
            pRight = pRight->m_pRight;
        } while (pLeft != m_pSeqLast);
    }
    pChain->InsertBetween(pLeft, pRight);
    if (pRight == m_pSeqFirst)
        m_pSeqFirst = pChain;
    else if (pLeft == m_pSeqLast)
        m_pSeqLast = pChain;
}

// ---------------------------------------------------------------------------------------------------------------------
// CScanner

// 0x7FF4E0D10E4 CScanner::CScanner
CScanner::CScanner(double rTolerance)
{
    m_active.m_pHead = nullptr;
    m_junction.m_pIntersectionPool = &m_intersections;
    m_junction.Initialize();
    m_junction.m_pClassifier = &m_classifier;
    m_rTolerance = rTolerance;
    m_rCenterX = 0.0;
    m_ptLastInput.X = 0.0;
    m_ptLastInput.Y = 0.0;
    m_rCenterY = 0.0;
    m_rInverseScale = 1.0;
    m_rScale = 1.0;
    m_fUnused = false;
    m_fDone = false;
    m_junction.m_pScanner = this;
}

// 0x7FF4E0D2C88 CScanner::~CScanner
CScanner::~CScanner()
{
}

// 0x7FF4E0CE89C CScanner::SetCurrentVertexSmooth
void CScanner::SetCurrentVertexSmooth(bool fSmooth)
{
    m_chains.m_pCurrent->m_pCursor->m_fSmooth = fSmooth;
}

// 0x7FF4E0B44CC (the folded no-op) as CScanner::SetStrokeState
void CScanner::SetStrokeState(bool fStroked)
{
    UNREFERENCED_PARAMETER(fStroked);
}

// 0x7FF4E0CE8B0 CScanner::SetFillMode
void CScanner::SetFillMode(MilFillMode::Enum fillMode)
{
    m_chains.m_chainPool.m_fillMode = fillMode;
}

// 0x7FF4E0CEA48 CScanner::SetWorkspaceTransform
// Maps the bounds' larger side to 2^26 grid units around their center (the exact predicates' range).
HRESULT CScanner::SetWorkspaceTransform(const CMilRectF &rcBounds, bool &fEmpty)
{
    // In double throughout (the pseudocode hides the conversions).
    double rExtent = (double)rcBounds.right - (double)rcBounds.left;
    double rHeight = (double)rcBounds.bottom - (double)rcBounds.top;
    if (!(rExtent > rHeight))
        rExtent = rHeight;
    if (!_finite(rExtent))
    {
        DoStackCapture(MILERR_BADNUMBER, 2829);
        return MILERR_BADNUMBER;
    }

    fEmpty = 1.175494350822288e-38 > rExtent;
    if (!fEmpty)
    {
        m_rScale = 67108864.0 / rExtent;
        m_rInverseScale = 1.0 / m_rScale;
        m_rCenterX = ((double)rcBounds.left + (double)rcBounds.right) * 0.5;
        m_rCenterY = ((double)rcBounds.bottom + (double)rcBounds.top) * 0.5;
    }
    return S_OK;
}

// The grid point of an input point: round((pt - center) * scale), half up.
static GpPointR SnapToGrid(const GpPointR &pt, double rCenterX, double rCenterY, double rScale)
{
    int x = (int)floor((pt.X - rCenterX) * rScale + 0.5);
    double y = (pt.Y - rCenterY) * rScale;
    GpPointR ptGrid;
    ptGrid.X = (double)x;
    ptGrid.Y = (double)(int)floor(y + 0.5);
    return ptGrid;
}

// 0x7FF4E0D0D04 CScanner::StartFigure
HRESULT CScanner::StartFigure(const GpPointR &pt)
{
    GpPointR ptGrid = SnapToGrid(pt, m_rCenterX, m_rCenterY, m_rScale);
    HRESULT hr = m_chains.StartFigure(ptGrid);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1802);
        return hr;
    }
    m_ptLastInput = pt;
    return hr;
}

// 0x7FF4E0CFE58 CScanner::AddLine
HRESULT CScanner::AddLine(const GpPointR &pt)
{
    GpPointR ptGrid = SnapToGrid(pt, m_rCenterX, m_rCenterY, m_rScale);
    HRESULT hr = m_chains.AddVertex(ptGrid);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1818);
        return hr;
    }
    m_ptLastInput = pt;
    return hr;
}

// 0x7FF4E0D0590 CScanner::EndFigure
HRESULT CScanner::EndFigure(bool fClosed)
{
    return m_chains.EndFigure(m_chains.m_ptLast, fClosed);
}

// 0x7FF4E0CEB5C CScanner::Scan
HRESULT CScanner::Scan()
{
    m_fDone = false;
    HRESULT hr;
    for (;;)
    {
        hr = MoveOn();
        if (FAILED(hr))
            break;
        if (m_fDone)
            return hr;
    }
    DoStackCapture(hr, 2872);
    return hr;
}

// 0x7FF4E0CF3A4 CScanner::MoveOn
// One event: the next chain start (master heap) or the next vertex of an active chain (candidate heap), whichever
// comes first; on a tie the end of a chain goes first.
HRESULT CScanner::MoveOn()
{
    HRESULT hr = S_OK;
    CChain *pMaster = nullptr;
    if (!m_chains.m_masterHeap.IsEmpty())
        pMaster = m_chains.m_masterHeap.GetTopElement().pChain;
    CChain *pCandidate = nullptr;
    if (!m_candidates.IsEmpty())
        pCandidate = m_candidates.GetTopElement().pChain;

    UINT line;
    if (pMaster)
    {
        if (pCandidate)
        {
            int cmp = pCandidate->m_pCursor->m_pNext->CompareWith(pMaster->m_pFirst);
            if (cmp == 1)
            {
                hr = ProcessCandidate(pCandidate);
                if (SUCCEEDED(hr))
                    return hr;
                line = 3036;
            }
            else if (cmp != 0 || pCandidate->m_pCursor->m_pNext != pCandidate->m_pLast)
            {
                m_chains.m_masterHeap.Pop();
                hr = Activate(pMaster);
                if (SUCCEEDED(hr))
                    return hr;
                line = 3049;
            }
            else
            {
                hr = ProcessCandidate(pCandidate);
                if (SUCCEEDED(hr))
                    return hr;
                line = 3043;
            }
        }
        else
        {
            m_chains.m_masterHeap.Pop();
            hr = Activate(pMaster);
            if (SUCCEEDED(hr))
                return hr;
            line = 3056;
        }
    }
    else
    {
        if (!pCandidate)
        {
            m_fDone = true;
            return hr;
        }
        hr = ProcessCandidate(pCandidate);
        if (SUCCEEDED(hr))
            return hr;
        line = 3062;
    }
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0CF480 CScanner::Activate
HRESULT CScanner::Activate(CChain *pChain)
{
    CChain *pRight = nullptr, *pLeft = nullptr;
    bool fOnEdge = m_active.Locate(pChain, pLeft, pRight);
    return m_junction.ProcessAtHead(pChain, pLeft, pRight, fOnEdge);
}

// 0x7FF4E0CFBAC CScanner::ProcessCandidate
// An active chain reaches its next vertex: the end of the chain (a junction), or an inner vertex where the new edge
// is crossed with the neighbours and reported.
HRESULT CScanner::ProcessCandidate(CChain *pChain)
{
    if (pChain->m_pCursor->m_pNext == pChain->m_pLast)
        return m_junction.ProcessAtTail(pChain, pChain->m_pLeft, pChain->m_pRight);

    m_candidates.Pop();
    pChain->MoveOn();

    bool fCoincident;
    HRESULT hr = SplitNeighbor(pChain, pChain->m_pLeft, fCoincident);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2914);
        return hr;
    }
    if (fCoincident)
    {
        hr = SplitCoincidentChainsLeftOf(pChain->m_pLeft);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2917);
            return hr;
        }
    }
    hr = SplitNeighbor(pChain, pChain->m_pRight, fCoincident);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2921);
        return hr;
    }
    if (fCoincident)
    {
        hr = SplitCoincidentChainsRightOf(pChain->m_pRight);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2924);
            return hr;
        }
    }
    if (!(pChain->m_wFlags & (CHAIN_REDUNDANT | CHAIN_DISCARDED)))
    {
        hr = ProcessCurrentVertex(pChain);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2930);
            return hr;
        }
    }
    InsertCandidate(pChain);
    return hr;
}

// 0x7FF4E0D1218 CScanner::InsertCandidate
// A chain that cannot be queued leaves the active list.
void CScanner::InsertCandidate(CChain *pChain)
{
    if (FAILED(m_candidates.InsertElement(CCandidateChain(pChain))))
        m_active.Remove(pChain, pChain);
}

// 0x7FF4E0CFA30 CScanner::TerminateBatch
void CScanner::TerminateBatch(CChain *pFirst, CChain *pLast)
{
    m_active.Remove(pFirst, pLast);
    for (CChain *p = pFirst; p; p = p->m_pRight)
    {
        m_candidates.Remove(CCandidateChain(p));
        if (p == pLast)
            break;
    }
}

// 0x7FF4E0CFA8C CScanner::ActivateBatch
void CScanner::ActivateBatch(CChain *pFirst, CChain *pLast, CChain *pLeft, CChain *pRight)
{
    m_active.Insert(pFirst, pLast, pLeft, pRight);
    for (CChain *p = pFirst; p; p = p->m_pRight)
    {
        InsertCandidate(p);
        if (p == pLast)
            break;
    }
}

// 0x7FF4E0D068C CScanner::GrabInactiveCoincidentChain
// The next chain to start, when it starts at pVertex (taken off the master heap).
CChain *CScanner::GrabInactiveCoincidentChain(const CVertex *pVertex)
{
    CChain *pChain = nullptr;
    if (!m_chains.m_masterHeap.IsEmpty())
        pChain = m_chains.m_masterHeap.GetTopElement().pChain;
    if (pChain)
    {
        if (pVertex->CompareWith(pChain->m_pFirst) != EQUAL)
            return nullptr;
        m_chains.m_masterHeap.Pop();
    }
    return pChain;
}

// 0x7FF4E0CFAF0 CScanner::SplitAtIntersections
// The starting chains against the junction's neighbours, then each against the next one.
HRESULT CScanner::SplitAtIntersections(CChain *pFirst, CChain *pLast, CChain *pLeft, CChain *pRight)
{
    bool fCoincident;
    HRESULT hr = SplitNeighbor(pFirst, pLeft, fCoincident);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3508);
        return hr;
    }
    if (fCoincident)
    {
        hr = SplitCoincidentChainsLeftOf(pLeft);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3511);
            return hr;
        }
    }
    hr = SplitNeighbor(pLast, pRight, fCoincident);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3515);
        return hr;
    }
    if (fCoincident)
    {
        hr = SplitCoincidentChainsRightOf(pRight);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3518);
            return hr;
        }
    }
    for (CChain *p = pFirst; p && p != pLast; p = p->m_pRight)
    {
        hr = SplitAtCoincidentIntersection(p);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3524);
            return hr;
        }
    }
    return hr;
}

// 0x7FF4E0CEBAC CScanner::SplitAtCoincidentIntersection
// When a chain's current edge and its right neighbour's are collinear, both are cut at the nearer end so that the
// coincident parts end together; the chain is then marked coincident with its right neighbour.
HRESULT CScanner::SplitAtCoincidentIntersection(CChain *pChain)
{
    HRESULT hr = S_OK;
    CChain *pRight = pChain->m_pRight;
    if (!pRight)
        return hr;

    const CVertex *pCursor = pChain->m_pCursor;
    const CVertex *pStart = pCursor->GetEdgeStart(), *pEnd = pCursor->GetEdgeEnd();
    double rgLine[4] = {pStart->m_pt.X, pStart->m_pt.Y, pEnd->m_pt.X, pEnd->m_pt.Y};
    const CVertex *pRightEnd = pRight->m_pCursor->GetEdgeEnd();
    double rgPoint[2] = {pRightEnd->m_pt.X, pRightEnd->m_pt.Y};
    if (CLineSegmentIntersection::LocatePointRelativeToLine(rgPoint, rgLine) != 0)
        return hr;

    UINT line;
    int cmp = pChain->m_pCursor->m_pNext->CompareWith(pRight->m_pCursor->m_pNext);
    if (cmp == 1)
    {
        hr = SplitChainAtCurrentEdgeTip(pChain);
        if (FAILED(hr))
        {
            line = 3633;
            goto Error;
        }
        hr = SplitChainAtIncidentVertex(pRight, pChain->m_pCursor->m_pNext);
        if (FAILED(hr))
        {
            line = 3634;
            goto Error;
        }
    }
    else if (cmp == -1)
    {
        hr = SplitChainAtCurrentEdgeTip(pRight);
        if (FAILED(hr))
        {
            line = 3641;
            goto Error;
        }
        CChain *p = pChain;
        for (;;)
        {
            hr = SplitChainAtIncidentVertex(p, pRight->m_pLast);
            if (FAILED(hr))
            {
                line = 3647;
                goto Error;
            }
            p = p->m_pLeft;
            if (!p || !(p->m_wFlags & CHAIN_COINCIDENT_RIGHT))
                break;
        }
    }
    else
    {
        hr = SplitChainAtCurrentEdgeTip(pChain);
        if (FAILED(hr))
        {
            line = 3659;
            goto Error;
        }
        hr = SplitChainAtCurrentEdgeTip(pRight);
        if (FAILED(hr))
        {
            line = 3660;
            goto Error;
        }
    }
    pChain->m_wFlags |= CHAIN_COINCIDENT_RIGHT;
    return hr;

Error:
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0D03F8 CScanner::SplitNeighbor
// Crosses a chain's new edge with a neighbour's current edge and splits both at the crossing (not where it is the
// end of the chain). fCoincident: the neighbour was split.
HRESULT CScanner::SplitNeighbor(CChain *pChain, CChain *pNeighbor, bool &fCoincident)
{
    HRESULT hr = S_OK;
    bool fIntersect = false;
    fCoincident = false;
    if (!pNeighbor)
        return hr;

    CLineSegmentIntersection *pRecord;
    hr = m_intersections.AllocateIntersection(pRecord);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3302);
        return hr;
    }
    CIntersectionResult resultChain, resultNeighbor;
    resultChain.m_pRecord = pRecord;
    resultNeighbor.m_pRecord = pRecord;
    hr = pChain->m_pCursor->Intersect(pNeighbor->m_pCursor, fIntersect, resultChain, resultNeighbor);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3307);
        return hr;
    }
    if (fIntersect)
    {
        bool fChainEnd = resultChain.m_location == CLineSegmentIntersection::LOCATION_END && pChain->IsAtLastEdge();
        if (!fChainEnd)
        {
            hr = SplitChainAtIntersection(pChain, resultChain);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3313);
                return hr;
            }
        }
        bool fNeighborEnd =
            resultNeighbor.m_location == CLineSegmentIntersection::LOCATION_END && pNeighbor->IsAtLastEdge();
        fCoincident = !fNeighborEnd;
        if (!fNeighborEnd)
            hr = SplitCandidate(pNeighbor, resultNeighbor);
        if (!fChainEnd)
            return hr;
    }
    if (!fCoincident)
        m_intersections.Free(pRecord);
    return hr;
}

// 0x7FF4E0CFE04 CScanner::SplitPairAtIntersection
// The two chains that become neighbours when the chains between them end.
HRESULT CScanner::SplitPairAtIntersection(CChain *pLeft, CChain *pRight)
{
    HRESULT hr = S_OK;
    if (!pLeft || !pRight)
        return hr;

    CLineSegmentIntersection *pRecord;
    hr = m_intersections.AllocateIntersection(pRecord);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3429);
        return hr;
    }
    CIntersectionResult resultLeft, resultRight;
    resultLeft.m_pRecord = pRecord;
    resultRight.m_pRecord = pRecord;
    bool fIntersect;
    hr = pLeft->m_pCursor->Intersect(pRight->m_pCursor, fIntersect, resultLeft, resultRight);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3434);
        return hr;
    }
    if (fIntersect)
    {
        bool fLeftEnd = resultLeft.m_location == CLineSegmentIntersection::LOCATION_END && pLeft->IsAtLastEdge();
        if (!fLeftEnd)
        {
            hr = SplitCandidate(pLeft, resultLeft);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3443);
                return hr;
            }
            hr = SplitCoincidentChainsLeftOf(pLeft);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3444);
                return hr;
            }
        }
        bool fRightEnd = resultRight.m_location == CLineSegmentIntersection::LOCATION_END && pRight->IsAtLastEdge();
        if (!fRightEnd)
        {
            hr = SplitCandidate(pRight, resultRight);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3450);
                return hr;
            }
            hr = SplitCoincidentChainsRightOf(pRight);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 3451);
                return hr;
            }
        }
        if (fLeftEnd && fRightEnd)
            m_intersections.Free(pRecord);
    }
    return hr;
}

// 0x7FF4E10B9F0 CScanner::SplitCandidate
HRESULT CScanner::SplitCandidate(CChain *pChain, const CIntersectionResult &result)
{
    m_candidates.Remove(CCandidateChain(pChain));
    HRESULT hr = SplitChainAtIntersection(pChain, result);
    if (FAILED(hr))
        DoStackCapture(hr, 3260);
    else
        InsertCandidate(pChain);
    return hr;
}

// 0x7FF4E10B840 CScanner::SplitChainAtIntersection
HRESULT CScanner::SplitChainAtIntersection(CChain *pChain, const CIntersectionResult &result)
{
    CChain *pNewChain = nullptr;
    HRESULT hr = pChain->SplitAtIntersection(result, pNewChain);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3125);
        return hr;
    }
    hr = m_chains.Insert(pNewChain);
    if (FAILED(hr))
        DoStackCapture(hr, 3129);
    return hr;
}

// 0x7FF4E0D8964 CScanner::SplitChainAtCurrentEdgeTip
HRESULT CScanner::SplitChainAtCurrentEdgeTip(CChain *pChain)
{
    CChain *pNewChain = nullptr;
    HRESULT hr = pChain->SplitAtVertex(pChain->m_pCursor->m_pNext, pNewChain);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3154);
        return hr;
    }
    if (pNewChain)
    {
        hr = m_chains.Insert(pNewChain);
        if (FAILED(hr))
            DoStackCapture(hr, 3158);
    }
    return hr;
}

// 0x7FF4E0D8D90 CScanner::SplitChainAtIncidentVertex
HRESULT CScanner::SplitChainAtIncidentVertex(CChain *pChain, const CVertex *pVertex)
{
    CChain *pNewChain = nullptr;
    HRESULT hr = pChain->SplitAtIncidentVertex(pVertex, m_intersections, pNewChain);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3189);
        return hr;
    }
    if (pNewChain)
    {
        hr = m_chains.Insert(pNewChain);
        if (FAILED(hr))
            DoStackCapture(hr, 3193);
    }
    return hr;
}

// 0x7FF4E10B98C CScanner::SplitCoincidentChainsLeftOf
// The chains coincident with the left of pChain are split where pChain now ends.
HRESULT CScanner::SplitCoincidentChainsLeftOf(CChain *pChain)
{
    HRESULT hr = S_OK;
    for (CChain *p = pChain->m_pLeft; p && (p->m_wFlags & CHAIN_COINCIDENT_RIGHT); p = p->m_pLeft)
    {
        m_candidates.Remove(CCandidateChain(p));
        hr = SplitChainAtIncidentVertex(p, pChain->m_pLast);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3358);
            return hr;
        }
        InsertCandidate(p);
    }
    return hr;
}

// 0x7FF4E16D728 CScanner::SplitCoincidentChainsRightOf
HRESULT CScanner::SplitCoincidentChainsRightOf(CChain *pChain)
{
    HRESULT hr = S_OK;
    CChain *p = pChain;
    if (!(pChain->m_wFlags & CHAIN_COINCIDENT_RIGHT))
        return hr;
    for (;;)
    {
        p = p->m_pRight;
        m_candidates.Remove(CCandidateChain(p));
        hr = SplitChainAtIncidentVertex(p, pChain->m_pLast);
        if (FAILED(hr))
            break;
        InsertCandidate(p);
        if (!(p->m_wFlags & CHAIN_COINCIDENT_RIGHT))
            return hr;
    }
    DoStackCapture(hr, 3394);
    return hr;
}
