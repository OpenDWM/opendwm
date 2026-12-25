// docs/CMilInteractionTrackerDuce.md (OpenDWM; 19041's CInteractionTracker)

#include "CMilInteractionTrackerDuce.h"

#include "CComposition.h"
#include "CMilConditionalExpressionDuce.h"
#include "CMilExpressionManager.h"
#include "CMilInteractionDuce.h"
#include "CMilInteractionSourceDuce.h"
#include "CMilKeyframeAnimationDuce.h"
#include "CMilNaturalAnimationDuce.h"
#include "CMilSlaveHandleTable.h"
#include "IMilServerChannel.h"
#include "Instrumentation.h"
#include "platform/DragRegions.h"

#include <math.h>
#include <string.h>

namespace
{
namespace E = MilExpressionType;
namespace P = MilAnimatedProperty;

const float c_epsilon = 0.0000011920929f;
const UINT c_chainingNever = 2;             // InteractionChainingMode.Never

float Min(float a, float b) { return a < b ? a : b; }
float Max(float a, float b) { return a > b ? a : b; }
float Clamp(float x, float low, float high) { return Min(Max(x, low), high); }

// The order the axes are computed in: the position follows the scale.
const TrackerMotion::Axis c_rgAxes[] = {TrackerMotion::Scale, TrackerMotion::X, TrackerMotion::Y};

template <typename T> void Assign(T **pp, T *p)
{
    if (p)
        p->AddRef();
    if (*pp)
        (*pp)->Release();
    *pp = p;
}

HRESULT GetConditional(CMilSlaveHandleTable *pTable, HMIL_RESOURCE h, CMilConditionalExpressionDuce **pp)
{
    *pp = h ? static_cast<CMilConditionalExpressionDuce *>(pTable->GetResource(h, TYPE_CONDITIONALEXPRESSION)) : nullptr;
    return h && !*pp ? TraceHR(UCEERR_MALFORMEDPACKET, 44930) : S_OK;
}
}

// 19041's CInteractionTracker::CInteractionTracker (0x1801C7248).
CMilInteractionTrackerDuce::CMilInteractionTrackerDuce(CComposition *pComposition)
    : m_pComposition(pComposition), m_pNext(pComposition->m_pTrackers), m_state(State::Idle), m_scale(1.0f),
      m_minScale(1.0f), m_maxScale(1.0f), m_scaleDecay(0.015f), m_fMotions(false), m_inertiaFrame(~0ull),
      m_callbackMask(0), m_requestId(0), m_sentState(State::Idle), m_sentScale(1.0f), m_fValuesChanged(false),
      m_fForceValues(false), m_fImpulse(false), m_fRestarting(false), m_fQuietAnimation(false), m_fHoldIdle(false),
      m_fPositionSet(false), m_fUnclamped(false), m_fCounted(false), m_fLeads(false),
      m_pContact(nullptr), m_fContactStays(false)
{
    pComposition->m_pTrackers = this;
    m_rgPosition[0] = m_rgPosition[1] = m_rgShownPosition[0] = m_rgShownPosition[1] = 0.0f;
    m_shownScale = 1.0f;
    m_rgPositionDecay[0] = m_rgPositionDecay[1] = 0.05f;
    memset(m_rgMinPosition, 0, sizeof(m_rgMinPosition));
    memset(m_rgMaxPosition, 0, sizeof(m_rgMaxPosition));
    memset(m_rgScaleCenter, 0, sizeof(m_rgScaleCenter));
    memset(m_rgInertiaCenter, 0, sizeof(m_rgInertiaCenter));
    memset(m_rgImpulseCenter, 0, sizeof(m_rgImpulseCenter));
    memset(m_rgSentPosition, 0, sizeof(m_rgSentPosition));
    memset(&m_lastInertia, 0, sizeof(m_lastInertia));
    memset(m_rgpCenterPoints, 0, sizeof(m_rgpCenterPoints));
    memset(m_rgpAnimations, 0, sizeof(m_rgpAnimations));
    memset(m_rgpNatural, 0, sizeof(m_rgpNatural));
    memset(m_rgfRestart, 0, sizeof(m_rgfRestart));
    memset(m_rgfSelect, 0, sizeof(m_rgfSelect));
    memset(&m_settled, 0, sizeof(m_settled));
    memset(m_rgfResetVelocity, 0, sizeof(m_rgfResetVelocity));
    memset(m_rgqpcStart, 0, sizeof(m_rgqpcStart));
    for (Modifier &modifier : m_rgModifiers)
        modifier.pCondition = nullptr;
}

CMilInteractionTrackerDuce::~CMilInteractionTrackerDuce()
{
    CMilInteractionTrackerDuce **pp = &m_pComposition->m_pTrackers;
    while (*pp != this)
        pp = &(*pp)->m_pNext;
    *pp = m_pNext;
    while (IsBound())
        Unbind(m_bound[0].p);
    ReleaseSources();
    SetCounted(false);
    StopAnimation(Position);
    StopAnimation(Scale);
    ReleaseModifierAnimations();
    for (Modifier &modifier : m_rgModifiers)
        Assign<CMilConditionalExpressionDuce>(&modifier.pCondition, nullptr);
    for (CMilConditionalExpressionDuce *&pCenter : m_rgpCenterPoints)
        Assign<CMilConditionalExpressionDuce>(&pCenter, nullptr);
}

bool CMilInteractionTrackerDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_INTERACTIONTRACKER || type == TYPE_NOTIFICATIONRESOURCE;
}

void CMilInteractionTrackerDuce::SetCounted(bool fCounted)
{
    if (fCounted == m_fCounted)
        return;
    CMilExpressionManager *pManager = m_pComposition->GetExpressionManager();
    if (fCounted)
        pManager->AddPlaying();
    else
        pManager->RemovePlaying();
    m_fCounted = fCounted;
}

// ---------------------------------------------------------------------------------------------------------------------
// The position, the scale and their limits

float CMilInteractionTrackerDuce::GetValue(TrackerMotion::Axis axis) const
{
    return axis == TrackerMotion::Scale ? m_scale : m_rgPosition[axis];
}

// 19041's CInteractionTracker::SetPosition (0x1801CBEF8).
void CMilInteractionTrackerDuce::SetPosition(float x, float y, Source source)
{
    if (m_rgPosition[0] == x && m_rgPosition[1] == y)
        return;
    m_rgPosition[0] = m_rgShownPosition[0] = x;
    m_rgPosition[1] = m_rgShownPosition[1] = y;
    m_fValuesChanged = true;
    if (source == Own)
        MoveBound(x, y, false);
}

// 19041's CInteractionTracker::SetScale (0x1801CC41C): one that is not its inertia's scales the position about the
// center its request gave, unless an animation or a request moves the position too, or it follows another tracker.
void CMilInteractionTrackerDuce::SetScale(float scale, Source source)
{
    scale = Max(0.001f, scale);
    if (scale == m_scale)
        return;
    const float ratio = scale / m_scale;
    m_scale = m_shownScale = scale;
    if (source == Own)
        ScaleBound(scale, false);
    if (!IsFollower() &&
        (m_state == State::Idle || (m_state == State::CustomAnimation && !m_rgpAnimations[Position] &&
                                    m_rgpAnimations[Scale] && !m_fPositionSet)))
    {
        SetPosition((m_rgPosition[0] - m_rgScaleCenter[0]) * ratio + m_rgScaleCenter[0],
                    (m_rgPosition[1] - m_rgScaleCenter[1]) * ratio + m_rgScaleCenter[1]);
    }
    m_fValuesChanged = true;
}

// 19041's CInteractionTracker::EnsurePositionIsGreaterThanOrEqualToMin (0x1801C9178) and ..LessThanOrEqualToMax
// (0x1801C9208), EnsureScale.. (0x1801C9298, 0x1801C92D4). An inertia comes back to the limits by itself.
void CMilInteractionTrackerDuce::ClampPosition(bool fX, bool fY)
{
    if (m_state != State::Idle || m_fRestarting)
        return;
    SetPosition(fX ? Clamp(m_rgPosition[0], m_rgMinPosition[0], m_rgMaxPosition[0]) : m_rgPosition[0],
                fY ? Clamp(m_rgPosition[1], m_rgMinPosition[1], m_rgMaxPosition[1]) : m_rgPosition[1]);
}

void CMilInteractionTrackerDuce::ClampScale()
{
    if (m_state == State::Idle && !m_fRestarting)
        SetScale(Clamp(m_scale, m_minScale, m_maxScale));
}

// 19041's CInteractionTracker::SetMinPosition (0x1801CBD38), SetMaxPosition (0x1801CBB78), SetMinScale (0x1801CBE40),
// SetMaxScale (0x1801CBC80): each moves the other one past it.
void CMilInteractionTrackerDuce::SetMinPosition(const float *pValue)
{
    bool rgfChanged[2];
    for (UINT i = 0; i < 2; ++i)
    {
        rgfChanged[i] = fabsf(m_rgMinPosition[i] - pValue[i]) >= c_epsilon;
        m_rgMinPosition[i] = pValue[i];
        m_rgMaxPosition[i] = Max(m_rgMaxPosition[i], pValue[i]);
    }
    if (!m_fUnclamped)
        ClampPosition(rgfChanged[0], rgfChanged[1]);
}

void CMilInteractionTrackerDuce::SetMaxPosition(const float *pValue)
{
    bool rgfChanged[2];
    for (UINT i = 0; i < 2; ++i)
    {
        rgfChanged[i] = fabsf(m_rgMaxPosition[i] - pValue[i]) >= c_epsilon;
        m_rgMaxPosition[i] = pValue[i];
        m_rgMinPosition[i] = Min(m_rgMinPosition[i], pValue[i]);
    }
    if (!m_fUnclamped)
        ClampPosition(rgfChanged[0], rgfChanged[1]);
}

void CMilInteractionTrackerDuce::SetMinScale(float scale)
{
    m_minScale = scale;
    m_maxScale = Max(m_maxScale, scale);
    ClampScale();
}

void CMilInteractionTrackerDuce::SetMaxScale(float scale)
{
    m_maxScale = scale;
    m_minScale = Min(m_minScale, scale);
    ClampScale();
}

// 19041's CInteractionTracker::IsOutOfBounds (0x1801C9D58).
bool CMilInteractionTrackerDuce::IsOutOfBounds() const
{
    return m_rgPosition[0] < m_rgMinPosition[0] || m_rgPosition[0] > m_rgMaxPosition[0] ||
           m_rgPosition[1] < m_rgMinPosition[1] || m_rgPosition[1] > m_rgMaxPosition[1] || m_scale < m_minScale ||
           m_scale > m_maxScale;
}

HRESULT CMilInteractionTrackerDuce::SetProperty(UINT property, UINT valueType, const float *pValue)
{
    const bool fVector = valueType == E::Vector3 || valueType == E::Vector2;
    const bool fScalar = valueType == E::Scalar;
    const float rgBefore[] = {m_rgPosition[0], m_rgPosition[1], m_scale};
    UINT axes = 0;
    if (fVector && property == P::TrackerPosition)
        SetPosition(pValue[0], pValue[1]);
    else if (fVector && (property == P::TrackerMinPosition || property == P::TrackerMaxPosition))
    {
        if (property == P::TrackerMinPosition)
            SetMinPosition(pValue);
        else
            SetMaxPosition(pValue);
        axes = AxisX | AxisY;
    }
    else if (fVector && property == P::TrackerPositionDecay)
    {
        m_rgPositionDecay[0] = Clamp(1.0f - pValue[0], 0.0f, 1.0f);
        m_rgPositionDecay[1] = Clamp(1.0f - pValue[1], 0.0f, 1.0f);
    }
    else if (fScalar && property == P::TrackerScale)
        SetScale(*pValue);
    else if (fScalar && (property == P::TrackerMinScale || property == P::TrackerMaxScale))
    {
        if (property == P::TrackerMinScale)
            SetMinScale(*pValue);
        else
            SetMaxScale(*pValue);
        axes = AnyAxis;
    }
    else if (fScalar && property == P::TrackerScaleDecay)
        m_scaleDecay = Clamp(1.0f - *pValue, 0.0f, 1.0f);
    else
        return TraceHR(E_INVALIDARG, 44931);
    // What limits that an expression or an animation changes move moves the bound ones; not the application's own.
    if (m_pComposition->GetExpressionManager()->IsUpdating())
        SynchronizeBound(axes & ((m_rgPosition[0] != rgBefore[0] ? AxisX : 0) |
                                 (m_rgPosition[1] != rgBefore[1] ? AxisY : 0) |
                                 (m_scale != rgBefore[2] ? AxisScale : 0)));
    return S_OK;
}

HRESULT CMilInteractionTrackerDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const
{
    const TrackerMotion &x = m_rgMotions[TrackerMotion::X], &y = m_rgMotions[TrackerMotion::Y],
                        &scale = m_rgMotions[TrackerMotion::Scale];
    float rgf[3] = {};
    switch (property)
    {
    case P::TrackerPosition: memcpy(rgf, m_rgShownPosition, sizeof(m_rgShownPosition)); break;
    case P::TrackerMinPosition: memcpy(rgf, m_rgMinPosition, sizeof(m_rgMinPosition)); break;
    case P::TrackerMaxPosition: memcpy(rgf, m_rgMaxPosition, sizeof(m_rgMaxPosition)); break;
    case P::TrackerPositionDecay: memcpy(rgf, m_rgPositionDecay, sizeof(m_rgPositionDecay)); break;
    case P::TrackerNaturalRestingPosition:
        rgf[0] = m_fMotions && x.m_fStarted ? x.GetNaturalRestingValue() : m_rgPosition[0];
        rgf[1] = m_fMotions && y.m_fStarted ? y.GetNaturalRestingValue() : m_rgPosition[1];
        break;
    case P::TrackerPositionVelocity:
        rgf[0] = m_fMotions ? x.GetVelocity() : 0.0f;
        rgf[1] = m_fMotions ? y.GetVelocity() : 0.0f;
        break;
    case P::TrackerScale:
    case P::TrackerScaleOnly: pValue->SetScalar(m_shownScale); return S_OK;
    case P::TrackerMinScale: pValue->SetScalar(m_minScale); return S_OK;
    case P::TrackerMaxScale: pValue->SetScalar(m_maxScale); return S_OK;
    case P::TrackerPositionX: pValue->SetScalar(m_rgShownPosition[0]); return S_OK;
    case P::TrackerPositionY: pValue->SetScalar(m_rgShownPosition[1]); return S_OK;
    case P::TrackerNaturalRestingScale:
        pValue->SetScalar(m_fMotions && scale.m_fStarted ? scale.GetNaturalRestingValue() : m_scale);
        return S_OK;
    case P::TrackerScaleVelocity: pValue->SetScalar(m_fMotions ? scale.GetVelocity() : 0.0f); return S_OK;
    case P::TrackerScaleDecay: pValue->SetScalar(m_scaleDecay); return S_OK;
    // On whole pixels when nothing moves it, or a slow contact (InteractionSourceManager::
    // IsPositionRoundingSuggestedForActiveManipulation 0x18021336C).
    case P::TrackerRoundingSuggested:
        pValue->SetScalar(m_state == State::Idle || (m_state == State::Interacting && m_fMotions &&
                                                     fabsf(x.GetVelocity()) < 100.0f && fabsf(y.GetVelocity()) < 100.0f &&
                                                     fabsf(scale.GetVelocity()) <= c_epsilon)
                              ? 1.0f
                              : 0.0f);
        return S_OK;
    case P::TrackerInertiaFromImpulse: pValue->SetScalar(HasImpulse() ? 1.0f : 0.0f); return S_OK;
    default: return TraceHR(E_INVALIDARG, 44932);
    }
    return pValue->Set(E::Vector3, rgf);
}

// ---------------------------------------------------------------------------------------------------------------------
// The application's requests

HRESULT CMilInteractionTrackerDuce::ProcessSetCallbackId(IMilServerChannel *pChannel,
                                                         const MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID *pCmd)
{
    m_notifier.SetCallbackId(pChannel, pCmd->callbackId);
    return S_OK;
}

HRESULT CMilInteractionTrackerDuce::ProcessSetCallbackMask(const MILCMD_INTERACTIONTRACKER_SETCALLBACKMASK *pCmd)
{
    m_callbackMask = pCmd->mask;
    return S_OK;
}

HRESULT CMilInteractionTrackerDuce::ProcessSetDecayRates(const MILCMD_INTERACTIONTRACKER_SETDECAYRATES *pCmd)
{
    for (UINT i = 0; i < 2; ++i)
        m_rgPositionDecay[i] = Clamp(1.0f - pCmd->rgRates[i], 0.0f, 1.0f);
    m_scaleDecay = Clamp(1.0f - pCmd->rgRates[2], 0.0f, 1.0f);
    return S_OK;
}

// The last request taken goes with the messages; one that is not is told of (19041's NotifyRequestIgnored 0x1801C9E40).
void CMilInteractionTrackerDuce::TakeRequest(int requestId, bool fTaken)
{
    if (fTaken)
        m_requestId = m_requestId > requestId ? m_requestId : requestId;
    else if (m_callbackMask & MilInteractionTrackerCallback::MaskRequestIgnored)
        Send(MilInteractionTrackerCallback::RequestIgnored, requestId, nullptr);
}

// 19041's CInteractionTracker::SetRequestedPosition (0x1801CC218).
bool CMilInteractionTrackerDuce::RequestPosition(float x, float y, UINT clamping, UINT update)
{
    if (m_state == State::Interacting)
        return false;
    m_fPositionSet = false;
    if (m_state == State::CustomAnimation && update == MilTrackerPositionUpdate::AllowScaleAnimation &&
        m_rgpAnimations[Scale])
    {
        StopAnimation(Position);
        m_fPositionSet = true;
    }
    else
    {
        TransitionToIdle();
    }
    if (clamping == MilTrackerClamping::Disabled)
    {
        m_fUnclamped = true;
    }
    else
    {
        x = Clamp(x, m_rgMinPosition[0], m_rgMaxPosition[0]);
        y = Clamp(y, m_rgMinPosition[1], m_rgMaxPosition[1]);
    }
    SetPosition(x, y);
    if (IsBound())
    {
        m_fLeads = true;
        MoveBound(x, y, true);
        Demote(false);
        m_fLeads = m_fPositionSet;
    }
    return true;
}

HRESULT CMilInteractionTrackerDuce::ProcessSetRequestedPosition(const MILCMD_INTERACTIONTRACKER_REQUESTPOSITION *pCmd)
{
    const bool fTaken = RequestPosition(pCmd->x, pCmd->y, pCmd->clamping, pCmd->update);
    if (fTaken)
        m_fForceValues = true;
    TakeRequest(pCmd->requestId, fTaken);
    return S_OK;
}

HRESULT CMilInteractionTrackerDuce::ProcessSetRequestedDeltaPosition(const MILCMD_INTERACTIONTRACKER_REQUESTPOSITION *pCmd)
{
    TakeRequest(pCmd->requestId, RequestPosition(m_rgPosition[0] + pCmd->x, m_rgPosition[1] + pCmd->y, pCmd->clamping,
                                                 MilTrackerPositionUpdate::Default));
    return S_OK;
}

// 19041's CInteractionTracker::ProcessSetRequestedScale (0x1801CAA74), SetRequestedScale (0x1801CC388). A center is of
// the content's space, which the position moves the other way.
HRESULT CMilInteractionTrackerDuce::ProcessSetRequestedScale(const MILCMD_INTERACTIONTRACKER_REQUESTSCALE *pCmd)
{
    m_rgScaleCenter[0] = -pCmd->rgCenter[0];
    m_rgScaleCenter[1] = -pCmd->rgCenter[1];
    const bool fTaken = m_state != State::Interacting;
    if (fTaken)
    {
        TransitionToIdle();
        const float scale = Clamp(pCmd->value, m_minScale, m_maxScale);
        SetScale(scale);
        if (IsBound())
        {
            m_fLeads = true;
            ScaleBound(scale, true);
            Demote(false);
        }
        m_fForceValues = true;
    }
    TakeRequest(pCmd->requestId, fTaken);
    return S_OK;
}

// 19041's CInteractionTracker::ProcessSetRequestedPositionAnimation (0x1801CA984) and ..ScaleAnimation (0x1801CAAF8),
// SetCustomAnimation (0x1801CBA70), TransitionToCustomAnimation (0x1801CCC98). The animation sets the position or the
// scale itself: it is its target. Without an animation, the one that plays ends.
HRESULT CMilInteractionTrackerDuce::RequestAnimation(CMilSlaveHandleTable *pTable,
                                                     const MILCMD_INTERACTIONTRACKER_REQUESTANIMATION *pCmd,
                                                     Target target)
{
    if (!pCmd->hAnimation)
    {
        if (m_state == State::CustomAnimation)
        {
            StopAnimation(target);
            CheckForIdle();
        }
        return S_OK;
    }
    MIL_RESOURCE_TYPE type = pTable->GetObjectType(pCmd->hAnimation);
    CMilSlaveResource *pResource = type != TYPE_NULL ? pTable->GetResource(pCmd->hAnimation, type) : nullptr;
    if (!pResource || !pResource->IsOfType(TYPE_BASEEXPRESSION))
        return TraceHR(UCEERR_MALFORMEDPACKET, 44933);
    CMilBaseExpressionDuce *pAnimation = static_cast<CMilBaseExpressionDuce *>(pResource);
    if (pAnimation->m_state == MilExpressionEvent::BindingBroken)
        return S_OK;

    if (m_state == State::Interacting)
    {
        pAnimation->Detach();
        HRESULT hr = pAnimation->QueueStateChange(MilExpressionEvent::Completed);
        if (pCmd->fNotify)
            TakeRequest(pCmd->requestId, false);
        return TraceHR(hr, 44934);
    }
    StopInertia();
    StopAnimation(target);
    pAnimation->AddRef();
    pAnimation->m_fDetached = false;
    m_rgpAnimations[target] = pAnimation;
    m_fQuietAnimation = !pCmd->fNotify;
    SetState(State::CustomAnimation);
    m_fQuietAnimation = false;
    TakeRequest(pCmd->requestId, true);
    return S_OK;
}

HRESULT CMilInteractionTrackerDuce::ProcessSetRequestedPositionAnimation(
    CMilSlaveHandleTable *pTable, const MILCMD_INTERACTIONTRACKER_REQUESTANIMATION *pCmd)
{
    return RequestAnimation(pTable, pCmd, Position);
}

HRESULT CMilInteractionTrackerDuce::ProcessSetRequestedScaleAnimation(
    CMilSlaveHandleTable *pTable, const MILCMD_INTERACTIONTRACKER_REQUESTANIMATION *pCmd)
{
    HRESULT hr = RequestAnimation(pTable, pCmd, Scale);
    m_rgScaleCenter[0] = -pCmd->rgCenter[0];
    m_rgScaleCenter[1] = -pCmd->rgCenter[1];
    return hr;
}

// 19041's CInteractionTracker::ProcessApplyPositionImpulse (0x1801C9FE4), ApplyPositionImpulse (0x1801C7C74): added to
// the velocity of the inertia, or that of a new one.
HRESULT CMilInteractionTrackerDuce::ProcessApplyPositionImpulse(const MILCMD_INTERACTIONTRACKER_POSITIONIMPULSE *pCmd)
{
    const bool fTaken = m_state != State::Interacting;
    if (fTaken)
    {
        m_fImpulse = true;
        TransitionToInertia(Impulse);
        m_fImpulse = false;
        m_rgMotions[TrackerMotion::X].m_impulse += pCmd->x;
        m_rgMotions[TrackerMotion::Y].m_impulse += pCmd->y;
    }
    TakeRequest(pCmd->requestId, fTaken);
    return S_OK;
}

// 19041's CInteractionTracker::ProcessApplyScaleImpulse (0x1801CA104), ApplyScaleImpulse (0x1801C7DF8): the position
// follows the scale only.
HRESULT CMilInteractionTrackerDuce::ProcessApplyScaleImpulse(const MILCMD_INTERACTIONTRACKER_REQUESTSCALE *pCmd)
{
    const bool fTaken = m_state != State::Interacting;
    if (fTaken)
    {
        m_fImpulse = true;
        TransitionToInertia(Impulse);
        m_fImpulse = false;
        m_rgMotions[TrackerMotion::Scale].m_impulse += pCmd->value;
        m_rgfResetVelocity[0] = m_rgfResetVelocity[1] = true;
        m_rgImpulseCenter[0] = -pCmd->rgCenter[0];
        m_rgImpulseCenter[1] = -pCmd->rgCenter[1];
    }
    TakeRequest(pCmd->requestId, fTaken);
    return S_OK;
}

// 19041's CInteractionTracker::ProcessApplyPositionShift (0x1801CA064), ApplyPositionShift (0x1801C7D28): what is past a
// place moves with it, an inertia too.
HRESULT CMilInteractionTrackerDuce::ProcessApplyPositionShift(CMilSlaveHandleTable *pTable,
                                                              const MILCMD_INTERACTIONTRACKER_APPLYPOSITIONSHIFT *pCmd,
                                                              const void *pvData, UINT cbData)
{
    UNREFERENCED_PARAMETER(pTable);
    if (pCmd->cShifts > cbData / sizeof(MilInteractionTrackerShift))
        return TraceHR(UCEERR_MALFORMEDPACKET, 44935);
    for (UINT i = 0; i < pCmd->cShifts; ++i)
    {
        MilInteractionTrackerShift shift;
        memcpy(&shift, static_cast<const BYTE *>(pvData) + i * sizeof(shift), sizeof(shift));
        if (shift.axis > 1)
            return TraceHR(UCEERR_MALFORMEDPACKET, 44936);
        if (m_rgPosition[shift.axis] < shift.from)
            continue;
        if (m_state == State::Idle)
        {
            SetPosition(m_rgPosition[0] + (shift.axis ? 0.0f : shift.shift),
                        m_rgPosition[1] + (shift.axis ? shift.shift : 0.0f));
        }
        else if (m_fMotions)
        {
            m_rgMotions[shift.axis].Shift(shift.shift);
        }
    }
    return S_OK;
}

// 19041's CInteractionTracker::ProcessSetInertiaModifierAnimations (0x1801CA62C).
HRESULT CMilInteractionTrackerDuce::ProcessSetInertiaModifiers(CMilSlaveHandleTable *pTable,
                                                               const MILCMD_INTERACTIONTRACKER_SETINERTIAMODIFIERS *pCmd,
                                                               const void *pvData, UINT cbData)
{
    if (pCmd->modifier >= ModifierCount || pCmd->cbKinds != cbData)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44937);
    CMilConditionalExpressionDuce *pCondition;
    HRESULT hr = GetConditional(pTable, pCmd->hCondition, &pCondition);
    if (FAILED(hr))
        return hr;
    Modifier &modifier = m_rgModifiers[pCmd->modifier];
    while (modifier.kinds.GetCount())
        modifier.kinds.RemoveAt(modifier.kinds.GetCount() - 1);
    for (UINT ib = 0; ib + sizeof(UINT) <= cbData; ib += sizeof(UINT))
    {
        UINT kind;
        memcpy(&kind, static_cast<const BYTE *>(pvData) + ib, sizeof(kind));
        hr = modifier.kinds.Add(kind);
        if (FAILED(hr))
            return TraceHR(hr, 44938);
    }
    Assign(&modifier.pCondition, pCondition);
    return S_OK;
}

HRESULT CMilInteractionTrackerDuce::ProcessSetInertiaCenterPoint(CMilSlaveHandleTable *pTable, UINT axis,
                                                                 const MILCMD_INTERACTIONTRACKER_SETCENTERPOINT *pCmd)
{
    CMilConditionalExpressionDuce *pCondition;
    HRESULT hr = GetConditional(pTable, pCmd->hCondition, &pCondition);
    if (SUCCEEDED(hr))
        Assign(&m_rgpCenterPoints[axis], pCondition);
    return hr;
}

// 19041's CInteractionTracker::ProcessDwmStarted (0x1801CA1D8), ProcessDwmRestartCompleted (0x1801CA190): the values
// the last DWM had, and no limits until the application has given its own again.
HRESULT CMilInteractionTrackerDuce::ProcessDwmStarted(const MILCMD_INTERACTIONTRACKER_DWMSTARTED *pCmd)
{
    if (pCmd->fRestore)
    {
        m_rgPosition[0] = m_rgShownPosition[0] = pCmd->x;
        m_rgPosition[1] = m_rgShownPosition[1] = pCmd->y;
        m_scale = m_shownScale = pCmd->scale;
        m_fValuesChanged = true;
        m_fRestarting = true;
    }
    return S_OK;
}

HRESULT CMilInteractionTrackerDuce::ProcessDwmRestartCompleted()
{
    m_fRestarting = false;
    if (m_state == State::Idle)
        AddStateChange(State::Idle);
    return S_OK;
}

// ---------------------------------------------------------------------------------------------------------------------
// The states

// 19041's CInteractionTracker::AddPendingStateChange (0x1801C7A34).
void CMilInteractionTrackerDuce::AddStateChange(State::Enum state)
{
    const UINT c = m_changes.GetCount();
    if (c && m_changes[c - 1].state == state)
        return;
    const StateChange change = {state, {m_rgPosition[0], m_rgPosition[1]}, m_scale, false};
    if (FAILED(m_changes.Add(change)))
        TraceHR(E_OUTOFMEMORY, 44939);
}

// 19041's CInteractionTracker::AddOrUpdatePendingInertiaStateChange (0x1801C788C).
void CMilInteractionTrackerDuce::AddInertiaStateChange(Source source)
{
    AddStateChange(State::Inertia);
    const UINT c = m_changes.GetCount();
    if (!c || m_changes[c - 1].state != State::Inertia)
        return;
    memcpy(m_changes[c - 1].rgPosition, m_rgPosition, sizeof(m_rgPosition));
    m_changes[c - 1].scale = m_scale;
    // CInteractionTrackerBindingManager::AddOrUpdatePendingInertiaStateChangeForBoundTrackers (0x1801CDF2C).
    if (source == Own && IsBound() && m_fLeads)
    {
        Group group;
        GetGroup(AnyAxis, &group);
        for (UINT i = 1; i < group.GetCount(); ++i)
        {
            group[i]->AddInertiaStateChange(Binding);
            group[i]->MarkFromBinding();
        }
    }
}

// 19041's CInteractionTracker::SetState (0x1801CC5DC). An inertia's message comes with its start.
void CMilInteractionTrackerDuce::SetState(State::Enum state, Source source)
{
    if (m_state != state)
    {
        m_state = state;
        if (state == State::Idle)
        {
            m_fHoldIdle = true;
            AddStateChange(state);
        }
        else if (state == State::CustomAnimation && !m_fQuietAnimation)
        {
            AddStateChange(state);
        }
    }
    if (source == Own && IsBound())
        SetBoundState(state);
}

// 19041's CInteractionTracker::HasImpulse (0x1801C9A60).
bool CMilInteractionTrackerDuce::HasImpulse() const
{
    if (m_fImpulse)
        return true;
    for (const TrackerMotion &motion : m_rgMotions)
    {
        if (m_fMotions && (motion.m_impulse != 0.0f || (motion.m_modifier == TrackerMotion::Scroll && motion.IsInMotion())))
            return true;
    }
    return false;
}

// Of a bound tracker that is to follow another one, the animation leaves the value it was to end at.
void CMilInteractionTrackerDuce::StopAnimation(Target target, bool fFinalValue)
{
    if (m_rgpAnimations[target])
    {
        float rgf[2];
        if (fFinalValue && IsBound() && m_rgpAnimations[target]->IsOfType(TYPE_KEYFRAMEANIMATION) &&
            static_cast<CMilKeyframeAnimationDuce *>(m_rgpAnimations[target])->GetFinalValue(rgf, target == Scale ? 1 : 2))
        {
            if (target == Scale)
                SetScale(rgf[0], Binding);
            else
                SetPosition(rgf[0], rgf[1], Binding);
            SynchronizeBound(target == Scale ? AxisScale : AxisX | AxisY);
        }
        m_rgpAnimations[target]->Detach();
        Assign<CMilBaseExpressionDuce>(&m_rgpAnimations[target], nullptr);
    }
    if (target == Scale)
        m_fPositionSet = false;
}

void CMilInteractionTrackerDuce::ReleaseModifierAnimations()
{
    for (CMilNaturalAnimationDuce *&pNatural : m_rgpNatural)
        Assign<CMilNaturalAnimationDuce>(&pNatural, nullptr);
}

void CMilInteractionTrackerDuce::StopInertia()
{
    m_fMotions = false;
    ReleaseModifierAnimations();
}

// 19041's CInteractionTracker::TransitionToIdle (0x1801CCE24).
void CMilInteractionTrackerDuce::TransitionToIdle()
{
    if (m_state != State::Inertia && m_state != State::CustomAnimation)
        return;
    if (m_state == State::Inertia)
        CalculateInertiaValues(&m_lastInertia);
    StopInertia();
    StopAnimation(Position);
    StopAnimation(Scale);
    SetState(State::Idle);
}

// 19041's CInteractionTracker::TransitionToInertia (0x1801CCF00): only for what moves it, an impulse or a way back to
// the limits. A new inertia begins at once; an impulse's with its first frame, which has the impulse by then. One that
// runs begins anew where it is, with its velocity.
bool CMilInteractionTrackerDuce::TransitionToInertia(InertiaReason reason)
{
    if (reason != Contact && (m_state == State::Interacting || (!IsOutOfBounds() && !HasImpulse())))
        return false;
    if (m_state == State::Inertia && m_fMotions)
    {
        for (UINT i = 0; i < TrackerMotion::AxisCount; ++i)
            m_rgfRestart[i] = m_rgfSelect[i] = true;
        return true;
    }
    StopAnimation(Position);
    StopAnimation(Scale);
    m_fMotions = true;
    m_inertiaFrame = ~0ull;
    m_rgfResetVelocity[0] = m_rgfResetVelocity[1] = false;
    for (TrackerMotion::Axis axis : c_rgAxes)
    {
        // A contact's goes on with its velocity.
        if (reason != Contact)
            m_rgMotions[axis].Reset(axis);
        m_rgfRestart[axis] = false;
        m_rgfSelect[axis] = true;
        if (reason != Impulse)
            StartMotion(axis);
    }
    SetState(State::Inertia);
    return true;
}

// 19041's CInteractionTracker::CheckForIdle (0x1801C87CC).
void CMilInteractionTrackerDuce::CheckForIdle()
{
    if (m_state == State::Inertia)
    {
        // One that began in this frame has not moved yet.
        if (m_fMotions && m_inertiaFrame == ~0ull)
            return;
        for (const TrackerMotion &motion : m_rgMotions)
        {
            if (motion.IsInMotion())
                return;
        }
    }
    else if (m_state != State::CustomAnimation || m_rgpAnimations[Position] || m_rgpAnimations[Scale])
    {
        return;
    }
    if (IsOutOfBounds())
        TransitionToInertia(OutOfBounds);
    else
        TransitionToIdle();
}

// ---------------------------------------------------------------------------------------------------------------------
// Inertia

TrackerMotion::ScaleContext CMilInteractionTrackerDuce::GetScaleContext(TrackerMotion::Axis axis) const
{
    const TrackerMotion &motion = m_rgMotions[TrackerMotion::Scale];
    TrackerMotion::ScaleContext context = {m_scale, motion.GetVelocity(), motion.GetBoundedRestingValue(),
                                           axis == TrackerMotion::Scale ? 0.0f : m_rgInertiaCenter[axis]};
    return context;
}

float CMilInteractionTrackerDuce::GetLimit(TrackerMotion::Axis axis, bool fMax) const
{
    if (axis == TrackerMotion::Scale)
        return fMax ? m_maxScale : m_minScale;
    return (fMax ? m_rgMaxPosition : m_rgMinPosition)[axis];
}

void CMilInteractionTrackerDuce::SetRange(TrackerMotion::Axis axis)
{
    m_rgMotions[axis].SetRange(GetLimit(axis, false), GetLimit(axis, true));
}

// 19041's CScrollAnimation::StartInertia (0x180203D34), CInteractionTrackerPositionAnimation::StartInertiaWorker
// (0x180205830), CInteractionTrackerScaleAnimation::StartInertiaWorker (0x180205E30).
void CMilInteractionTrackerDuce::StartMotion(TrackerMotion::Axis axis)
{
    TrackerMotion &motion = m_rgMotions[axis];
    const bool fScale = axis == TrackerMotion::Scale;
    float velocity = motion.GetVelocity();
    if (!fScale && m_rgfResetVelocity[axis])
    {
        velocity = 0.0f;
        m_rgfResetVelocity[axis] = false;
    }
    SetRange(axis);
    m_rgqpcStart[axis] = m_pComposition->GetFrameTime();
    AddInertiaStateChange();
    motion.Start(GetValue(axis), velocity, fScale ? m_scaleDecay : m_rgPositionDecay[axis], GetScaleContext(axis));
}

// 19041's CInteractionTracker::SelectInertiaModifierForAxis (0x1801CAD60): the axis's modifier whose condition holds,
// else the position's. BUG FIX: 19041 reads the kind before the first one for a default value; ours takes none.
HRESULT CMilInteractionTrackerDuce::SelectModifier(TrackerMotion::Axis axis, CMilExpressionValueStack *pStack,
                                                   UINT64 frame)
{
    TrackerMotion &motion = m_rgMotions[axis];
    motion.ClearModifier();
    Assign<CMilNaturalAnimationDuce>(&m_rgpNatural[axis], nullptr);
    UINT index = axis == TrackerMotion::Scale ? ModifierScale : axis;
    for (;;)
    {
        CMilConditionalExpressionDuce *pCondition = m_rgModifiers[index].pCondition;
        if (pCondition)
        {
            HRESULT hr = pCondition->Select(pStack, frame);
            if (FAILED(hr))
                return hr;
            if (pCondition->m_selected < m_rgModifiers[index].kinds.GetCount())
                break;
        }
        if (axis == TrackerMotion::Scale || index == ModifierPosition2D)
            return S_OK;
        index = ModifierPosition2D;
    }
    CMilConditionalExpressionDuce *pCondition = m_rgModifiers[index].pCondition;
    const UINT kind = index == ModifierPosition2D ? MilInertiaModifierKind::NaturalMotion
                                                  : m_rgModifiers[index].kinds[pCondition->m_selected];
    if (kind == MilInertiaModifierKind::RestingValue)
    {
        float value;
        HRESULT hr = pCondition->GetValue(pStack, frame, &value);
        if (SUCCEEDED(hr))
            motion.SetSpring(value);
        return hr;
    }
    if (kind == MilInertiaModifierKind::Motion)
    {
        motion.SetAcceleration();
        return S_OK;
    }
    CMilBaseExpressionDuce *pValue = pCondition->m_values[pCondition->m_selected];
    if (kind != MilInertiaModifierKind::NaturalMotion || !pValue->IsOfType(TYPE_NATURALANIMATION))
        return TraceHR(E_FAIL, 44940);
    CMilNaturalAnimationDuce *pNatural = static_cast<CMilNaturalAnimationDuce *>(pValue);
    HRESULT hr = pNatural->StartForce(index == ModifierPosition2D ? axis : 0, GetValue(axis), motion.GetVelocity());
    if (FAILED(hr))
        return TraceHR(hr, 44941);
    motion.SetExternal();
    Assign(&m_rgpNatural[axis], pNatural);
    return S_OK;
}

// 19041's CInteractionTracker::UpdateCenterPointForState (0x1801CD180), CalculateCenterPointForAxis (0x1801C7F64).
void CMilInteractionTrackerDuce::UpdateCenterPoint(CMilExpressionValueStack *pStack, UINT64 frame)
{
    for (UINT i = 0; i < 2; ++i)
    {
        bool fValue = false;
        float value;
        if (m_rgpCenterPoints[i] && SUCCEEDED(m_rgpCenterPoints[i]->Evaluate(pStack, frame, &fValue, &value)) && fValue)
            m_rgInertiaCenter[i] = -value;
        else if (m_rgMotions[TrackerMotion::Scale].m_fImpulse)
            m_rgInertiaCenter[i] = m_rgImpulseCenter[i];
    }
}

// 19041's CScrollAnimation::CalculateInertiaValue (0x18020347C), CInteractionTrackerPositionAnimation's
// CalculateInertiaValueWorker (0x180205430), CInteractionTrackerScaleAnimation's (0x180205B70).
void CMilInteractionTrackerDuce::CalculateInertia(CMilExpressionValueStack *pStack, UINT64 frame)
{
    if (m_state != State::Inertia || !m_fMotions || m_inertiaFrame == frame)
        return;
    m_inertiaFrame = frame;
    for (TrackerMotion::Axis axis : c_rgAxes)
    {
        TrackerMotion &motion = m_rgMotions[axis];
        const bool fScale = axis == TrackerMotion::Scale;
        if (!motion.m_fStarted || m_rgfRestart[axis])
            StartMotion(axis);
        m_rgfRestart[axis] = false;
        if (m_rgfSelect[axis])
        {
            m_rgfSelect[axis] = false;
            TraceHR(SelectModifier(axis, pStack, frame), 44942);
        }
        const INT64 ticks = static_cast<INT64>(m_pComposition->GetFrameTime() - m_rgqpcStart[axis]);
        const float time = static_cast<float>(static_cast<double>(ticks) / m_pComposition->m_qpcFrequency.QuadPart);
        float acceleration = 0.0f;
        if (motion.m_modifier == TrackerMotion::Acceleration)
        {
            TraceHR(m_rgModifiers[fScale ? ModifierScale : axis].pCondition->GetValue(pStack, frame, &acceleration), 44943);
        }
        else if (motion.m_modifier == TrackerMotion::External)
        {
            // The position's natural animation is a vector2.
            CMilNaturalAnimationDuce *pNatural = m_rgpNatural[axis];
            float rgfValue[3], rgfVelocity[3];
            const bool fInMotion = pNatural->UpdateForce(rgfValue, rgfVelocity);
            const UINT i = pNatural->m_outputType == E::Vector2 ? axis : 0;
            motion.SetExternalState(rgfValue[i], rgfVelocity[i], pNatural->m_rgFinalValue[i], fInMotion);
        }
        SetRange(axis);
        const float value = motion.Advance(time, acceleration, GetScaleContext(axis));
        if (!fScale)
        {
            SetPosition(axis == TrackerMotion::X ? value : m_rgPosition[0],
                        axis == TrackerMotion::Y ? value : m_rgPosition[1]);
        }
        else if (value != m_scale)
        {
            UpdateCenterPoint(pStack, frame);
            SetScale(value);
        }
    }
}

void CMilInteractionTrackerDuce::UpdateAll(CComposition *pComposition)
{
    CMilExpressionManager *pManager = pComposition->GetExpressionManager();
    for (CMilInteractionTrackerDuce *p = pComposition->m_pTrackers; p; p = p->m_pNext)
        p->CalculateInertia(pManager->GetStack(), pManager->GetFrame());
    for (CMilInteractionTrackerDuce *p = pComposition->m_pTrackers; p; p = p->m_pNext)
        p->EndAnimations();
    for (CMilInteractionTrackerDuce *p = pComposition->m_pTrackers; p; p = p->m_pNext)
        p->UpdateBoundInertiaValues();
    for (CMilInteractionTrackerDuce *p = pComposition->m_pTrackers; p; p = p->m_pNext)
        p->CompleteFrame();
    for (CMilInteractionTrackerDuce *p = pComposition->m_pTrackers; p; p = p->m_pNext)
    {
        if (p->TakeChange())
            pManager->SetChanged();
    }
}

// Whether what the expressions read of it changed since the last frame (the rest changes by a command, an expression or
// while it is counted).
bool CMilInteractionTrackerDuce::TakeChange()
{
    const Settled now = {m_state, {m_rgPosition[0], m_rgPosition[1]}, {m_rgShownPosition[0], m_rgShownPosition[1]},
                         m_scale, m_shownScale};
    if (memcmp(&now, &m_settled, sizeof(now)) == 0)
        return false;
    m_settled = now;
    return true;
}

// 19041's CInteractionTracker::OnChanged (0x1801C9ED0), which an animation that ends calls.
void CMilInteractionTrackerDuce::EndAnimations()
{
    bool fEnded = false;
    for (UINT i = 0; i < TargetCount; ++i)
    {
        const UINT state = m_rgpAnimations[i] ? m_rgpAnimations[i]->m_state : 0;
        if (state == MilExpressionEvent::Completed || state == MilExpressionEvent::Stopped ||
            state == MilExpressionEvent::BindingBroken)
        {
            StopAnimation(static_cast<Target>(i));
            fEnded = true;
        }
    }
    if (fEnded && m_state == State::CustomAnimation)
        CheckForIdle();
}

// 19041's CInteractionTracker::NotifyExpressionProcessingComplete (0x1801C9D98). One that follows another ends with it,
// and has its limits only after a request past them.
void CMilInteractionTrackerDuce::CompleteFrame()
{
    if (!IsFollower())
        CheckForIdle();
    // The limits. In 19041 the expressions were computed by now and are not told, so that the screen keeps a position
    // past the limits (a request without clamping, or a scale that moved it) until the next change.
    const float rgShown[2] = {m_rgShownPosition[0], m_rgShownPosition[1]}, shownScale = m_shownScale;
    if (!IsFollower() || m_fUnclamped)
    {
        ClampPosition(true, true);
        ClampScale();
    }
    m_rgShownPosition[0] = rgShown[0];
    m_rgShownPosition[1] = rgShown[1];
    m_shownScale = shownScale;
    m_fUnclamped = false;
    SendCallbacks();
    // The next frame: for what moves, and for the idle state's message.
    SetCounted(m_state == State::Inertia || m_changes.GetCount() > 0);
}

// ---------------------------------------------------------------------------------------------------------------------
// The user's input (19041's InteractionSourceManager and CManipulation; platform/InteractionInput.h). The position moves
// against the content: what a finger moves to the right gets a smaller x.

void CMilInteractionTrackerDuce::ReleaseSources()
{
    m_pContact = nullptr;
    while (const UINT c = m_sources.GetCount())
    {
        const InputSource source = m_sources[c - 1];
        m_sources.RemoveAt(c - 1);
        source.pInteraction->RemoveTracker();
        source.pInteraction->Release();
        source.pSource->Release();
    }
}

// 19041's InteractionSourceManager::ProcessSetManipulations (0x180213850).
HRESULT CMilInteractionTrackerDuce::ProcessSetSources(CMilSlaveHandleTable *pTable,
                                                      const MILCMD_INTERACTIONTRACKER_SETSOURCES *pCmd, const void *pvData,
                                                      UINT cbData)
{
    if (pCmd->cSources > cbData / sizeof(MilInteractionTrackerSource))
        return TraceHR(UCEERR_MALFORMEDPACKET, 45058);
    DynArray<InputSource, 0> sources;
    for (UINT i = 0; i < pCmd->cSources; ++i)
    {
        MilInteractionTrackerSource handles;
        memcpy(&handles, static_cast<const BYTE *>(pvData) + i * sizeof(handles), sizeof(handles));
        const InputSource source = {
            static_cast<CMilInteractionSourceDuce *>(pTable->GetResource(handles.hSource, TYPE_INTERACTIONSOURCE)),
            static_cast<CMilInteractionDuce *>(pTable->GetResource(handles.hInteraction, TYPE_INTERACTION))};
        if (!source.pSource || !source.pInteraction)
            return TraceHR(UCEERR_MALFORMEDPACKET, 45059);
        HRESULT hr = sources.Add(source);
        if (FAILED(hr))
            return TraceHR(hr, 45060);
    }
    // The new ones first: a source that stays keeps its contact.
    for (UINT i = 0; i < sources.GetCount(); ++i)
    {
        sources[i].pSource->AddRef();
        sources[i].pInteraction->AddRef();
        sources[i].pInteraction->AddTracker();
    }
    CMilInteractionSourceDuce *pContact = m_pContact;
    ReleaseSources();
    HRESULT hr = S_OK;
    for (UINT i = 0; i < sources.GetCount(); ++i)
    {
        if (SUCCEEDED(hr))
            hr = m_sources.Add(sources[i]);
        if (FAILED(hr))
        {
            sources[i].pInteraction->RemoveTracker();
            sources[i].pInteraction->Release();
            sources[i].pSource->Release();
        }
        else if (sources[i].pSource == pContact)
        {
            m_pContact = pContact;
        }
    }
    return hr == S_OK ? S_OK : TraceHR(hr, 45061);
}

// 19041's InteractionSourceManager::UpdateActiveManipulations (0x180213D70).
bool CMilInteractionTrackerDuce::TakeAllInput(CComposition *pComposition)
{
    if (!pComposition->m_pTrackers)
        return false;
    bool fTaken = false;
    CMilExpressionManager *pManager = pComposition->GetExpressionManager();
    for (CMilInteractionTrackerDuce *p = pComposition->m_pTrackers; p; p = p->m_pNext)
    {
        p->m_fContactStays = false;
        for (UINT i = 0; i < p->m_sources.GetCount(); ++i)
            p->m_sources[i].pSource->ClearMotion();
    }
    for (CMilInteractionDuce *p = CMilInteractionDuce::GetFirst(); p; p = p->GetNext())
    {
        InteractionInput::Motion motion;
        if (p->GetComposition() != pComposition || !p->IsTracked() || !p->GetInput()->Take(&motion))
            continue;
        fTaken = true;
        if (motion.fWheel)
            ShareWheel(p, motion, pManager->GetStack(), pManager->GetFrame());
        if (motion.fContact || motion.fEnded)
            ShareContact(p, motion, pManager->GetStack(), pManager->GetFrame());
        if (!motion.fContact)
            p->ClearContactOf();
    }
    // The contact went up, or its source went.
    for (CMilInteractionTrackerDuce *p = pComposition->m_pTrackers; p; p = p->m_pNext)
    {
        if (p->m_state != State::Interacting || p->m_fContactStays || p->IsFollower())
            continue;
        p->m_pContact = nullptr;
        p->TransitionToInertia(Contact);
        fTaken = true;
    }
    return fTaken;
}

bool CMilInteractionTrackerDuce::FindLevel(CMilInteractionDuce *pInteraction, const float *pCenter, Level *pLevel)
{
    for (CMilInteractionTrackerDuce *p = pInteraction->GetComposition()->m_pTrackers; p; p = p->m_pNext)
    {
        for (UINT i = 0; i < p->m_sources.GetCount(); ++i)
        {
            if (p->m_sources[i].pInteraction != pInteraction)
                continue;
            const InteractionInput::Transform none = {{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}};
            *pLevel = {pInteraction, p->m_sources[i].pSource, p, none};
            const POINT pt = {static_cast<LONG>(pCenter[0]), static_cast<LONG>(pCenter[1])};
            DragRegions::GetInteractionTransform(pInteraction->GetId(), pt, &pLevel->transform);
            return true;
        }
    }
    return false;
}

namespace
{
void ToVisual(const InteractionInput::Transform &t, const float *pVector, float w, float *pOut)
{
    const double x = pVector[0], y = pVector[1];
    pOut[0] = static_cast<float>(t.x[0] * x + t.x[1] * y + t.x[2] * w);
    pOut[1] = static_cast<float>(t.y[0] * x + t.y[1] * y + t.y[2] * w);
}

void VectorToScreen(const InteractionInput::Transform &t, float *pVector)
{
    const double det = t.x[0] * t.y[1] - t.x[1] * t.y[0];
    if (det == 0.0)
        return;
    const double x = pVector[0], y = pVector[1];
    pVector[0] = static_cast<float>((t.y[1] * x - t.x[1] * y) / det);
    pVector[1] = static_cast<float>((t.x[0] * y - t.y[0] * x) / det);
}
}

// The wheel moves the innermost tracker that is not at its limit; one that is hands it to the next, unless its source
// says never (measured: wucinput's nest.wheel.*).
void CMilInteractionTrackerDuce::ShareWheel(CMilInteractionDuce *pInteraction, const InteractionInput::Motion &motion,
                                            CMilExpressionValueStack *pStack, UINT64 frame)
{
    UINT c = 0;
    for (CMilInteractionDuce *p = pInteraction; p && c < c_maxLevels;
         p = p->GetOuter(MilInteractionInput::MouseWheel), ++c)
    {
        Level level;
        if (!FindLevel(p, motion.rgWheelCenter, &level))
            continue;
        CMilInteractionTrackerDuce *pTracker = level.pTracker;
        if (pTracker->m_state == State::Interacting)
            return;
        float rgDelta[2], rgCenter[2];
        ToVisual(level.transform, motion.rgWheelTranslation, 0.0f, rgDelta);
        ToVisual(level.transform, motion.rgWheelCenter, 1.0f, rgCenter);
        bool fMoves = motion.wheelScale != 1.0f, fChains = false;
        const TrackerMotion::Axis rgAxes[] = {TrackerMotion::X, TrackerMotion::Y};
        for (TrackerMotion::Axis axis : rgAxes)
        {
            rgDelta[axis] = -rgDelta[axis];
            rgCenter[axis] = -rgCenter[axis];
            if (fabsf(rgDelta[axis]) < c_epsilon)
                continue;
            const float value = pTracker->m_rgPosition[axis];
            if (!(p->GetInputFlags(MilInteractionInput::MouseWheel) &
                  (axis == TrackerMotion::X ? MilInteractionInput::PositionX : MilInteractionInput::PositionY)))
                rgDelta[axis] = 0.0f;
            else if (rgDelta[axis] > 0.0f ? value < pTracker->m_rgMaxPosition[axis]
                                          : value > pTracker->m_rgMinPosition[axis])
                fMoves = true;
            fChains = fChains || level.pSource->m_rgChaining[axis] != c_chainingNever;
        }
        if (fMoves)
        {
            pTracker->ScrollBy(rgDelta, motion.wheelScale, rgCenter, pStack, frame);
            return;
        }
        if (!fChains)
            return;
    }
}

// A contact is a tracker's once it moves something, or goes up without that (a tap); one that comes down while the
// tracker moves stops it at once. When it was given to nested visuals, the innermost tracker moves until its limit, and
// what is left moves the next; on the way back the outer one goes back first (19041's CChainingHelper and
// CMotion::StartInContact configure the interactions for that; measured: wucinput's nest.both.*). An axis on rails
// chains only when the contact moves along it.
void CMilInteractionTrackerDuce::ShareContact(CMilInteractionDuce *pInteraction, const InteractionInput::Motion &motion,
                                              CMilExpressionValueStack *pStack, UINT64 frame)
{
    Level rgLevels[c_maxLevels];
    UINT c = 0;
    bool fFinds = true;
    for (CMilInteractionDuce *p = pInteraction; p && fFinds; p = p->GetOuter(motion.input))
    {
        if (pInteraction->IsContactOf(p) && FindLevel(p, motion.rgCenter, &rgLevels[c]))
            fFinds = ++c < c_maxLevels;
    }
    // The ones it moves.
    UINT cMoves = 0;
    for (UINT i = 0; i < c; ++i)
    {
        CMilInteractionTrackerDuce *p = rgLevels[i].pTracker;
        if (p->m_state != State::Interacting && !p->m_pContact &&
            ((motion.fEnded && !motion.fRefused) || motion.fManipulating || p->m_state == State::Inertia))
        {
            p->TransitionToContact(rgLevels[i].pSource);
            rgLevels[i].pSource->m_rgfMovesLast[0] = rgLevels[i].pSource->m_rgfMovesLast[1] =
                rgLevels[i].pSource->m_rgfMovesLast[2] = !cMoves;
        }
        if (p->m_pContact != rgLevels[i].pSource)
            continue;
        p->m_fContactStays = motion.fContact;
        rgLevels[cMoves++] = rgLevels[i];
    }

    float rgRest[3] = {motion.rgTranslation[0], motion.rgTranslation[1], motion.scale};    // the scale last
    const bool rgfMoves[3] = {rgRest[0] != 0.0f, rgRest[1] != 0.0f, rgRest[2] != 1.0f};
    UINT rgLast[3] = {cMoves, cMoves, cMoves};      // the level that moved last by the axis

    // Outwards from the innermost; before that, the outer ones back where they were.
    for (UINT step = 0; step + 1 < 2 * cMoves; ++step)
    {
        const bool fBack = step + 1 < cMoves;
        const UINT i = fBack ? cMoves - 1 - step : step + 1 - cMoves;
        const Level &level = rgLevels[i];
        CMilInteractionSourceDuce *pSource = level.pSource;
        const UINT flags = level.pInteraction->GetInputFlags(motion.input);
        const bool fX = (flags & MilInteractionInput::PositionX) != 0, fY = (flags & MilInteractionInput::PositionY) != 0;
        const bool fOuter = level.pInteraction->GetOuter(motion.input) != nullptr;
        const bool rgfSupports[3] = {fX, fY, (flags & MilInteractionInput::Scale) != 0};

        // Its share, of the rest in its visual's space.
        float rgShare[3], rgKeeps[3] = {0.0f, 0.0f, 1.0f};
        ToVisual(level.transform, rgRest, 0.0f, rgShare);
        rgShare[2] = rgRest[2];
        bool rgfStop[3];
        for (UINT axis = 0; axis < 3; ++axis)
        {
            const float none = axis == 2 ? 1.0f : 0.0f;
            const bool fAlong = axis == 2 || motion.rail == axis + 1;
            float share = rgShare[axis];
            if (fBack)
            {
                // The tracker's movement is against the contact's, but for the scale.
                const float chained = pSource->m_rgChained[axis];
                if (axis == 2)
                    share = chained > 1.0f   ? Clamp(share, 1.0f / chained, 1.0f)
                            : chained < 1.0f ? Clamp(share, 1.0f, 1.0f / chained)
                                             : 1.0f;
                else
                    share = Clamp(share, Min(chained, 0.0f), Max(chained, 0.0f));
            }
            // One that moves along one axis only leaves a movement that is not on its rail to the ones around it.
            else if (!rgfSupports[axis] || (axis != 2 && fX != fY && i + 1 < cMoves && !fAlong))
                share = none;
            rgKeeps[axis] = axis == 2 ? rgShare[axis] / share : rgShare[axis] - share;
            rgShare[axis] = share;
            rgfStop[axis] = !fBack && fOuter && pSource->m_rgChaining[axis] != c_chainingNever &&
                            (fAlong || !level.pInteraction->HasRails(axis));
        }
        InteractionInput::Motion own = motion;
        memcpy(own.rgTranslation, rgShare, sizeof(own.rgTranslation));
        own.scale = rgShare[2];
        ToVisual(level.transform, motion.rgCenter, 1.0f, own.rgCenter);
        ToVisual(level.transform, motion.rgVelocity, 0.0f, own.rgVelocity);
        pSource->SetMotion(own);
        float rgLeft[3];
        level.pTracker->MoveByContact(pStack, frame, rgfStop, rgLeft);
        for (UINT axis = 0; axis < 3; ++axis)
        {
            const bool fScale = axis == 2;
            const float moved = fScale ? rgShare[axis] / rgLeft[axis] : rgShare[axis] - rgLeft[axis];
            if (fScale ? moved != 1.0f : moved != 0.0f)
                rgLast[axis] = i;
            if (rgLeft[axis] != (fScale ? 1.0f : 0.0f) && i + 1 == cMoves)
                rgLast[axis] = cMoves;                      // it stopped at a limit
            if (i && fScale)
                pSource->m_rgChained[axis] *= moved;
            else if (i)
                pSource->m_rgChained[axis] -= moved;
            rgRest[axis] = fScale ? rgKeeps[axis] * rgLeft[axis] : rgKeeps[axis] + rgLeft[axis];
        }
        VectorToScreen(level.transform, rgRest);
    }

    // The velocity on an axis is the last one's that moved.
    for (UINT i = 0; i < cMoves; ++i)
    {
        CMilInteractionSourceDuce *pSource = rgLevels[i].pSource;
        for (TrackerMotion::Axis axis : c_rgAxes)
        {
            if (rgfMoves[axis])
                pSource->m_rgfMovesLast[axis] = rgLast[axis] == i;
            const float velocity =
                axis == TrackerMotion::Scale ? pSource->m_motion.scaleVelocity : -pSource->m_motion.rgVelocity[axis];
            rgLevels[i].pTracker->m_rgMotions[axis].SetContact(pSource->m_rgfMovesLast[axis] ? 1000.0f * velocity : 0.0f);
        }
    }
}

// 19041's CInteractionTracker::TransitionToInContact (0x1801CCEB0).
void CMilInteractionTrackerDuce::TransitionToContact(CMilInteractionSourceDuce *pSource)
{
    m_pContact = pSource;
    pSource->Begin();
    StopInertia();
    StopAnimation(Position);
    StopAnimation(Scale);
    m_requestId = 0;
    m_fMotions = true;
    for (TrackerMotion::Axis axis : c_rgAxes)
    {
        m_rgMotions[axis].Reset(axis);
        m_rgMotions[axis].SetInertiaEnabled(m_pContact->m_rgfInertia[axis]);
    }
    m_rgfResetVelocity[0] = m_rgfResetVelocity[1] = false;
    AddStateChange(State::Interacting);
    SetState(State::Interacting);
}

// 19041's CScrollAnimation::CalculateInContactDelta (0x18020324C), CInteractionTrackerPositionAnimation's and
// ..ScaleAnimation's CalculateInContactValueWorker: past a limit the content resists, or stops there and leaves the rest
// of the contact's movement (pRest: x, y and the scale).
void CMilInteractionTrackerDuce::MoveByContact(CMilExpressionValueStack *pStack, UINT64 frame, const bool *prgfStop,
                                               float *pRest)
{
    const float c_follow = 0.25f;                   // 1 - the resistance, 75 in a hundred
    const InteractionInput::Motion &motion = m_pContact->m_motion;
    float rgDelta[3] = {-motion.rgTranslation[0], -motion.rgTranslation[1], motion.scale};
    for (TrackerMotion::Axis axis : c_rgAxes)
    {
        const bool fScale = axis == TrackerMotion::Scale;
        pRest[axis] = fScale ? 1.0f : 0.0f;
        bool fValue = false;
        float value = 0.0f;
        CMilConditionalExpressionDuce *pModifier = m_pContact->m_rgpDelta[axis];
        if (pModifier)
            TraceHR(pModifier->Evaluate(pStack, frame, &fValue, &value), 45062);
        if (fValue)
        {
            rgDelta[axis] = fScale ? value : -value;
            continue;
        }
        const float current = GetValue(axis), none = fScale ? 1.0f : 0.0f;
        if (prgfStop[axis] && current >= GetLimit(axis, false) && current <= GetLimit(axis, true))
        {
            const float wanted = rgDelta[axis];
            const float target = fScale ? current * wanted : current + wanted;
            const float stop = Clamp(target, GetLimit(axis, false), GetLimit(axis, true));
            if (stop != target)
            {
                rgDelta[axis] = fScale ? stop / current : stop - current;
                pRest[axis] = fScale ? wanted / rgDelta[axis] : rgDelta[axis] - wanted;
            }
            continue;
        }
        if ((current < GetLimit(axis, false) && rgDelta[axis] <= none) ||
            (current > GetLimit(axis, true) && rgDelta[axis] >= none))
        {
            rgDelta[axis] = none + (rgDelta[axis] - none) * c_follow;
        }
    }

    // CInteractionTracker::UpdateCenterPointForState (0x1801CD180): the scale is about the fingers, or the application's
    // point.
    float ratio = 1.0f;
    if (rgDelta[TrackerMotion::Scale] != 1.0f)
    {
        for (UINT i = 0; i < 2; ++i)
        {
            bool fValue = false;
            float value = 0.0f;
            CMilConditionalExpressionDuce *pCenter = m_pContact->m_rgpCenter[i];
            if (pCenter)
                TraceHR(pCenter->Evaluate(pStack, frame, &fValue, &value), 45063);
            m_rgInertiaCenter[i] = -(fValue ? value : motion.rgCenter[i]);
        }
        const float scale = m_scale;
        SetScale(scale * rgDelta[TrackerMotion::Scale]);
        ratio = m_scale / scale;
    }
    SetPosition((m_rgPosition[0] - m_rgInertiaCenter[0]) * ratio + m_rgInertiaCenter[0] + rgDelta[0],
                (m_rgPosition[1] - m_rgInertiaCenter[1]) * ratio + m_rgInertiaCenter[1] + rgDelta[1]);
}

// 19041's CInteractionTracker::ProcessMousewheelManipulation (0x1801CA260), ScrollToPosition (0x1801CAC48),
// AnimateToScale (0x1801C7B3C): an animation to the place, from the one it was on its way to. BUG FIX: 19041's shortens
// the animation at a limit as if an axis the wheel does not move went to 0; ours leaves that axis out.
void CMilInteractionTrackerDuce::ScrollBy(const float *pDelta, float scale, const float *pCenter,
                                          CMilExpressionValueStack *pStack, UINT64 frame)
{
    const float c_duration = 0.25f, c_least = 0.001f;
    // Where the one that runs is now.
    CalculateInertia(pStack, frame);
    const bool fPosition = fabsf(pDelta[0]) >= c_epsilon || fabsf(pDelta[1]) >= c_epsilon;
    float rgEnd[3], squared = 0.0f, squaredWanted = 0.0f;
    bool fMoves = false;
    for (TrackerMotion::Axis axis : c_rgAxes)
    {
        const bool fScale = axis == TrackerMotion::Scale;
        const TrackerMotion &motion = m_rgMotions[axis];
        const float current = GetValue(axis);
        rgEnd[axis] = m_state == State::Inertia && motion.m_modifier == TrackerMotion::Scroll && motion.IsInMotion()
                          ? motion.GetModifiedRestingValue()
                          : current;
        if (fScale == fPosition || (fScale ? fabsf(scale - 1.0f) : fabsf(pDelta[axis])) < c_epsilon)
            continue;
        const float wanted = fScale ? Max(c_least, rgEnd[axis] * scale) : rgEnd[axis] + pDelta[axis];
        rgEnd[axis] = Clamp(wanted, GetLimit(axis, false), GetLimit(axis, true));
        fMoves = fMoves || rgEnd[axis] != current;
        squared += (rgEnd[axis] - current) * (rgEnd[axis] - current);
        squaredWanted += (wanted - current) * (wanted - current);
    }
    if (!fMoves)
        return;
    const float duration = Max(c_least, squaredWanted > 0.0f ? c_duration * sqrtf(squared / squaredWanted) : c_duration);

    m_requestId = 0;
    m_fImpulse = true;
    StopInertia();
    TransitionToInertia(Impulse);
    m_fImpulse = false;
    if (!fPosition)
        memcpy(m_rgInertiaCenter, pCenter, sizeof(m_rgInertiaCenter));
    for (TrackerMotion::Axis axis : c_rgAxes)
    {
        const bool fScale = axis == TrackerMotion::Scale;
        StartMotion(axis);
        m_rgfSelect[axis] = false;
        if (fScale == fPosition)
            continue;
        m_rgMotions[axis].SetScroll(rgEnd[axis], duration);
        if (fScale || fabsf(pDelta[axis]) >= c_epsilon)
            TraceHR(SelectScrollEnd(axis, pStack, frame), 45064);
    }
}

// 19041's CInteractionTracker::EnsureInertiaModifierProcessed (0x180204720, 0x180204C70): the application's resting value
// is where the wheel ends too; its other modifiers do not matter to it.
HRESULT CMilInteractionTrackerDuce::SelectScrollEnd(TrackerMotion::Axis axis, CMilExpressionValueStack *pStack,
                                                    UINT64 frame)
{
    const Modifier &modifier = m_rgModifiers[axis == TrackerMotion::Scale ? ModifierScale : axis];
    if (!modifier.pCondition)
        return S_OK;
    HRESULT hr = modifier.pCondition->Select(pStack, frame);
    if (FAILED(hr) || modifier.pCondition->m_selected >= modifier.kinds.GetCount() ||
        modifier.kinds[modifier.pCondition->m_selected] != MilInertiaModifierKind::RestingValue)
        return hr;
    float value;
    hr = modifier.pCondition->GetValue(pStack, frame, &value);
    if (SUCCEEDED(hr))
        m_rgMotions[axis].SetScrollEnd(value);
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// Bindings (19041's CInteractionTrackerBindingManager). Of the trackers bound to each other, directly or through others,
// one leads while it moves: the others take its state, and on the axes that bind them its values.

// GetConnectedTrackersForAxis (0x1801CF3A8): this tracker, then the ones it is bound to on all of the axes, or on any.
// Returns the one that leads; a tracker alone does.
CMilInteractionTrackerDuce *CMilInteractionTrackerDuce::GetGroup(UINT axes, Group *pGroup)
{
    CMilInteractionTrackerDuce *pLeader = m_fLeads || !IsBound() ? this : nullptr;
    TraceHR(pGroup->Add(this), 45029);
    for (UINT i = 0; i < pGroup->GetCount(); ++i)
    {
        CMilInteractionTrackerDuce *p = (*pGroup)[i];
        for (UINT j = 0; j < p->m_bound.GetCount(); ++j)
        {
            const BoundTracker &bound = p->m_bound[j];
            if ((axes != AnyAxis && (bound.axes & axes) != axes) || pGroup->Find(bound.p) < pGroup->GetCount())
                continue;
            TraceHR(pGroup->Add(bound.p), 45030);
            if (bound.p->m_fLeads)
                pLeader = bound.p;
        }
    }
    return pLeader;
}

// UpdateBoundTrackerPosition (0x1801D01A8), UpdateBoundTrackerScale (0x1801D039C).
void CMilInteractionTrackerDuce::MoveBound(float x, float y, bool fForceValues)
{
    if (!IsBound() || !m_fLeads)
        return;
    for (UINT axis = 0; axis < 2; ++axis)
    {
        Group group;
        GetGroup(axis ? AxisY : AxisX, &group);
        for (UINT i = 1; i < group.GetCount(); ++i)
        {
            CMilInteractionTrackerDuce *p = group[i];
            p->Demote(false);
            p->SetPosition(axis ? p->m_rgPosition[0] : x, axis ? y : p->m_rgPosition[1], Binding);
            p->m_fForceValues = fForceValues;
        }
    }
}

void CMilInteractionTrackerDuce::ScaleBound(float scale, bool fForceValues)
{
    if (!IsBound() || !m_fLeads)
        return;
    Group group;
    GetGroup(AxisScale, &group);
    for (UINT i = 1; i < group.GetCount(); ++i)
    {
        group[i]->Demote(false);
        group[i]->SetScale(scale, Binding);
        group[i]->m_fForceValues = fForceValues;
    }
}

// UpdateBoundTrackerState (0x1801D04BC): a tracker that changes its state leads, until it is idle.
void CMilInteractionTrackerDuce::SetBoundState(State::Enum state)
{
    m_fLeads = true;
    Group group;
    GetGroup(AnyAxis, &group);
    for (UINT i = 1; i < group.GetCount(); ++i)
    {
        group[i]->Demote(state == State::CustomAnimation);
        group[i]->SetState(state, Binding);
        group[i]->MarkFromBinding();
    }
    if (state == State::Idle)
        Demote(false);
}

void CMilInteractionTrackerDuce::MarkFromBinding()
{
    if (m_changes.GetCount())
        m_changes[m_changes.GetCount() - 1].fFromBinding = true;
}

// 19041's CInteractionTracker::DemoteToBoundTracker (0x1801C8D04): it leads no more, and what moved it stops.
void CMilInteractionTrackerDuce::Demote(bool fFinalValue)
{
    if (!m_fLeads)
        return;
    m_fLeads = false;
    StopInertia();
    StopAnimation(Position, fFinalValue);
    if (!m_fPositionSet)
        StopAnimation(Scale, fFinalValue);
}

// A state from the one that leads; from a user's contact to idle through an inertia (BringBoundTrackersStateInSync,
// TransitionDisconnectedTrackersToIdle).
void CMilInteractionTrackerDuce::Follow(State::Enum state, bool fFromBinding)
{
    if (state == State::Idle && m_state == State::Interacting)
    {
        SetState(State::Inertia, Binding);
        AddInertiaStateChange(Binding);
        if (fFromBinding)
            MarkFromBinding();
    }
    SetState(state, Binding);
    if (state == State::Inertia)
        AddInertiaStateChange(Binding);
    if (fFromBinding)
        MarkFromBinding();
}

// BringBoundTrackersStateInSync (0x1801CEA84), of a new binding: the other's trackers take this one's state.
void CMilInteractionTrackerDuce::TakeStateOf(CMilInteractionTrackerDuce *pOther)
{
    if (m_state == State::Idle && pOther->m_state == State::Idle)
        return;
    Group group, otherGroup;
    CMilInteractionTrackerDuce *pLeader = GetGroup(AnyAxis, &group), *pOtherLeader = pOther->GetGroup(AnyAxis, &otherGroup);
    if (pLeader == pOtherLeader)
        return;
    if (pOther->m_state != State::Idle && otherGroup.GetCount() == 1)
        pOther->m_fLeads = true;
    StopAnimation(Position, true);
    StopAnimation(Scale, true);
    StopInertia();
    if (pLeader)
        pLeader->Demote(true);
    if (m_state != pOther->m_state)
    {
        for (UINT i = 0; i < group.GetCount(); ++i)
            group[i]->Follow(pOther->m_state, true);
    }
}

// BringBoundTrackersPositionAndScaleInSync (0x1801CE7F8), of an axis: the group's take the value.
void CMilInteractionTrackerDuce::TakeValuesOf(CMilInteractionTrackerDuce *pFrom, Group &group, UINT axis)
{
    for (UINT i = 0; i < group.GetCount(); ++i)
    {
        CMilInteractionTrackerDuce *p = group[i];
        if (p == pFrom)
            continue;
        if (axis == AxisScale)
            p->SetScale(pFrom->m_scale, Binding);
        else
            p->SetPosition(axis == AxisX ? pFrom->m_rgPosition[0] : p->m_rgPosition[0],
                           axis == AxisY ? pFrom->m_rgPosition[1] : p->m_rgPosition[1], Binding);
    }
}

void CMilInteractionTrackerDuce::SynchronizeBound(UINT axes)
{
    if (!IsBound())
        return;
    static const UINT c_rgAxisOrder[] = {AxisScale, AxisX, AxisY};
    for (UINT axis : c_rgAxisOrder)
    {
        if (!(axes & axis))
            continue;
        Group group;
        GetGroup(axis, &group);
        TakeValuesOf(this, group, axis);
    }
}

// TryUpdateBoundTrackerInertiaCallbackValues (0x1801D0014), CalculateBoundTrackerInertiaCallbackValues (0x1801CED74):
// a follower comes to rest as far from where it is as the one that leads.
void CMilInteractionTrackerDuce::UpdateBoundInertiaValues()
{
    if (!IsBound() || !m_fLeads || m_state != State::Inertia)
        return;
    MilInteractionTrackerValues values = m_lastInertia;
    if (m_fMotions)
        CalculateInertiaValues(&values);
    Group all;
    GetGroup(AnyAxis, &all);
    for (UINT i = 1; i < all.GetCount(); ++i)
    {
        CMilInteractionTrackerDuce *p = all[i];
        const float rgStay[4] = {p->m_rgPosition[0], p->m_rgPosition[1], 0.0f, p->m_scale};
        MilInteractionTrackerValues &last = p->m_lastInertia;
        last = values;
        memset(last.rgrgf[0], 0, sizeof(last.rgrgf[0]));
        memcpy(last.rgrgf[1], rgStay, sizeof(rgStay));
        memcpy(last.rgrgf[2], rgStay, sizeof(rgStay));
    }
    for (TrackerMotion::Axis axis : c_rgAxes)
    {
        const UINT i = axis == TrackerMotion::Scale ? 3 : axis;
        const float current = GetValue(axis);
        if (values.rgrgf[1][i] == current)
            continue;
        Group group;
        GetGroup(axis == TrackerMotion::Scale ? AxisScale : axis == TrackerMotion::X ? AxisX : AxisY, &group);
        for (UINT j = 1; j < group.GetCount(); ++j)
        {
            float (&rgrgf)[3][4] = group[j]->m_lastInertia.rgrgf;
            rgrgf[0][i] = values.rgrgf[0][i];
            for (UINT k = 1; k < 3; ++k)
                rgrgf[k][i] = axis == TrackerMotion::Scale ? rgrgf[k][i] * (values.rgrgf[k][i] / current)
                                                           : rgrgf[k][i] + (values.rgrgf[k][i] - current);
        }
    }
}

void CMilInteractionTrackerDuce::CalculateBound(CMilExpressionValueStack *pStack, UINT64 frame)
{
    if (!IsBound())
        return;
    Group group;
    GetGroup(AnyAxis, &group);
    for (UINT i = 1; i < group.GetCount(); ++i)
    {
        for (UINT target = TargetCount; target-- > 0;)
        {
            bool fCycle = false;
            if (group[i]->m_rgpAnimations[target])
                group[i]->m_rgpAnimations[target]->CalculateValue(pStack, frame, &fCycle);
        }
        group[i]->CalculateInertia(pStack, frame);
    }
}

UINT *CMilInteractionTrackerDuce::FindBinding(CMilInteractionTrackerDuce *p)
{
    for (UINT i = 0; i < m_bound.GetCount(); ++i)
    {
        if (m_bound[i].p == p)
            return &m_bound[i].axes;
    }
    return nullptr;
}

void CMilInteractionTrackerDuce::Unbind(CMilInteractionTrackerDuce *p)
{
    CMilInteractionTrackerDuce *rgp[] = {this, p};
    for (UINT i = 0; i < 2; ++i)
    {
        DynArray<BoundTracker, 0> &bound = rgp[i]->m_bound;
        for (UINT j = bound.GetCount(); j-- > 0;)
        {
            if (bound[j].p == rgp[1 - i])
                bound.RemoveAt(j);
        }
    }
}

// TransitionDisconnectedTrackersToIdle (0x1801CFE38): the trackers that lost the one that leads them stop; when the
// first lost it, the second's group does. BUG FIX: 19041 leaves the inertia of the latter's leader without its values
// (the position 0, the scale its least); ours stops where it is.
void CMilInteractionTrackerDuce::IdleWhenDisconnected(CMilInteractionTrackerDuce *pA, CMilInteractionTrackerDuce *pB)
{
    Group groupA, groupB;
    CMilInteractionTrackerDuce *pLeaderA = pA->GetGroup(AnyAxis, &groupA), *pLeaderB = pB->GetGroup(AnyAxis, &groupB);
    if (pLeaderA && pLeaderA == pLeaderB)
        return;
    Group &group = pLeaderA ? groupB : groupA;
    for (UINT i = 0; i < group.GetCount(); ++i)
        group[i]->Follow(State::Idle, false);
}

// ProcessSetTrackerBindingMode (0x1801CF680), AddOrUpdateTrackerBindings (0x1801CE03C).
HRESULT CMilInteractionTrackerDuce::ProcessSetBinding(CMilSlaveHandleTable *pTable,
                                                      const MILCMD_INTERACTIONTRACKER_SETBINDING *pCmd)
{
    CMilInteractionTrackerDuce *pOther =
        static_cast<CMilInteractionTrackerDuce *>(pTable->GetResource(pCmd->hOther, TYPE_INTERACTIONTRACKER));
    if (!pOther || pOther == this)
        return TraceHR(UCEERR_MALFORMEDPACKET, 45031);
    const UINT axes = pCmd->axes & AnyAxis;
    if (axes)
    {
        pOther->TakeStateOf(this);
        static const UINT c_rgAxisOrder[] = {AxisScale, AxisX, AxisY};
        for (UINT axis : c_rgAxisOrder)
        {
            if (!(axes & axis))
                continue;
            Group group;
            pOther->GetGroup(axis, &group);
            TakeValuesOf(this, group, axis);
        }
    }
    if (UINT *pAxes = FindBinding(pOther))
    {
        if (axes)
        {
            *pAxes = *pOther->FindBinding(this) = axes;
            return S_OK;
        }
        Unbind(pOther);
        if (m_state != State::Idle)
            IdleWhenDisconnected(this, pOther);
        // Each has its own limits again.
        CMilInteractionTrackerDuce *const rgp[] = {this, pOther};
        for (CMilInteractionTrackerDuce *p : rgp)
        {
            p->ClampPosition(true, true);
            p->ClampScale();
        }
        return S_OK;
    }
    if (!axes)
        return S_OK;
    const BoundTracker toOther = {pOther, axes}, toThis = {this, axes};
    HRESULT hr = m_bound.Add(toOther);
    if (SUCCEEDED(hr))
        hr = pOther->m_bound.Add(toThis);
    if (FAILED(hr))
    {
        Unbind(pOther);
        return TraceHR(hr, 45032);
    }
    return S_OK;
}

// ---------------------------------------------------------------------------------------------------------------------
// The messages

void CMilInteractionTrackerDuce::Send(UINT callback, int requestId, const MilInteractionTrackerValues *pValues,
                                      bool fFromBinding) const
{
    MIL_MESSAGE message;
    memset(&message, 0, sizeof(message));
    message.type = MilMessageClass::InteractionTrackerChange;
    message.interactionTrackerChange.callback = callback;
    message.interactionTrackerChange.requestId = requestId;
    message.interactionTrackerChange.fFromBinding = fFromBinding;
    message.interactionTrackerChange.pValues = pValues;
    m_notifier.Post(&message);
}

// 19041's CInteractionTracker::SendValuesChangedCallbackIfNecessary (0x1801CB938).
bool CMilInteractionTrackerDuce::SendValuesChanged(const float *pPosition, float scale, bool fForce)
{
    if (!m_notifier.ShouldNotify() || !(m_callbackMask & MilInteractionTrackerCallback::MaskValuesChanged))
        return false;
    if (!fForce && pPosition[0] == m_rgSentPosition[0] && pPosition[1] == m_rgSentPosition[1] && scale == m_sentScale)
        return false;
    MilInteractionTrackerValues values = {{{pPosition[0], pPosition[1], 0.0f, scale}}};
    Send(MilInteractionTrackerCallback::ValuesChanged, m_requestId, &values);
    memcpy(m_rgSentPosition, pPosition, sizeof(m_rgSentPosition));
    m_sentScale = scale;
    return true;
}

// 19041's CInteractionTracker::CalculateInertiaCallbackValues (0x1801C80EC): the velocity it began with, where it would
// come to rest by itself and where it does.
void CMilInteractionTrackerDuce::CalculateInertiaValues(MilInteractionTrackerValues *pValues) const
{
    memset(pValues, 0, sizeof(*pValues));
    for (TrackerMotion::Axis axis : c_rgAxes)
    {
        const TrackerMotion &motion = m_rgMotions[axis];
        const UINT i = axis == TrackerMotion::Scale ? 3 : axis;
        const bool fMotion = m_fMotions && motion.m_fStarted;
        pValues->rgrgf[0][i] = fMotion ? motion.m_startVelocity : 0.0f;
        pValues->rgrgf[1][i] = fMotion ? motion.GetNaturalRestingValue() : GetValue(axis);
        pValues->rgrgf[2][i] = fMotion ? motion.GetModifiedRestingValue() : GetValue(axis);
    }
    pValues->fPositionRests = m_rgMotions[TrackerMotion::X].HasRestingValue() &&
                              m_rgMotions[TrackerMotion::Y].HasRestingValue();
    pValues->fScaleRests = m_rgMotions[TrackerMotion::Scale].HasRestingValue();
    pValues->fImpulse = HasImpulse();
}

// 19041's CInteractionTracker::SendPendingStateChangeCallbacks (0x1801CB588): the first c states, with the values they
// began at.
void CMilInteractionTrackerDuce::SendStateChanges(UINT c)
{
    for (UINT i = 0; i < c; ++i)
    {
        const StateChange change = m_changes[0];
        m_changes.RemoveAt(0);
        if (m_sentState != State::Idle)
            SendValuesChanged(change.rgPosition, change.scale, false);
        if (change.state == State::Inertia)
        {
            MilInteractionTrackerValues values = m_lastInertia;
            if (m_fMotions)
                CalculateInertiaValues(&values);
            Send(MilInteractionTrackerCallback::Inertia, m_requestId, &values, change.fFromBinding);
        }
        else
        {
            Send(change.state == State::Idle          ? MilInteractionTrackerCallback::Idle
                 : change.state == State::Interacting ? MilInteractionTrackerCallback::Interacting
                                                      : MilInteractionTrackerCallback::CustomAnimation,
                 m_requestId, nullptr, change.fFromBinding);
            if (change.state == State::Idle)
                m_requestId = 0;
        }
        if (m_sentState == State::Idle)
            SendValuesChanged(change.rgPosition, change.scale, false);
        m_sentState = change.state;
    }
}

// 19041's CInteractionTracker::SendPendingCallbacks (0x1801CB304): the idle state is told of after the last values, a
// frame later. Without the messages, only that it is idle, and where.
void CMilInteractionTrackerDuce::SendCallbacks()
{
    const UINT c = m_changes.GetCount();
    const bool fIdleLast = c && m_changes[c - 1].state == State::Idle;
    const bool fHoldIdle = m_fHoldIdle;
    m_fHoldIdle = false;
    if (m_callbackMask & MilInteractionTrackerCallback::MaskStates)
    {
        SendStateChanges(fIdleLast ? c - 1 : c);
        bool fSent = false;
        if (m_fValuesChanged || m_fForceValues)
        {
            fSent = SendValuesChanged(m_rgPosition, m_scale, m_fForceValues);
            m_fValuesChanged = m_fForceValues = false;
        }
        if (fIdleLast)
        {
            memcpy(m_changes[0].rgPosition, m_rgPosition, sizeof(m_rgPosition));
            m_changes[0].scale = m_scale;
            if (!fSent && !fHoldIdle)
                SendStateChanges(1);
        }
        return;
    }
    for (UINT i = 0; i < c; ++i)
    {
        if (m_changes[i].state != State::Idle)
            continue;
        const MilInteractionTrackerValues values = {{{m_rgPosition[0], m_rgPosition[1], 0.0f, m_scale}}};
        Send(MilInteractionTrackerCallback::ValuesChanged, m_requestId, &values);
        Send(MilInteractionTrackerCallback::Idle, m_requestId, nullptr);
        break;
    }
    while (m_changes.GetCount())
        m_changes.RemoveAt(m_changes.GetCount() - 1);
    m_fValuesChanged = m_fForceValues = false;
}
