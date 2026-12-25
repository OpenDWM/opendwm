#pragma once

// docs/CBrushResourceRealizer.md: the realizer of a brush resource. Created by the brush on first use and kept; each draw
// realizes it for the current target, and gets the brush's opacity back as an effect.

#include "CBrushRealizer.h"

class CMilBrushDuce;

class CBrushResourceRealizer : public CBrushRealizer
{
public:
    explicit CBrushResourceRealizer(CMilBrushDuce *pBrush);
    ~CBrushResourceRealizer() override;

    // Vtable 0x7FF4E175800 region (see the class doc).
    HRESULT EnsureRealization(UINT uAdapterIndex, DisplayId displayId, BrushContext *pBrushContext,
                              const CContextState *pContextState, DXGI_FORMAT fmtTarget, bool fTargetHasAlpha,
                              ColorSpace colorSpace, IRenderTargetCreator *pCreator) override;
    void FreeRealizationResources() override;
    // 0x7FF4E0CBAEC GetRealizedBrushNoRef(bool): a thunk to the base method.
    HRESULT GetRealizedEffectsNoRef(IMILEffectList **ppEffects) override;

    CMilBrushDuce *m_pBrush;        // +0x58 no reference: the brush owns the realizer
    IMILEffectList *m_pEffects;     // +0x60 made on demand, reused
};
static_assert(sizeof(CBrushResourceRealizer) == 104, "CBrushResourceRealizer layout");
