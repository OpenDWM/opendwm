#pragma once

// docs/CDummyRenderTarget.md: the do-nothing target that stands in for a lost one: every drawing call succeeds, and the
// presentation calls answer "no hardware device". One static instance; no reference counting.

#include "IMILRenderTarget.h"
#include "CMILMatrix.h"
#include "MilImaging.h"

class CDummyRenderTarget : public IRenderTargetInternal, public IRenderTargetCreator, public IMILRenderTargetBitmap,
                           public IMILRenderTargetHWND, public IMILBitmapSource
{
public:
    CDummyRenderTarget();

    IMILRenderTargetBitmap *AsBitmap() { return static_cast<IMILRenderTargetBitmap *>(this); }

    // Vtables 0x7FF4E17A580 (IMILRenderTarget), 0x7FF4E1809F8 (IRenderTargetCreator), 0x7FF4E179490
    // (IMILRenderTargetBitmap), 0x7FF4E179520 (IMILRenderTargetHWND), 0x7FF4E180A00 (IMILBitmapSource).
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override;
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 0; }

    HRESULT GetPixelFormat(DXGI_FORMAT *pFormat) override { *pFormat = DXGI_FORMAT_UNKNOWN; return S_OK; }
    BOOL HasPremultipliedAlpha() override { return FALSE; }
    BOOL IgnoreAlphaChannel() override { return FALSE; }
    ColorSpace GetColorSpace() override { return ColorSpace_Unknown; }
    HRESULT GetCustomColorSpaceInfo(HCOLORSPACE *) override { return E_NOTIMPL; }
    void GetBounds(MilRectF *prcBounds) override;
    HRESULT Clear(const D3DCOLORVALUE *, const CAliasedClip *) override { return S_OK; }
    HRESULT Begin3D(const MilRectF &, bool, float) override { return S_OK; }
    HRESULT End3D() override { return S_OK; }

    // IRenderTargetInternal
    const CMILMatrix *GetDeviceTransform() const override { return &m_matDeviceTransform; }
    HRESULT DrawBitmap(CContextState *, IMILBitmapSource *, IMILEffectList *) override { return S_OK; }
    HRESULT DrawMesh3D(CContextState *, BrushContext *, CMILMesh3D *, CBrushRealizer *, IMILEffectList *) override { return S_OK; }
    HRESULT DrawPath(CContextState *, BrushContext *, CShapeBase *, CBrushRealizer *, CBrushRealizer *) override { return S_OK; }
    HRESULT DrawInfinitePath(CContextState *, BrushContext *, CBrushRealizer *) override { return S_OK; }
    HRESULT BlurShapes(CContextState *, CShapeBase *, CShapeBase *, CShapeBase *, CShapeBase *,
                       const CCapturedGlassColorizationParameters *) override
    {
        return S_OK;
    }
    HRESULT DrawMesh2D(CContextState *, CMilGeometry2DDuce *, IMILBitmapSource *) override { return S_OK; }
    HRESULT DrawGlyphs(DrawGlyphsParameters &) override { return S_OK; }
    HRESULT DrawVideo(CContextState *, IAVSurfaceRenderer *, IMILBitmapSource *, IMILEffectList *) override { return S_OK; }
    HRESULT ColorKey(IMILBitmapSource *, const CColorKey *, const MilRectF *) override { return S_OK; }
    HRESULT BeginLayer(const MilRectF &, const CShapeBase *, const CMultiOutSpaceMatrix<CoordinateSpace::LocalRenderingHPC> *,
                       float, CBrushRealizer *, UINT) override
    {
        return S_OK;
    }
    HRESULT EndLayer() override { return S_OK; }
    void EndAndIgnoreAllLayers() override {}
    HRESULT GetBits(RECT *prc, IMILBitmap *pBitmap, int x, int y) override;
    DWORD GetType() const override { return 512; }
    UINT GetRealizationCacheIndex() override { return 0xFFFFFFFF; }
    HRESULT GetNumQueuedPresents(UINT *pcPresents) override { *pcPresents = 0; return S_OK; }
    HRESULT GetDisplayId(DisplayId *pId) override { *pId = DisplayId::None; return S_OK; }
    HRESULT ReadTexture() override { return S_OK; }

    // IRenderTargetCreator
    HRESULT CreateRenderTargetBitmap(UINT uWidth, UINT uHeight, IntermediateRTUsage usage, DWORD dwFlags,
                                     DXGI_FORMAT *pFormat, bool fAlpha, ColorSpace colorSpace, void **ppSharedHandle,
                                     IMILRenderTargetBitmap **ppBitmap) override;

    // IMILRenderTargetBitmap
    HRESULT GetBitmapSource(IMILBitmapSource **ppBitmap) override;
    HRESULT GetCacheableBitmapSource(IMILBitmapSource **ppBitmap) override { return GetBitmapSource(ppBitmap); }
    HRESULT SetPosition(const MilRectF *) override { return S_OK; }

    // IMILRenderTargetHWND
    HRESULT GetInvalidRegions(const MilRectF **pprcInvalid, UINT *pcRects) override;
    HRESULT UpdatePresentProperties(DWORD, float, const D3DCOLORVALUE &) override { return S_OK; }
    HRESULT Present(const RECT *) override { return S_OK; }
    void TryReleaseNonResidentVideoMemoryResources() override {}
    void DestroyReleasedVideoMemoryResources() override {}
    HRESULT CopyFrontToBackBuffer(UINT, const MilRectF *) override { return S_OK; }
    HRESULT Invalidate(const MilRectF *) override { return S_OK; }
    HRESULT CheckPresentationState() override { return S_OK; }
    HRESULT GetBitmapSharedHandle(IMILBitmap *, LUID, UINT, HMONITOR, HMONITOR *, const MilRectU &, bool, DXGI_FORMAT *,
                                  void **) override
    {
        return MILERR_INVALIDCALL;
    }
    void GetIntersectionWithDisplay(UINT uDisplay, RECT *prc) override;
    HRESULT WaitForVBlank() override { return MILERR_NO_HARDWARE_DEVICE; }
    void AdvanceFrame(UINT) override {}
    HRESULT GetLastPresentCount(UINT *pcDisplays, UINT *) override { *pcDisplays = 0; return MILERR_NO_HARDWARE_DEVICE; }
    HRESULT GetPresentStatistics(UINT *pcDisplays, DXGI_FRAME_STATISTICS *) override
    {
        *pcDisplays = 0;
        return MILERR_NO_HARDWARE_DEVICE;
    }
    HRESULT GetNumberOfDisplays(UINT *pcDisplays) override { *pcDisplays = 0; return MILERR_NO_HARDWARE_DEVICE; }
    bool KeepOnlyFullValidRealizations(CBitmap *) override { return false; }

    // IMILBitmapSource
    HRESULT STDMETHODCALLTYPE GetSize(UINT *puiWidth, UINT *puiHeight) override;
    HRESULT STDMETHODCALLTYPE GetPixelFormat(MilPixelFormat::Enum *) override { return E_ACCESSDENIED; }
    HRESULT STDMETHODCALLTYPE GetResolution(double *, double *) override { return E_ACCESSDENIED; }
    HRESULT STDMETHODCALLTYPE CopyPalette(IMILPalette *) override { return E_ACCESSDENIED; }
    HRESULT STDMETHODCALLTYPE CopyPixels(const WICRect *, UINT, UINT, BYTE *) override { return E_ACCESSDENIED; }
    HRESULT STDMETHODCALLTYPE GetCBitmapNoRef(CBitmap **) override { return E_NOINTERFACE; }

public:
    CMILMatrix m_matDeviceTransform;        // +0x28 the identity, with 96 on the diagonal's first two
};
static_assert(sizeof(CDummyRenderTarget) == 0x68, "CDummyRenderTarget layout");

extern CDummyRenderTarget g_DummyRenderTarget;      // 0x7FF4E1892E0
