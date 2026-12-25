# CD3DVidMemOnlyTexture

**Base:** `CD3DTexture` (through the `CD3DLockableTexture` object layout, 144 bytes) · **Implements:** `CMILRefCountBase` (`AddRef` thunk) · **Size:** 0x90 bytes (144)
**Source:** `export/classes/CD3DVidMemOnlyTexture.c` (4 functions, 96 lines)
**Re-implementation:** `src/CD3DVidMemOnlyTexture.h/.cpp` (layer 7a; its own class deriving from `CD3DTexture`) · **Tests:** `Device_ResourceManagerLifetime` (eviction of an evictable texture)

## Purpose
`CD3DVidMemOnlyTexture` is a texture that lives in video memory only: it is created with default usage (no CPU mapping), and it may be **evictable** (`bool` argument). Evictable vid-mem textures are the ones the resource manager releases first under memory pressure (`SetAsEvictable`), and they are re-created from their description when next used. The class has no lock methods; the object is the `CD3DLockableTexture` layout (the caller decides usage through the description).

## Field layout
Same as `CD3DTexture` (texture pointer +0x50, description +0x58, level count +0x84, level array +0x88). The evictable flag is the base `CD3DResource`'s `+0x44`.

## Vtable
`CD3DVidMemOnlyTexture` provides `AddRef` (thunk `0x7FF4E0B1188` to `CMILRefCountBase::AddRef`). The object is constructed through the `CD3DLockableTexture` constructor (see `CD3DLockableTexture.md`).

## Methods

### AddRef() `0x7FF4E0B1188`
Thunk to `CMILRefCountBase::AddRef`.

### Create(D3D10_TEXTURE2D_DESC *desc, bool evictable, CD3DDeviceLevel1 *dev, CD3DVidMemOnlyTexture **out, void **const shared) `0x7FF4E0DD6E0`
`hr = dev->CreateTexture(desc, NULL, &tex, shared)` (device creation with retry on memory; line 94 on failure). If OK, `Create(tex, evictable, dev, out)` (line 102 on failure); release `tex`.

### Create(ID3D10Texture2D *tex, bool evictable, CD3DDeviceLevel1 *dev, CD3DVidMemOnlyTexture **out) `0x7FF4E0DD774`
Allocates 144 bytes from `WPF::g_pProcessHeap` (line 141 on failure), constructs the `CD3DLockableTexture` layout, `Init(dev+5312, tex)` (`CD3DVidMemOnlyTexture::Init`, line 148 on failure). If `evictable`: `CD3DResource::SetAsEvictable(object)`. `*out = object`.

### Init(CD3DResourceManager *mgr, ID3D10Texture2D *tex) `0x7FF4E0DD82C`
`CD3DTexture::Init(this, mgr, tex)`; line 216 on failure.

## Constants
- DoStackCapture lines 94, 102, 141, 148, 216. `E_OUTOFMEMORY` `0x8007000E`.

## Relationships
- Base `CD3DTexture`; resource manager `CD3DResourceManager` (`SetAsEvictable`); device `CD3DDeviceLevel1::CreateTexture`.
- Used by the texture caches of group 5/7 (vid-mem textures for brushes and bitmaps; `CHwVidMemTextureManager`, `CHwVidMemTextureManager.md` if written).

## Open questions
1. Non-evictable textures are destroyed with the device like every other resource; their owners re-create them (`IsValid` false). Nothing to change.

From the re-implementation: `ppSharedHandle` is passed through to `CD3DDeviceLevel1::CreateTexture` (in: a shared handle to open; out: the new texture's handle). The deleting destructor is folded with `CD3DLockableTexture`'s (`0x7FF4E0DE090`).
