#pragma once

// docs/CMilTransform3DGroupDuce.md: OpenDWM's group of 3D transforms (type 0x4F02, command 0x4F05), 10240's
// CTransform3DGroup: the product of its children, in order. A 3D transform (0x0E). Not in the original.

#include "CMilTransform3DDuce.h"

class CMilTransform3DGroupDuce : public CMilTransform3DDuce
{
public:
    explicit CMilTransform3DGroupDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }
    ~CMilTransform3DGroupDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    void UnRegisterNotifiers() override;
    HRESULT GetRealization(CMILMatrix *pMatrix) override;
    HRESULT Append(CMILMatrix *pMatrix) override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_TRANSFORM3DGROUP *pCmd, const void *pvData,
                          UINT cbData);
    HRESULT ProcessAppend(CMilSlaveHandleTable *pTable, const MILCMD_TRANSFORM3DGROUP_APPEND *pCmd, const void *pvData,
                          UINT cbData);

    UINT m_cChildren;
    CMilSlaveResource **m_rgpChildren;      // heap array, a reference on each: 3D or 2D transforms
};
