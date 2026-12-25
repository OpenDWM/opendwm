#pragma once

// docs/CD3DVidMemOnlyTexture.md: a CD3DTexture that lives in video memory only (optionally evictable). The binary's
// class is identical to CD3DLockableTexture (one folded vtable); here it is its own class.

#include "CD3DTexture.h"

class CD3DVidMemOnlyTexture : public CD3DTexture
{
public:
    ULONG AddRef() override { return CD3DTexture::AddRef(); }

    static HRESULT Create(D3D10_TEXTURE2D_DESC *pDesc, bool fEvictable, CD3DDeviceLevel1 *pDevice,
                          CD3DVidMemOnlyTexture **ppTexture, void **const ppSharedHandle);
    static HRESULT Create(ID3D10Texture2D *pTexture, bool fEvictable, CD3DDeviceLevel1 *pDevice,
                          CD3DVidMemOnlyTexture **ppTexture);

    CD3DVidMemOnlyTexture() {}     // use Create

protected:
    HRESULT Init(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture);
};
static_assert(sizeof(CD3DVidMemOnlyTexture) == 0x90, "CD3DVidMemOnlyTexture layout");
