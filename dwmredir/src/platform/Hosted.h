#pragma once

// PORT10: hosted mode, dwmredir's side (docs/win10-plan.md, Phase 3; dwm.exe's side is dwm/src/platform/Hosted.cpp).
// `dwm.exe --hosted` gets its window stream from an observer, with no redirection surfaces: a window's sprite has a size
// but a null HLSURF.

namespace Hosted
{
// "--hosted" on the process's command line.
bool IsHosted();
}
