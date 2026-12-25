#pragma once

// OpenDWM (not in the original; ../docs/dcomp-plan.md D4). The 4x4 transforms of DirectComposition's visuals on the
// walkers' matrix stacks. A matrix maps the row vector (x, y, z, 1) to (x', y', z', w') (D2DMatrix: m[0..3] is the x
// row, m[12..15] the translation row, m[3], m[7], m[11], m[15] the w column); a visual's content lies in its plane z = 0,
// and a point of it ends at (x' / w', y' / w'). A matrix and its positive multiples are the same transform.
//
// Windows 7's readers of the stacks take m[0], m[1], m[4], m[5], m[12], m[13] as a 2D affine transform. That is right for
// a matrix that is not projective once w at the plane's origin is 1 (NormalizeW), which is how the walkers keep their
// tops; only a projective top needs the functions below.

#include "CBaseMatrix.h"

class CShape;

namespace Matrix3D
{
// The translation by (x, y, z).
void SetToTranslation(CBaseMatrix *pMatrix, float x, float y, float z);

// Whether w varies over the plane z = 0 (m[3] or m[7] is not 0): the plane is seen in perspective.
bool IsProjective(const CBaseMatrix &matrix);

// Whether the matrix keeps the plane z = 0 in itself (m[2], m[6] and m[14] are 0): then TransformBounds gives bounds in
// the target plane, whatever a perspective does to them.
bool KeepsPlane(const CBaseMatrix &matrix);

// Divides the matrix by w at the plane's origin (m[15]) when that is positive and not 1.
void NormalizeW(CBaseMatrix *pMatrix);

// The plane's point (x, y) under the matrix; false when it is at or behind the eye (w not above a small epsilon).
bool TransformPoint(const CBaseMatrix &matrix, float x, float y, MilPoint2F *pPoint);

// The bounds of the part of rc (in the plane z = 0) in front of the eye: rc's corners cut at w = epsilon, then divided by
// w. Empty when none of it is in front; infinite for an infinite rc.
void TransformBounds(const CBaseMatrix &matrix, const CMilRectF &rc, CMilRectF *prcOut);

// The quadrilateral rc becomes, clockwise from its top left; false when a corner is at or behind the eye.
bool TransformRectToQuad(const CBaseMatrix &matrix, const CMilRectF &rc, MilPoint2F *prgCorners);

// The shape with each of its points projected (a curve's control points as points: close for the arcs of a clip). A shape
// that reaches behind the eye becomes the rectangle bounding its part in front (TransformBounds).
void ProjectShape(const CBaseMatrix &matrix, CShape *pShape);

// 10240's CMILMatrix::IsFacingUser (0x1800F42B0): whether the plane z = 0 shows its front. The determinant of the whole
// matrix and that of its part on the plane (rows and columns x, y, w) have the same sign; a matrix that cannot be inverted
// faces away (10240's CBaseMatrix::IsInvertableDeterminant 0x180007310: a determinant that is not 0 and whose inverse is
// finite).
bool IsFacingUser(const CBaseMatrix &matrix);
}
