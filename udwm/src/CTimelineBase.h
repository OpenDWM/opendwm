#pragma once

#include "CBaseObject.h"

// docs/CTimelineBase.md: start time and duration on the desktop's global clock (seconds).
class CTimelineBase : public CBaseObject
{
public:
    explicit CTimelineBase(double duration);

    void Restart(double duration);
    bool IsFinished() const;
    bool GetTimelineOffset(double now, double *pOffset) const;

    double m_duration;      // +0x10
    double m_startTime;     // +0x18
    bool m_fZeroDuration;   // +0x20
};
static_assert(offsetof(CTimelineBase, m_fZeroDuration) == 0x20, "CTimelineBase layout");

// Threshold for the "is zero" tests on durations and offsets (single precision, 10 * FLT_EPSILON).
const float c_flTimelineEpsilon = 1.1920929e-6f;
