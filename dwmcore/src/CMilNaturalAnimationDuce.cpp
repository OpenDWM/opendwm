// docs/CMilNaturalAnimationDuce.md (OpenDWM; 19041's CNaturalAnimation)

#include "CMilNaturalAnimationDuce.h"

#include "CComposition.h"
#include "CMilExpressionValueStack.h"
#include "Instrumentation.h"

#include <string.h>

namespace
{
namespace E = MilExpressionType;
namespace P = MilAnimatedProperty;
}

// 19041's CNaturalAnimation::CNaturalAnimation (0x18016AA88).
CMilNaturalAnimationDuce::CMilNaturalAnimationDuce(CComposition *pComposition)
    : CMilBaseExpressionDuce(pComposition), m_qpcBegin(0), m_stopBehavior(MilKeyframeStopBehavior::LeaveCurrentValue),
      m_delayBehavior(MilKeyframeDelayBehavior::TargetsOwnValue), m_delay(0.0f), m_fInitialValue(false),
      m_fFinalValue(false), m_fBegun(false), m_fSetUp(false), m_fCompleted(false)
{
    memset(m_rgInitialValue, 0, sizeof(m_rgInitialValue));
    memset(m_rgValue, 0, sizeof(m_rgValue));
    memset(m_rgFinalValue, 0, sizeof(m_rgFinalValue));
    memset(m_rgInitialVelocity, 0, sizeof(m_rgInitialVelocity));
}

bool CMilNaturalAnimationDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_NATURALANIMATION || CMilBaseExpressionDuce::IsOfType(type);
}

HRESULT CMilNaturalAnimationDuce::SetMotion(NaturalMotion::Kind kind, float a, float b)
{
    if (!m_motion.SetKind(kind))
        return TraceHR(E_INVALIDARG, 44881);
    m_motion.SetParameters(a, b);
    return S_OK;
}

// 19041's CNaturalAnimation::ProcessSetBounceParameters (0x1801D8650).
HRESULT CMilNaturalAnimationDuce::ProcessSetBounceParameters(const MILCMD_NATURALANIMATION_SETMOTION *pCmd)
{
    return SetMotion(NaturalMotion::Bounce, pCmd->rgParameters[0], pCmd->rgParameters[1]);
}

// 19041's CNaturalAnimation::ProcessSetSpringParameters (0x1801D8798).
HRESULT CMilNaturalAnimationDuce::ProcessSetSpringParameters(const MILCMD_NATURALANIMATION_SETMOTION *pCmd)
{
    return SetMotion(NaturalMotion::Spring, pCmd->rgParameters[0], pCmd->rgParameters[1]);
}

// 19041's CNaturalAnimation::ProcessSetCommonParameters (0x1801D86F0). The first begin stays.
HRESULT CMilNaturalAnimationDuce::ProcessSetCommonParameters(const MILCMD_NATURALANIMATION_SETCOMMONPARAMETERS *pCmd)
{
    m_delay = pCmd->delay;
    m_delayBehavior = pCmd->delayBehavior;
    m_stopBehavior = pCmd->stopBehavior;
    if (!pCmd->fNow && !m_fBegun)
    {
        m_qpcBegin = pCmd->qpcBegin;
        m_fBegun = true;
    }
    return S_OK;
}

// 19041's CNaturalAnimation::GetStopValue (0x1801D7D74).
const float *CMilNaturalAnimationDuce::GetStopValue() const
{
    switch (m_stopBehavior)
    {
    case MilKeyframeStopBehavior::SetToInitialValue: return m_rgInitialValue;
    case MilKeyframeStopBehavior::SetToFinalValue: return m_rgFinalValue;
    default: return m_rgValue;
    }
}

// 19041's CNaturalAnimation::ProcessSetBindingBroken (0x1801D8520). BUG FIX: 19041 sets the stop value even of one that
// has not had its values yet, a 0; ours leaves the target's.
HRESULT CMilNaturalAnimationDuce::ProcessSetBindingBroken(const MILCMD_BASEEXPRESSION_SETBINDINGBROKEN *pCmd)
{
    if (m_fHasTarget && pCmd->fStop && m_fSetUp)
    {
        CMilExpressionValue value;
        HRESULT hr = value.Set(m_outputType, GetStopValue());
        if (SUCCEEDED(hr))
            hr = SetOutputValue(value);
        if (FAILED(hr))
            return TraceHR(hr, 44882);
    }
    SetCounted(false);
    return CMilBaseExpressionDuce::ProcessSetBindingBroken(pCmd);
}

// 19041's CNaturalAnimation::SetProperty (0x1801D8B30). (Its delay and period as a time span are not here.) The values
// the application gives come here too: always 3 floats.
HRESULT CMilNaturalAnimationDuce::SetProperty(UINT property, UINT valueType, const float *pValue)
{
    const UINT c = GetExpressionTypeChannelCount(valueType);
    if (valueType != E::Scalar && valueType != E::Vector2 && valueType != E::Vector3)
        return TraceHR(E_INVALIDARG, 44883);
    float *pTarget;
    switch (property)
    {
    case P::NaturalFinalValue:
        pTarget = m_rgFinalValue;
        m_fFinalValue = true;
        break;
    case P::NaturalInitialValue:
        pTarget = m_rgInitialValue;
        m_fInitialValue = true;
        break;
    case P::NaturalInitialVelocity:
        pTarget = m_rgInitialVelocity;
        break;
    case P::NaturalDampingRatio:
    case P::NaturalPeriod:
    case P::NaturalAcceleration:
    case P::NaturalRestitution:
    {
        if (valueType != E::Scalar)
            return TraceHR(E_INVALIDARG, 44884);
        const bool fSpring = property == P::NaturalDampingRatio || property == P::NaturalPeriod;
        const bool fFirst = property == P::NaturalDampingRatio || property == P::NaturalAcceleration;
        if (!m_motion.SetKind(fSpring ? NaturalMotion::Spring : NaturalMotion::Bounce))
            return TraceHR(E_INVALIDARG, 44885);
        m_motion.SetParameters(fFirst ? *pValue : m_motion.GetParameter(0), fFirst ? m_motion.GetParameter(1) : *pValue);
        return S_OK;
    }
    default:
        return TraceHR(E_INVALIDARG, 44886);
    }
    memcpy(pTarget, pValue, c * sizeof(float));
    return S_OK;
}

// 19041's CNaturalAnimation::GetProperty (0x1801D7BC0).
HRESULT CMilNaturalAnimationDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const
{
    switch (property)
    {
    case P::NaturalFinalValue: return pValue->Set(m_outputType, m_rgFinalValue);
    case P::NaturalInitialValue: return pValue->Set(m_outputType, m_rgInitialValue);
    case P::NaturalInitialVelocity: return pValue->Set(m_outputType, m_rgInitialVelocity);
    case P::NaturalDampingRatio:
    case P::NaturalAcceleration: pValue->SetScalar(m_motion.GetParameter(0)); return S_OK;
    case P::NaturalPeriod:
    case P::NaturalRestitution: pValue->SetScalar(m_motion.GetParameter(1)); return S_OK;
    default: return TraceHR(E_INVALIDARG, 44887);
    }
}

// 19041's CNaturalAnimation::SetupAnimationIfNecessary (0x1801D9070), SampleInitialValueAndFinalValueIfNecessary
// (0x1801D88B0), InitializeForces (0x1801D7DEC): once. What the application gave no value for is the target's. A scalar
// or vector2 uses no other axes.
HRESULT CMilNaturalAnimationDuce::SetUp()
{
    if (m_fSetUp)
        return S_OK;
    const UINT c = GetExpressionTypeChannelCount(m_outputType);
    if (c < 1 || c > 3)
        return TraceHR(E_INVALIDARG, 44888);
    if (!m_fInitialValue || !m_fFinalValue)
    {
        CMilExpressionValue value;
        if (!TryGetTargetValue(&value))
            return TraceHR(E_FAIL, 44889);
        HRESULT hr = ApplyTargetMask(&value);
        if (FAILED(hr))
            return hr;
        if (value.type != m_outputType)
            return TraceHR(E_INVALIDARG, 44890);
        if (!m_fInitialValue)
            memcpy(m_rgInitialValue, value.rgf, c * sizeof(float));
        if (!m_fFinalValue)
            memcpy(m_rgFinalValue, value.rgf, c * sizeof(float));
    }
    float rgOffset[3];
    for (UINT i = 0; i < 3; ++i)
    {
        if (i >= c)
            m_rgInitialValue[i] = m_rgFinalValue[i] = m_rgInitialVelocity[i] = 0.0f;
        rgOffset[i] = m_rgInitialValue[i] - m_rgFinalValue[i];
    }
    memcpy(m_rgValue, m_rgInitialValue, sizeof(m_rgValue));
    m_motion.Start(rgOffset, m_rgInitialVelocity);
    if (!m_fBegun)
    {
        m_qpcBegin = m_pComposition->GetFrameTime();
        m_fBegun = true;
    }
    m_fSetUp = true;
    return S_OK;
}

// 19041's CNaturalAnimation::GetForceForAxis, and the force it gives (CNaturalAnimationForce).
HRESULT CMilNaturalAnimationDuce::StartForce(UINT component, float value, float velocity)
{
    m_rgInitialValue[component] = value;
    m_rgInitialVelocity[component] = velocity;
    m_fInitialValue = true;
    m_fSetUp = m_fBegun = m_fCompleted = false;
    return SetUp();
}

bool CMilNaturalAnimationDuce::UpdateForce(float *pValue, float *pVelocity)
{
    const INT64 ticks = static_cast<INT64>(m_pComposition->GetFrameTime() - m_qpcBegin);
    const float time = static_cast<float>(static_cast<double>(ticks) / m_pComposition->m_qpcFrequency.QuadPart);
    float rgOffset[3];
    m_motion.Update(time > 0.0f ? time : 0.0f, rgOffset);
    const bool fInMotion = m_motion.IsInMotion();
    m_motion.GetVelocity(pVelocity);
    for (UINT i = 0; i < 3; ++i)
    {
        pValue[i] = m_rgFinalValue[i] + (fInMotion ? rgOffset[i] : 0.0f);
        if (!fInMotion)
            pVelocity[i] = 0.0f;
    }
    return fInMotion;
}

// 19041's CNaturalAnimation::CalculateValueWorker (0x1801D73D0), CalculateValue (0x1801D706C): in the delay the target's
// own value or the initial one; then the motion's until it rests, and the stop behavior's from then on.
HRESULT CMilNaturalAnimationDuce::CalculateValueWorker(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfCycle)
{
    UNREFERENCED_PARAMETER(frame);
    UNREFERENCED_PARAMETER(pfCycle);
    HRESULT hr = SetUp();
    if (FAILED(hr))
        return hr;
    if (m_fCompleted)
        return TraceHR(pStack->PushValue(m_outputType, GetStopValue()), 44891);

    const INT64 ticks = static_cast<INT64>(m_pComposition->GetFrameTime() - m_qpcBegin);
    const float time = static_cast<float>(static_cast<double>(ticks) / m_pComposition->m_qpcFrequency.QuadPart) - m_delay;
    SetCounted(true);
    if (time < 0.0f && m_delay > 0.0f)
    {
        if (m_delayBehavior != MilKeyframeDelayBehavior::InitialValue)
            return S_FALSE;
        return TraceHR(pStack->PushValue(m_outputType, m_rgInitialValue), 44892);
    }
    float rgOffset[3];
    m_motion.Update(time > 0.0f ? time : 0.0f, rgOffset);
    m_fCompleted = !m_motion.IsInMotion();
    for (UINT i = 0; i < 3; ++i)
        m_rgValue[i] = m_fCompleted ? m_rgFinalValue[i] : m_rgFinalValue[i] + rgOffset[i];
    if (!m_fCompleted)
        return TraceHR(pStack->PushValue(m_outputType, m_rgValue), 44893);
    SetCounted(false);
    hr = QueueStateChange(MilExpressionEvent::Completed);
    if (SUCCEEDED(hr))
        hr = pStack->PushValue(m_outputType, GetStopValue());
    return TraceHR(hr, 44894);
}
