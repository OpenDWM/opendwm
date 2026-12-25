#pragma once

// OpenDWM: 19041 Windows.UI.Composition brushes (types 0x4F2B..0x4F31, commands 0x4F63..0x4F70). Held in
// CMilVisual::m_pContent (IsOfType(TYPE_DCOMPCONTENT) == true) and drawn over the visual's layout size.

#include "CMilSlaveResource.h"
#include "TMilRect.h"
#include "EffectGraph.h"

class CDrawingContext;
class CMILMatrix;
class CMilCompositionSurfaceBitmapDuce;
class CMilPrimitiveGroupDuce;
class CMilEffectTemplateDuce;
class CMilPropertyBagDuce;
class CMilTransformDuce;
struct CMilExpressionValue;
struct MilBitmapSampling;

class CContentImage;
class CMilSurfaceBrushDuce;
class CMilVisualSurfaceDuce;
struct IMILBitmapSource;

// Where a surface brush's source lies in a visual, before the brush's transform.
struct BrushLayout
{
    float sourceWidth, sourceHeight;    // in the source's units
    CMilRectF rcWhole;                  // the whole source
    CMilRectF rcShown;                  // cut to the visual
    float rgVisualToSource[6];          // a scale and an offset
};

// A brush's source as a bitmap.
struct BrushTexture
{
    IMILBitmapSource *pBitmap;          // a reference; nullptr: nothing to draw
    bool fOpaque;                       // its alpha means nothing
    bool fClamp;                        // sampled within rcClamp, else within rcSource
    float width, height;                // the bitmap's
    float texelsX, texelsY;             // texels a unit of the source
    CMilRectF rcSource;                 // the source in the bitmap's texels
    CMilRectF rcClamp;
};

class CMilCompositionBrushDuce : public CMilSlaveResource
{
public:
    explicit CMilCompositionBrushDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    virtual HRESULT Draw(CDrawingContext *pContext, float width, float height) const = 0;
    virtual bool HasBackdropBlur() const { return false; }
    // Whether the composition lights are drawn by the brush rather than on what it draws (docs/Lighting.md).
    virtual bool TakesLight() const { return false; }
    // Whether it surely draws nothing now, for the context's visual.
    virtual bool IsTransparent(CDrawingContext *pContext, float width, float height) const
    {
        UNREFERENCED_PARAMETER(pContext);
        UNREFERENCED_PARAMETER(width);
        UNREFERENCED_PARAMETER(height);
        return false;
    }
    // OpenDWM (docs/accent-plan.md §10): the backdrop it blurs is its window's (19041's host backdrop brush).
    virtual bool HasWindowBackdrop() const { return false; }

    static CMilRectF GetBounds(float width, float height) { return CMilRectF(0.0f, 0.0f, width, height); }
    static HRESULT FillColorRect(CDrawingContext *pContext, const CMilRectF &rc, const D3DCOLORVALUE &srgbColor,
                                 float rOpacity);
    // What a brush drawn from images does in the bounds pass.
    static HRESULT FillBounds(CDrawingContext *pContext, const CMilRectF &rc);
    // A brush's transform for a visual of the size; nullptr: the identity.
    static void GetTransformMatrix(CMilTransformDuce *pTransform, float width, float height, CMILMatrix *pMatrix);

    // One colour all over (sRGB, not premultiplied).
    virtual bool TryGetSolidColor(D3DCOLORVALUE *pColor) const
    {
        UNREFERENCED_PARAMETER(pColor);
        return false;
    }
    // The surface brush whose layout a nine-grid over this brush divides; nullptr: it divides the visual.
    virtual const CMilSurfaceBrushDuce *GetLayoutBrush() const { return nullptr; }
    // The brush over an area of the size, as a new bitmap of rScaleX by rScaleY pixels a unit.
    HRESULT RenderTexture(CDrawingContext *pContext, float width, float height, float rScaleX, float rScaleY,
                          BrushTexture *pTexture) const;

protected:
    // rgToSource: the destination's space to the source's units. pMaskColor: the colour times the texture's alpha.
    static HRESULT DrawTexture(CDrawingContext *pContext, const CMilRectF &rcDest, const float (&rgToSource)[6],
                               const BrushTexture &texture, const MilBitmapSampling &sampling,
                               const D3DCOLORVALUE *pMaskColor, float rOpacity, UINT edgeFlags);
    // A brush over the target's pixels rc.
    static HRESULT RenderImage(const CMilCompositionBrushDuce *pBrush, float width, float height, const RECT &rc,
                               CContentImage *pImage);
};

class CMilColorBrushDuce : public CMilCompositionBrushDuce
{
public:
    explicit CMilColorBrushDuce(CComposition *pComposition) : CMilCompositionBrushDuce(pComposition) {}

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    HRESULT Draw(CDrawingContext *pContext, float width, float height) const override;

    HRESULT ProcessSetColor(CMilSlaveHandleTable *pTable, const MILCMD_COLORBRUSH_SETCOLOR *pCmd);
    HRESULT SetProperty(UINT property, UINT valueType, const float *pValue);
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const;
    bool TryGetSolidColor(D3DCOLORVALUE *pColor) const override
    {
        *pColor = m_color;
        return true;
    }

    D3DCOLORVALUE m_color;          // sRGB, not premultiplied
};

class CMilSurfaceBrushDuce : public CMilCompositionBrushDuce
{
public:
    explicit CMilSurfaceBrushDuce(CComposition *pComposition);
    ~CMilSurfaceBrushDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    void UnRegisterNotifiers() override;
    HRESULT Draw(CDrawingContext *pContext, float width, float height) const override;

    HRESULT ProcessSetSurface(CMilSlaveHandleTable *pTable, const MILCMD_SURFACEBRUSH_SETSURFACE *pCmd);
    HRESULT ProcessSetStretch(CMilSlaveHandleTable *pTable, const MILCMD_SURFACEBRUSH_SETSTRETCH *pCmd);
    HRESULT ProcessSetAlignment(CMilSlaveHandleTable *pTable, const MILCMD_SURFACEBRUSH_SETALIGNMENT *pCmd);
    HRESULT ProcessSetTransform(CMilSlaveHandleTable *pTable, const MILCMD_SURFACEBRUSH_SETTRANSFORM *pCmd);
    HRESULT ProcessSetInterpolation(CMilSlaveHandleTable *pTable, const MILCMD_SURFACEBRUSH_SETINTERPOLATION *pCmd);

    HRESULT ProcessSetSnapToPixels(CMilSlaveHandleTable *pTable, const MILCMD_SURFACEBRUSH_SETSNAPTOPIXELS *pCmd);
    HRESULT SetProperty(UINT property, UINT valueType, const float *pValue);
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const;
    const CMilSurfaceBrushDuce *GetLayoutBrush() const override { return this; }

    // Also for CMilNineGridBrushDuce and CMilMaskBrushDuce.
    HRESULT DrawSurface(CDrawingContext *pContext, float width, float height, const D3DCOLORVALUE *pMaskColor,
                        float rOpacity) const;
    bool GetSourceSize(float *pWidth, float *pHeight) const;
    bool GetLayout(float width, float height, BrushLayout *pLayout) const;
    bool HasTransform(float width, float height, CMILMatrix *pMatrix) const;
    HRESULT GetTexture(float rScaleX, float rScaleY, BrushTexture *pTexture) const;
    MilBitmapSampling GetSampling() const;
    HRESULT DrawGroup(CDrawingContext *pContext, float width, float height) const;

    // The surface: a composition surface's bitmap, a primitive group (a virtual surface's tiles), a visual surface, or none.
    CMilCompositionSurfaceBitmapDuce *m_pSurface;
    CMilPrimitiveGroupDuce *m_pGroup;
    CMilVisualSurfaceDuce *m_pVisualSurface;
    CMilTransformDuce *m_pTransform;
    int m_rcSource[4];              // left, top, right, bottom in texels (all 0: full surface)
    UINT m_stretch;                 // MilCompositionStretch (default Uniform = 2)
    float m_horizontalRatio;        // default 0.5f
    float m_verticalRatio;          // default 0.5f
    UINT m_interpolationMode;       // the brush's own (0x180061F28: linear), not the visual's
    bool m_fSnapToPixels;
};

class CMilNineGridBrushDuce : public CMilCompositionBrushDuce
{
public:
    explicit CMilNineGridBrushDuce(CComposition *pComposition);
    ~CMilNineGridBrushDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    void UnRegisterNotifiers() override;
    HRESULT Draw(CDrawingContext *pContext, float width, float height) const override;
    bool HasBackdropBlur() const override;
    bool HasWindowBackdrop() const override;

    HRESULT ProcessSetSource(CMilSlaveHandleTable *pTable, const MILCMD_NINEGRIDBRUSH_SETSOURCE *pCmd);
    HRESULT ProcessSetInset(CMilSlaveHandleTable *pTable, const MILCMD_NINEGRIDBRUSH_SETINSET *pCmd);
    HRESULT ProcessSetHollow(CMilSlaveHandleTable *pTable, const MILCMD_NINEGRIDBRUSH_SETHOLLOW *pCmd);
    // MilProperties: the insets.
    HRESULT SetProperty(UINT property, UINT valueType, const float *pValue);
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const;

    HRESULT DrawGrid(CDrawingContext *pContext, float width, float height, const D3DCOLORVALUE *pMaskColor,
                     float rOpacity) const;

    CMilCompositionBrushDuce *m_pSource;
    float m_left, m_leftScale;
    float m_top, m_topScale;
    float m_right, m_rightScale;
    float m_bottom, m_bottomScale;
    bool m_fIsCenterHollow;

private:
    float *TryGetInset(UINT property);
};

class CMilMaskBrushDuce : public CMilCompositionBrushDuce
{
public:
    explicit CMilMaskBrushDuce(CComposition *pComposition)
        : CMilCompositionBrushDuce(pComposition), m_pSource(nullptr), m_pMask(nullptr)
    {
    }
    ~CMilMaskBrushDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    void UnRegisterNotifiers() override;
    HRESULT Draw(CDrawingContext *pContext, float width, float height) const override;
    bool HasBackdropBlur() const override;
    bool HasWindowBackdrop() const override;

    HRESULT ProcessSetSource(CMilSlaveHandleTable *pTable, const MILCMD_MASKBRUSH_SETSOURCE *pCmd);
    HRESULT ProcessSetMask(CMilSlaveHandleTable *pTable, const MILCMD_MASKBRUSH_SETMASK *pCmd);

    CMilCompositionBrushDuce *m_pSource;
    CMilCompositionBrushDuce *m_pMask;

private:
    static HRESULT DrawSurfaceThroughSurface(CDrawingContext *pContext, float width, float height,
                                             const CMilSurfaceBrushDuce &source, const CMilSurfaceBrushDuce &mask,
                                             float rOpacity);
};

class CMilBackdropBrushDuce : public CMilCompositionBrushDuce
{
public:
    explicit CMilBackdropBrushDuce(CComposition *pComposition) : CMilCompositionBrushDuce(pComposition) {}

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    HRESULT Draw(CDrawingContext *pContext, float width, float height) const override;
    bool HasBackdropBlur() const override { return true; }
};

// 19041's CWindowBackdropBrush (Windows.UI.Composition's host backdrop brush): what lies behind its top-level window,
// not what the window drew under it (docs/accent-plan.md §10).
class CMilWindowBackdropBrushDuce : public CMilBackdropBrushDuce
{
public:
    explicit CMilWindowBackdropBrushDuce(CComposition *pComposition) : CMilBackdropBrushDuce(pComposition) {}

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    bool HasWindowBackdrop() const override { return true; }
};

class CMilEffectBrushDuce : public CMilCompositionBrushDuce
{
public:
    static const UINT c_cMaxInputs = 8;

    explicit CMilEffectBrushDuce(CComposition *pComposition);
    ~CMilEffectBrushDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    void UnRegisterNotifiers() override;
    HRESULT Draw(CDrawingContext *pContext, float width, float height) const override;
    bool HasBackdropBlur() const override;
    bool HasWindowBackdrop() const override;

    HRESULT ProcessSetInput(CMilSlaveHandleTable *pTable, const MILCMD_EFFECTBRUSH_SETINPUT *pCmd);
    HRESULT ProcessSetPropertySet(CMilSlaveHandleTable *pTable, const MILCMD_EFFECTBRUSH_SETPROPERTYSET *pCmd);
    HRESULT ProcessSetTemplate(CMilSlaveHandleTable *pTable, const MILCMD_EFFECTBRUSH_SETTEMPLATE *pCmd);
    // As a layer visual's effect (LayerEffects.h): its inputs without a brush are content, a layer of the visual, over the
    // target's pixels rc. The layer as it is where the brush has no graph to draw.
    HRESULT DrawLayer(CDrawingContext *pContext, float width, float height, const CEffectGraph::Space &space, const RECT &rc,
                      const FilterEffectImage &content, FilterEffectImage *pOutput) const;
    bool TakesLight() const override;
    bool IsTransparent(CDrawingContext *pContext, float width, float height) const override;
    bool SpreadsPixels() const;
    bool TryGetTintColor(D3DCOLORVALUE *pColor) const;
    bool TryGetSolidColor(D3DCOLORVALUE *pColor) const override;
    const CMilSurfaceBrushDuce *GetLayoutBrush() const override;

    CMilCompositionBrushDuce *m_rgpInputs[c_cMaxInputs];
    CMilPropertyBagDuce *m_pPropertySet;
    CMilEffectTemplateDuce *m_pTemplate;

private:
    struct GraphClient;

    // The graph drawn as it is; nullptr: Windows 7's glass or the tint stands for it (Draw).
    const CEffectGraph *GetGraph() const;
    HRESULT DrawGraph(CDrawingContext *pContext, float width, float height, const CEffectGraph &graph) const;
};
