#pragma once

// docs/CMilKeyframeSequence.md: OpenDWM's keyframe engine of a keyframe animation (CMilKeyframeAnimationDuce), 10240's
// Components::Animations: an Animation (its delay, iterations, playback and stop behavior), its Sequence of keyframes,
// the Sequence's Timer, and the linear and cubic Bezier interpolations; with what 19041's CKeyframeAnimation and
// KeyframeSequence add: directions, a part of an iteration, backward playback, seeking and more interpolations
// (KeyframeInterpolation.h). Times are whole milliseconds; values four doubles, converted from and to the animation's
// floats. What 10240's library has for other owners (listeners, events, targets, multipliers) is not here: a keyframe
// animation uses none of it. Not in the original.

#include "milcore.h"
#include "DynArray.h"
#include "KeyframeInterpolation.h"
#include "WPF.h"

class CMilKeyframeAnimationDuce;

class CMilKeyframeSequence
{
public:
    DECLARE_PROCESS_HEAP_DELETE
    // A keyframe (10240's Sequence::Keyframe, its Input and the Interpolation into it from the one before).
    struct Keyframe
    {
        int time;                       // milliseconds
        bool fExpression;               // the value is the owner's expression iExpression's (ExpressionInput)
        bool fStartingValue;            // 19041 StartingValueKeyframeValue (sampled from target on start)
        UINT iExpression;
        double rgValue[4];              // else this constant (ConstantInput)
        UINT interpolation;             // MilKeyframeInterpolation
        float rgParameters[4];          // the interpolation's
    };

    // 10240's Animation::Flags (+252).
    enum Flags : UINT
    {
        Playing = 0x02,
        Started = 0x04,
        Completed = 0x10,
        TimeInitialized = 0x20,         // the first UpdateTime after a play counts no time
    };

    CMilKeyframeSequence(CMilKeyframeAnimationDuce *pOwner, UINT valueType)
        : m_pOwner(pOwner), m_valueType(valueType), m_flags(0), m_delay(0), m_delayElapsed(0), m_iterations(0),
          m_remaining(0), m_iteration(0), m_lastFraction(1.0f), m_direction(MilKeyframeDirection::Normal),
          m_space(KeyframeInterpolation::Linear), m_stopBehavior(0), m_sequenceFlags(0), m_duration(0), m_segment(0),
          m_segmentStart(0), m_segmentLength(0), m_position(0), m_end(0), m_fNewSegment(false), m_fReversed(false),
          m_fBackward(false), m_rgOutput()
    {
    }

    HRESULT SetKeyframeCount(UINT c);
    void SetKeyframeTime(UINT i, float seconds);
    void SetConstant(UINT i, const float *pValue, UINT cValue);
    void SetExpression(UINT i, UINT iExpression);
    void SetStartingValue(UINT i);
    // A MilKeyframeInterpolation and its parameters; false: none of them.
    bool SetInterpolation(UINT i, UINT interpolation, const float *rgParameters);
    // How values are combined (KeyframeInterpolation::Space).
    void SetSpace(UINT space) { m_space = space; }
    // 19041's iteration count (1: once; below 0: for ever; else its last iteration may be a part of one).
    void SetIterationCount(float count);
    void SetDirection(UINT direction) { m_direction = direction; }
    bool IsDriven() const { return m_direction == MilKeyframeDirection::Driven; }
    void SetBackward(bool fBackward) { m_fBackward = fBackward; }
    HRESULT SetInitialDelay(float seconds);
    void SetIterations(int iterations) { m_iterations = iterations; }
    void SetStopBehavior(UINT stopBehavior) { m_stopBehavior = stopBehavior; }

    HRESULT Play();
    void Pause();
    HRESULT Reset(bool fApply);
    void UpdateTime(int ms);
    void Calculate();
    HRESULT Commit();

    // A driven one's time: the progress over its keyframes.
    void SetDrivenProgress(float progress);
    // 19041's seeks of one that started: to a time (the delay first), or to a progress over the keyframes (forth and
    // back when it alternates), with the delay or without. The latter gives whether the value shows now, even in the
    // delay.
    void SeekTime(float seconds);
    bool SeekProgress(float progress, bool fWithDelay);

    bool IsStarted() const { return (m_flags & Started) != 0; }
    bool IsCompleted() const { return (m_flags & Completed) != 0; }
    bool IsWaiting() const { return IsStarted() && m_delayElapsed < m_delay; }

    // 10240's Math::Round: half away from zero, as a whole number.
    static int Round(float value);
    // The cubic Bezier curve through (0, 0), (x1, y1), (x2, y2), (1, 1) at x = progress (10240's
    // CubicBezierInterpolation::Compute without its Combine).
    static double CubicBezierY(float progress, const float *rgBezier);

private:
    // The Sequence (10240's +16 keyframes, +240 segment, +244 flags, +248 duration, +252 start, +256 length).
    enum SequenceFlags : UINT
    {
        SequenceStarted = 0x01,
        SequenceRunning = 0x02,
        SequenceUnsorted = 0x04,
    };
    HRESULT GetValue(const Keyframe &keyframe, double *pValue) const;
    void SortKeyframes();
    HRESULT SequencePlay();
    void PrepareIteration(int iteration);
    void ConfigureTimer();
    bool IsTimerEnded() const;
    void SequenceStop();
    void SequenceCalculate();

public:
    CMilKeyframeAnimationDuce *m_pOwner;    // the owner holds this
    UINT m_valueType;                       // MilExpressionType: a scalar or a vector
    DynArray<Keyframe, 0> m_keyframes;
    UINT m_flags;
    int m_delay;                            // ms
    int m_delayElapsed;
    int m_iterations;                       // repeats after the first run; negative: for ever
    int m_remaining;
    int m_iteration;                        // 19041 (+0x1FC): the running one's index
    float m_lastFraction;                   // 19041 (+0x208): how much of the last iteration runs
    UINT m_direction;                       // MilKeyframeDirection
    UINT m_space;                           // KeyframeInterpolation::Space
    UINT m_stopBehavior;                    // MilKeyframeStopBehavior
    UINT m_sequenceFlags;
    int m_duration;                         // the last keyframe's time after the first's
    UINT m_segment;
    int m_segmentStart;
    int m_segmentLength;
    int m_position;                         // the timer: ms since the first keyframe's time
    int m_end;                              // where the iteration ends, m_duration or less
    bool m_fNewSegment;                     // the segment is of an earlier position
    bool m_fReversed;                       // the iteration goes from the last keyframe to the first
    bool m_fBackward;                       // a negative playback rate: the time goes back
    double m_rgOutput[4];
};
