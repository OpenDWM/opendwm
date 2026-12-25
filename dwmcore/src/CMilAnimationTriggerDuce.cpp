// docs/CMilAnimationTriggerDuce.md (OpenDWM; 10240's CAnimationTrigger)

#include "CMilAnimationTriggerDuce.h"

#include "CComposition.h"
#include "CMilAnimationDuce.h"

// 10240's CAnimationTrigger::IsOfType (0x180008830).
bool CMilAnimationTriggerDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_ANIMATIONTRIGGER;
}

// 10240's CAnimationTrigger::ProcessTrigger (0x180008840): each of its animations that has primitives begins at the time
// (0: the frame's) and runs; an animation that gets its trigger later begins at the same time.
HRESULT CMilAnimationTriggerDuce::ProcessTrigger(CMilSlaveHandleTable *pTable,
                                                 const MILCMD_ANIMATIONTRIGGER_TRIGGER *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UINT64 qpcTime = pCmd->qpcTime ? pCmd->qpcTime : m_pComposition->GetFrameTime();
    for (UINT i = 0; i < m_animations.GetCount(); ++i)
        m_animations[i]->OnTrigger(qpcTime);
    m_qpcFired = qpcTime;
    return S_OK;
}
