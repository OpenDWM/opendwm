// docs/CMilInteractionTrackerDuce.md (OpenDWM; 19041's CMotion and its parts)

#include <windows.h>

#include "TrackerMotion.h"

#include "KeyframeInterpolation.h"

#include <float.h>
#include <math.h>
#include <string.h>

namespace
{
const float c_epsilon = 0.0000011920929f;
const float c_step = 0.01f;

// 19041's CInteractionTracker::CInteractionTracker (0x1801C7248). Pixels or scale a second.
const float c_rgMaxVelocity[] = {11000.0f, 11000.0f, 5.0f};
const float c_rgMinVelocity[] = {30.0f, 30.0f, 0.05f};
// The springs' acceleration for a distance and for a velocity: a limit's (CMotion::CMotion), a modifier's.
const float c_boundaryStiffness = 225.0f, c_boundaryDamping = 27.0f;
const float c_modifierStiffness = 125.0f, c_modifierDamping = 22.0f;
// ForceThreshold::GetMinVelocity (0x18021634C) and GetMinAcceleration (0x1802162D4), of its kinds 0 and 1.
const float c_rgMinForce[] = {10.0f, 10.0f, 0.1f};
// How long a modifier may run, in seconds.
const float c_forceTimeout = 60.0f, c_accelerationTimeout = 20.0f;

float Clamp(float x, float low, float high)
{
    x = x > low ? x : low;
    return x < high ? x : high;
}
}

void TrackerMotion::Reset(Axis axis)
{
    memset(this, 0, sizeof(*this));
    m_axis = axis;
}

// CScaleMotion::TimeToMinimumVelocity (0x18020F3F0), CPositionMotion::TimeToMinimumVelocity (0x18020F190). Without a
// decay it ends at the greatest float going up, and at once going down.
float TrackerMotion::TimeToRest() const
{
    const float speed = fabsf(m_startVelocity);
    if (speed <= c_rgMinVelocity[m_axis])
        return 0.0f;
    if (fabsf(m_decay - 1.0f) <= c_epsilon)
    {
        const float time = ((m_startVelocity > 0.0f ? FLT_MAX : 0.0f) - m_start) / m_startVelocity;
        return time > 0.0f ? time : 0.0f;
    }
    return m_decay >= c_epsilon ? logf(c_rgMinVelocity[m_axis] / speed) / logf(m_decay) : 0.0f;
}

// CPositionMotion::UnboundedInertiaPanningAtTime (0x18020F278).
float TrackerMotion::Travel(float time) const
{
    if (fabsf(m_decay - 1.0f) <= c_epsilon)
        return time * m_startVelocity;
    return m_decay >= c_epsilon ? (powf(m_decay, time) - 1.0f) * m_startVelocity / logf(m_decay) : 0.0f;
}

void TrackerMotion::Start(float value, float velocity, float decay, const ScaleContext &context)
{
    ClearModifier();
    m_context = context;
    m_lastScale = context.scale;
    m_lastValue = m_start = value;
    m_scaleDelta = m_travel = m_time = 0.0f;
    m_decay = decay;
    velocity += m_impulse;
    m_fImpulse = m_impulse != 0.0f;
    m_impulse = 0.0f;
    m_startVelocity = m_velocity = Clamp(velocity, -c_rgMaxVelocity[m_axis], c_rgMaxVelocity[m_axis]);
    m_endTime = m_fNoInertia ? 0.0f : TimeToRest();
    // CScaleMotion::CalculateNaturalEndpoint (0x18020F340), CPositionMotion's (0x18020EFF0).
    m_restingValue = m_start + Travel(m_endTime);
    if (m_axis == Scale)
        m_restingValue = m_restingValue > 0.001f ? m_restingValue : 0.001f;
    else
        m_restingValue = (m_restingValue - context.center) * (context.endScale / context.scale) + context.center;
    m_fStarted = true;
}

// CScaleMotion::CurrentInertiaVelocity (0x18020F060), CPositionMotion's (0x18020F0E0).
float TrackerMotion::DecayedVelocity() const
{
    float velocity = 0.0f;
    if (m_time < m_endTime)
    {
        if (fabsf(m_decay - 1.0f) <= c_epsilon)
            velocity = m_startVelocity;
        else if (m_decay >= c_epsilon)
            velocity = powf(m_decay, m_time) * m_startVelocity;
    }
    if (m_axis != Scale)
        velocity += m_context.velocity / m_lastScale * (m_lastValue - m_context.center);
    return velocity;
}

float TrackerMotion::Accelerate(const State &state) const
{
    switch (m_modifier)
    {
    case Boundary:
        return -((state.value - m_forceRestingValue) * c_boundaryStiffness + state.velocity * c_boundaryDamping);
    case RestingValue:
        return -((state.value - m_forceRestingValue) * c_modifierStiffness + state.velocity * c_modifierDamping);
    default:
        return m_forceAcceleration;
    }
}

// CScalarForceEvaluator::Reset (0x1802156B8).
void TrackerMotion::StartForce(float value, float velocity, float time)
{
    m_state.value = value;
    m_state.velocity = velocity;
    m_state.acceleration = Accelerate(m_state);
    m_forceStart = time;
    m_forceTime = m_remainder = 0.0f;
}

// CScalarForceEvaluator::IsInMotion (0x180215678).
bool TrackerMotion::IsForceInMotion() const
{
    if (m_modifier == External)
        return m_fExternalInMotion;
    return fabsf(m_state.acceleration) >= c_rgMinForce[m_axis] || fabsf(m_state.velocity) >= c_rgMinForce[m_axis];
}

// CScalarForceEvaluator::AdvanceToTime (0x1802150F4), Integrate (0x180215498): fourth order Runge-Kutta in steps of 10 ms.
// CScalarForce::Update (0x180214A10): the last step's value, and at rest the resting one.
float TrackerMotion::UpdateForce(float time)
{
    m_remainder += Clamp(time - m_forceStart - m_forceTime, 0.0f, 0.25f);
    m_forceTime = time - m_forceStart;
    for (; m_remainder >= c_step; m_remainder -= c_step)
    {
        static const float c_rgSteps[] = {0.0f, 0.5f * c_step, 0.5f * c_step, c_step};
        const State from = m_state;
        float rgV[4] = {from.velocity}, rgA[4] = {Accelerate(from)};
        for (UINT k = 1; k < 4; ++k)
        {
            const State at = {0.0f, from.value + rgV[k - 1] * c_rgSteps[k], from.velocity + rgA[k - 1] * c_rgSteps[k]};
            rgV[k] = at.velocity;
            rgA[k] = Accelerate(at);
        }
        m_state.acceleration = rgA[3];
        m_state.velocity = from.velocity + (rgA[0] + 2.0f * (rgA[1] + rgA[2]) + rgA[3]) / 6.0f * c_step;
        m_state.value = from.value + (rgV[0] + 2.0f * (rgV[1] + rgV[2]) + rgV[3]) / 6.0f * c_step;
    }
    return m_modifier == Acceleration || IsForceInMotion() ? m_state.value : m_forceRestingValue;
}

void TrackerMotion::ClearModifier()
{
    m_modifier = None;
}

// 19041's CInteractionTracker::CreateAndStartKeyframeAnimation (0x1801C8AF8), CalculateInertiaCallbackValues
// (0x1801C80EC).
void TrackerMotion::SetScroll(float value, float duration)
{
    m_modifier = Scroll;
    m_restingValue = value;
    m_scrollDuration = duration;
    m_state.value = m_start;
    SetScrollEnd(value);
}

void TrackerMotion::SetScrollEnd(float value)
{
    m_scrollEnd = value;
    m_startVelocity = m_velocity = (value - m_start) / m_scrollDuration;
}

void TrackerMotion::SetContact(float velocity)
{
    ClearModifier();
    m_fStarted = false;
    m_velocity = velocity;
}

// The modifiers start where the inertia does (CInteractionTracker::SelectInertiaModifierForAxis 0x1801CAD60).
void TrackerMotion::SetSpring(float restingValue)
{
    m_modifier = RestingValue;
    m_forceRestingValue = restingValue;
    StartForce(m_start, m_velocity, 0.0f);
}

void TrackerMotion::SetAcceleration()
{
    m_modifier = Acceleration;
    m_forceAcceleration = 0.0f;
    StartForce(m_start, m_velocity, 0.0f);
}

void TrackerMotion::SetExternal()
{
    m_modifier = External;
    m_state.value = m_start;
    m_state.velocity = m_velocity;
    m_fExternalInMotion = true;
}

void TrackerMotion::SetExternalState(float value, float velocity, float restingValue, bool fInMotion)
{
    m_state.value = value;
    m_state.velocity = velocity;
    m_forceRestingValue = restingValue;
    m_fExternalInMotion = fInMotion;
}

// CMotion::AdvanceInertiaToTime (0x18020DF50), AdvanceInertiaToTimeDefault (0x18020E0D0),
// AdvanceInertiaToTimeInertiaModifier (0x18020E170), CPositionMotion::AdvanceDeltaDueToScale (0x18020EE34).
float TrackerMotion::Advance(float time, float acceleration, const ScaleContext &context)
{
    m_context = context;
    if (m_axis != Scale)
    {
        const float ratio = m_lastScale > 0.0f ? context.scale / m_lastScale : 1.0f;
        m_scaleDelta = (m_lastValue - context.center) * ratio + context.center - m_lastValue;
    }
    m_time = time > m_time ? time : m_time;
    m_forceAcceleration = acceleration;

    float value = 0.0f;
    if (m_modifier == Scroll)
    {
        // CAnimationKeyframe's interpolation 0x10007, mode 1.
        static const float c_rgEasing[4] = {1.0f};
        const bool fEnd = m_time >= m_scrollDuration;
        const double progress = fEnd ? 1.0 : KeyframeInterpolation::Ease(MilKeyframeInterpolation::XamlSine, c_rgEasing,
                                                                         m_time / m_scrollDuration);
        value = m_start + static_cast<float>((m_scrollEnd - m_start) * progress);
        m_velocity = fEnd ? 0.0f : m_startVelocity;
    }
    else if (m_modifier == None)
    {
        const float travel = Travel(m_time < m_endTime ? m_time : m_endTime);
        value = m_axis == Scale ? m_start + travel : m_lastValue + m_scaleDelta + travel - m_travel;
        m_travel = travel;
        m_velocity = DecayedVelocity();
        if (value < m_lower || value > m_upper)
        {
            m_modifier = Boundary;
            m_fLowerBoundary = value < m_lower;
            m_forceRestingValue = m_fLowerBoundary ? m_lower : m_upper;
            StartForce(value, m_time != 0.0f ? m_velocity : 0.0f, m_time);
        }
    }
    if (m_modifier != None && m_modifier != Scroll)
    {
        if (m_modifier == Boundary && IsForceInMotion())
        {
            m_forceRestingValue = m_fLowerBoundary ? m_lower : m_upper;
            if (m_time > m_forceStart && m_axis != Scale)
                m_state.value += m_scaleDelta;
        }
        value = m_modifier == External ? m_state.value : UpdateForce(m_time);
        m_velocity = GetVelocity();
    }
    m_lastScale = context.scale;
    m_lastValue = value;
    return value;
}

// CMotion::GetCurrentVelocity (0x18020E350), CScalarForce::GetCurrentState (0x180214840).
float TrackerMotion::GetVelocity() const
{
    if (m_modifier == None || m_modifier == Scroll)
        return m_velocity;
    return m_modifier == Acceleration || IsForceInMotion() ? m_state.velocity : 0.0f;
}

// CMotion::IsInMotion (0x18020E51C).
bool TrackerMotion::IsInMotion() const
{
    if (m_impulse != 0.0f)
        return true;
    if (!m_fStarted)
        return false;
    if (m_modifier == None)
        return m_endTime > m_time;
    if (m_modifier == Scroll)
        return m_time < m_scrollDuration;
    return IsForceInMotion() && m_time < (m_modifier == Acceleration ? c_accelerationTimeout : c_forceTimeout);
}

float TrackerMotion::GetBoundedRestingValue() const
{
    return Clamp(m_restingValue, m_lower, m_upper);
}

float TrackerMotion::GetModifiedRestingValue() const
{
    if (m_modifier == Scroll)
        return m_scrollEnd;
    return m_modifier == None || m_modifier == Acceleration ? GetBoundedRestingValue() : m_forceRestingValue;
}
