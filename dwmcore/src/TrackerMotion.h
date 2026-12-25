#pragma once

// docs/CMilInteractionTrackerDuce.md: an interaction tracker's inertia on one axis: the position's x or y, or the scale.
// It slows down by a decay rate, springs back from a limit, or follows one of its application's modifiers. 19041's
// CMotion, CPositionMotion, CScaleMotion and their forces (CScalarForce, CExpressionForce, CScalarForceEvaluator). Not
// in the original.

#include "milcore.h"

class TrackerMotion
{
public:
    enum Axis { X, Y, Scale, AxisCount };
    // What moves it instead of the decay rate.
    enum Modifier
    {
        None,
        Boundary,           // a spring to the limit it went past
        RestingValue,       // a spring to the application's value
        Acceleration,       // the application's, a second squared
        External,           // the caller gives the state (a natural animation)
        Scroll,             // the wheel's animation to a place
    };

    TrackerMotion() { Reset(X); }
    void Reset(Axis axis);

    // The scale, its speed and end, and the point it is about: what a position's motion needs of the scale's.
    struct ScaleContext
    {
        float scale;
        float velocity;
        float endScale;
        float center;
    };

    // CMotion::StartInertia (0x18020E630), CPositionMotion::StartInertia (0x18020F124): the velocity, with the impulse.
    void Start(float value, float velocity, float decay, const ScaleContext &context);
    void SetSpring(float restingValue);
    void SetAcceleration();
    void SetExternal();
    void ClearModifier();
    // The wheel's, of a motion that has just started: to the value in so many seconds.
    void SetScroll(float value, float duration);
    void SetScrollEnd(float value);
    // While a contact moves it (19041's CScrollAnimation::StartInContact): its velocity, a second. Start goes on with
    // it, unless the axis has no inertia.
    void SetContact(float velocity);
    void SetInertiaEnabled(bool fEnabled) { m_fNoInertia = !fEnabled; }
    void SetExternalState(float value, float velocity, float restingValue, bool fInMotion);
    // CPositionMotion::AdvanceInertiaToTime (0x18020EE8C): the value at a time since Start in seconds. acceleration: of
    // the modifier.
    float Advance(float time, float acceleration, const ScaleContext &context);
    void SetRange(float lower, float upper)
    {
        m_lower = lower;
        m_upper = upper;
    }
    // The content moved: so does the value.
    void Shift(float shift) { m_lastValue += shift; }

    bool IsInMotion() const;
    float GetVelocity() const;
    // Without the limits and modifiers.
    float GetNaturalRestingValue() const { return m_restingValue; }
    float GetBoundedRestingValue() const;       // CScrollAnimation::GetBoundedEndpoint (0x180203818)
    float GetModifiedRestingValue() const;      // CMotion::GetModifiedRestingValue (0x18020E3F8)
    // Whether the modifier has a value it comes to rest at.
    bool HasRestingValue() const { return m_modifier != Acceleration; }

private:
    struct State
    {
        float acceleration;
        float value;
        float velocity;
    };
    float Accelerate(const State &state) const;
    void StartForce(float value, float velocity, float time);
    float UpdateForce(float time);
    bool IsForceInMotion() const;
    float Travel(float time) const;
    float DecayedVelocity() const;
    float TimeToRest() const;

public:
    bool m_fStarted;
    bool m_fImpulse;            // an impulse started it
    bool m_fNoInertia;          // it stays where the contact leaves it, within its limits
    float m_impulse;            // what the next Start adds to the velocity
    float m_startVelocity;
    Modifier m_modifier;

private:
    Axis m_axis;
    float m_time;
    float m_velocity;
    float m_decay;              // the part of the velocity left after a second
    float m_lower, m_upper;
    float m_start;
    float m_restingValue;
    float m_endTime;
    float m_travel;             // a position's: how far it has gone by itself
    float m_lastValue;
    float m_lastScale;
    float m_scaleDelta;         // what the change of the scale moved it by
    ScaleContext m_context;
    bool m_fLowerBoundary;

    // The force: a modifier's.
    State m_state;
    float m_forceStart;
    float m_forceTime;
    float m_remainder;
    float m_forceRestingValue;
    float m_forceAcceleration;
    bool m_fExternalInMotion;
    float m_scrollEnd, m_scrollDuration;
};
