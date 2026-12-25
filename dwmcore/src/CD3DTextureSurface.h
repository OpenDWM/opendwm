#pragma once

// docs/CD3DTextureSurface.md: a CD3DSurface view of a CD3DTexture's level (CD3DTexture::GetD3DSurfaceLevel). It
// accounts no video memory of its own (the texture does).

#include "CD3DSurface.h"

class CD3DTextureSurface : public CD3DSurface
{
public:
    // Vtables 0x7FF4E176420 (CD3DResource) and 0x7FF4E179610 (IDWMPixelFormat).
    void ReleaseD3DResources() override;

    static HRESULT Create(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture, CD3DSurface **ppSurface);

    explicit CD3DTextureSurface(ID3D10Texture2D *pTexture);    // use Create

protected:
    HRESULT Init(CD3DResourceManager *pManager);
};
static_assert(sizeof(CD3DTextureSurface) == 0xB0, "CD3DTextureSurface layout");
