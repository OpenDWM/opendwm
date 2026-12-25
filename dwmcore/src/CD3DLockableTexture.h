#pragma once

// docs/CD3DLockableTexture.md: a CD3DTexture whose level 0 the CPU writes (Map with WRITE_DISCARD).

#include "CD3DTexture.h"
#include <d3d9types.h>

class CD3DLockableTexture : public CD3DTexture
{
public:
    // Vtable 0x7FF4E176380 (the same bodies as CD3DTexture's but the destructor).
    static HRESULT Create(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture, CD3DLockableTexture **ppTexture);

    HRESULT LockRect(D3DLOCKED_RECT *pLocked, const RECT *prc, D3D10_MAP map);
    void UnlockRect();

    CD3DLockableTexture();     // use Create
    ~CD3DLockableTexture() override;

protected:
    HRESULT Init(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture);
};
static_assert(sizeof(CD3DLockableTexture) == 0x90, "CD3DLockableTexture layout");
