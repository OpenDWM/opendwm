#pragma once

// docs/CDwmCoreWinSqm.md: Customer Experience Improvement data; only the display driver's name and version.

#include "dwmcore.h"

class CDwmCoreWinSqm
{
public:
    static void RecordDisplayDriverName();
};

bool WinSqmIsOptedIn_CachedInDwm();
