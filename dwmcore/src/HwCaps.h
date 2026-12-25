#pragma once

// docs/HwCaps.md: whether a device's caps are good enough for the composition engine.

#include "CDirect3DCaps.h"

namespace HwCaps
{
    HRESULT CheckDeviceLevel1(const CDirect3DCaps &caps);
}
