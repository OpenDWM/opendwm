// docs/CD3DLockableTexture.md

#include "CD3DLockableTexture.h"
#include "Instrumentation.h"

// 0x7FF4E0DD688 CD3DLockableTexture::CD3DLockableTexture
CD3DLockableTexture::CD3DLockableTexture()
{
}

// 0x7FF4E0DE0D0 CD3DLockableTexture::~CD3DLockableTexture
// 0x7FF4E0DE090 CD3DVidMemOnlyTexture::`vector deleting destructor' (folded with this class's)
CD3DLockableTexture::~CD3DLockableTexture()
{
}

// 0x7FF4E157F30 CD3DLockableTexture::Create
HRESULT CD3DLockableTexture::Create(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture,
                                    CD3DLockableTexture **ppTexture)
{
    HRESULT hr;
    *ppTexture = HeapNew<CD3DLockableTexture>();
    if (!*ppTexture)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 58);
    }
    else
    {
        (*ppTexture)->AddRef();
        hr = (*ppTexture)->Init(pManager, pTexture);
        if (SUCCEEDED(hr))
            return hr;
        DoStackCapture(hr, 65);
    }
    if (*ppTexture)
    {
        (*ppTexture)->Release();
        *ppTexture = nullptr;
    }
    return hr;
}

// 0x7FF4E157FD8 CD3DLockableTexture::Init
HRESULT CD3DLockableTexture::Init(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture)
{
    HRESULT hr = CD3DTexture::Init(pManager, pTexture);
    if (FAILED(hr))
        DoStackCapture(hr, 127);
    return hr;
}

// 0x7FF4E158004 CD3DLockableTexture::LockRect
// Maps the whole of level 0; the rectangle is not used. The binary always maps with D3D10_MAP_WRITE_DISCARD (every
// caller passes it); the map type is honored here.
HRESULT CD3DLockableTexture::LockRect(D3DLOCKED_RECT *pLocked, const RECT *prc, D3D10_MAP map)
{
    UNREFERENCED_PARAMETER(prc);

    D3D10_MAPPED_TEXTURE2D mapped;
    HRESULT hr = m_pTexture->Map(0, map, 0, &mapped);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 177);
        return hr;
    }
    pLocked->pBits = mapped.pData;
    pLocked->Pitch = mapped.RowPitch;
    return hr;
}

// 0x7FF4E158070 CD3DLockableTexture::UnlockRect
void CD3DLockableTexture::UnlockRect()
{
    m_pTexture->Unmap(0);
}
