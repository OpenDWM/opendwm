# CHwVidMemTextureManager

**Base:** none · **Implements:** none · **Size:** 0x48 bytes (72): fields at +0x00..+0x44 (see Field layout)
**Source:** `export/classes/CHwVidMemTextureManager.c` (11 functions, 171 lines)

## Purpose
`CHwVidMemTextureManager` manages **one video-memory texture that is refilled from system memory**: the bitmap or brush data is written into a system-memory (staging, CPU-writable) surface, and the texture is updated from it on the GPU when the data is needed. It owns the two D3D objects of that path: the sysmem surface (`CD3DSurface`, `CreateSysMemSurface`: dynamic, shader resource, CPU write) and the vid-mem texture (`CD3DVidMemOnlyTexture`, evictable). It is used by the bitmap and brush sources of group 7 (`CHwBitmapColorSource`) to cache a bitmap in video memory.

Lifetime: owned by the caller (the bitmap source). Thread: composition thread.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `CD3DDeviceLevel1*` | m_device (see open question 1) | `CreateSysMemSurface` and `PushBitsToVidMemTexture` take the device from here; `SetRealizationParameters` stores the format here |
| +0x08 | `CD3DSurface*` | m_sysMemSurface | the staging surface; `ReCreateAndLockSysMemSurface` (re)creates it |
| +0x10 | `CD3DVidMemOnlyTexture*` | m_vidMemTexture | the video-memory texture; created in `PushBitsToVidMemTexture` |
| +0x18 | `D3D10_TEXTURE2D_DESC` (44 bytes) | m_desc | width at +0x18+… : the code reads width at `this+24` (`[6]`), height at `this+28` (`[7]`); the description used for the vid-mem texture is `this+24` |
| +0x28 | `DWORD` | m_format | `this[10]`: the DXGI format passed to `CreateSysMemSurface` |
| +0x44 | `DWORD` | (zero) | `this[17]` cleared by `Initialize` |

Note: the field table follows the byte offsets the functions use. `Initialize` zeroes the 24 bytes at `+0x00..+0x17` and `+0x18..+0x43` (44 bytes), and `this[17]` (+0x44).

## Methods

### CHwVidMemTextureManager() `0x7FF4E15F7CC`, Initialize() `0x7FF4E15F7EC`
Zero all fields (`+0x00`, `+0x08`, `+0x10`, the 44-byte description, `+0x44`).

### ~CHwVidMemTextureManager() `0x7FF4E15F830`, Destroy() `0x7FF4E15F838`
Releases the sysmem surface (`+0x08`, vtbl +0x08) and the vid-mem texture (`+0x10`, vtbl +0x08). (The destructor is a thunk to `Destroy`.)

### HasRealizationParameters() `0x7FF4E15F870`
Returns whether the device pointer (`+0x00`) is set (i.e. the parameters were set).

### SetRealizationParameters(CD3DDeviceLevel1 *dev, DXGI_FORMAT format, uint width, uint height, TextureMipMapLevel mip) `0x7FF4E15F880`
Stores the format (the code writes `*this = format` through its first argument; see open question 1) and calls `ComputeTextureDesc(this, width, height, mip, 0)`.

### PrepareForNewRealization() `0x7FF4E15F8B0`
`Destroy()` then `Initialize()`: releases both D3D objects and clears the fields.

### ReCreateAndLockSysMemSurface(LOCKED_RECT *out) `0x7FF4E15F8D4`
If the sysmem surface is missing or reports itself as invalid (vtbl +0x18 returns false), release it and recreate it: `CD3DDeviceLevel1::CreateSysMemSurface(device, width (+0x18), height (+0x1C), format (+0x28), NULL, &surf)` (error 231 on failure). Then lock the whole surface for writing: `CD3DSurface::LockRect(surf, out, {0, 0, w, h}, D3D10_MAP_WRITE (4))` (error 250 on failure).

### UnlockSysMemSurface() `0x7FF4E15F9A0`
Calls `sysmem texture->Unmap(subresource)`: `(*(*(sysmem+88)) + 88)(*(sysmem+88), *(sysmem+96))` (the surface's texture and subresource fields).

### PushBitsToVidMemTexture() `0x7FF4E15F9B8`
1. If the vid-mem texture exists but is not valid (vtbl +0x18 false): release it.
2. If there is no vid-mem texture: `CD3DVidMemOnlyTexture::Create(&desc (+0x18), evictable = 1, device, &tex, NULL)` (error 0x154 = 340 on failure).
3. `GetD3DSurfaceLevel(tex, 0, &surf)` (the texture's level 0 view, error 0x15E = 350), then `CD3DDeviceLevel1::CopySurfaceRect(device, sysmem surface, NULL, surf, NULL)` (copies the staging surface into the vid-mem texture).
The copy is GPU-side (`CopySubresourceRegion`); the staging data is already in the sysmem surface.

### ComputeTextureDesc(DXGI_FORMAT, uint width, uint height, TextureMipMapLevel mip) `0x7FF4E15FA94`
Fills the description at +0x18: `Width`, `Height`, `MipLevels` from `mip`, `ArraySize = 1`, `Format`, `SampleDesc = {1,0}`, `Usage = DYNAMIC`, `BindFlags = SHADER_RESOURCE`, `CPUAccessFlags = WRITE` (the same description as the sysmem surface, `CD3DDeviceLevel1::CreateSysMemSurface`). The `mip` argument is the number of levels (1 for a bitmap, see `TextureMipMapLevel`).

## Constants
- `D3D10_MAP_WRITE` = 4 (the code's `4u` for the sysmem lock); `D3D10_USAGE_DYNAMIC` = 2; `D3D10_BIND_SHADER_RESOURCE` = 8; `D3D10_CPU_ACCESS_WRITE` = 0x10000.
- Vid-mem texture eviction flag = 1 (evictable).
- DoStackCapture lines: 231, 250, 340 (0x154), 350 (0x15E).

## Relationships
- Uses `CD3DDeviceLevel1` (`CreateSysMemSurface`, `CopySurfaceRect`), `CD3DSurface` (`LockRect`, `CD3DSurface.md`), `CD3DVidMemOnlyTexture` (`CD3DVidMemOnlyTexture.md`), `CD3DTexture::GetD3DSurfaceLevel`.
- Used by the bitmap colour sources of group 7 (`CHwBitmapColorSource`, `CHwDeviceBitmapColorSource`) for their cached textures.

## Open questions
1. The first field: `Initialize` zeroes `+0x00` and the functions use it as the device (`CreateSysMemSurface(*this, …)`, `PushBitsToVidMemTexture` → `*(CD3DDeviceLevel1**)this`), but `SetRealizationParameters(a1, format, …)` writes the format to `*a1`. Since `a1` is the first argument of `SetRealizationParameters`, that argument is the manager itself (not the device). Either the function's first parameter is misnamed, or the layout is different; check the callers (`CHwBitmapColorSource`).
2. `ComputeTextureDesc`'s fourth argument (`TextureMipMapLevel`) is a value, not a pointer; the callers pass 1 for bitmaps (not verified).

## Re-implementation (layer 7a)
`src/CHwVidMemTextureManager.h/.cpp` · tests: Device_ResourceManagerLifetime.

The field comments and `static_assert`s in `src/CHwVidMemTextureManager.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- 0x48 bytes. Corrections: the video-memory texture's description has `DEFAULT` usage (the system-memory surface is the `DYNAMIC` one); `SetRealizationParameters` passes mip level 0 to `ComputeTextureDesc`, and the mip argument is ignored there (one level).
