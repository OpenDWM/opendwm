#pragma once

// docs/CMilTranslateTransformDuce.md: a translation (x, y), each optionally from a double value resource.

#include "CMilTransformDuce.h"
#include "TMilSlaveValue.h"

class CMilTranslateTransformDuce : public CMilTransformDuce
{
public:
    explicit CMilTranslateTransformDuce(CComposition *pComposition) : CMilTransformDuce(pComposition) {}
    ~CMilTranslateTransformDuce() override;

    // Vtable 0x7FF4E177090.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38

protected:
    HRESULT GetMatrixCore(CMILMatrix *pMatrix) override;                                // +0x48

public:
    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_TRANSLATETRANSFORM *pCmd);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);
    HRESULT SynchronizeAnimatedFields();
    // OpenDWM: an animation's value (docs/CMilAnimationDuce.md; MilAnimatedProperty: x or y).
    HRESULT SetProperty(UINT property, float value);

    double m_x;                             // +0x60
    CMilSlaveDouble *m_pXAnimations;        // +0x68
    double m_y;                             // +0x70
    CMilSlaveDouble *m_pYAnimations;        // +0x78
};
static_assert(offsetof(CMilTranslateTransformDuce, m_x) == 0x60, "CMilTranslateTransformDuce layout");
static_assert(sizeof(CMilTranslateTransformDuce) == 0x80, "CMilTranslateTransformDuce layout");
