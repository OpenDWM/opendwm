#pragma once

// docs/CBaseMatrixStack.md: the transform stack of the render pass. Its top is the current world transform; an empty
// stack means identity.

#include "CWatermarkStack.h"
#include "CMILMatrix.h"

class CBaseMatrixStack : public CWatermarkStack<CBaseMatrix, 8, 2, 8>
{
public:
    void Pop();

public:
    HRESULT Push(const CMILMatrix *pMatrix, bool fMultiply);
    HRESULT PushOffset(float dx, float dy);
    HRESULT PushPostOffset(float dx, float dy);
    // OpenDWM (docs/dcomp-plan.md D4): *pMatrix * top, divided by w at the plane's origin (Matrix3D::NormalizeW), so that
    // a top that is not projective stays the 2D affine transform Windows 7's readers take it for.
    HRESULT PushProjective(const CMILMatrix *pMatrix);
    void Top(CBaseMatrix *pMatrix);
    const CBaseMatrix *GetTopByReference() const;
};
static_assert(sizeof(CBaseMatrixStack) == 0x20, "CBaseMatrixStack layout");
