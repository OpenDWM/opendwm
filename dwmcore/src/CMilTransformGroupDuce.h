#pragma once

// docs/CMilTransformGroupDuce.md: the product of a list of transforms. A group can be part of a reference cycle, so it
// is in its handle table's cyclic list (CMilCyclicResourceListEntry at +0x60).

#include "CMilTransformDuce.h"
#include "CMilCyclicResourceListEntry.h"

class CMilTransformGroupDuce : public CMilTransformDuce, public CMilCyclicResourceListEntry
{
public:
    CMilTransformGroupDuce(CComposition *pComposition, CMilSlaveHandleTable *pTable)
        : CMilTransformDuce(pComposition), CMilCyclicResourceListEntry(pTable)
    {
        SetDirty(); // the factory sets the dirty bit (CResourceFactory.md)
    }
    ~CMilTransformGroupDuce() override;

    // Vtable {for CMilTransformDuce} 0x7FF4E177180.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38

protected:
    HRESULT GetMatrixCore(CMILMatrix *pMatrix) override;                                // +0x48

public:
    // Vtable {for CMilCyclicResourceListEntry} 0x7FF4E182A78.
    CMilSlaveResource *GetResource() override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_TRANSFORMGROUP *pCmd, const void *pvData,
                          UINT cbData);
    HRESULT ProcessAppend(CMilSlaveHandleTable *pTable, const MILCMD_TRANSFORMGROUP_APPEND *pCmd, const void *pvData,
                          UINT cbData);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);

    UINT m_cChildren;                       // +0x78
    CMilTransformDuce **m_rgpChildren;      // +0x80 heap array
};
static_assert(sizeof(CMilTransformDuce) + sizeof(CMilCyclicResourceListEntry) == 0x78, "CMilTransformGroupDuce layout");
static_assert(offsetof(CMilTransformGroupDuce, m_cChildren) == 0x78, "CMilTransformGroupDuce layout");
static_assert(sizeof(CMilTransformGroupDuce) == 0x88, "CMilTransformGroupDuce layout");
