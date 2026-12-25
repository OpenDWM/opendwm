#pragma once

// docs/CD3DSurface.md: one level of a 2-D texture as a render target, a shader resource or a CPU-mapped surface,
// with its views. Its IDWMPixelFormat side (+0x50) describes the pixels to the imaging code.

#include "CD3DResource.h"
#include "MilImaging.h"
#include "TMilRect.h"
#include <d3d10_1.h>

// A mapped rectangle (CD3DSurface::LockRect).
struct LOCKED_RECT
{
    INT Pitch;                  // +0x00
    BYTE *pBits;                // +0x08 the rectangle's first pixel
};

class CD3DSurface : public CD3DResource, public IDWMPixelFormat
{
public:
    // Vtable 0x7FF4E1762F8 (CD3DResource): AddRef, Release (0x7FF4E0B4770), the deleting destructor, IsValid,
    // RequiresDelayedRelease, ReleaseD3DResources, CheckD3DResidencyAndDestroy.
    ULONG STDMETHODCALLTYPE AddRef() override { return CD3DResource::AddRef(); }
    ULONG STDMETHODCALLTYPE Release() override;
    void ReleaseD3DResources() override;

    // IDWMPixelFormat (vtable 0x7FF4E179610 at +0x50).
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override;
    HRESULT STDMETHODCALLTYPE GetPixelFormat(DXGI_FORMAT *pFormat) override;
    BOOL STDMETHODCALLTYPE HasPremultipliedAlpha() override;
    ColorSpace STDMETHODCALLTYPE GetColorSpace() override;

    static HRESULT Create(CD3DResourceManager *pManager, ID3D10Texture2D *pTexture, UINT *pFlags,
                          D3D10_SUBRESOURCE_DATA *pInitialData, CD3DSurface **ppSurface);
    static HRESULT Create(CD3DResourceManager *pManager, D3D10_TEXTURE2D_DESC desc,
                          D3D10_SUBRESOURCE_DATA *pInitialData, CD3DSurface **ppSurface);

    HRESULT LockRect(LOCKED_RECT *pLocked, const RECT *prc, D3D10_MAP map);
    void GetSurfaceSize(UINT *puWidth, UINT *puHeight) const;
    HRESULT CopyPixelsToBitmap(const CMilRectU &rcSource, UINT cRects, const CMilRectU *rgRects, IMILBitmap *pBitmap,
                               int x, int y);

    ID3D10Texture2D *GetTextureNoRef() const { return m_pTexture; }
    UINT GetSubresource() const { return m_uSubresource; }
    const D3D10_TEXTURE2D_DESC &GetDesc() const { return m_desc; }
    ID3D10ShaderResourceView *GetShaderResourceViewNoRef() const { return m_pShaderResourceView; }
    ID3D10RenderTargetView *GetRenderTargetViewNoRef() const { return m_pRenderTargetView; }

    explicit CD3DSurface(ID3D10Texture2D *pTexture);    // use Create
    ~CD3DSurface() override;

protected:
    HRESULT Init(CD3DResourceManager *pManager, UINT *pFlags);

public:
    ID3D10Texture2D *m_pTexture;                    // +0x58
    UINT m_uSubresource;                            // +0x60 0
    D3D10_TEXTURE2D_DESC m_desc;                    // +0x64 (CD3DDeviceLevel1::SetRenderTarget copies it)
    bool m_fHasAlpha;                               // +0x90 HasAlphaChannel(format)
    ColorSpace m_colorSpace;                        // +0x94
    ID3D10ShaderResourceView *m_pShaderResourceView;    // +0x98 when bound as a shader resource
    ID3D10RenderTargetView *m_pRenderTargetView;        // +0xA0 when bound as a render target
};
static_assert(offsetof(CD3DSurface, m_pTexture) == 0x58, "CD3DSurface layout");
static_assert(offsetof(CD3DSurface, m_desc) == 0x64, "CD3DSurface layout");
static_assert(offsetof(CD3DSurface, m_fHasAlpha) == 0x90, "CD3DSurface layout");
static_assert(offsetof(CD3DSurface, m_pShaderResourceView) == 0x98, "CD3DSurface layout");
static_assert(offsetof(CD3DSurface, m_pRenderTargetView) == 0xA0, "CD3DSurface layout");
static_assert(sizeof(CD3DSurface) == 0xB0, "CD3DSurface layout");

// CD3DSurface::Init's flag: do not create the render-target view.
const UINT c_uSurfaceFlagNoRenderTargetView = 0x100;
