#pragma once

// PORT10: the seven colorization parameters as Windows 10's callers of DwmpGet/SetColorizationParameters (#127, #131) mean
// them (docs/Globals.md section 8.1): the last two are EnableWindowColorization and ColorizationGlassAttribute, not
// Windows 7's reflection intensity and opaque blend. They are kept in the calling user's registry.

#include <windows.h>

namespace Platform
{
HRESULT ReadCallerColorization(DWORD *pParams);
HRESULT PersistCallerColorization(const DWORD *pParams);
}
