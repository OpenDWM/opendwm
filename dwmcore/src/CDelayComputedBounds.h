#pragma once

// docs/CHwBitmapColorSource.md (CDelayComputedBounds): the sampling bounds of a primitive in a bitmap's space,
// computed only when needed: the bounds in the brush's X-space and the bitmap-to-X-space transform, inverted on the
// first request. The binary inlines every method (CHwBrushContext::GetRealizationBoundsAndTransforms fills it).

#include "CBaseMatrix.h"
#include "TMilRect.h"

struct BitmapToXSpaceTransform;

template <typename Space>
class CDelayComputedBounds
{
public:
    CDelayComputedBounds() : m_pmatBitmapToXSpace(nullptr), m_fComputed(false) {}

    void Set(const MilRectF &rcXSpaceBounds, const BitmapToXSpaceTransform *pmatBitmapToXSpace)
    {
        m_rcXSpaceBounds = rcXSpaceBounds;
        m_pmatBitmapToXSpace = pmatBitmapToXSpace;
        m_fComputed = false;
    }

    MilRectF m_rcXSpaceBounds;                              // +0x00
    const BitmapToXSpaceTransform *m_pmatBitmapToXSpace;    // +0x10
    bool m_fComputed;                                       // +0x18
    MilRectF m_rcBounds;                                    // +0x1C the bounds in Space once computed
};
static_assert(sizeof(CDelayComputedBounds<int>) == 0x30, "CDelayComputedBounds layout");
