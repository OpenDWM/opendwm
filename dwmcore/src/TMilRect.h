#pragma once

// docs/TMilRect.md: the rectangle templates ({left, top, right, bottom}; empty when right <= left or bottom <= top).
// Instances in the binary: TMilRect<float, MilRectF>, TMilRect<uint, MilRectU> and TMilRect<int, tagRECT> (the
// CMILSurfaceRect uniqueness tag). TMilRect_ adds the point-and-size type; CRectF<Space> tags a float rectangle with its
// coordinate space.

#include "dwmcore.h"

namespace RectUniqueness
{
    struct NotNeeded;
    struct _CMILSurfaceRect_;
    struct _CMilRectL_;
}

template <typename T, typename R, typename U>
class TMilRect : public R
{
public:
    // Leaves the rectangle uninitialized, like the original's: TMilRect() is not an empty rectangle (SetEmpty is).
    TMilRect() {}
    TMilRect(T left, T top, T right, T bottom)
    {
        this->left = left;
        this->top = top;
        this->right = right;
        this->bottom = bottom;
    }
    TMilRect(const R &r) : R(r) {}

    bool IsEmpty() const { return this->left >= this->right || this->top >= this->bottom; }

    void SetEmpty()
    {
        this->bottom = 0;
        this->right = 0;
        this->top = 0;
        this->left = 0;
    }

    // Covers sc_rcInfinite horizontally or vertically.
    bool IsInfinite() const
    {
        return (sc_rcInfinite.left >= this->left && this->right >= sc_rcInfinite.right)
            || (sc_rcInfinite.top >= this->top && this->bottom >= sc_rcInfinite.bottom);
    }

    bool Union(const TMilRect &rc);
    bool Intersect(const TMilRect &rc);
    bool IsEquivalentTo(const TMilRect &rc) const;
    UINT CalculateSubtractionRectangles(const TMilRect &rcSubtract, TMilRect *prgOut, UINT cMaxOut) const;

    static const TMilRect sc_rcInfinite;
};

template <typename T, typename R, typename PS, typename U>
class TMilRect_ : public TMilRect<T, R, U>
{
public:
    TMilRect_() {}
    TMilRect_(T left, T top, T right, T bottom) : TMilRect<T, R, U>(left, top, right, bottom) {}
    TMilRect_(const R &r) : TMilRect<T, R, U>(r) {}
};

typedef TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> CMilRectF;
typedef TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> CMilRectU;
typedef TMilRect_<int, RECT, MilPointAndSizeL, RectUniqueness::_CMILSurfaceRect_> CMILSurfaceRect;
typedef TMilRect_<int, RECT, MilPointAndSizeL, RectUniqueness::_CMilRectL_> CMilRectL;

// A float rectangle as origin and size (the waffle subrectangles of CHwTVertexMappings).
class CMilPointAndSizeF : public MilPointAndSizeF
{
};
static_assert(sizeof(CMilPointAndSizeF) == 16, "CMilPointAndSizeF layout");

template <typename Space>
class CRectF : public CMilRectF
{
public:
    CRectF() {}
    CRectF(float left, float top, float right, float bottom) : CMilRectF(left, top, right, bottom) {}
};

template <typename Space1, typename Space2>
class CMultiSpaceRectF : public CRectF<Space1>
{
};

// The "no clip" rectangles (TMilRect.cpp).
template <>
const TMilRect<float, MilRectF, RectUniqueness::NotNeeded> TMilRect<float, MilRectF, RectUniqueness::NotNeeded>::sc_rcInfinite;
template <>
const TMilRect<int, RECT, RectUniqueness::_CMILSurfaceRect_>
    TMilRect<int, RECT, RectUniqueness::_CMILSurfaceRect_>::sc_rcInfinite;

static_assert(sizeof(CMilRectF) == 16, "TMilRect layout");
static_assert(sizeof(CMILSurfaceRect) == 16, "TMilRect layout");

// 0x7FF4E0B4148 TMilRect<float,MilRectF,RectUniqueness::NotNeeded>::Union
// 0x7FF4E10BC94 TMilRect<uint,MilRectU,RectUniqueness::NotNeeded>::Union
// 0x7FF4E0C7A9C TMilRect<int,tagRECT,RectUniqueness::_CMILSurfaceRect_>::Union
// False (and a zero rectangle) when both are empty, or when this one is empty and rc has a NaN coordinate.
template <typename T, typename R, typename U>
bool TMilRect<T, R, U>::Union(const TMilRect &rc)
{
    bool fEmpty = IsEmpty();
    bool fOtherEmpty = rc.IsEmpty();
    if (!fEmpty)
    {
        if (!fOtherEmpty)
        {
            if (this->left > rc.left)
                this->left = rc.left;
            if (this->top > rc.top)
                this->top = rc.top;
            if (rc.right > this->right)
                this->right = rc.right;
            if (rc.bottom > this->bottom)
                this->bottom = rc.bottom;
        }
        return true;
    }
    // (rc.x == rc.x is false for NaN; always true for the integer instances.)
    if (!fOtherEmpty && rc.left == rc.left && rc.top == rc.top && rc.right == rc.right && rc.bottom == rc.bottom)
    {
        *static_cast<R *>(this) = rc;
        return true;
    }
    SetEmpty();
    return false;
}

// 0x7FF4E0B7C40 TMilRect<float,MilRectF,RectUniqueness::NotNeeded>::Intersect
// An empty intersection becomes the zero rectangle; returns whether it is not empty.
template <typename T, typename R, typename U>
bool TMilRect<T, R, U>::Intersect(const TMilRect &rc)
{
    if (rc.left > this->left)
        this->left = rc.left;
    if (rc.top > this->top)
        this->top = rc.top;
    if (this->right > rc.right)
        this->right = rc.right;
    if (this->bottom > rc.bottom)
        this->bottom = rc.bottom;
    if (IsEmpty())
        SetEmpty();
    return !IsEmpty();
}

// 0x7FF4E0D7604 TMilRect<float,MilRectF,RectUniqueness::NotNeeded>::IsEquivalentTo
// 0x7FF4E0E33B8 TMilRect<int,tagRECT,RectUniqueness::_CMILSurfaceRect_>::IsEquivalentTo
// Equal, both empty, or both infinite.
template <typename T, typename R, typename U>
bool TMilRect<T, R, U>::IsEquivalentTo(const TMilRect &rc) const
{
    return (this->left == rc.left && this->top == rc.top && this->right == rc.right && this->bottom == rc.bottom)
        || (IsEmpty() && rc.IsEmpty()) || (IsInfinite() && rc.IsInfinite());
}

// 0x7FF4E0C663C TMilRect<uint,MilRectU,RectUniqueness::NotNeeded>::CalculateSubtractionRectangles
// 0x7FF4E0C7BE0 TMilRect<float,MilRectF,RectUniqueness::NotNeeded>::CalculateSubtractionRectangles (cMaxOut is 4)
// The parts of this rectangle outside rcSubtract (which must lie inside it): the band above, the parts left and right of
// it, and the band below. Returns how many there are; at most cMaxOut are written.
template <typename T, typename R, typename U>
UINT TMilRect<T, R, U>::CalculateSubtractionRectangles(const TMilRect &rcSubtract, TMilRect *prgOut, UINT cMaxOut) const
{
    UINT c = 0;
    if (rcSubtract.top > this->top)
    {
        if (c < cMaxOut)
            prgOut[c] = TMilRect(this->left, this->top, this->right, rcSubtract.top);
        ++c;
    }
    if (rcSubtract.left > this->left)
    {
        if (c < cMaxOut)
            prgOut[c] = TMilRect(this->left, rcSubtract.top, rcSubtract.left, rcSubtract.bottom);
        ++c;
    }
    if (this->right > rcSubtract.right)
    {
        if (c < cMaxOut)
            prgOut[c] = TMilRect(rcSubtract.right, rcSubtract.top, this->right, rcSubtract.bottom);
        ++c;
    }
    if (this->bottom > rcSubtract.bottom)
    {
        if (c < cMaxOut)
            prgOut[c] = TMilRect(this->left, rcSubtract.bottom, this->right, this->bottom);
        ++c;
    }
    return c;
}
