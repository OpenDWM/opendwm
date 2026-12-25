#pragma once

// docs/CMilCombinedGeometryDuce.md: the boolean combination (union, intersect, xor, exclude) of two geometries. It can
// be part of a reference cycle, so it is in its handle table's cyclic list (+0x28).

#include "CMilGeometryDuce.h"
#include "CMilCyclicResourceListEntry.h"
#include "CShape.h"

class CMilCombinedGeometryDuce : public CMilGeometryDuce, public CMilCyclicResourceListEntry
{
public:
    CMilCombinedGeometryDuce(CComposition *pComposition, CMilSlaveHandleTable *pTable)
        : CMilGeometryDuce(pComposition), CMilCyclicResourceListEntry(pTable)
    {
    }
    ~CMilCombinedGeometryDuce() override;

    // Vtable {for CMilGeometryDuce} 0x7FF4E177220.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38

protected:
    HRESULT GetShapeDataCore(CShapeBase **ppShape) override;                            // +0x48

public:
    // Vtable {for CMilCyclicResourceListEntry} 0x7FF4E180C00.
    CMilSlaveResource *GetResource() override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_COMBINEDGEOMETRY *pCmd);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);

    CShape m_shape;                         // +0x40 the combination
    MilCombineMode::Enum m_combineMode;     // +0x168
    CMilGeometryDuce *m_pGeometry1;         // +0x170
    CMilGeometryDuce *m_pGeometry2;         // +0x178
};
static_assert(offsetof(CMilCombinedGeometryDuce, m_shape) == 0x40, "CMilCombinedGeometryDuce layout");
static_assert(offsetof(CMilCombinedGeometryDuce, m_combineMode) == 0x168, "CMilCombinedGeometryDuce layout");
static_assert(sizeof(CMilCombinedGeometryDuce) == 0x180, "CMilCombinedGeometryDuce layout");
