#pragma once

// docs/CGradientColorData.md: the colours of a gradient brush and their positions along the gradient (0..1), the input
// of CGradientTextureGenerator::GenerateGradientTexture.

#include "DynArray.h"
#include "dwmcore.h"

class CGradientColorData
{
public:
    HRESULT SetColors(const D3DCOLORVALUE *pColors, UINT cColors);
    HRESULT AddColorWithPosition(const D3DCOLORVALUE *pColor, float position);
    HRESULT CopyFrom(const CGradientColorData *pSrc);
    HRESULT ApplyOpacity(float opacity);

    // Empties both lists (inlined in the gradient brushes).
    void Clear()
    {
        m_colors.SetCount(0);
        m_positions.SetCount(0);
    }

    UINT GetCount() const { return m_colors.GetCount(); }
    const D3DCOLORVALUE *GetColorsPtr() const { return m_colors.GetDataBuffer(); }
    const float *GetPositionsPtr() const { return m_positions.GetDataBuffer(); }

    DynArray<D3DCOLORVALUE, 0> m_colors;    // +0x00
    DynArray<float, 0> m_positions;         // +0x20 as many as m_colors
};
static_assert(offsetof(CGradientColorData, m_positions) == 0x20, "CGradientColorData layout");
static_assert(sizeof(CGradientColorData) == 0x40, "CGradientColorData layout");
