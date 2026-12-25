#pragma once

// PORT10: the DWM's product-policy checks on 10240 (docs/win10-plan.md, Phase 3).
//
// udwm asks the licensing service for six DWM features (CDesktopManager::IsFeatureEnabled, SLGetHelper). Windows 10
// made composition and thumbnails part of every edition: 10240's product policy (ProductOptions\ProductPolicy, read on
// the VM) has no Microsoft-Windows-DesktopWindowManager-Core-CompositionAllowed or -ThumbnailsAllowed value, and
// 10240's own DWM asks for none of these values. On Windows 7 a missing value means "not licensed"; on 10240 the two
// that Windows 10 dropped mean "allowed". Values that exist (Transparency, AnimatedTransitions, LivePreview, Flip3d on
// 10240) are read as before, on every OS.

#include <windows.h>

namespace Licensing
{
// True when pszName is a feature 10240's policy no longer carries, it is absent from the policy, and the OS is not
// Windows 7.
bool IsDroppedFeatureAllowed(const WCHAR *pszName);
}
