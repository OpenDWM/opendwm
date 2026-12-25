#pragma once

// docs/CWindowNode.md: the visual of a redirected window (type 0x13). It shows the newest of the window's content sources:
// the GDI sprite (with its clip), a logical surface, a flip chain, a flip-model surface or a window render target, under
// the node's own render data, and turns the sources' updates into dirty rectangles.

#include "CColorKey.h"
#include "CGenericTableMap.h"
#include "CMilVisual.h"
#include "CDrawingContext.h"

class CDxAccumulationContext;
class CMILMatrix;
class CDxFlipModelSurface;
class CFlipChain;
class CMilCompositionSurfaceBitmapDuce;
class CMilGdiSpriteBitmap;
class CMilImageSource;
class CMilPathGeometryDuce;
class CShape;
class CShapeBase;
class CWindowRenderTarget;
class ResponseItem;

// The response policies of AddResponseToOutstandingDxSurfaces (CPresentHistory).
struct AnyMatchPolicy
{
};

struct ProcessTokenMatchPolicy
{
    UINT tokenId;       // the async flush's token
};

class CWindowNode : public CMilVisual
{
public:
    // A DX present waiting for its token (0x58 bytes).
    struct PendingDxUpdate
    {
        PendingDxUpdate(ULARGE_INTEGER token, LUID luidAdapter, void *hSurface, const CMilRectF &rc, ULONG processToken);
        ~PendingDxUpdate();
        void ReleaseResponses();

        bool m_fComplete;                       // +0x00
        ULARGE_INTEGER m_token;                 // +0x08
        LUID m_luidAdapter;                     // +0x10
        void *m_hSurface;                       // +0x18
        CMilRectF m_rc;                         // +0x20
        ULONG m_processToken;                   // +0x30
        DynArray<ResponseItem *, 0> m_responses;    // +0x38 a reference and a DX surface reference on each
    };
    static_assert(offsetof(PendingDxUpdate, m_responses) == 0x38, "PendingDxUpdate layout");
    static_assert(sizeof(PendingDxUpdate) == 0x58, "PendingDxUpdate layout");

    // A record of m_tokenTable (0x30 bytes): one flip chain's pending presents, by its token id.
    struct TokenToUpdateListRecord
    {
        void ClearUpdates();

        ULONG m_tokenId;                        // +0x00
        CFlipChain *m_pFlipChain;               // +0x08 a reference
        DynArray<PendingDxUpdate, 0> m_updates; // +0x10
    };
    static_assert(sizeof(TokenToUpdateListRecord) == 0x30, "TokenToUpdateListRecord layout");

    explicit CWindowNode(CComposition *pComposition);
    ~CWindowNode() override;

    // Vtable {for CMilSlaveResource} 0x7FF4E1778A0.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                                       // +0x30
    void SetZ(int z) override;                                                                  // +0x70
    HRESULT GetContentBounds(CContentBounder *pBounder, CMilRectF *prcBounds, bool *pfFlag) override;   // +0x80
    HRESULT CollectOcclusion(COcclusionContext *pContext) override;                             // +0x88
    HRESULT RenderContent(CDrawingContext *pContext) override;                                  // +0x90
    HRESULT CollectAdditionalDirtyRegion(CDirtyRegion2 *pRegion,
                                         const CMatrix<CoordinateSpace::LocalRenderingHPC,
                                                       CoordinateSpace::PageInPixels> *pMatrix,
                                         MilBitmapInterpolationMode::Enum interpolationMode,
                                         const CRectF<CoordinateSpace::PageInPixels> *prcClip) override;  // +0x98

    HRESULT Detach();
    void UnRegisterNotifierPublic(CMilSlaveResource *pSource) { UnRegisterNotifierInternal(pSource); }

    HRESULT ProcessCreate(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_CREATE *pCmd);
    HRESULT ProcessDetach(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_DETACH *pCmd);
    HRESULT ProcessFlushDxUpdates(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_FLUSHDXUPDATES *pCmd);
    HRESULT ProcessSetBounds(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETBOUNDS *pCmd);
    HRESULT ProcessAddDirtyRegion(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_ADDDIRTYREGION *pCmd,
                                  const void *pvData, UINT cbData);
    HRESULT ProcessUpdateSpriteHandle(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_UPDATESPRITEHANDLE *pCmd);
    HRESULT ProcessNotifyDxUpdate(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_NOTIFYDXUPDATE *pCmd);
    HRESULT ProcessSetSpriteImage(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETSPRITEIMAGE *pCmd);
    HRESULT ProcessSetDxImage(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETDXIMAGE *pCmd);
    HRESULT ProcessSetLogicalSurfaceImage(CMilSlaveHandleTable *pTable,
                                          const MILCMD_WINDOWNODE_SETLOGICALSURFACEIMAGE *pCmd);
    HRESULT ProcessSetSpriteClip(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETSPRITECLIP *pCmd);
    HRESULT ProcessSetDxClip(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETDXCLIP *pCmd);
    HRESULT ProcessSetSourceModifications(CMilSlaveHandleTable *pTable,
                                          const MILCMD_WINDOWNODE_SETSOURCEMODIFICATIONS *pCmd);
    HRESULT ProcessSetAlphaMargins(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETALPHAMARGINS *pCmd);
    HRESULT ProcessSetComposeOnce(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETCOMPOSEONCE *pCmd);
    HRESULT ProcessCopyCompositorOwnedResources(CMilSlaveHandleTable *pTable,
                                                const MILCMD_WINDOWNODE_COPYCOMPOSITOROWNEDRESOURCES *pCmd);
    HRESULT ProcessSetMaximizedClipMargins(CMilSlaveHandleTable *pTable,
                                           const MILCMD_WINDOWNODE_SETMAXIMIZEDCLIPMARGINS *pCmd);
    HRESULT ProcessNotifyVisRgnUpdate(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_NOTIFYVISRGNUPDATE *pCmd);
    HRESULT ProcessSetDxAlpha(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETDXALPHA *pCmd);
    HRESULT ProcessSetDxFlipModelSurface(CMilSlaveHandleTable *pTable,
                                         const MILCMD_WINDOWNODE_SETDXFLIPMODELSURFACE *pCmd);
    HRESULT ProcessProtectContent(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_PROTECTCONTENT *pCmd);
    HRESULT ProcessNotifyDxImmediateUpdate(CMilSlaveHandleTable *pTable,
                                           const MILCMD_WINDOWNODE_NOTIFYDXIMMEDIATEUPDATE *pCmd);
    // PORT10: OpenDWM's DirectComposition hwnd targets (docs/dcomp-plan.md §5.4 item 2, D2f).
    HRESULT ProcessAttachDCompTarget(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_ATTACHDCOMPTARGET *pCmd);
    HRESULT ProcessDetachDCompTarget(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_DETACHDCOMPTARGET *pCmd);
    HRESULT ProcessSetDCompTargetClip(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETDCOMPTARGETCLIP *pCmd,
                                      const void *pvData, UINT cbData);
    // After each kernel frame's commands (KernelFrame): the targets whose visual the stream had not made yet.
    static void ResolvePendingDCompTargets();
    // PORT10: OpenDWM's FlipEx content (docs/win10-plan.md §4, "Windowed DX content on 10240").
    HRESULT ProcessSetCompositionSurface(CMilSlaveHandleTable *pTable,
                                         const MILCMD_WINDOWNODE_SETCOMPOSITIONSURFACE *pCmd);

    HRESULT AddLocalDirtyRect(const MilRectF &rc);
    HRESULT NotifyDirtySurface(const RECT *prgRects, int cRects, UINT uResult, BOOL fSubtree);
    HRESULT NotifyDirtySurface2(const RECT *prgRects, UINT cRects, bool fFirst, bool *pfFailed);
    HRESULT NotifyDirtyClip(CMilSlaveHandleTable *pTable, HRGN hrgn);
    static HRESULT PathGeometryDataFromRegionData(const RGNDATA *pRgnData, void **ppvData, UINT *pcbData);

    // The present history.
    bool ProcessPresentHistoryToken(ULARGE_INTEGER token, bool *pfChanged, bool *pfProcessed);
    void FlushPresentHistoryTokens();
    template <typename Policy>
    HRESULT AddResponseToOutstandingDxSurfaces(const Policy &policy, ResponseItem *pResponse);
    bool HasPendingDxUpdates() const;

    // PORT10: OpenDWM (docs/dcomp-plan.md D2h). The node keeps its DirectComposition targets at the bottom and the top of
    // its children; an index a client gives counts the others (VISUAL_INSERTCHILDAT): where it lands among them all.
    UINT GetChildIndex(UINT index) const;

private:
    void OffsetToClient(const CMilRectF &rcIn, CMilRectF &rcOut) const;
    bool ClipToNode(const RECT &rc, CMilRectF &rcOut) const;
    HRESULT WindowManagerAddRemove(bool fAdd);
    void CleanUpPendingUpdates(bool fAll);
    HRESULT GetRenderBounds(CMilSlaveResource *pContent, CShapeBase *pClip, bool fUnused, CMilRectF *prcBounds, bool *pfRect,
                            bool *pfClipped) const;
    HRESULT GetShapeBounds(CShapeBase *pShape, CMilRectF *prcBounds, bool *pfRect) const;
    HRESULT GetSpriteClipShape(CShapeBase **ppShape);
    HRESULT UpdateSpriteClipShape();
    CShapeBase *GetDxClipShape();
    HRESULT GetLastKnownGoodDxClipShape(CShape *pShape);
    void IntersectWithMaximizedClip(CMilRectF &rc) const;
    bool IsDxShapeExclusionNeeded();
    bool HasProtectedContent();
    bool GetAlphaMarginsRects(bool fExclude, const MARGINS *pMargins, const CMilRectF &rcBounds, CMilRectF &rcOuter,
                              CMilRectF &rcInner) const;
    HRESULT RenderImage(CDrawingContext *pContext, CMilImageSource *pImage, CShapeBase *pClip,
                        TMILFlagsEnum<MilSourceModification::FlagsEnum> flags, CColorKey *pColorKey,
                        const MARGINS *pMargins, int order, bool fExclude, bool fScale);
    HRESULT RenderImageRect(CDrawingContext *pContext, IMILBitmapSource *pBitmap, const CMilRectF &rcImage,
                            const CMilRectF &rcBounds, TMILFlagsEnum<MilSourceModification::FlagsEnum> flags,
                            const MARGINS *pMargins, int order, bool fExclude);
    HRESULT RenderImageShape(CDrawingContext *pContext, IMILBitmapSource *pBitmap, const CMilRectF &rcImage,
                             const CMilRectF &rcBounds, CShapeBase *pShape, bool fClipped,
                             TMILFlagsEnum<MilSourceModification::FlagsEnum> flags, CColorKey *pColorKey, bool fScale);
    HRESULT RenderImageShapes(CDrawingContext *pContext, IMILBitmapSource *pBitmap, const CMilRectF &rcImage,
                              const CMilRectF &rcBounds, CShapeBase *pClip, bool fRect, bool fClipped,
                              TMILFlagsEnum<MilSourceModification::FlagsEnum> flags, CColorKey *pColorKey,
                              const MARGINS *pMargins, bool fExclude, bool fScale);
    HRESULT RenderBlackImage(CDrawingContext *pContext);
    HRESULT CollectOcclusionHelper(CMilImageSource *pImage, CMilRectF rc, COcclusionContext *pContext, CShapeBase *pClip,
                                   bool fRect);
    HRESULT CollectOcclusionHelperEx(CMilImageSource *pImage, const CMilRectF &rc, COcclusionContext *pContext,
                                     CShapeBase *pClip, bool fRect, int *pOrder);
    HRESULT SetSpriteImage(CMilGdiSpriteBitmap *pSprite);
    HRESULT SetLogicalSurfaceImage(CMilGdiSpriteBitmap *pSprite);
    HRESULT SetDxImage(CFlipChain *pFlipChain);
    HRESULT SetDxFlipModelSurface(CDxFlipModelSurface *pSurface);
    void ProcessReadyDxFlipModelSurfaces(CDxFlipModelSurface **ppSurface);
    void DiscardOutdatedDxFlipModelSurfaces();
    void ReleaseSprite(CMilGdiSpriteBitmap *pSprite);
    void ReleaseFlipSurface(CDxFlipModelSurface *pSurface);
    CMilGdiSpriteBitmap *GetLatestValidSpriteImage();
    HRESULT UpdateGeometryFromRegionData(CMilSlaveHandleTable *pTable, const RGNDATA *pRgnData,
                                         CMilPathGeometryDuce *pGeometry);
    HRESULT SubmitComposeTopContent(const CMILMatrix &matrix);
    bool ResolveDCompTarget(UINT slot);
    HRESULT InsertDCompTargetVisual(UINT slot);
    void RemoveDCompTargetVisual(UINT slot);
    void DetachDCompTarget(UINT slot);
    void PlaceDCompTargets();
    CMilRectF GetClientRectInNode() const;
    bool HasPendingDCompTarget() const;
    HRESULT CopyDCompTargets(CMilSlaveHandleTable *pTable, const CWindowNode *pSource);
    void SetFlipExSurface(CMilCompositionSurfaceBitmapDuce *pBitmap);
    CMilCompositionSurfaceBitmapDuce *KeepFlipExSurface(CMilCompositionSurfaceBitmapDuce *pBitmap);
    void ReleaseFlipExRecent();
    bool IsFlipExShown() const;
    HRESULT RenderFlipExSurface(CDrawingContext *pContext);

public:
    // PORT10: the offsets are ours; the original's are 0xA0 lower (CMilVisual ends with OpenDWM's state, 0xA0 bytes).
    // The reserved fields keep the original's offsets in their names.
    DynArray<MilRectF, 0> m_localDirtyRects;            // +0x188
    BOOL m_fDirtyRectsConsumed;                         // +0x1A8 the render pass took them: the next one starts over
    bool m_fDirtyRectsUnited;                           // +0x1AC m_localDirtyRects holds one union rectangle
    UINT64 m_hostKey;                                   // +0x1B0 the window; 1 for the hosting node
    UINT64 m_spriteKey;                                 // +0x1B8
    CComposition *m_pCompositionRef;                    // +0x1C0 a reference
    CWindowRenderTarget *m_pWindowTarget;               // +0x1C8
    RECT m_rcWindow;                                    // +0x1D0
    RECT m_rcClient;                                    // +0x1E0
    RECT m_rcContent;                                   // +0x1F0
    RTL_GENERIC_TABLE m_tokenTable;                     // +0x200 TokenToUpdateListRecord
    CMilGdiSpriteBitmap *m_pSpriteImage;                // +0x248 the one shown
    DynArray<CMilGdiSpriteBitmap *, 0> m_spriteImages;  // +0x250 newer ones, not shown until they have content
    CMilGdiSpriteBitmap *m_pLogicalSurface;             // +0x270
    CMilGdiSpriteBitmap *m_pPendingLogicalSurface;      // +0x278 replaces it once it has content
    CMilPathGeometryDuce *m_pSpriteClip;                // +0x280
    BOOL m_fSpriteClipFollowsWindow;                    // +0x288
    CColorKey m_colorKey;                               // +0x28C
    MARGINS m_alphaMargins;                             // +0x2AC
    DWORD m_sourceModifications;                        // +0x2BC
    UINT m_colorKeyMin;                                 // +0x2C0
    UINT m_colorKeyMax;                                 // +0x2C4
    MARGINS m_maximizedClipMargins;                     // +0x2C8
    CFlipChain *m_pDxImage;                             // +0x2D8
    CFlipChain *m_pLastKnownGoodDxImage;                // +0x2E0
    CMilGeometryDuce *m_pDxClip;                        // +0x2E8
    CDxFlipModelSurface *m_pDxFlipSurface;              // +0x2F0 the one shown
    DynArray<CDxFlipModelSurface *, 0> m_dxFlipSurfaces;    // +0x2F8 newer ones
    ULONG m_lastDxTokenId;                              // +0x318
    bool m_fComposeOnce;                                // +0x31C
    bool m_fComposeTopSubmitted;                        // +0x31D
    BYTE m_reserved27E;
    bool m_fProtectContent;                             // +0x31F
    CDxAccumulationContext *m_pDxAccum;                 // +0x320
    UINT m_createFlags;                                 // +0x328
    bool m_fDxAlpha;                                    // +0x32C
    CShape *m_pSpriteClipShape;                         // +0x330 the sprite clip without the DX shape
    bool m_fDxClipDirty;                                // +0x338 m_pSpriteClipShape is out of date
    bool m_fClipCopied;                                 // +0x339 the clip comes from another node
    int m_zSprite;                                      // +0x33C the occlusion orders of the content sources
    int m_zDxImage;                                     // +0x340
    int m_zWindowTarget;                                // +0x344
    int m_zFlipSurface;                                 // +0x348
    int m_zLogicalSurface;                              // +0x34C
    UINT m_cOccludedImages;                             // +0x350
    UINT m_cMissingImages;                              // +0x354
    UINT64 m_reserved2B8;                               // +0x358
    IMILBitmapSource *m_pCurrentBitmap;                 // +0x360 during RenderImage, no reference

    // PORT10: OpenDWM's DirectComposition hwnd targets: [0] below the node's children, [1] above them (topmost). A slot
    // has a visual of the node's own that places it over the client area and clips it. A target names its system visual
    // by the kernel's channel and handle; that visual goes into the slot's once the decoder has made it (the slot is
    // pending until then), and carries nothing of ours but its size. A clone's slot visual draws its source's target
    // instead (CopyDCompTargets): no target, channel 0.
    struct DCompTarget
    {
        CMilVisual *pVisual;                            // a child of the node (InsertChildAt's reference), or nullptr
        CMilVisual *pTarget;                            // the system visual, pVisual's child, or nullptr
        UINT channel;                                   // 0: none, or a clone's
        UINT handle;
    };
    DCompTarget m_rgDCompTargets[2];                    // +0x368
    // PORT10: each one's clip (WINDOWNODE_SETDCOMPTARGETCLIP: the visible region of the window's client area in its
    // space), by slot, the node's own geometry (a reference); nullptr: none.
    CMilPathGeometryDuce *m_rgpDCompTargetClips[2];     // +0x398
    // PORT10: OpenDWM's FlipEx content (WINDOWNODE_SETCOMPOSITIONSURFACE; 10240's CWindowNode +1200, +1208): the swap
    // chain's composition surface shown where Windows 7's flip-model surface goes, and a newer one, shown once it shows a
    // buffer. Each a bitmap of the node's own, out of the handle table, registered (a reference).
    CMilCompositionSurfaceBitmapDuce *m_pFlipExSurface;         // +0x3A8
    CMilCompositionSurfaceBitmapDuce *m_pPendingFlipExSurface;  // +0x3B0
    // The bitmaps of the surfaces bound last (a reference each), so that a surface bound again keeps its buffers open:
    // Media Player's video renderer presents each sample through a swap chain of its own, and win32k binds the window to
    // each in turn. The oldest is replaced first.
    static const UINT c_cFlipExRecent = 8;
    CMilCompositionSurfaceBitmapDuce *m_rgpFlipExRecent[c_cFlipExRecent];  // +0x3B8
    UINT m_iFlipExRecent;                                                   // +0x3F8 the next to replace
};
static_assert(offsetof(CWindowNode, m_localDirtyRects) == 0x188, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_fDirtyRectsConsumed) == 0x1A8, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_hostKey) == 0x1B0, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_pWindowTarget) == 0x1C8, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_rcContent) == 0x1F0, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_tokenTable) == 0x200, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_pSpriteImage) == 0x248, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_pLogicalSurface) == 0x270, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_pSpriteClip) == 0x280, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_colorKey) == 0x28C, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_sourceModifications) == 0x2BC, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_pDxImage) == 0x2D8, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_dxFlipSurfaces) == 0x2F8, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_fComposeOnce) == 0x31C, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_fProtectContent) == 0x31F, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_pDxAccum) == 0x320, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_pSpriteClipShape) == 0x330, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_zSprite) == 0x33C, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_pCurrentBitmap) == 0x360, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_rgDCompTargets) == 0x368, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_rgpDCompTargetClips) == 0x398, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_pFlipExSurface) == 0x3A8, "CWindowNode layout");
static_assert(offsetof(CWindowNode, m_rgpFlipExRecent) == 0x3B8, "CWindowNode layout");
static_assert(sizeof(CWindowNode) == 0x400, "CWindowNode layout");    // the original's is 0x2C8
