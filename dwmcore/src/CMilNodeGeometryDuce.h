#pragma once

// docs/CMilNode.md: OpenDWM's ellipse, line and path geometries (types 0x4F3A-0x4F3C), 19041's CEllipseGeometry,
// CLineGeometry and CPathGeometry: a node's values as an outline, under the geometry's transform, trimmed. Not in the
// original.

#include "CMilGeometryDuce.h"
#include "CMilNode.h"
#include "ClipTransform.h"

class CMilNodeGeometryDuce : public CMilGeometryDuce
{
public:
    CMilNodeGeometryDuce(CComposition *pComposition, const MilNodeSchema *pSchema) : CMilGeometryDuce(pComposition)
    {
        m_node.Init(*pSchema, this);
    }
    ~CMilNodeGeometryDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override
    {
        return type == m_node.GetSchema().type || type == TYPE_GEOMETRY;
    }
    void UnRegisterNotifiers() override;
    CMilNode *GetMilNode() override { return &m_node; }
    HRESULT BuildOutline(CShape **ppShape) override;

    HRESULT ProcessSetTransformResource(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRY_SETTRANSFORMRESOURCE *pCmd);

protected:
    HRESULT GetShapeDataCore(CShapeBase **ppShape) override;

private:
    CMilNode m_node;
    ClipTransform m_transform;
    CShape *m_pOwnedShape;              // the shape GetShapeDataCore built
};
