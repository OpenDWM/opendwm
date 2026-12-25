// docs/CArrayBasedCoverageSet.md: the array-based coverage set.

#include "CArrayBasedCoverageSet.h"
#include "CRectangle.h"
#include "CShapeBase.h"
#include "CMILMatrix.h"
#include "Instrumentation.h"
#include <math.h>

// 0x7FF4E0F6D18 CArrayBasedCoverageSet::Create
HRESULT CArrayBasedCoverageSet::Create(ICoverageSet **ppSet)
{
    HRESULT hr = S_OK;
    void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(CArrayBasedCoverageSet));
    CArrayBasedCoverageSet *pSet = pv ? new (pv) CArrayBasedCoverageSet() : nullptr;
    if (pSet)
    {
        pSet->AddRef();
        *ppSet = pSet;
    }
    else
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 30);
    }
    return hr;
}

// 0x7FF4E155628 (the folded E_NOTIMPL) as CArrayBasedCoverageSet::HrFindInterface
HRESULT CArrayBasedCoverageSet::HrFindInterface(REFIID riid, void **ppv)
{
    UNREFERENCED_PARAMETER(riid);
    UNREFERENCED_PARAMETER(ppv);
    return E_NOTIMPL;
}

// 0x7FF4E0B7698 CArrayBasedCoverageSet::Add
HRESULT CArrayBasedCoverageSet::Add(const CMilRectF *prc, int order)
{
    Entry entry;
    entry.rc = *prc;
    entry.order = order;
    HRESULT hr = m_entries.Add(entry);
    if (FAILED(hr))
        DoStackCapture(hr, 68);
    return hr;
}

// 0x7FF4E0B7730 CArrayBasedCoverageSet::Clear
void CArrayBasedCoverageSet::Clear()
{
    m_entries.Reset(true);
}

// 0x7FF4E0B83D4 CArrayBasedCoverageSet::IsFullyCovered
bool CArrayBasedCoverageSet::IsFullyCovered(const CMilRectF *prc, int order)
{
    return IsCovered(prc, order, true);
}

// 0x7FF4E0C20D4 CArrayBasedCoverageSet::IsPartiallyCovered
bool CArrayBasedCoverageSet::IsPartiallyCovered(const CMilRectF *prc, int order)
{
    return IsCovered(prc, order, false);
}

// 0x7FF4E0B83E0 CArrayBasedCoverageSet::IsCovered
// Over the rectangles drawn before `order` (newest first): fully, one of them contains the rectangle (an empty
// rectangle always counts as covered); partly, one of them overlaps it with a positive area.
bool CArrayBasedCoverageSet::IsCovered(const CMilRectF *prc, int order, bool fFully)
{
    const CMilRectF &q = *prc;
    for (UINT i = m_entries.GetCount(); i != 0; i--)
    {
        const Entry &entry = m_entries[i - 1];
        if (entry.order >= order)
            continue;
        const CMilRectF &e = entry.rc;
        if (fFully)
        {
            if (!(q.left < q.right) || !(q.top < q.bottom))
                return true;
            if (q.left >= e.left && q.top >= e.top && e.right >= q.right && e.bottom >= q.bottom)
                return true;
        }
        else
        {
            if (!(e.left < e.right) || !(e.top < e.bottom) || !(q.left < q.right) || !(q.top < q.bottom))
                continue;
            if (e.right > q.left && q.right > e.left && e.bottom > q.top && q.bottom > e.top)
                return true;
        }
    }
    return false;
}

// The entry shrunk by rInset on each side (empty: zero).
void CArrayBasedCoverageSet::InsetEntry(const CMilRectF &rcEntry, float rInset, CMilRectF &rc)
{
    rc.left = rcEntry.left + rInset;
    rc.top = rcEntry.top + rInset;
    rc.right = rcEntry.right + (0.0f - rInset);
    rc.bottom = rcEntry.bottom + (0.0f - rInset);
    if (!(rc.left < rc.right) || !(rc.top < rc.bottom))
        rc.left = rc.top = rc.right = rc.bottom = 0.0f;
}

// 0x7FF4E0C22E0 CArrayBasedCoverageSet::IsIntersectionOccluded
// Whether every part of the rectangle that this set covers (each entry shrunk by rInset) is fully covered in pOther,
// each part tested at its entry's order.
bool CArrayBasedCoverageSet::IsIntersectionOccluded(const CMilRectF *prc, ICoverageSet *pOther, float rInset)
{
    for (UINT i = m_entries.GetCount(); i != 0; i--)
    {
        Entry entry = m_entries[i - 1];
        if (rInset > 0.0f)
            InsetEntry(entry.rc, rInset, entry.rc);
        if (entry.rc.Intersect(*prc) && !pOther->IsFullyCovered(&entry.rc, entry.order))
            return false;
    }
    return true;
}

// The largest integer rectangle inside rc (values beyond 2^23 are kept as they are).
static void SnapInward(CMilRectF &rc)
{
    if ((float)fabs((double)rc.left) < 8388608.0f)
        rc.left = (float)(int)ceilf(rc.left);
    if ((float)fabs((double)rc.top) < 8388608.0f)
        rc.top = (float)(int)ceilf(rc.top);
    if ((float)fabs((double)rc.right) < 8388608.0f)
        rc.right = (float)(int)floorf(rc.right);
    if ((float)fabs((double)rc.bottom) < 8388608.0f)
        rc.bottom = (float)(int)floorf(rc.bottom);
}

// 0x7FF4E0C400C CArrayBasedCoverageSet::ComputeVisibleRegion
// The visible remainder of the rectangle when drawn at `order`: the entry drawn before it that covers most of it (an
// area over 70% stops the search) is cut out, snapped inward to whole pixels, and the up to four remaining pieces
// that are not fully covered (grown back by rInset) go to rgpPieces. *pfReduced: the pieces replace the rectangle;
// false when it is empty or less than 10% of it is covered.
HRESULT CArrayBasedCoverageSet::ComputeVisibleRegion(const CMilRectF *prc, int order, float rInset, bool *pfReduced,
                                                     CParallelogram **rgpPieces, UINT *pcPieces)
{
    const CMilRectF &q = *prc;
    if (order && q.left < q.right && q.top < q.bottom)
    {
        float rBest = 0.0f;
        UINT iBest = 0;
        const float rEnough = (q.bottom - q.top) * (q.right - q.left) * 0.7f;
        for (UINT i = m_entries.GetCount(); i != 0; i--)
        {
            const Entry &entry = m_entries[i - 1];
            if (entry.order >= order)
                continue;
            CMilRectF rcEntry, rcOverlap = q;
            InsetEntry(entry.rc, rInset, rcEntry);
            if (!rcOverlap.Intersect(rcEntry))
                continue;
            float rArea = (rcOverlap.bottom - rcOverlap.top) * (rcOverlap.right - rcOverlap.left);
            if (rArea > rBest)
            {
                rBest = rArea;
                iBest = i - 1;
                if (rArea > rEnough)
                    break;
            }
        }

        if (rBest > (q.bottom - q.top) * (q.right - q.left) * 0.1f)
        {
            CMilRectF rcCovered;
            InsetEntry(m_entries[iBest].rc, rInset, rcCovered);
            rcCovered.Intersect(q);
            SnapInward(rcCovered);
            if (rcCovered.left < rcCovered.right && rcCovered.top < rcCovered.bottom)
            {
                CMilRectF rgRemainder[4], rgVisible[4];
                UINT cRemainder = q.CalculateSubtractionRectangles(rcCovered, rgRemainder, 4);
                UINT cVisible = 0;
                for (UINT i = 0; i < cRemainder; i++)
                {
                    CMilRectF rcGrown;
                    rcGrown.left = rgRemainder[i].left + (0.0f - rInset);
                    rcGrown.top = rgRemainder[i].top + (0.0f - rInset);
                    rcGrown.right = rgRemainder[i].right + rInset;
                    rcGrown.bottom = rgRemainder[i].bottom + rInset;
                    if (!IsFullyCovered(&rcGrown, order))
                        rgVisible[cVisible++] = rgRemainder[i];
                }
                for (UINT i = 0; i < cVisible; i++)
                    rgpPieces[i]->m_figure.Set(rgVisible[i]);
                *pfReduced = true;
                *pcPieces = cVisible;
                return S_OK;
            }
        }
    }
    *pfReduced = false;
    *pcPieces = 0;
    return S_OK;
}

// 0x7FF4E0C9528 CArrayBasedCoverageSet::ComputeVisibleGlassRegion
// The glass shape's figures (axis-aligned rectangles, transformed) minus the band of the entry drawn before `order`
// that overlaps the shape's bounds most (over 70% stops the search), when that entry spans the bounds across: a
// horizontal band when it spans the width, a vertical one when it spans the height. Spanning both hides the shape (no
// pieces). *pfReduced is false when the shape has no area or a figure is not an axis-aligned rectangle.
HRESULT CArrayBasedCoverageSet::ComputeVisibleGlassRegion(const CShapeBase *pShape, UINT cMaxPieces,
                                                          const CMILMatrix *pMatrix, int order, float rInset,
                                                          CParallelogram **rgpPieces, UINT *pcPieces,
                                                          bool *pfReduced)
{
    *pcPieces = 0;
    *pfReduced = true;
    CMilRectF rcShape, rcBounds;
    HRESULT hr = pShape->GetTightBounds(rcShape);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 303);
        return hr;
    }
    pMatrix->Transform2DBounds(rcShape, rcBounds);
    if (!order || !(rcBounds.left < rcBounds.right) || !(rcBounds.top < rcBounds.bottom))
    {
        *pfReduced = false;
        return hr;
    }

    // The best occluder, oldest first.
    bool fSpansWidth = false, fSpansHeight = false;
    float rBest = 0.0f;
    UINT iBest = 0;
    const float rEnough = (rcBounds.bottom - rcBounds.top) * (rcBounds.right - rcBounds.left) * 0.7f;
    for (UINT i = 0; i < m_entries.GetCount(); i++)
    {
        const Entry &entry = m_entries[i];
        if (entry.order >= order)
            break;
        CMilRectF rcEntry, rcOverlap = rcBounds;
        InsetEntry(entry.rc, rInset, rcEntry);
        if (!rcOverlap.Intersect(rcEntry))
            continue;
        bool fWidth = rcBounds.left > rcEntry.left && rcEntry.right > rcBounds.right;
        bool fHeight = rcBounds.top > rcEntry.top && rcEntry.bottom > rcBounds.bottom;
        if (!fWidth && !fHeight)
            continue;
        float rArea = (rcOverlap.bottom - rcOverlap.top) * (rcOverlap.right - rcOverlap.left);
        if (rArea > rBest)
        {
            rBest = rArea;
            iBest = i;
            fSpansWidth = fWidth;
            fSpansHeight = fHeight;
            if (rArea > rEnough)
                break;
        }
    }
    if (fSpansWidth && fSpansHeight)
    {
        CMilRectF rcEmpty(0.0f, 0.0f, 0.0f, 0.0f);     // TMilRect::sc_rcEmpty
        rgpPieces[*pcPieces]->m_figure.Set(rcEmpty);
        *pcPieces = 0;
        return hr;
    }

    UINT cFigures = pShape->GetFigureCount();
    for (UINT i = 0; i < cFigures; i++)
    {
        if (i >= cMaxPieces)
            return hr;
        const IFigureData &figure = pShape->GetFigure(i);
        if (!figure.IsAxisAlignedRectangle())
        {
            *pcPieces = 0;
            *pfReduced = false;
            return hr;
        }
        CMilRectF rcFigure, rc;
        figure.GetAsWellOrderedRectangle(rcFigure);
        pMatrix->Transform2DBounds(rcFigure, rc);

        if (fSpansWidth || fSpansHeight)
        {
            CMilRectF rcCovered;
            InsetEntry(m_entries[iBest].rc, rInset, rcCovered);
            rcCovered.Intersect(rc);
            SnapInward(rcCovered);
            if (rcCovered.left < rcCovered.right && rcCovered.top < rcCovered.bottom)
            {
                if (fSpansWidth)
                {
                    // Above and below the band.
                    if (rcCovered.top > rc.top)
                    {
                        CMilRectF rcPiece(rc.left, rc.top, rc.right, rcCovered.top);
                        rgpPieces[(*pcPieces)++]->m_figure.Set(rcPiece);
                    }
                    if (rc.bottom > rcCovered.bottom)
                    {
                        CMilRectF rcPiece(rc.left, rcCovered.bottom, rc.right, rc.bottom);
                        rgpPieces[(*pcPieces)++]->m_figure.Set(rcPiece);
                    }
                }
                else
                {
                    // Left and right of the band.
                    if (rcCovered.left > rc.left)
                    {
                        CMilRectF rcPiece(rc.left, rc.top, rcCovered.left, rc.bottom);
                        rgpPieces[(*pcPieces)++]->m_figure.Set(rcPiece);
                    }
                    if (rc.right > rcCovered.right)
                    {
                        CMilRectF rcPiece(rcCovered.right, rc.top, rc.right, rc.bottom);
                        rgpPieces[(*pcPieces)++]->m_figure.Set(rcPiece);
                    }
                }
                continue;
            }
        }
        rgpPieces[(*pcPieces)++]->m_figure.Set(rc);
    }
    return hr;
}
