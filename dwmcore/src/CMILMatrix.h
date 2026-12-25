#pragma once

// docs/CMILMatrix.md: the matrix of the MIL resources (a CBaseMatrix with inversion and scale decomposition).

#include "CBaseMatrix.h"

class CMILMatrix : public CBaseMatrix
{
public:
    CMILMatrix() {}
    CMILMatrix(const D2DMatrix &m) : CBaseMatrix(m) {}

    bool Invert();
    void DecomposeMatrixIntoScaleAndRest(CMILMatrix *pScale, CMILMatrix *pRest, int *pfInvertible) const;
};
static_assert(sizeof(CMILMatrix) == 0x40, "CMILMatrix layout");
