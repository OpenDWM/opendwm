#pragma once

// docs/CDirtyRegion2.md: the dirty area of a frame as up to 8 clusters. A new rectangle joins the cluster it wastes
// least area with, or two clusters merge and the rectangle takes the freed slot, whichever wastes less (the first
// pair under the threshold wins). Each cluster keeps the visuals that contributed (CDirtyRegionAnnotation) so the draw
// pass can drop occluded contributions. An inverted rectangle collapses the region to its bounds ("full mode").
// Embedded in CPreComputeContext at +0x28; no vtable.

#include "CDirtyRegionAnnotation.h"

class CMilVisual;
class COcclusionContext;

class CDirtyRegion2
{
public:
    static const UINT c_cSlots = 8;

    // The cost of merging two rectangles (0x18 bytes, returned by value).
    struct CUnionResult
    {
        float rWasted;      // +0x00 area of the union not covered by either (>= 0)
        float rArea;        // +0x04 area of the union
        CMilRectF rc;       // +0x08 the union
    };

    CDirtyRegion2();
    ~CDirtyRegion2();

    void Initialize(const CMilRectF *prcBounds, float rThreshold);
    HRESULT Add(CMilVisual *pVisual, const MilRectF *prc);
    const MilRectF *GetDirtyRegion();
    UINT GetRegionCount() const { return m_cOut; }
    CMilRectF GetOccludedDirtyRegion(COcclusionContext *pOcclusion, UINT iCluster, float rInflate, bool *pfVisible);
    void Enable();
    void Disable();
    static void UpdatePerFrameStatistics();

private:
    HRESULT _Add(CMilVisual *pVisual, const CMilRectF *prc);
    static CUnionResult Union(const MilRectF *pA, const MilRectF *pB);
    void UpdateOverhead(UINT i);
    void SetOverhead(UINT i, UINT j, float r);
    float GetOverhead(UINT i, UINT j);
    void ClearDirtyRegionAnnotationLists();
    void AppendDirtyRegionLists(UINT iDest, UINT iSource);
    void LinkAnnotation(UINT i, CDirtyRegionAnnotation *pAnnotation);

public:
    CMilRectF m_rgSlots[c_cSlots];              // +0x000 the clusters' bounds (empty: unused)
    CMilRectF m_rgUnannotated[c_cSlots];        // +0x080 per cluster: the union of its rectangles added without a visual
    CMilRectF m_rgOut[c_cSlots];                // +0x100 GetDirtyRegion: the non-empty slots, compacted
    LIST_ENTRY m_rgAnnotations[c_cSlots];       // +0x180 per cluster: CDirtyRegionAnnotation list
    float m_rgOverhead[c_cSlots + 1][c_cSlots]; // +0x200 [i][j], i > j: wasted area of merging i and j (row 8: the new
                                                //        rectangle)
    float m_rThreshold;                         // +0x320 merge at once below this cost
    float m_rTotalWasted;                       // +0x324
    int m_cDisable;                             // +0x328 Add is ignored while non-zero
    bool m_fOutValid;                           // +0x32C m_rgOut is up to date (only Initialize clears it)
    UINT m_cOut;                                // +0x330 rectangles in m_rgOut (1 in full mode)
    CMilRectF m_rcBounds;                       // +0x334
    bool m_fFullMode;                           // +0x344 the region is m_rcBounds
};
static_assert(sizeof(CDirtyRegion2::CUnionResult) == 0x18, "CUnionResult layout");
static_assert(offsetof(CDirtyRegion2, m_rgAnnotations) == 0x180, "CDirtyRegion2 layout");
static_assert(offsetof(CDirtyRegion2, m_rgOverhead) == 0x200, "CDirtyRegion2 layout");
static_assert(offsetof(CDirtyRegion2, m_rThreshold) == 0x320, "CDirtyRegion2 layout");
static_assert(offsetof(CDirtyRegion2, m_rcBounds) == 0x334, "CDirtyRegion2 layout");
static_assert(offsetof(CDirtyRegion2, m_fFullMode) == 0x344, "CDirtyRegion2 layout");
static_assert(sizeof(CDirtyRegion2) == 0x348, "CDirtyRegion2 layout");
