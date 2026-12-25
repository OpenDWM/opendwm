#pragma once

// docs/GraphicsAccelerationTier.md: the graphics acceleration tier of a device (0, 0x10000 or 0x20000), from the
// requirement rows g_rgTierRequirements. CDisplay stores it.

#include "CDirect3DCaps.h"

// One row of g_rgTierRequirements (0x7FF4E18D6A0, 40 bytes each).
struct TierRequirements
{
    int tier;                                       // +0x00 the result when this row is the last one met
    UINT cbMinVideoMemory;                          // +0x04 30 MB (row 1), 120 MB (row 2)
    bool fIgnoreVideoMemory;                        // +0x08 set in both rows
    UINT uMinPixelShaderVersion;                    // +0x0C CDirect3DCaps +0x0C
    UINT uMinVertexShaderVersion;                   // +0x10 CDirect3DCaps +0x08
    bool (*pfnCheckSpecificCaps)(const CDirect3DCaps &caps);    // +0x18
    UINT uReserved;                                 // +0x20 1 in row 0, else 0 (not read)
};
static_assert(sizeof(TierRequirements) == 40, "TierRequirements layout");
static_assert(offsetof(TierRequirements, pfnCheckSpecificCaps) == 0x18, "TierRequirements layout");

extern const TierRequirements g_rgTierRequirements[3];     // 0x7FF4E18D6A0

namespace GraphicsAccelerationTier
{
    int GetTier(UINT cbVideoMemory, const CDirect3DCaps &caps);
}

bool CheckTier1_0SpecificCaps(const CDirect3DCaps &caps);
bool CheckTier2_0SpecificCaps(const CDirect3DCaps &caps);
