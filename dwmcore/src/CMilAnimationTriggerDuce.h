#pragma once

// docs/CMilAnimationTriggerDuce.md: OpenDWM's animation trigger (type 0x4F23, command 0x4F48), 10240's
// CAnimationTrigger: animations that wait for it (ANIMATION_SETTRIGGER) begin when it fires (ANIMATIONTRIGGER_TRIGGER),
// all at the same time. Not in the original.

#include "CMilSlaveResource.h"
#include "DynArray.h"

class CMilAnimationDuce;

class CMilAnimationTriggerDuce : public CMilSlaveResource
{
public:
    explicit CMilAnimationTriggerDuce(CComposition *pComposition) : m_pComposition(pComposition) {}

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessTrigger(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATIONTRIGGER_TRIGGER *pCmd);

    // The animations that wait for it (CMilAnimationDuce::ProcessSetTrigger, ~CMilAnimationDuce).
    HRESULT AddAnimation(CMilAnimationDuce *pAnimation) { return m_animations.Add(pAnimation); }
    void RemoveAnimation(CMilAnimationDuce *pAnimation) { m_animations.Remove(pAnimation); }

    CComposition *m_pComposition;           // no reference
    DynArray<CMilAnimationDuce *, 0> m_animations;  // no references: each holds one on the trigger
    UINT64 m_qpcFired;                      // when it fired (QPC), 0 before
};
