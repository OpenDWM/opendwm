#pragma once

// docs/CGammaHandler.md: the display gamma ramps. CalculateGammaTable fills the 256 two-byte entries of one GammaLevel
// (0..12); the global g_GammaHandler holds level 9 (the default GammaLevel 1900).

#include <windows.h>

struct GammaRatios
{
    float f[10];                // only f[0..3] are read
};
static_assert(sizeof(GammaRatios) == 40, "GammaRatios layout");

struct GammaTable
{
    BYTE entries[256][2];       // [i][0]: the curve; [i][1]: the correction term
};
static_assert(sizeof(GammaTable) == 0x200, "GammaTable layout");

class CGammaHandler
{
public:
    CGammaHandler();

    static void CalculateGammaTable(GammaTable *pTable, UINT level);

    static const GammaRatios sc_gammaRatios[13];   // 0x7FF4E17E3C0

    GammaTable m_table;         // +0x000
};
static_assert(sizeof(CGammaHandler) == 0x200, "CGammaHandler layout");

extern CGammaHandler g_GammaHandler;    // 0x7FF4E189900
