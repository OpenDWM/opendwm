#pragma once

// docs/CMilComponentTransform3DDuce.md: OpenDWM's 3D transform of components (type 0x4F12, command 0x4F2C), 10240's
// CComponentTransform3D: a matrix, then a scale, a rotation about an axis and an orientation, about a center. A 3D
// transform (0x0E). Not in the original.

#include "CMilTransform3DDuce.h"

struct CMilExpressionValue;

class CMilComponentTransform3DDuce : public CMilTransform3DDuce
{
public:
    // 10240's defaults (CComponentTransform3D::CComponentTransform3D 0x1800F8C80): the identity orientation, the z axis,
    // a scale of 1, the identity matrix; the center and the angle 0.
    explicit CMilComponentTransform3DDuce(CComposition *pComposition);

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    HRESULT GetRealization(CMILMatrix *pMatrix) override;
    // For a visual of a size, which the anchor point is relative to.
    HRESULT GetRealization(float width, float height, CMILMatrix *pMatrix);
    HRESULT Append(CMILMatrix *pMatrix) override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_COMPONENTTRANSFORM3D *pCmd);
    // An animation's value (MilAnimatedProperty: the rotation angle).
    HRESULT SetProperty(UINT property, float value);
    // A typed value (docs/MilProperties.md): the angle a float, the matrix a 4x4 matrix, the orientation a vector4, the
    // center, the axis and the scale vector3s.
    HRESULT SetProperty(UINT property, UINT valueType, const float *pValue);
    // An expression's read: the same properties.
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const;

    double m_rgCenter[3];
    double m_rgOrientation[4];  // a quaternion {x, y, z, w}
    double m_rgAxis[3];
    double m_angle;             // degrees, about m_rgAxis
    double m_rgScale[3];
    D2DMatrix m_matrix;         // applied first
    double m_rgOffset[3];       // 19041: ComponentOffset (0x44)
    double m_rgAnchorPoint[2];  // 19041: ComponentAnchorPoint (0x42)
};
