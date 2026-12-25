# CHwDestinationTexture

**Base:** `CMILPoolResource` (primary, vptr at +0x00, `CHwDestinationTexture::vftable{for CMILPoolResource}`) and `CHwTexturedColorSource` (secondary, at +0x18, `{for CHwTexturedColorSource}`) · **Implements:** the textured colour-source interface (group 7) · **Size:** 232 bytes (0xE8, `WPF::g_pProcessHeap->Alloc(232)` in `Create`)
**Source:** `export/classes/CHwDestinationTexture.c` (12 functions, 467 lines)

## Purpose
A `CHwDestinationTexture` holds a **copy of the destination (the render target's current contents) in a video-memory texture**, so that a shader can read what is already on the surface under a translucent or blended primitive. The copy is taken for a source rectangle around the primitive (`SetContents`, `CalculateSourceRect`), inflated and aligned as needed, and the shader samples it with the texture coordinates computed from the device-space bounds (`TransformDeviceSpaceBoundsToTextureSpaceBounds`, `TransformDeviceSpaceToTextureCoordinates`). It is a pool resource: it lives in a `CHwDestinationTexturePool` (group 6 `CHwDestinationTexturePool`, not documented here) and is evicted with the other video-memory resources.

It is also the source of the blur input: `CHwBlurShader::BlurFirstStageIntoIntermediate` calls the three transform functions to map dirty rectangles into this texture's space.

## Field layout (object offsets)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `CMILPoolResource` | base | vptr, refcount (+0x08), pool |
| +0x18 | `CHwTexturedColorSource` | secondary base | vptr at +0x18; its fields (device at +0x28, texture at +0x80) are relative to +0x18 |
| +0x80 | `CD3DVidMemOnlyTexture*` | m_texture | QWORD index 16. Released in the destructor. `SendDeviceStates` reads it from the colour-source subobject (+0x18), where it is at +0x68: the same object |
| +0x78 | `CHwSurfaceRenderTarget*` | m_rt | the render target the contents came from (`SetContents` stores `a2` at `a1+120`) |
| +0x88 | `DWORD` | m_formatOfRT | copy of the RT format (`IsOpaque` reads the alpha of it, code index 36 at +0x90) |
| +0x98..+0xA7 | `DWORD[4]` | m_sourceRect | the source rectangle after `CalculateSourceRect` (`a1+200..212` in the code: left, top, right, bottom) |
| +0xA8 | `DWORD` | m_texFormat | DXGI format of the texture (`a1+168`) |
| +0xAC | `DWORD` | m_texWidth | allocated texture width (`a1+172`) |
| +0xB0 | `DWORD` | m_texHeight | allocated texture height (`a1+176`) |
| +0xB4 | `BYTE` | m_needsUpdate | `a1+180`: set to 1 by `UpdateSourceRect` after the copy, 0 when the texture is recreated |
| +0xB8 | `DWORD` | m_srcWidth | `a1+184` = right - left of the source rect |
| +0xBC | `DWORD` | m_srcHeight | `a1+188` = bottom - top |
| +0xC0 | `DWORD` | m_offsetX | `a1+192` (the rect's offset inside the texture) |
| +0xC4 | `DWORD` | m_offsetY | `a1+196` |
| +0x6C | `BYTE` | m_rtOpaque | `a1+108`: the render target is opaque (`SetContents`) |
| +0x70 | `DWORD` | m_rtFlag | `a1+112` |

(The code reads and writes these fields through the `DWORD` index forms, e.g. `a1+200` is DWORD index 50; the table gives byte offsets relative to the primary object.)

## Vtable
`CHwDestinationTexture::vftable{for CMILPoolResource}` (primary) and `{for CHwTexturedColorSource}` (secondary at +0x18). The destructor (`0x7FF4E11862C`) sets the primary vptr, releases the texture (`+0x80`, vtbl +0x08), destroys the secondary base (`~CHwTexturedColorSource` at +0x18), destroys `CMILPoolResource`.

## Methods

### CalculateSourceRect(uint rtW, uint rtH, const RECT *rect, uint align, int inflate, int pad, RECT *out) `0x7FF4E0C8550`
The rectangle arithmetic that maps a device-space rectangle to a source rectangle inside the render target, inflated by `pad` and clipped to the render target size (`rtW × rtH`):
- `left = max(rect.left - pad, 0)`, clipped to `rtW`; `right = min(rect.right + pad, rtW)` (the code's `v10`, `v13`, `v15`, `v7`);
- `top`, `bottom` the same with `rtH`;
- if `align > 1`: `left &= ~(align - 1)` and `right = (right + align - 1) & ~(align - 1)` (so the copy is aligned to `align` texels);
- the result is the intersection with the render target size; `out = {left, top, right, bottom}`.
Used with `inflate = 1`, `align = a4`, `pad = a8`. The three `TransformDeviceSpaceBoundsTo…` functions below call it.

### SetContents(CHwSurfaceRenderTarget *rt, const RECT *rect, …) `0x7FF4E0C86F8`
1. `rt->GetSize(&w, &h)` (line 500), `rt->GetFormat(&fmt)` (line 501).
2. `CalculateSourceRect(w, h, rect, align, 1, pad, &m_sourceRect)`; `m_srcWidth`, `m_srcHeight` from it.
3. If the texture is missing, not valid, has a different format, or is smaller than the source (`m_texWidth < srcW` or `m_texHeight < srcH`): release it and create a new one: width and height are the max of the old and new sizes, `PopulateSurfaceDesc(w, h, fmt, D3D10_USAGE_DEFAULT, 0x28 (SHADER_RESOURCE 0x8 | RENDER_TARGET 0x20), 0, &desc)`, `CD3DVidMemOnlyTexture::Create(&desc, evictable = 0, device, &m_texture, NULL)` (line 581 on failure). `m_needsUpdate = 0`, `m_rtOpaque`, `m_rtFlag` recorded, the colour source's filter mode set (`SetFilterAndWrapModes(+0x18, 0)`).
4. Offsets: `m_offsetX = texWidth - srcW` (or 0 if the rect is outside), `m_offsetY` likewise.
5. The copy into the texture is then done by `UpdateSourceRect` (below).

### UpdateSourceRect(const RECT *rect, const POINT *dst, rt) `0x7FF4E0C8AD0`
If the texture exists (`m_texWidth`, `m_texHeight` non-zero): `CHwSurfaceRenderTarget::PopulateDestinationTexture(rt, rect, dst)` copies the render-target region into the texture (line 0x349 = 841 on failure). `m_needsUpdate = 1`.

### TransformDeviceSpaceBoundsToInflatedDeviceSpaceBounds(uint rtW, uint rtH, uint pad, …, RECT *out) `0x7FF4E0C8D24`
`CalculateSourceRect(...)` with `inflate = 1` (the blur inflation).

### TransformDeviceSpaceBoundsToTextureSpaceBounds(const D2DVector2 &origin, const RECT &in, RECT *out) `0x7FF4E0C8D64`
`out = in - origin` component-wise: `out.left = in.left - origin.x`, `out.top = in.top - origin.y`, `out.right = in.right - origin.x`, `out.bottom = in.bottom - origin.y`.

### TransformDeviceSpaceToTextureCoordinates(const D2DVector2 &scale, const D2DVector2 &size, const RECT &in, float *out) `0x7FF4E0C9B40`
`u0 = (in.left - origin.x) * scale.x`, `v0 = (in.top - origin.y) * scale.y`, `u1 = (in.right - origin.x) * scale.x`, `v1 = (in.bottom - origin.y) * scale.y` (the scale is `1 / texture size`, the origin the source rect's top-left in device space). Output `float[4]`.

### IsOpaque() `0x7FF4E0CE7B0`
Returns `!HasAlphaChannel(m_formatOfRT)`.

### SendDeviceStates(ulong a, ulong stage) `0x7FF4E0CE7D4`
`CHwTexturedColorSource::SendDeviceStates` (error 245), then `CD3DDeviceLevel1::SetTexture(device, stage, m_texture)` (error 247).

### Create(CD3DDeviceLevel1 *dev, CHwDestinationTexturePool *pool, CHwDestinationTexture **out) `0x7FF4E0FA790`
Allocates 232 bytes (line 56 = 0x38 on `E_OUTOFMEMORY`), constructs, `*out` set.

### CHwDestinationTexture(CD3DDeviceLevel1 *dev, CHwDestinationTexturePool *pool) `0x7FF4E0FA80C`
Constructs `CMILPoolResource(this, pool)` and the secondary `CHwTexturedColorSource(+0x18, dev)`; zeroes the texture (+0x80), the rectangle and size fields (+0x88..+0xC7) and the update byte (+0xB4).

### ~CHwDestinationTexture() `0x7FF4E11862C`
See "Vtable".

### Contains(const CHwSurfaceRenderTarget *rt, const RECT &rect) `0x7FF4E15D0D0`
True when the texture was filled from `rt` and its source rectangle contains `rect` (used to decide whether the copy can be reused).

## Constants
- `D3D10_USAGE_DEFAULT` = 0; `D3D10_BIND_SHADER_RESOURCE` = 8; `D3D10_BIND_RENDER_TARGET` = 0x20 (the bind value `0x28` = `0x20 | 0x8`).
- DoStackCapture lines: 56, 245, 247, 500, 501, 581, 841 (0x349); the recreate and copy paths.

## Relationships
- Base `CMILPoolResource` (pool `CHwDestinationTexturePool`), colour-source base `CHwTexturedColorSource` (group 7). Uses `CD3DVidMemOnlyTexture` (`CD3DVidMemOnlyTexture.md`), `CD3DDeviceLevel1::SetTexture`, `CHwSurfaceRenderTarget::GetSize`/`PopulateDestinationTexture` (group 5), `PopulateSurfaceDesc` (group 5/7 helper), `HasAlphaChannel`.
- Used by the blur shader (`CHwBlurShader.md`) and the translucent-draw paths of group 5.

## Open questions
1. The vtable of the secondary base is `{for CHwTexturedColorSource}` at +0x18; the destructor sets the primary vptr at +0x00 *after* the secondary one for the pool; confirm the destruction order is not relevant.
2. The mapping of the `pad` argument of `SetContents` (`a8`) and the `align` argument (`a6` in the call of `CalculateSourceRect` from `SetContents`) to the caller's values (the blur pass uses 7 texels).

## Re-implementation (layer 7b)
`src/CHwDestinationTexture.h/.cpp` · tests: Blur_Gaussian, Diff_DestinationTextureRects.

- 0xE8 bytes: `CMILPoolResource`, `CHwTexturedColorSource` at +0x18, the target of the last copy +0x78, the texture +0x80 (`CD3DVidMemOnlyTexture`), texel size +0x88, origin +0x90, half texel +0x98, 1.5 texels +0xA0, format +0xA8, texture size +0xAC/+0xB0, valid-contents flag +0xB4, source size +0xB8/+0xBC, pad +0xC0/+0xC4, the copied rectangle +0xC8, the pool's list link +0xD8. OpenDWM: 0xF0 bytes, with `m_dwUnusedSince` (+0xE8), the tick count when it went onto that list.
- `CalculateSourceRect`: inflate, clip with signed comparisons, align left down and right up when the alignment is above 1, then clip right and bottom. The texture only grows; when the source reaches the target's right or bottom edge the copy is aligned to the texture's edge (the pad). OpenDWM: a new texture's width is as far from a multiple of 4 as the target's, so the pad is a multiple of 4 and the blur's grid of 4 pixels stays in place (`CBlurEffect.md`). Point sampling, CLAMP. `SetContents`'s seventh argument is not read (callers pass 1); `Contains` aligns to 4.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
