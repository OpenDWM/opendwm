#pragma once

// PORT10: the kernel's numbers of the window attributes (docs/win10-plan.md section 6, 2026-11-14).
//
// Dwm{Get,Set}WindowAttribute hand win32k a window composition attribute (WCA_*), and win32k numbers those by build:
// Windows 10 removed Windows 7's Flip3D policy, so every later attribute moved down by one, and added its own (cloak,
// accent policy, ...). Windows 7's numbers on a later build reach other attributes: "disallow peek" was the cloak.
//
// Windows 7 keeps the original's function (DWMWA_To_WCS). A later build is a table, platform/Attributes<build>.inl:
// one row per DWMWINDOWATTRIBUTE that build's own dwmapi.dll maps, with the number it maps it to. Attributes.cpp lists
// each table with the builds it covers. A build without a table has none: every attribute is then E_INVALIDARG, as an
// unmapped one is, because a guessed number sets another attribute.

#include <windows.h>

namespace Platform
{
// The running build's number for a DWMWINDOWATTRIBUTE; false for one that build's dwmapi does not map.
bool WindowAttributeToKernel(DWORD dwAttribute, DWORD *pdwKernelAttribute);
}
