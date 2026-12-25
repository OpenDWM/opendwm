// docs/CCapturedGlassColorizationParameters.md

#include "CCapturedGlassColorizationParameters.h"
#include "PixelConvert.h"
#include <math.h>

// 0x7FF4E0B98C0 CCapturedGlassColorizationParameters::SetscRGBGlassColor
void CCapturedGlassColorizationParameters::SetscRGBGlassColor(const D3DCOLORVALUE *pColor)
{
    float rWeight = m_glassWeight;
    m_glassScRGB[3] = 1.0f;
    m_glassScRGB[0] = rWeight * pColor->r;
    m_glassScRGB[1] = rWeight * pColor->g;
    m_glassScRGB[2] = rWeight * pColor->b;

    D3DCOLORVALUE sRGB = Convert_MilColorF_scRGB_To_MilColorF_sRGB(pColor);
    m_glassSRGB[0] = rWeight * sRGB.r;
    m_glassSRGB[1] = rWeight * sRGB.g;
    m_glassSRGB[2] = rWeight * sRGB.b;
    m_glassSRGB[3] = 1.0f;
}

// 0x7FF4E0B9EDC CCapturedGlassColorizationParameters::SetscRGBAfterglowColor
void CCapturedGlassColorizationParameters::SetscRGBAfterglowColor(const D3DCOLORVALUE *pColor)
{
    float rWeight = m_afterglowWeight;
    m_afterglowScRGB[3] = 1.0f;
    m_afterglowScRGB[0] = rWeight * pColor->r;
    m_afterglowScRGB[1] = rWeight * pColor->g;
    m_afterglowScRGB[2] = rWeight * pColor->b;

    D3DCOLORVALUE sRGB = Convert_MilColorF_scRGB_To_MilColorF_sRGB(pColor);
    m_afterglowSRGB[0] = rWeight * sRGB.r;
    m_afterglowSRGB[1] = rWeight * sRGB.g;
    m_afterglowSRGB[2] = rWeight * sRGB.b;
    m_afterglowSRGB[3] = 1.0f;
}

// 0x7FF4E0B994C CCapturedGlassColorizationParameters::IsGlassFullyOpaque
bool CCapturedGlassColorizationParameters::IsGlassFullyOpaque() const
{
    return fabs((double)((m_opacityTerm + m_afterglowWeight) - 0.0f)) < 0.0000011920929f;
}

static inline float ClampUnit(float r)
{
    if (r > 1.0f)
        return 1.0f;
    if (r < 0.0f)
        return 0.0f;
    return r;
}

// 0x7FF4E0EC2B4 CCapturedGlassColorizationParameters::GetEffectivescRGBBlendColor
// Opaque glass is the glass colour. Otherwise, the colour plus 0.6 of the afterglow, kept at least 0.1 opaque.
void CCapturedGlassColorizationParameters::GetEffectivescRGBBlendColor(bool fOpaque, D3DCOLORVALUE *pColor) const
{
    if (fOpaque)
    {
        pColor->r = m_glassScRGB[0];
        pColor->g = m_glassScRGB[1];
        pColor->b = m_glassScRGB[2];
        pColor->a = 1.0f;
        return;
    }

    pColor->r = ClampUnit(m_glassScRGB[0] + m_afterglowScRGB[0] * 0.60000002f);
    pColor->g = ClampUnit(m_glassScRGB[1] + m_afterglowScRGB[1] * 0.60000002f);
    pColor->b = ClampUnit(m_glassScRGB[2] + m_afterglowScRGB[2] * 0.60000002f);
    float rAlpha = 1.0f - m_opacityTerm;
    pColor->a = rAlpha <= 0.1f ? 0.1f : rAlpha;
}
