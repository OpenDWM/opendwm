#pragma once

// docs/CMilNaturalAnimationDuce.md: OpenDWM's natural animation (type 0x4F49, commands 0x4F87-0x4F89), 19041's
// CNaturalAnimation: a base expression whose value goes from an initial to a final value as a spring or a bouncing ball
// does (NaturalMotion), from when its application starts it. Not in the original.

#include "CMilBaseExpressionDuce.h"
#include "NaturalMotion.h"

class CMilNaturalAnimationDuce : public CMilBaseExpressionDuce
{
public:
    explicit CMilNaturalAnimationDuce(CComposition *pComposition);

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessSetBounceParameters(const MILCMD_NATURALANIMATION_SETMOTION *pCmd);
    HRESULT ProcessSetSpringParameters(const MILCMD_NATURALANIMATION_SETMOTION *pCmd);
    HRESULT ProcessSetCommonParameters(const MILCMD_NATURALANIMATION_SETCOMMONPARAMETERS *pCmd);
    HRESULT ProcessSetBindingBroken(const MILCMD_BASEEXPRESSION_SETBINDINGBROKEN *pCmd) override;
    HRESULT SetProperty(UINT property, UINT valueType, const float *pValue);
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const;

    // An interaction tracker's inertia modifier: it runs from a component's value and velocity, now, and is asked for
    // its values and velocities (3 floats each); whether it still moves.
    HRESULT StartForce(UINT component, float value, float velocity);
    bool UpdateForce(float *pValue, float *pVelocity);

protected:
    HRESULT CalculateValueWorker(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfCycle) override;

private:
    HRESULT SetUp();
    HRESULT SetMotion(NaturalMotion::Kind kind, float a, float b);
    const float *GetStopValue() const;

public:
    NaturalMotion m_motion;
    float m_rgInitialValue[3];              // (+0x138) zeros past the output's floats
    float m_rgValue[3];                     // (+0x144)
    float m_rgFinalValue[3];                // (+0x150)
    float m_rgInitialVelocity[3];           // (+0x15C) a second
    UINT64 m_qpcBegin;                      // (+0x178) when m_fBegun
    UINT m_stopBehavior;                    // (+0x180) MilKeyframeStopBehavior
    UINT m_delayBehavior;                   // (+0x184) MilKeyframeDelayBehavior
    float m_delay;                          // (+0x188) seconds
    bool m_fInitialValue;                   // set: else the target's when it starts
    bool m_fFinalValue;
    bool m_fBegun;
    bool m_fSetUp;
    bool m_fCompleted;
};
