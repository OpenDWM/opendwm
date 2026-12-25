#pragma once

// docs/CMilScaleTransform3DDuce.md: OpenDWM's 3D scale (type 0x4F0F, command 0x4F29), 10240's CScaleTransform3D: a
// scale along x, y and z about a center. A 3D transform (0x0E). Not in the original.

#include "CMilTransform3DDuce.h"

class CMilScaleTransform3DDuce : public CMilTransform3DDuce
{
public:
    // 10240's defaults (CResourceFactory::Create 0x180068F74): a scale of 1, the center at 0.
    explicit CMilScaleTransform3DDuce(CComposition *pComposition)
    {
        UNREFERENCED_PARAMETER(pComposition);
        m_scaleX = 1.0;
        m_scaleY = 1.0;
        m_scaleZ = 1.0;
    }

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    HRESULT GetRealization(CMILMatrix *pMatrix) override;
    HRESULT Append(CMILMatrix *pMatrix) override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_SCALETRANSFORM3D *pCmd);
    // An animation's value (MilAnimatedProperty: a scale or center coordinate).
    HRESULT SetProperty(UINT property, float value);

    double m_scaleX;
    double m_scaleY;
    double m_scaleZ;
    double m_centerX;
    double m_centerY;
    double m_centerZ;
};
