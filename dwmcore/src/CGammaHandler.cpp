// docs/CGammaHandler.md

#include "CGammaHandler.h"
#include "CFloatFPU.h"
#include "ImagingTables.inc"

static const float s_rgGammaRatios[130] = { GAMMA_RATIOS_DATA };
const GammaRatios CGammaHandler::sc_gammaRatios[13] = {
#define ROW(i) { { s_rgGammaRatios[10 * i + 0], s_rgGammaRatios[10 * i + 1], s_rgGammaRatios[10 * i + 2], \
                   s_rgGammaRatios[10 * i + 3], s_rgGammaRatios[10 * i + 4], s_rgGammaRatios[10 * i + 5], \
                   s_rgGammaRatios[10 * i + 6], s_rgGammaRatios[10 * i + 7], s_rgGammaRatios[10 * i + 8], \
                   s_rgGammaRatios[10 * i + 9] } }
    ROW(0), ROW(1), ROW(2), ROW(3), ROW(4), ROW(5), ROW(6), ROW(7), ROW(8), ROW(9), ROW(10), ROW(11), ROW(12)
#undef ROW
};

CGammaHandler g_GammaHandler;

// The byte nearest to v (0..255).
static BYTE NearestByte(float v)
{
    return (BYTE)CFloatFPU::SmallRound(v);
}

// 0x7FF4E0F7450 CGammaHandler::CalculateGammaTable
void CGammaHandler::CalculateGammaTable(GammaTable *pTable, UINT level)
{
    const GammaRatios &r = sc_gammaRatios[level];
    float a = r.f[0] * 4.0314341f;
    float b = r.f[1] * 4.0156865f;
    float c = r.f[2] * 4.0314341f;
    float d = r.f[3] * 4.0156865f;
    for (int i = 0; i < 256; i++)
    {
        float t = (float)i * 0.0039215689f;
        float u = (1.0f - t) * t;
        pTable->entries[i][0] = NearestByte((((t * b) + d) * u + t) * 255.0f);
        pTable->entries[i][1] = NearestByte((((t * a) + c) * u) * 255.0f);
    }
}

// 0x7FF4E10742C CGammaHandler::CGammaHandler
// 0x7FF4E10741C (the dynamic initializer of g_GammaHandler)
CGammaHandler::CGammaHandler()
{
    CalculateGammaTable(&m_table, 9);
}
