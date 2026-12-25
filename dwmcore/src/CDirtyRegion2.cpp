// docs/CDirtyRegion2.md: the clustered dirty region.

#include "CDirtyRegion2.h"
#include "CMediaControl.h"
#include "COcclusionContext.h"
#include "CPerformanceCounter.h"
#include "Instrumentation.h"
#include "MilMath.h"
#include <math.h>

// CMilVisual (layer 5): the occlusion id the occlusion pass assigned to the visual.
static int GetOcclusionId(const CMilVisual *pVisual)
{
    return *(const int *)((const BYTE *)pVisual + 0x98);
}

// 0x7FF4E0E4A78 CDirtyRegion2::CDirtyRegion2
CDirtyRegion2::CDirtyRegion2()
{
    for (UINT i = 0; i < c_cSlots; i++)
        m_rgAnnotations[i].Flink = m_rgAnnotations[i].Blink = &m_rgAnnotations[i];
    m_fFullMode = false;
}

// 0x7FF4E0E5484 CDirtyRegion2::~CDirtyRegion2
CDirtyRegion2::~CDirtyRegion2()
{
    ClearDirtyRegionAnnotationLists();
}

// 0x7FF4E0B59D8 CDirtyRegion2::ClearDirtyRegionAnnotationLists
void CDirtyRegion2::ClearDirtyRegionAnnotationLists()
{
    for (UINT i = 0; i < c_cSlots; i++)
    {
        LIST_ENTRY *pHead = &m_rgAnnotations[i];
        while (pHead->Flink != pHead)
        {
            CDirtyRegionAnnotation *pAnnotation = CONTAINING_RECORD(pHead->Flink, CDirtyRegionAnnotation, m_link);
            pHead->Flink = pAnnotation->m_link.Flink;
            pAnnotation->m_link.Flink->Blink = pHead;
            pAnnotation->~CDirtyRegionAnnotation();
            WPF::g_pProcessHeap->Free(pAnnotation);
        }
    }
}

// 0x7FF4E0B6040 CDirtyRegion2::Initialize
void CDirtyRegion2::Initialize(const CMilRectF *prcBounds, float rThreshold)
{
    m_cDisable = 0;
    m_rThreshold = rThreshold;
    memset(m_rgSlots, 0, sizeof(m_rgSlots));
    memset(m_rgOverhead, 0, sizeof(m_rgOverhead));
    m_rTotalWasted = 0.0f;
    m_fOutValid = false;
    m_fFullMode = false;
    static const CMilRectF s_rcEmpty(0.0f, 0.0f, 0.0f, 0.0f);     // TMilRect::sc_rcEmpty
    m_rcBounds = prcBounds ? *prcBounds : s_rcEmpty;
    ClearDirtyRegionAnnotationLists();
    for (UINT i = 0; i < c_cSlots; i++)
        m_rgUnannotated[i].left = m_rgUnannotated[i].top = m_rgUnannotated[i].right = m_rgUnannotated[i].bottom = 0.0f;
}

// 0x7FF4E0B8BDC CDirtyRegion2::Add
HRESULT CDirtyRegion2::Add(CMilVisual *pVisual, const MilRectF *prc)
{
    if (m_cDisable)
        return S_OK;
    return _Add(pVisual, static_cast<const CMilRectF *>(prc));
}

// 0x7FF4E0D9550 CDirtyRegion2::Enable
void CDirtyRegion2::Enable()
{
    m_cDisable--;
}

// 0x7FF4E0D9594 CDirtyRegion2::Disable
void CDirtyRegion2::Disable()
{
    m_cDisable++;
}

// 0x7FF4E0B8F68 CDirtyRegion2::Union
CDirtyRegion2::CUnionResult CDirtyRegion2::Union(const MilRectF *pA, const MilRectF *pB)
{
    CMilRectF rcUnion = *static_cast<const CMilRectF *>(pA);
    rcUnion.Union(*static_cast<const CMilRectF *>(pB));
    CMilRectF rcIntersection = *static_cast<const CMilRectF *>(pA);
    rcIntersection.Intersect(*static_cast<const CMilRectF *>(pB));
    float rArea = RectArea(&rcUnion);
    float rCovered = RectArea(pA) + RectArea(pB);
    float rWasted = rArea - (rCovered - RectArea(&rcIntersection));
    if (!(rWasted > 0.0f))
        rWasted = 0.0f;
    CUnionResult result;
    result.rWasted = rWasted;
    result.rArea = rArea;
    result.rc = rcUnion;
    return result;
}

// 0x7FF4E0B9154 CDirtyRegion2::SetOverhead
void CDirtyRegion2::SetOverhead(UINT i, UINT j, float r)
{
    if (i > j)
        m_rgOverhead[i][j] = r;
    if (i < j)
        m_rgOverhead[j][i] = r;
}

// 0x7FF4E0B73D4 CDirtyRegion2::GetOverhead
float CDirtyRegion2::GetOverhead(UINT i, UINT j)
{
    if (i > j)
        return m_rgOverhead[i][j];
    if (i >= j)
        return FLT_MAX;
    return m_rgOverhead[j][i];
}

// 0x7FF4E0B90E0 CDirtyRegion2::UpdateOverhead
void CDirtyRegion2::UpdateOverhead(UINT i)
{
    for (UINT j = 0; j < c_cSlots; j++)
    {
        if (i != j)
            SetOverhead(j, i, Union(&m_rgSlots[j], &m_rgSlots[i]).rWasted);
    }
}

// Inlined in _Add: insertion at the head of the cluster's list.
void CDirtyRegion2::LinkAnnotation(UINT i, CDirtyRegionAnnotation *pAnnotation)
{
    LIST_ENTRY *pHead = &m_rgAnnotations[i];
    LIST_ENTRY *pFirst = pHead->Flink;
    pAnnotation->m_link.Blink = pHead;
    pAnnotation->m_link.Flink = pFirst;
    pFirst->Blink = &pAnnotation->m_link;
    pHead->Flink = &pAnnotation->m_link;
}

// 0x7FF4E0F025C CDirtyRegion2::AppendDirtyRegionLists
// Moves the source cluster's list to the end of the destination's.
void CDirtyRegion2::AppendDirtyRegionLists(UINT iDest, UINT iSource)
{
    LIST_ENTRY *pSource = &m_rgAnnotations[iSource];
    LIST_ENTRY *pDest = &m_rgAnnotations[iDest];
    if (pSource->Flink == pSource)
        return;
    pDest->Blink->Flink = pSource->Flink;
    pSource->Flink->Blink = pDest->Blink;
    pSource->Blink->Flink = pDest;
    pDest->Blink = pSource->Blink;
    pSource->Blink = pSource;
    pSource->Flink = pSource;
}

// The smallest integer rectangle around rc (values beyond 2^23 are kept as they are).
static void SnapOutward(CMilRectF &rc)
{
    if ((float)fabs((double)rc.left) < 8388608.0f)
        rc.left = (float)(int)floorf(rc.left);
    if ((float)fabs((double)rc.top) < 8388608.0f)
        rc.top = (float)(int)floorf(rc.top);
    if ((float)fabs((double)rc.right) < 8388608.0f)
        rc.right = (float)(int)ceilf(rc.right);
    if ((float)fabs((double)rc.bottom) < 8388608.0f)
        rc.bottom = (float)(int)ceilf(rc.bottom);
}

// 0x7FF4E0B8C00 CDirtyRegion2::_Add
HRESULT CDirtyRegion2::_Add(CMilVisual *pVisual, const CMilRectF *prc)
{
    HRESULT hr = S_OK;
    CDirtyRegionAnnotation *pAnnotation = nullptr;
    CMilRectF rc = *prc;
    if (m_fFullMode)
        return hr;
    if (rc.right < rc.left || rc.bottom < rc.top)
    {
        Initialize(&m_rcBounds, m_rThreshold);
        m_fFullMode = true;
        m_cOut = 1;
        return hr;
    }

    rc.Intersect(m_rcBounds);
    if (!(rc.left < rc.right) || !(rc.top < rc.bottom))
        return hr;
    SnapOutward(rc);
    if (pVisual)
    {
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CDirtyRegionAnnotation));
        if (pv)
            pAnnotation = new (pv) CDirtyRegionAnnotation(pVisual, &rc);
        if (!pAnnotation)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 385);
            return hr;
        }
    }
    if (g_pMediaControl)
        g_addedRectStatistics.m_cEvents++;

    for (UINT i = 0; i < c_cSlots; i++)
        SetOverhead(c_cSlots, i, Union(&m_rgSlots[i], &rc).rWasted);

    // The cheapest pair, the new rectangle's row first; the first one under the threshold wins.
    float rBest = FLT_MAX;
    UINT iBest = 0, jBest = 0;
    bool fFound = false;
    for (UINT i = c_cSlots; i != 0; i--)
    {
        for (UINT j = 0; j < i; j++)
        {
            float r = GetOverhead(i, j);
            if (rBest >= r)
            {
                rBest = r;
                iBest = i;
                jBest = j;
                fFound = true;
                if (m_rThreshold > r)
                    goto Found;
            }
        }
    }
    if (!fFound)
        MilUnexpectedError(E_FAIL, L"Invalid dirty region");
Found:

    if (iBest == c_cSlots)
    {
        // The rectangle joins cluster jBest.
        if (pAnnotation)
            LinkAnnotation(jBest, pAnnotation);
        else
            m_rgUnannotated[jBest].Union(rc);
        CMilRectF &rcSlot = m_rgSlots[jBest];
        CUnionResult result = Union(&rc, &rcSlot);
        if (result.rc.left < result.rc.right && result.rc.top < result.rc.bottom &&
            (result.rc.left < rcSlot.left || result.rc.top < rcSlot.top || rcSlot.right < result.rc.right ||
             rcSlot.bottom < result.rc.bottom))
        {
            m_rTotalWasted = result.rWasted + m_rTotalWasted;
            rcSlot = result.rc;
            UpdateOverhead(jBest);
        }
    }
    else
    {
        // Clusters iBest and jBest merge into iBest; the rectangle takes slot jBest.
        CUnionResult result = Union(&m_rgSlots[iBest], &m_rgSlots[jBest]);
        m_rTotalWasted = result.rWasted + m_rTotalWasted;
        m_rgSlots[iBest] = result.rc;
        m_rgSlots[jBest] = rc;
        UpdateOverhead(iBest);
        UpdateOverhead(jBest);
        CMilRectF &rcUnannotated = m_rgUnannotated[jBest];
        m_rgUnannotated[iBest].Union(rcUnannotated);
        rcUnannotated.left = rcUnannotated.top = rcUnannotated.right = rcUnannotated.bottom = 0.0f;
        AppendDirtyRegionLists(iBest, jBest);
        if (pAnnotation)
            LinkAnnotation(jBest, pAnnotation);
        else
            rcUnannotated = rc;
    }
    return hr;
}

// 0x7FF4E0C201C CDirtyRegion2::GetDirtyRegion
// The non-empty clusters (count in m_cOut), or the bounds in full mode.
const MilRectF *CDirtyRegion2::GetDirtyRegion()
{
    if (m_fFullMode)
        return &m_rcBounds;
    if (!m_fOutValid)
    {
        UINT c = 0;
        memset(m_rgOut, 0, sizeof(m_rgOut));
        for (UINT i = 0; i < c_cSlots; i++)
        {
            if (m_rgSlots[i].left < m_rgSlots[i].right && m_rgSlots[i].top < m_rgSlots[i].bottom)
                m_rgOut[c++] = m_rgSlots[i];
        }
        m_cOut = c;
        m_fOutValid = true;
    }
    return m_rgOut;
}

// 0x7FF4E0C2130 CDirtyRegion2::GetOccludedDirtyRegion
// The part of cluster iCluster that is still visible: its rectangles without a visual (grown by rInflate) and the
// visuals' rectangles that are not occluded (those under glass grown by rInflate). *pfVisible: something in the
// cluster is under glass, or the glass over the result is not entirely occluded.
CMilRectF CDirtyRegion2::GetOccludedDirtyRegion(COcclusionContext *pOcclusion, UINT iCluster, float rInflate,
                                                bool *pfVisible)
{
    *pfVisible = false;
    if (m_fFullMode)
        return m_rcBounds;
    CMilRectF rcResult(0.0f, 0.0f, 0.0f, 0.0f);
    if (iCluster >= m_cOut)
    {
        DoStackCapture(E_INVALIDARG, 744);
        return rcResult;
    }
    rcResult = m_rgUnannotated[iCluster];
    if (rcResult.left < rcResult.right && rcResult.top < rcResult.bottom)
    {
        InflateRectF_InPlace(&rcResult, rInflate);
        *pfVisible = true;
    }
    LIST_ENTRY *pHead = &m_rgAnnotations[iCluster];
    for (LIST_ENTRY *pEntry = pHead->Flink; pEntry != pHead;)
    {
        CDirtyRegionAnnotation *pAnnotation = CONTAINING_RECORD(pEntry, CDirtyRegionAnnotation, m_link);
        pEntry = pEntry->Flink;
        int id = GetOcclusionId(pAnnotation->m_pVisual);
        CMilRectF rc = pAnnotation->m_rc;
        if (pOcclusion->IsGlassOnTop(&rc, id))
        {
            *pfVisible = true;
            rc.left = rc.left + (0.0f - rInflate);
            rc.top = rc.top + (0.0f - rInflate);
            rc.right = rc.right + rInflate;
            rc.bottom = rc.bottom + rInflate;
        }
        if (!pOcclusion->IsOccluded(&rc, id))
            rcResult.Union(rc);
    }
    if (!*pfVisible && !pOcclusion->IsGlassIntersectingOccluded(&rcResult))
        *pfVisible = true;
    return rcResult;
}

// 0x7FF4E0C1800 CDirtyRegion2::UpdatePerFrameStatistics
void CDirtyRegion2::UpdatePerFrameStatistics()
{
    if (g_pMediaControl)
        g_pMediaControl->GetDataPtr()->dwAddedRectRate = g_addedRectStatistics.GetCurrentRate();
}
