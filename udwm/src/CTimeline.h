#pragma once

#include "CTimelineBase.h"

// docs/CTimeline.md: start + delta * ease(elapsed / duration). Easing: 0 linear, 1 sqrt, 2 quadratic,
// 3 1 - sqrt(1 - t); any other value (or a zero duration) yields the start value.
template <typename T>
class CTimeline : public CTimelineBase
{
public:
    CTimeline(double duration, T start, T delta, int easing)
        : CTimelineBase(duration), m_start(start), m_delta(delta), m_easing(easing)
    {
    }

    T GetCurrentValue() const;

    T m_start;      // +0x28
    T m_delta;      // +0x2C (+0x30 for double)
    int m_easing;   // +0x30 (+0x38 for double)
};
static_assert(sizeof(CTimeline<float>) == 0x38, "CTimeline<float> layout");
static_assert(sizeof(CTimeline<unsigned int>) == 0x38, "CTimeline<unsigned int> layout");
static_assert(offsetof(CTimeline<double>, m_easing) == 0x38, "CTimeline<double> layout");
static_assert(sizeof(CTimeline<double>) == 0x40, "CTimeline<double> layout");

// The eased progress for a timeline, computed in double.
double GetTimelineProgress(const CTimelineBase *pTimeline, int easing);

// 0x7FF72FAB16C CTimeline<float>::GetCurrentValue
// The curve and the multiply-add are computed in double, then rounded to float.
template <>
inline float CTimeline<float>::GetCurrentValue() const
{
    return (float)((double)m_delta * GetTimelineProgress(this, m_easing) + (double)m_start);
}

// 0x7FF72FC0A34 CTimeline<double>::GetCurrentValue
template <>
inline double CTimeline<double>::GetCurrentValue() const
{
    return GetTimelineProgress(this, m_easing) * m_delta + m_start;
}

// 0x7FF72FDC868 CTimeline<uint>::GetCurrentValue
// The start and delta are read as signed ints; the result is truncated toward zero.
template <>
inline unsigned int CTimeline<unsigned int>::GetCurrentValue() const
{
    return (unsigned int)(int)((double)(int)m_delta * GetTimelineProgress(this, m_easing) + (double)(int)m_start);
}
