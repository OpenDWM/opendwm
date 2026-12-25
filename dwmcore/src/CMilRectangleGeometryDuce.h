#pragma once

// docs/CMilRectangleGeometryDuce.md: a rectangle geometry, optionally from a rect value resource.

#include "CMilGeometryDuce.h"
#include "ClipTransform.h"
#include "TMilSlaveValue.h"

struct CMilExpressionValue;

class CMilRectangleGeometryDuce : public CMilGeometryDuce
{
public:
    explicit CMilRectangleGeometryDuce(CComposition *pComposition) : CMilGeometryDuce(pComposition) {}
    ~CMilRectangleGeometryDuce() override;

    // Vtable 0x7FF4E1771D0.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38

protected:
    HRESULT GetShapeDataCore(CShapeBase **ppShape) override;                            // +0x48

public:
    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_RECTANGLEGEOMETRY *pCmd);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);
    // OpenDWM: the corner radii (docs/dcomp-plan.md D4).
    HRESULT ProcessSetRadii(CMilSlaveHandleTable *pTable, const MILCMD_RECTANGLEGEOMETRY_SETRADII *pCmd);
    // OpenDWM: an animation's value (docs/CMilAnimationDuce.md; MilAnimatedProperty: an edge or a corner radius).
    HRESULT SetProperty(UINT property, float value);
    // OpenDWM: the same, and 19041's position and size, vector2s.
    HRESULT SetProperty(UINT property, UINT valueType, const float *pValue);
    // OpenDWM: an expression's read (docs/MilProperties.md): the same properties.
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const;
    // OpenDWM: the clip's transform (docs/dcomp-plan.md D7a; ClipTransform.h).
    HRESULT ProcessSetTransform(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRY_SETTRANSFORM *pCmd);
    // OpenDWM: 19041's GEOMETRY_SETTRANSFORM (transform handle) and RECTANGLEGEOMETRY_SETRECTANGLE mode flags.
    HRESULT ProcessSetTransformResource(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRY_SETTRANSFORMRESOURCE *pCmd);
    HRESULT ProcessSetMode(CMilSlaveHandleTable *pTable, const MILCMD_RECTANGLEGEOMETRY_SETMODE *pCmd);
    void SetInsetLayoutSize(float width, float height);
    HRESULT BuildOutline(CShape **ppShape) override;

private:
    void SetRect(const MilPointAndSizeD &rect);

public:
    CShapeBase *m_pOwnedShape;              // +0x28 the shape built by GetShapeDataCore (a CRectangle or an empty CShape)
    MilPointAndSizeD m_rect;                // +0x30
    CMilSlaveRect *m_pRectAnimations;       // +0x50
    float m_rgRadii[8];                     // +0x58 OpenDWM: MILCMD_RECTANGLEGEOMETRY_SETRADII's (D4)
    ClipTransform m_transform;              // +0x78 OpenDWM: MILCMD_GEOMETRY_SETTRANSFORM's (D7a)
    bool m_fUseInset;                       // 19041: right and bottom are insets from the visual's layout size
    bool m_fUseCornerRadius;                // 19041: uniform corner radius
    float m_insetWidth;                     // visual layout size last passed by SetInsetLayoutSize
    float m_insetHeight;
    float m_rgTrim[3];                      // OpenDWM: 19041's trims: start, end less 1, offset (0: the whole outline)
};
static_assert(offsetof(CMilRectangleGeometryDuce, m_rect) == 0x30, "CMilRectangleGeometryDuce layout");
static_assert(offsetof(CMilRectangleGeometryDuce, m_transform) == 0x78, "CMilRectangleGeometryDuce layout");
