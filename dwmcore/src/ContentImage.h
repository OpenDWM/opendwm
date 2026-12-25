#pragma once

// docs/ContentImage.md: OpenDWM's images of a content: part of a drawing context's drawing redirected into an
// intermediate, combined with other images by FilterEffectPasses, and drawn back. 19041's brushes over other brushes,
// gradients, shapes, shadows, layer effects and lights are drawn with them. Not in the original.

#include "CFilterEffectRenderer.h"
#include "MilImaging.h"
#include "TMilRect.h"
#include "WPF.h"

class CBaseMatrix;
class CDrawingContext;
class CMILMatrix;

// Images are placed in the pixels of the context's target at the time (FilterEffectImage::ptOrigin), in every nesting:
// inside Begin and End the context's transform still gives the pixels the image was begun with, less its corner.
class CContentImage
{
public:
    DECLARE_PROCESS_HEAP_DELETE
    static const UINT c_cMaxSide = 8192;        // a texture's, in D3D 10

    explicit CContentImage(CDrawingContext *pContext);
    ~CContentImage();

    // The target's pixels that rcLocal, under the context's transform, shows in. False: none, or too many for an
    // intermediate, or the context is only bounding.
    static bool GetShownRect(CDrawingContext *pContext, const CMilRectF &rcLocal, RECT *prc);
    // The whole pixels of the target that rcDevice, in its pixels, shows in. False: none, or too many for an intermediate.
    static bool ClipToTarget(CDrawingContext *pContext, const CMilRectF &rcDevice, RECT *prc);
    // The context's transform.
    static void GetWorld(CDrawingContext *pContext, CMILMatrix *pMatrix);

    // A cleared intermediate for the target's pixels rc.
    HRESULT Create(const RECT &rc);
    // The context draws into it from Begin to End, at full opacity: where it would have drawn on the target, or with
    // pWorld as its transform, whose pixels are then the image's.
    HRESULT Begin(const CMILMatrix *pWorld = nullptr);
    void End();

    // The passes into it (after Create).
    FilterEffectPass NewPass(FilterEffectShader::Enum shader) const;
    static void SetInput(FilterEffectPass *pPass, UINT slot, const FilterEffectImage &image, UINT flags = 0);
    HRESULT Draw(const FilterEffectPass &pass);
    // What the context's target holds there already.
    HRESULT CopyTarget();
    // Another image blurred, its borders soft.
    HRESULT Blur(const FilterEffectImage &image, float rDeviationX, float rDeviationY);
    // Its pixels times another image's alpha.
    HRESULT MultiplyByAlpha(const FilterEffectImage &image);
    // A bitmap (one in system memory too) of its size over it, with a compositing mode (MilCompositingMode).
    HRESULT DrawBitmap(IMILBitmapSource *pBitmap, UINT compositingMode);

    const FilterEffectImage &Get() const { return m_output.image; }
    const FilterEffectOutput &GetOutput() const { return m_output; }
    CDrawingContext *GetContext() const { return m_pContext; }

    // An image where it lies, times rOpacity.
    static HRESULT Show(CDrawingContext *pContext, const FilterEffectImage &image, float rOpacity);
    // A colour (sRGB, not premultiplied) times its alpha, where it lies.
    static HRESULT ShowMask(CDrawingContext *pContext, const FilterEffectImage &image, const D3DCOLORVALUE &color,
                            float rOpacity);
    // An image whose pixels are the context's units times a scale, under the context's transform, as ShowMask.
    static HRESULT ShowScaledMask(CDrawingContext *pContext, const FilterEffectImage &image, float rScaleX, float rScaleY,
                                  const D3DCOLORVALUE &color, float rOpacity);
    // The part of it within the rectangle rcLocal (under the context's transform), whose edges are antialiased.
    static HRESULT ShowWithin(CDrawingContext *pContext, const FilterEffectImage &image, const CMilRectF &rcLocal,
                              float rOpacity);

private:
    CDrawingContext *m_pContext;
    FilterEffectOutput m_output;
    IRenderTargetInternal *m_pPrevious;     // the context's target while it draws into this one; nullptr otherwise
    float m_rPreviousOpacity;
    bool m_fPreviousFacing;
    UINT m_previousMode;
};
