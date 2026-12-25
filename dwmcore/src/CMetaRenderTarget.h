#pragma once

// docs/CMetaRenderTarget.md, docs/CMetaIterator.md: a target made of one target per display (or adapter): each drawing
// call is replayed on every enabled one, in its coordinates. The base of CDesktopRenderTarget and CMetaBitmapRenderTarget.

#include "CBaseRenderTarget.h"
#include "IMILRenderTarget.h"
#include "CMILMatrix.h"
#include "FilterEffectPass.h"
#include "WPF.h"

class CDisplaySet;
class CHwDisplayRenderTarget;
class CMetaBitmapRenderTarget;
struct CContextState;
struct PrimitiveMesh;
struct PrimitiveMeshSpan;

// docs/CMetaBitmapRenderTarget.md: the textures a magnifier client shares, per adapter and monitor.
struct MAGN_ADAPTERTEXTURE
{
    void *hSharedHandle;                    // +0x00
    LUID luidAdapter;                       // +0x08
    HMONITOR hMonitor;                      // +0x10
};
static_assert(sizeof(MAGN_ADAPTERTEXTURE) == 0x18, "MAGN_ADAPTERTEXTURE layout");

struct MAGN_ADAPTERTEXTURES
{
    UINT cTextures;                         // +0x00
    DXGI_FORMAT format;                     // +0x04
    UINT uWidth;                            // +0x08
    UINT uHeight;                           // +0x0C
    MAGN_ADAPTERTEXTURE rgTextures[1];      // +0x10
};
static_assert(offsetof(MAGN_ADAPTERTEXTURES, rgTextures) == 0x10, "MAGN_ADAPTERTEXTURES layout");

// Where a capture put each display's pixels in the client's section.
struct MAGN_ADAPTERTEXTURE_OFFSET
{
    UINT uOffset;                           // +0x00
    LUID luidAdapter;                       // +0x08
    HMONITOR hMonitor;                      // +0x10
};
static_assert(sizeof(MAGN_ADAPTERTEXTURE_OFFSET) == 0x18, "MAGN_ADAPTERTEXTURE_OFFSET layout");

// One sub-target (104 bytes). Its use of +0x38 depends on the owner.
struct MetaData
{
    IRenderTargetInternal *pInternalRT;     // +0x00 a reference
    bool fEnable;                           // +0x08
    bool fOccluded;                         // +0x09 a full-screen desktop's
    POINT ptOrigin;                         // +0x0C the sub-target's position in the meta target's coordinates
    CMILSurfaceRect rcLocalBounds;          // +0x14 in the sub-target's coordinates
    CMILSurfaceRect rcVirtualBounds;        // +0x24 in the meta target's coordinates (the display's rectangle)
    BYTE m_reserved34[4];
    union
    {
        struct IRenderTargetHWNDInternal *pHwndInternal;    // +0x38 a desktop's: the display target's other side
        IMILRenderTargetBitmap *pBitmap;    // +0x38 a meta bitmap's: the sub-target as an intermediate
    };
    union
    {
        CHwDisplayRenderTarget *pDisplayRT; // +0x40 a desktop's: a reference
        struct
        {
            UINT uIndexOfRealRT;            // +0x40 a meta bitmap's: the entry holding the bitmap of this display
            UINT uCacheIndex;               // +0x44 a meta bitmap's: the sub-target's realization cache index
        };
    };
    CMILSurfaceRect rcDisplay;              // +0x48 a desktop's: the display's rectangle (the buffers' size)
    CMILSurfaceRect rcValidContent;         // +0x58 what was drawn since the last clear
};
static_assert(offsetof(MetaData, rcLocalBounds) == 0x14, "MetaData layout");
static_assert(offsetof(MetaData, rcVirtualBounds) == 0x24, "MetaData layout");
static_assert(offsetof(MetaData, pHwndInternal) == 0x38, "MetaData layout");
static_assert(offsetof(MetaData, uIndexOfRealRT) == 0x40, "MetaData layout");
static_assert(offsetof(MetaData, rcValidContent) == 0x58, "MetaData layout");
static_assert(sizeof(MetaData) == 0x68, "MetaData layout");

// Walks the enabled sub-targets. For each it moves the matrix, bounds and clip of the call into the sub-target's
// coordinates and swaps a meta bitmap source for the sub-target's; the destructor restores what it changed.
class CMetaIterator
{
public:
    CMetaIterator(MetaData *pEntries, UINT cEntries, UINT uFirst, bool fTranslate, const CDisplaySet *pDisplaySet,
                  CAliasedClip *pClip, const TMilRect_<float, MilRectF, MilPointAndSizeF, RectUniqueness::NotNeeded> **ppBounds,
                  CMultiOutSpaceMatrix<CoordinateSpace::LocalRenderingHPC> *pMatrix, CContextState *pContextState,
                  IMILBitmapSource **ppBitmap);
    ~CMetaIterator();

    HRESULT PrepareForIteration();
    HRESULT SetupForNextInternalRT(IRenderTargetInternal **ppTarget);

    // Moves to the next enabled sub-target (inlined in every caller). False at the end.
    bool MoveNext()
    {
        for (m_uCurrent++; m_uCurrent < m_cEntries; m_uCurrent++)
        {
            if (m_pEntries[m_uCurrent].fEnable)
                return true;
        }
        return false;
    }
    UINT GetCurrentIndex() const { return m_uCurrent; }

private:
    struct MatrixState
    {
        bool fSaved;                // +0x00
        CBaseMatrix *pMatrix;       // +0x08
        float rDx, rDy;             // +0x10
    };
    struct ClipState
    {
        bool fSaved;                // +0x00
        CAliasedClip *pClip;        // +0x08
        CAliasedClip saved;         // +0x10
    };
    struct BitmapState
    {
        bool fSaved;                // +0x00
        IMILBitmapSource **ppBitmap;    // +0x08
        CMetaBitmapRenderTarget *pMeta; // +0x10
    };

    void *m_pReserved00;            // +0x00
    CContextState *m_pContextState; // +0x08
    const CDisplaySet *m_pDisplaySet;   // +0x10
    MatrixState m_matrixState;      // +0x18
    bool m_fBounds;                 // +0x30
    MilRectF m_rcBounds;            // +0x34
    MilRectF m_rcLocalBounds;       // +0x44
    ClipState m_clipState;          // +0x58
    BitmapState m_bitmapState;      // +0x80
    MatrixState *m_pMatrixState;    // +0x98 NULL: nothing to do
    bool m_fHasBounds;              // +0xA0
    ClipState *m_pClipState;        // +0xA8
    BitmapState *m_pBitmapState;    // +0xB0
    MetaData *m_pEntries;           // +0xB8
    UINT m_cEntries;                // +0xC0
    UINT m_uCurrent;                // +0xC4
};
static_assert(sizeof(CMetaIterator) == 0xC8, "CMetaIterator layout");

class CMetaRenderTarget : public IRenderTargetInternal, public IRenderTargetCreator
{
public:
    DECLARE_PROCESS_HEAP_DELETE
    // Vtable 0x7FF4E179FB0 (IMILRenderTarget), 0x7FF4E17EE48 (IRenderTargetCreator). QI, AddRef, Release and GetBounds are
    // the derived classes'.
    HRESULT GetPixelFormat(DXGI_FORMAT *pFormat) override;                              // +0x18
    BOOL HasPremultipliedAlpha() override;                                              // +0x20
    BOOL IgnoreAlphaChannel() override { return FALSE; }                                // +0x28
    ColorSpace GetColorSpace() override;                                                // +0x30
    HRESULT GetCustomColorSpaceInfo(HCOLORSPACE *) override { return E_NOTIMPL; }       // +0x38
    HRESULT Clear(const D3DCOLORVALUE *pColor, const CAliasedClip *pClip) override;     // +0x48
    HRESULT Begin3D(const MilRectF &rcBounds, bool fUseZBuffer, float rZ) override;     // +0x50
    HRESULT End3D() override;                                                           // +0x58
    const CMILMatrix *GetDeviceTransform() const override;                              // +0x60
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
    HRESULT BeginLayer(const MilRectF &rcBounds, const CShapeBase *pClip,
                       const CMultiOutSpaceMatrix<CoordinateSpace::LocalRenderingHPC> *pClipTransform, float rOpacity,
                       CBrushRealizer *pBrush, UINT uFlags) override;
    HRESULT EndLayer() override;
    void EndAndIgnoreAllLayers() override;
    HRESULT GetBits(RECT *prc, IMILBitmap *pBitmap, int x, int y) override;
    DWORD GetType() const override { return 1024; }
    UINT GetRealizationCacheIndex() override { return 0xFFFFFFFF; }                     // 0x7FF4E161D1C
    HRESULT GetNumQueuedPresents(UINT *pcPresents) override;
    CMetaRenderTarget *GetMetaRenderTarget() override { return this; }                  // +0xE8 (folded)
    HRESULT GetDisplayId(DisplayId *pId) override { *pId = DisplayId::None; return S_OK; }  // 0x7FF4E155634 (folded)
    HRESULT ReadTexture() override;
    virtual ~CMetaRenderTarget();                                                       // +0x100
    virtual HRESULT CaptureBits(UINT cOffsets, MAGN_ADAPTERTEXTURE_OFFSET *prgOffsets, UINT uBaseOffset, UINT cbTexture,
                                UINT cbStride, DXGI_FORMAT format, bool fAlpha, ColorSpace colorSpace, BYTE *pbBuffer)     // +0x108
    {
        UNREFERENCED_PARAMETER(cOffsets);
        UNREFERENCED_PARAMETER(prgOffsets);
        UNREFERENCED_PARAMETER(uBaseOffset);
        UNREFERENCED_PARAMETER(cbTexture);
        UNREFERENCED_PARAMETER(cbStride);
        UNREFERENCED_PARAMETER(format);
        UNREFERENCED_PARAMETER(fAlpha);
        UNREFERENCED_PARAMETER(colorSpace);
        UNREFERENCED_PARAMETER(pbBuffer);
        return E_NOTIMPL;
    }

    HRESULT CreateRenderTargetBitmap(UINT uWidth, UINT uHeight, IntermediateRTUsage usage, DWORD dwFlags,
                                     DXGI_FORMAT *pFormat, bool fAlpha, ColorSpace colorSpace, void **ppSharedHandle,
                                     IMILRenderTargetBitmap **ppBitmap) override;

    bool HasEnabledDeviceIndex(ULONG uIndex);
    // PORT10: OpenDWM's filter effects (docs/FilterEffects.md): a pass on each sub-target (DrawFilterEffectPass).
    HRESULT DrawFilterEffectPass(const FilterEffectPass &pass);
    HRESULT CopyPixels(const RECT &rc, CMetaRenderTarget *pCopy);
    // PORT10: OpenDWM (docs/PrimitiveMesh.md): a DirectComposition primitive's mesh or batched span on each sub-target.
    HRESULT FillPrimitiveMesh(CContextState *pContextState, const PrimitiveMesh &mesh, CBrushRealizer *pFill);
    HRESULT FillPrimitiveMeshSpan(CContextState *pContextState, const PrimitiveMeshSpan &span, CBrushRealizer *pFill);

protected:
    CMetaRenderTarget(MetaData *pEntries, UINT cEntries, const CDisplaySet *pDisplaySet);

    HRESULT HrFindInterface(REFIID riid, void **ppv);
    void UpdateValidContentBounds(MetaData &entry, const CAliasedClip &clip);
    bool FindFirstEnabled(UINT *puIndex) const;

public:
    UINT m_cEntries;                        // +0x10
    MetaData *m_pEntries;                   // +0x18
    bool m_fTranslate;                      // +0x20 the sub-targets have their own origins
    bool m_fTrackValidContent;              // +0x21
    const CDisplaySet *m_pDisplaySet;       // +0x28 a reference
};
static_assert(offsetof(CMetaRenderTarget, m_cEntries) == 0x10, "CMetaRenderTarget layout");
static_assert(offsetof(CMetaRenderTarget, m_pDisplaySet) == 0x28, "CMetaRenderTarget layout");
static_assert(sizeof(CMetaRenderTarget) == 0x30, "CMetaRenderTarget layout");
