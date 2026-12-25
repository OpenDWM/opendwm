#pragma once

// docs/CMilManipulationTransformDuce.md: OpenDWM's manipulation transform (type 0x4F09, command 0x4F1A), 10240's
// CManipulationTransform: the 2D transform DirectManipulation moves (touch panning and zooming). Its application sets
// its components (a translation, a scale about a center); D5 adds what the DWM's own input does. Not in the original.

#include "CMilTransformDuce.h"

struct CMilExpressionValue;

class CMilManipulationTransformDuce : public CMilTransformDuce
{
public:
    // 10240's defaults (CManipulationTransform::CManipulationTransform 0x18007EE38): a scale of 1, the rest 0. Its cached
    // matrix is out of date from the start, so that the first GetMatrix computes it.
    explicit CMilManipulationTransformDuce(CComposition *pComposition) : CMilTransformDuce(pComposition)
    {
        m_rgScale[0] = m_rgScale[1] = m_rgScale[2] = 1.0f;
        SetDirty();
    }

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

protected:
    HRESULT GetMatrixCore(CMILMatrix *pMatrix) override;

public:
    HRESULT ProcessSetComponents(CMilSlaveHandleTable *pTable, const MILCMD_MANIPULATIONTRANSFORM_SETCOMPONENTS *pCmd);
    // A typed value (docs/MilProperties.md): one of the four components, a vector3 (MilAnimatedProperty).
    HRESULT SetProperty(UINT property, UINT valueType, const float *pValue);
    // An expression's read: a component, or the matrix.
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue);

private:
    float *Component(UINT property);

public:
    float m_rgTranslation[3];
    float m_rgComponent1[3];    // (guess: a rotation) kept, not used: 10240's matrix does not read it
    float m_rgScale[3];
    float m_rgCenter[3];
};
