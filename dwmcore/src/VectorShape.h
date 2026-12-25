#pragma once

// docs/VectorShape.md: OpenDWM's vector graphics for 19041's shape visuals: shapes made from ellipses and path data,
// trimmed and stroked, and a shape's antialiased coverage as a bitmap (Windows 7's tessellator fills without
// antialiasing). Strokes and paths go through Direct2D's geometries, bound at run time. Not in the original.

#include "CShape.h"
#include "TMilRect.h"

class CBaseMatrix;
class ClipTransform;
struct IMILBitmapSource;

struct VectorStroke
{
    float rThickness;
    float rMiterLimit;
    float rDashOffset;          // in the shape's units, as the dashes
    UINT startCap, endCap, dashCap, lineJoin;       // D2D1_CAP_STYLE, D2D1_LINE_JOIN
    const float *prgDashes;
    UINT cDashes;
    float rScale;               // of the thickness and the dashes, for a stroke that does not scale with its shape
};

namespace VectorShape
{
// An ellipse as Direct2D draws it: from its rightmost point, clockwise.
HRESULT AddEllipse(CShape *pShape, float x, float y, float rx, float ry);
HRESULT AddLine(CShape *pShape, float x1, float y1, float x2, float y2);
// 19041's serialized path (Path::Segment).
HRESULT AddPath(CShape *pShape, const BYTE *pbPath, UINT cbPath);
// The part of the shape's outline from rStart to rEnd (fractions of its length), both moved by rOffset, as 19041's
// CTrimPathOperation::Trim (0x18021EB4C) takes it. Trimmed figures are open.
HRESULT Trim(const CShapeBase &shape, float rStart, float rEnd, float rOffset, CShape *pResult);
bool IsTrimmed(float rStart, float rEnd);
// A geometry's outline under its transform, then trimmed: *ppShape replaced.
HRESULT Finish(CShape **ppShape, const ClipTransform &transform, float rStart, float rEnd, float rOffset);
// The shape with its curves as lines, within 1/16 of its unit.
HRESULT Flatten(const CShapeBase &shape, CShape **ppFlat);
// The bounds of the outline, its curves included (Windows 7's GetTightBounds takes a segment's first point only). False
// without any figure.
bool GetBounds(const CShapeBase &shape, const CBaseMatrix *pMatrix, CMilRectF *prc);
// The area the stroke covers, its curves within rTolerance of the shape's units.
HRESULT Widen(const CShapeBase &shape, const VectorStroke &stroke, float rTolerance, CShape *pResult);

// How much of each pixel of rc (device pixels) the shape under matrix covers: a premultiplied BGRA bitmap of rc's size,
// white times the coverage.
HRESULT CreateCoverage(const CShapeBase &shape, const CBaseMatrix &matrix, const RECT &rc, IMILBitmapSource **ppBitmap);
}
