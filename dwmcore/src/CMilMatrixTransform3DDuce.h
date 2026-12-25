#pragma once

// docs/CMilMatrixTransform3DDuce.md: a 4x4 matrix 3D transform (opcode 130).

#include "CMilTransform3DDuce.h"

class CMilMatrixTransform3DDuce : public CMilTransform3DDuce
{
public:
    explicit CMilMatrixTransform3DDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }
    ~CMilMatrixTransform3DDuce() override {}                                            // 0x7FF4E0E6910

    // Vtable 0x7FF4E177700.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    HRESULT GetRealization(CMILMatrix *pMatrix) override;                               // +0x48
    HRESULT Append(CMILMatrix *pMatrix) override;                                       // +0x50

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_MATRIXTRANSFORM3D *pCmd);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable) { UNREFERENCED_PARAMETER(pTable); return S_OK; }
    // OpenDWM: an animation's value (docs/MilProperties.md): one element (MilAnimatedProperty::Matrix3DM11 + 4 row + col).
    HRESULT SetProperty(UINT property, float value);

    CMILMatrix m_matrix;        // +0x20
};
static_assert(offsetof(CMilMatrixTransform3DDuce, m_matrix) == 0x20, "CMilMatrixTransform3DDuce layout");
static_assert(sizeof(CMilMatrixTransform3DDuce) == 0x60, "CMilMatrixTransform3DDuce layout");
