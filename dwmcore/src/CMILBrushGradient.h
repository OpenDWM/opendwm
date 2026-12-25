#pragma once

// docs/CMILBrushGradient.md: the shared part of the gradient brushes: the colours and positions, the wrap and
// interpolation modes, the gradient's points, and a uniqueness token the realization caches compare. Abstract: the
// IUnknown slots and IMILBrushGradient::SetColors come from CMILBrushLinearGradient.

#include "CMILBrush.h"
#include "CMILResourceCache.h"
#include "CGradientColorData.h"

class CMILBrushGradient : public CMILObject, public CMILBrush, public CMILResourceCache, public IMILBrushGradient
{
public:
    explicit CMILBrushGradient(CMILFactory *pFactory);
    ~CMILBrushGradient() override;

    // Vtables 0x7FF4E178110 (CMILObject), 0x7FF4E17AC80 (CMILBrush), 0x7FF4E180BB0 (IMILBrushGradient). Two virtuals
    // of its own follow HrFindInterface in the CMILObject vtable.
    virtual HRESULT GetUniquenessToken(UINT *pToken) const;                     // +0x28
    virtual HRESULT SetColors(const D3DCOLORVALUE *pColors, UINT cColors);      // +0x30

    // IMILBrushGradient
    CMILBrush *GetClass() override;
    void SetEndPoints(const MilPoint2F *pStart, const MilPoint2F *pEnd, const MilPoint2F *pDirection) override;
    MilColorInterpolationMode::Enum GetColorInterpolationMode() const override;
    HRESULT SetColorInterpolationMode(MilColorInterpolationMode::Enum mode) override;
    HRESULT SetWrapMode(MilGradientWrapMode::Enum mode) override;
    HRESULT AddColorWithPosition(const D3DCOLORVALUE *pColor, float position) override;
    using IMILBrushGradient::SetColors;

    void GetEndPoints(MilPoint2F *pStart, MilPoint2F *pEnd, MilPoint2F *pDirection) const;

protected:
    // The token changes with every edit and is never 0.
    void UpdateUniqueness()
    {
        if (++m_uniqueness == 0)
            m_uniqueness = 1;
    }

public:
    UINT m_uniqueness;                                  // +0x68 starts at 1
    MilPoint2F m_ptStart;                               // +0x6C
    MilPoint2F m_ptEnd;                                 // +0x74
    MilPoint2F m_ptDirection;                           // +0x7C
    CGradientColorData m_colorData;                     // +0x88
    MilGradientWrapMode::Enum m_wrapMode;               // +0xC8 Extend
    MilColorInterpolationMode::Enum m_interpolationMode;    // +0xCC SRgbLinearInterpolation
};
static_assert(offsetof(CMILBrushGradient, m_uniqueness) == 0x68, "CMILBrushGradient layout");
static_assert(offsetof(CMILBrushGradient, m_colorData) == 0x88, "CMILBrushGradient layout");
static_assert(offsetof(CMILBrushGradient, m_interpolationMode) == 0xCC, "CMILBrushGradient layout");
static_assert(sizeof(CMILBrushGradient) == 0xD0, "CMILBrushGradient layout");
