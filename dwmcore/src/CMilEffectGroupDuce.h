#pragma once

// docs/CMilEffectGroupDuce.md: OpenDWM's effect group (type 0x4F03, command 0x4F06), 10240's CEffectGroup: an opacity
// and a 3D transform that a visual's effect (VISUAL_SETEFFECT) applies to the visual and its subtree. Not in the
// original.

#include "CMilSlaveResource.h"

class CMilEffectGroupDuce : public CMilSlaveResource
{
public:
    // 10240's default opacity is 1 (CResourceFactory::Create 0x180068F74).
    explicit CMilEffectGroupDuce(CComposition *pComposition)
    {
        UNREFERENCED_PARAMETER(pComposition);
        m_opacity = 1.0;
    }
    ~CMilEffectGroupDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    void UnRegisterNotifiers() override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_EFFECTGROUP *pCmd);
    // 19041's per-property setters (0x20B, 0x20A).
    HRESULT ProcessSetTransform3D(CMilSlaveHandleTable *pTable, const MILCMD_EFFECTGROUP_SETTRANSFORM3D *pCmd);
    HRESULT ProcessSetFlags(CMilSlaveHandleTable *pTable, const MILCMD_EFFECTGROUP_SETFLAGS *pCmd);
    // An animation's value (MilAnimatedProperty: the opacity).
    HRESULT SetProperty(UINT property, float value);

    // The opacity in [0, 1]; a NaN is 1 (10240's CVisual::GetEffectAlpha 0x1800DD3A8).
    float GetOpacity() const;

    double m_opacity;
    UINT m_flags;                           // (guess: name) 0 in every D0 tape; kept, not used
    CMilSlaveResource *m_pTransform;        // a 3D or 2D transform (CMilTransform3DDuce::Find), a reference, or nullptr
};
