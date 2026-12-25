#pragma once

// docs/CHwDestinationTexturePool.md: the pool of destination textures of a device (CHwSurfaceRenderTargetSharedData
// +0x20). Textures come back through UnusedNotification; at most 4 unused ones are kept. The pool lives until the
// device has released it and every texture it issued has come back.

#include "CMILPoolResource.h"

class CD3DDeviceLevel1;
class CHwDestinationTexture;

class CHwDestinationTexturePool : public IMILPoolManager
{
public:
    static HRESULT Create(CD3DDeviceLevel1 *pDevice, CHwDestinationTexturePool **ppPool);

    // Vtable 0x7FF4E179988.
    void UnusedNotification(CMILPoolResource *pUnused) override;
    void UnusableNotification(CMILPoolResource *) override {}   // (folded: 0x7FF4E0B44CC)

    HRESULT GetHwDestinationTexture(CHwDestinationTexture **ppTexture);
    void Release();
    // OpenDWM: deletes the textures unused for ms milliseconds; false when no unused one is left.
    bool ReleaseUnused(DWORD ms);

    DECLARE_PROCESS_HEAP_DELETE

    explicit CHwDestinationTexturePool(CD3DDeviceLevel1 *pDevice);  // use Create

private:
    ~CHwDestinationTexturePool();

    void AddToUnused(CHwDestinationTexture *pTexture);
    void RemoveFromUnused(CHwDestinationTexture **ppTexture);
    void DeleteOldestUnused();

public:
    CD3DDeviceLevel1 *m_pDevice;    // +0x08
    LIST_ENTRY m_unused;            // +0x10 the unused textures (newest first)
    UINT m_cUnused;                 // +0x20
    int m_cOutstanding;             // +0x24 textures in use; the device's reference is the -1 -> 0 step
};
static_assert(offsetof(CHwDestinationTexturePool, m_unused) == 0x10, "CHwDestinationTexturePool layout");
static_assert(sizeof(CHwDestinationTexturePool) == 0x28, "CHwDestinationTexturePool layout");
