#pragma once

// OpenDWM: 19041's CRegionGeometry (type 142, commands 0x1EE / 0x249 / 0x24A): a clip geometry made of axis-aligned
// rectangles, optionally transformed by a ClipTransform.

#include "CMilGeometryDuce.h"
#include "ClipTransform.h"
#include "DynArray.h"
#include "TMilRect.h"

class CShape;

class CMilRegionGeometryDuce : public CMilGeometryDuce
{
public:
    explicit CMilRegionGeometryDuce(CComposition *pComposition)
        : CMilGeometryDuce(pComposition), m_pOwnedShape(nullptr)
    {
    }
    ~CMilRegionGeometryDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    void UnRegisterNotifiers() override;

protected:
    HRESULT GetShapeDataCore(CShapeBase **ppShape) override;

public:
    HRESULT ProcessSetRects(CMilSlaveHandleTable *pTable, const MILCMD_REGIONGEOMETRY_SETRECTS *pCmd,
                            const void *pvData, UINT cbData);
    HRESULT ProcessSetTransform(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRY_SETTRANSFORM *pCmd);
    HRESULT ProcessSetTransformResource(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRY_SETTRANSFORMRESOURCE *pCmd);

    DynArray<MilRectF, 0> m_rects;
    CShape *m_pOwnedShape;
    ClipTransform m_transform;
};
