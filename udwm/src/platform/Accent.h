#pragma once

// PORT10: the accent policy as udwm draws it (docs/accent-plan.md section 9).
//
// 19041 added accent state 4, acrylic (19041 udwm CAccentAcrylicBlurBehind: a XAML acrylic brush tinted with the
// policy's colour, over a blur of what is behind). OpenDWM draws it as state 3's Windows 7 glass, flags and colour
// unchanged, without state 3's environment map (decided by the user 2026-12-18; CTopLevelWindow::UpdateAccent), as it
// draws DirectComposition's acrylic (dwmcore CDrawingContext::DrawBackdropBlur). 10240 has no state 4: its udwm draws
// nothing for it (CTopLevelWindow::UpdateAccent 0x18002B248 tests state & ~4), so there the record gets none.

#include "dwmredir.h"

namespace Accent
{
// The policy dwmredir holds for a window, as the window's record keeps it (CWindowData::m_accent).
ACCENT_POLICY AsDrawn(const ACCENT_POLICY &policy);
}
