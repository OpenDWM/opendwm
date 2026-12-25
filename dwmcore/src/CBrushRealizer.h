#pragma once

// docs/CBrushRealizer.md: turns a brush into a CMILBrush for one drawing call. A brush that shows a meta bitmap target
// (an intermediate across displays) has it swapped for the sub-target of the drawing display, and put back afterwards.
// The resource and intermediate realizers come with layer 9.

#include "CMILBrushSolid.h"
#include "CMILMatrix.h"
#include "CMILRefCountBase.h"
#include "TMilRect.h"
#include "D2DMatrix.h"
#include "DisplayId.h"
#include "MilImaging.h"
#include <dxgiformat.h>

class CComposition;
class CContentBounder;
struct CContextState;
class CMetaBitmapRenderTarget;
class CMilBrushDuce;
class CMILBrush;
struct IMILEffectList;
class IRenderTargetCreator;

// docs/CBrushRealizer.md: what a brush realization depends on. CDrawingContext has two: one for 2-D draws, one for 3-D.
struct BrushContext
{
    void Init2D(CComposition *pCompositionIn);
    void Init3D(CComposition *pCompositionIn);

    bool fBrushIsUsedFor3D;             // +0x00
    CMILMatrix matWorldToSample;        // +0x04 from the context state (2-D), or the mesh's (3-D)
    D2DMatrix m_matMetaToSubTarget;     // +0x44 the sub-target's offset, from GetCompatibleSubRenderTargetNoRef
    bool m_fHasMetaTransform;           // +0x84 m_matMetaToSubTarget is not the identity
    MilPointAndSizeD rcBoundsD;         // +0x88 the shape's bounds in local space
    CMilRectF rcBounds;                 // +0xA8 the same in float
    CMilRectF rcClip;                   // +0xB8 the clip in device space
    CComposition *pComposition;         // +0xC8
    CContentBounder *pContentBounder;   // +0xD0
    BOOL f3D;                           // +0xD8 1 in the 3-D context; nothing reads it
    MilCompositingMode::Enum compositingMode;   // +0xDC from the context state's render options
    IRenderTargetCreator *pCreator;     // +0xE0
    UINT uAdapterIndex;                 // +0xE8
};
static_assert(offsetof(BrushContext, m_matMetaToSubTarget) == 0x44, "BrushContext layout");
static_assert(offsetof(BrushContext, m_fHasMetaTransform) == 0x84, "BrushContext layout");
static_assert(offsetof(BrushContext, rcBoundsD) == 0x88, "BrushContext layout");
static_assert(offsetof(BrushContext, pComposition) == 0xC8, "BrushContext layout");
static_assert(offsetof(BrushContext, pCreator) == 0xE0, "BrushContext layout");
static_assert(sizeof(BrushContext) == 0xF0, "BrushContext layout");

class CBrushRealizer : public CMILRefCountBase
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static HRESULT CreateNullBrush(CBrushRealizer **ppRealizer);
    static HRESULT CreateResourceRealizer(CMilBrushDuce *pBrush, CBrushRealizer **ppRealizer);

    // Vtable 0x7FF4E175770.
    virtual HRESULT EnsureRealization(UINT uAdapterIndex, DisplayId displayId, BrushContext *pBrushContext,
                                      const CContextState *pContextState, DXGI_FORMAT fmtTarget, bool fTargetHasAlpha,
                                      ColorSpace colorSpace, IRenderTargetCreator *pCreator) = 0;     // +0x18
    virtual void RestoreMetaIntermediates();                                                        // +0x20
    virtual void FreeRealizationResources();                                                        // +0x28
    // The overloads are in reverse declaration order in the vtable.
    virtual CMILBrush *GetRealizedBrushNoRef(bool fConvertNULLToTransparent);                       // +0x38
    virtual CMILBrush *GetRealizedBrushNoRef();                                                     // +0x30
    virtual HRESULT GetRealizedEffectsNoRef(IMILEffectList **ppEffects) = 0;                        // +0x40

    float GetOpacityFromRealizedBrush();

protected:
    CBrushRealizer();
    ~CBrushRealizer() override;

    void SetRealizedBrush(CMILBrush *pBrush, bool fSkipMetaFixups);
    HRESULT ReplaceBrushMetaIntermedateWithInternalIntermediate(BrushContext *pBrushContext, ULONG uAdapterIndex,
                                                                DisplayId displayId);

private:
    void PutBackBrushMetaIntermediate();

public:
    LocalMILObject<CMILBrushSolid> m_solidBrush;        // +0x10 the "no brush" transparent colour
    CMILBrush *m_pRealizedBrush;                        // +0x48
    CMetaBitmapRenderTarget *m_pMetaIntermediate;       // +0x50 the bitmap brush's meta target (a reference)
};
static_assert(offsetof(CBrushRealizer, m_pRealizedBrush) == 0x48, "CBrushRealizer layout");
static_assert(sizeof(CBrushRealizer) == 0x58, "CBrushRealizer layout");
