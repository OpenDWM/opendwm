#pragma once

// docs/CImmediateBrushRealizer.md: a realizer whose brush and effects are given directly (the render target's DrawBitmap,
// a solid colour).

#include "CBrushRealizer.h"

class CImmediateBrushRealizer : public CBrushRealizer
{
public:
    CImmediateBrushRealizer();
    ~CImmediateBrushRealizer() override;

    // Vtable 0x7FF4E175810.
    HRESULT EnsureRealization(UINT uAdapterIndex, DisplayId displayId, BrushContext *pBrushContext,
                              const CContextState *pContextState, DXGI_FORMAT fmtTarget, bool fTargetHasAlpha,
                              ColorSpace colorSpace, IRenderTargetCreator *pCreator) override;     // +0x18
    void RestoreMetaIntermediates() override;                                           // +0x20
    HRESULT GetRealizedEffectsNoRef(IMILEffectList **ppEffects) override;               // +0x40

    void SetMILBrush(CMILBrush *pBrush, IMILEffectList *pEffects, bool fSkipMetaFixups);
    void SetSolidColorBrush(const D3DCOLORVALUE *pColor);

private:
    void SetEffect(IMILEffectList *pEffects, bool fSkipMetaFixups);
    HRESULT ReplaceEffectMetaIntermedateWithInternalIntermediate(ULONG uAdapterIndex, DisplayId displayId);
    void PutBackEffectMetaIntermediate();

public:
    CMetaBitmapRenderTarget *m_pEffectMetaIntermediate;     // +0x58 the effect's first resource, a meta target
    IMILEffectList *m_pEffects;                             // +0x60 a reference
};
static_assert(offsetof(CImmediateBrushRealizer, m_pEffects) == 0x60, "CImmediateBrushRealizer layout");
static_assert(sizeof(CImmediateBrushRealizer) == 0x68, "CImmediateBrushRealizer layout");

// LocalMILObject<CImmediateBrushRealizer>: on the stack, never counted (vtable 0x7FF4E175850 region).
template <>
class LocalMILObject<CImmediateBrushRealizer> : public CImmediateBrushRealizer
{
public:
    ULONG AddRef() override { return 1; }
    ULONG Release() override { return 1; }
};
