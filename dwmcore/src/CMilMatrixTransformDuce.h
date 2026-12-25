#pragma once

// docs/CMilMatrixTransformDuce.md: a 3x2 matrix transform, optionally from a matrix value resource.

#include "CMilTransformDuce.h"
#include "TMilSlaveValue.h"

class CMilMatrixTransformDuce : public CMilTransformDuce
{
public:
    // The factory sets the dirty bit (CResourceFactory.md).
    explicit CMilMatrixTransformDuce(CComposition *pComposition) : CMilTransformDuce(pComposition) { SetDirty(); }
    ~CMilMatrixTransformDuce() override;

    // Vtable 0x7FF4E177130.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38

protected:
    HRESULT GetMatrixCore(CMILMatrix *pMatrix) override;                                // +0x48

public:
    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_MATRIXTRANSFORM *pCmd);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);
    // An animation's value (MilAnimatedProperty: an element).
    HRESULT SetProperty(UINT property, float value);

    _MilMatrix3x2D m_matrix3x2;             // +0x60
    CMilSlaveMatrix *m_pMatrixAnimations;   // +0x90
};
static_assert(offsetof(CMilMatrixTransformDuce, m_matrix3x2) == 0x60, "CMilMatrixTransformDuce layout");
static_assert(sizeof(CMilMatrixTransformDuce) == 0x98, "CMilMatrixTransformDuce layout");
