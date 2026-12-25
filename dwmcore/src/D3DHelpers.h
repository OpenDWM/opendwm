#pragma once

// Globals.md section 6.5: the free D3D10 helpers of the device layer.

#include "dwmcore.h"
#include <d3d10_1.h>

class CDirect3DCaps;

// A clip that leaves nothing to draw (WPF's WGXHR_CLIPPEDTOEMPTY, a success code; CD3DDeviceLevel1::SetClipRect).
const HRESULT WGXHR_CLIPPEDTOEMPTY = 0x08980001;

// The sampler-state index of a filter and two address modes (g_pSamplerModes, CHwSurfaceRenderTargetSharedData).
namespace SamplerModeType
{
    enum Enum
    {
        PointClampClamp = 0,        // (names: filter, then the U and V address modes of the table entry)
        PointClampWrap = 1,
        PointWrapClamp = 2,
        PointWrapWrap = 3,
        LinearClampClamp = 4,
        LinearClampWrap = 5,
        LinearWrapClamp = 6,
        LinearWrapWrap = 7,
        // OpenDWM (docs/dcomp-plan.md D7c): the samplers with a mirrored axis, which Windows 7's table lacks
        // (CD3DDeviceLevel1::GetSamplerState): OpenDwmFirst + 9 for linear filtering + 3 x U's + V's SamplerAddress.
        OpenDwmFirst = 8,
    };
}

// OpenDWM: an address mode's place in the OpenDWM samplers' index (GetSamplerModeType).
namespace SamplerAddress
{
    enum Enum
    {
        Clamp = 0,
        Wrap = 1,
        Mirror = 2,
    };
}
const UINT c_cOpenDwmSamplerModes = 18;     // 2 filters x 3 x 3 addresses

void PopulateSurfaceDesc(UINT width, UINT height, DXGI_FORMAT format, D3D10_USAGE usage, UINT bindFlags,
                         UINT cpuAccessFlags, D3D10_TEXTURE2D_DESC *pDesc);
BOOL GetMinimalTextureDesc(ID3D10Device *pDevice, DXGI_FORMAT format, const CDirect3DCaps *pCaps,
                           D3D10_TEXTURE2D_DESC *pDesc, BOOL fUnused, DWORD dwUnused);
UINT CalcNumPrimitives(D3D10_PRIMITIVE_TOPOLOGY topology, UINT cVertices);
SamplerModeType::Enum GetSamplerModeType(D3D10_FILTER filter, D3D10_TEXTURE_ADDRESS_MODE addressU,
                                         D3D10_TEXTURE_ADDRESS_MODE addressV);

// The bits per pixel of the formats the device layer uses (0 for any other format). Inlined in the binary
// (CD3DSurface::Init, CD3DSurface::LockRect, CD3DSurface::CopyPixelsToBitmap, CD3DTexture::InitResource).
inline UINT D3DFormatBitsPerPixel(DXGI_FORMAT format)
{
    switch (format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
        return 128;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_UNORM:
        return 64;
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        return 32;
    case DXGI_FORMAT_R8_UNORM:
    case DXGI_FORMAT_A8_UNORM:     // PORT10: XAML's masks
        return 8;
    default:
        return 0;
    }
}
