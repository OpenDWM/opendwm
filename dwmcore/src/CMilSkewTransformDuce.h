#pragma once

// docs/CMilSkewTransformDuce.md: OpenDWM's 2D skew (type 0x4F11, command 0x4F2B), 10240's CSkewTransform: two angles in
// degrees about a center. A 2D transform (0x26). Not in the original.

#include "CMilTransformDuce.h"

class CMilSkewTransformDuce : public CMilTransformDuce
{
public:
    // 10240's defaults (CResourceFactory::Create 0x180068F74): no angles, the center at 0. Its cached matrix is out of
    // date from the start, so that the first GetMatrix computes it.
    explicit CMilSkewTransformDuce(CComposition *pComposition) : CMilTransformDuce(pComposition) { SetDirty(); }

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

protected:
    HRESULT GetMatrixCore(CMILMatrix *pMatrix) override;

public:
    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_SKEWTRANSFORM *pCmd);
    // An animation's value (MilAnimatedProperty: an angle or a center coordinate).
    HRESULT SetProperty(UINT property, float value);

    double m_angleX;    // degrees: x moves by y times its tangent
    double m_angleY;    // degrees: y moves by x times its tangent
    double m_centerX;
    double m_centerY;
};
