#pragma once

// docs/CD3DUseContextGuard.md: a scope in which the resources a device uses count as used together (the device's
// CD3DResourceManager use context).

#include "dwmcore.h"

class CD3DDeviceLevel1;

class CD3DUseContextGuard
{
public:
    explicit CD3DUseContextGuard(CD3DDeviceLevel1 &device);
    ~CD3DUseContextGuard();

private:
    CD3DDeviceLevel1 *m_pDevice;    // +0x00
    UINT m_uDepth;                  // +0x08 the depth this guard entered
};
static_assert(sizeof(CD3DUseContextGuard) == 16, "CD3DUseContextGuard layout");
