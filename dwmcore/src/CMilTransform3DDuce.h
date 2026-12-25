#pragma once

// docs/CMilMatrixTransform3DDuce.md: the abstract 3D transform resource (type 0x0E). Its only class is the matrix
// transform; the binary has no vtable of its own for it.

#include "CMilSlaveResource.h"
#include "CMILMatrix.h"

class CMilSlaveHandleTable;

class CMilTransform3DDuce : public CMilSlaveResource
{
public:
    virtual HRESULT GetRealization(CMILMatrix *pMatrix) = 0;                            // +0x48
    virtual HRESULT Append(CMILMatrix *pMatrix) = 0;                                    // +0x50 *pMatrix = *pMatrix * this

    // PORT10: OpenDWM. A 2D transform (TYPE_TRANSFORM) goes where a 3D one does, as 10240's CTransform is a CTransform3D
    // (CTransform::IsOfType 0x18007FC00): the 3D or 2D transform h names, or nullptr, and the matrix of either.
    static CMilSlaveResource *Find(const CMilSlaveHandleTable *pTable, UINT h);
    static HRESULT GetMatrixOf(CMilSlaveResource *pTransform, CMILMatrix *pMatrix);
};
