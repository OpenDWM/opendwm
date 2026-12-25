// docs/CD3DVidMemOnlyTexture.md

#include "CD3DVidMemOnlyTexture.h"
#include "CD3DDeviceLevel1.h"
#include "Instrumentation.h"

// 0x7FF4E0B1188 CD3DVidMemOnlyTexture::AddRef (a thunk to CMILRefCountBase::AddRef; inline in the header)

// 0x7FF4E0DD6E0 CD3DVidMemOnlyTexture::Create
// ppSharedHandle: in, a shared handle to open; or out, the handle of the new texture (see CD3DDeviceLevel1::CreateTexture).
HRESULT CD3DVidMemOnlyTexture::Create(D3D10_TEXTURE2D_DESC *pDesc, bool fEvictable, CD3DDeviceLevel1 *pDevice,
                                      CD3DVidMemOnlyTexture **ppTexture, void **const ppSharedHandle)
{
    ID3D10Texture2D *pTexture = nullptr;
    HRESULT hr = pDevice->CreateTexture(pDesc, nullptr, &pTexture, ppSharedHandle);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 94);
    }
    else
    {
        hr = Create(pTexture, fEvictable, pDevice, ppTexture);
        if (FAILED(hr))
            DoStackCapture(hr, 102);
    }
    if (pTexture)
        pTexture->Release();
    return hr;
}

// 0x7FF4E0DD774 CD3DVidMemOnlyTexture::Create
HRESULT CD3DVidMemOnlyTexture::Create(ID3D10Texture2D *pTexture, bool fEvictable, CD3DDeviceLevel1 *pDevice,
                                      CD3DVidMemOnlyTexture **ppTexture)
{
    HRESULT hr;
    CD3DVidMemOnlyTexture *pNew = HeapNew<CD3DVidMemOnlyTexture>();
    if (!pNew)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 141);
        return hr;
    }

    pNew->AddRef();
    hr = pNew->Init(pDevice->GetResourceManager(), pTexture);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 148);
    }
    else
    {
        if (fEvictable)
            pNew->SetAsEvictable();
        *ppTexture = pNew;
        pNew = nullptr;
    }
    if (pNew)
        pNew->Release();
    return hr;
}

// 0x7FF4E0DD82C CD3DVidMemOnlyTexture::Init
HRESULT CD3DVidMemOnlyTexture::Init(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture)
{
    HRESULT hr = CD3DTexture::Init(pManager, pTexture);
    if (FAILED(hr))
        DoStackCapture(hr, 216);
    return hr;
}
