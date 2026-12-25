#pragma once

// docs/CHwVidMemTextureManager.md: a video-memory texture filled from a CPU-written (dynamic) surface: lock the
// system-memory surface, write it, unlock, then copy it to the texture on the GPU.

#include "dwmcore.h"
#include <d3d10_1.h>

class CD3DDeviceLevel1;
class CD3DSurface;
class CD3DVidMemOnlyTexture;
struct LOCKED_RECT;

// The number of mip levels of a realization (guess: names; only one level is ever made).
enum TextureMipMapLevel
{
    TMML_One = 1,
    TMML_All = 2,
};

class CHwVidMemTextureManager
{
public:
    CHwVidMemTextureManager();
    ~CHwVidMemTextureManager();

    bool HasRealizationParameters() const;
    void SetRealizationParameters(CD3DDeviceLevel1 *pDevice, DXGI_FORMAT format, UINT width, UINT height,
                                  TextureMipMapLevel mipLevels);
    void PrepareForNewRealization();
    HRESULT ReCreateAndLockSysMemSurface(LOCKED_RECT *pLocked);
    void UnlockSysMemSurface();
    HRESULT PushBitsToVidMemTexture();

    CD3DVidMemOnlyTexture *GetVidMemTextureNoRef() const { return m_pVidMemTexture; }

private:
    void Initialize();
    void Destroy();
    void ComputeTextureDesc(DXGI_FORMAT format, UINT width, UINT height, TextureMipMapLevel mipLevels);

public:
    CD3DDeviceLevel1 *m_pDevice;                // +0x00
    CD3DSurface *m_pSysMemSurface;              // +0x08
    CD3DVidMemOnlyTexture *m_pVidMemTexture;    // +0x10
    D3D10_TEXTURE2D_DESC m_desc;                // +0x18 the video-memory texture's
    UINT m_uReserved44;                         // +0x44 zeroed, not used
};
static_assert(offsetof(CHwVidMemTextureManager, m_desc) == 0x18, "CHwVidMemTextureManager layout");
static_assert(sizeof(CHwVidMemTextureManager) == 0x48, "CHwVidMemTextureManager layout");
