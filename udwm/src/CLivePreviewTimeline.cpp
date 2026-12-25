#include "CLivePreviewTimeline.h"

// 0x7FF72FB5CAC CLivePreviewTimeline::CLivePreviewTimeline
// Zero duration, so the timeline starts out finished. m_kind and m_base are left to the zeroed allocation
// and are set by the first RestartTimeline.
CLivePreviewTimeline::CLivePreviewTimeline()
    : CTimeline<double>(0.0, 0.0, 1.0, 0)
{
}

// 0x7FF72FBFB74 CLivePreviewTimeline::~CLivePreviewTimeline
CLivePreviewTimeline::~CLivePreviewTimeline()
{
}

// 0x7FF72FC09D4 CLivePreviewTimeline::GetCurrentOpacity
double CLivePreviewTimeline::GetCurrentOpacity()
{
    if (IsFinished())
        return m_kind == LivePreviewAnimation::NormalToGlass ? 0.0 : 1.0;

    double progress = GetCurrentValue();
    if (m_kind == LivePreviewAnimation::NormalToGlass)
        return (1.0 - progress) * m_base;
    if (m_kind == LivePreviewAnimation::GlassToNormal)
        return (1.0 - m_base) * progress + m_base;
    return 1.0;
}

// 0x7FF72FC0AA8 CLivePreviewTimeline::RestartTimeline
// When a fade is still running, the new one starts from the opacity reached and its duration is scaled by
// the remaining distance. An unknown kind returns E_FAIL but still restarts.
HRESULT CLivePreviewTimeline::RestartTimeline(LivePreviewAnimation::Enum kind, double duration)
{
    HRESULT hr = S_OK;
    double newDuration = duration;
    m_kind = kind;

    if (!IsFinished() && fabsf((float)GetCurrentValue()) >= c_flTimelineEpsilon)
    {
        double progress = GetCurrentValue();
        if (m_kind == LivePreviewAnimation::NormalToGlass)
        {
            m_base = (1.0 - m_base) * progress + m_base;
            newDuration = m_base * duration;
        }
        else if (m_kind == LivePreviewAnimation::GlassToNormal)
        {
            m_base = (1.0 - progress) * m_base;
            newDuration = (1.0 - m_base) * duration;
        }
        else
        {
            hr = E_FAIL;
        }
    }
    else if (m_kind == LivePreviewAnimation::NormalToGlass)
    {
        m_base = 1.0;
    }
    else if (m_kind == LivePreviewAnimation::GlassToNormal)
    {
        m_base = 0.0;
    }
    else
    {
        hr = E_FAIL;
    }

    Restart(newDuration);
    return hr;
}
