#pragma once

// docs/CMilProxyGeometryDuce.md: OpenDWM's stand-in for one geometry (type 0x4F35), 19041's CProxyGeometry, the clip
// Windows.UI.Composition's CompositionGeometricClip makes. A clip group (0x4F13) of at most that geometry, with the
// group's commands; without a geometry it clips nothing, where a group without clips leaves nothing. Not in the original.

#include "CMilGeometryGroupDuce.h"
#include "CMilNode.h"

class CMilProxyGeometryDuce : public CMilGeometryGroupDuce
{
public:
    CMilProxyGeometryDuce(CComposition *pComposition, CMilSlaveHandleTable *pTable)
        : CMilGeometryGroupDuce(pComposition, pTable), m_layoutWidth(0.0f), m_layoutHeight(0.0f)
    {
        m_node.Init(*MilNodeSchema::Find(TYPE_PROXYGEOMETRY), this);
    }
    ~CMilProxyGeometryDuce() override { m_node.UnRegisterNotifiers(); }

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    void UnRegisterNotifiers() override
    {
        m_node.UnRegisterNotifiers();
        CMilGeometryGroupDuce::UnRegisterNotifiers();
    }
    CMilNode *GetMilNode() override { return &m_node; }
    // The clipped visual's size, for the view box.
    void SetLayoutSize(float width, float height);

protected:
    HRESULT GetShapeDataCore(CShapeBase **ppShape) override;

private:
    CMilNode m_node;                // the view box
    float m_layoutWidth, m_layoutHeight;
};
