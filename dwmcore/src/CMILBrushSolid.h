#pragma once

// docs/CMILBrushSolid.md: a solid scRGB colour brush.

#include "CMILBrush.h"

class CMILBrushSolid : public CMILObject, public CMILBrush, public IMILBrushSolid
{
public:
    explicit CMILBrushSolid(CMILFactory *pFactory);     // (protected in the original)
    ~CMILBrushSolid() override;

    // Vtables 0x7FF4E1780B0 (CMILObject), 0x7FF4E17A8B0 (CMILBrush), 0x7FF4E17AF18 (IMILBrushSolid).
    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    // CMILBrush
    BrushTypes GetType() const override { return BrushSolid; }     // (folded: 0x7FF4E0B44B4)
    BOOL ObviouslyHasZeroAlpha() const override;

    // IMILBrushSolid
    CMILBrush *GetClass() override;
    HRESULT GetColor(D3DCOLORVALUE *pColor) override;
    void SetColor(const D3DCOLORVALUE *pColor) override;

    BOOL HasZeroAlpha() const;

    D3DCOLORVALUE m_color;      // +0x28
};
static_assert(offsetof(CMILBrushSolid, m_color) == 0x28, "CMILBrushSolid layout");
static_assert(sizeof(CMILBrushSolid) == 0x38, "CMILBrushSolid layout");
