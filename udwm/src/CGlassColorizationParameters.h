#pragma once

#include "udwm.h"

// GDI+ style 32-bit ARGB colour (BGRA in memory).
union GpCC
{
    DWORD argb;
    BYTE bgra[4];
};

// docs/CGlassColorizationParameters.md: the glass colorization settings (POD, 7 DWORDs). The field order is
// the order of DwmpReadColorizationParameters / DwmpPersistColorizationParameters.
class CGlassColorizationParameters
{
public:
    CGlassColorizationParameters();

    void ResetToDefaults();
    void AdjustWindowColorization(const GpCC *pColor, float factor, bool fOpaque, bool fNoFactor);
    void GetAfterglow_scRGB(D3DCOLORVALUE *pColor) const;
    void GetColor_scRGB(D3DCOLORVALUE *pColor) const;
    void Apply(bool fForceOpaque, bool fPersistMaxPower, bool fNoBroadcast, bool fNoPersist);

    DWORD *AsArray() { return &m_color; }
    const DWORD *AsArray() const { return &m_color; }

    DWORD m_color;                      // +0x00 ColorizationColor (ARGB)
    DWORD m_afterglow;                  // +0x04 ColorizationAfterglow (ARGB)
    UINT m_colorBalance;                // +0x08 ColorizationColorBalance (%)
    UINT m_afterglowBalance;            // +0x0C ColorizationAfterglowBalance (%)
    UINT m_blurBalance;                 // +0x10 ColorizationBlurBalance (%)
    UINT m_glassReflectionIntensity;    // +0x14 ColorizationGlassReflectionIntensity
    UINT m_opaqueBlend;                 // +0x18 ColorizationOpaqueBlend / MaxPowerOpaqueBlend
};
static_assert(offsetof(CGlassColorizationParameters, m_opaqueBlend) == 0x18, "CGlassColorizationParameters layout");
static_assert(sizeof(CGlassColorizationParameters) == 0x1C, "CGlassColorizationParameters layout");
