#pragma once

// docs/CD3DTexture.md: a 2-D texture with its mip levels, and lazily made CD3DSurface views of them.

#include "CD3DResource.h"
#include <d3d10_1.h>

class CD3DSurface;

class CD3DTexture : public CD3DResource
{
public:
    // Vtable 0x7FF4E175BA8: AddRef, Release, the deleting destructor, IsValid, RequiresDelayedRelease (true: the GPU
    // may still sample it), ReleaseD3DResources, CheckD3DResidencyAndDestroy.
    bool RequiresDelayedRelease() const override { return true; }
    void ReleaseD3DResources() override;
    void CheckD3DResidencyAndDestroy() override;

    HRESULT GetD3DSurfaceLevel(UINT level, CD3DSurface **ppSurface);
    void GetTextureSize(UINT *puWidth, UINT *puHeight) const;

    ID3D10Texture2D *GetTextureNoRef() const { return m_pTexture; }
    const D3D10_TEXTURE2D_DESC &GetDesc() const { return m_desc; }

protected:
    CD3DTexture();
    ~CD3DTexture() override;

    HRESULT Init(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture);
    HRESULT InitResource(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture);

public:
    ID3D10Texture2D *m_pTexture;            // +0x50
    D3D10_TEXTURE2D_DESC m_desc;            // +0x58
    UINT m_cLevels;                         // +0x84 MipLevels (1..32)
    CD3DSurface **m_rgpSurfaceLevels;       // +0x88 m_cLevels entries, made by GetD3DSurfaceLevel
};
static_assert(offsetof(CD3DTexture, m_pTexture) == 0x50, "CD3DTexture layout");
static_assert(offsetof(CD3DTexture, m_desc) == 0x58, "CD3DTexture layout");
static_assert(offsetof(CD3DTexture, m_cLevels) == 0x84, "CD3DTexture layout");
static_assert(offsetof(CD3DTexture, m_rgpSurfaceLevels) == 0x88, "CD3DTexture layout");
static_assert(sizeof(CD3DTexture) == 0x90, "CD3DTexture layout");
