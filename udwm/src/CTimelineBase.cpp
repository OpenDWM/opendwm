#include "CTimelineBase.h"
#include "CDesktopManager.h"

// 0x7FF72FAAFF0 CTimelineBase::CTimelineBase
CTimelineBase::CTimelineBase(double duration)
{
    Restart(duration);
}

// 0x7FF72FAAF90 CTimelineBase::Restart
void CTimelineBase::Restart(double duration)
{
    m_startTime = CDesktopManager::GetGlobalTime();
    m_duration = duration;
    m_fZeroDuration = fabsf((float)duration) < c_flTimelineEpsilon;
}

// 0x7FF72FAB0E0 CTimelineBase::IsFinished
// Also true before the start time.
bool CTimelineBase::IsFinished() const
{
    return !GetTimelineOffset(CDesktopManager::GetGlobalTime(), nullptr);
}

// 0x7FF72FAB108 CTimelineBase::GetTimelineOffset
// *pOffset = now - start. Returns whether the timeline is running, the end point (within epsilon) included.
bool CTimelineBase::GetTimelineOffset(double now, double *pOffset) const
{
    double offset = now - m_startTime;
    if (pOffset)
        *pOffset = offset;

    if (offset > 0.0 || fabsf((float)offset) < c_flTimelineEpsilon)
    {
        if (m_duration > offset)
            return true;

        float duration = (float)m_duration;
        float divisor = duration == 0.0f ? 1.0f : duration;
        if (fabsf(((float)offset - duration) / divisor) < c_flTimelineEpsilon)
            return true;
    }
    return false;
}
