#pragma once

// docs/CMilNaturalAnimationDuce.md: the motion of a natural animation: a point pulled to its final value by a spring, or
// falling on it and bouncing off, in steps of 10 ms. 19041's CVector3Force, CVector3ForceEvaluator,
// CScalarForceEvaluator, CSpringAccelerator, CGravityBounceAccelerator and CFrictionAccelerator. Not in the original.

class NaturalMotion
{
public:
    enum Kind
    {
        None,
        Bounce,             // NaturalMotionAnimationType
        Spring,
    };

    NaturalMotion();

    // CNaturalAnimation::EnsureAccelerator (0x1801D7574): the first kind stays, with its default parameters. False for
    // the other one.
    bool SetKind(Kind kind);
    // Spring: the damping ratio and the period in seconds. Bounce: the acceleration and the restitution.
    void SetParameters(float a, float b);
    float GetParameter(UINT i) const { return m_rgParameters[i]; }

    // From an offset from the final value, at a speed (3 floats each).
    void Start(const float *pOffset, const float *pVelocity);
    // The offset at a time since the start in seconds.
    void Update(float time, float *pOffset);
    void GetVelocity(float *pVelocity) const;
    // CScalarForceEvaluator::IsInMotion (0x180215678), of any axis.
    bool IsInMotion() const;

private:
    // IntegrationState.
    struct State
    {
        float acceleration;
        float position;
        float velocity;
    };
    // One axis: CScalarForceEvaluator.
    struct Axis
    {
        State current;
        State previous;
        float minVelocity;
        float minAcceleration;
        float direction;        // towards the final value: -1, 0 or 1
        bool fAtFinalValue;     // moved there by CorrectOvershoot
    };

    float Accelerate(UINT i, const Axis &axis, const State &state, float time);
    float AccelerateBounce(const Axis &axis, const State &state, float time);
    void Integrate(UINT i, Axis *pAxis);
    void CorrectOvershoot(Axis *pAxis);
    void UpdateBasis();

    Kind m_kind;
    float m_rgParameters[2];
    Axis m_rgAxes[3];           // the last one towards the final value, with the force; the others with friction only
    float m_rgBasis[3][3];      // the axes' directions
    float m_time;
    float m_remainder;          // of m_time, less than a step
    float m_steps;              // the time integrated
    bool m_fBounced;            // CGravityBounceAccelerator's
    float m_bounce;
    float m_bounceVelocity;
};
