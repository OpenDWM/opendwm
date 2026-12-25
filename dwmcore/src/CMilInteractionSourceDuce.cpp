// docs/CMilInteractionTrackerDuce.md (OpenDWM; 19041's CManipulation)

#include "CMilInteractionSourceDuce.h"

#include "CMilConditionalExpressionDuce.h"
#include "CMilSlaveHandleTable.h"

#include <string.h>

namespace
{
void Assign(CMilConditionalExpressionDuce **pp, CMilConditionalExpressionDuce *p)
{
    if (p)
        p->AddRef();
    if (*pp)
        (*pp)->Release();
    *pp = p;
}
}

// 19041's CManipulation::CManipulation (0x1801D3AEC).
CMilInteractionSourceDuce::CMilInteractionSourceDuce(CComposition *pComposition) : m_scale(1.0f)
{
    UNREFERENCED_PARAMETER(pComposition);
    memset(m_rgpCenter, 0, sizeof(m_rgpCenter));
    memset(m_rgpDelta, 0, sizeof(m_rgpDelta));
    memset(m_rgfInertia, 0, sizeof(m_rgfInertia));
    memset(m_rgChaining, 0, sizeof(m_rgChaining));
    memset(&m_motion, 0, sizeof(m_motion));
    m_motion.scale = 1.0f;
    Begin();
}

CMilInteractionSourceDuce::~CMilInteractionSourceDuce()
{
    for (CMilConditionalExpressionDuce *&p : m_rgpCenter)
        Assign(&p, nullptr);
    for (CMilConditionalExpressionDuce *&p : m_rgpDelta)
        Assign(&p, nullptr);
}

bool CMilInteractionSourceDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_INTERACTIONSOURCE;
}

// 19041's CManipulation::ProcessSetSourceModifiers (0x1801D4278).
HRESULT CMilInteractionSourceDuce::ProcessSetModifiers(CMilSlaveHandleTable *pTable,
                                                       const MILCMD_INTERACTIONSOURCE_SETMODIFIERS *pCmd)
{
    CMilConditionalExpressionDuce *rgp[5];
    for (UINT i = 0; i < 5; ++i)
    {
        const HMIL_RESOURCE h = i < 2 ? pCmd->rghCenter[i] : pCmd->rghDelta[i - 2];
        rgp[i] = h ? static_cast<CMilConditionalExpressionDuce *>(pTable->GetResource(h, TYPE_CONDITIONALEXPRESSION))
                   : nullptr;
        if (h && !rgp[i])
            return TraceHR(UCEERR_MALFORMEDPACKET, 45054);
    }
    for (UINT i = 0; i < 5; ++i)
        Assign(i < 2 ? &m_rgpCenter[i] : &m_rgpDelta[i - 2], rgp[i]);
    return S_OK;
}

// 19041's CManipulation::ProcessUpdateSettings (0x1801D4494).
HRESULT CMilInteractionSourceDuce::ProcessSetSettings(CMilSlaveHandleTable *pTable,
                                                      const MILCMD_INTERACTIONSOURCE_SETSETTINGS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    for (UINT i = 0; i < 3; ++i)
    {
        m_rgfInertia[i] = pCmd->rgfInertia[i] != 0;
        m_rgChaining[i] = pCmd->rgChaining[i];
    }
    return S_OK;
}

void CMilInteractionSourceDuce::Begin()
{
    m_rgPosition[0] = m_rgPosition[1] = 0.0f;
    m_scale = 1.0f;
    m_rgChained[0] = m_rgChained[1] = 0.0f;
    m_rgChained[2] = 1.0f;
    m_rgfMovesLast[0] = m_rgfMovesLast[1] = m_rgfMovesLast[2] = false;
}

void CMilInteractionSourceDuce::SetMotion(const InteractionInput::Motion &motion)
{
    m_motion = motion;
    m_rgPosition[0] += motion.rgTranslation[0];
    m_rgPosition[1] += motion.rgTranslation[1];
    m_scale *= motion.scale;
}

void CMilInteractionSourceDuce::ClearMotion()
{
    m_motion.rgTranslation[0] = m_motion.rgTranslation[1] = 0.0f;
    m_motion.scale = 1.0f;
}

HRESULT CMilInteractionSourceDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const
{
    namespace P = MilAnimatedProperty;
    float rgf[3] = {};
    switch (property)
    {
    case P::SourcePosition: memcpy(rgf, m_rgPosition, sizeof(m_rgPosition)); break;
    case P::SourceDeltaPosition: memcpy(rgf, m_motion.rgTranslation, sizeof(m_motion.rgTranslation)); break;
    case P::SourcePositionVelocity: memcpy(rgf, m_motion.rgVelocity, sizeof(m_motion.rgVelocity)); break;
    case P::SourceScale: pValue->SetScalar(m_scale); return S_OK;
    case P::SourceDeltaScale: pValue->SetScalar(m_motion.scale); return S_OK;
    case P::SourceScaleVelocity: pValue->SetScalar(m_motion.scaleVelocity); return S_OK;
    default: return TraceHR(E_INVALIDARG, 45055);
    }
    return pValue->Set(MilExpressionType::Vector3, rgf);
}
