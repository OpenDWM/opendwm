#pragma once

// docs/CMilScaleTransformDuce.md: a scale (scaleX, scaleY) about a centre (centerX, centerY), each value optionally from
// a double value resource.

#include "CMilTransformDuce.h"
#include "TMilSlaveValue.h"

class CMilScaleTransformDuce : public CMilTransformDuce
{
public:
    explicit CMilScaleTransformDuce(CComposition *pComposition) : CMilTransformDuce(pComposition) {}
    ~CMilScaleTransformDuce() override;

    // Vtable 0x7FF4E1770E0.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38

protected:
    HRESULT GetMatrixCore(CMILMatrix *pMatrix) override;                                // +0x48

public:
    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_SCALETRANSFORM *pCmd);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);
    HRESULT SynchronizeAnimatedFields();
    // OpenDWM: an animation's value (docs/CMilAnimationDuce.md; MilAnimatedProperty: a scale or a centre coordinate).
    HRESULT SetProperty(UINT property, float value);

    double m_scaleX;                        // +0x60
    CMilSlaveDouble *m_pScaleXAnimations;   // +0x68
    double m_scaleY;                        // +0x70
    CMilSlaveDouble *m_pScaleYAnimations;   // +0x78
    double m_centerX;                       // +0x80
    CMilSlaveDouble *m_pCenterXAnimations;  // +0x88
    double m_centerY;                       // +0x90
    CMilSlaveDouble *m_pCenterYAnimations;  // +0x98
};
static_assert(offsetof(CMilScaleTransformDuce, m_scaleX) == 0x60, "CMilScaleTransformDuce layout");
static_assert(sizeof(CMilScaleTransformDuce) == 0xA0, "CMilScaleTransformDuce layout");
