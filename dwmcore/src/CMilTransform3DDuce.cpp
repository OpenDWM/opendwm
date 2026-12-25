// OpenDWM's 2D transforms as 3D ones (CMilTransform3DDuce.h)

#include "CMilTransform3DDuce.h"
#include "CMilSlaveHandleTable.h"
#include "CMilTransformDuce.h"

CMilSlaveResource *CMilTransform3DDuce::Find(const CMilSlaveHandleTable *pTable, UINT h)
{
    CMilSlaveResource *pTransform = pTable->GetResource(h, TYPE_TRANSFORM3D);
    return pTransform ? pTransform : pTable->GetResource(h, TYPE_TRANSFORM);
}

HRESULT CMilTransform3DDuce::GetMatrixOf(CMilSlaveResource *pTransform, CMILMatrix *pMatrix)
{
    if (pTransform->IsOfType(TYPE_TRANSFORM3D))
        return static_cast<CMilTransform3DDuce *>(pTransform)->GetRealization(pMatrix);
    const CMILMatrix *pMatrix2D = nullptr;
    HRESULT hr = static_cast<CMilTransformDuce *>(pTransform)->GetMatrix(&pMatrix2D);
    if (SUCCEEDED(hr))
        *pMatrix = *pMatrix2D;
    return hr;
}
