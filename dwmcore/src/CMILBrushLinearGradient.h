#pragma once

// docs/CMILBrushLinearGradient.md: the linear gradient brush. Its IMILBrushLinearGradient (+0xD0) and the inherited
// IMILBrushGradient (+0x60) share one set of methods (the +0xD0 vtable holds adjustor thunks), all forwarding to
// CMILBrushGradient.

#include "CMILBrushGradient.h"

class CMILBrushLinearGradient : public CMILBrushGradient, public IMILBrushLinearGradient
{
public:
    explicit CMILBrushLinearGradient(CMILFactory *pFactory);   // (protected in the original)
    ~CMILBrushLinearGradient() override;

    // Vtables 0x7FF4E1780D8 (CMILObject), 0x7FF4E17AC58 (CMILBrush), 0x7FF4E180B60 (IMILBrushGradient),
    // 0x7FF4E183A40 (IMILBrushLinearGradient).
    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    // CMILBrush
    BrushTypes GetType() const override { return BrushGradientLinear; }    // (folded: 0x7FF4E0C7690)

    // IMILBrushGradient / IMILBrushLinearGradient
    CMILBrush *GetClass() override;
    void SetEndPoints(const MilPoint2F *pStart, const MilPoint2F *pEnd, const MilPoint2F *pDirection) override;
    MilColorInterpolationMode::Enum GetColorInterpolationMode() const override;
    HRESULT SetColorInterpolationMode(MilColorInterpolationMode::Enum mode) override;
    HRESULT SetWrapMode(MilGradientWrapMode::Enum mode) override;
    HRESULT SetColors(D3DCOLORVALUE *pColors, UINT cColors) override;
    HRESULT AddColorWithPosition(const D3DCOLORVALUE *pColor, float position) override;
    void SetLinePoints(const MilPoint2F *pStart, const MilPoint2F *pEnd) override;
    using CMILBrushGradient::SetColors;
};
static_assert(sizeof(CMILBrushLinearGradient) == 0xD8, "CMILBrushLinearGradient layout");
