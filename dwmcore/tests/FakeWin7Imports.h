#pragma once

// The host tests' fakes of the Windows 7-only imports (FakeWin7Imports.cpp).

#include "PrivateImports.h"

struct FakeWin7Imports
{
    volatile LONG cSetSwapChainStats;
    UINT64 lastSwapChain;
    SFMDX_SWAPCHAIN_STATS lastStats;
    volatile LONG cSetUpdatedId;
    UINT compositionId;
    UINT adaptersUniqueness;
    ULONG displayUniqueness;
};

extern FakeWin7Imports g_fakeWin7Imports;

// PORT10: binds the fakes above into the platform layer's Windows 7 slots (main calls it first).
void BindPlatformFakes();
