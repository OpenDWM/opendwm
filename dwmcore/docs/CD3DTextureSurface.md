# CD3DTextureSurface

**Base:** `CD3DSurface` (same layout, 176 bytes) · **Implements:** `IDWMPixelFormat` (secondary vtable, as `CD3DSurface`) · **Size:** 0xB0 bytes (176)
**Source:** `export/classes/CD3DTextureSurface.c` (4 functions, 112 lines)
**Re-implementation:** `src/CD3DTextureSurface.h/.cpp` (layer 7a; vtables `0x7FF4E176420`, `0x7FF4E179610`) · **Tests:** `Device_ResourceManagerLifetime`

## Purpose
`CD3DTextureSurface` is the **view** of level 0 of a `CD3DTexture`. Its layout and vtables are those of `CD3DSurface` (`CD3DSurface.md`); the difference is in its life cycle: the texture belongs to the parent `CD3DTexture`, so the view is registered with the resource manager with **size 0** (no separate video-memory accounting) and it does not own the texture's format description. `CD3DTexture::GetD3DSurfaceLevel` creates it on first use and keeps it in the texture's level array.

## Field layout
Identical to `CD3DSurface` (see `CD3DSurface.md`): texture pointer at +0x58 (AddRef'd), subresource at +0x60, description at +0x64..+0x8F, format class at +0x94, SRV at +0x98, RTV at +0xA0.

## Vtable
Primary `CD3DTextureSurface::vftable{for CD3DResource}`; secondary `CD3DTextureSurface::vftable{for IDWMPixelFormat}` at +0x50.

## Methods

### CD3DTextureSurface(ID3D10Texture2D *tex) `0x7FF4E0DD4E4`
Calls the `CD3DSurface` constructor with `tex`, then sets the primary and secondary vptrs to the `CD3DTextureSurface` tables.

### Create(CD3DResourceManager *mgr, ID3D10Texture2D *tex, CD3DSurface **out) `0x7FF4E0DD540`
Allocates 176 bytes from `WPF::g_pProcessHeap` (line 48 on failure: `E_OUTOFMEMORY`), constructs, `Init(mgr)`, then `*out = object` (on success) or `NULL` (failure; `DoStackCapture(hr, 48)`).

### Init(CD3DResourceManager *mgr) `0x7FF4E0DD5C8`
1. `tex->GetDesc(this+0x64)` (through the texture pointer at +0x58, vtbl +0x60).
2. `CD3DResource::Init(this, mgr, 0)`: size 0, valid.
3. If `m_usageFlags & 8` (shader resource): `device->CreateShaderResourceView(tex, NULL, &m_srv)` (vtbl +0x258; line 124 on failure).
4. If `m_usageFlags & 0x20` (render target): `device->CreateRenderTargetView(tex, NULL, &m_rtv)` (vtbl +0x260; line 136 on failure).
Note: unlike `CD3DSurface::Init` this path does not compute the format class or size (the parent texture already accounted for the memory).

### ReleaseD3DResources() `0x7FF4E0DE030`
Releases and nulls the texture pointer (+0x58), the SRV (+0x98) and the RTV (+0xA0).

## Constants
- DoStackCapture lines 48, 124, 136. `E_OUTOFMEMORY` `0x8007000E`.

## Relationships
- Created by `CD3DTexture::GetD3DSurfaceLevel`. Base `CD3DSurface`, `CD3DResource`.

## Open questions
1. Not an issue: the parent texture's `InitResource` rejects the formats without a size, and the view does not need a colour space of its own (its `m_colorSpace` stays 0).

From the re-implementation: `Create` does not check `Init`'s result (`*ppSurface` is set either way; null only when the allocation fails). `ReleaseD3DResources` does not tell the device (a texture view is never a render target there). The views are made from `m_desc.BindFlags`.
