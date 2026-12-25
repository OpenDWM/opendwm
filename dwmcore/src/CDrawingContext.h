#pragma once

// docs/CDrawingContext.md: the render pass of one target. It owns the world transform, clip and layer stacks of the walk,
// plays each visual's render data as IDrawingContext calls, and turns them into calls on an IRenderTargetInternal. One
// frame: BeginFrame, Render (pre-compute, occlusion, one walk per dirty rectangle), EndFrame.

#include "CBaseClipStack.h"
#include "CBaseMatrix.h"
#include "CBaseMatrixStack.h"
#include "CBrushRealizer.h"
#include "CContextState.h"
#include "CGraphWalker.h"
#include "CMilSlaveResource.h"
#include "CMilVisual.h"
#include "DynArray.h"
#include "IDrawingContext.h"
#include "IMILRenderTarget.h"
#include "TMilRect.h"

class CColorKey;
class CComposition;
class CContentBounder;
class CContentImage;
class CMILBrushBitmap;
class CMILFactory;
class CMilFilterEffectDuce;
class COcclusionContext;
class CPreComputeContext;
class CShape;
struct PrimitiveMesh;

// The options a visual can override (decoded from CMilVisual +0x4C; bit i of fields says which fields count).
struct MilRenderOptions
{
    DWORD fields;                                       // +0x00
    MilBitmapInterpolationMode::Enum interpolationMode; // +0x04
    MilCompositingMode::Enum compositingMode;           // +0x08
    DWORD edgeMode;                                     // +0x0C 1: aliased (no prefiltering)
};

// PORT10: OpenDWM (docs/dcomp-plan.md D7c): how a DirectComposition primitive samples a bitmap (its state's sampler).
struct MilBitmapSampling
{
    MilBitmapInterpolationMode::Enum interpolationMode;
    MilBitmapWrapMode::Enum wrapMode;
};

// What PushLayer saved. The record is 0x50 bytes (the original's 0x48) on the stack and in m_layers.
struct CLayer
{
    IRenderTargetInternal *pPreviousTarget;     // +0x00 a reference
    IMILBitmapSource *pBitmap;                  // +0x08 the intermediate, after PopLayer
    int x;                                      // +0x10 of the intermediate on the target
    int y;                                      // +0x14
    BOOL fHasOffset;                            // +0x18
    float rOpacity;                             // +0x1C
    CMilSlaveResource *pColorTransform;         // +0x20 a colour transform value
    CShapeBase *pClip;                          // +0x28 the geometry clip, in world space after PushLayer
    // PORT10: OpenDWM (docs/FilterEffects.md): the visual's filter effect, drawn from the layer.
    const CMilFilterEffectDuce *pFilter;        // +0x30
    const CMilVisual *pLayerVisual;             // +0x38 OpenDWM (docs/LayerEffects.md): whose layer effects it gets
    CContentImage *pUnder;                      // +0x40 OpenDWM (EndSoftClip): the target's pixels under a soft clip
    DWORD dwFlags;                              // +0x48 bit 1: the layer is opaque to glass; bit 2: the saved flag
                                                //       0x10; bit 3: it has a colour transform; bit 4: the saved flag 4;
                                                //       bit 5: OpenDWM: pClip is a soft clip
};
static_assert(sizeof(CLayer) == 0x50, "CLayer layout");

class CDrawingContext : public IDrawingContext, public CMilSlaveResource, public IGraphIteratorSink
{
    friend class CModelRenderWalker;
    friend class CFilterEffectRenderer;         // PORT10: its intermediates (CreateIntermediate)
    friend class CContentImage;                 // OpenDWM: draws into images

public:
    enum StackStateType
    {
        StackState_Clip = 0,
        StackState_Transform = 1,
        StackState_BitmapLayer = 2,
        StackState_Layer = 3,
        StackState_RenderOptions = 4,
        StackState_NoModification = 5,
        StackState_SoftClipLayer = 6,       // OpenDWM: a layer of the target's whose clip is antialiased (EndSoftClip)
    };

    static HRESULT Create(CComposition *pComposition, CDrawingContext **ppContext);

    // Vtable 0x7FF4E176B40 ({for CMilSlaveResource}).
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

protected:
    HRESULT Initialize() override;

public:
    // Vtable 0x7FF4E17A710 ({for IDrawingContext}).
    HRESULT DrawRectangle(const MilPointAndSizeD &rc, CMilBrushDuce *pBrush, CMilSlaveResource *pRectAnimations) override;
    HRESULT DrawGlass(CMilGeometryDuce *pGeometry1, CMilGeometryDuce *pGeometry2, CMilGeometryDuce *pGeometry3,
                      CMilGeometryDuce *pGeometry4, const CCapturedGlassColorizationParameters *pColorization) override;
    // OpenDWM: 19041 Acrylic/backdrop blur drawn with Windows 7's glass blur (docs/win10-19041-plan.md §4 Decision #2).
    // fWindow: what lies behind the window the walk is in, not what is drawn so far (docs/accent-plan.md §10).
    HRESULT DrawBackdropBlur(const CMilRectF &rc, const D3DCOLORVALUE *pTint, float rOpacity, bool fWindow);
    HRESULT DrawGeometry(CMilBrushDuce *pBrush, CMilGeometryDuce *pGeometry) override;
    HRESULT DrawImage(CMilSlaveResource *pImage, const MilPointAndSizeD *prc, CMilSlaveResource *pRectAnimations) override;
    HRESULT DrawGlyphRun(CMilBrushDuce *pBrush, CGlyphRunResource *pGlyphRun) override;
    HRESULT DrawBitmap(CMilSlaveResource *pBitmap) override;
    HRESULT DrawScene3D(CMilScene3DDuce *pScene) override;
    HRESULT DrawMesh2D(CMilGeometry2DDuce *pGeometry, CMilImageSource *pImage) override;
    HRESULT DrawVisual(CMilVisual *pVisual) override;
    HRESULT DrawVisualContents(CMilVisual *pVisual);        // OpenDWM
    HRESULT DrawOcclusionRectangle(const MilPointAndSizeD &) override { return S_OK; }
    HRESULT PushClip(CMilGeometryDuce *pGeometry) override;
    HRESULT Pop() override;
    HRESULT PushOpacity(const double &rOpacity, CMilSlaveResource *pOpacityAnimations) override;
    HRESULT PushTransform(CMilTransformDuce *pTransform) override;
    BOOL IsBounding() override;
    void ApplyRenderState() override;

    // Vtable 0x7FF4E17B110 ({for IGraphIteratorSink}).
    HRESULT PreSubgraph(int *pfVisitChildren) override;
    HRESULT PostSubgraph() override;

    HRESULT BeginFrame(IMILRenderTarget *pTarget, BOOL fAntiAlias, const CBaseMatrix *pRotation);
    void EndFrame(bool fKeepTarget);
    HRESULT Render(CMilVisual *pRoot, IMILRenderTarget *pTarget, const D3DCOLORVALUE *pClearColor,
                   const CMilRectF &rcBounds, bool fFullRender, UINT cInvalid, const MilRectF *prgInvalid, int *pfPresentAll,
                   BOOL fUnused, bool fDirty, bool fOcclusion, DWORD dwCreateFlags, const CMilRectF *prcAccumulated,
                   DynArray<MilRectF> *prgAccumulated);
    HRESULT DrawVisualTree(CMilVisual *pVisual, const D3DCOLORVALUE *pClearColor, const CMilRectF *prcBounds, float rInflate,
                           bool fKeepInterpolation);
    HRESULT PreCompute(CMilVisual *pRoot, const CBaseMatrix *pBase, const CMilRectF *prcBounds, UINT cDirty,
                       const MilRectF *prgDirty, float rThreshold);
    HRESULT CalculateOcclusion(CMilVisual *pRoot, const CBaseMatrix *pBase, const CMilRectF *prcBounds, float rInflate);

    HRESULT PushRenderOptions(const MilRenderOptions *pOptions);
    void PopRenderOptions();
    HRESULT PushTransform(const CMILMatrix *pMatrix, bool fMultiply);
    // PORT10: OpenDWM's 3D transforms and z offsets (docs/dcomp-plan.md D4; CBaseMatrixStack::PushProjective).
    HRESULT PushTransform3D(const CMILMatrix *pMatrix);
    void PopTransform();
    HRESULT PushClipRect(const MilRectF &rc);
    // PORT10: OpenDWM: a primitive group's clip (CMilPrimitiveGroupDuce::Draw).
    HRESULT PushPrimitiveClip(const CMilRectF &rc, const CMILMatrix &matrix);
    void PopPrimitiveClip();
    // PORT10: OpenDWM's pFilter (D4): the visual's filter effect, drawn on the layer.
    HRESULT PushEffects(const double &rOpacity, CMilGeometryDuce *pClip, const CMilRectF *prcBounds,
                        CMilSlaveResource *pColorTransform, const CMilFilterEffectDuce *pFilter = nullptr,
                        const CMilVisual *pLayerVisual = nullptr);
    HRESULT PopEffects();

    HRESULT FillShapeWithBitmap(IMILBitmapSource *pBitmap, const CBaseMatrix *pMatrix, CShapeBase *pShape,
                                IMILEffectList *pEffects, TMILFlagsEnum<MilSourceModification::FlagsEnum> flags,
                                CColorKey *pColorKey, MilBitmapWrapMode::Enum wrapMode);
    // PORT10: OpenDWM: a primitive group's surface through its mask (CMilPrimitiveGroupDuce::Draw): the mesh filled
    // with pBitmap through pEffects, times pMask's alpha at maskMesh's texture coordinates, each sampled as given.
    HRESULT FillMeshWithBitmapThroughMask(const PrimitiveMesh &mesh, IMILBitmapSource *pBitmap,
                                          const MilBitmapSampling &bitmapSampling, IMILEffectList *pEffects,
                                          const PrimitiveMesh &maskMesh, IMILBitmapSource *pMask,
                                          const MilBitmapSampling &maskSampling);
    // PORT10: OpenDWM (docs/PrimitiveMesh.md, D7c-edges): the transform a primitive's mesh is built for, and the mesh
    // filled with pBitmap (sampled at its texture coordinates, through pEffects) or with *pColor, times its coverage.
    void GetWorldToDevice(CBaseMatrix *pMatrix);
    // PORT10: OpenDWM (D7c-edges): whether the visual drawn has hard borders, so that its primitives draw aliased.
    bool HasHardBorders() const;
    HRESULT FillPrimitiveMesh(const PrimitiveMesh &mesh, IMILBitmapSource *pBitmap, IMILEffectList *pEffects,
                              const MilBitmapSampling &sampling, const D3DCOLORVALUE *pColor);
    // PORT10: OpenDWM: fast batched path for a DirectComposition layer primitive (mask, translucent or opaque surface)
    // that bakes sRGB tint/alpha into vertex diffuse on sRGB hardware targets, avoiding per-primitive effect lists and
    // draw calls.
    HRESULT FillPrimitiveMeshLayer(const PrimitiveMesh &mesh, IMILBitmapSource *pBitmap, bool fMask, bool fOpaque,
                                   const float (&rgColor)[3], float alpha, const MilBitmapSampling &sampling);
    HRESULT FlushPrimitiveBatch();
    HRESULT DrawBitmap(IMILBitmapSource *pBitmap, const MilRectF *prcSource, const MilRectF *prcDest, int order,
                       TMILFlagsEnum<MilSourceModification::FlagsEnum> flags);
    HRESULT DrawBitmap(CMilSlaveResource *pBitmap, MilBitmapWrapMode::Enum wrapMode);
    HRESULT DrawBitmapWithPartialOcclusion(IMILBitmapSource *pBitmap, const MilRectF *prcSource, const MilRectF *prcDest,
                                           IMILEffectList *pEffects, int order,
                                           TMILFlagsEnum<MilSourceModification::FlagsEnum> flags);
    HRESULT DrawShape(CShapeBase *pShape, CMilBrushDuce *pBrush);
    HRESULT DrawRectangle(D3DCOLORVALUE *pColor, MilPointAndSizeF *prc);
    HRESULT GetBitmapSource(CMilSlaveResource *pImage, CMilRectF *prcBounds, IMILBitmapSource **ppBitmap);
    HRESULT GetBrushRealizer(CMilSlaveResource *pBrush, const BrushContext *pBrushContext, CBrushRealizer **ppRealizer);
    bool IsOccluded(CMilRectF *prc, int order);
    bool GetClippedWorldSpaceBounds(const CMilRectF *prcLocal, CMilRectF *prcWorld, CMilRectF *prcOccluderTest);
    CMilVisual *GetCurrentVisual() const;

    HRESULT Begin3D(const CMilRectF &rcViewport, const CMilRectF &rcBounds);
    HRESULT End3D();
    void Get3DBrushContext(const CMilRectF &rcBounds, const CMILMatrix *pMatrix, BrushContext **ppContext);

    const MilRectF *GetDirtyRegion();
    UINT GetDirtyRegionCount();
    UINT GetDirtyRectCount() const { return m_cOutRects; }
    const MilRectF *GetDirtyRects() const { return m_rgOutRects; }
    CMilRectF GetOccludedDirtyRegion(COcclusionContext *pOcclusion, UINT iCluster, bool *pfVisible);

    int GetOcclusionOrder() const { return m_order; }
    COcclusionContext *GetOcclusionContext() const { return m_pOcclusion; }
    IRenderTargetInternal *GetRenderTarget() const { return m_pRenderTarget; }
    CContextState *GetContextState() { return &m_contextState; }
    BrushContext *GetBrushContext() { return &m_brushContext; }
    CContentBounder *GetContentBounder() const { return m_pContentBounder; }
    // PORT10: OpenDWM (docs/dcomp-plan.md D4): the opacity the visuals of multiply opacity above the current one leave
    // to its content, which a DirectComposition content draws with (1 elsewhere).
    float GetContentOpacity() const { return m_rContentOpacity; }
    // PORT10: OpenDWM (D7c): the interpolation the render options give now (a visual's, VISUAL_SETRENDEROPTIONS).
    MilBitmapInterpolationMode::Enum GetInterpolationMode() const { return m_renderOptions.interpolationMode; }
    // PORT10: OpenDWM (D7b): the heat-map colour of the innermost heat-mapped visual the walk is in, which the primitive
    // groups below it draw in (CMilVisual's MilVisualOptions::HeatMap; a D2D colour), or NULL outside them.
    const D3DCOLORVALUE *GetHeatMapColor() const { return m_heatMapColors.GetTopByReference(); }

    // PORT10: OpenDWM (docs/Lighting.md): the visual whose content is being drawn; the setter returns the one before it.
    const CMilVisual *GetContentVisual() const { return m_pContentVisual; }
    const CMilVisual *SetContentVisual(const CMilVisual *pVisual)
    {
        const CMilVisual *pPrevious = m_pContentVisual;
        m_pContentVisual = pVisual;
        return pPrevious;
    }

    void MarkComposeTopContent() { m_flags2 |= 2; }
    void MarkOffscreenRender() { m_flags2 |= 0x10; }
    void ReleaseReference() { Release(); }

protected:
    explicit CDrawingContext(CComposition *pComposition);
    ~CDrawingContext() override;

private:
    void Uninitialize();
    void ReleaseLayers();
    void DbgReadControlFlags();
    HRESULT ChangeRenderTarget(IRenderTargetInternal *pTarget);
    void GetClipBoundsWorld(CMilRectF *prc);
    float GetEffectiveAlpha(const CMilVisual *pVisual);
    BOOL HasEffects(CMilVisual *pVisual, float rAlpha);
    HRESULT PushClipStackState();
    void PopClip(int fPopState);
    HRESULT PushExactClip(const MilRectF &rc, int fPushState);
    HRESULT PushTransformStackStateAndInvalidate();
    HRESULT PushOffset(float dx, float dy);
    HRESULT PushTransformPostOffset(float dx, float dy);
    HRESULT PushNoModificationLayer();
    HRESULT GetLayerClip(const CShapeBase &clip, CMilRectF *prcClip, CShape **ppWorldClip, bool *pfEmpty);
    HRESULT PushTargetLayer(const CLayer &layer, const CMilRectF &rcClip, CShape *pWorldClip, CContentImage *pUnder,
                            bool *pfBegan);
    HRESULT PushIntermediateLayer(CLayer *pLayer, const CMilRectF &rcClip, const MilPointAndSizeL &rcInt,
                                  CShape *pWorldClip, bool fSoftClip);
    HRESULT PushLayer(CLayer *pLayer);
    HRESULT PopLayer(CLayer *pLayer);
    HRESULT DrawLayer(const CLayer *pLayer, IMILEffectList *pEffects);
    HRESULT PushBitmapLayerWorker(CLayer *pLayer);
    HRESULT PopBitmapLayerWorker(CLayer *pLayer);
    void TemporarilySetWorldTransform(const CBaseMatrix &matrix);
    HRESULT FillOrStrokeShape(CShapeBase *pShape, const MilPointAndSizeD *prcParams, const CMilRectF *prcBounds,
                              CMilSlaveResource *pBrush);
    HRESULT FillAndStrokeShapeForBounds(CShapeBase *pShape, CMilBrushDuce *pBrush);
    bool CheckForDrawingWithProtectedImageBrush(CMilSlaveResource *pBrush);
    HRESULT DrawRectangleOverlay(CMilRectF *prc);
    HRESULT DrawRedrawRegion(CMilVisual *pVisual);
    HRESULT CopyFrontToBackBuffer(IMILRenderTarget *pTarget, DynArray<MilRectF> *prgRects, const CMilRectF *prc, DWORD dwFlags);
    HRESULT CopyFrontToBackBufferHelper(IMILRenderTarget *pTarget, DynArray<MilRectF> *prgRects, DWORD dwFlags);
    void UpdateInvalidRegion(const CMilRectF *prcPrevious, const CMilRectF *prcInvalid, CMilRectF *prgOut, UINT *pcOut);

    // PORT10: OpenDWM (docs/dcomp-plan.md D4): the content of a visual whose plane is seen in perspective.
    bool IsTopProjective() const;
    // PORT10: OpenDWM: whether the visual's plane, the matrix stack's top, shows its back: another side than m_fFacing.
    bool IsBackface() const;
    // PORT10: OpenDWM: under a content opacity of rOuter, the opacity of the visual's layer (1: none), and the content
    // opacity in it.
    void GetOpacities(const CMilVisual *pVisual, float rOuter, float *prLayer, float *prContent);
    HRESULT RenderProjectedContent(CMilVisual *pVisual);
    HRESULT RenderContentToIntermediate(CMilVisual *pVisual, const CMILMatrix &matToIntermediate, UINT cx, UINT cy,
                                        IMILBitmapSource **ppBitmap);
    HRESULT DrawProjectedBitmap(IMILBitmapSource *pBitmap, const CMilRectF &rc, float rScale, const CBaseMatrix &matWorld,
                                const CMilRectF &rcVisible);
    // PORT10: OpenDWM (docs/dcomp-plan.md D4, D7d): an intermediate of the target's format, cleared.
    HRESULT CreateIntermediate(UINT cx, UINT cy, IMILRenderTargetBitmap **ppBitmapTarget,
                               IRenderTargetInternal **ppTarget,
                               DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN);
    // PORT10: OpenDWM's filter effects (docs/FilterEffects.md): effect space for the current visual (its origin on the
    // target, where the visual drew in it); the layer of a filter effect (what its graph reads of the drawing for the
    // pixels that show); the graph drawn from it, in its place.
    void GetFilterEffectSpace(const CMilVisual *pVisual, POINT *pptOrigin, CMilRectF *prcContent) const;
    void GetFilterEffectLayerRect(const CMilFilterEffectDuce *pFilter, CMilRectF *prc) const;
    void RenderFilterEffect(CLayer *pLayer);
    void RenderLayerEffects(CLayer *pLayer);
    bool IsSoftClip(const CShapeBase &clip) const;
    HRESULT CaptureUnderClip(const RECT &rc, CContentImage **ppUnder);
    HRESULT EndSoftClip(const CShapeBase &worldClip, CContentImage *pUnder);

    // PORT10: OpenDWM: DComp primitive mesh batching (reduces per-visual DrawIndexed calls on shared atlases/solids).
    struct PrimitiveBatch;
    bool CanBatchPrimitive(const CBaseMatrix &matWorld) const;
    HRESULT AppendPrimitiveToBatch(const PrimitiveMesh &mesh, IMILBitmapSource *pBitmap, bool fMask, bool fOpaque,
                                   const MilBitmapSampling &sampling, DWORD dwColorRGBA);
    void ResetPrimitiveBatch();
    HRESULT EnsureMaskAlphaSplatEffects(IMILEffectList **ppEffects);
    HRESULT EnsureOpaqueAlphaOneEffects(IMILEffectList **ppEffects);

    struct RenderOptionsRecord
    {
        BYTE fPrefilterEnable;      // +0x00
        BYTE fFlag20;               // +0x01
        BYTE fFlag40;               // +0x02
        BYTE fFlag80;               // +0x03
        BYTE fClearType;            // +0x04
        DWORD interpolationMode;    // +0x08
        DWORD compositingMode;      // +0x0C
    };

    // PORT10: OpenDWM (docs/accent-plan.md §10): an active window-backdrop scope on m_backdropStack, opened by the
    // outermost TYPE_WINDOWNODE or by a visual carrying VISUAL_SETWINDOWBACKGROUNDTREATMENT (0x1B3).
    struct BackdropScope
    {
        CMilVisual *pVisual;
        bool fCaptured;             // true: a c_uWindowBackdropLayer capture layer was pushed on the render target
    };

public:
    CComposition *m_pComposition;                                           // +0x030 a reference
    CMILFactory *m_pFactory;                                                // +0x038 a reference
    BitmapRenderOptions m_renderOptions;                                    // +0x040
    CContextState m_contextState;                                           // +0x0A8
    IRenderTargetInternal *m_pRenderTarget;                                 // +0x328 a reference
    CWatermarkStack<StackStateType, 64, 2, 10> m_stateStack;                // +0x330
    CBaseMatrixStack m_matrixStack;                                         // +0x350
    CWatermarkStack<CLayer, 64, 2, 10> m_layers;                            // +0x370
    CWatermarkStack<RenderOptionsRecord, 64, 2, 10> m_renderOptionsStack;   // +0x390
    CClipStack<CoordinateSpace::PageInPixels> m_clipStack;                  // +0x3B0
    DWORD m_dwTargetType;                                                   // +0x3D8
    CBrushRealizer *m_pNullBrush;                                           // +0x3E0
    CGraphIterator *m_pWalker;                                              // +0x3E8
    CBaseMatrix m_matBase;                                                  // +0x3F0
    BrushContext m_brushContext;                                            // +0x430
    BrushContext m_brushContext3D;                                          // +0x520
    CContentBounder *m_pContentBounder;                                     // +0x610
    CPreComputeContext *m_pPreCompute;                                      // +0x618
    CMILBrushBitmap *m_pBitmapBrush;                                        // +0x620
    MilRectF m_rgOutRects[8];                                               // +0x628
    UINT m_cOutRects;                                                       // +0x6A8
    float m_rInflate;                                                       // +0x6AC
    COcclusionContext *m_pOcclusion;                                        // +0x6B0
    int m_order;                                                            // +0x6B8
    BYTE m_flags;                                                           // +0x6BC see the docs
    BYTE m_flags2;                                                          // +0x6BD see the docs
    CMilRectF m_rcRender;                                                   // +0x6C0
    // PORT10: OpenDWM (D4's visual modes): GetContentOpacity, the side IsBackface compares with, and both above each
    // visual the walk is in.
    float m_rContentOpacity;                                                // +0x6D0
    bool m_fFacing;                                                         // +0x6D4 IsBackface's
    struct SubgraphState
    {
        float rContentOpacity;
        bool fFacing;
    };
    CWatermarkStack<SubgraphState, 64, 2, 10> m_subgraphStates;             // +0x6D8
    // PORT10: OpenDWM (D7b, DirectComposition's diagnostics): the heat-map colours of the visuals the walk is in
    // (GetHeatMapColor), and the frame's dirty rectangle while Render's walk redraws it (DrawRedrawRegion; NULL in other
    // walks).
    CWatermarkStack<D3DCOLORVALUE, 2, 2, 2> m_heatMapColors;                // +0x6F8
    const CMilRectF *m_prcRedrawRegionDirty;                                // +0x718
    // PORT10: OpenDWM (docs/accent-plan.md §10): active window-backdrop scopes in the current DrawSubtree walk.
    // m_backdropBase marks the start of the current walk's scopes (nested intermediate walks start clean).
    CWatermarkStack<BackdropScope, 4, 2, 2> m_backdropStack;                // +0x720
    UINT m_backdropBase;                                                    // +0x740
    // PORT10: OpenDWM: batched DComp primitive meshes and cached constant effect lists for mask/opaque batching.
    PrimitiveBatch *m_pPrimitiveBatch;                                      // +0x748
    IMILEffectList *m_pMaskAlphaSplatEffects;                               // +0x750
    IMILEffectList *m_pOpaqueAlphaOneEffects;                               // +0x758
    const CMilVisual *m_pContentVisual;                                     // +0x760 OpenDWM (GetContentVisual)
};
static_assert(offsetof(CDrawingContext, m_pComposition) == 0x30, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_renderOptions) == 0x40, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_contextState) == 0xA8, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_pRenderTarget) == 0x328, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_clipStack) == 0x3B0, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_dwTargetType) == 0x3D8, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_matBase) == 0x3F0, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_brushContext) == 0x430, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_brushContext3D) == 0x520, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_pContentBounder) == 0x610, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_rgOutRects) == 0x628, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_pOcclusion) == 0x6B0, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_flags) == 0x6BC, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_rcRender) == 0x6C0, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_rContentOpacity) == 0x6D0, "CDrawingContext layout");
static_assert(offsetof(CDrawingContext, m_heatMapColors) == 0x6F8, "CDrawingContext layout");
static_assert(sizeof(CDrawingContext) == 0x768, "CDrawingContext layout");    // the original's is 0x6D0

extern int g_fDirtyRegion_Enabled;              // 0x7FF4E18CE60 1
extern int g_fDirtyRegion_ClearBackBuffer;      // 0x7FF4E18CE78
extern int g_fDirtyRegion_ShowDirtyRegions;     // 0x7FF4E18CE88
extern int g_fTranslucent_DrawShape;            // 0x7FF4E18CE94
extern int g_fUseDebugClearColorIfNoClear;      // 0x7FF4E18D684
extern int g_fTranslucent_DrawBitmap;           // 0x7FF4E18D690
