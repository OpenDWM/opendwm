# CHwDeviceBitmapColorSource
**Base:** `CHwBitmapColorSource` (whole base, 0x138 bytes; see `CHwBitmapColorSource.md`) · **Implements:** as the base · **Size:** 0x150 bytes (336, from `CreateInternal`: `g_pProcessHeap->Alloc(336)` at `0x7FF4E0F58F0`, error 0x195 = 405)
**Source:** export/classes/CHwDeviceBitmapColorSource.c (12 functions; 690 lines, about 350 read in this pass)

**Coverage note:** the factory paths (`CreateInternal`, `CreateForTexture`, `CreateWithSharedHandle`, `CreateForSharedTexture`), `UpdateValidBounds`, `GetPointerToValidSourceRects`, `IsAdapter`, `ReadTexture` were read; `Init`, `CopyPixelsToBitmap` and the destructor only by name and call site.

## Purpose
A realized colour source for a **device bitmap**: a `CBitmapOfDeviceBitmaps` whose pixels live in a GPU texture owned by the device (a render-target surface of a window, a shared texture from another adapter or process, or an ordinary texture the device created for the bitmap). Unlike `CHwBitmapColorSource`, which uploads a CPU bitmap into a texture, this class **samples the existing GPU texture**: it keeps the texture, the bitmap's valid region (the part of the surface that holds current content) and the display for which the content is valid.

Created through the static factories below; the factories choose the storage:
- `CreateForTexture` (`0x7FF4E0EE160`): a fresh texture of the bitmap size (`CreateInternal(..., format 0, flags 0)`).
- `CreateWithSharedHandle` (`0x7FF4E10F580`): a texture opened from a shared handle (cross-adapter / cross-process).
- `CreateForSharedTexture` (`0x7FF4E15699C`): wraps an already-open shared texture.

## Field layout (additions to the base; base fields as in `CHwBitmapColorSource.md`)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x138 | `UINT` | m_validLeft | valid rectangle of the surface: left (from `UpdateValidBounds`, `GetPointerToValidSourceRects`) |
| +0x13C | `UINT` | m_validTop | top |
| +0x140 | `UINT` | m_validRight | right |
| +0x144 | `UINT` | m_validBottom | bottom |
| +0x148 | `UINT` | m_displayId | `DisplayId` the content is valid for (`DisplayId::None` = the device-level content); compared in `CHwDeviceBitmapColorSource::...` with `CD3DDeviceLevel1+4536` (the adapter LUID check `IsAdapter`) |
| +0x14C | `UINT` | m_flags | copy of the creation flags (`a7`/`a8`) |

(These offsets are from the stores in `UpdateValidBounds` and the factory code: `this+148/152/...` in the decompile are relative to the base object; the first added field at the end of the base is at +0x138.)

## Vtable
`CHwDeviceBitmapColorSource::vftable` (the base's virtual protocol; `Realize` and `FillTexture` are the base's, the device-bitmap class overrides the validity and read-back methods).

## Methods
### 0x7FF4E0EE160 `CreateForTexture(device, bitmap, format, displayId, flags, rect)` (static)
`return CreateInternal(device, bitmap, 0, displayId, flags, rect, NULL)`; releases the temporary.

### 0x7FF4E0F55E0 `CHwDeviceBitmapColorSource(device, D3D10_TEXTURE2D_DESC const &desc, bool asRT, ColorSpace cs, UINT mode, DisplayId display, UINT flags)` (ctor)
Base ctor `CHwBitmapColorSource(device, bitmap?, desc, asRT, cs, mode, flags, display)` then the added fields: valid rectangle cleared, `m_displayId = display`, `m_flags = flags`, vptr set.

### OpenDWM `SetWrapModeForUse(MilBitmapWrapMode)` (D7c)
The texture is the bitmap's own, sampled as it is, and `Init` clamps both axes. For DirectComposition's extend modes the
primitive at hand sets the address modes (`ConvertWrapModeToTextureAddressModes`); a mode that wraps or mirrors needs
the texture to be the whole bitmap (the realized part is all of it, and the texture no larger), else false and the
source is not used (`CHwBitmapCache::TryForDeviceBitmapColorSource`).

### 0x7FF4E0F5550 `UpdateValidBounds(RECT const &r)`
Stores `r` as the valid rectangle (`+0x138..+0x148`), clipped against the bitmap size by the caller (the decompile copies the four DWORDs).

### 0x7FF4E0F58F0 `CreateInternal(device, CBitmap *bitmap, DXGI_FORMAT format, DisplayId display, UINT mode, RECT const &rect, CD3DTexture *shared, UINT flags, ...)` (static, the common factory)
```
bitmap->IMILBitmap / source->QI ...
// format check: the requested format must equal the bitmap format (v42 == a3) or be a convertible one;
// for the bitmap's own surface: the device texture (IDWM surface view +0x20) GetPixelFormat
if (no texture yet and need a new one) {
    GetD3DSDRequired(device, cacheParams, &desc, &dummy)      // the same descriptor rules as CHwBitmapColorSource
    if (desc.Width > device.maxWidth (+4588) || desc.Height > device.maxHeight (+4592)) -> too large (error)
    obj = g_pProcessHeap->Alloc(336); obj = CHwDeviceBitmapColorSource(device, desc, ...)   // DoStackCapture 405 (0x195) on failure
    texture = CHwBitmapColorSource::CreateTexture(obj, ...)   or the shared texture passed in
}
obj->Init(bitmap, cacheParams, texture, out)                    // Init (0x7FF4E0F5B14)
```
Returns the new source (AddRef'd) through the out argument; the decompile shows the paths to `Init` and `SetBitmapAndContextCacheParameters`.

### 0x7FF4E10F580 `CreateWithSharedHandle(device, bitmap, format, display, flags, rect, handle, ...)` (static)
`return CreateInternal(device, bitmap, format, display, flags, rect, NULL (texture from handle), ..., ...)`.

### 0x7FF4E15699C `CreateForSharedTexture(device, bitmap, format, display, flags, rect, shared texture, ...)` (static)
`return CreateInternal(device, bitmap, format, display, 0, rect, &sharedTex, ...)` (wraps the open shared texture).

### 0x7FF4E1569E4 `GetPointerToValidSourceRects(CBitmap *bitmap, DisplayId display, UINT &count, RECT const *&rects)`
```
if (bitmap && bitmap->vt[6]() == 2) (a device bitmap)   -> CBitmapOfDeviceBitmaps::GetPointerToValidRectsForSurface(bitmap, display, &count, &rects)
else                                                    -> CHwBitmapColorSource::GetPointerToValidSourceRects(...)   (the base rule)
```

### 0x7FF4E156A70 `ReadTexture(void)`
`CD3DDeviceLevel1::ReadTexture(device, texture->...)`: the device reads back the surface (used for `CopyPixelsToBitmap` on a non-displayed device bitmap).

### 0x7FF4E156A8C `IsAdapter(LUID luid)`
`return luid == device.adapterLuid (+4536)`. Used to decide whether the texture can be used directly on this device (same adapter) or must be copied.

### 0x7FF4E156AB8 `CopyPixelsToBitmap(RECT const &, UINT, UINT, BYTE *)` (not read in full)
Copies the valid area of the device texture into a CPU buffer (via a staging surface through `CD3DTexture::GetD3DSurfaceLevel`, `DoStackCapture` 0x2FD (765) and 0x309 (777) on failure).

### 0x7FF4E0F5360 `~CHwDeviceBitmapColorSource(void)` and 0x7FF4E0F5B14 `Init(...)`
Dtor releases the texture and the base; `Init` stores the bitmap, the cache parameters and the texture, and calls `SetBitmapAndContextCacheParameters` (base). Not read in full.

## Constants
- `DoStackCapture` lines: 405 (0x195, object allocation), 765 (0x2FD), 777 (0x309), and the format-checks in `CreateInternal` (not individually listed).
- Device limits: max texture width `+4588` (`device+0x11EC`), max height `+4592` (`+0x11F0`).
- Adapter LUID at device `+4536`.
- Format classes used by the check: `2` (R32G32B32A32_FLOAT), `10..11`, `24` (R10G10B10A2_UNORM), `28` (R8G8B8A8_UNORM), `61` (R8_UNORM), `87..88` (BGRA/BGRX) (see `CBitmap.md`).
- `DisplayId::None` = the device-level content (device bitmap valid for no display).

## Relationships
- Base: `CHwBitmapColorSource` (`CHwBitmapColorSource.md`).
- Created by `CHwBitmapCache::CreateColorSourceForTexture`, `CreateSharedColorSource`, `CreateColorSourceForSharedTexture` (`CHwBitmapCache.md`) and used through `CHwBitmapCache::TryForDeviceBitmapColorSource`.
- Uses `CBitmapOfDeviceBitmaps` (`GetValidContentStateForTargetedDisplay`, `GetPointerToValidRectsForSurface`, `vt[6]` = bitmap kind 2), `CD3DTexture`, `CD3DDeviceLevel1::ReadTexture`.

## Open questions
1. The exact parameter list of `CreateInternal` (the decompile has 10+ arguments; the shared-texture argument is `&a8` in `CreateForSharedTexture`): confirm in the asm.
2. The `+0x138..+0x14C` layout was derived from the factory and `UpdateValidBounds` stores; the base `CHwBitmapColorSource` field names at +0x100..+0x130 must not overlap these (confirm the base size is 0x138).
3. `Init` and `CopyPixelsToBitmap` were not read in full.

## Re-implementation (layer 7b)
`src/CHwDeviceBitmapColorSource.h/.cpp`.

- 0x150 bytes: `CHwBitmapColorSource`, the id +0x138, the shared handle +0x140, the next source +0x148. `CBitmapOfDeviceBitmaps` (its callers' class) is a layer-10 stub.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
