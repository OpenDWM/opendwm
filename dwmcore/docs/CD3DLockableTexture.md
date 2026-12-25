# CD3DLockableTexture

**Base:** `CD3DTexture` (144 bytes) · **Implements:** none beyond `CD3DTexture` · **Size:** 0x90 bytes (144; allocated from `WPF::g_pProcessHeap` with size 144 in `Create`)
**Vtable:** `CD3DLockableTexture::vftable` (destructor `0x7FF4E0DE0D0` calls `~CD3DTexture`)
**Source:** `export/classes/CD3DLockableTexture.c` (6 functions, 105 lines)
**Re-implementation:** `src/CD3DLockableTexture.h/.cpp` (layer 7a; vtable `0x7FF4E176380`) · **Tests:** `Device_ResourceManagerLifetime`

## Purpose
`CD3DLockableTexture` is a `CD3DTexture` that the CPU can **map**: it is created for textures whose contents are written by the CPU (dynamic or staging-style usage). It adds `LockRect`/`UnlockRect`, which map and unmap the D3D texture's level 0. It is created by `CD3DDeviceLevel1::CreateLockableTexture` (`D3D10_TEXTURE2D_DESC` from the caller, no initial data) and by `CD3DVidMemOnlyTexture::Create` (the same object type; see that class).

## Field layout
Inherited from `CD3DTexture` (see `CD3DTexture.md`): texture pointer at +0x50, description at +0x58..+0x83, level count at +0x84, level-surface array at +0x88. No additional fields.

## Vtable
`CD3DLockableTexture::vftable`. Its `LockRect` and `UnlockRect` are the only overrides in this class.

## Methods

### CD3DLockableTexture() `0x7FF4E0DD688`
Calls `CD3DTexture()` and sets the vptr.

### ~CD3DLockableTexture() `0x7FF4E0DE0D0`
Sets the vptr, calls `~CD3DTexture`.

### Create(CD3DResourceManager *mgr, ID3D10Texture2D *tex, CD3DLockableTexture **out) `0x7FF4E157F30`
`*out = 0`; allocate 144 bytes (line 58 on failure: `E_OUTOFMEMORY`); construct; `Init(mgr, tex)` (line 65 on failure). The object is released on failure.

### Init(CD3DResourceManager *mgr, ID3D10Texture2D *tex) `0x7FF4E157FD8`
`CD3DTexture::Init(this, mgr, tex)`; line 127 on failure.

### LockRect(D3DLOCKED_RECT *out, const RECT *rect, D3D10_MAP map) `0x7FF4E158004`
`hr = m_texture->Map(0, D3D10_MAP_WRITE_DISCARD (4), 0, &data)` (vtbl +0x50 of `ID3D10Texture2D`; line 177 on failure). On success `out->pBits = data` and `out->Pitch = rowPitch`. **The `map` argument is ignored: every lock uses WRITE_DISCARD** (see open question 1). The rect is also ignored (the whole level is mapped).

### UnlockRect() `0x7FF4E158070`
`m_texture->Unmap(0)` (vtbl +0x58).

## Constants
- `D3D10_MAP_WRITE_DISCARD` = 4. `E_OUTOFMEMORY` `0x8007000E`. DoStackCapture lines 58, 65, 127, 177.

## Relationships
- Base `CD3DTexture`; created by `CD3DDeviceLevel1::CreateLockableTexture`, `CD3DVidMemOnlyTexture::Create`.

## Open questions
1. Answered: every caller passes `D3D10_MAP_WRITE_DISCARD` and the whole level; the binary is specialised (LTCG). `/src` honours the map type; the rectangle is still not used.
2. `CD3DVidMemOnlyTexture` shares this class's folded vtable in the binary; `/src` makes it its own class (no lock methods), which changes nothing for the callers.
