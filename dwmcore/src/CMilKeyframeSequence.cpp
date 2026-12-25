// docs/CMilKeyframeSequence.md (OpenDWM; 10240's Components::Animations)

#include "CMilKeyframeSequence.h"

#include "CMilKeyframeAnimationDuce.h"
#include "Instrumentation.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace
{
namespace E = MilExpressionType;

// 10240's Sequence::CompareItems (0x180156A00): by time.
int __cdecl CompareKeyframes(const void *pA, const void *pB)
{
    int a = static_cast<const CMilKeyframeSequence::Keyframe *>(pA)->time;
    int b = static_cast<const CMilKeyframeSequence::Keyframe *>(pB)->time;
    return a < b ? -1 : a > b ? 1 : 0;
}
}

// 10240's Math::Round (0x180153AC0): a NaN goes the negative way (comiss, jb).
int CMilKeyframeSequence::Round(float value)
{
    double v = value;
    return static_cast<int>(!(value >= 0.0f) ? v - 0.5 : v + 0.5);
}

// 10240's Animation::ApiSetKeyframeCount (0x18015486C), Sequence::SetKeyframeCount (0x180157084).
HRESULT CMilKeyframeSequence::SetKeyframeCount(UINT c)
{
    Keyframe *pKeyframes = nullptr;
    HRESULT hr = m_keyframes.AddMultiple(c, &pKeyframes);
    if (FAILED(hr))
        return TraceHR(hr, 44501);
    memset(pKeyframes, 0, c * sizeof(Keyframe));
    return S_OK;
}

// CKeyframeAnimation::ProcessSetKeyframeData's time (0x180111270): rounded to milliseconds; the keyframes are sorted at
// the first play.
void CMilKeyframeSequence::SetKeyframeTime(UINT i, float seconds)
{
    m_keyframes[i].time = Round(seconds * 1000.0f);
    m_sequenceFlags |= SequenceUnsorted;
}

// 10240's Animation::ApiSetFloat (0x1801547D0) .. ApiSetVector4 (0x180154A88): a ConstantInput.
void CMilKeyframeSequence::SetConstant(UINT i, const float *pValue, UINT cValue)
{
    Keyframe &keyframe = m_keyframes[i];
    keyframe.fExpression = false;
    keyframe.fStartingValue = false;
    for (UINT j = 0; j < 4; ++j)
        keyframe.rgValue[j] = j < cValue ? pValue[j] : 0.0;
}

// 10240's Animation::ApiSetExpression (0x180154704): an ExpressionInput.
void CMilKeyframeSequence::SetExpression(UINT i, UINT iExpression)
{
    m_keyframes[i].fExpression = true;
    m_keyframes[i].fStartingValue = false;
    m_keyframes[i].iExpression = iExpression;
}

// 19041 KeyframeValue::CreateStartingValueKeyframeValue: value sampled from target on start.
void CMilKeyframeSequence::SetStartingValue(UINT i)
{
    m_keyframes[i].fExpression = false;
    m_keyframes[i].fStartingValue = true;
}

bool CMilKeyframeSequence::SetInterpolation(UINT i, UINT interpolation, const float *rgParameters)
{
    if (!KeyframeInterpolation::IsValid(interpolation))
        return false;
    m_keyframes[i].interpolation = interpolation;
    memcpy(m_keyframes[i].rgParameters, rgParameters, sizeof(m_keyframes[i].rgParameters));
    return true;
}

// 19041's CKeyframeAnimation::SetIterationInfo (0x1800ACA40).
void CMilKeyframeSequence::SetIterationCount(float count)
{
    m_iterations = 0;
    m_lastFraction = 1.0f;
    if (count < 0.0f)
    {
        m_iterations = -1;
    }
    else if (count > 0.0f)
    {
        m_iterations = static_cast<int>(ceilf(count)) - 1;
        const float fraction = count - floorf(count);
        if (fraction != 0.0f)
            m_lastFraction = fraction;
    }
}

// 10240's Animation::ApiSetInitialDelay (0x1801108E8).
HRESULT CMilKeyframeSequence::SetInitialDelay(float seconds)
{
    int ms = Round(seconds * 1000.0f);
    if (ms < 0)
        return TraceHR(E_INVALIDARG, 44502);
    m_delay = ms;
    m_delayElapsed = 0;
    return S_OK;
}

// A keyframe's value: its constant, or its expression's floats as the animation's type (10240's ConstantInput::GetValue
// 0x18009BB20, ExpressionInput::GetValue 0x180157760).
HRESULT CMilKeyframeSequence::GetValue(const Keyframe &keyframe, double *pValue) const
{
    if (keyframe.fStartingValue)
    {
        float rgf[4] = {};
        m_pOwner->GetStartingValue(rgf);
        UINT c = GetExpressionTypeChannelCount(m_valueType);
        for (UINT i = 0; i < 4; ++i)
            pValue[i] = i < c ? rgf[i] : 0.0;
        return S_OK;
    }
    if (!keyframe.fExpression)
    {
        memcpy(pValue, keyframe.rgValue, sizeof(keyframe.rgValue));
        return S_OK;
    }
    float rgf[4] = {};
    HRESULT hr = m_pOwner->ProcessInnerExpression(keyframe.iExpression, rgf);
    if (FAILED(hr))
        return hr;
    UINT c = GetExpressionTypeChannelCount(m_valueType);
    for (UINT i = 0; i < 4; ++i)
        pValue[i] = i < c ? rgf[i] : 0.0;
    return S_OK;
}

void CMilKeyframeSequence::SortKeyframes()
{
    if (!(m_sequenceFlags & SequenceUnsorted))
        return;
    UINT c = m_keyframes.GetCount();
    qsort(m_keyframes.GetDataBuffer(), c, sizeof(Keyframe), CompareKeyframes);
    m_sequenceFlags &= ~SequenceUnsorted;
    m_duration = c >= 2 ? m_keyframes[c - 1].time - m_keyframes[0].time : 0;
}

// 19041's CKeyframeAnimation::PrepareSequenceForIteration (0x1800ACC1C): which way the iteration goes, and where it ends.
void CMilKeyframeSequence::PrepareIteration(int iteration)
{
    m_iteration = iteration;
    m_fReversed = m_direction == MilKeyframeDirection::Reverse ||
                  (m_direction == MilKeyframeDirection::Alternate && (iteration & 1)) ||
                  (m_direction == MilKeyframeDirection::AlternateReverse && !(iteration & 1));
    m_end = m_duration;
    if (iteration == m_iterations && m_lastFraction != 1.0f)
        m_end = static_cast<int>(static_cast<float>(m_duration) * m_lastFraction);
    ConfigureTimer();
}

// 19041's KeyframeSequence::ConfigureTimer (0x1800AC81C): at the start; 10240's timer begins at the first keyframe's
// time.
void CMilKeyframeSequence::ConfigureTimer()
{
    m_position = m_keyframes.GetCount() ? -m_keyframes[0].time : 0;
    m_fNewSegment = true;
}

// 19041's Timer::GetIsComplete (0x1800AC414).
bool CMilKeyframeSequence::IsTimerEnded() const
{
    return m_position >= m_end + (m_fBackward ? 1 : 0) || (m_fBackward && m_position <= 0);
}

// 10240's Sequence::Play (0x180156BBC): the first play sorts the keyframes (qsort, as 10240's) and makes the timer.
HRESULT CMilKeyframeSequence::SequencePlay()
{
    if (!(m_sequenceFlags & SequenceStarted))
    {
        SortKeyframes();
        PrepareIteration(0);
    }
    m_sequenceFlags |= SequenceStarted | SequenceRunning;
    return S_OK;
}

// 10240's Sequence::Stop (0x1801572B0): the timer released.
void CMilKeyframeSequence::SequenceStop()
{
    m_sequenceFlags &= ~(SequenceStarted | SequenceRunning);
}

// 10240's Sequence::Calculate (0x1801565C4), 19041's KeyframeSequence::Calculate (0x1800ABD00): the segment the timer is
// in (the first keyframe's value before it, the last one's after it), and the value between its keyframes by the later
// one's interpolation. A keyframe whose value cannot be had leaves the output as it was; one alone in its segment, 0.
void CMilKeyframeSequence::SequenceCalculate()
{
    const UINT c = m_keyframes.GetCount();
    int position = m_position < 0 ? 0 : m_position > m_end ? m_end : m_position;
    if (m_fReversed)
        position = m_duration - position;
    const int inSegment = position - m_segmentStart;
    if (m_fNewSegment || IsTimerEnded() || m_position < 0 || inSegment < 0 || inSegment > m_segmentLength)
    {
        m_segment = 0;
        m_segmentStart = 0;
        m_segmentLength = 0;
        if (position >= m_duration && (m_duration > 0 || m_position >= 0))
        {
            m_segment = c - 1;
            m_segmentStart = m_duration;
        }
        else if (position > 0)
        {
            int first = m_keyframes[0].time;
            for (UINT i = 0; i + 1 < c; ++i)
            {
                if (m_keyframes[i + 1].time > first + position)
                {
                    m_segment = i;
                    m_segmentStart = m_keyframes[i].time - first;
                    m_segmentLength = m_keyframes[i + 1].time - m_keyframes[i].time;
                    break;
                }
            }
        }
        m_fNewSegment = false;
    }

    // At either end only a step's single frames make a difference.
    double rgOutput[4] = {};
    const UINT iB = m_segment + 1 < c ? m_segment + 1 : m_segment;
    const Keyframe &next = m_keyframes[iB];
    if (!iB || (m_segmentLength <= 0 && next.interpolation != MilKeyframeInterpolation::Step))
    {
        GetValue(m_keyframes[m_segment], rgOutput);
    }
    else
    {
        double rgA[4], rgB[4];
        if (FAILED(GetValue(m_keyframes[iB - 1], rgA)) || FAILED(GetValue(next, rgB)))
            return;
        const float progress = m_segmentLength > 0
                                   ? static_cast<float>(position - m_segmentStart) / static_cast<float>(m_segmentLength)
                                   : iB == m_segment ? 1.0f : 0.0f;
        KeyframeInterpolation::Combine(m_space,
                                       KeyframeInterpolation::Ease(next.interpolation, next.rgParameters, progress), rgA,
                                       rgB, rgOutput);
    }
    if (IsTimerEnded())
        m_sequenceFlags &= ~SequenceRunning;
    memcpy(m_rgOutput, rgOutput, sizeof(rgOutput));
}

// 10240's Animation::ApiPlay (0x180154248): from the start (the owner hears 4, started), or on from a pause.
HRESULT CMilKeyframeSequence::Play()
{
    if (m_flags & Started)
    {
        if (m_flags & (Playing | Completed))
            return S_OK;
        m_flags |= Playing;
        return SequencePlay();
    }
    HRESULT hr = SequencePlay();
    if (FAILED(hr))
    {
        Reset(false);
        return hr;
    }
    m_flags = (m_flags & ~(Completed | TimeInitialized)) | Playing | Started;
    m_remaining = m_iterations;
    m_pOwner->OnAnimationEvent(MilExpressionEvent::Started);     // OnAnimationStart: no result
    return S_OK;
}

// 10240's Animation::ApiPause (0x1801541DC).
void CMilKeyframeSequence::Pause()
{
    if ((m_flags & Started) && (m_flags & Playing))
    {
        m_flags &= ~Playing;
        m_sequenceFlags &= ~SequenceRunning;
    }
}

// 10240's Animation::ApiReset (0x180154394): one that started, applied, gives the owner its value at the stop behavior's
// time (the initial, the final or the current one) first. Then it stops, and the owner hears 2, stopped.
HRESULT CMilKeyframeSequence::Reset(bool fApply)
{
    HRESULT hr = S_OK;
    if (m_flags & Started)
    {
        if (fApply)
        {
            if (m_stopBehavior == MilKeyframeStopBehavior::SetToInitialValue)
            {
                PrepareIteration(0);
            }
            else if (m_stopBehavior == MilKeyframeStopBehavior::SetToFinalValue)
            {
                // The iteration before the last, in 19041 too (0x1800A9CDC): an alternating animation's direction is its.
                PrepareIteration(m_iterations >= 1 ? m_iterations - 1 : 0);
                m_position = m_duration;
            }
            SequenceCalculate();
            hr = Commit();
        }
        // A failed commit leaves the sequence started, as 10240's does: the next play goes on from where it was.
        if (SUCCEEDED(hr) && (m_sequenceFlags & SequenceStarted))
            SequenceStop();
    }
    m_flags &= ~(Playing | Started | Completed | TimeInitialized);
    m_delayElapsed = 0;
    if (SUCCEEDED(hr))
        m_pOwner->OnAnimationEvent(MilExpressionEvent::Stopped);  // OnAnimationReset: no result
    return hr;
}

// 10240's Animation::UpdateTime (0x180155A94): while it plays, the delay first, then the timer. The first update after a
// play counts no time.
void CMilKeyframeSequence::UpdateTime(int ms)
{
    if (!(m_flags & Playing))
        return;
    if (!(m_flags & TimeInitialized))
    {
        ms = 0;
        m_flags |= TimeInitialized;
    }
    if (m_delayElapsed < m_delay)
    {
        int step = m_delay - m_delayElapsed;
        if (ms < step)
            step = ms;
        m_delayElapsed += step;
        ms -= step;
    }
    if (m_sequenceFlags & SequenceRunning)
        m_position += ms;
}

void CMilKeyframeSequence::SetDrivenProgress(float progress)
{
    SortKeyframes();
    PrepareIteration(0);
    m_position = Round(progress * static_cast<float>(m_duration));
}

// 19041's CKeyframeAnimation::TimeSeek (0x1800A9BD8).
void CMilKeyframeSequence::SeekTime(float seconds)
{
    if (!(seconds >= 0.0f) || !IsStarted() || IsCompleted())
        return;
    double ms = seconds * 1000.0;
    m_delayElapsed = ms < m_delay ? static_cast<int>(ms) : m_delay;
    ms -= m_delayElapsed;
    int iteration = m_duration > 0 && ms > 0.0 ? static_cast<int>(ms / m_duration) : 0;
    if (m_iterations >= 0)
    {
        if (iteration > m_iterations)
            iteration = m_iterations;
        m_remaining = m_iterations - iteration;
    }
    PrepareIteration(iteration);
    m_position = static_cast<int>(ms - static_cast<double>(iteration) * m_duration);
    m_sequenceFlags |= SequenceRunning;
}

// 19041's CKeyframeAnimation::ProgressSeek (0x1801D167C).
bool CMilKeyframeSequence::SeekProgress(float progress, bool fWithDelay)
{
    if (!IsStarted() || IsCompleted())
        return false;
    int iteration = 0;
    const bool fAlternates =
        m_direction == MilKeyframeDirection::Alternate || m_direction == MilKeyframeDirection::AlternateReverse;
    if (fAlternates && m_iterations > 0)
    {
        if (progress >= 0.5f)
        {
            iteration = 1;
            m_remaining = m_iterations - 1;
            progress -= 0.5f;
        }
        progress *= 2.0f;
    }
    PrepareIteration(iteration);
    m_sequenceFlags |= SequenceRunning;
    if (!fWithDelay || !m_delay)
    {
        m_position = static_cast<int>(static_cast<float>(m_duration) * progress);
        return true;
    }
    const float ms = (static_cast<float>(m_duration) + static_cast<float>(m_delay)) * progress;
    const bool fWasWaiting = m_delayElapsed < m_delay;
    m_delayElapsed = ms > m_delay ? m_delay : static_cast<int>(ms);
    m_position = static_cast<int>(ms) - m_delayElapsed;
    return !fWasWaiting;
}

// 10240's Animation::Calculate (0x180154BAC): the value; at the end, another iteration (iterations left, or for ever),
// else completed (the owner hears 1). A driven one goes on: its driver may repeat (19041's CKeyframeAnimation::Calculate
// 0x1800AC244). As in 19041, a long frame may pass several iterations.
void CMilKeyframeSequence::Calculate()
{
    if (!(m_flags & Playing))
        return;
    SequenceCalculate();
    if (!(m_sequenceFlags & SequenceStarted) || !IsTimerEnded() || IsDriven())
        return;
    if (m_remaining == 0)
    {
        m_flags &= ~Playing;
        m_flags |= Completed;
        m_pOwner->OnAnimationEvent(MilExpressionEvent::Completed);
        return;
    }
    // The time past the end is the next iteration's.
    int over = m_position < 0 ? m_position : m_position > m_end ? m_position - m_end : 0;
    int c = 1;
    if (m_duration > 0)
    {
        if (m_fBackward && over <= 0)
        {
            c += -over / m_duration;
            over = over % m_duration + m_duration;
        }
        else if (over > m_duration)
        {
            c += (over - 1) / m_duration;
            over = (over - 1) % m_duration + 1;
        }
    }
    if (m_remaining > 0)
    {
        if (c > m_remaining)
        {
            m_remaining = 0;            // completed at the next frame
            return;
        }
        m_remaining -= c;
    }
    PrepareIteration(m_iteration + c);
    m_sequenceFlags |= SequenceRunning;
    m_position += over;
}

// 10240's Animation::Commit (0x180154E4C): the value, as the animation's type, to the owner.
HRESULT CMilKeyframeSequence::Commit()
{
    float rgf[4];
    for (UINT i = 0; i < 4; ++i)
        rgf[i] = static_cast<float>(m_rgOutput[i]);
    return m_pOwner->PushValue(m_valueType, rgf);
}
