#pragma once

// docs/CSwRenderTargetGetBounds.md: a render target that draws nothing and accumulates the bounds of what it is given. The
// content bounder plays a visual's render data into it.

#include "CMILCOMBase.h"
#include "CMILMatrix.h"
#include "IMILRenderTarget.h"

class CSwRenderTargetGetBounds : public CMILCOMBase, public IRenderTargetInternal, public IRenderTargetCreator
{
public:
    static HRESULT Create(CSwRenderTargetGetBounds **ppTarget);

    // Vtables 0x7FF4E177EA0 (CMILCOMBase), 0x7FF4E178540 (IMILRenderTarget), 0x7FF4E17EDF0 (IRenderTargetCreator).
    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    HRESULT GetPixelFormat(DXGI_FORMAT *pFormat) override;                                  // +0x18 (folded: *p = 0)
    BOOL HasPremultipliedAlpha() override { return FALSE; }                                 // +0x20
    BOOL IgnoreAlphaChannel() override { return FALSE; }                                    // +0x28
    ColorSpace GetColorSpace() override { return (ColorSpace)0; }                           // +0x30
    HRESULT GetCustomColorSpaceInfo(HCOLORSPACE *) override { return E_NOTIMPL; }           // +0x38
    void GetBounds(MilRectF *prcBounds) override;                                           // +0x40
    HRESULT Clear(const D3DCOLORVALUE *, const CAliasedClip *) override { return E_NOTIMPL; }   // +0x48
    HRESULT Begin3D(const MilRectF &, bool, float) override { return S_OK; }                // +0x50
    HRESULT End3D() override { return S_OK; }                                               // +0x58
    const CMILMatrix *GetDeviceTransform() const override { return &m_matDeviceTransform; } // +0x60
    HRESULT DrawBitmap(CContextState *pContextState, IMILBitmapSource *pBitmap, IMILEffectList *pEffects) override;
    HRESULT DrawMesh3D(CContextState *pContextState, BrushContext *pBrushContext, CMILMesh3D *pMesh,
                       CBrushRealizer *pBrush, IMILEffectList *pEffects) override;
    HRESULT DrawPath(CContextState *pContextState, BrushContext *pBrushContext, CShapeBase *pShape,
                     CBrushRealizer *pStroke, CBrushRealizer *pFill) override;
    HRESULT DrawInfinitePath(CContextState *, BrushContext *, CBrushRealizer *) override { return E_NOTIMPL; }
    HRESULT BlurShapes(CContextState *pContextState, CShapeBase *pShape1, CShapeBase *pShape2, CShapeBase *pShape3,
                       CShapeBase *pShape4, const CCapturedGlassColorizationParameters *pColorization) override;
    HRESULT DrawMesh2D(CContextState *pContextState, CMilGeometry2DDuce *pGeometry, IMILBitmapSource *pBitmap) override;
    HRESULT DrawGlyphs(DrawGlyphsParameters &parameters) override;
    HRESULT DrawVideo(CContextState *, IAVSurfaceRenderer *, IMILBitmapSource *, IMILEffectList *) override { return E_NOTIMPL; }
    HRESULT ColorKey(IMILBitmapSource *, const CColorKey *, const MilRectF *) override { return E_NOTIMPL; }
    HRESULT BeginLayer(const MilRectF &, const CShapeBase *, const CMultiOutSpaceMatrix<CoordinateSpace::LocalRenderingHPC> *,
                       float, CBrushRealizer *, UINT) override
    {
        return E_NOTIMPL;
    }
    HRESULT EndLayer() override { return E_NOTIMPL; }
    void EndAndIgnoreAllLayers() override {}
    HRESULT GetBits(RECT *prc, IMILBitmap *pBitmap, int x, int y) override;
    DWORD GetType() const override { return 256; }                  // 0x7FF4E0D92EC
    UINT GetRealizationCacheIndex() override { return 0xFFFFFFFF; }
    HRESULT GetNumQueuedPresents(UINT *pcPresents) override { *pcPresents = 0; return S_OK; }
    HRESULT GetDisplayId(DisplayId *pId) override { *pId = DisplayId::None; return S_OK; }
    HRESULT ReadTexture() override { return S_OK; }

    // IRenderTargetCreator
    HRESULT CreateRenderTargetBitmap(UINT, UINT, IntermediateRTUsage, DWORD, DXGI_FORMAT *, bool, ColorSpace, void **,
                                     IMILRenderTargetBitmap **) override
    {
        return E_NOTIMPL;
    }

    // What CContentBounder reads after a dry run, and clears.
    const CMilRectF &GetAccumulatedBounds() const { return m_rcBounds; }
    bool HasBlur() const { return m_fHasBlur; }
    void ResetBounds();

protected:
    CSwRenderTargetGetBounds();
    ~CSwRenderTargetGetBounds() override;

    HRESULT HrInit();

private:
    void AddBounds(const CMilRectF &rc, const CAliasedClip &clip);

public:
    UINT m_uUniqueness;                 // +0x20
    CMilRectF m_rcBounds;               // +0x24
    bool m_fHasBlur;                    // +0x34 BlurShapes drew something
    CMILMatrix m_matDeviceTransform;    // +0x38
};
static_assert(offsetof(CSwRenderTargetGetBounds, m_rcBounds) == 0x24, "CSwRenderTargetGetBounds layout");
static_assert(offsetof(CSwRenderTargetGetBounds, m_matDeviceTransform) == 0x38, "CSwRenderTargetGetBounds layout");
static_assert(sizeof(CSwRenderTargetGetBounds) == 0x78, "CSwRenderTargetGetBounds layout");
