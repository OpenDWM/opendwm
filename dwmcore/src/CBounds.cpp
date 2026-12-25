// docs/CBounds.md

#include "CBounds.h"

// FLOAT_QNAN (0x7FF4E195270).
const UINT32 FLOAT_QNAN_BITS = 0xFFFFFFFF;

// 0x7FF4E0CD2CC CBounds::UpdateWithPoint
void CBounds::UpdateWithPoint(const GpPointR &pt)
{
    if (m_left > pt.X)
        m_left = pt.X;
    if (pt.X > m_right)
        m_right = pt.X;
    if (m_top > pt.Y)
        m_top = pt.Y;
    if (pt.Y > m_bottom)
        m_bottom = pt.Y;

    bool fNaN = false;
    if (m_fNaN || _isnan(pt.X) || _isnan(pt.Y))
        fNaN = true;
    m_fNaN = fNaN;
}

// 0x7FF4E0CD140 CBounds::SetRect
// A NaN point gives a NaN rectangle; no points (or inverted bounds) the zero rectangle.
HRESULT CBounds::SetRect(CMilRectF &rc) const
{
    if (m_fNaN)
    {
        const UINT32 c_qnanBits = FLOAT_QNAN_BITS;
        float nan;
        memcpy(&nan, &c_qnanBits, sizeof(nan));
        rc.left = nan;
        rc.top = nan;
        rc.right = nan;
        rc.bottom = nan;
    }
    else if (!(m_right >= m_left) || !(m_bottom >= m_top))
    {
        rc.bottom = 0.0f;
        rc.right = 0.0f;
        rc.top = 0.0f;
        rc.left = 0.0f;
    }
    else
    {
        rc.left = (float)m_left;
        rc.top = (float)m_top;
        rc.right = (float)m_right;
        rc.bottom = (float)m_bottom;
    }
    return S_OK;
}
