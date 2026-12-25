// docs/COutline.md: outline figures from the swept boundaries.

#include "COutline.h"
#include "Instrumentation.h"
#include "CShape.h"

typedef CScanner::CChain CChain;
typedef CScanner::CVertex CVertex;

static const WORD c_wNotABoundary = CScanner::CHAIN_REDUNDANT | CScanner::CHAIN_COINCIDENT_PAIR | CScanner::CHAIN_DISCARDED;

// ---------------------------------------------------------------------------------------------------------------------
// CPreFigure, CPreFigurePool

// 0x7FF4E0D2FF0 COutline::CPreFigure::Initialize
void COutline::CPreFigure::Initialize(CChain *pFirst, CChain *pLast)
{
    pFirst->m_pOwnerData = this;
    m_pFirst = pFirst;
    pLast->m_pOwnerData = this;
    m_pLast = pLast;
}

// 0x7FF4E0D298C COutline::CPreFigure::AddToShape
// A closed run: a new figure of the shape through all its chains.
HRESULT COutline::CPreFigure::AddToShape(COutline &outline)
{
    HRESULT hr = outline.AddOutlineFigure();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 96);
        return hr;
    }
    hr = outline.StartFigure(m_pFirst);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 97);
        return hr;
    }
    for (CChain *pChain = m_pFirst; pChain; pChain = pChain->m_pNextInFigure)
    {
        hr = outline.AddChainToFigure(pChain);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 102);
            return hr;
        }
    }
    m_pLast = nullptr;
    m_pFirst = nullptr;
    return hr;
}

// 0x7FF4E0D8D30 COutline::CPreFigure::Assume
// Takes over the other run's end (the runs were joined).
void COutline::CPreFigure::Assume(CPreFigure *pOther)
{
    CChain *pLast = pOther->m_pLast;
    pLast->m_pOwnerData = this;
    m_pLast = pLast;
    pOther->m_pLast = nullptr;
    pOther->m_pFirst = nullptr;
}

// 0x7FF4E0D2F9C COutline::CPreFigurePool::AllocatePreFigure
COutline::CPreFigure *COutline::CPreFigurePool::AllocatePreFigure(CChain *pFirst, CChain *pLast)
{
    CPreFigure *pPreFigure = nullptr;
    HRESULT hr = m_block.Allocate(&pPreFigure);
    if (FAILED(hr))
        DoStackCapture(hr, 135);
    else
        pPreFigure->Initialize(pFirst, pLast);
    return pPreFigure;
}

// ---------------------------------------------------------------------------------------------------------------------
// COutline

// 0x7FF4E0D2D30 COutline::COutline
COutline::COutline(CShape *pShape, double rTolerance)
    : CScanner(rTolerance), m_pfnAddVertex(&COutline::AddVertexSimple), m_pfnCloseFigure(&COutline::CloseFigureSimple),
      m_pShape(pShape), m_pFigure(nullptr)
{
}

// 0x7FF4E0B44A8 (the folded `return S_OK`) as COutline::ProcessCurrentVertex
HRESULT COutline::ProcessCurrentVertex(CChain *pChain)
{
    UNREFERENCED_PARAMETER(pChain);
    return S_OK;
}

// 0x7FF4E0D2298 COutline::AddOutlineFigure
HRESULT COutline::AddOutlineFigure()
{
    return m_pShape->AddNewFigure(m_pFigure);
}

// 0x7FF4E0D22FC COutline::StartFigure
// At the chain's first vertex in the figure's direction (its last vertex for a right boundary), back in input
// coordinates.
HRESULT COutline::StartFigure(const CChain *pChain)
{
    const CVertex *pVertex = IsRightBoundary(pChain) ? pChain->m_pLast : pChain->m_pFirst;
    double x = m_rInverseScale * pVertex->m_pt.X + m_rCenterX;
    double y = m_rInverseScale * pVertex->m_pt.Y + m_rCenterY;
    HRESULT hr = m_pFigure->StartAt((float)x, (float)y);
    if (FAILED(hr))
        DoStackCapture(hr, 719);
    return hr;
}

// 0x7FF4E0D237C COutline::AddVertexSimple
HRESULT COutline::AddVertexSimple(const CVertex *pVertex)
{
    double x = m_rInverseScale * pVertex->m_pt.X + m_rCenterX;
    double y = m_rInverseScale * pVertex->m_pt.Y + m_rCenterY;
    HRESULT hr = m_pFigure->LineTo((float)x, (float)y, pVertex->m_fSmooth);
    if (FAILED(hr))
        DoStackCapture(hr, 746);
    return hr;
}

// 0x7FF4E0D2DAC COutline::CloseFigureSimple
HRESULT COutline::CloseFigureSimple()
{
    HRESULT hr = m_pFigure->Close();
    if (FAILED(hr))
        DoStackCapture(hr, 766);
    else
        m_pFigure = nullptr;
    return hr;
}

// 0x7FF4E0D26A0 COutline::AddChainToFigure
// The chain's vertices after the first, walked upwards for a right boundary and downwards for a left one.
HRESULT COutline::AddChainToFigure(CChain *pChain)
{
    HRESULT hr = S_OK;
    if (IsRightBoundary(pChain))
    {
        m_fForward = false;
        m_fChainGoesUp = !(pChain->m_wFlags & CHAIN_DIRECTION_UP);
        for (const CVertex *p = pChain->m_pLast->m_pPrev; p; p = p->m_pPrev)
        {
            hr = (this->*m_pfnAddVertex)(p);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 672);
                return hr;
            }
        }
    }
    else
    {
        m_fForward = true;
        m_fChainGoesUp = (pChain->m_wFlags & CHAIN_DIRECTION_UP) != 0;
        for (const CVertex *p = pChain->m_pFirst->m_pNext; p; p = p->m_pNext)
        {
            hr = (this->*m_pfnAddVertex)(p);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 683);
                return hr;
            }
        }
    }
    return hr;
}

// 0x7FF4E0D2F48 COutline::StartPreFigure
HRESULT COutline::StartPreFigure(CChain *pFirst, CChain *pLast)
{
    HRESULT hr = S_OK;
    if (pFirst == pLast)
    {
        hr = MILERR_SCANNER_FAILED;
        DoStackCapture(hr, 382);
        return hr;
    }
    if (!m_preFigures.AllocatePreFigure(pFirst, pLast))
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 384);
        return hr;
    }
    pFirst->m_pNextInFigure = pLast;
    return hr;
}

// 0x7FF4E0D8F0C COutline::Append
// Links pChain to the run of pOther: after its last chain (fAtTail) or before its first.
void COutline::Append(CChain *pChain, CChain *pOther, bool fAtTail)
{
    if (fAtTail)
    {
        CPreFigure *pPreFigure = (CPreFigure *)pOther->m_pOwnerData;
        pOther->m_pNextInFigure = pChain;
        pChain->m_pOwnerData = pPreFigure;
        pPreFigure->m_pLast = pChain;
    }
    else
    {
        pChain->m_pNextInFigure = pOther;
        CPreFigure *pPreFigure = (CPreFigure *)pOther->m_pOwnerData;
        pChain->m_pOwnerData = pPreFigure;
        pPreFigure->m_pFirst = pChain;
    }
}

// 0x7FF4E0D2E78 COutline::AppendHeadPairs
// Starting chains pair up (left, right) into new runs; fUnpaired: a chain was left over.
HRESULT COutline::AppendHeadPairs(CChain *pFirst, CChain *pLast, bool &fUnpaired)
{
    HRESULT hr = S_OK;
    UINT line;
    fUnpaired = pFirst != nullptr;
    for (CChain *pLeft = pFirst; pLeft != pLast;)
    {
        if (IsRightBoundary(pLeft))
        {
            line = 467;
            goto Failed;
        }
        CChain *pRight = CChain::GoRightWhileRedundant(pLeft->m_pRight, c_wNotABoundary);
        if (!pRight || !IsRightBoundary(pRight))
        {
            line = 471;
            goto Failed;
        }
        hr = StartPreFigure(pRight, pLeft);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 474);
            return hr;
        }
        if (pRight == pLast)
        {
            fUnpaired = false;
            return hr;
        }
        pLeft = CChain::GoRightWhileRedundant(pRight->m_pRight, c_wNotABoundary);
        fUnpaired = true;
    }
    return hr;

Failed:
    hr = MILERR_SCANNER_FAILED;
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0D2838 COutline::AppendTailPairs
// Ending chains pair up (left, right): their runs join (or close into a figure).
HRESULT COutline::AppendTailPairs(CChain *pFirst, CChain *pLast, bool &fUnpaired)
{
    HRESULT hr = S_OK;
    UINT line;
    fUnpaired = true;
    for (CChain *pLeft = pFirst; pLeft != pLast;)
    {
        if (IsRightBoundary(pLeft))
        {
            line = 519;
            goto Failed;
        }
        CChain *pRight = CChain::GoRightWhileRedundant(pLeft->m_pRight, c_wNotABoundary);
        if (!pRight || !IsRightBoundary(pRight))
        {
            line = 523;
            goto Failed;
        }
        hr = AppendTails(pLeft, pRight);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 526);
            return hr;
        }
        if (pRight == pLast)
        {
            fUnpaired = false;
            return hr;
        }
        pLeft = CChain::GoRightWhileRedundant(pRight->m_pRight, c_wNotABoundary);
        fUnpaired = true;
    }
    return hr;

Failed:
    hr = MILERR_SCANNER_FAILED;
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E0D2904 COutline::AppendTails
// Two boundaries end together: different runs are joined; the same run is a closed figure.
HRESULT COutline::AppendTails(CChain *pLeft, CChain *pRight)
{
    HRESULT hr = S_OK;
    CPreFigure *pRightRun = (CPreFigure *)pRight->m_pOwnerData;
    CPreFigure *pLeftRun = (CPreFigure *)pLeft->m_pOwnerData;
    if (!pLeftRun || !pRightRun)
    {
        hr = MILERR_SCANNER_FAILED;
        DoStackCapture(hr, 570);
        return hr;
    }
    if (pRightRun != pLeftRun)
    {
        pLeft->m_pNextInFigure = pRight;
        pLeftRun->Assume(pRightRun);
    }
    else
    {
        hr = pLeftRun->AddToShape(*this);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 575);
            return hr;
        }
        hr = (this->*m_pfnCloseFigure)();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 576);
            return hr;
        }
    }
    m_preFigures.Free(pRightRun);
    return hr;
}

// 0x7FF4E0D2DEC COutline::AppendPairs
// The starting pairs and the ending pairs; a chain left over on each side joins the two.
HRESULT COutline::AppendPairs(CChain *pHeadFirst, CChain *pHeadLast, CChain *pTailFirst, CChain *pTailLast)
{
    HRESULT hr = S_OK;
    bool fHeadUnpaired = false, fTailUnpaired = false;
    bool fHead = false, fTail = false;
    if (pHeadFirst)
    {
        hr = AppendHeadPairs(pHeadFirst, pHeadLast, fHeadUnpaired);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 419);
            return hr;
        }
        fHead = fHeadUnpaired;
    }
    if (pTailFirst)
    {
        hr = AppendTailPairs(pTailFirst, pTailLast, fTailUnpaired);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 425);
            return hr;
        }
        fTail = fTailUnpaired;
    }
    if (fHead != fTail)
    {
        hr = MILERR_SCANNER_FAILED;
        DoStackCapture(hr, 428);
        return hr;
    }
    if (fHead)
        Append(pHeadLast, pTailLast, true);
    return hr;
}

// 0x7FF4E0D315C COutline::ResetBoth
// Drops the first and last chains of a range (already handled); both NULL when nothing is left.
HRESULT COutline::ResetBoth(CChain *&pFirst, CChain *&pLast)
{
    HRESULT hr = S_OK;
    CChain *pNext = CChain::GoRightWhileRedundant(pFirst->m_pRight, c_wNotABoundary);
    if (pNext == pLast || (pFirst = pNext) == nullptr)
    {
        pFirst = nullptr;
        pLast = nullptr;
    }
    else
    {
        pLast = CChain::GoLeftWhileRedundant(pLast->m_pLeft, c_wNotABoundary);
        if (!pLast)
        {
            hr = MILERR_SCANNER_FAILED;
            DoStackCapture(hr, 342);
        }
    }
    return hr;
}

// 0x7FF4E10BD90 COutline::ResetLeft
// Drops the first chain of a range.
HRESULT COutline::ResetLeft(CChain *&pFirst, CChain *&pLast)
{
    HRESULT hr = S_OK;
    if (pFirst == pLast)
    {
        pLast = nullptr;
        pFirst = nullptr;
    }
    else
    {
        pFirst = CChain::GoRightWhileRedundant(pFirst->m_pRight, c_wNotABoundary);
    }
    if ((pFirst == nullptr) != (pLast == nullptr))
    {
        hr = MILERR_SCANNER_FAILED;
        DoStackCapture(hr, 313);
    }
    return hr;
}

// 0x7FF4E0D2730 COutline::ProcessTheJunction
// Continues, starts, joins or closes the runs at a junction (S: the starting boundaries, E: the ending ones).
HRESULT COutline::ProcessTheJunction()
{
    HRESULT hr = S_OK;
    UINT line;
    CChain *pStartFirst = CChain::GoRightWhileRedundant(m_junction.m_pSeqFirst, c_wNotABoundary);
    CChain *pStartLast = CChain::GoLeftWhileRedundant(m_junction.m_pSeqLast, c_wNotABoundary);
    CChain *pEndFirst = CChain::GoRightWhileRedundant(m_junction.m_pEndFirst, c_wNotABoundary);
    CChain *pEndLast = CChain::GoLeftWhileRedundant(m_junction.m_pEndLast, c_wNotABoundary);
    bool fUnpaired;

    if (pStartFirst)
    {
        if (!pStartLast)
        {
            line = 212;
            goto Failed;
        }
        if (!IsRightBoundary(pStartFirst))
        {
            hr = AppendPairs(pStartFirst, pStartLast, pEndFirst, pEndLast);
            if (FAILED(hr))
            {
                line = 218;
                goto Error;
            }
            return hr;
        }
        if (pEndFirst)
        {
            // The first starting chain continues the run of the first ending one.
            Append(pStartFirst, pEndFirst, false);
            hr = ResetLeft(pStartFirst, pStartLast);
            if (FAILED(hr))
            {
                line = 227;
                goto Error;
            }
            hr = ResetLeft(pEndFirst, pEndLast);
            if (FAILED(hr))
            {
                line = 228;
                goto Error;
            }
            if (pStartFirst || pEndFirst)
            {
                hr = AppendPairs(pStartFirst, pStartLast, pEndFirst, pEndLast);
                if (FAILED(hr))
                {
                    line = 234;
                    goto Error;
                }
            }
            return hr;
        }
        // Nothing ends here: the outer pair starts a run, the others pair up.
        hr = StartPreFigure(pStartFirst, pStartLast);
        if (FAILED(hr))
        {
            line = 240;
            goto Error;
        }
        hr = ResetBoth(pStartFirst, pStartLast);
        if (FAILED(hr))
        {
            line = 243;
            goto Error;
        }
        if (!pStartFirst)
            return hr;
        hr = AppendHeadPairs(pStartFirst, pStartLast, fUnpaired);
        if (FAILED(hr))
        {
            line = 248;
            goto Error;
        }
        if (!fUnpaired)
            return hr;
        line = 249;
        goto Failed;
    }

    if (!pEndFirst)
        return hr;
    if (IsRightBoundary(pEndFirst))
    {
        // Nothing starts here: the outer pair's runs join, the others pair up.
        hr = AppendTails(pEndLast, pEndFirst);
        if (FAILED(hr))
        {
            line = 263;
            goto Error;
        }
        hr = ResetBoth(pEndFirst, pEndLast);
        if (FAILED(hr))
        {
            line = 265;
            goto Error;
        }
        if (!pEndFirst)
            return hr;
        hr = AppendTailPairs(pEndFirst, pEndLast, fUnpaired);
        if (FAILED(hr))
        {
            line = 270;
            goto Error;
        }
        if (!fUnpaired)
            return hr;
        line = 271;
        goto Failed;
    }
    hr = AppendTailPairs(pEndFirst, pEndLast, fUnpaired);
    if (FAILED(hr))
    {
        line = 277;
        goto Error;
    }
    if (!fUnpaired)
        return hr;
    line = 278;

Failed:
    hr = MILERR_SCANNER_FAILED;
Error:
    DoStackCapture(hr, line);
    return hr;
}
