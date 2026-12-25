#pragma once

// docs/CBounds.md: a bounding box accumulated in double, which remembers whether a point was NaN.

#include "TMilRect.h"
#include "GpPointR.h"

class CBounds
{
public:
    CBounds() : m_left(DBL_MAX), m_right(-DBL_MAX), m_top(DBL_MAX), m_bottom(-DBL_MAX), m_fNaN(false) {}

    void UpdateWithPoint(const GpPointR &pt);
    HRESULT SetRect(CMilRectF &rc) const;

    double m_left;      // +0x00
    double m_right;     // +0x08
    double m_top;       // +0x10
    double m_bottom;    // +0x18
    bool m_fNaN;        // +0x20
};
static_assert(offsetof(CBounds, m_fNaN) == 0x20, "CBounds layout");
