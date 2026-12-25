#pragma once

// docs/CDirtyRegionAnnotation.md: "visual V added rectangle R to this cluster", one node of a CDirtyRegion2 cluster
// list. Holds a reference on the visual.

#include "TMilRect.h"

class CMilVisual;

class CDirtyRegionAnnotation
{
public:
    CDirtyRegionAnnotation(CMilVisual *pVisual, const CMilRectF *prc);
    ~CDirtyRegionAnnotation();

    LIST_ENTRY m_link;          // +0x00 in the cluster's list (CDirtyRegion2::m_rgAnnotations)
    CMilVisual *m_pVisual;      // +0x10 AddRef'd
    CMilRectF m_rc;             // +0x18 pixel-aligned
};
static_assert(offsetof(CDirtyRegionAnnotation, m_pVisual) == 0x10, "CDirtyRegionAnnotation layout");
static_assert(sizeof(CDirtyRegionAnnotation) == 0x28, "CDirtyRegionAnnotation layout");
