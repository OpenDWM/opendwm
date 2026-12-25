#pragma once

// docs/CHwSolidColorTextureSourcePool.md: the solid-colour texture sources of a device
// (CHwSurfaceRenderTargetSharedData +0xF38): a bump allocator of 1x1 colour textures, reset for each primitive
// (ResetUsage), growing when a primitive needs more.

#include "DynArray.h"

class CD3DDeviceLevel1;
class CHwSolidColorTextureSource;

class CHwSolidColorTextureSourcePool
{
public:
    CHwSolidColorTextureSourcePool();
    ~CHwSolidColorTextureSourcePool();

    HRESULT Init(CD3DDeviceLevel1 *pDevice);
    HRESULT RetrieveTexture(const D3DCOLORVALUE &color, CHwSolidColorTextureSource **ppSource);

    // Inlined in the binary (CHwSurfaceRenderTargetSharedData::ResetPerPrimitiveResourceUsage).
    void ResetUsage() { m_cUsed = 0; }

private:
    HRESULT AddTexture();

    DynArray<CHwSolidColorTextureSource *> m_rgpSources;    // +0x00 AddRef'd
    CD3DDeviceLevel1 *m_pDevice;                            // +0x20
    UINT m_cUsed;                                           // +0x28 the sources handed out since ResetUsage
};
static_assert(sizeof(CHwSolidColorTextureSourcePool) == 0x30, "CHwSolidColorTextureSourcePool layout");
