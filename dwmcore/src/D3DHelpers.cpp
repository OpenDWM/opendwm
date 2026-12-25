// Globals.md section 6.5

#include "D3DHelpers.h"
#include "CDirect3DCaps.h"

// 0x7FF4E0DE418 PopulateSurfaceDesc
// One mip level, one slice, no multisampling. The binary ignores usage and cpuAccessFlags (every caller passes
// D3D10_USAGE_DEFAULT and 0, so LTCG folded them to constants); they are honored here.
void PopulateSurfaceDesc(UINT width, UINT height, DXGI_FORMAT format, D3D10_USAGE usage, UINT bindFlags,
                         UINT cpuAccessFlags, D3D10_TEXTURE2D_DESC *pDesc)
{
    pDesc->MipLevels = 1;
    pDesc->ArraySize = 1;
    pDesc->SampleDesc.Count = 1;
    pDesc->Width = width;
    pDesc->Height = height;
    pDesc->Format = format;
    pDesc->SampleDesc.Quality = 0;
    pDesc->BindFlags = bindFlags;
    pDesc->Usage = usage;
    pDesc->MiscFlags = 0;
    pDesc->CPUAccessFlags = cpuAccessFlags;
}

// 0x7FF4E0EDA2C GetMinimalTextureDesc
// Clamps the size to the device's maximum texture size; TRUE when it had to. The device, the format and the last two
// arguments are not used.
BOOL GetMinimalTextureDesc(ID3D10Device *pDevice, DXGI_FORMAT format, const CDirect3DCaps *pCaps,
                           D3D10_TEXTURE2D_DESC *pDesc, BOOL fUnused, DWORD dwUnused)
{
    UNREFERENCED_PARAMETER(pDevice);
    UNREFERENCED_PARAMETER(format);
    UNREFERENCED_PARAMETER(fUnused);
    UNREFERENCED_PARAMETER(dwUnused);

    BOOL fClamped = FALSE;
    if (pDesc->Width > pCaps->m_uMaxTextureWidth)
    {
        pDesc->Width = pCaps->m_uMaxTextureWidth;
        fClamped = TRUE;
    }
    if (pDesc->Height > pCaps->m_uMaxTextureHeight)
    {
        pDesc->Height = pCaps->m_uMaxTextureHeight;
        fClamped = TRUE;
    }
    return fClamped;
}

// 0x7FF4E0BB208 CalcNumPrimitives
// Lists and strips only (0 for the other topologies).
UINT CalcNumPrimitives(D3D10_PRIMITIVE_TOPOLOGY topology, UINT cVertices)
{
    switch (topology)
    {
    case D3D10_PRIMITIVE_TOPOLOGY_LINELIST:
        return cVertices / 2;
    case D3D10_PRIMITIVE_TOPOLOGY_TRIANGLELIST:
        return cVertices / 3;
    case D3D10_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP:
        return cVertices >= 3 ? cVertices - 2 : 0;
    default:
        return 0;
    }
}

namespace
{
SamplerAddress::Enum ToSamplerAddress(D3D10_TEXTURE_ADDRESS_MODE address)
{
    switch (address)
    {
    case D3D10_TEXTURE_ADDRESS_WRAP:
        return SamplerAddress::Wrap;
    case D3D10_TEXTURE_ADDRESS_MIRROR:
        return SamplerAddress::Mirror;
    default:
        return SamplerAddress::Clamp;
    }
}
}

// 0x7FF4E0BD598 GetSamplerModeType
// Linear filtering (MIN_MAG_MIP_LINEAR) adds 4, a wrapped U 2 and a wrapped V 1; anything else counts as point or
// clamp. PORT10: OpenDWM's samplers serve a mirrored axis (DirectComposition's extend modes, D7c); without one the index
// is the binary's.
SamplerModeType::Enum GetSamplerModeType(D3D10_FILTER filter, D3D10_TEXTURE_ADDRESS_MODE addressU,
                                         D3D10_TEXTURE_ADDRESS_MODE addressV)
{
    const SamplerAddress::Enum u = ToSamplerAddress(addressU), v = ToSamplerAddress(addressV);
    if (u == SamplerAddress::Mirror || v == SamplerAddress::Mirror)
    {
        return static_cast<SamplerModeType::Enum>(SamplerModeType::OpenDwmFirst +
                                                  (filter == D3D10_FILTER_MIN_MAG_MIP_LINEAR ? 9 : 0) + 3 * u + v);
    }
    int type = 0;
    if (filter == D3D10_FILTER_MIN_MAG_MIP_LINEAR)
        type = 4;
    if (addressU == D3D10_TEXTURE_ADDRESS_WRAP)
        type += 2;
    if (addressV == D3D10_TEXTURE_ADDRESS_WRAP)
        type += 1;
    return (SamplerModeType::Enum)type;
}
