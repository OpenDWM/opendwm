#pragma once

// docs/CMilTransformDuce.md: the abstract 2D transform resource. It caches its matrix at +0x20; OnChanged marks the cache
// dirty and GetMatrix recomputes it with GetMatrixCore.

#include "CMilSlaveResource.h"
#include "CMILMatrix.h"

class CMilTransformDuce : public CMilSlaveResource
{
public:
    // Vtable 0x7FF4E176FD0.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30

protected:
    BOOL OnChanged(NotificationEventArgs::Flags flags) override;                        // +0x40
    virtual HRESULT GetMatrixCore(CMILMatrix *pMatrix) = 0;                             // +0x48

public:
    HRESULT GetMatrix(const CMILMatrix **ppMatrix);

protected:
    explicit CMilTransformDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }

public:
    CMILMatrix m_matrix;        // +0x20 the cached matrix
};
static_assert(offsetof(CMilTransformDuce, m_matrix) == 0x20, "CMilTransformDuce layout");
static_assert(sizeof(CMilTransformDuce) == 0x60, "CMilTransformDuce layout");

// 0x7FF4E0EE930 GetMatrixCurrentValue: the transform's matrix, or NULL when there is no transform.
HRESULT GetMatrixCurrentValue(CMilTransformDuce *pTransform, const CMILMatrix **ppMatrix);
