#pragma once

// docs/CMilScalarDuce.md: OpenDWM's scalar (type 0x4F22, command 0x4F46), 10240's CScalar: a float an application sets
// (SCALAR_SETVALUE), set into the properties it is bound to at the next frame. A base animation (0x4F21). Not in the
// original.

#include "CMilBaseAnimationDuce.h"

class CMilScalarDuce : public CMilBaseAnimationDuce
{
public:
    explicit CMilScalarDuce(CComposition *pComposition) : CMilBaseAnimationDuce(pComposition) {}
    ~CMilScalarDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessSetValue(CMilSlaveHandleTable *pTable, const MILCMD_SCALAR_SETVALUE *pCmd);

    void UpdateAnimateValues() override;
    bool IsAnimate() const override { return true; }    // 10240's CScalar::IsAnimate (0x1800F9D90)

protected:
    void OnAddBinding() override;

public:
    float m_value;                      // 0 until set
};
