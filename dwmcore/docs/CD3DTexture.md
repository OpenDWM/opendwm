# CD3DTexture

**Base:** `CD3DResource` · **Implements:** none beyond `CD3DResource` · **Size:** 0x90 bytes (144; the `CD3DLockableTexture` and `CD3DVidMemOnlyTexture` objects are allocated with the same size)
**Vtable:** `CD3DTexture::vftable` (the subclasses set their own)
**Source:** `export/classes/CD3DTexture.c` (8 functions, 241 lines)
**Re-implementation:** `src/CD3DTexture.h/.cpp` (layer 7a; vtable `0x7FF4E175BA8`) · **Tests:** `Device_ResourceManagerLifetime`

## Purpose
`CD3DTexture` wraps one `ID3D10Texture2D` that is used as a **texture** (sampled by shaders, possibly with several mip levels). It is a `CD3DResource`, so the resource manager can evict it. For a texture the device hands out per-level `CD3DSurface` views (`GetD3DSurfaceLevel`), created on demand and kept in an array.

Subclasses (documented separately): `CD3DLockableTexture` (CPU-mapped with `Map`/`Unmap`, `CD3DLockableTexture.md`) and `CD3DVidMemOnlyTexture` (video-memory only, created with an evictable flag, `CD3DVidMemOnlyTexture.md`). Both use this class's `Init` and `InitResource`.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x4F | `CD3DResource` | base | refcount +0x08, manager +0x10, use depth +0x40, evictable +0x44, size +0x48, valid +0x4C |
| +0x50 | `ID3D10Texture2D*` | m_texture (zero at construction) | QWORD index 10. AddRef'd in `InitResource`, released in `ReleaseD3DResources` and the destructor |
| +0x58 | `D3D10_TEXTURE2D_DESC` (44 bytes) | m_desc | filled by `GetDesc` in `Init`. Width at +0x58, Height at +0x5C, MipLevels at +0x60, ArraySize at +0x64, Format at +0x68, SampleDesc at +0x6C, Usage at +0x74, BindFlags at +0x78, CPUAccessFlags at +0x7C, MiscFlags at +0x80 |
| +0x84 | `DWORD` | m_levelCount | index 33; equals MipLevels (`Init` copies it) |
| +0x88 | `CD3DSurface**` | m_levelSurfaces | QWORD index 17; array of `m_levelCount` pointers (8 bytes each), allocated lazily in `GetD3DSurfaceLevel` |

Note: the description starts at +0x58 (the code writes `GetDesc(this+88)`), and the texture pointer is at +0x50. The earlier numbering in the code used index 10 for the texture (+0x50), index 17 for the surface array (+0x88), index 22/23 for width and height (+0x58/+0x5C), index 24 for mips (+0x60) and index 33 for the level count (+0x84).

## Vtable
`CD3DTexture::vftable`. Destructor `CD3DTexture::~CD3DTexture` (`0x7FF4E0DE0E4`).

## Methods

### GetD3DSurfaceLevel(uint level, CD3DSurface **out) `0x7FF4E0BF104`
`Use(device resource manager, this)` (LRU touch). If the level array is null, allocate `8 * m_levelCount` bytes from `WPF::g_pProcessHeap` (line 244 on failure). If the first slot is null, create the view: `CD3DTextureSurface::Create(mgr, m_texture, &slots[0])` (line 254 on failure). `*out = slots[0]` (AddRef). **Note: `level` is ignored; only level 0 is ever created.** (See open question 1.)

### CD3DTexture() `0x7FF4E0DD6AC`
Constructs `CD3DResource`, zeroes `+0x50` and `+0x88`, sets the vptr.

### Init(CD3DResourceManager *mgr, ID3D10Texture2D *tex) `0x7FF4E0DD850`
1. `tex->GetDesc(&m_desc)` (vtbl +0x60).
2. `m_levelCount = MipLevels` (from the desc). If `0` or `> 0x20` (32): `E_FAIL` (`0x80004005`), line 86.
3. `InitResource(mgr, tex)` (line 96 on failure).

### InitResource(CD3DResourceManager *mgr, ID3D10Texture2D *tex) `0x7FF4E0DD8D0`
For each level `i < m_levelCount`: `size += bpp(format) / 8 * width * height` where width and height are the texture's description values (constant over the loop; see open question 2). `bpp` is 128 for format 2, 64 for 10 and 11, 32 for 24, 28, 87 and 88, 8 for 61, and 0 otherwise; a zero result fails with `0x88982F00`-class HRESULT `-2003292288` (line 133). Then `CD3DResource::Init(this, mgr, size)`, `m_texture = tex` (AddRef).

### ReleaseD3DResources() `0x7FF4E0DDFAC`
Releases and nulls `m_texture`. For each level slot: release and null it (the level surfaces are released, the array is kept).

### ~CD3DTexture() `0x7FF4E0DE0E4`
Sets the vptr. If the level array exists: release each non-null level surface (vtbl +0x08), then free the array (`WPF::g_pProcessHeap->vtbl[+0x20]`). Releases `m_texture`. Then `~CD3DResource`.

### CheckD3DResidencyAndDestroy() `0x7FF4E117350`
`QueryResourceResidency(device, m_texture, &residency)` (line 287 on failure). If the residency is `DXGI_RESIDENCY_EVICTED_TO_DISK` (3) or `DXGI_RESIDENCY_RESIDENT_IN_SHARED_MEMORY` (2): `InvalidateAndDestroy()` (the resource manager drops the D3D object).

### GetTextureSize(uint *w, uint *h) `0x7FF4E158150`
`*w = m_desc.Width` (+0x58), `*h = m_desc.Height` (+0x5C).

## Constants
- `E_FAIL` `0x80004005` (bad mip count); `0x88982F00`-class HRESULT `-2003292288` (zero bits-per-pixel, line 133).
- DXGI residency values: 1 FULLY_RESIDENT, 2 RESIDENT_IN_SHARED_MEMORY, 3 EVICTED_TO_DISK.
- The bits-per-pixel table is the same as `CD3DSurface::Init` (`CD3DSurface.md`).
- DoStackCapture lines: 86, 96, 133, 244, 254, 287.

## Relationships
- Base `CD3DResource`; manager `CD3DResourceManager` (`Use`); device `CD3DDeviceLevel1` (`QueryResourceResidency`).
- Level views: `CD3DTextureSurface` (`CD3DTextureSurface.md`).
- Subclasses: `CD3DLockableTexture`, `CD3DVidMemOnlyTexture`.

## Open questions
1. Answered: every caller asks for level 0. `/src` honours the level as the view's slot (the binary always fills slot 0).
2. Kept: the accounted size counts every level at full size; it only steers eviction.
3. Answered: the subclass constructors only set their vptr.

Corrections from the re-implementation: the zero-bits-per-pixel failure is `WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT` (`0x88982F80`, line 133); `RequiresDelayedRelease` (+0x20) returns true for every texture (the GPU may still sample it), so a released texture waits one frame on the manager's released list; `CheckD3DResidencyAndDestroy` (+0x30) is the override `TryReleaseNonResidentVideoMemoryResources` calls.
