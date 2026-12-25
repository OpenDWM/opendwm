#include "CGlassColorizationParameters.h"
#include "Globals.h"
#include "platform/UserKeys.h"

// 0x7FF72FA3CE4 CGlassColorizationParameters::CGlassColorizationParameters
CGlassColorizationParameters::CGlassColorizationParameters()
{
    ResetToDefaults();
}

// 0x7FF72FA3CFC CGlassColorizationParameters::ResetToDefaults
void CGlassColorizationParameters::ResetToDefaults()
{
    m_color = 0xFF409EFE;
    m_colorBalance = 27;
    m_blurBalance = 73;
    m_glassReflectionIntensity = 50;
    m_afterglow = 0;
    m_afterglowBalance = 0;
    m_opaqueBlend = 0;
}

// 0x7FF72FA4128 CGlassColorizationParameters::AdjustWindowColorization
// Blends a window's colour toward ColorizationColor with weight ColorBalance/100 * factor and stores the
// effective colour and balances in this (temporary) parameter block. All arithmetic is single precision.
void CGlassColorizationParameters::AdjustWindowColorization(const GpCC *pColor, float factor, bool fOpaque,
                                                             bool fNoFactor)
{
    D3DCOLORVALUE c;
    float base[4];
    NormalizesRGBColor((const BYTE *)pColor, &c.r);
    NormalizesRGBColor((const BYTE *)&m_color, base);

    float transparency = 1.0f - c.a;
    float afterglowBalance = (float)m_afterglowBalance / 100.0f * transparency;
    float blurBalance = (float)m_blurBalance / 100.0f * transparency;
    float t = (float)m_colorBalance / 100.0f * factor;

    Premultiply(&c);

    D3DCOLORVALUE out;
    float keep = 1.0f - t;
    out.a = keep * c.a + t;
    out.r = keep * c.r + base[0] * t;
    out.g = keep * c.g + base[1] * t;
    out.b = keep * c.b + base[2] * t;
    Unpremultiply(&out);
    PacksRGBColor(&out.r, (BYTE *)&m_color);

    if (fOpaque)
        blurBalance = 0.0f;
    else if (!fNoFactor)
        blurBalance = 1.0f - (1.0f - blurBalance) * factor;

    m_colorBalance = (UINT)(int)floorf(out.a * 100.0f + 0.5f);
    m_afterglowBalance = (UINT)(int)floorf(afterglowBalance * 100.0f + 0.5f);
    m_blurBalance = (UINT)(int)floorf(blurBalance * 100.0f + 0.5f);
}

// 0x7FF72FA4644 CGlassColorizationParameters::GetAfterglow_scRGB
void CGlassColorizationParameters::GetAfterglow_scRGB(D3DCOLORVALUE *pColor) const
{
    float rgba[4];
    NormalizesRGBColor((const BYTE *)&m_afterglow, rgba);
    sRGBColorToscRGBColor(rgba, &pColor->r);
}

// 0x7FF72FA4674 CGlassColorizationParameters::GetColor_scRGB
void CGlassColorizationParameters::GetColor_scRGB(D3DCOLORVALUE *pColor) const
{
    float rgba[4];
    NormalizesRGBColor((const BYTE *)&m_color, rgba);
    sRGBColorToscRGBColor(rgba, &pColor->r);
}

// 0x7FF72FB79B8 CGlassColorizationParameters::Apply
// Forces opaque mode when transparency isn't allowed, persists the settings and broadcasts
// WM_DWMCOLORIZATIONCOLORCHANGED (wParam = API colour, lParam = opaque blend) to all applications.
void CGlassColorizationParameters::Apply(bool fForceOpaque, bool fPersistMaxPower, bool fNoBroadcast,
                                         bool fNoPersist)
{
    if (!m_opaqueBlend && fForceOpaque)
        m_opaqueBlend = 1;

    if (fNoBroadcast)
        return;

    if (fPersistMaxPower)
        UserKeys::SetDword(L"Software\\Microsoft\\Windows\\DWM", L"ColorizationMaxPowerOpaqueBlend",
                           m_opaqueBlend);     // PORT10: the user's key (platform/UserKeys.h)
    if (!fNoPersist)
        DwmpPersistColorizationParameters(AsArray());

    DWORD color = 0;
    DwmpCalculateColorizationColor(AsArray(), &color);

    DWORD recipients = BSM_APPLICATIONS;
    BroadcastSystemMessageW(BSF_POSTMESSAGE | BSF_FORCEIFHUNG | BSF_ALLOWSFW | BSF_IGNORECURRENTTASK, &recipients,
                            WM_DWMCOLORIZATIONCOLORCHANGED, color, (int)m_opaqueBlend);
}
