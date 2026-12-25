#pragma once

// docs/CMilGeometryGroupDuce.md: OpenDWM's clip group (type 0x4F13, command 0x4F2E), 10240's CGeometryGroup: the
// intersection of its clips, under its own transform (GEOMETRY_SETTRANSFORM). A geometry (0x2B). It can be part of a
// reference cycle, so it is in its handle table's cyclic list, as CMilCombinedGeometryDuce. Not in the original.

#include "CMilGeometryDuce.h"
#include "CMilCyclicResourceListEntry.h"
#include "ClipTransform.h"

class CShape;

class CMilGeometryGroupDuce : public CMilGeometryDuce, public CMilCyclicResourceListEntry
{
public:
    CMilGeometryGroupDuce(CComposition *pComposition, CMilSlaveHandleTable *pTable)
        : CMilGeometryDuce(pComposition), CMilCyclicResourceListEntry(pTable)
    {
    }
    ~CMilGeometryGroupDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    void UnRegisterNotifiers() override;
    CMilSlaveResource *GetResource() override;

protected:
    HRESULT GetShapeDataCore(CShapeBase **ppShape) override;

public:
    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRYGROUP *pCmd, const void *pvData,
                          UINT cbData);
    HRESULT ProcessSetTransform(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRY_SETTRANSFORM *pCmd);
    HRESULT ProcessSetTransformResource(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRY_SETTRANSFORMRESOURCE *pCmd);

private:
    void UnRegisterChildren();
    HRESULT Append(CMilGeometryDuce **rgpChildren, UINT cChildren);

public:
    CMilGeometryDuce **m_rgpChildren;   // registered (the group depends on them)
    UINT m_cChildren;
    CShape *m_pOwnedShape;              // the shape GetShapeDataCore built
    ClipTransform m_transform;
};
