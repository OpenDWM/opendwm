#pragma once

#include "CTimeline.h"

namespace LivePreviewAnimation
{
    enum Enum
    {
        FlippedHide = 1,    // CTopLevelWindow: hide the window now (it is under the peeked one)
        FlippedShow = 2,    // CTopLevelWindow: show the window again once the peek fade has finished
        NormalToGlass = 3,  // fade the windows out (opacity m_base -> 0)
        GlassToNormal = 4,  // fade them back in (opacity m_base -> 1)
    };
}

// docs/CLivePreviewTimeline.md: the Aero Peek cross-fade, a linear 0..1 CTimeline<double> whose progress is
// turned into an opacity. m_base carries the opacity reached so a running fade can be reversed smoothly.
class CLivePreviewTimeline : public CTimeline<double>
{
public:
    CLivePreviewTimeline();
    ~CLivePreviewTimeline() override;

    double GetCurrentOpacity();
    HRESULT RestartTimeline(LivePreviewAnimation::Enum kind, double duration);

    LivePreviewAnimation::Enum m_kind;  // +0x40
    double m_base;                      // +0x48
};
static_assert(offsetof(CLivePreviewTimeline, m_kind) == 0x40, "CLivePreviewTimeline layout");
static_assert(sizeof(CLivePreviewTimeline) == 0x50, "CLivePreviewTimeline layout");
