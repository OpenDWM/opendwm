#pragma once

// docs/CDirect3DCaps.md: the limits of a D3D10.1 device that the composition engine uses, derived from the feature
// level (D3D9-style names; the fields that are constant for every D3D10 device are only zeroed or set to 1). Embedded
// in CD3DDeviceLevel1 at +0x11C0.

#include "dwmcore.h"
#include <d3d10_1.h>

class CDirect3DCaps
{
public:
    CDirect3DCaps();

    HRESULT Initialize(LUID luid, ID3D10Device1 *pDevice);

    LUID m_luid;                        // +0x00 the adapter
    UINT m_uVertexShaderVersion;        // +0x08 2 for feature level 9.x, 4 for 10.x (guess: shader model)
    UINT m_uPixelShaderVersion;         // +0x0C the same
    UINT m_uReserved10;                 // +0x10 zero
    UINT m_featureLevel;                // +0x14 D3D10_FEATURE_LEVEL1
    UINT m_fCap18;                      // +0x18 1 (tier 2 needs it)
    UINT m_fCap1C;                      // +0x1C 1
    UINT m_fCap20;                      // +0x20 1 (CHwRenderStateManager::Create's third argument)
    UINT m_cMaxTextureStages;           // +0x24 8 from feature level 9.1 (HwCaps needs 2, tier 2 needs 4)
    UINT m_cMaxSimultaneousTextures;    // +0x28 8 from feature level 9.1 (HwCaps needs 2)
    UINT m_uMaxTextureWidth;            // +0x2C 2048 (9.1, 9.2; 4096 when a 2100-texel texture can be made), 4096
    UINT m_uMaxTextureHeight;           // +0x30   (9.3), 8192 (10.x)
    UINT m_uReserved34;
    UINT64 m_cMaxPrimitives;            // +0x38 0xFFFF (9.1, 9.2), 0xFFFFF (9.3), 0x55555555 (10.x) (guess)
    UINT m_fCap40;                      // +0x40 zero; HwCaps fails when set without m_fCap44
    UINT m_fCap44;                      // +0x44 zero
    UINT m_fCap48;                      // +0x48 zero; HwCaps fails when set
    UINT m_fCap4C;                      // +0x4C zero; with m_fCap50, selects the device's tier 4 or 5
    UINT m_fCap50;                      // +0x50 zero
};
static_assert(offsetof(CDirect3DCaps, m_cMaxPrimitives) == 0x38, "CDirect3DCaps layout");
static_assert(offsetof(CDirect3DCaps, m_fCap50) == 0x50, "CDirect3DCaps layout");
static_assert(sizeof(CDirect3DCaps) == 0x58, "CDirect3DCaps layout");
