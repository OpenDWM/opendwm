// docs/CMILMatrix.md

#include "CMILMatrix.h"
#include "MilMath.h"

// 0x7FF4E106D5C sub_7FF4E106D5C (static initializer: SetToIdentity)
static CMILMatrix MakeIdentityMatrix()
{
    CMILMatrix m;
    m.SetToIdentity();
    return m;
}
const CMILMatrix IdentityMatrix = MakeIdentityMatrix();

// 0x7FF4E154598 CMILMatrix::Invert
// In place; false (and the matrix unchanged) when it is singular.
bool CMILMatrix::Invert()
{
    float det;
    return D2DMatrixInverse(this, &det, this) != nullptr;
}

// 0x7FF4E154518 CMILMatrix::DecomposeMatrixIntoScaleAndRest
// this = scale * rest, where scale holds the lengths of the 2-D row vectors. *pfInvertible is false (and pRest
// unspecified) when the scale is singular.
void CMILMatrix::DecomposeMatrixIntoScaleAndRest(CMILMatrix *pScale, CMILMatrix *pRest, int *pfInvertible) const
{
    float sx, sy;
    GetScaleDimensions(&sx, &sy);
    pScale->SetToIdentity();
    pScale->Scale(sx, sy);
    memcpy(pRest, pScale, sizeof(*pRest));
    int fInvertible = pRest->Invert();
    *pfInvertible = fInvertible;
    if (fInvertible)
        pRest->Multiply(*this);
}
