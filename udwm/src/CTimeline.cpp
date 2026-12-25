#include "CTimeline.h"
#include "CDesktopManager.h"

// The shared body of the three CTimeline<T>::GetCurrentValue instantiations (0x7FF72FAB16C, 0x7FF72FC0A34,
// 0x7FF72FDC868). The elapsed time is not clamped.
double GetTimelineProgress(const CTimelineBase *pTimeline, int easing)
{
    if (pTimeline->m_fZeroDuration)
        return 0.0;

    double duration = pTimeline->m_duration;
    double elapsed = duration;
    pTimeline->GetTimelineOffset(CDesktopManager::GetGlobalTime(), &elapsed);

    switch (easing)
    {
    case 0:
        return elapsed / duration;
    case 1:
        return sqrt(elapsed / duration);
    case 2:
        return elapsed * elapsed / (duration * duration);
    case 3:
        return 1.0 - sqrt(1.0 - elapsed / duration);
    default:
        return 0.0;
    }
}
