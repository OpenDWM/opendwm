// docs/GraphicsAccelerationTier.md

#include "GraphicsAccelerationTier.h"
#include "HwCaps.h"

// 0x7FF4E18D6A0 g_rgTierRequirements (values from the original's .data).
const TierRequirements g_rgTierRequirements[3] =
{
    { 0x00000, 0, false, 0, 0, nullptr, 1 },
    { 0x10000, 30 * 1024 * 1024, true, 0, 0, CheckTier1_0SpecificCaps, 0 },
    { 0x20000, 120 * 1024 * 1024, true, 2, 2, CheckTier2_0SpecificCaps, 0 },
};

// 0x7FF4E0F8D80 CheckTier1_0SpecificCaps
bool CheckTier1_0SpecificCaps(const CDirect3DCaps &caps)
{
    return SUCCEEDED(HwCaps::CheckDeviceLevel1(caps));
}

// 0x7FF4E0F8D9C CheckTier2_0SpecificCaps
bool CheckTier2_0SpecificCaps(const CDirect3DCaps &caps)
{
    return caps.m_cMaxTextureStages >= 4 && caps.m_fCap18 != 0;
}

// 0x7FF4E0F8CEC GraphicsAccelerationTier::GetTier
// The tier of the last row (from row 1) whose requirements are all met.
int GraphicsAccelerationTier::GetTier(UINT cbVideoMemory, const CDirect3DCaps &caps)
{
    UINT i = 1;
    do
    {
        const TierRequirements &row = g_rgTierRequirements[i];
        if (cbVideoMemory < row.cbMinVideoMemory && !row.fIgnoreVideoMemory)
            break;
        if (caps.m_uPixelShaderVersion < row.uMinPixelShaderVersion)
            break;
        if (caps.m_uVertexShaderVersion < row.uMinVertexShaderVersion)
            break;
        if (row.pfnCheckSpecificCaps && !row.pfnCheckSpecificCaps(caps))
            break;
        i++;
    } while (i < 3);
    return g_rgTierRequirements[i - 1].tier;
}
