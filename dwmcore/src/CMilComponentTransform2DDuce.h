#pragma once

// OpenDWM: 19041's CComponentTransform2D (type 27, commands 0x3C..0x41): 2D transform composed of anchor point,
// center point, scale, rotation angle (radians), offset, and a 3x2 matrix. A 2D transform (TYPE_TRANSFORM).

#include "CMilTransformDuce.h"

struct CMilExpressionValue;

class CMilComponentTransform2DDuce : public CMilTransformDuce
{
public:
    explicit CMilComponentTransform2DDuce(CComposition *pComposition);

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

protected:
    HRESULT GetMatrixCore(CMILMatrix *pMatrix) override;

public:
    // Computes the 2D matrix for a given target size (for AnchorPoint when used by a SurfaceBrush or clip).
    void GetMatrixForSize(float width, float height, CMILMatrix *pMatrix) const;

    HRESULT SetProperty(UINT property, float value);
    HRESULT SetProperty(UINT property, UINT valueType, const float *pValue);
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const;

    float m_anchor[2];          // {0, 0}
    float m_center[2];          // {0, 0}
    float m_offset[2];          // {0, 0}
    float m_rotationAngle;      // degrees (SetProperty(Component2DRotationAngle) takes degrees via decoder rad->deg)
    float m_scale[2];           // {1, 1}
    float m_matrix[6];          // 3x2 {m11, m12, m21, m22, dx, dy}, default identity
};
