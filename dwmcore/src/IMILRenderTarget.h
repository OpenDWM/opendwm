#pragma once

// docs/CBaseRenderTarget.md: the render target interfaces. IMILRenderTarget's twelve slots begin every one of them;
// IRenderTargetInternal is what the drawing code calls, IMILRenderTargetBitmap an intermediate, IMILRenderTargetHWND a
// desktop, IRenderTargetCreator makes intermediates, IRenderTargetHWNDInternal is the per-display side of a desktop.

#include "dwmcore.h"
#include "CBaseMatrix.h"
#include "DisplayId.h"
#include "MilImaging.h"
#include "TMilRect.h"
#include <dxgi.h>

class CAliasedClip;
class CBitmap;
class CBrushRealizer;
class CCapturedGlassColorizationParameters;
class CMILMatrix;
class CMILMesh3D;
class CMetaRenderTarget;
class CMilGeometry2DDuce;
class CShapeBase;
struct BrushContext;
struct CContextState;
struct DrawGlyphsParameters;
struct IAVSurfaceRenderer;
struct IMILBitmap;
struct IMILBitmapSource;
struct IMILEffectList;
class CColorKey;

extern const IID IID_IRenderTargetInternal;         // 0x7FF4E17B3A8
extern const IID IID_IMILRenderTarget;              // {4D36818F-9CEA-40F4-8636-96A068566869} (0x7FF4E17B378) (guess: name)
extern const IID IID_IMILRenderTargetHWND;          // {A375E713-3DBE-4A03-872B-755006214561}
extern const IID IID_IMILRenderTargetBitmap;        // {FBDBEF76-E398-45AA-8345-B81DBD7F3A74} 
extern const IID IID_CMetaBitmapRenderTarget;
extern const IID IID_CHwTextureRenderTarget;        // PORT10: OpenDWM's (CHwTextureRenderTarget.cpp)

// What an intermediate is for (a flag byte; bit 2 asks for one bound to the target's display). OpenDWM: bit 3 says that
// the caller clears it, so that it may be a texture used before (CD3DResourceManager::TakeRecycledTexture).
struct IntermediateRTUsage
{
    DWORD flags;
    DWORD dwReserved;
};

// MilWindowLayerType (WPF): how a window composes with the desktop.
namespace MilWindowLayerType
{
    enum Enum
    {
        NotLayered = 0,
        SystemManagedLayer = 1,
        ApplicationManagedLayer = 2,
    };
}

// BeginLayer's uFlags: nonzero makes the layer a capture of what lies under it, inflated by that many pixels and never
// put back (CRenderTargetLayer). OpenDWM (docs/accent-plan.md §10) captures a window's backdrop this way: the glass
// blur's reach (7) and the 4-pixel alignment of its request (CHwDestinationTexture::Contains) make 10.
const UINT c_uWindowBackdropLayer = 10;

struct IMILRenderTarget : public IUnknown
{
    virtual HRESULT GetPixelFormat(DXGI_FORMAT *pFormat) = 0;                           // +0x18
    virtual BOOL HasPremultipliedAlpha() = 0;                                           // +0x20
    virtual BOOL IgnoreAlphaChannel() = 0;                                              // +0x28 FALSE everywhere (guess: name)
    virtual ColorSpace GetColorSpace() = 0;                                             // +0x30
    virtual HRESULT GetCustomColorSpaceInfo(HCOLORSPACE *phColorSpace) = 0;             // +0x38 (guess: name)
    virtual void GetBounds(MilRectF *prcBounds) = 0;                                    // +0x40
    virtual HRESULT Clear(const D3DCOLORVALUE *pColor, const CAliasedClip *pClip) = 0;  // +0x48
    virtual HRESULT Begin3D(const MilRectF &rcBounds, bool fUseZBuffer, float rZ) = 0;  // +0x50
    virtual HRESULT End3D() = 0;                                                        // +0x58
};

struct IRenderTargetInternal : public IMILRenderTarget
{
    virtual const CMILMatrix *GetDeviceTransform() const = 0;                           // +0x60
    virtual HRESULT DrawBitmap(CContextState *pContextState, IMILBitmapSource *pBitmap, IMILEffectList *pEffects) = 0;  // +0x68
    virtual HRESULT DrawMesh3D(CContextState *pContextState, BrushContext *pBrushContext, CMILMesh3D *pMesh,
                               CBrushRealizer *pBrush, IMILEffectList *pEffects) = 0;   // +0x70
    virtual HRESULT DrawPath(CContextState *pContextState, BrushContext *pBrushContext, CShapeBase *pShape,
                             CBrushRealizer *pStroke, CBrushRealizer *pFill) = 0;       // +0x78
    virtual HRESULT DrawInfinitePath(CContextState *pContextState, BrushContext *pBrushContext,
                                     CBrushRealizer *pFill) = 0;                        // +0x80
    virtual HRESULT BlurShapes(CContextState *pContextState, CShapeBase *pShape1, CShapeBase *pShape2,
                               CShapeBase *pShape3, CShapeBase *pShape4,
                               const CCapturedGlassColorizationParameters *pColorization) = 0;  // +0x88
    virtual HRESULT DrawMesh2D(CContextState *pContextState, CMilGeometry2DDuce *pGeometry,
                               IMILBitmapSource *pBitmap) = 0;                          // +0x90
    virtual HRESULT DrawGlyphs(DrawGlyphsParameters &parameters) = 0;                   // +0x98
    virtual HRESULT DrawVideo(CContextState *pContextState, IAVSurfaceRenderer *pRenderer, IMILBitmapSource *pBitmap,
                              IMILEffectList *pEffects) = 0;                            // +0xA0
    virtual HRESULT ColorKey(IMILBitmapSource *pBitmap, const CColorKey *pColorKey, const MilRectF *prc) = 0;   // +0xA8
    virtual HRESULT BeginLayer(const MilRectF &rcBounds, const CShapeBase *pClip,
                               const CMultiOutSpaceMatrix<CoordinateSpace::LocalRenderingHPC> *pClipTransform,
                               float rOpacity, CBrushRealizer *pBrush, UINT uFlags) = 0;    // +0xB0
    virtual HRESULT EndLayer() = 0;                                                     // +0xB8
    virtual void EndAndIgnoreAllLayers() = 0;                                           // +0xC0
    virtual HRESULT GetBits(RECT *prc, IMILBitmap *pBitmap, int x, int y) = 0;          // +0xC8
    virtual DWORD GetType() const = 0;                                                  // +0xD0
    virtual UINT GetRealizationCacheIndex() = 0;                                        // +0xD8
    virtual HRESULT GetNumQueuedPresents(UINT *pcPresents) = 0;                         // +0xE0
    virtual CMetaRenderTarget *GetMetaRenderTarget() { return nullptr; }                // +0xE8 (guess: name)
    virtual HRESULT GetDisplayId(DisplayId *pId) = 0;                                   // +0xF0
    virtual HRESULT ReadTexture() = 0;                                                  // +0xF8
};

struct IMILRenderTargetBitmap : public IMILRenderTarget
{
    virtual HRESULT GetBitmapSource(IMILBitmapSource **ppBitmap) = 0;                   // +0x60
    virtual HRESULT GetCacheableBitmapSource(IMILBitmapSource **ppBitmap) = 0;          // +0x68
    virtual HRESULT GetBitmap(IMILBitmap **ppBitmap) { UNREFERENCED_PARAMETER(ppBitmap); return E_NOTIMPL; }   // +0x70
    virtual HRESULT GetNumQueuedPresents(UINT *pcPresents) = 0;                         // +0x78
    virtual bool CanReuseForThisFrame(bool fMatchEnabledTargets, IRenderTargetInternal *pTarget)   // +0x80
    {
        UNREFERENCED_PARAMETER(fMatchEnabledTargets);
        UNREFERENCED_PARAMETER(pTarget);
        return false;
    }
    virtual HRESULT SetPosition(const MilRectF *prc) { UNREFERENCED_PARAMETER(prc); return S_OK; }     // +0x88
};

class IRenderTargetCreator
{
public:
    virtual HRESULT CreateRenderTargetBitmap(UINT uWidth, UINT uHeight, IntermediateRTUsage usage, DWORD dwFlags,
                                             DXGI_FORMAT *pFormat, bool fAlpha, ColorSpace colorSpace,
                                             void **ppSharedHandle, IMILRenderTargetBitmap **ppBitmap) = 0;     // +0x00
};

struct IMILRenderTargetHWND : public IMILRenderTarget
{
    virtual HRESULT SetPosition(const MilRectF *prc) = 0;                               // +0x60
    virtual HRESULT GetInvalidRegions(const MilRectF **pprcInvalid, UINT *pcRects) = 0; // +0x68
    virtual HRESULT UpdatePresentProperties(DWORD transparencyFlags, float rConstantAlpha, const D3DCOLORVALUE &colorKey) = 0;  // +0x70
    virtual HRESULT Present(const RECT *prc) = 0;                                       // +0x78
    virtual void TryReleaseNonResidentVideoMemoryResources() = 0;                       // +0x80
    virtual void DestroyReleasedVideoMemoryResources() = 0;                             // +0x88
    virtual HRESULT CopyFrontToBackBuffer(UINT cRects, const MilRectF *prgRects) = 0;   // +0x90 full screen
    virtual HRESULT Invalidate(const MilRectF *prc) = 0;                                // +0x98
    virtual HRESULT CheckPresentationState() = 0;                                       // +0xA0
    virtual HRESULT GetBitmapSharedHandle(IMILBitmap *pBitmap, LUID luidAdapter, UINT uIndex, HMONITOR hMonitor,
                                          HMONITOR *phMonitorFailed, const MilRectU &rc, bool fReuse,
                                          DXGI_FORMAT *pFormat, void **phShared) = 0;   // +0xA8
    virtual void GetIntersectionWithDisplay(UINT uDisplay, RECT *prc) = 0;              // +0xB0
    virtual HRESULT WaitForVBlank() = 0;                                                // +0xB8
    virtual void AdvanceFrame(UINT uFrame) = 0;                                         // +0xC0
    virtual HRESULT GetNumQueuedPresents(UINT *pcPresents) = 0;                         // +0xC8
    virtual HRESULT GetLastPresentCount(UINT *pcDisplays, UINT *pPresentCounts) = 0;    // +0xD0
    virtual HRESULT GetPresentStatistics(UINT *pcDisplays, DXGI_FRAME_STATISTICS *pStats) = 0;     // +0xD8
    virtual HRESULT GetNumberOfDisplays(UINT *pcDisplays) = 0;                          // +0xE0
    virtual bool KeepOnlyFullValidRealizations(CBitmap *pBitmap) = 0;                   // +0xE8
};

// The per-display side of a desktop target (CHwDisplayRenderTarget, at +0x570).
struct IRenderTargetHWNDInternal
{
    virtual void Reserved00(void *pv) { UNREFERENCED_PARAMETER(pv); }                   // +0x00 (folded no-op)
    virtual void UpdatePresentProperties(DWORD transparencyFlags, BYTE constantAlpha, COLORREF colorKey) = 0;  // +0x08
    virtual HRESULT Present(const RECT *prcSource, const POINT *pptOffset, bool fForce) = 0;   // +0x10
    virtual HRESULT CopyFrontToBackBuffer(UINT cRects, const RECT *prgRects) = 0;       // +0x18
    virtual HRESULT InvalidateRect(const CMILSurfaceRect *prc) = 0;                     // +0x20
    virtual void ClearInvalidatedRects() = 0;                                           // +0x28
    virtual HRESULT CheckPresentationState() const = 0;                                 // +0x30
    virtual HRESULT Resize(UINT uWidth, UINT uHeight) = 0;                              // +0x38
    virtual HRESULT GetBitmapSharedHandleInternal(CBitmap *pBitmap, UINT uDisplay, DisplayId id,
                                                  const TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> &rc,
                                                  bool fReuse, DXGI_FORMAT *pFormat, void **phShared) = 0;  // +0x40
    virtual void AdvanceFrame(UINT uFrame) = 0;                                         // +0x48
    virtual HRESULT WaitForVBlank() = 0;                                                // +0x50
    virtual HRESULT GetLastPresentCount(UINT *pCount) = 0;                              // +0x58
    virtual HRESULT GetPresentStatistics(DXGI_FRAME_STATISTICS *pStats) = 0;            // +0x60
    virtual BOOL IsPrimary() = 0;                                                       // +0x68
    virtual HRESULT ReadTexture() = 0;                                                  // +0x70
};
