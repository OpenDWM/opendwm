#pragma once

// docs/CHwTextureRenderTarget.md: an off-screen target on a video-memory texture (an intermediate). Its contents are
// shown through a CBitmapOfDeviceBitmaps, made when a bitmap source is first asked for.

#include "CHwSurfaceRenderTarget.h"
#include <d3d10_1.h>

class CBitmapOfDeviceBitmaps;
class CD3DVidMemOnlyTexture;

class CHwTextureRenderTarget : public CHwSurfaceRenderTarget, public IMILRenderTargetBitmap
{
public:
    DECLARE_PROCESS_HEAP_DELETE
    static HRESULT Create(UINT uWidth, UINT uHeight, CD3DDeviceLevel1 *pDevice, DisplayId id, DXGI_FORMAT *pFormat,
                          bool fAlpha, ColorSpace colorSpace, void **ppSharedHandle, CHwTextureRenderTarget **ppTarget,
                          bool fRecycle = false);

    // Vtables 0x7FF4E179E90 (IMILRenderTarget), 0x7FF4E17F088 (CMILCOMBase), 0x7FF4E1796B0 (IMILRenderTargetBitmap).
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override { return InternalQueryInterface(riid, ppv); }
    ULONG STDMETHODCALLTYPE AddRef() override { return InternalAddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return InternalRelease(); }
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    HRESULT GetPixelFormat(DXGI_FORMAT *pFormat) override;
    BOOL HasPremultipliedAlpha() override;
    ColorSpace GetColorSpace() override;
    void GetBounds(MilRectF *prcBounds) override { CBaseRenderTarget::GetBounds(prcBounds); }      // 0x7FF4E0E9810
    HRESULT Clear(const D3DCOLORVALUE *pColor, const CAliasedClip *pClip) override          // 0x7FF4E0EC0F4
    {
        return CHwSurfaceRenderTarget::Clear(pColor, pClip);
    }
    HRESULT Begin3D(const MilRectF &rcBounds, bool fUseZBuffer, float rZ) override          // 0x7FF4E15FC60
    {
        return CHwSurfaceRenderTarget::Begin3D(rcBounds, fUseZBuffer, rZ);
    }
    HRESULT End3D() override { return CHwSurfaceRenderTarget::End3D(); }                    // 0x7FF4E15FC70
    HRESULT GetNumQueuedPresents(UINT *pcPresents) override                                 // 0x7FF4E15FCC4
    {
        return CHwSurfaceRenderTarget::GetNumQueuedPresents(pcPresents);
    }
    HRESULT ReadTexture() override;
    bool IsValid() const override;

    HRESULT GetBitmapSource(IMILBitmapSource **ppBitmap) override;
    HRESULT GetCacheableBitmapSource(IMILBitmapSource **ppBitmap) override;

    HRESULT GetCustomColorSpaceInfo(HCOLORSPACE *phColorSpace) override
    {
        return CHwSurfaceRenderTarget::GetCustomColorSpaceInfo(phColorSpace);
    }
    BOOL IgnoreAlphaChannel() override { return FALSE; }

private:
    CHwTextureRenderTarget(CD3DDeviceLevel1 *pDevice, DXGI_FORMAT format, bool fAlpha, ColorSpace colorSpace, DisplayId id);
    ~CHwTextureRenderTarget() override;

    HRESULT Init(UINT uWidth, UINT uHeight, void **ppSharedHandle, bool fRecycle);
    HRESULT GetSurfaceDescription(UINT uWidth, UINT uHeight, D3D10_TEXTURE2D_DESC *pDesc) const;

public:
    CD3DVidMemOnlyTexture *m_pTexture;      // +0x578
    DXGI_FORMAT m_format;                   // +0x580
    bool m_fAlpha;                          // +0x584
    ColorSpace m_colorSpace;                // +0x588
    CBitmapOfDeviceBitmaps *m_pBitmap;      // +0x590 made on first use
    void *m_hSharedHandle;                  // +0x598
};
static_assert(offsetof(CHwTextureRenderTarget, m_pTexture) == 0x578, "CHwTextureRenderTarget layout");
static_assert(offsetof(CHwTextureRenderTarget, m_format) == 0x580, "CHwTextureRenderTarget layout");
static_assert(offsetof(CHwTextureRenderTarget, m_pBitmap) == 0x590, "CHwTextureRenderTarget layout");
static_assert(sizeof(CHwTextureRenderTarget) == 0x5A0, "CHwTextureRenderTarget layout");
