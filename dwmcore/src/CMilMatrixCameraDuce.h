#pragma once

// docs/CMilMatrixCameraDuce.md: a camera given by its view and projection matrices (opcode 123), with an optional 3D
// transform applied (inverted) to the view.

#include "CMilCameraDuce.h"

class CMilMatrixCameraDuce : public CMilCameraDuce
{
public:
    explicit CMilMatrixCameraDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }
    ~CMilMatrixCameraDuce() override;

    // Vtable 0x7FF4E177560.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38
    HRESULT GetViewTransform(CMILMatrix *pViewMatrix) const override;                   // +0x48
    bool ShouldComputeClipPlanes() const override { return false; }                     // +0x50 0x7FF4E0B441C
    HRESULT EnsureClippingPlaneDistance(float &flNear, float &flFar) const override     // +0x58 0x7FF4E0B44A8
    {
        UNREFERENCED_PARAMETER(flNear);
        UNREFERENCED_PARAMETER(flFar);
        return S_OK;
    }
    HRESULT ApplyToContextState(CContextState *pState, float viewportWidth, float viewportHeight,
                                bool fUseComputedPlanes, float flNear, float flFar,
                                bool &fRenderRequired) const override;                  // +0x60

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_MATRIXCAMERA *pCmd);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);

    CMilTransform3DDuce *m_pTransform;  // +0x20
    CMILMatrix m_viewMatrix;            // +0x28
    CMILMatrix m_projectionMatrix;      // +0x68
};
static_assert(offsetof(CMilMatrixCameraDuce, m_viewMatrix) == 0x28, "CMilMatrixCameraDuce layout");
static_assert(offsetof(CMilMatrixCameraDuce, m_projectionMatrix) == 0x68, "CMilMatrixCameraDuce layout");
static_assert(sizeof(CMilMatrixCameraDuce) == 0xA8, "CMilMatrixCameraDuce layout");
