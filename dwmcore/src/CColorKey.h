#pragma once

// docs/CColorKey.md: a colour-key range, a per-channel [min, max] box in RGBA (empty unless every max >= its min).

#include "dwmcore.h"

class CColorKey
{
public:
    CColorKey();

    bool IsNonEmpty() const;
    bool IsNonEmptyOverNormalizedRange() const;
    bool operator==(const CColorKey &other) const;

    D3DCOLORVALUE m_min;        // +0x00 (1, 1, 1, 1 by default)
    D3DCOLORVALUE m_max;        // +0x10 (0, 0, 0, 0 by default)
};
static_assert(sizeof(CColorKey) == 0x20, "CColorKey layout");
