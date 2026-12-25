# CD3DSurface

**Base:** `CD3DResource` · **Implements:** `IDWMPixelFormat` (secondary vtable at +0x50) · **Size:** 0xB0 (`Create` allocates
176 bytes) · **Vtables:** `0x7FF4E1762F8` (`CD3DResource` side), `0x7FF4E179610` (`IDWMPixelFormat`, shared with
`CD3DTextureSurface`) · **Source:** `export/classes/CD3DSurface.c` (14 functions) · **Re-implementation:** `src/CD3DSurface.h/.cpp`
(layer 7a) · **Tests:** `Device_WarpClearDrawReadBack` (render target, `CopyPixelsToBitmap`), `Device_ResourceManagerLifetime`

## Purpose
One level of a 2-D texture used as a render target, a shader resource or a CPU-mapped surface, with its views. The device's
render targets, the destination textures and the read-back staging copies are `CD3DSurface`s; a `CD3DTexture`'s level views are
the subclass `CD3DTextureSurface`. Its `IDWMPixelFormat` side tells the imaging code the format, colour space and alpha mode.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x4F | `CD3DResource` | | |
| +0x50 | vptr | | `IDWMPixelFormat` |
| +0x58 | `ID3D10Texture2D *` | `m_pTexture` | owned |
| +0x60 | `UINT` | `m_uSubresource` | 0 |
| +0x64 | `D3D10_TEXTURE2D_DESC` | `m_desc` | `GetDesc` in `Init`; `CD3DDeviceLevel1::SetRenderTarget` copies it |
| +0x90 | `bool` | `m_fHasAlpha` | `HasAlphaChannel(format)` |
| +0x94 | `ColorSpace` | `m_colorSpace` | 2 (scRGB) for the float formats, 1 (sRGB) for the others |
| +0x98 | `ID3D10ShaderResourceView *` | `m_pShaderResourceView` | when `BindFlags & SHADER_RESOURCE` |
| +0xA0 | `ID3D10RenderTargetView *` | `m_pRenderTargetView` | when `BindFlags & RENDER_TARGET`, unless `Init`'s flag 0x100 |
| +0xA8 | | | padding |

## Vtables
`CD3DResource` side (`0x7FF4E1762F8`): `AddRef`, `Release` (`0x7FF4E0B4770`, `CMILPoolResource::Release`), the deleting destructor,
`IsValid`, `RequiresDelayedRelease` (false), `ReleaseD3DResources`, `CheckD3DResidencyAndDestroy` (no-op).
`IDWMPixelFormat` side (`0x7FF4E179610`): `QueryInterface` (`0x7FF4E157BB8`), `AddRef`/`Release` adjustor thunks (the `Release`
one `0x7FF4E0DE1B0`), `GetPixelFormat` (`0x7FF4E157BA8`), `HasPremultipliedAlpha` (`0x7FF4E157B9C`), `GetColorSpace`
(`0x7FF4E157B90`). The bodies are reached through adjustor thunks (`this - 0x50`).

## Methods
- `CD3DSurface(pTexture)` `0x7FF4E0DD398`: stores and AddRefs the texture, zeroes the subresource, the views,
  `m_fHasAlpha` and `m_colorSpace`. `~CD3DSurface` `0x7FF4E0DDF4C` releases the texture and the views.
- `Create(pManager, pTexture, UINT *pFlags, pInitialData, ppSurface)` `0x7FF4E0F66AC`: allocate, construct, `Init(pManager,
  pFlags)` (line 83); `pInitialData` is not used.
- `Create(pManager, D3D10_TEXTURE2D_DESC desc, pInitialData, ppSurface)` `0x7FF4E0F6A10`: `CD3DDeviceLevel1::CreateTexture(&desc,
  pInitialData, &pTexture, nullptr)` (line 44), then the first `Create` (line 49).
- `Init(pManager, pFlags)` `0x7FF4E0F6750`: `GetDesc`; `m_fHasAlpha`; colour space scRGB for `R32G32B32A32_FLOAT`,
  `R16G16B16A16_FLOAT`, sRGB for `R16G16B16A16_UNORM`, `R10G10B10A2_UNORM`, `R8G8B8A8_UNORM`, `R8_UNORM`, `B8G8R8A8_UNORM`,
  `B8G8R8X8_UNORM`; any other format fails with `WINCODEC_ERR_INTERNALERROR` (`0x88982F48`, line 155). The accounted size is
  `Width * Height * bytes per pixel` (`D3DFormatBitsPerPixel`, `Globals.md`), **0 for a `DYNAMIC` texture** (system memory).
  `CD3DResource::Init`. Then the shader-resource view (line 193) and the render-target view (line 204; skipped when `*pFlags & 0x100`,
  `c_uSurfaceFlagNoRenderTargetView`).
- `ReleaseD3DResources()` `0x7FF4E0F6890`: a render target first tells the device (`CD3DDeviceLevel1::ReleaseUseOfRenderTarget`,
  which unbinds it if current); releases the texture and both views.
- `LockRect(LOCKED_RECT *, const RECT *prc, D3D10_MAP)` `0x7FF4E10D698`: `Map(m_uSubresource, map)` (line 127); `Pitch` = row
  pitch, `pBits` = the rectangle's top-left pixel. `LOCKED_RECT` is `{ INT Pitch; BYTE *pBits; }`.
- `GetSurfaceSize(&w, &h)` `0x7FF4E11AE24`.
- `CopyPixelsToBitmap(const CMilRectU &rcSource, UINT cRects, const CMilRectU *rgRects, IMILBitmap *pBitmap, int x, int y)`
  `0x7FF4E10CAA0`: a `STAGING`/`CPU_ACCESS_READ` surface of `rcSource`'s size and this format (line 345);
  `CD3DDeviceLevel1::CopySurfaceRect(this, &rcSource, pStaging, nullptr)`; `LockRect(READ)` (385); `MILHrCreateBitmapFromMemory`
  over the mapped bits (404); `DXGIFormatFromIBitmapSource(pBitmap)` (411); a `CFormatConverter::HrConvertBitmapNoHalftone` when
  the formats differ (428); `pBitmap->Lock` of `(x, y, width, height)` for writing (441), `GetDataPointer` (443), `GetStride`
  (444). Then for each of `rgRects` (or `rcSource` alone when there are none) intersected with `rcSource`: the byte offset of the
  intersection in the locked buffer, with 32-bit overflow checks (`HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW)`, lines 507, 511,
  513), and `CopyPixels` (523). Cleanup unmaps and `DestroyAndRelease`s the staging surface.
- `QueryInterface` `0x7FF4E157BB8`: `IUnknown` and `IDWMPixelFormat` answer the `IDWMPixelFormat` pointer (AddRef); **any other
  IID returns `E_INVALIDARG`** (not `E_NOINTERFACE`).
- `GetPixelFormat` (`m_desc.Format`, S_OK), `HasPremultipliedAlpha` (`m_fHasAlpha`), `GetColorSpace` (`m_colorSpace`).

## Relationships
`CD3DResource`, `CD3DResourceManager`, `CD3DDeviceLevel1` (`CreateTexture`, `CopySurfaceRect`, `ReleaseUseOfRenderTarget`,
`SetRenderTarget`), `CD3DTextureSurface` (subclass), the imaging layer (`MILHrCreateBitmapFromMemory`, `CFormatConverter`).
