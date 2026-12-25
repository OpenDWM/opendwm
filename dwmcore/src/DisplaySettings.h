#pragma once

// docs/CDisplaySet.md: the per-display text settings (the set's defaults at CDisplaySet+0x68, each display's at
// CDisplay+0x78). CDisplaySet fills them (layer 8); the glyph and text code reads them.

#include "dwmcore.h"

struct DisplaySettings
{
    DWORD PixelStructure;       // +0x00 0 none, 1 RGB, 2 BGR
    DWORD GammaLevel;           // +0x04 default 1900
    DWORD ClearTypeLevel;       // +0x08 default 100
    DWORD TextContrastLevel;    // +0x0C default 1, at most 6
    BOOL fClearTypeOn;          // +0x10 PixelStructure != 0
    float gammaExponent;        // +0x14 ClearTypeLevel / 300, negated for BGR
    float gammaFixed;           // +0x18 gammaExponent in 16.16
    BOOL fSimpleRamp;           // +0x1C RGB at ClearTypeLevel 100
    UINT uGammaIndex;           // +0x20 the CGammaHandler::sc_gammaRatios row, 0..12
    const BYTE *pGammaTable;    // +0x28
};
static_assert(offsetof(DisplaySettings, uGammaIndex) == 0x20, "DisplaySettings layout");
static_assert(sizeof(DisplaySettings) == 0x30, "DisplaySettings layout");
