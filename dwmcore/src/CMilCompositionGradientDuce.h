#pragma once

// docs/CMilCompositionGradientDuce.md: OpenDWM's linear and radial gradient brushes (types 0x4F38, 0x4F39), 19041's
// CLinearGradientBrush and CRadialGradientBrush: a node's points and stops, drawn by a pixel shader as Direct2D's
// gradient brushes. Not in the original.

#include "CMilCompositionBrushDuce.h"
#include "CMilNode.h"

class CContentImage;

class CMilCompositionGradientDuce : public CMilCompositionBrushDuce
{
public:
    CMilCompositionGradientDuce(CComposition *pComposition, const MilNodeSchema *pSchema)
        : CMilCompositionBrushDuce(pComposition)
    {
        m_node.Init(*pSchema, this);
    }
    ~CMilCompositionGradientDuce() override { m_node.UnRegisterNotifiers(); }

    bool IsOfType(MIL_RESOURCE_TYPE type) const override
    {
        return type == m_node.GetSchema().type || type == m_node.GetSchema().baseType ||
               CMilCompositionBrushDuce::IsOfType(type);
    }
    void UnRegisterNotifiers() override { m_node.UnRegisterNotifiers(); }
    CMilNode *GetMilNode() override { return &m_node; }
    HRESULT Draw(CDrawingContext *pContext, float width, float height) const override;

    // The gradient of an area of the size, whose space world takes to the pixels the image is placed in, over the whole
    // image. Without stops, nothing.
    HRESULT DrawInto(CContentImage *pImage, const CMILMatrix &world, float width, float height) const;

    CMilNode m_node;
};
