// docs/CD3DUseContextGuard.md

#include "CD3DUseContextGuard.h"
#include "CD3DDeviceLevel1.h"

// 0x7FF4E0BB5BC CD3DUseContextGuard::CD3DUseContextGuard
CD3DUseContextGuard::CD3DUseContextGuard(CD3DDeviceLevel1 &device) : m_pDevice(&device)
{
    m_uDepth = device.GetResourceManager()->EnterUseContext();
}

// 0x7FF4E0BC6CC CD3DUseContextGuard::~CD3DUseContextGuard
CD3DUseContextGuard::~CD3DUseContextGuard()
{
    m_pDevice->GetResourceManager()->ExitUseContext();
}
