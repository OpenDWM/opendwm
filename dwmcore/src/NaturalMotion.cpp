// docs/CMilNaturalAnimationDuce.md (OpenDWM; 19041's CVector3Force and its parts)

#include <windows.h>

#include "NaturalMotion.h"

#include <math.h>
#include <string.h>

namespace
{
const float c_step = 0.01f;
const float c_friction = -50.0f;            // CFrictionAccelerator's in CNaturalAnimation::InitializeForces
const float c_epsilon = 0.0000011920929f;

float Sign(float x)
{
    return x > 0.0f ? 1.0f : x < 0.0f ? -1.0f : 0.0f;
}

float Dot(const float *a, const float *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// ForceThreshold::GetMinVelocity (0x18021634C), GetMinAcceleration (0x1802162D4), of its kind 2: a part of what there is
// to go, between 0.01 and 10.
float Threshold(float extent, float factor)
{
    float x = extent * factor;
    return x >= 0.01f ? (x < 10.0f ? x : 10.0f) : 0.01f;
}
}

NaturalMotion::NaturalMotion()
    : m_kind(None), m_time(0.0f), m_remainder(0.0f), m_steps(0.0f), m_fBounced(false), m_bounce(0.0f),
      m_bounceVelocity(0.0f)
{
    memset(m_rgParameters, 0, sizeof(m_rgParameters));
    memset(m_rgAxes, 0, sizeof(m_rgAxes));
    memset(m_rgBasis, 0, sizeof(m_rgBasis));
    for (UINT i = 0; i < 3; ++i)
        m_rgBasis[i][i] = 1.0f;
}

bool NaturalMotion::SetKind(Kind kind)
{
    if (m_kind == None)
    {
        m_kind = kind;
        m_rgParameters[0] = kind == Bounce ? 10.0f : 0.7f;
        m_rgParameters[1] = kind == Bounce ? 0.5f : 0.05f;
    }
    return m_kind == kind;
}

void NaturalMotion::SetParameters(float a, float b)
{
    m_rgParameters[0] = a;
    m_rgParameters[1] = b;
}

// CGravityBounceAccelerator::Accelerate (0x180216080). Farther than 0.005 from the final value it falls; there it stops
// when slow, else its velocity turns within a step. The integration asks four times a step, so the greatest answer of a
// bounce is remembered, and a later one in the same direction is less by the restitution.
float NaturalMotion::AccelerateBounce(const Axis &axis, const State &state, float time)
{
    if (fabsf(state.position) > 0.005f)
        return -Sign(state.position) * (m_rgParameters[0] / c_step);
    if (axis.minVelocity > fabsf(state.velocity))
        return -state.velocity / c_step;
    if (fabsf(time) < c_epsilon)
        return 0.0f;
    const float restitution = fabsf(m_rgParameters[1]);
    float a = -state.velocity * ((restitution + 1.0f) / c_step);
    if (!m_fBounced)
        m_fBounced = true;
    else if (fabsf(a) > fabsf(m_bounce))
        a = Sign(m_bounceVelocity) == Sign(state.velocity) ? m_bounce * restitution : -state.velocity / c_step;
    m_bounce = a;
    m_bounceVelocity = state.velocity;
    return a;
}

// CFrictionAccelerator::Accelerate (0x1800E2D10), CSpringAccelerator::Accelerate (0x1800E2C80).
float NaturalMotion::Accelerate(UINT i, const Axis &axis, const State &state, float time)
{
    if (i != 2)
        return state.velocity * c_friction;
    if (m_kind == Bounce)
        return AccelerateBounce(axis, state, time);
    const float frequency = 1.0f / m_rgParameters[1];
    return -(state.position * (frequency * frequency) + state.velocity * (2.0f * m_rgParameters[0] * frequency));
}

// CVector3ForceEvaluator::Reset (0x180215ACC), CScalarForceEvaluator::Reset (0x1802156B8).
void NaturalMotion::Start(const float *pOffset, const float *pVelocity)
{
    m_time = 0.0f;
    m_remainder = 0.0f;
    m_steps = 0.0f;
    // Along the velocity when it starts at its final value (CNaturalAnimation::GenerateVector3Basis 0x1801D7728).
    memcpy(m_rgBasis[2], Dot(pOffset, pOffset) >= c_epsilon ? pOffset : pVelocity, sizeof(m_rgBasis[2]));
    const float length = sqrtf(Dot(m_rgBasis[2], m_rgBasis[2]));
    if (length * length < c_epsilon)
    {
        m_rgBasis[2][0] = m_rgBasis[2][1] = 0.0f;
        m_rgBasis[2][2] = 1.0f;
    }
    else
    {
        for (UINT i = 0; i < 3; ++i)
            m_rgBasis[2][i] /= length;
    }
    // Any two axes across it will do.
    const float *z = m_rgBasis[2];
    float *x = m_rgBasis[0], *y = m_rgBasis[1];
    const UINT least = fabsf(z[0]) <= fabsf(z[1]) && fabsf(z[0]) <= fabsf(z[2]) ? 0 : fabsf(z[1]) <= fabsf(z[2]) ? 1 : 2;
    const float scale = 1.0f / sqrtf(1.0f - z[least] * z[least]);
    for (UINT i = 0; i < 3; ++i)
        x[i] = ((i == least ? 1.0f : 0.0f) - z[least] * z[i]) * scale;
    y[0] = z[1] * x[2] - z[2] * x[1];
    y[1] = z[2] * x[0] - z[0] * x[2];
    y[2] = z[0] * x[1] - z[1] * x[0];

    for (UINT i = 0; i < 3; ++i)
    {
        Axis &axis = m_rgAxes[i];
        const State state = {0.0f, Dot(pOffset, m_rgBasis[i]), Dot(pVelocity, m_rgBasis[i])};
        const float extent = (i == 2 ? fabsf(state.position) : 0.0f) + fabsf(state.velocity);
        axis.minVelocity = Threshold(extent, 0.0003f);
        axis.minAcceleration = Threshold(extent, 0.0008f);
        axis.direction = i == 2 ? Sign(-state.position) : 0.0f;
        axis.fAtFinalValue = false;
        axis.current = state;
        axis.current.acceleration = Accelerate(i, axis, state, 0.0f);
        axis.previous = axis.current;
    }
}

// CScalarForceEvaluator::Integrate (0x180215498), Evaluate (0x1802153E0): fourth order Runge-Kutta; from a final value it
// was moved to, one plain step.
void NaturalMotion::Integrate(UINT i, Axis *pAxis)
{
    const State from = pAxis->current;
    const float a = Accelerate(i, *pAxis, from, m_steps);
    if (i == 2 && m_kind == Bounce && pAxis->fAtFinalValue)
    {
        pAxis->current.acceleration = a;
        pAxis->current.velocity = from.velocity + a * c_step;
        pAxis->current.position = from.position + pAxis->current.velocity * c_step;
        return;
    }
    static const float c_rgSteps[] = {0.0f, 0.5f * c_step, 0.5f * c_step, c_step};
    float rgV[4] = {from.velocity}, rgA[4] = {a};
    for (UINT k = 1; k < 4; ++k)
    {
        const float dt = c_rgSteps[k];
        const State at = {from.acceleration, from.position + rgV[k - 1] * dt, from.velocity + rgA[k - 1] * dt};
        rgV[k] = at.velocity;
        rgA[k] = Accelerate(i, *pAxis, at, m_steps + dt);
    }
    pAxis->current.acceleration = rgA[3];
    pAxis->current.velocity = from.velocity + (rgA[0] + 2.0f * (rgA[1] + rgA[2]) + rgA[3]) / 6.0f * c_step;
    pAxis->current.position = from.position + (rgV[0] + 2.0f * (rgV[1] + rgV[2]) + rgV[3]) / 6.0f * c_step;
}

// CScalarForceEvaluator::CorrectOvershootIfNecessary (0x180215248), of a bounce: a step past the final value ends there,
// with the velocity it had there.
void NaturalMotion::CorrectOvershoot(Axis *pAxis)
{
    pAxis->fAtFinalValue = false;
    const float direction = Sign(-pAxis->current.position);
    if (pAxis->direction == 0.0f)
    {
        pAxis->direction = direction;
        return;
    }
    if (pAxis->direction == direction)
        return;
    const float t = -pAxis->previous.position / (pAxis->current.position - pAxis->previous.position);
    pAxis->current.velocity = (1.0f - t) * pAxis->previous.velocity + t * pAxis->current.velocity;
    pAxis->current.position = 0.0f;
    pAxis->direction = 0.0f;
    pAxis->fAtFinalValue = true;
}

// CVector3ForceEvaluator::ChangeBasis (0x1802159CC), after CNaturalAnimation::GenerateVector3Basis (0x1801D7728): while it
// moves across the way to its final value, that way changes.
void NaturalMotion::UpdateBasis()
{
    if (!m_rgAxes[0].current.position && !m_rgAxes[1].current.position && !m_rgAxes[0].current.velocity &&
        !m_rgAxes[1].current.velocity)
        return;
    State rgStates[3][2];
    float rgfWorld[6][3];
    for (UINT c = 0; c < 3; ++c)
    {
        rgStates[c][0] = m_rgAxes[c].current;
        rgStates[c][1] = m_rgAxes[c].previous;
    }
    for (UINT f = 0; f < 6; ++f)
    {
        for (UINT c = 0; c < 3; ++c)
        {
            rgfWorld[f][c] = 0.0f;
            for (UINT i = 0; i < 3; ++i)
                rgfWorld[f][c] += reinterpret_cast<const float *>(rgStates[i])[f] * m_rgBasis[i][c];
        }
    }
    // The current offset's direction, from the last one's: the smallest turn, which keeps the others across it.
    const float *pOffset = rgfWorld[1];
    const float length = sqrtf(Dot(pOffset, pOffset));
    if (length * length < c_epsilon)
        return;
    float rgOld[3], rgNew[3];
    memcpy(rgOld, m_rgBasis[2], sizeof(rgOld));
    // The same line either way: a spring that swings through keeps its axis.
    const float side = Dot(pOffset, rgOld) < 0.0f ? -1.0f : 1.0f;
    for (UINT c = 0; c < 3; ++c)
        rgNew[c] = side * pOffset[c] / length;
    const float cosine = Dot(rgOld, rgNew);
    for (UINT i = 0; i < 2; ++i)
    {
        const float k = Dot(m_rgBasis[i], rgNew) / (1.0f + cosine);
        for (UINT c = 0; c < 3; ++c)
            m_rgBasis[i][c] -= k * (rgOld[c] + rgNew[c]);
    }
    memcpy(m_rgBasis[2], rgNew, sizeof(rgNew));

    for (UINT i = 0; i < 3; ++i)
    {
        for (UINT f = 0; f < 6; ++f)
            reinterpret_cast<float *>(rgStates[i])[f] = Dot(rgfWorld[f], m_rgBasis[i]);
        m_rgAxes[i].current = rgStates[i][0];
        m_rgAxes[i].previous = rgStates[i][1];
    }
}

// CVector3Force::Update (0x1802157E8), CScalarForceEvaluator::AdvanceToTime (0x1802150F4): the steps up to the time, and
// between the last two, the value at it.
void NaturalMotion::GetVelocity(float *pVelocity) const
{
    for (UINT c = 0; c < 3; ++c)
    {
        pVelocity[c] = 0.0f;
        for (UINT i = 0; i < 3; ++i)
            pVelocity[c] += m_rgAxes[i].current.velocity * m_rgBasis[i][c];
    }
}

void NaturalMotion::Update(float time, float *pOffset)
{
    UpdateBasis();
    m_remainder += time - m_time;
    m_time = time;
    while (m_remainder >= c_step)
    {
        for (UINT i = 0; i < 3; ++i)
        {
            m_rgAxes[i].previous = m_rgAxes[i].current;
            Integrate(i, &m_rgAxes[i]);
        }
        if (m_kind == Bounce)
            CorrectOvershoot(&m_rgAxes[2]);
        m_steps += c_step;
        m_remainder -= c_step;
        if (!IsInMotion())
            break;
    }
    const float t = m_remainder < c_step ? m_remainder / c_step : 1.0f;
    for (UINT c = 0; c < 3; ++c)
        pOffset[c] = 0.0f;
    for (UINT i = 0; i < 3; ++i)
    {
        const float position =
            (1.0f - t) * m_rgAxes[i].previous.position + t * m_rgAxes[i].current.position;
        for (UINT c = 0; c < 3; ++c)
            pOffset[c] += position * m_rgBasis[i][c];
    }
}

bool NaturalMotion::IsInMotion() const
{
    for (UINT i = 0; i < 3; ++i)
    {
        const Axis &axis = m_rgAxes[i];
        if (fabsf(axis.current.acceleration) >= axis.minAcceleration ||
            fabsf(axis.current.velocity) >= axis.minVelocity)
            return true;
    }
    return false;
}
