#pragma once

// docs/CMilPathGeometryDuce.md: a path geometry. It keeps a copy of the command's MilPathGeometry (validated when it
// arrives) and reads it through a PathGeometryData view.

#include "CMilGeometryDuce.h"
#include "PathGeometryData.h"

class CMilPathGeometryDuce : public CMilGeometryDuce
{
public:
    explicit CMilPathGeometryDuce(CComposition *pComposition) : CMilGeometryDuce(pComposition) {}
    ~CMilPathGeometryDuce() override;

    // Vtable 0x7FF4E177270.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38

protected:
    HRESULT GetShapeDataCore(CShapeBase **ppShape) override;                            // +0x48

public:
    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_PATHGEOMETRY *pCmd, const void *pvData,
                          UINT cbData);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);
    HRESULT RegisterCollectionNotifiers(CMilSlaveHandleTable *pTable);

    PathGeometryData m_geometryData;                // +0x28
    UINT64 m_reserved118;                           // +0x118 (not used)
    MilFillMode::Enum m_fillRule;                   // +0x120
    UINT m_cbPathData;                              // +0x124
    MilPathGeometry *m_pPathData;                   // +0x128 heap copy of the command's data
    DynArray<CMilSlaveResource *, 1> m_resources;   // +0x130 the resources the data refers to (only the NULL entry)
};
static_assert(offsetof(CMilPathGeometryDuce, m_geometryData) == 0x28, "CMilPathGeometryDuce layout");
static_assert(offsetof(CMilPathGeometryDuce, m_fillRule) == 0x120, "CMilPathGeometryDuce layout");
static_assert(offsetof(CMilPathGeometryDuce, m_resources) == 0x130, "CMilPathGeometryDuce layout");
static_assert(sizeof(CMilPathGeometryDuce) == 0x150, "CMilPathGeometryDuce layout");
