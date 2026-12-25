#pragma once

// docs/CHwSurfaceRenderTarget.md: the hardware render target: a surface on a D3D10.1 device, with the drawing entry
// points (bitmaps, paths, meshes, glyphs, blur, layers). CHwTextureRenderTarget and CHwDisplayRenderTarget supply the
// surface and the format.

#include "CBaseSurfaceRenderTarget.h"
#include "CMILCOMBase.h"
#include "dwmcore.h"
#include "milcore.h"
#include "FilterEffectPass.h"

class CBrushRealizer;
class CD3DDeviceLevel1;
class CD3DSurface;
class CD3DTexture;
class CFillTessellator;
class CHwBrush;
class CHwBrushContext;
class CHwDestinationTexture;
class CHwShader;
class CMILBrush;
class IGeometryGenerator;
struct ID3D10ShaderResourceView;
struct PrimitiveMesh;
struct PrimitiveMeshSpan;

// What EnsureClip answers when nothing can be drawn.
const HRESULT S_RENDERTARGET_CLIPPED_OUT = 0x08980001;

class CHwSurfaceRenderTarget : public CBaseSurfaceRenderTarget, public CMILCOMBase
{
public:
    DECLARE_PROCESS_HEAP_DELETE
    // Vtable 0x7FF4E17B150 (IMILRenderTarget), 0x7FF4E17EE18 (CMILCOMBase), 0x7FF4E17EE40 (IRenderTargetCreator). QI, AddRef,
    // Release, the format slots and ReadTexture and IsValid are the concrete targets'.
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override { return InternalQueryInterface(riid, ppv); }
    ULONG STDMETHODCALLTYPE AddRef() override { return InternalAddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return InternalRelease(); }
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    HRESULT GetCustomColorSpaceInfo(HCOLORSPACE *) override { return E_NOTIMPL; }       // +0x38
    BOOL IgnoreAlphaChannel() override { return FALSE; }                                // +0x28
    HRESULT Clear(const D3DCOLORVALUE *pColor, const CAliasedClip *pClip) override;     // +0x48
    HRESULT Begin3D(const MilRectF &rcBounds, bool fUseZBuffer, float rZ) override;     // +0x50
    HRESULT End3D() override;                                                           // +0x58
    HRESULT DrawBitmap(CContextState *pContextState, IMILBitmapSource *pBitmap, IMILEffectList *pEffects) override;
    HRESULT DrawMesh3D(CContextState *pContextState, BrushContext *pBrushContext, CMILMesh3D *pMesh,
                       CBrushRealizer *pBrush, IMILEffectList *pEffects) override;
    HRESULT DrawPath(CContextState *pContextState, BrushContext *pBrushContext, CShapeBase *pShape,
                     CBrushRealizer *pStroke, CBrushRealizer *pFill) override;
    HRESULT DrawInfinitePath(CContextState *pContextState, BrushContext *pBrushContext, CBrushRealizer *pFill) override;
    HRESULT BlurShapes(CContextState *pContextState, CShapeBase *pShape1, CShapeBase *pShape2, CShapeBase *pShape3,
                       CShapeBase *pShape4, const CCapturedGlassColorizationParameters *pColorization) override;
    HRESULT DrawMesh2D(CContextState *pContextState, CMilGeometry2DDuce *pGeometry, IMILBitmapSource *pBitmap) override;
    HRESULT DrawGlyphs(DrawGlyphsParameters &parameters) override;
    HRESULT DrawVideo(CContextState *, IAVSurfaceRenderer *, IMILBitmapSource *, IMILEffectList *) override
    {
        return E_NOTIMPL;
    }
    HRESULT ColorKey(IMILBitmapSource *pBitmap, const CColorKey *pColorKey, const MilRectF *prc) override;
    HRESULT GetBits(RECT *prc, IMILBitmap *pBitmap, int x, int y) override;
    UINT GetRealizationCacheIndex() override;
    HRESULT GetNumQueuedPresents(UINT *pcPresents) override;
    HRESULT GetDisplayId(DisplayId *pId) override;
    HRESULT BeginLayerInternal(CRenderTargetLayer *pLayer) override;                    // +0x108
    HRESULT EndLayerInternal() override;                                                // +0x110
    virtual bool IsValid() const = 0;                                                   // +0x118

    HRESULT CreateRenderTargetBitmap(UINT uWidth, UINT uHeight, IntermediateRTUsage usage, DWORD dwFlags,
                                     DXGI_FORMAT *pFormat, bool fAlpha, ColorSpace colorSpace, void **ppSharedHandle,
                                     IMILRenderTargetBitmap **ppBitmap) override;

    CD3DDeviceLevel1 *GetDeviceNoRef() const { return m_pD3DDevice; }
    // PORT10: OpenDWM's filter effects (docs/FilterEffects.md): a pass into this target (DrawFilterEffectPass).
    HRESULT DrawFilterEffectPass(const FilterEffectPass &pass);
    // PORT10: OpenDWM (docs/PrimitiveMesh.md): a DirectComposition primitive's mesh or batched span, filled.
    HRESULT FillPrimitiveMesh(CContextState *pContextState, const PrimitiveMesh &mesh, CBrushRealizer *pFill);
    HRESULT FillPrimitiveMeshSpan(CContextState *pContextState, const PrimitiveMeshSpan &span, CBrushRealizer *pFill);
    HRESULT FillPrimitiveMeshSpanEntered(CContextState *pContextState, const PrimitiveMeshSpan &span, CBrushRealizer *pFill);

    void SetAsRenderTarget();
    HRESULT EnsureState(const CContextState *pContextState);
    HRESULT GetSize(UINT *puWidth, UINT *puHeight) const;
    HRESULT PopulateDestinationTexture(const CMILSurfaceRect *prcSource, const POINT *pptDest, CD3DTexture *pTexture);
    // PORT10: OpenDWM's slicer (docs/magnifier-plan.md §8): rcSource of this target into pDestination at ptDest.
    HRESULT CopyRectTo(const RECT &rcSource, CHwSurfaceRenderTarget *pDestination, const POINT &ptDest);
    HRESULT GetHwDestinationTexture(const CMILSurfaceRect &rcDestRect, const CMILSurfaceRect *prgSubDestRects,
                                    UINT cSubDestRects, UINT uInflateX, UINT uInflateY, UINT uInflate,
                                    bool fWindowBackdrop, CHwDestinationTexture **ppTexture);
    HRESULT Begin3DInternal();

protected:
    CHwSurfaceRenderTarget(CD3DDeviceLevel1 *pDevice, DXGI_FORMAT format, DisplayId id);
    ~CHwSurfaceRenderTarget() override;

    HRESULT EnsureClip(const CContextState *pContextState);
    void Ensure2DState();
    void Ensure3DState(const CContextState *pContextState);
    HRESULT DrawPathInternal(const CContextState *pContextState, const CBaseMatrix *pMatrix, BrushContext *pBrushContext,
                             CShapeBase *pShape, CBrushRealizer *pStroke, CBrushRealizer *pFill);
    HRESULT FillPath(const CContextState *pContextState, BrushContext *pBrushContext, const CShapeBase *pShape,
                     const CBaseMatrix *pMatrix, const MilRectF *prcBounds, CBrushRealizer *pFill,
                     const CBaseMatrix &matWorldToSample);
    HRESULT FillPathWithBrush(const CContextState *pContextState, const CShapeBase *pShape, const CBaseMatrix *pMatrix,
                              const MilRectF *prcBounds, CMILBrush *pBrush, const CBaseMatrix &matWorldToSample,
                              IMILEffectList *pEffects);
    HRESULT AcceleratedFillPath(MilCompositingMode::Enum compositingMode, IGeometryGenerator *pGenerator, CHwBrush *pBrush,
                                IMILEffectList *pEffects, const CHwBrushContext *pContext,
                                const CMILSurfaceRect *prcOutside, bool fNeedInside);
    HRESULT ShaderAcceleratedFillPath(MilCompositingMode::Enum compositingMode, IGeometryGenerator *pGenerator,
                                      CHwBrush *pBrush, IMILEffectList *pEffects, const CHwBrushContext *pContext,
                                      const CMILSurfaceRect *prcOutside, bool fNeedInside);
    HRESULT HighQualityBlurShapes(const CContextState *pContextState, const CMILSurfaceRect &rcBounds, CShapeBase **ppShapes,
                                  const CMILSurfaceRect *prgRects, const CBaseMatrix &matWorldToDevice,
                                  const CCapturedGlassColorizationParameters *pColorization);
    UINT GetBlurPieces(const CShapeBase &shape, const CMILSurfaceRect *prgRects, const CBaseMatrix &matWorldToDevice,
                       CMILSurfaceRect *prgPieces) const;
    HRESULT HwShaderFillPath(const CContextState *pContextState, CHwShader *pShader, const CShapeBase *pShape,
                             const CBaseMatrix *pMatrix, const CMilRectL &rcBounds);

private:
    HRESULT Setup3DRenderTargetAndDepthState();
    HRESULT GetFilterEffectInput(const FilterEffectInput &input, FilterEffectInputConstants *pConstants,
                                 ID3D10ShaderResourceView **ppView);

public:
    CMILSurfaceRect m_rcSaved3DSurface;     // +0x548 the surface rectangle outside Begin3D..End3D
    bool m_fIn3D;                           // +0x558
    bool m_fZBufferEnabled;                 // +0x559 false in the binary (nothing sets it)
    CD3DDeviceLevel1 *m_pD3DDevice;         // +0x560 a reference
    CD3DSurface *m_pD3DTargetSurface;       // +0x568 the surface drawn into
};
static_assert(offsetof(CHwSurfaceRenderTarget, m_rcSaved3DSurface) == 0x548, "CHwSurfaceRenderTarget layout");
static_assert(offsetof(CHwSurfaceRenderTarget, m_pD3DDevice) == 0x560, "CHwSurfaceRenderTarget layout");
static_assert(sizeof(CHwSurfaceRenderTarget) == 0x570, "CHwSurfaceRenderTarget layout");
