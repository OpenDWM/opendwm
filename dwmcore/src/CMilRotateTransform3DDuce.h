#pragma once

// docs/CMilRotateTransform3DDuce.md: OpenDWM's 3D rotation (type 0x4F01, command 0x4F04), 10240's
// CRotateTransform3D: an angle in degrees about an axis through a center. A 3D transform (0x0E). Not in the original.

#include "CMilTransform3DDuce.h"

struct CMilExpressionValue;

class CMilRotateTransform3DDuce : public CMilTransform3DDuce
{
public:
    // 10240's defaults (CResourceFactory::Create 0x180068F74): no angle, the z axis, the center at 0.
    explicit CMilRotateTransform3DDuce(CComposition *pComposition)
    {
        UNREFERENCED_PARAMETER(pComposition);
        m_axisZ = 1.0;
    }

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    HRESULT GetRealization(CMILMatrix *pMatrix) override;
    HRESULT Append(CMILMatrix *pMatrix) override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_ROTATETRANSFORM3D *pCmd);
    // An animation's value (MilAnimatedProperty: the angle, a center or axis coordinate).
    HRESULT SetProperty(UINT property, float value);
    // An expression's read (docs/MilProperties.md): the same properties.
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue);

private:
    double *Field(UINT property);

public:

    double m_angle;     // degrees
    double m_axisX;
    double m_axisY;
    double m_axisZ;
    double m_centerX;
    double m_centerY;
    double m_centerZ;
};
