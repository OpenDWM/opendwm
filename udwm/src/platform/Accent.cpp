// PORT10: the accent policy as udwm draws it (Accent.h, docs/accent-plan.md section 9).

#include "platform/Accent.h"
#include "platform/Platform.h"
#include "CWindowData.h"

ACCENT_POLICY Accent::AsDrawn(const ACCENT_POLICY &policy)
{
    ACCENT_POLICY drawn = policy;
    if (drawn.dwState == ACCENT_STATE_ACRYLIC && Platform::GetOsBuild() < Platform::c_build19041)
        drawn.dwState = 0;      // none: 10240 draws nothing for state 4
    return drawn;
}
