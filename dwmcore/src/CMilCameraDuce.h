#pragma once

// docs/CMilCameraDuce.md: the abstract camera of a 3D scene (type 0x02). Its only class is the matrix camera; the binary
// has no vtable of its own for it.

#include "CMilSlaveResource.h"
#include "CMILMatrix.h"

class CMilTransform3DDuce;
struct CContextState;

class CMilCameraDuce : public CMilSlaveResource
{
public:
    virtual HRESULT GetViewTransform(CMILMatrix *pViewMatrix) const = 0;                // +0x48
    virtual bool ShouldComputeClipPlanes() const = 0;                                   // +0x50
    // (WPF) name; S_OK in the matrix camera (0x7FF4E0B44A8).
    virtual HRESULT EnsureClippingPlaneDistance(float &flNear, float &flFar) const = 0;  // +0x58
    virtual HRESULT ApplyToContextState(CContextState *pState, float viewportWidth, float viewportHeight,
                                        bool fUseComputedPlanes, float flNear, float flFar,
                                        bool &fRenderRequired) const = 0;               // +0x60

protected:
    static HRESULT PrependInverseTransform(CMilTransform3DDuce *pTransform, CMILMatrix *pMatrix);
};
