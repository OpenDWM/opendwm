#pragma once

// docs/CCapturedGlassColorizationParameters.md: the glass colours of a frame, captured from the DrawGlass instruction's
// values: the glass colour and the afterglow, each in sRGB and scRGB, premultiplied by its weight.

#include "dwmcore.h"

class CCapturedGlassColorizationParameters
{
public:
    void SetscRGBGlassColor(const D3DCOLORVALUE *pColor);
    void SetscRGBAfterglowColor(const D3DCOLORVALUE *pColor);
    bool IsGlassFullyOpaque() const;
    void GetEffectivescRGBBlendColor(bool fOpaque, D3DCOLORVALUE *pColor) const;

    float m_glassSRGB[4];           // +0x00 the glass colour, sRGB, times the glass weight
    float m_glassScRGB[4];          // +0x10 the same in scRGB
    float m_afterglowSRGB[4];       // +0x20 the afterglow colour, sRGB, times the afterglow weight
    float m_afterglowScRGB[4];      // +0x30
    float m_glassWeight;            // +0x40
    float m_afterglowWeight;        // +0x44
    float m_opacityTerm;            // +0x48 the blur's blend constant (CBlurEffect)
};
static_assert(offsetof(CCapturedGlassColorizationParameters, m_opacityTerm) == 0x48, "layout");
