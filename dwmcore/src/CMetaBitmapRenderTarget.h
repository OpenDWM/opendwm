#pragma once

// docs/CMetaBitmapRenderTarget.md: an intermediate across several devices: a texture target per adapter (or per display),
// shown through the IMILBitmapSource side. A drawing call with it as a source gets the sub-target for its own device
// (GetCompatibleSubRenderTargetNoRef, CMetaIterator).

#include "CMetaRenderTarget.h"
#include "CMILCOMBase.h"

class CComposition;

class CMetaBitmapRenderTarget : public CMetaRenderTarget, public IMILRenderTargetBitmap, public IMILBitmapSource, public CMILCOMBase
{
public:
    DECLARE_PROCESS_HEAP_DELETE
    static HRESULT Create(UINT uWidth, UINT uHeight, UINT cEntries, const MetaData *pSourceEntries,
                          const CDisplaySet *pDisplaySet, IntermediateRTUsage usage, DWORD dwFlags, DXGI_FORMAT format,
                          bool fAlpha, ColorSpace colorSpace, MAGN_ADAPTERTEXTURES *pTextures, CComposition *pComposition,
                          CMetaRenderTarget *pMetaTarget, CMetaBitmapRenderTarget **ppTarget);

    // Vtables 0x7FF4E17A470 (IMILRenderTarget), 0x7FF4E17EF70 (IMILRenderTargetBitmap), 0x7FF4E17F000 (IMILBitmapSource),
    // 0x7FF4E17F048 (CMILCOMBase).
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override { return InternalQueryInterface(riid, ppv); }
    ULONG STDMETHODCALLTYPE AddRef() override { return InternalAddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return InternalRelease(); }
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    HRESULT GetPixelFormat(DXGI_FORMAT *pFormat) override { return CMetaRenderTarget::GetPixelFormat(pFormat); }
    BOOL HasPremultipliedAlpha() override { return CMetaRenderTarget::HasPremultipliedAlpha(); }
    BOOL IgnoreAlphaChannel() override { return FALSE; }
    ColorSpace GetColorSpace() override { return CMetaRenderTarget::GetColorSpace(); }
    HRESULT GetCustomColorSpaceInfo(HCOLORSPACE *phColorSpace) override
    {
        return CMetaRenderTarget::GetCustomColorSpaceInfo(phColorSpace);
    }
    HRESULT Clear(const D3DCOLORVALUE *pColor, const CAliasedClip *pClip) override  // 0x7FF4E0BDD90
    {
        return CMetaRenderTarget::Clear(pColor, pClip);
    }
    HRESULT Begin3D(const MilRectF &rcBounds, bool fUseZBuffer, float rZ) override
    {
        return CMetaRenderTarget::Begin3D(rcBounds, fUseZBuffer, rZ);
    }
    HRESULT End3D() override { return CMetaRenderTarget::End3D(); }                 // 0x7FF4E0EAF10
    void GetBounds(MilRectF *prcBounds) override;
    HRESULT GetBits(RECT *prc, IMILBitmap *pBitmap, int x, int y) override;
    HRESULT GetNumQueuedPresents(UINT *pcPresents) override { return CMetaRenderTarget::GetNumQueuedPresents(pcPresents); }
    HRESULT CaptureBits(UINT cOffsets, MAGN_ADAPTERTEXTURE_OFFSET *prgOffsets, UINT uBaseOffset, UINT cbTexture, UINT cbStride,
                        DXGI_FORMAT format, bool fAlpha, ColorSpace colorSpace, BYTE *pbBuffer) override;

    // IMILRenderTargetBitmap
    HRESULT GetBitmapSource(IMILBitmapSource **ppBitmap) override;
    HRESULT GetCacheableBitmapSource(IMILBitmapSource **ppBitmap) override;
    bool CanReuseForThisFrame(bool fMatchEnabledTargets, IRenderTargetInternal *pTarget) override;
    HRESULT SetPosition(const MilRectF *prc) override;

    // IMILBitmapSource
    HRESULT STDMETHODCALLTYPE GetSize(UINT *puiWidth, UINT *puiHeight) override;
    HRESULT STDMETHODCALLTYPE GetPixelFormat(MilPixelFormat::Enum *) override { return E_ACCESSDENIED; }
    HRESULT STDMETHODCALLTYPE GetResolution(double *, double *) override { return E_ACCESSDENIED; }
    HRESULT STDMETHODCALLTYPE CopyPalette(IMILPalette *) override { return E_ACCESSDENIED; }
    HRESULT STDMETHODCALLTYPE CopyPixels(const WICRect *, UINT, UINT, BYTE *) override { return E_ACCESSDENIED; }
    HRESULT STDMETHODCALLTYPE GetCBitmapNoRef(CBitmap **) override { return E_NOINTERFACE; }

    HRESULT GetCompatibleSubRenderTargetNoRef(ULONG uCacheIndex, DisplayId id, IMILRenderTargetBitmap **ppTarget,
                                              D2DMatrix *pMatrix);
    // PORT10: OpenDWM's slicer (docs/magnifier-plan.md §8): rcSource of the desktop target (its coordinates) into each
    // display's texture, at ptDest.
    HRESULT SliceFrom(const CMetaRenderTarget *pDesktop, const RECT &rcSource, POINT ptDest);

protected:
    CMetaBitmapRenderTarget(UINT cEntries, const CDisplaySet *pDisplaySet);
    ~CMetaBitmapRenderTarget() override;

public:
    HRESULT Init(UINT uWidth, UINT uHeight, IntermediateRTUsage usage, DWORD dwFlags, DXGI_FORMAT format, bool fAlpha,
                 ColorSpace colorSpace, UINT cEntries, const MetaData *pSourceEntries, MAGN_ADAPTERTEXTURES *pTextures,
                 CMetaRenderTarget *pMetaTarget, CComposition *pComposition);
    HRESULT UnInit();

private:
    IMILRenderTargetBitmap *GetCompatibleSubRenderTargetNoRefInternal(ULONG uCacheIndex, DisplayId id, CBaseMatrix *pMatrix);

public:
    UINT m_uWidth;                          // +0x50
    UINT m_uHeight;                         // +0x54
    bool m_fPerDisplay;                     // +0x58 a target per display, not per adapter
    IntermediateRTUsage m_usage;            // +0x5C
    DWORD m_dwFlags;                        // +0x64
    CComposition *m_pComposition;           // +0x68
    MetaData m_rgEntries[1];                // +0x70 cEntries of them
};
static_assert(offsetof(CMetaBitmapRenderTarget, m_uWidth) == 0x50, "CMetaBitmapRenderTarget layout");
static_assert(offsetof(CMetaBitmapRenderTarget, m_rgEntries) == 0x70, "CMetaBitmapRenderTarget layout");
